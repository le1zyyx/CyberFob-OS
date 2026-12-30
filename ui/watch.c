#include "watch.h"
#include "battery.h"
#include "power.h"
#include "shell.h"
#include "slide.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SCR 466
#define CX (SCR / 2)
#define FACES 5

static const char *const WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* ---------- matrix rain ---------- */
#define RAIN_COLS 33
typedef struct { float y, speed; int len; } drop_t;
static struct { drop_t d[RAIN_COLS]; uint32_t seed; } rain;

static uint32_t rnd(void)
{
    rain.seed ^= rain.seed << 13, rain.seed ^= rain.seed >> 17, rain.seed ^= rain.seed << 5;
    return rain.seed;
}

static void rain_reset(void)
{
    if (!rain.seed) rain.seed = 0x51ED270Bu;
    for (int i = 0; i < RAIN_COLS; i++)
        rain.d[i] = (drop_t){.y = -(float)(rnd() % 28), .speed = .35f + (rnd() % 100) / 70.0f, .len = 5 + (int)(rnd() % 10)};
}

/* ---------- the faces ---------- */
static struct {
    lv_obj_t *tv, *tile[FACES], *dot[FACES];
    lv_obj_t *cy_time, *cy_sec, *cy_date, *cy_bat, *cy_steps, *cy_arc, *cy_head;
    lv_obj_t *mx_canvas, *mx_time, *mx_date, *mx_arc, *mx_bat;
    lv_draw_buf_t *mx_buf;
    lv_obj_t *an_hands[3], *an_ticks[60], *an_date, *an_bat_arc, *an_step_arc, *an_bat, *an_step, *an_cap;
    lv_point_precise_t an_pts[3][2], an_tick_pts[60][2];
    lv_obj_t *mn_time, *mn_date, *mn_bat, *mn_arc, *mn_brand;
    lv_obj_t *sp_time, *sp_date, *sp_steps, *sp_goal, *sp_bat, *sp_ring[2];
    lv_timer_t *timer;
    int face, last_sec, last_min, last_steps, last_bat, last_power, frame;
} w;

static void tick(lv_timer_t *t);
static void rain_step(void);
static void analog_tick(void);

static lv_obj_t *label(lv_obj_t *p, const lv_font_t *font, uint32_t color, const char *text, int dx, int dy)
{
    lv_obj_t *l = th_text(p, font, color, text);
    lv_obj_align(l, LV_ALIGN_CENTER, dx, dy);
    return l;
}

static lv_obj_t *arc(lv_obj_t *p, int size, int width, uint32_t ink, int from, int span, int dx, int dy)
{
    lv_obj_t *a = lv_arc_create(p);
    lv_obj_set_size(a, size, size);
    lv_obj_align(a, LV_ALIGN_CENTER, dx, dy);
    lv_arc_set_range(a, 0, 100);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_rotation(a, (uint16_t)from);
    lv_arc_set_angles(a, 0, span);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(ink), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(th->faint), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_40, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    return a;
}

/* 01: Cyberpunk Digital */
static void build_cyber(lv_obj_t *t)
{
    w.cy_head = label(t, th->tiny ? th->tiny : th->small, th->accent, "CYBERFOB", 0, -158);
    lv_obj_set_style_text_letter_space(w.cy_head, 10, 0);
    w.cy_time = label(t, th->digits, th->text, "00:00", 0, -54);
    lv_obj_set_style_text_letter_space(w.cy_time, 3, 0);
    w.cy_sec = label(t, th->body, th->accent, ":00", 0, 14);
    w.cy_date = label(t, th->small, th->dim, "", 0, 50);
    w.cy_arc = arc(t, 404, 7, th->accent, 135, 270, 0, 0);
    w.cy_bat = label(t, th->tiny_bold ? th->tiny_bold : th->small, th->text, "", 0, 118);
    w.cy_steps = label(t, th->small, th->dim, "", 0, 152);
}

/* 02: Matrix Rain */
static void build_matrix(lv_obj_t *t)
{
    w.mx_canvas = lv_canvas_create(t);
    lv_obj_set_size(w.mx_canvas, SCR, SCR);
    lv_obj_center(w.mx_canvas);
    w.mx_buf = lv_draw_buf_create(SCR, SCR, lv_display_get_color_format(NULL), 0);
    LV_ASSERT_MALLOC(w.mx_buf);
    lv_canvas_set_draw_buf(w.mx_canvas, w.mx_buf);
    rain_reset();
    if (w.mx_buf) memset(w.mx_buf->data, 0, (size_t)w.mx_buf->header.stride * SCR);
    lv_obj_t *plate = th_box(t, CX - 180, CX - 108, 360, 178, 24, 0x000000);
    lv_obj_set_style_bg_opa(plate, LV_OPA_50, 0);
    lv_obj_add_flag(plate, LV_OBJ_FLAG_IGNORE_LAYOUT);
    w.mx_date = label(t, th->small, 0x39FF14, "", 0, -96);
    w.mx_time = label(t, th->digits, 0xE8FFF2, "00:00", 0, -6);
    w.mx_bat = label(t, th->small, 0x39FF14, "", 0, 50);
    lv_obj_set_style_text_letter_space(w.mx_time, 2, 0);
    lv_obj_set_style_shadow_width(w.mx_time, 18, 0);
    lv_obj_set_style_shadow_color(w.mx_time, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_shadow_opa(w.mx_time, LV_OPA_30, 0);
}

/* 03: Analog Chronograph */
static void build_analog(lv_obj_t *t)
{
    for (int i = 0; i < 60; i++) {
        float a = i * 6.0f * 3.14159265f / 180.0f, r0 = i % 5 ? 197 : 190, r1 = 206;
        w.an_tick_pts[i][0] = (lv_point_precise_t){CX + sinf(a) * r0, CX - cosf(a) * r0};
        w.an_tick_pts[i][1] = (lv_point_precise_t){CX + sinf(a) * r1, CX - cosf(a) * r1};
        w.an_ticks[i] = lv_line_create(t);
        lv_line_set_points(w.an_ticks[i], w.an_tick_pts[i], 2);
        lv_obj_set_style_line_width(w.an_ticks[i], i % 5 ? 1 : 3, 0);
        lv_obj_set_style_line_color(w.an_ticks[i], lv_color_hex(i % 5 ? th->faint : th->dim), 0);
        lv_obj_set_style_line_rounded(w.an_ticks[i], true, 0);
    }
    w.an_date = label(t, th->small, th->dim, "", 0, -96);
    w.an_cap = th_box(t, CX - 7, CX - 7, 14, 14, LV_RADIUS_CIRCLE, th->accent);
    w.an_hands[0] = lv_line_create(t);
    w.an_hands[1] = lv_line_create(t);
    w.an_hands[2] = lv_line_create(t);
    const int widths[3] = {8, 5, 2};
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_line_width(w.an_hands[i], widths[i], 0);
        lv_obj_set_style_line_color(w.an_hands[i], lv_color_hex(i == 2 ? th->accent : th->text), 0);
        lv_obj_set_style_line_rounded(w.an_hands[i], true, 0);
        lv_line_set_points(w.an_hands[i], w.an_pts[i], 2);
    }
    w.an_bat_arc = w.an_step_arc = NULL;
    w.an_bat = label(t, th->tiny ? th->tiny : th->small, th->dim, "", -86, 132);
    w.an_step = label(t, th->tiny ? th->tiny : th->small, th->dim, "", 86, 132);
}

/* 04: Minimalist Pure */
static void build_minimal(lv_obj_t *t)
{
    w.mn_brand = label(t, th->tiny ? th->tiny : th->small, th->faint, "CYBERFOB", 0, -176);
    lv_obj_set_style_text_letter_space(w.mn_brand, 8, 0);
    w.mn_time = label(t, th->digits, th->text, "00:00", 0, -10);
    lv_obj_set_style_text_letter_space(w.mn_time, 1, 0);
    w.mn_date = label(t, th->small, th->dim, "", 0, 78);
    w.mn_arc = arc(t, 410, 3, th->text, 135, 270, 0, 0);
    lv_obj_set_style_arc_opa(w.mn_arc, LV_OPA_60, LV_PART_INDICATOR);
    w.mn_bat = label(t, th->small, th->dim, "", 0, 150);
}

/* 05: Sport Telemetry */
static void build_sport(lv_obj_t *t)
{
    /* the 96 px digits are wider than any inner ring: one progress ring, the time and the count inside it */
    w.sp_ring[1] = arc(t, 404, 12, th->accent, 0, 360, 0, 0);
    w.sp_ring[0] = NULL;
    w.sp_time = label(t, th->digits, th->text, "00:00", 0, -46);
    lv_obj_set_style_text_letter_space(w.sp_time, 1, 0);
    w.sp_date = label(t, th->small, th->dim, "", 0, 14);
    w.sp_steps = label(t, th->digits, th->text, "0", 0, 84);
    w.sp_goal = label(t, th->tiny ? th->tiny : th->small, th->dim, "", 0, 142);
    w.sp_bat = label(t, th->small, th->accent, "", 0, -150);
}

static void (*const build[FACES])(lv_obj_t *) = {build_cyber, build_matrix, build_analog, build_minimal, build_sport};
int watch_faces(void) { return FACES; }
const char *watch_face_name(int i)
{
    static const char *const names[FACES] = {"Cyberpunk", "Matrix", "Analog", "Minimal", "Sport"};
    return i >= 0 && i < FACES ? names[i] : "";
}

static void face_tap(lv_event_t *e)
{
    (void)e;
    bool dark = !power_display_on();
    power_wake();
    if (dark) return; /* the tap that wakes the screen does nothing else */
    shell_menu();
}

static void on_tile(lv_event_t *e)
{
    (void)e;
    lv_obj_t *a = lv_tileview_get_tile_active(w.tv);
    for (int i = 0; i < FACES; i++) {
        bool on = a == w.tile[i];
        lv_obj_set_style_bg_opa(w.dot[i], on ? LV_OPA_COVER : LV_OPA_30, 0);
        lv_obj_set_style_bg_color(w.dot[i], lv_color_hex(on ? th->text : th->dim), 0);
        if (on && w.face != i) w.face = i;
    }
    watch_update();
}

static void build_faces(void)
{
    lv_obj_t *scr = lv_obj_get_parent(w.tv);
    w.cy_time = w.cy_sec = w.cy_date = w.cy_bat = w.cy_steps = w.cy_arc = w.cy_head = NULL;
    w.mx_canvas = w.mx_time = w.mx_date = w.mx_arc = w.mx_bat = NULL;
    w.mx_buf = NULL;
    memset(w.an_hands, 0, sizeof w.an_hands);
    w.an_date = w.an_bat_arc = w.an_step_arc = w.an_bat = w.an_step = w.an_cap = NULL;
    w.mn_time = w.mn_date = w.mn_bat = w.mn_arc = w.mn_brand = NULL;
    w.sp_time = w.sp_date = w.sp_steps = w.sp_goal = w.sp_bat = NULL;
    w.sp_ring[0] = w.sp_ring[1] = NULL;
    for (int i = 0; i < FACES; i++) w.tile[i] = lv_tileview_add_tile(w.tv, (uint8_t)i, 0, i == 0 ? LV_DIR_RIGHT : i == FACES - 1 ? LV_DIR_LEFT : LV_DIR_LEFT | LV_DIR_RIGHT);
    for (int i = 0; i < FACES; i++) {
        build[i](w.tile[i]);
        th_screen(w.tile[i]); /* a page has its own background: it moves as a picture */
        lv_obj_remove_flag(w.tile[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(w.tile[i], LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_flag(w.tile[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(w.tile[i], face_tap, LV_EVENT_CLICKED, NULL);
        w.dot[i] = th_box(scr, CX - 22 + i * 11, 422, 6, 6, LV_RADIUS_CIRCLE, th->dim);
        lv_obj_add_flag(w.dot[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_style_bg_opa(w.dot[i], LV_OPA_30, 0);
    }
    lv_obj_set_style_bg_opa(w.dot[w.face], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(w.dot[w.face], lv_color_hex(th->text), 0);
}

void watch_create(lv_obj_t *scr)
{
    w.tv = lv_tileview_create(scr);
    lv_obj_set_size(w.tv, SCR, SCR);
    lv_obj_center(w.tv);
    lv_obj_set_style_bg_opa(w.tv, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(w.tv, 0, 0);
    lv_obj_set_style_pad_all(w.tv, 0, 0);
    lv_obj_remove_flag(w.tv, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scrollbar_mode(w.tv, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(w.tv, on_tile, LV_EVENT_VALUE_CHANGED, NULL);
    build_faces();
    slide_pages(w.tv, w.tile, FACES);
    w.last_sec = w.last_min = w.last_steps = w.last_power = -1, w.last_bat = -2; /* new labels: fill them all */
    lv_tileview_set_tile_by_index(w.tv, (uint32_t)w.face, 0, LV_ANIM_OFF);
    watch_update();
    if (w.timer) lv_timer_delete(w.timer);
    w.timer = lv_timer_create(tick, 33, NULL);
}

int watch_face(void) { return w.face; }

void watch_set_face(int i, bool anim)
{
    if (i < 0 || i >= FACES || !w.tv) return;
    w.face = i;
    lv_tileview_set_tile_by_index(w.tv, (uint32_t)i, 0, anim ? LV_ANIM_ON : LV_ANIM_OFF);
    watch_update();
}

static void fmt_num(char *out, size_t n, int v)
{
    char raw[16];
    snprintf(raw, sizeof raw, "%d", v);
    int len = (int)strlen(raw), k = 0;
    for (int i = 0; i < len && k < (int)n - 1; i++) {
        if (i && (len - i) % 3 == 0 && k < (int)n - 2) out[k++] = ' ';
        out[k++] = raw[i];
    }
    out[k] = 0;
}

static void analog_tick(void)
{
    int64_t local = shell_local_time();
    time_t now = (time_t)local;
    struct tm tm;
    gmtime_r(&now, &tm);
    int ms = (int)(lv_tick_get() % 1000);
    float sec = tm.tm_sec + ms / 1000.0f;
    float mins = tm.tm_min + sec / 60.0f;
    float hour = (tm.tm_hour % 12) + mins / 60.0f;
    float ang[3] = {hour * 30.0f, mins * 6.0f, sec * 6.0f};
    const float len[3] = {80, 118, 132}, tail[3] = {14, 18, 30};
    for (int i = 0; i < 3; i++) {
        if (!w.an_hands[i]) continue;
        float a = ang[i] * 3.14159265f / 180.0f, s = sinf(a), c = -cosf(a);
        w.an_pts[i][0] = (lv_point_precise_t){CX - s * tail[i], CX - c * tail[i]};
        w.an_pts[i][1] = (lv_point_precise_t){CX + s * len[i], CX + c * len[i]};
        lv_line_set_points(w.an_hands[i], w.an_pts[i], 2);
    }
}

static void rain_cell(uint8_t *base, int stride, int x, int y, int wpx, int hpx, uint16_t c)
{
    if (x < 0 || y < 0 || x + wpx > SCR || y + hpx > SCR) return;
    for (int j = 0; j < hpx; j++) {
        uint16_t *row = (uint16_t *)(base + (size_t)(y + j) * stride) + x;
        for (int i = 0; i < wpx; i++) row[i] = c;
    }
}

/* the canvas has the display's byte order, so drawing it is a plain copy */
static uint16_t rain_px(uint16_t c)
{
    return w.mx_buf->header.cf == LV_COLOR_FORMAT_RGB565_SWAPPED ? (uint16_t)(c << 8 | c >> 8) : c;
}

static void rain_step(void)
{
    if (!w.mx_buf || !w.mx_canvas) return;
    uint8_t *base = w.mx_buf->data;
    int stride = w.mx_buf->header.stride;
    /* fade by half: the trails disappear. Only the 8 px of each column that have drops, and black stays as it is */
    for (int y = 0; y < SCR; y++) {
        uint16_t *row = (uint16_t *)(base + (size_t)y * stride);
        for (int x0 = 3; x0 + 8 <= SCR; x0 += 14)
            for (int x = x0; x < x0 + 8; x++)
                if (row[x]) row[x] = rain_px((uint16_t)((rain_px(row[x]) >> 1) & 0x7BEF));
    }
    uint16_t head = rain_px(lv_color_to_u16(lv_color_hex(0xE8FFF2)));
    uint16_t body = rain_px(lv_color_to_u16(lv_color_hex(0x39FF14)));
    uint16_t dim = rain_px(lv_color_to_u16(lv_color_hex(0x0E7A2E)));
    for (int i = 0; i < RAIN_COLS; i++) {
        drop_t *d = &rain.d[i];
        d->y += d->speed;
        if (d->y > 36) d->y = -(float)(rnd() % 20), d->speed = .35f + (rnd() % 100) / 70.0f, d->len = 5 + (int)(rnd() % 10);
        int x = i * 14 + 3;
        int y0 = (int)(d->y * 14.0f);
        rain_cell(base, stride, x, y0, 8, 9, head);
        for (int k = 1; k < d->len; k++) rain_cell(base, stride, x, y0 - k * 14, 8, 9, k < 3 ? body : dim);
    }
    lv_obj_invalidate(w.mx_canvas);
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (!power_display_on() || lv_screen_active() != lv_obj_get_parent(w.tv) || slide_moving()) return;
    lv_obj_t *a = lv_tileview_get_tile_active(w.tv);
    if (a == w.tile[2]) analog_tick();
    if (a == w.tile[1] && (++w.frame % 3) == 0) rain_step();
    watch_update();
}

void watch_refresh(void) { w.last_min = -1; watch_update(); }

void watch_update(void)
{
    if (!w.tv) return;
    int64_t local = shell_local_time();
    time_t now = (time_t)local;
    struct tm tm;
    gmtime_r(&now, &tm);
    int min = tm.tm_hour * 60 + tm.tm_min;
    if (w.cy_sec && tm.tm_sec != w.last_sec) lv_label_set_text_fmt(w.cy_sec, ":%02d", tm.tm_sec), w.last_sec = tm.tm_sec;
    int steps = shell_steps();
    int bat = shell_battery_level(NULL);
    int power = shell_battery_state();
    if (min == w.last_min && steps == w.last_steps && bat == w.last_bat && power == w.last_power) return;
    bool newmin = min != w.last_min;
    w.last_min = min, w.last_steps = steps, w.last_bat = bat, w.last_power = power;
    char charge[24]; /* "82%", with a bolt on the charger; "--" until the power chip answers */
    if (bat < 0) snprintf(charge, sizeof charge, "--");
    else snprintf(charge, sizeof charge, "%d%%%s", bat, power != BAT_NORMAL ? " " LV_SYMBOL_CHARGE : "");
    char hm[8], date[40], num[24];
    snprintf(hm, sizeof hm, "%02d:%02d", tm.tm_hour, tm.tm_min);
    if (!shell_clock_is_sure()) snprintf(date, sizeof date, "Time may be wrong");
    else snprintf(date, sizeof date, "%s %d %s", WD[tm.tm_wday], tm.tm_mday, MON[tm.tm_mon]);
    fmt_num(num, sizeof num, steps);
    char s[48];
    if (w.cy_time) {
        lv_label_set_text(w.cy_time, hm);
        lv_label_set_text(w.cy_date, th_label(date));
        snprintf(s, sizeof s, "Battery %s", charge);
        lv_label_set_text(w.cy_bat, th_label(s));
        snprintf(s, sizeof s, "Steps %s", num);
        lv_label_set_text(w.cy_steps, th_label(s));
        if (bat >= 0) lv_arc_set_value(w.cy_arc, bat);
    }
    if (w.mx_time) {
        lv_label_set_text(w.mx_time, hm);
        lv_label_set_text(w.mx_date, th_label(date));
        lv_label_set_text(w.mx_bat, charge);
    }
    if (w.an_date) {
        lv_label_set_text(w.an_date, th_label(date));
        lv_label_set_text_fmt(w.an_bat, "BAT %s", charge);
        lv_label_set_text_fmt(w.an_step, "STEPS %d", steps);
    }
    if (w.mn_time) {
        lv_label_set_text(w.mn_time, hm);
        lv_label_set_text(w.mn_date, th_label(date));
        lv_label_set_text(w.mn_bat, charge);
        if (bat >= 0) lv_arc_set_value(w.mn_arc, bat);
    }
    if (w.sp_time) {
        lv_label_set_text(w.sp_time, hm);
        lv_label_set_text(w.sp_date, th_label(date));
        lv_label_set_text_fmt(w.sp_steps, "%d", steps);
        int goal = shell_steps_goal() > 0 ? shell_steps_goal() : 8000;
        fmt_num(num, sizeof num, goal);
        snprintf(s, sizeof s, "of %s steps", num);
        lv_label_set_text(w.sp_goal, th_label(s));
        int pct = steps * 100 / goal;
        lv_arc_set_value(w.sp_ring[1], pct > 100 ? 100 : pct);
        lv_label_set_text(w.sp_bat, charge);
    }
    if (newmin) analog_tick();
}

void watch_rebuild(void)
{
    if (!w.tv) return;
    lv_obj_t *scr = lv_obj_get_parent(w.tv);
    if (w.timer) lv_timer_delete(w.timer), w.timer = NULL;
    for (int i = 0; i < FACES; i++) lv_obj_delete(w.dot[i]);
    lv_obj_delete(w.tv);
    if (w.mx_buf) lv_draw_buf_destroy(w.mx_buf), w.mx_buf = NULL;
    w.tv = NULL;
    watch_create(scr);
}

void watch_picture(int face, int theme, lv_draw_buf_t *out)
{
    static __typeof__(w) real;
    int was = theme_index();
    uint32_t bg = th->bg;
    lv_draw_buf_t *full = lv_draw_buf_create(SCR, SCR, LV_COLOR_FORMAT_RGB565, 0);
    if (!full) { lv_draw_buf_clear(out, NULL); return; }
    real = w;
    memset(&w, 0, sizeof w); /* a face of its own, beside the live ones */
    w.last_sec = w.last_min = w.last_steps = w.last_power = -1, w.last_bat = -2;
    theme_select(theme);
    lv_obj_t *page = w.tv = lv_obj_create(NULL);
    th_screen(page);
    build[face](page);
    watch_update();
    for (int i = 0; i < 40 && w.mx_buf; i++) rain_step(); /* some rain */
    lv_snapshot_take_to_draw_buf(page, LV_COLOR_FORMAT_RGB565, full);
    theme_select(was);
    th_screen(page); /* the dot grid is one for all: draw this theme's again */
    lv_obj_delete(page);
    if (w.mx_buf) lv_draw_buf_destroy(w.mx_buf);
    w = real;
    if (w.mx_buf) rain_reset();
    int n = (int)out->header.w;
    uint32_t in = full->header.stride / 2, os = out->header.stride / 2;
    const uint16_t *src = (const uint16_t *)full->data;
    uint16_t *dst = (uint16_t *)out->data, back = lv_color_to_u16(lv_color_hex(bg)), rim = lv_color_to_u16(lv_color_hex(th->faint));
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int dx = 2 * x + 1 - n, dy = 2 * y + 1 - n, d = dx * dx + dy * dy;
            uint16_t *o = &dst[(uint32_t)y * os + (uint32_t)x];
            if (d > (n - 4) * (n - 4)) { *o = d > n * n ? back : rim; continue; }
            const uint16_t *p = &src[(uint32_t)y * 2 * in + (uint32_t)x * 2];
            uint32_t r = 0, g = 0, b = 0; /* the mean of four */
            for (int k = 0; k < 4; k++) {
                uint16_t c = p[(k & 1) + (k >> 1) * in];
                r += c >> 11, g += c >> 5 & 63, b += c & 31;
            }
            *o = (uint16_t)((r + 2) / 4 << 11 | (g + 2) / 4 << 5 | (b + 2) / 4);
        }
    lv_draw_buf_destroy(full);
}
