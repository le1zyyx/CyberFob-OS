/* The watchfaces: their pages, what they show, and the first five of them; the others are in faces.c.
   Each has its own letters and layout, the colours come from the theme. */
#include "watch.h"
#include "battery.h"
#include "extra.h"
#include "faces.h"
#include "game.h"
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
#define OWN 5 /* the faces of this file */
#define FACES (OWN + FX_COUNT)
#define PI 3.14159265f
#define GREEN 0x30D158
#define AMBER 0xFF9F0A
#define RED 0xFF453A

LV_FONT_DECLARE(font_face_120) LV_FONT_DECLARE(font_face_144) LV_FONT_DECLARE(font_face_190)
LV_FONT_DECLARE(font_apple_20) LV_FONT_DECLARE(font_apple_28) LV_FONT_DECLARE(font_diag_20) LV_FONT_DECLARE(font_diag_96)
#define SMALL (&font_apple_20)
#define BODY (&font_apple_28)

enum { FACE_ULTRA, FACE_MATRIX, FACE_ANALOG, FACE_MINIMAL, FACE_SPORT }; /* the numbers are saved in flash */

static const char *const WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const DAY[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *const MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *const MONTH[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};

typedef struct { lv_obj_t *ring, *num; } gauge_t;
typedef struct { float hour, min, sec; } hands_t; /* degrees */

static struct {
    lv_obj_t *tv, *tile[FACES], *dot[FACES];
    struct { lv_obj_t *bezel, *time, *date; gauge_t bat, steps, alarm; int lit; } ul;
    struct { lv_obj_t *canvas, *time, *date, *bat; lv_draw_buf_t *buf; } mx;
    struct { lv_obj_t *dial, *hands, *day, *note; lv_draw_buf_t *buf; gauge_t bat, steps; hands_t at; } an;
    struct { lv_obj_t *time, *date, *bat; } mn;
    struct { lv_obj_t *ring, *hour, *min, *wd, *day, *bat, *steps, *note; } sp;
    lv_timer_t *timer;
    time_t last_time;
    int face, last_min, last_steps, last_bat, last_power, last_alarm, frame;
    uint32_t dots_at;
} w;

static void tick(lv_timer_t *t);

/* ---------- shared parts ---------- */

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
    lv_arc_set_rotation(a, (uint16_t)from);
    lv_arc_set_bg_angles(a, 0, (uint16_t)span);
    lv_arc_set_value(a, 0);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(ink), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(game_mix(ink, th->bg, 22)), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    return a;
}

static gauge_t gauge(lv_obj_t *p, int size, int width, uint32_t ink, int dx, int dy)
{
    return (gauge_t){.ring = arc(p, size, width, ink, 135, 270, dx, dy), .num = label(p, SMALL, th->text, "", dx, dy)};
}

static void gauge_ink(gauge_t *g, uint32_t ink)
{
    lv_obj_set_style_arc_color(g->ring, lv_color_hex(ink), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g->ring, lv_color_hex(game_mix(ink, th->bg, 22)), LV_PART_MAIN);
}

static lv_obj_t *layer(lv_obj_t *p, lv_event_cb_t draw) /* an empty object that draws by itself */
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}

/* a line along the radius, from r0 to r1; deg clockwise from 12 */
static void ray(lv_layer_t *l, int ox, int oy, float deg, float r0, float r1, int width, uint32_t ink, lv_opa_t opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    float s = sinf(deg * PI / 180), c = -cosf(deg * PI / 180);
    d.p1 = (lv_point_precise_t){(lv_value_precise_t)lroundf(ox + s * r0), (lv_value_precise_t)lroundf(oy + c * r0)};
    d.p2 = (lv_point_precise_t){(lv_value_precise_t)lroundf(ox + s * r1), (lv_value_precise_t)lroundf(oy + c * r1)};
    int m = width / 2 + 2;
    lv_area_t box = {(int32_t)LV_MIN(d.p1.x, d.p2.x) - m, (int32_t)LV_MIN(d.p1.y, d.p2.y) - m, (int32_t)LV_MAX(d.p1.x, d.p2.x) + m, (int32_t)LV_MAX(d.p1.y, d.p2.y) + m};
    if (box.x2 < l->_clip_area.x1 || box.x1 > l->_clip_area.x2 || box.y2 < l->_clip_area.y1 || box.y1 > l->_clip_area.y2) return; /* most of the 60 marks, each second */
    d.width = width, d.color = lv_color_hex(ink), d.opa = opa;
    d.round_start = d.round_end = width > 3;
    lv_draw_line(l, &d);
}

/* redraw only the boxes along a ray, not the square around it */
void fx_dirty_ray(lv_obj_t *o, float deg, float r0, float r1, int width)
{
    float s = sinf(deg * PI / 180), c = -cosf(deg * PI / 180);
    int n = (int)((r1 - r0) / 50) + 1;
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    for (int i = 0; i < n; i++) {
        float a = r0 + (r1 - r0) * i / n, b = r0 + (r1 - r0) * (i + 1) / n;
        float xa = CX + s * a, xb = CX + s * b, ya = CX + c * a, yb = CX + c * b;
        int m = width / 2 + 3;
        lv_area_t box = {at.x1 + (int)fminf(xa, xb) - m, at.y1 + (int)fminf(ya, yb) - m, at.x1 + (int)fmaxf(xa, xb) + m, at.y1 + (int)fmaxf(ya, yb) + m};
        lv_obj_invalidate_area(o, &box);
    }
}

/* ---------- Ultra: seconds round the rim, the time, three gauges ---------- */

static void ultra_bezel(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t at;
    lv_obj_get_coords(lv_event_get_target_obj(e), &at);
    for (int i = 0; i < 60; i++) {
        bool five = i % 5 == 0, on = i <= w.ul.lit;
        uint32_t ink = on ? th->accent : game_mix(th->text, th->bg, five ? 60 : 24);
        ray(l, at.x1 + CX, at.y1 + CX, i * 6.0f, five ? 203 : 210, 224, five ? 5 : 3, ink, LV_OPA_COVER);
    }
}

static void ultra_second(int sec)
{
    int was = w.ul.lit;
    if (sec == was) return;
    w.ul.lit = sec;
    if (sec == was + 1) fx_dirty_ray(w.ul.bezel, sec * 6.0f, 200, 226, 6);
    else lv_obj_invalidate(w.ul.bezel);
}

static void build_ultra(lv_obj_t *t)
{
    w.ul.lit = -1;
    w.ul.bezel = layer(t, ultra_bezel);
    w.ul.date = label(t, BODY, th->accent, "", 0, -114);
    w.ul.time = label(t, &font_face_120, th->text, "", 0, -34);
    static const char *const names[3] = {"Battery", "Steps", "Alarm"};
    gauge_t *g[3] = {&w.ul.bat, &w.ul.steps, &w.ul.alarm};
    for (int i = 0; i < 3; i++) {
        *g[i] = gauge(t, 86, 8, i == 0 ? GREEN : th->accent, (i - 1) * 108, 76);
        label(t, SMALL, th->dim, names[i], (i - 1) * 108, 134);
    }
}

/* ---------- Matrix: falling glyphs, mirrored as in the film, dark behind the time ---------- */

#define RAIN_W 14
#define RAIN_H 18
#define RAIN_COLS 33
#define RAIN_ROWS 26
#define RAIN_LEVELS 12
static const char rain_set[] = "0123456789Z:=*+<>|X-";
#define RAIN_SET ((int)sizeof rain_set - 1)
typedef struct { float y, speed; int len; } drop_t;
static struct {
    drop_t d[RAIN_COLS];
    uint8_t glyph[RAIN_ROWS][RAIN_COLS], shown[RAIN_ROWS][RAIN_COLS]; /* shown: the level on the canvas */
    uint8_t mask[RAIN_SET][RAIN_H][RAIN_W]; /* 0..15 */
    uint16_t ink[RAIN_LEVELS][16];
    uint32_t seed;
    bool ready;
} rain;

static uint32_t rnd(void)
{
    rain.seed ^= rain.seed << 13, rain.seed ^= rain.seed >> 17, rain.seed ^= rain.seed << 5;
    return rain.seed;
}

static void rain_drop(drop_t *d, int above)
{
    *d = (drop_t){.y = -(float)(rnd() % (uint32_t)above), .speed = .3f + (rnd() % 100) / 180.0f, .len = 7 + (int)(rnd() % 13)};
}

static void rain_glyphs(lv_obj_t *t) /* once: the letters as masks */
{
    lv_draw_buf_t *b = lv_draw_buf_create(RAIN_W, RAIN_H, LV_COLOR_FORMAT_RGB565, 0);
    if (!b) return;
    lv_obj_t *c = lv_canvas_create(t);
    lv_canvas_set_draw_buf(c, b);
    for (int g = 0; g < RAIN_SET; g++) {
        char s[2] = {rain_set[g], 0};
        lv_canvas_fill_bg(c, lv_color_black(), LV_OPA_COVER);
        lv_layer_t l;
        lv_canvas_init_layer(c, &l);
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.font = &font_diag_20, d.color = lv_color_white(), d.text = s, d.align = LV_TEXT_ALIGN_CENTER;
        int up = (lv_font_get_line_height(d.font) - RAIN_H) / 2;
        lv_area_t a = {0, -up, RAIN_W - 1, RAIN_H + up};
        lv_draw_label(&l, &d, &a);
        lv_canvas_finish_layer(c, &l);
        for (int y = 0; y < RAIN_H; y++)
            for (int x = 0; x < RAIN_W; x++)
                rain.mask[g][y][RAIN_W - 1 - x] = (uint8_t)((((const uint16_t *)(b->data + (size_t)y * b->header.stride))[x] >> 5 & 63) >> 2);
    }
    lv_obj_delete(c);
    lv_draw_buf_destroy(b);
    rain.ready = true;
}

static void rain_reset(void)
{
    if (!rain.seed) rain.seed = 0x51ED270Bu;
    for (int i = 0; i < RAIN_COLS; i++) rain_drop(&rain.d[i], 12), rain.d[i].y += rnd() % 34; /* already raining */
    for (int r = 0; r < RAIN_ROWS; r++)
        for (int c = 0; c < RAIN_COLS; c++) rain.glyph[r][c] = (uint8_t)(rnd() % (uint32_t)RAIN_SET);
    memset(rain.shown, 0, sizeof rain.shown);
    bool swapped = w.mx.buf && w.mx.buf->header.cf == LV_COLOR_FORMAT_RGB565_SWAPPED; /* the canvas is drawn by a plain copy */
    for (int k = 0; k < RAIN_LEVELS; k++) { /* 0 is dark, the last one is the head: pale, not white */
        uint32_t full = k == RAIN_LEVELS - 1 ? 0xA9D9B8 : game_mix(0x3FA766, 0, 4 + 84 * k / (RAIN_LEVELS - 2));
        for (int a = 0; a < 16; a++) {
            uint16_t c = lv_color_to_u16(lv_color_hex(game_mix(full, 0, a * 100 / 15)));
            rain.ink[k][a] = !k ? 0 : swapped ? (uint16_t)(c << 8 | c >> 8) : c;
        }
    }
}

static int rain_most(int r, int c) /* how bright a cell may be: the time needs a calm place */
{
    float x = fabsf((c + .5f) * RAIN_W + 2 - CX) / 176, y = fabsf((r + .5f) * RAIN_H - 1 - CX) / 92;
    float d = fmaxf(x, y);
    return d < 1 ? 1 : d < 1.12f ? 3 : d < 1.25f ? 6 : RAIN_LEVELS - 1;
}

static void rain_step(void)
{
    if (!w.mx.buf || !rain.ready) return;
    for (int c = 0; c < RAIN_COLS; c++) {
        drop_t *d = &rain.d[c];
        d->y += d->speed;
        if (d->y - d->len > RAIN_ROWS) rain_drop(d, 12);
        for (int r = 0; r < RAIN_ROWS; r++) {
            int behind = (int)floorf(d->y) - r, level = behind < 0 || behind >= d->len ? 0 : !behind ? RAIN_LEVELS - 1 : 1 + (RAIN_LEVELS - 3) * (d->len - behind) / d->len;
            level = LV_MIN(level, rain_most(r, c));
            bool other = level && rnd() % 40 == 0; /* some of them change on the way */
            if (other || !behind) rain.glyph[r][c] = (uint8_t)(rnd() % (uint32_t)RAIN_SET);
            if (level == rain.shown[r][c] && !other) continue;
            rain.shown[r][c] = (uint8_t)level;
            int px = c * RAIN_W + 2, py = r * RAIN_H - 1;
            for (int y = 0; y < RAIN_H; y++) {
                if (py + y < 0 || py + y >= SCR) continue;
                uint16_t *row = (uint16_t *)(w.mx.buf->data + (size_t)(py + y) * w.mx.buf->header.stride) + px;
                const uint8_t *m = rain.mask[rain.glyph[r][c]][y];
                for (int x = 0; x < RAIN_W; x++) row[x] = rain.ink[level][m[x]];
            }
        }
    }
    lv_obj_invalidate(w.mx.canvas);
}

static lv_obj_t *picture(lv_obj_t *t, lv_draw_buf_t **buf) /* a full-screen canvas in the display's own colour format */
{
    lv_obj_t *c = lv_canvas_create(t);
    lv_obj_set_size(c, SCR, SCR);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    *buf = lv_draw_buf_create(SCR, SCR, lv_display_get_color_format(NULL), 0);
    LV_ASSERT_MALLOC(*buf);
    if (!*buf) return c;
    memset((*buf)->data, 0, (size_t)(*buf)->header.stride * SCR);
    lv_canvas_set_draw_buf(c, *buf);
    return c;
}

static void build_matrix(lv_obj_t *t)
{
    if (!rain.ready) rain_glyphs(t);
    w.mx.canvas = picture(t, &w.mx.buf);
    rain_reset();
    rain_step(); /* a swipe starts with a picture of it */
    w.mx.date = label(t, &font_diag_20, 0x7FBF95, "", 0, -66);
    w.mx.time = label(t, &font_diag_96, 0xD6F0DD, "", 0, 0);
    w.mx.bat = label(t, &font_diag_20, 0x7FBF95, "", 0, 64);
}

/* ---------- Analog: a sunray dial, applied batons, two small dials and the date ---------- */

#define SUB_X 92 /* the small dials and the date are this far from the middle */

static void analog_dial(void) /* the still part, drawn once into a picture */
{
    lv_draw_buf_t *b = w.an.buf;
    if (!b) return;
    bool swapped = b->header.cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    uint32_t tone = th->bg ? game_mix(th->text, th->bg, 12) : game_mix(th->accent, 0, 30);
    float tr = tone >> 16, tg = tone >> 8 & 255, tb = tone & 255;
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = 0; y < CX; y++) /* light and dark rays; the lower half is the upper one turned round */
        for (int x = 0; x < SCR; x++) {
            float dx = x + .5f - CX, dy = y + .5f - CX, r2 = dx * dx + dy * dy;
            uint16_t c = 0;
            if (r2 < 234.0f * 234.0f) {
                float r = sqrtf(r2), k = (dx * .5f + dy * .866f) / r, ray_ = k * k; /* 0 across the light, 1 along it */
                float v = (.38f + .62f * ray_ * ray_) * (1.05f - .55f * r / CX), dith = (bayer[y & 3][x & 3] + .5f) / 16;
                c = (uint16_t)((int)(tr * v / 8.23f + dith) << 11 | (int)(tg * v / 4.05f + dith) << 5 | (int)(tb * v / 8.23f + dith));
                if (swapped) c = (uint16_t)(c << 8 | c >> 8);
            }
            ((uint16_t *)(b->data + (size_t)y * b->header.stride))[x] = c;
            ((uint16_t *)(b->data + (size_t)(SCR - 1 - y) * b->header.stride))[SCR - 1 - x] = c;
        }
    lv_layer_t l;
    lv_canvas_init_layer(w.an.dial, &l);
    for (int i = 0; i < 60; i++)
        if (i > 25 && i < 35) continue; /* the battery is there */
        else if (i % 5) ray(&l, CX, CX, i * 6.0f, 216, 225, 2, game_mix(th->text, th->bg, 55), LV_OPA_COVER);
        else ray(&l, CX, CX, i * 6.0f, 213, 225, 4, th->accent, LV_OPA_COVER);
    uint32_t steel = game_mix(th->text, 0, 62);
    for (int i = 0; i < 12; i++) { /* a bright baton with a darker edge; two at 12, a short one by the date, none over the battery */
        if (i == 6) continue;
        float at = i * 30.0f, from = i == 3 ? 170 : 158;
        for (int k = i ? 0 : -1; k <= (i ? 0 : 1); k += 2) {
            float off = k * 3.1f;
            ray(&l, CX, CX, at + off, from, 198, 11, steel, LV_OPA_COVER);
            ray(&l, CX, CX, at + off, from + 1, 197, 6, th->text, LV_OPA_COVER);
            if (i) break;
        }
    }
    lv_canvas_finish_layer(w.an.dial, &l);
}

static const struct { float tail, stem, len; int width; } hand[3] = {{0, 26, 112, 15}, {0, 26, 178, 12}, {44, 0, 190, 3}}; /* hour, minute, second: none of them reaches the battery */

static void hand_draw(lv_layer_t *l, int ox, int oy, int i, float deg, bool shadow)
{
    if (i == 2) {
        ray(l, ox, oy, deg, -hand[2].tail, hand[2].len, 3, th->accent, LV_OPA_COVER);
        ray(l, ox, oy, deg, -hand[2].tail, -hand[2].tail + 20, 9, th->accent, LV_OPA_COVER);
        return;
    }
    if (shadow) { ray(l, ox + 3, oy + 4, deg, hand[i].stem, hand[i].len, hand[i].width, 0, LV_OPA_40); return; }
    ray(l, ox, oy, deg, 0, hand[i].stem + 8, 6, game_mix(th->text, 0, 80), LV_OPA_COVER);
    ray(l, ox, oy, deg, hand[i].stem, hand[i].len, hand[i].width, th->text, LV_OPA_COVER);
    ray(l, ox, oy, deg, hand[i].stem + 6, hand[i].len - 6, hand[i].width - 10, game_mix(th->accent, 0, 45), LV_OPA_COVER);
}

static void analog_hands(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t at;
    lv_obj_get_coords(lv_event_get_target_obj(e), &at);
    int ox = at.x1 + CX, oy = at.y1 + CX;
    const float deg[3] = {w.an.at.hour, w.an.at.min, w.an.at.sec};
    for (int i = 0; i < 2; i++) hand_draw(l, ox, oy, i, deg[i], true), hand_draw(l, ox, oy, i, deg[i], false);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE, d.bg_color = lv_color_hex(th->text);
    lv_draw_rect(l, &d, &(lv_area_t){ox - 11, oy - 11, ox + 11, oy + 11});
    hand_draw(l, ox, oy, 2, deg[2], false);
    d.bg_color = lv_color_hex(th->accent);
    lv_draw_rect(l, &d, &(lv_area_t){ox - 7, oy - 7, ox + 7, oy + 7});
    d.bg_color = lv_color_hex(0);
    lv_draw_rect(l, &d, &(lv_area_t){ox - 2, oy - 2, ox + 2, oy + 2});
}

float watch_seconds(void) /* the clock counts whole seconds: between them runs the tick, and it never goes back */
{
    static int64_t from;
    static uint32_t tick;
    int64_t now = shell_local_time();
    uint32_t ran = lv_tick_elaps(tick);
    int64_t ahead = from + ran / 1000 - now;
    if (ahead < 0 || ahead > 1 || (ahead == 1 && ran % 1000 > 200)) from = now, tick = lv_tick_get(), ran = 0;
    return (float)((from + ran / 1000) % 60) + (float)(ran % 1000) / 1000;
}

static void analog_tick(void)
{
    if (!w.an.hands) return;
    time_t now = (time_t)shell_local_time();
    struct tm tm;
    gmtime_r(&now, &tm);
    int beat = (int)(watch_seconds() * 8); /* eight steps a second, as a mechanical one */
    int half = tm.tm_min * 2 + tm.tm_sec / 30;                    /* the long hands move twice a minute */
    hands_t was = w.an.at;
    w.an.at = (hands_t){(tm.tm_hour % 12) * 30 + half * .25f, half * 3.0f, beat * .75f};
    if (w.an.at.sec != was.sec) {
        fx_dirty_ray(w.an.hands, was.sec, -hand[2].tail, hand[2].len, 9);
        fx_dirty_ray(w.an.hands, w.an.at.sec, -hand[2].tail, hand[2].len, 9);
    }
    if (w.an.at.min == was.min && w.an.at.hour == was.hour) return;
    const float old[2] = {was.hour, was.min}, new[2] = {w.an.at.hour, w.an.at.min};
    for (int i = 0; i < 2; i++) fx_dirty_ray(w.an.hands, old[i], 0, hand[i].len, hand[i].width + 8), fx_dirty_ray(w.an.hands, new[i], 0, hand[i].len, hand[i].width + 8);
}

static void build_analog(lv_obj_t *t)
{
    w.an.dial = picture(t, &w.an.buf);
    analog_dial();
    w.an.note = label(t, SMALL, th->dim, "", 0, -84);
    lv_obj_t *box = th_box(t, CX + SUB_X - 23, CX - 18, 70, 36, 8, game_mix(th->text, 0, 7));
    lv_obj_set_style_border_width(box, 2, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(game_mix(th->accent, 0, 60)), 0);
    w.an.day = label(box, SMALL, th->text, "", 0, 0);
    w.an.bat = (gauge_t){.ring = arc(t, 450, 6, GREEN, 62, 56, 0, 0), .num = label(t, SMALL, th->text, "", 0, 203)}; /* on the rim, where no hand goes */
    lv_arc_set_mode(w.an.bat.ring, LV_ARC_MODE_REVERSE);
    w.an.steps = gauge(t, 88, 5, th->accent, 0, SUB_X);
    w.an.hands = layer(t, analog_hands);
}

/* ---------- Minimal: the time, and very little else ---------- */

static void build_minimal(lv_obj_t *t)
{
    w.mn.date = label(t, BODY, th->dim, "", 0, -108);
    w.mn.time = label(t, &font_face_144, th->text, "", 0, 0);
    w.mn.bat = label(t, SMALL, th->dim, "", 0, 106);
}

/* ---------- Sport: hours over minutes, the day's steps round them ---------- */

static void build_sport(lv_obj_t *t)
{
    w.sp.ring = arc(t, 450, 18, th->accent, 270, 360, 0, 0);
    w.sp.hour = label(t, &font_face_190, th->text, "", 0, -82);
    w.sp.min = label(t, &font_face_190, th->accent, "", 0, 70);
    w.sp.wd = label(t, SMALL, th->dim, "", -154, -22);
    w.sp.day = label(t, BODY, th->text, "", -154, 6);
    w.sp.bat = label(t, SMALL, th->text, "", 154, -6);
    w.sp.steps = label(t, SMALL, th->text, "", 0, 166);
}

static void build(int i, lv_obj_t *page)
{
    static void (*const own[OWN])(lv_obj_t *) = {build_ultra, build_matrix, build_analog, build_minimal, build_sport};
    if (i < OWN) own[i](page);
    else fx_build(i - OWN, page);
}
int watch_faces(void) { return FACES; }
const char *watch_face_name(int i)
{
    static const char *const names[OWN] = {"Ultra", "Matrix", "Analog", "Minimal", "Sport"};
    return i < 0 ? "" : i < OWN ? names[i] : fx_name(i - OWN);
}

/* ---------- the pages ---------- */

static void face_tap(lv_event_t *e)
{
    (void)e;
    bool dark = !power_display_on();
    power_wake();
    if (dark) return; /* the tap that wakes the screen does nothing else */
    shell_menu();
}

#define DOTS_MS 1500
static void dots(bool on) /* which page it is: only for a moment after a swipe */
{
    if (on) w.dots_at = lv_tick_get();
    if (w.an.bat.num) lv_obj_set_flag(w.an.bat.num, LV_OBJ_FLAG_HIDDEN, on); /* they lie on the same place */
    for (int i = 0; i < FACES; i++) {
        lv_obj_set_flag(w.dot[i], LV_OBJ_FLAG_HIDDEN, !on);
        lv_obj_set_style_bg_color(w.dot[i], lv_color_hex(i == w.face ? th->text : game_mix(th->text, th->bg, 35)), 0);
    }
}

static void on_tile(lv_event_t *e)
{
    (void)e;
    lv_obj_t *a = lv_tileview_get_tile_active(w.tv);
    for (int i = 0; i < FACES; i++)
        if (a == w.tile[i]) w.face = i;
    dots(true);
    watch_update();
}

static void build_faces(void)
{
    lv_obj_t *scr = lv_obj_get_parent(w.tv);
    memset(&w.ul, 0, sizeof w.ul), memset(&w.mx, 0, sizeof w.mx), memset(&w.an, 0, sizeof w.an);
    memset(&w.mn, 0, sizeof w.mn), memset(&w.sp, 0, sizeof w.sp);
    for (int i = 0; i < FACES; i++) w.tile[i] = lv_tileview_add_tile(w.tv, (uint8_t)i, 0, i == 0 ? LV_DIR_RIGHT : i == FACES - 1 ? LV_DIR_LEFT : LV_DIR_LEFT | LV_DIR_RIGHT);
    for (int i = 0; i < FACES; i++) {
        th_screen(w.tile[i]); /* a page has its own background: it moves as a picture */
        lv_obj_set_style_bg_image_src(w.tile[i], NULL, 0);
        build(i, w.tile[i]);
        lv_obj_remove_flag(w.tile[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(w.tile[i], LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_flag(w.tile[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(w.tile[i], face_tap, LV_EVENT_CLICKED, NULL);
        w.dot[i] = th_box(scr, CX - (FACES * 14 - 6) / 2 + i * 14, 436, 8, 8, LV_RADIUS_CIRCLE, th->dim);
        lv_obj_add_flag(w.dot[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }
    dots(false);
}

static void forget(void) /* new labels: fill them all */
{
    w.last_time = -1, w.last_min = w.last_steps = w.last_power = w.last_alarm = -1, w.last_bat = -2;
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
    forget();
    lv_tileview_set_tile_by_index(w.tv, (uint32_t)w.face, 0, LV_ANIM_OFF);
    dots(false);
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

/* ---------- what they show ---------- */

static void tick(lv_timer_t *t)
{
    (void)t;
    if (!power_display_on() || lv_screen_active() != lv_obj_get_parent(w.tv) || slide_moving()) return;
    if (!lv_obj_has_flag(w.dot[0], LV_OBJ_FLAG_HIDDEN) && lv_tick_elaps(w.dots_at) > DOTS_MS) dots(false);
    lv_obj_t *a = lv_tileview_get_tile_active(w.tv);
    if (a == w.tile[FACE_ANALOG]) analog_tick();
    for (int i = 0; i < FACES; i++)
        if (a == w.tile[i]) fx_tick(i - OWN, lv_tick_elaps(w.dots_at) > DOTS_MS);
    if (a == w.tile[FACE_MATRIX] && (++w.frame % 3) == 0) rain_step();
    watch_update();
}

void watch_refresh(void) { w.last_min = -1; watch_update(); }

void fx_short(char *out, size_t n, int v) /* 842, 6.4k, 12k */
{
    if (v < 1000) snprintf(out, n, "%d", v);
    else if (v < 10000) snprintf(out, n, "%d.%dk", v / 1000, v / 100 % 10);
    else snprintf(out, n, "%dk", v / 1000);
}

static void fmt_num(char *out, size_t n, int v) /* 12 345 */
{
    if (v < 1000) snprintf(out, n, "%d", v);
    else snprintf(out, n, "%d %03d", v / 1000, v % 1000);
}

void watch_update(void)
{
    if (!w.tv) return;
    time_t now = (time_t)shell_local_time();
    struct tm tm;
    gmtime_r(&now, &tm);
    if (now == w.last_time && w.last_min >= 0 && shell_steps() == w.last_steps && shell_battery_level(NULL) == w.last_bat && shell_battery_state() == w.last_power) return;
    w.last_time = now;
    if (w.ul.bezel) ultra_second(tm.tm_sec);
    fx_second(tm.tm_sec);
    analog_tick(); /* also when it is not shown: a swipe starts with a picture of it */
    int min = (int)(now / 60), steps = shell_steps(), bat = shell_battery_level(NULL), power = shell_battery_state();
    int ah = 0, am = 0, wait = alarms_next(&ah, &am), alarm = wait < 0 ? -2 : ah * 60 + am;
    if (min == w.last_min && steps == w.last_steps && bat == w.last_bat && power == w.last_power && alarm == w.last_alarm) return;
    w.last_min = min, w.last_steps = steps, w.last_bat = bat, w.last_power = power, w.last_alarm = alarm;

    bool sure = shell_clock_is_sure(), plugged = power != BAT_NORMAL;
    int goal = shell_steps_goal() > 0 ? shell_steps_goal() : 8000, part = LV_MIN(steps * 100 / goal, 100);
    uint32_t bat_ink = plugged || bat > 20 ? GREEN : bat > 10 ? AMBER : RED;
    char hm[8], date[40], charge[24], num[16], s[48]; /* charge: with a bolt on the charger; "--" until the power chip answers */
    snprintf(hm, sizeof hm, "%02d:%02d", tm.tm_hour, tm.tm_min);
    if (bat < 0) snprintf(charge, sizeof charge, "--");
    else snprintf(charge, sizeof charge, "%d%%%s", bat, plugged ? " " LV_SYMBOL_CHARGE : "");
    if (sure) snprintf(date, sizeof date, "%s %d %s", WD[tm.tm_wday], tm.tm_mday, MON[tm.tm_mon]);
    else snprintf(date, sizeof date, "Time may be wrong");

    fx_news_t news = {.tm = tm, .utc = shell_utc(), .sure = sure, .plugged = plugged, .bat = bat, .bat_ink = bat_ink, .steps = steps, .goal = goal,
                      .active = shell_active(), .alarm_in = wait, .alarm_h = ah, .alarm_m = am};
    snprintf(news.date, sizeof news.date, "%s", date);
    snprintf(news.charge, sizeof news.charge, "%s", charge);
    fx_news(&news);
    if (w.ul.time) {
        lv_label_set_text(w.ul.time, hm);
        lv_label_set_text(w.ul.date, date);
        if (bat < 0) snprintf(s, sizeof s, "--");
        else snprintf(s, sizeof s, "%d%s", bat, plugged ? LV_SYMBOL_CHARGE : "");
        lv_label_set_text(w.ul.bat.num, s);
        lv_arc_set_value(w.ul.bat.ring, LV_MAX(bat, 0));
        gauge_ink(&w.ul.bat, bat_ink);
        fx_short(num, sizeof num, steps);
        lv_label_set_text(w.ul.steps.num, num);
        lv_arc_set_value(w.ul.steps.ring, part);
        if (alarm < 0) lv_label_set_text(w.ul.alarm.num, "Off");
        else lv_label_set_text_fmt(w.ul.alarm.num, "%02d:%02d", ah, am);
        lv_arc_set_value(w.ul.alarm.ring, alarm < 0 ? 0 : 100);
    }
    if (w.mx.time) {
        lv_label_set_text(w.mx.time, hm);
        lv_label_set_text(w.mx.date, date);
        lv_label_set_text(w.mx.bat, charge);
    }
    if (w.an.hands) {
        lv_label_set_text(w.an.note, sure ? "" : date);
        lv_label_set_text_fmt(w.an.day, "%s %d", WD[tm.tm_wday], tm.tm_mday);
        if (bat < 0) lv_label_set_text(w.an.bat.num, "--");
        else lv_label_set_text(w.an.bat.num, charge);
        lv_arc_set_value(w.an.bat.ring, LV_MAX(bat, 0));
        gauge_ink(&w.an.bat, bat_ink);
        fx_short(num, sizeof num, steps);
        lv_label_set_text(w.an.steps.num, num);
        lv_arc_set_value(w.an.steps.ring, part);
    }
    if (w.mn.time) {
        lv_label_set_text(w.mn.time, hm);
        if (sure) snprintf(s, sizeof s, "%s, %d %s", DAY[tm.tm_wday], tm.tm_mday, MONTH[tm.tm_mon]);
        lv_label_set_text(w.mn.date, sure ? s : date);
        lv_label_set_text(w.mn.bat, charge);
        lv_obj_set_style_text_color(w.mn.bat, lv_color_hex(bat_ink == GREEN ? th->dim : bat_ink), 0);
    }
    if (w.sp.hour) {
        lv_label_set_text_fmt(w.sp.hour, "%02d", tm.tm_hour);
        lv_label_set_text_fmt(w.sp.min, "%02d", tm.tm_min);
        lv_label_set_text(w.sp.wd, WD[tm.tm_wday]);
        lv_label_set_text_fmt(w.sp.day, "%d", tm.tm_mday);
        lv_label_set_text(w.sp.bat, charge);
        lv_obj_set_style_text_color(w.sp.bat, lv_color_hex(bat_ink == GREEN ? th->text : bat_ink), 0);
        fmt_num(num, sizeof num, steps);
        snprintf(s, sizeof s, "%s steps", num);
        lv_label_set_text(w.sp.steps, sure ? s : date);
        lv_arc_set_value(w.sp.ring, part);
    }
}

void watch_rebuild(void)
{
    if (!w.tv) return;
    lv_obj_t *scr = lv_obj_get_parent(w.tv);
    if (w.timer) lv_timer_delete(w.timer), w.timer = NULL;
    for (int i = 0; i < FACES; i++) lv_obj_delete(w.dot[i]);
    lv_obj_delete(w.tv);
    fx_drop();
    if (w.mx.buf) lv_draw_buf_destroy(w.mx.buf);
    if (w.an.buf) lv_draw_buf_destroy(w.an.buf);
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
    fx_aside(true);
    forget();
    theme_select(theme);
    lv_obj_t *page = w.tv = lv_obj_create(NULL);
    th_screen(page);
    lv_obj_set_style_bg_image_src(page, NULL, 0);
    build(face, page);
    watch_update();
    lv_snapshot_take_to_draw_buf(page, LV_COLOR_FORMAT_RGB565, full);
    theme_select(was);
    th_screen(page); /* the dot grid is one for all: draw this theme's again */
    lv_obj_delete(page);
    fx_aside(false);
    if (w.mx.buf) lv_draw_buf_destroy(w.mx.buf);
    if (w.an.buf) lv_draw_buf_destroy(w.an.buf);
    bool rained = w.mx.buf != NULL;
    w = real;
    if (rained && w.mx.buf) { /* the rain is one for all: the live canvas starts it over */
        rain_reset();
        memset(w.mx.buf->data, 0, (size_t)w.mx.buf->header.stride * SCR);
        rain_step();
    }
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
