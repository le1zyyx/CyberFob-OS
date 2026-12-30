/* WebAssembly host for the web simulator (sim/web/index.html): the page drives time, touch, IMU and buttons. */
#include "fakephone.h"
#include "lvgl.h"
#include "power.h"
#include "shell.h"
#include "slide.h"
#include "sound.h"
#include "step.h"
#include "theme.h"
#include "watch.h"
#include <emscripten.h>
#include <stdio.h>
#include <string.h>

#define S 466

static uint16_t fb[S * S], moving[S * S];
static bool in_motion;
static void show_slide(const slide_frame_t *f) { if ((in_motion = f != NULL)) slide_rows(f, 0, S, moving); }
static struct { bool down; int x, y; } ptr;

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) { (void)a; (void)px; lv_display_flush_ready(d); }

static void read_cb(lv_indev_t *i, lv_indev_data_t *d)
{
    (void)i;
    d->point.x = ptr.x;
    d->point.y = ptr.y;
    d->state = ptr.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

EMSCRIPTEN_KEEPALIVE void sim_init(unsigned seed)
{
    lv_init();
    lv_rand_set_seed(seed);
    lv_display_t *disp = lv_display_create(S, S);
    lv_display_set_buffers(disp, fb, NULL, sizeof fb, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_cb);
    slide_on_show(show_slide);
    shell_create();
    fake_phone_init();
    shell_battery(82, false);
    shell_set_timeout(30);
}

EMSCRIPTEN_KEEPALIVE uint16_t *sim_fb(void) { return in_motion ? moving : fb; }
EMSCRIPTEN_KEEPALIVE void sim_frame(int ms) { lv_tick_inc(ms); lv_timer_handler(); }
EMSCRIPTEN_KEEPALIVE void sim_touch(int x, int y, int down) { ptr.x = x; ptr.y = y; ptr.down = down; }
EMSCRIPTEN_KEEPALIVE void sim_imu(float ax, float ay, float az, float dt) { shell_imu(ax, ay, az, dt); }
EMSCRIPTEN_KEEPALIVE void sim_gyro(float gx, float gy, float gz, float dt) { shell_gyro(gx, gy, gz, dt); }
EMSCRIPTEN_KEEPALIVE int sim_display_on(void) { return power_display_on(); }
EMSCRIPTEN_KEEPALIVE void sim_button(int id) { shell_button(id); }
EMSCRIPTEN_KEEPALIVE void sim_button_up(int id) { shell_button_up(id); }
EMSCRIPTEN_KEEPALIVE void sim_time(double unix_s, int tz_min) { shell_time((int64_t)unix_s, tz_min); }
EMSCRIPTEN_KEEPALIVE void sim_menu(void) { shell_menu(); }
EMSCRIPTEN_KEEPALIVE void sim_home(void) { shell_home(); }
EMSCRIPTEN_KEEPALIVE int sim_open(const char *id) { return shell_open(id); }

/* the pedometer survives a page reload */
EMSCRIPTEN_KEEPALIVE int sim_steps(void) { return step_count(); }
EMSCRIPTEN_KEEPALIVE void sim_steps_restore(int n) { step_init(n, 8000); }
EMSCRIPTEN_KEEPALIVE void sim_steps_reset(void) { step_reset(); }

/* audio: the page's AudioContext pulls the UI sound at its own sample rate */
static int16_t audio_buf[8192];
EMSCRIPTEN_KEEPALIVE void sim_sound_init(int rate) { sound_init(rate); }
EMSCRIPTEN_KEEPALIVE int16_t *sim_audio(int n) { sound_render(audio_buf, n > 8192 ? 8192 : n); return audio_buf; }
EMSCRIPTEN_KEEPALIVE void sim_play(int id) { sound_play(id); }
EMSCRIPTEN_KEEPALIVE int sim_sound_count(void) { return SFX_COUNT; }
EMSCRIPTEN_KEEPALIVE const char *sim_sound_name(int i) { return sound_name(i); }
EMSCRIPTEN_KEEPALIVE void sim_volume(float v) { sound_set_volume(v); }
EMSCRIPTEN_KEEPALIVE float sim_get_volume(void) { return sound_volume(); }
EMSCRIPTEN_KEEPALIVE void sim_mute(int on) { sound_mute(on != 0); }
EMSCRIPTEN_KEEPALIVE int sim_get_mute(void) { return sound_muted(); }

EMSCRIPTEN_KEEPALIVE void sim_set_face(int f) { watch_set_face(f, true); }
EMSCRIPTEN_KEEPALIVE int sim_face(void) { return watch_face(); }
EMSCRIPTEN_KEEPALIVE void sim_set_menu_style(int style) { shell_set_menu_style(style); }
EMSCRIPTEN_KEEPALIVE int sim_menu_style(void) { return shell_menu_style(); }
EMSCRIPTEN_KEEPALIVE void sim_set_theme(int t) { shell_set_theme(t); }
EMSCRIPTEN_KEEPALIVE int sim_theme(void) { return theme_index(); }
EMSCRIPTEN_KEEPALIVE void sim_set_timeout(int s) { shell_set_timeout(s); }
EMSCRIPTEN_KEEPALIVE int sim_timeout(void) { return shell_timeout(); }

/* the fake iPhone: 'L' link 0/1/2, 'N' notification, 'C' call 1/0, 'M' music 1/0; 'X' the fake computer 0/1/2 */
EMSCRIPTEN_KEEPALIVE void sim_phone(int kind, int arg)
{
    if (kind == 'X') fake_host(arg);
    else fake_phone((char)kind, arg);
}
EMSCRIPTEN_KEEPALIVE const char *sim_phone_last(void) { return fake_phone_last(); }
EMSCRIPTEN_KEEPALIVE const char *sim_host_report(void) { return fake_host_report(); }
EMSCRIPTEN_KEEPALIVE int sim_phone_shots(void) { return fake_phone_shots(); }

EMSCRIPTEN_KEEPALIVE const char *sim_status(void)
{
    static char buf[512];
    snprintf(buf, sizeof buf,
             "{\"screen\":\"%s\",\"face\":%d,\"theme\":%d,\"steps\":%d,\"goal\":%d,\"display\":%d,\"asleep\":%s,"
             "\"timeout\":%d,\"muted\":%s,\"volume\":%.2f,\"phone\":\"%s\",\"host\":\"%s\",\"state\":\"%s\"}",
             shell_where(), watch_face(), theme_index(), step_count(), step_goal(), power_display_level(),
             power_asleep() ? "true" : "false", shell_timeout(), sound_muted() ? "true" : "false", sound_volume(),
             fake_phone_last(), fake_host_report(), shell_state_text());
    return buf;
}
