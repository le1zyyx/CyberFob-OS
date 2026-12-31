/* Headless recorder for CyberFob OS: deterministic runs saved to PNG/GIF/MP4 through ffmpeg.
   The interactive simulator is the web one (sim/web).

   fobsim --out a.gif [--secs 4] [--fps 30] [--events "0.5:P 1:d100,200 1.3:u 1.5:oqr"]
   events: <sec>:d<x>,<y> finger down   m<x>,<y> move   u  up
                  a<ax>,<ay>,<az> accelerometer (g, device axes), held until changed
                  g<gx>,<gy>,<gz> gyroscope, deg/s, held until changed
                  S / W[g]       toggle shaking / walking (W0.6: a hard walk)
                  V<db> / Q      room noise; Q toggles blowing on the mic
                  J<pct>[+|=]    the battery level, + while charging, = full on the charger
                  E<0|1>         the "battery empty" screen
                  k / K<0..100>  mute on and off / the volume, percent
                  p<0|1>         side button: 0 top (PWR), 1 bottom (BOOT)
                  P / B          top / bottom side button (B<s> holds B for s seconds)
                  o<app>         open an app by id
                  f<0..9>        the watchface
                  T<hours>       jump the wall clock (the run starts at 2026-10-10 12:00 in Kyiv)
                  H<n>           theme: 0 2 3 4 5 7
                  w<temp>        weather data from the web panel
                  i<0..7>        where the Wi-Fi is, NET_* in extra.h
                  t<0|1>         the time is sure or not
                  r<seed>        the random numbers of the games
                  q<url>         the link in Quick QR
                  Y              next menu style
                  F<n>           painting a face finds no memory n times
                  Z              "Updating" on top
                  L<0|1|2> N C<0|1> M<0|1>  the fake iPhone
                  X<0|1|2>       the fake computer
                  R / n<count>   reset the pedometer / add steps
                  y<min>         minutes of walking today
   .png saves the last frame. Prints the status at the end. --wav out.wav records the UI sound (16 kHz mono). */
#include "fakephone.h"
#include "battery.h"
#include "charge.h"
#include "clock.h"
#include "extra.h"
#include "mic.h"
#include "paint.h"
#include "lvgl.h"
#include "src/misc/lv_text_private.h"
#include "power.h"
#include "profile.h"
#include "shell.h"
#include "slide.h"
#include "sound.h"
#include "step.h"
#include "theme.h"
#include "watch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define S 466

static uint16_t fb[S * S], moving[S * S];
static bool in_motion;
static int motion_frames;
static void show_slide(const slide_frame_t *f) /* the panel task's part on the device */
{
    if ((in_motion = f != NULL)) slide_rows(f, 0, S, moving), motion_frames++;
}
static uint8_t rgb[S * S * 3];
static struct { bool down; int x, y; } ptr;
static float acc[3] = {0, 1, 0};
static float gyro[3];
static float boot_hold;
static bool shaking, walking;
static float walk_g;
static float room_db = -1;
static bool blowing;

static void fake_mic(float dt)
{
    if (room_db < 0) return;
    static int16_t buf[4096];
    static float rumble;
    int n = (int)(dt * 16000);
    n = n > 4096 ? 4096 : n;
    float a = powf(10, (room_db - 96) / 20) * 1.732f * 32768;
    for (int i = 0; i < n; i++) {
        float x = a * (rand() / (float)RAND_MAX * 2 - 1);
        rumble += ((rand() / (float)RAND_MAX * 2 - 1) * 30000 - rumble) * 0.04f;
        if (blowing) x += rumble * 2.5f;
        buf[i] = (int16_t)fmaxf(-32768, fminf(32767, x));
    }
    mic_feed(buf, n, 16000);
}
static double clock_jump;
#define START 1791633600LL /* 2026-10-10 12:00 in Kyiv: runs are reproducible */

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) { (void)a; (void)px; lv_display_flush_ready(d); }

static void read_cb(lv_indev_t *i, lv_indev_data_t *d)
{
    (void)i;
    static bool swallow;
    if (ptr.down) {
        if (!power_display_on()) { power_wake(); swallow = true; }
        else power_touch();
    }
    if (swallow) {
        d->state = LV_INDEV_STATE_RELEASED;
        if (!ptr.down) swallow = false;
        return;
    }
    d->point.x = ptr.x;
    d->point.y = ptr.y;
    d->state = ptr.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void to_rgb(void)
{
    const uint16_t *glass = in_motion ? moving : fb;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            float dx = x + 0.5f - S / 2.0f, dy = y + 0.5f - S / 2.0f;
            float in = power_display_on() ? fminf(fmaxf(S / 2.0f - sqrtf(dx * dx + dy * dy) + 0.5f, 0), 1) : 0;
            uint16_t c = (uint16_t)(glass[y * S + x] << 8 | glass[y * S + x] >> 8);
            float r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
            uint8_t *o = &rgb[(y * S + x) * 3];
            o[0] = (uint8_t)(r * in + 42 * (1 - in));
            o[1] = (uint8_t)(g * in + 42 * (1 - in));
            o[2] = (uint8_t)(b * in + 48 * (1 - in));
        }
}

/* what a person would see wrong on this screen: letters the font does not have, Cyrillic, texts and buttons on
   top of each other. The first of each kind is named. */
static struct { int glyphs, cyr, cross; char what[160]; } lint;
static struct { lv_obj_t *o; lv_area_t a; bool button; } seen[256];
static int seen_n;

static void lint_note(const char *kind, const char *a, const char *b)
{
    size_t n = strlen(lint.what);
    if (n < 100) snprintf(lint.what + n, sizeof lint.what - n, " [%s %.24s|%.24s]", kind, a, b);
}

static const char *lint_name(lv_obj_t *o)
{
    if (lv_obj_check_type(o, &lv_label_class)) return lv_label_get_text(o);
    lv_obj_t *l = lv_obj_get_child(o, 0);
    return l && lv_obj_check_type(l, &lv_label_class) ? lv_label_get_text(l) : "button";
}

static void lint_walk(lv_obj_t *o)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    bool label = lv_obj_check_type(o, &lv_label_class), button = lv_obj_check_type(o, &lv_button_class);
    if (lv_obj_get_width(o) >= S && lv_obj_get_height(o) >= S && lv_obj_get_style_bg_opa(o, 0) == LV_OPA_COVER) seen_n = 0; /* it hides all before it */
    if ((label || button) && lv_obj_is_visible(o) && seen_n < 256) {
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        bool draws = button;
        if (label) {
            const lv_font_t *font = lv_obj_get_style_text_font(o, 0);
            const char *t = lv_label_get_text(o);
            uint32_t i = 0, c;
            bool missing = false, cyr = false;
            while ((c = lv_text_encoded_next(t, &i))) {
                lv_font_glyph_dsc_t g;
                if (c == '\n') continue;
                draws |= c != ' ';
                missing |= !lv_font_get_glyph_dsc(font, &g, c, 0) || g.is_placeholder;
                cyr |= c >= 0x400 && c < 0x530;
            }
            if (missing) lint.glyphs++, lint_note("glyph", t, "");
            if (cyr) lint.cyr++, lint_note("cyr", t, "");
            lv_point_t sz;
            lv_text_get_size(&sz, t, font, lv_obj_get_style_text_letter_space(o, 0), lv_obj_get_style_text_line_space(o, 0),
                             lv_obj_get_style_width(o, 0) == LV_SIZE_CONTENT ? LV_COORD_MAX : lv_obj_get_content_width(o), LV_TEXT_FLAG_NONE);
            int al = lv_obj_get_style_text_align(o, 0), w = lv_area_get_width(&a), cut = lv_font_get_line_height(font) / 5;
            if (sz.x < w) a.x1 += al == LV_TEXT_ALIGN_RIGHT ? w - sz.x : al == LV_TEXT_ALIGN_CENTER ? (w - sz.x) / 2 : 0, a.x2 = a.x1 + sz.x - 1;
            a.y1 += cut, a.y2 -= cut; /* the empty top and bottom of a line */
        }
        if (draws) seen[seen_n].o = o, seen[seen_n].a = a, seen[seen_n++].button = button;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) lint_walk(lv_obj_get_child(o, (int32_t)i));
}

static void lint_screen(lv_obj_t *root)
{
    seen_n = 0;
    lint_walk(root);
    for (int i = 0; i < seen_n; i++)
        for (int k = i + 1; k < seen_n; k++) {
            lv_area_t *a = &seen[i].a, *b = &seen[k].a;
            if (a->x1 > b->x2 || b->x1 > a->x2 || a->y1 > b->y2 || b->y1 > a->y2) continue;
            bool inside = false;
            for (lv_obj_t *p = lv_obj_get_parent(seen[k].o); p; p = lv_obj_get_parent(p)) inside |= p == seen[i].o;
            if (!inside) lint.cross++, lint_note("over", lint_name(seen[i].o), lint_name(seen[k].o));
        }
}

static void net_did(lv_timer_t *t) { (void)t, tool_weather_set(3, 61, 80, 5, (int[]){3, 2, 0, -2}, (int[]){61, 3, 71, 0}, 4), weather_net(NET_SAVED, NULL); }
static void fake_net(int what) /* a second for everything */
{
    if (what == NET_DO_LOAD) weather_net(NET_LOADING, NULL), lv_timer_set_repeat_count(lv_timer_create(net_did, 1000, NULL), 1);
    else if (what == NET_DO_SETUP) weather_net(NET_QR, "WIFI:T:WPA;S:CyberFob;P:abcd2345ef;;");
    else weather_net(NET_NONE, NULL);
}

static void run_event(const char *ev)
{
    int x, y;
    if (ev[0] == 'u') ptr.down = false;
    else if (ev[0] == 'S') shaking = !shaking;
    else if (ev[0] == 'V') room_db = (float)atof(ev + 1);
    else if (ev[0] == 'Q') blowing = !blowing, room_db = room_db < 0 ? 30 : room_db;
    else if (ev[0] == 'J') shell_battery(atoi(ev + 1), strchr(ev, '+') ? BAT_CHARGING : strchr(ev, '=') ? BAT_FULL : BAT_NORMAL);
    else if (ev[0] == 'E') charge_empty(ev[1] != '0');
    else if (ev[0] == 'k') shell_set_mute(!shell_muted());
    else if (ev[0] == 'K') shell_set_volume(atoi(ev + 1) / 100.0f);
    else if (ev[0] == 'W') walking = !walking, walk_g = (float)atof(ev + 1);
    else if (ev[0] == 'p') shell_button(atoi(ev + 1)), shell_button_up(atoi(ev + 1));
    else if (ev[0] == 'o') shell_open(ev + 1);
    else if (ev[0] == 'n') step_add(atoi(ev + 1));
    else if (ev[0] == 'y') step_set_active(atoi(ev + 1));
    else if (ev[0] == 'f') watch_set_face(atoi(ev + 1), false);
    else if (ev[0] == 'B') {
        shell_button(FOB_BTN_BOOT);
        if ((boot_hold = (float)atof(ev + 1)) <= 0) shell_button_up(FOB_BTN_BOOT);
    }
    else if (ev[0] == 'P') shell_button(FOB_BTN_PWR);
    else if (ev[0] == 'Z') shell_updating();
    else if (ev[0] == 'R') step_reset();
    else if (ev[0] == 'F') pt_starve = atoi(ev + 1);
    else if (ev[0] == 'Y') shell_set_menu_style((shell_menu_style() + 1) % 3);
    else if (ev[0] == 'H') shell_set_theme(atoi(ev + 1));
    else if (ev[0] == 'L' || ev[0] == 'N' || ev[0] == 'C' || ev[0] == 'M') fake_phone(ev[0], atoi(ev + 1));
    else if (ev[0] == 'T') clock_jump += atof(ev + 1) * 3600;
    else if (ev[0] == 't') shell_clock_sure(ev[1] != '0');
    else if (ev[0] == 'r') lv_rand_set_seed((uint32_t)atoi(ev + 1));
    else if (ev[0] == 'w') tool_weather_set(atoi(ev + 1), 3, 60, 4, (int[]){-3, -1, 2, 14}, (int[]){0, 3, 61, 71}, 4);
    else if (ev[0] == 'i') weather_net(atoi(ev + 1), atoi(ev + 1) == NET_QR ? "WIFI:T:WPA;S:CyberFob;P:abcd2345ef;;" : "Home");
    else if (ev[0] == 'a' && sscanf(ev + 1, "%f,%f,%f", &acc[0], &acc[1], &acc[2]) == 3) {}
    else if (ev[0] == 'g' && sscanf(ev + 1, "%f,%f,%f", &gyro[0], &gyro[1], &gyro[2]) == 3) {}
    else if (ev[0] == 'X') fake_host(atoi(ev + 1));
    else if (ev[0] == 'q') snprintf(profile.link[0].url, sizeof profile.link[0].url, "%s", ev + 1), profile_changed();
    else if ((ev[0] == 'd' || ev[0] == 'm') && sscanf(ev + 1, "%d,%d", &x, &y) == 2) {
        ptr.x = x;
        ptr.y = y;
        ptr.down = ev[0] == 'd' || ptr.down;
    } else fprintf(stderr, "bad event: %s\n", ev);
}

int main(int argc, char **argv)
{
    const char *out = NULL, *wav = NULL;
    char *events = NULL;
    float secs = 4;
    int fps = 30;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--out")) out = argv[i + 1];
        else if (!strcmp(argv[i], "--secs")) secs = atof(argv[i + 1]);
        else if (!strcmp(argv[i], "--fps")) fps = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--events")) events = argv[i + 1];
        else if (!strcmp(argv[i], "--wav")) wav = argv[i + 1];
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
    }
    if (argc == 2 && !strcmp(argv[1], "--list")) {
        puts("watchfaces: ultra matrix analog minimal sport california rings typograph modular solar");
        puts("themes: silence apple diag ultra titanium matrix");
        for (int i = 0; i < SFX_COUNT; i++) puts(sound_name(i));
        return 0;
    }
    if (!out) { fprintf(stderr, "usage: fobsim --out file.png|gif|mp4 [--secs N] [--fps N] [--events ...]\n"); return 2; }
    char dir[512];
    snprintf(dir, sizeof dir, "%s", out);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = 0, mkdir(dir, 0755);

    lv_init();
    lv_rand_set_seed(1);
    sound_init(16000);
    static int16_t audio[16000 * 120];
    int audio_n = 0;
    lv_display_t *disp = lv_display_create(S, S);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565_SWAPPED);
    lv_display_set_buffers(disp, fb, NULL, sizeof fb, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_cb);
    slide_on_show(show_slide);
    shell_create();
    fake_phone_init();
    weather_on_net(fake_net);
    shell_battery(82, false);
    shell_set_timeout(30);

    const char *ext = strrchr(out, '.');
    bool png = ext && !strcmp(ext, ".png");
    const char *vf = ext && !strcmp(ext, ".gif") ? "-vf \"split[a][b];[a]palettegen[p];[b][p]paletteuse\""
                     : png                      ? ""
                                                : "-pix_fmt yuv420p";
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - %s '%s'", S, S,
             fps, vf, out);
    FILE *ff = popen(cmd, "w");
    if (!ff) { perror("ffmpeg"); return 1; }

    int frames = (int)lroundf(secs * fps);
    char *save = NULL, *ev = events ? strtok_r(events, " ", &save) : NULL;
    uint32_t now = 0;
    double busy = 0;
    for (int f = 0; f <= frames; f++) {
        uint32_t t = (uint32_t)((double)f * 1000 / fps);
        float dt = (t - now) / 1000.0f, ts = t / 1000.0f;
        lv_tick_inc(t - now);
        now = t;
        while (ev && atof(ev) * 1000 <= now) {
            run_event(strchr(ev, ':') ? strchr(ev, ':') + 1 : ev);
            ev = strtok_r(NULL, " ", &save);
        }
        float sx = shaking ? 2.5f * sinf(ts * 2 * 3.14159f * 7) : 0;
        float wy = walking ? (walk_g ? walk_g : 0.35f) * sinf(ts * 2 * 3.14159f * 1.8f) : 0;
        shell_imu(acc[0] + sx, acc[1] + wy, acc[2], dt > 0 ? dt : 1.0f / fps);
        shell_gyro(gyro[0], gyro[1], gyro[2], dt > 0 ? dt : 1.0f / fps);
        if (boot_hold > 0 && (boot_hold -= dt) <= 0) shell_button_up(FOB_BTN_BOOT);
        fake_mic(dt);
        int64_t local = START + (int64_t)(ts + clock_jump);
        int east = kyiv_offset_min(local - 7200);
        shell_time(local - east * 60, east);
        clock_t c0 = clock();
        lv_timer_handler();
        int want = (int)((int64_t)t * 16000 / 1000) - audio_n;
        if (want > 0 && audio_n + want <= (int)(sizeof audio / 2)) sound_render(audio + audio_n, want), audio_n += want;
        busy += (double)(clock() - c0) / CLOCKS_PER_SEC;
        if (!png || f == frames) {
            to_rgb();
            fwrite(rgb, 1, sizeof rgb, ff);
        }
    }
    if (wav) {
        FILE *f = fopen(wav, "wb");
        uint32_t data = (uint32_t)audio_n * 2, riff = 36 + data, fmt = 16, rate = 16000, bps = 32000;
        uint16_t pcmfmt = 1, ch = 1, align = 2, bits = 16;
        fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&fmt, 4, 1, f);
        fwrite(&pcmfmt, 2, 1, f), fwrite(&ch, 2, 1, f), fwrite(&rate, 4, 1, f), fwrite(&bps, 4, 1, f);
        fwrite(&align, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&data, 4, 1, f);
        fwrite(audio, 2, (size_t)audio_n, f);
        fclose(f);
    }
    printf("%s: %d frames, UI work %.2f ms/frame on this Mac\n", out, frames + 1, busy * 1000 / (frames + 1));
    lint_screen(lv_layer_top());
    if (!seen_n) lint_screen(lv_screen_active());
    printf("lint: glyphs=%d cyr=%d cross=%d%s\n", lint.glyphs, lint.cyr, lint.cross, lint.what);
    printf("status: screen=%s face=%d theme=%d steps=%d goal=%d display=%d asleep=%d timeout=%d muted=%d vol=%.2f icons=%d phone=%s shots=%d %s\n",
           shell_where(), watch_face(), theme_index(), step_count(), step_goal(), power_display_level(), power_asleep(),
           shell_timeout(), shell_muted(), shell_volume(), shell_icons_kept(), *fake_phone_last() ? fake_phone_last() : "-", fake_phone_shots(),
           fake_host_report());
    printf("state: %s\n", shell_state_text());
    return pclose(ff) ? 1 : 0;
}
