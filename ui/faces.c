#include "faces.h"
#include "game.h"
#include "extra.h"
#include "paint.h"
#include "step.h"
#include "sun.h"
#include "clock.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SCR PT_SIZE
#define CX (SCR / 2)
#define MID (SCR / 2.0f)
#define PI 3.14159265f

LV_FONT_DECLARE(font_numerals_178) LV_FONT_DECLARE(font_numerals_54) LV_FONT_DECLARE(font_face_120) LV_FONT_DECLARE(font_icons_22)
LV_FONT_DECLARE(font_apple_20) LV_FONT_DECLARE(font_apple_28) LV_FONT_DECLARE(font_apple_56) LV_FONT_DECLARE(font_apple_96)
#define SMALL (&font_apple_20)
#define BODY (&font_apple_28)

/* A full-screen picture, painted when it is first drawn: a face nobody looks at costs neither time nor memory. */
typedef struct { lv_obj_t *obj; lv_draw_buf_t *buf; bool ready; } pic_t;

typedef struct {
    fx_news_t news;
    pic_t pic[FX_COUNT];
    struct { pt_over_t over; int under; float hour, min, sec; bool stale; } ca; /* under: how much of the log is not the second hand */
    struct { lv_obj_t *time, *date, *steps, *bat, *active, *mark[3]; int shown[3]; } ri;
    struct { lv_obj_t *day, *bat, *line; int shown; } ty;
    struct { lv_obj_t *date, *time, *temp, *sky, *bat, *bar, *alarm, *in; } mo;
    struct { lv_obj_t *date, *time, *rise, *set, *next, *foot; int64_t up, down; int shown; } so;
} fx_t;
static fx_t f;

static const struct { const char *name; } about[FX_COUNT] = {{"California"}, {"Rings"}, {"Typograph"}, {"Modular"}, {"Solar"}};
const char *fx_name(int i) { return i >= 0 && i < FX_COUNT ? about[i].name : ""; }

/* ---------- shared parts ---------- */

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static bool light_dial(void) { return th == &themes[TH_TITAN] || th == &themes[TH_DIAG]; }

static const char *charge_note(const fx_news_t *n) { return n->plugged || (n->bat >= 0 && n->bat <= 20) ? n->charge : ""; } /* a quiet face shows the battery only when it matters */

static lv_obj_t *label(lv_obj_t *p, const lv_font_t *font, uint32_t ink, int dx, int dy)
{
    lv_obj_t *l = th_text(p, font, ink, "");
    lv_obj_align(l, LV_ALIGN_CENTER, dx, dy);
    return l;
}

static void paint_california(void);
static void paint_rings(void);
static void paint_typograph(void);
static void paint_solar(void);
static void ca_hands(bool redraw);

static bool pic_make(int i, bool must) /* must: it is on the screen now */
{
    static void (*const paint[FX_COUNT])(void) = {paint_california, paint_rings, paint_typograph, NULL, paint_solar};
    pic_t *p = &f.pic[i];
    if (p->ready) return true;
    for (int k = 0;; k++) { /* no memory: the pictures of the faces out of sight go, then once more */
        if (!p->buf) p->buf = lv_draw_buf_create(SCR, SCR, lv_display_get_color_format(NULL), 0);
        if (p->buf && pt_begin(th->bg)) break;
        if (k || !must) return false;
        for (int o = 0; o < FX_COUNT; o++)
            if (o != i && f.pic[o].buf && !lv_obj_is_visible(f.pic[o].obj)) lv_draw_buf_destroy(f.pic[o].buf), f.pic[o].buf = NULL, f.pic[o].ready = false;
    }
    paint[i]();
    pt_end(p->buf);
    p->ready = true;
    if (i == FX_CALIFORNIA) f.ca.over.n = 0, f.ca.stale = true, f.ca.hour = -1;
    return true;
}

static void pic_draw(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (!pic_make(i, true)) return;
    if (i == FX_CALIFORNIA && f.ca.stale) f.ca.stale = false, ca_hands(false); /* it stood still while another face was shown */
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = f.pic[i].buf;
    lv_area_t at;
    lv_obj_get_coords(f.pic[i].obj, &at);
    lv_draw_image(lv_event_get_layer(e), &d, &at);
}

static void picture(int i, lv_obj_t *page)
{
    lv_obj_t *o = lv_obj_create(page);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, pic_draw, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)i);
    f.pic[i].obj = o;
}

static void repaint(int i)
{
    if (!f.pic[i].obj) return;
    f.pic[i].ready = false;
    lv_obj_invalidate(f.pic[i].obj);
}

/* ---------- California: half Roman, half Arabic, on cream or black ---------- */

static void paint_california(void)
{
    bool cream = light_dial();
    uint32_t base = cream ? 0xF1E6CD : game_mix(th->accent, 0x1E1C1A, 7), edge = cream ? 0xC9B48A : 0x040404;
    uint32_t ink = cream ? 0x2A211B : th->text, shade = cream ? 0x6B5638 : 0, shine = cream ? 0xFFFFFF : th->text;
    float drop = cream ? .35f : .8f;
    for (int y = 0; y < SCR; y++) /* a slightly domed dial, lit from the upper left */
        for (int x = 0; x < SCR; x++) {
            float dx = (x + .5f - CX) / CX, dy = (y + .5f - CX) / CX, r2 = dx * dx + dy * dy;
            if (r2 > 1.02f) continue;
            float v = clamp01(1.02f - .85f * r2 * r2 - .16f * (dx + dy));
            pt_mix(x, y, edge, 1), pt_mix(x, y, base, v);
        }
    pt_ring(120, 1.4f, shade, cream ? .45f : .9f); /* the middle lies a step deeper */
    pt_ring(121.6f, 1.2f, shine, cream ? .7f : .13f);
    pt_ring(226, 1.4f, ink, .8f), pt_ring(214, 1.4f, ink, .8f); /* the minutes, as a railway */
    for (int i = 0; i < 60; i++) pt_ray(i * 6.0f, 214, 226, i % 5 ? 1.5f : 6, false, ink, i % 5 ? .8f : 1);

    static const char *const num[12] = {"", "I", "II", "", "4", "5", "", "7", "8", "", "X", "XI"};
    for (int pass = 0; pass < 2; pass++) { /* the shadow, then the sign itself */
        float o = pass ? 0 : 2, a = pass ? 1 : drop;
        uint32_t c = pass ? ink : shade, low = pass ? game_mix(ink, cream ? 0x5A4632 : 0, 80) : shade;
        for (int i = 0; i < 12; i++) {
            float s = sinf(i * PI / 6), k = -cosf(i * PI / 6);
            float r = num[i][0] && num[i][1] ? 166 : 172; /* all upright; the wide ones a little further in */
            if (num[i][0]) pt_text(&font_numerals_54, num[i], MID + s * r + o, MID + k * r + o, 0, c, low, a);
            else if (i) pt_line(MID + s * 153 + o, MID + k * 153 + o, MID + s * 200 + o, MID + k * 200 + o, 13, false, c, a);
        }
        for (int y = 0; y <= 42; y++) { /* the triangle at 12 */
            float half = 25 * (1 - y / 42.0f);
            for (int x = -26; x <= 26; x++) pt_mix(CX + x + (int)o, 33 + y + (int)o, c, clamp01(half - fabsf(x + .5f) + .5f) * a);
        }
    }
    pt_text(SMALL, f.news.date, MID, MID + 66, 0, ink, ink, .75f);
    pt_text(SMALL, charge_note(&f.news), MID, MID - 62, 0, ink, ink, .75f);
}

static void ca_hands(bool redraw)
{
    static const pt_knot_t hour[] = {{-30, 4}, {0, 5}, {88, 9}, {120, .7f}}, min[] = {{-34, 3.4f}, {0, 4.2f}, {160, 6.6f}, {198, .7f}};
    static const pt_knot_t sec[] = {{-54, 4.2f}, {-30, 3.4f}, {-28, 1.4f}, {212, .8f}};
    lv_draw_buf_t *b = f.pic[FX_CALIFORNIA].buf;
    pt_over_t *o = &f.ca.over;
    if (!b || !f.pic[FX_CALIFORNIA].ready) return;
    if (!o->at) o->at = lv_malloc(PT_UNDO * sizeof *o->at), o->was = lv_malloc(PT_UNDO * sizeof *o->was);
    if (!o->at || !o->was) return;
    o->on = b;
    bool cream = light_dial();
    uint32_t lit = cream ? 0x57483B : th->text, dark = cream ? 0x1D1612 : game_mix(th->text, 0, 58), red = cream ? 0xB8412A : th->accent;
    lv_obj_t *obj = f.pic[FX_CALIFORNIA].obj;
    const struct tm *tm = &f.news.tm;
    float s = floorf(watch_seconds() * 15) / 15, m = tm->tm_min * 6 + (int)(s / 10), h = (tm->tm_hour % 12) * 30 + m / 12, d = s * 6;
    if (redraw && d == f.ca.sec && m == f.ca.min && h == f.ca.hour) return; /* 15 steps a second */
    if (redraw) fx_dirty_ray(obj, f.ca.sec, -56, 214, 14);
    if (m != f.ca.min || h != f.ca.hour) {
        if (redraw) fx_dirty_ray(obj, f.ca.hour, -32, 122, 30), fx_dirty_ray(obj, f.ca.min, -36, 200, 26);
        pt_undo(o, 0);
        f.ca.hour = h, f.ca.min = m;
        const pt_hand_t H = {hour, 4, lit, dark}, M = {min, 4, lit, dark}, Hs = {hour, 4, 0, 0}, Ms = {min, 4, 0, 0};
        pt_hand(o, &Hs, h, 2.5f, 3.5f, 4, cream ? .3f : .55f), pt_hand(o, &H, h, 0, 0, 1, 1);
        pt_hand(o, &Ms, m, 3.5f, 5, 5, cream ? .3f : .55f), pt_hand(o, &M, m, 0, 0, 1, 1);
        pt_spot(o, MID, MID, 10, dark, 1), pt_spot(o, MID, MID, 9, lit, 1);
        f.ca.under = o->n;
        if (redraw) fx_dirty_ray(obj, h, -32, 122, 30), fx_dirty_ray(obj, m, -36, 200, 26);
    } else pt_undo(o, f.ca.under);
    f.ca.sec = d;
    const pt_hand_t S = {sec, 4, red, red}, Ss = {sec, 4, 0, 0};
    pt_hand(o, &Ss, d, 4, 6, 4, cream ? .2f : .4f), pt_hand(o, &S, d, 0, 0, 1, 1);
    pt_spot(o, MID, MID, 6.5f, red, 1), pt_spot(o, MID, MID, 2, cream ? 0xF1E6CD : 0, 1);
    if (redraw) fx_dirty_ray(obj, d, -56, 214, 14);
}

static void build_california(lv_obj_t *p) { picture(FX_CALIFORNIA, p); }

/* ---------- Rings: steps, battery and walking round the time ---------- */

static const uint32_t ring_ink[TH_COUNT][2] = { /* battery, walking; the steps are in the theme's own colour */
    [TH_SILENCE] = {0x9BE15D, 0x3FC9E8}, [TH_APPLE] = {0x8CE83A, 0xFF3B6B}, [TH_DIAG] = {0xA8C686, 0xE58A68},
    [TH_ULTRA] = {0x9BE15D, 0x35C4F0}, [TH_TITAN] = {0xA3BF8A, 0x86AFC4}, [TH_MATRIX] = {0xB9DA78, 0x55B9B4},
};
static uint32_t ring_color(int i)
{
    if (i == 1 && f.news.bat >= 0 && f.news.bat <= 20 && !f.news.plugged) return f.news.bat_ink;
    return i ? ring_ink[theme_index()][i - 1] : th->accent;
}
static const float ring_r[3] = {218, 191, 164};
#define RING_W 23.0f

static void paint_rings(void)
{
    for (int i = 0; i < 3; i++) {
        uint32_t ink = ring_color(i), track = game_mix(ink, th->bg, 17), from = game_mix(ink, 0, 74), to = game_mix(0xFFFFFF, ink, 24);
        float R = ring_r[i], h = RING_W / 2, part = clamp01(f.ri.shown[i] / 100.0f), out = R + h + 1, in = R - h - 1;
        float ex = MID + sinf(part * 2 * PI) * R, ey = MID - cosf(part * 2 * PI) * R; /* the round end */
        for (int y = 0; y < SCR; y++)
            for (int x = 0; x < SCR; x++) {
                float dx = x + .5f - MID, dy = y + .5f - MID, d2 = dx * dx + dy * dy;
                if (d2 < in * in || d2 > out * out) continue;
                float d = sqrtf(d2), a = clamp01(h - fabsf(d - R) + .5f), t = atan2f(dx, -dy) / (2 * PI);
                if (t < 0) t += 1;
                pt_mix(x, y, track, a);
                pt_mix(x, y, from, clamp01(h - sqrtf(dx * dx + (dy + R) * (dy + R)) + .5f)); /* the round start */
                if (t <= part) pt_mix(x, y, game_mix(to, from, (int)(t / part * 100)), a);
                float cx = x + .5f - ex, cy = y + .5f - ey, c = sqrtf(cx * cx + cy * cy);
                if (part > .04f && c < h + 14) { /* it lies over what comes after it */
                    float ahead = sinf(part * 2 * PI) * cy + cosf(part * 2 * PI) * cx;
                    if (ahead > 0) pt_mix(x, y, 0, a * clamp01(1 - (c - h) / 14) * .55f);
                }
                if (part > 0) pt_mix(x, y, part >= .999f || t > part ? to : game_mix(to, from, (int)(t / part * 100)), clamp01(h - c + .5f));
            }
    }
}

static void build_rings(lv_obj_t *p)
{
    picture(FX_RINGS, p);
    f.ri.date = label(p, SMALL, th->dim, 0, -72);
    f.ri.time = label(p, &font_apple_96, th->text, 0, -6);
    f.ri.steps = label(p, SMALL, ring_color(0), -80, 60);
    f.ri.bat = label(p, SMALL, ring_color(1), 0, 60);
    f.ri.active = label(p, SMALL, ring_color(2), 80, 60);
    for (int i = 0; i < 3; i++) f.ri.mark[i] = label(p, &font_icons_22, ring_color(i), (i - 1) * 80, 88);
    lv_label_set_text(f.ri.mark[0], "\xEF\x95\x8B"), lv_label_set_text(f.ri.mark[2], "\xEF\x9C\x8C");
}

static void news_rings(const fx_news_t *n)
{
    int goal = n->goal > 0 ? n->goal : 10000, part[3] = {LV_MIN(n->steps * 100 / goal, 100), LV_MAX(n->bat, 0), LV_MIN(n->active * 100 / ACTIVE_GOAL, 100)};
    if (memcmp(part, f.ri.shown, sizeof part)) memcpy(f.ri.shown, part, sizeof part), repaint(FX_RINGS);
    char s[16];
    lv_label_set_text_fmt(f.ri.time, "%02d:%02d", n->tm.tm_hour, n->tm.tm_min);
    lv_label_set_text(f.ri.date, n->date);
    fx_short(s, sizeof s, n->steps);
    lv_label_set_text(f.ri.steps, s);
    if (n->plugged && n->bat >= 0) lv_label_set_text_fmt(f.ri.bat, "%d" LV_SYMBOL_CHARGE, n->bat);
    else lv_label_set_text(f.ri.bat, n->charge);
    lv_obj_set_style_text_color(f.ri.bat, lv_color_hex(ring_color(1)), 0);
    lv_obj_set_style_text_color(f.ri.mark[1], lv_color_hex(ring_color(1)), 0);
    static const char *const level[5] = {"\xEF\x89\x84", "\xEF\x89\x83", "\xEF\x89\x82", "\xEF\x89\x81", "\xEF\x89\x80"}; /* empty .. full */
    lv_label_set_text(f.ri.mark[1], level[(LV_CLAMP(0, n->bat, 100) + 12) / 25]);
    lv_label_set_text_fmt(f.ri.active, "%d min", n->active);
}

/* ---------- Typograph: nothing but big figures; the line between them is the seconds ---------- */

#define LINE 226
static void paint_typograph(void)
{
    char s[4];
    snprintf(s, sizeof s, "%02d", f.news.tm.tm_hour);
    pt_text(&font_numerals_178, s, MID, MID - 98, 0, th->text, game_mix(th->text, th->bg, 74), 1);
    snprintf(s, sizeof s, "%02d", f.news.tm.tm_min);
    pt_text(&font_numerals_178, s, MID, MID + 98, 0, game_mix(0xFFFFFF, th->accent, 26), game_mix(th->accent, th->bg, 88), 1);
    pt_line(MID - LINE / 2, MID, MID + LINE / 2, MID, 2, false, game_mix(th->text, th->bg, 24), 1);
}

static void build_typograph(lv_obj_t *p)
{
    picture(FX_TYPOGRAPH, p);
    f.ty.line = th_box(p, CX - LINE / 2, CX - 1, 1, 2, 0, th->accent);
    f.ty.day = label(p, BODY, th->text, 174, 0);
    lv_obj_set_style_text_align(f.ty.day, LV_TEXT_ALIGN_CENTER, 0);
    f.ty.bat = label(p, SMALL, th->dim, 172, 36);
    f.ty.shown = -1;
}

static void news_typograph(const fx_news_t *n)
{
    static const char *const wd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    int min = n->tm.tm_hour * 60 + n->tm.tm_min;
    if (min != f.ty.shown) f.ty.shown = min, repaint(FX_TYPOGRAPH);
    lv_label_set_text(f.ty.bat, charge_note(n));
    if (n->sure) lv_label_set_text_fmt(f.ty.day, "%s %d", wd[n->tm.tm_wday], n->tm.tm_mday);
    else lv_label_set_text(f.ty.day, "Time may\nbe wrong");
    lv_obj_set_style_text_font(f.ty.day, n->sure ? BODY : SMALL, 0);
}

/* ---------- Modular: the time and three cards ---------- */

static void sky_draw(lv_event_t *e) /* a sun and a cloud; grey while there is no weather */
{
    int temp;
    const char *sky;
    bool has = tool_weather_now(&temp, &sky), clear = has && !strcmp(sky, "Clear"), wet = has && (strstr(sky, "ain") || strstr(sky, "torm")), snow = has && !strcmp(sky, "Snow");
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t at;
    lv_obj_get_coords(lv_event_get_target_obj(e), &at);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    uint32_t cloud = has ? game_mix(th->text, th->panel, 92) : game_mix(th->text, th->panel, 42), sun = has ? 0xFFC83D : game_mix(th->accent, th->panel, 62);
    static const int8_t c[5][3] = {{42, 20, 14}, {18, 38, 11}, {33, 31, 15}, {47, 38, 11}, {0, 0, 0}}; /* x, y, r: the sun, then the cloud */
    for (int i = 0; i < (clear ? 1 : 4); i++) {
        int x = at.x1 + (clear ? 32 : c[i][0]), y = at.y1 + (clear ? 32 : c[i][1]) - (wet || snow ? 6 : 0), r = clear ? 17 : c[i][2];
        d.bg_color = lv_color_hex(i ? cloud : sun);
        lv_draw_rect(l, &d, &(lv_area_t){x - r, y - r, x + r, y + r});
    }
    if (!clear) lv_draw_rect(l, &d, &(lv_area_t){at.x1 + 18, at.y1 + 34 - (wet || snow ? 6 : 0), at.x1 + 47, at.y1 + 49 - (wet || snow ? 6 : 0)});
    d.bg_color = lv_color_hex(0x5AB8F5);
    for (int i = 0; (wet || snow) && i < 3; i++) lv_draw_rect(l, &d, &(lv_area_t){at.x1 + 20 + i * 11, at.y1 + 49, at.x1 + 23 + i * 11, at.y1 + (wet ? 58 : 52)});
}

static lv_obj_t *card(lv_obj_t *p, int x, int y, int w, int h, int radius)
{
    lv_obj_t *b = th_box(p, x, y, w, h, radius, game_mix(th->text, th->panel, 4));
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(game_mix(th->text, th->panel, 14)), 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    return b;
}

static void build_modular(lv_obj_t *p)
{
    f.mo.date = label(p, SMALL, th->accent, 0, -170);
    f.mo.time = label(p, &font_face_120, th->text, 0, -102);
    lv_obj_t *c = card(p, 34, 188, 398, 92, 34);
    lv_obj_t *i = lv_obj_create(c);
    lv_obj_remove_style_all(i);
    lv_obj_set_size(i, 64, 64);
    lv_obj_align(i, LV_ALIGN_LEFT_MID, 26, 0);
    lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(i, sky_draw, LV_EVENT_DRAW_MAIN, NULL);
    f.mo.temp = th_text(c, &font_apple_56, th->text, "");
    lv_obj_align(f.mo.temp, LV_ALIGN_LEFT_MID, 108, 0);
    lv_obj_align(th_text(c, SMALL, th->dim, "Kyiv"), LV_ALIGN_RIGHT_MID, -28, -15);
    f.mo.sky = th_text(c, SMALL, th->text, "");
    lv_obj_align(f.mo.sky, LV_ALIGN_RIGHT_MID, -28, 14);
    c = card(p, 50, 290, 178, 106, 36);
    lv_obj_align(th_text(c, SMALL, th->dim, "Battery"), LV_ALIGN_TOP_MID, 4, 10);
    f.mo.bat = th_text(c, BODY, th->text, "");
    lv_obj_align(f.mo.bat, LV_ALIGN_CENTER, 4, 0);
    th_box(c, 44, 76, 98, 8, 4, game_mix(th->text, th->panel, 20));
    f.mo.bar = th_box(c, 44, 76, 1, 8, 4, 0);
    c = card(p, 238, 290, 178, 106, 36);
    lv_obj_align(th_text(c, SMALL, th->dim, "Alarm"), LV_ALIGN_TOP_MID, -4, 10);
    f.mo.alarm = th_text(c, BODY, th->text, "");
    lv_obj_align(f.mo.alarm, LV_ALIGN_CENTER, -4, 0);
    f.mo.in = th_text(c, SMALL, th->accent, "");
    lv_obj_align(f.mo.in, LV_ALIGN_BOTTOM_MID, -4, -12);
}

static void span(char *out, size_t n, int min) /* 41 min, 2 h 05 min, 3 d 4 h */
{
    if (min < 60) snprintf(out, n, "%d min", min);
    else if (min < 1440) snprintf(out, n, "%d h %02d min", min / 60, min % 60);
    else snprintf(out, n, "%d d %d h", min / 1440, min / 60 % 24);
}

static void news_modular(const fx_news_t *n)
{
    int temp;
    const char *sky;
    char s[24];
    lv_label_set_text_fmt(f.mo.time, "%02d:%02d", n->tm.tm_hour, n->tm.tm_min);
    lv_label_set_text(f.mo.date, n->date);
    bool has = tool_weather_now(&temp, &sky);
    if (has) lv_label_set_text_fmt(f.mo.temp, "%d°", temp);
    else lv_label_set_text(f.mo.temp, "--°");
    lv_label_set_text(f.mo.sky, has ? sky : "No weather yet");
    lv_label_set_text(f.mo.bat, n->charge);
    lv_obj_set_width(f.mo.bar, LV_MAX(98 * LV_MAX(n->bat, 0) / 100, 8));
    lv_obj_set_style_bg_color(f.mo.bar, lv_color_hex(n->bat_ink), 0);
    if (n->alarm_in < 0) lv_label_set_text(f.mo.alarm, "Off"), lv_label_set_text(f.mo.in, "");
    else {
        lv_label_set_text_fmt(f.mo.alarm, "%02d:%02d", n->alarm_h, n->alarm_m);
        span(s, sizeof s, n->alarm_in);
        lv_label_set_text(f.mo.in, s);
    }
    lv_obj_set_style_text_color(f.mo.alarm, lv_color_hex(n->alarm_in < 0 ? th->dim : th->text), 0);
}

/* ---------- Solar: the way of the sun over Kyiv today ---------- */

#define LAND 296 /* the horizon */
#define DAY_X 13.0f
#define DAY_W 440.0f
static float so_y(float deg) { return LAND - deg * (deg > 0 ? 1.85f : .8f); }
static float so_x(int64_t from, int64_t utc) { return DAY_X + (float)(utc - from) * DAY_W / 86400; }
static int64_t so_midnight(const fx_news_t *n) { return n->utc - (n->tm.tm_hour * 3600 + n->tm.tm_min * 60 + n->tm.tm_sec); }

static void paint_solar(void)
{
    float curve[SCR / 6 + 2], sun = sun_height(f.news.utc), day = clamp01((sun + 7) / 14);
    int64_t from = so_midnight(&f.news);
    for (int i = 0; i < SCR / 6 + 2; i++) curve[i] = so_y(sun_height(from + (int64_t)((i * 6 - DAY_X) * 86400 / DAY_W)));
    float sx = so_x(from, f.news.utc), sy = so_y(sun);
    uint32_t warm = game_mix(0xFFF4DC, th->accent, 78), line = game_mix(0xFFFFFF, th->accent, 38), low = game_mix(th->text, th->bg, 40);
    for (int x = 0; x < SCR; x++) {
        float at = x / 6.0f, yc = curve[(int)at] + (curve[(int)at + 1] - curve[(int)at]) * (at - (int)at);
        float slope = (curve[(int)at + 1] - curve[(int)at]) / 6, thin = 1 / sqrtf(1 + slope * slope);
        bool past = x + .5f < sx;
        for (int y = 0; y < SCR; y++) {
            float dx = x + .5f - sx, dy = y + .5f - sy, d2 = dx * dx + dy * dy, off = fabsf(y + .5f - yc) * thin;
            if (y < LAND) {
                pt_mix(x, y, th->accent, day * .62f / (1 + d2 / 6000)); /* the glow in the sky */
                if (y > yc) pt_mix(x, y, th->accent, (.10f + .38f * (1 - (y - yc) / (LAND - yc))) * (past ? 1 : .45f));
            }
            if (yc < LAND) pt_mix(x, y, past ? line : th->accent, clamp01(2.2f - off) * (past ? 1 : .6f));
            else pt_mix(x, y, low, clamp01(1.6f - off) * (past ? .9f : .5f));
        }
    }
    static const uint16_t star[][2] = {{96, 118}, {131, 214}, {168, 60}, {204, 236}, {238, 34}, {262, 206}, {301, 58}, {334, 226}, {352, 96}, {389, 178}, {73, 192}, {410, 240}, {60, 246}, {186, 192}, {312, 188}};
    for (unsigned i = 0; i < sizeof star / sizeof *star; i++) pt_disc(star[i][0], star[i][1], .9f + i % 3 * .35f, 1, 0xFFFFFF, (1 - day) * (.35f + i % 4 * .13f));
    pt_line(0, LAND, SCR, LAND, 1.6f, false, th->text, .34f);
    pt_disc(so_x(from, f.so.up), LAND, 3.5f, 1, line, 1), pt_disc(so_x(from, f.so.down), LAND, 3.5f, 1, line, 1);
    if (sun > -.8f) pt_disc(sx, sy, 24, 34, warm, .75f), pt_disc(sx, sy, 11, 1, warm, 1), pt_disc(sx - 2, sy - 2, 6, 8, 0xFFFFFF, .7f);
    else pt_disc(sx, sy, 9, 1, game_mix(th->text, th->bg, 70), 1), pt_disc(sx, sy, 6.5f, 1, th->bg, 1);
}

static void build_solar(lv_obj_t *p)
{
    picture(FX_SOLAR, p);
    f.so.date = label(p, SMALL, th->dim, 0, -168);
    f.so.time = label(p, &font_apple_96, th->text, 0, -106);
    f.so.rise = th_text(p, SMALL, th->text, "");
    f.so.set = th_text(p, SMALL, th->text, "");
    f.so.next = label(p, SMALL, th->text, 0, 138);
    f.so.foot = label(p, SMALL, th->dim, 0, 166);
    f.so.shown = -1;
}

static void news_solar(const fx_news_t *n)
{
    char s[24];
    int64_t from = so_midnight(n), up, down, next;
    int slot = (n->tm.tm_yday * 1440 + n->tm.tm_hour * 60 + n->tm.tm_min) / 4; /* a step of the sun: a pixel or so */
    if (slot != f.so.shown) {
        f.so.shown = slot;
        sun_day(n->utc, &f.so.up, &f.so.down);
        repaint(FX_SOLAR);
    }
    up = f.so.up, down = f.so.down;
    lv_label_set_text_fmt(f.so.time, "%02d:%02d", n->tm.tm_hour, n->tm.tm_min);
    lv_label_set_text(f.so.date, n->date);
    lv_label_set_text_fmt(f.so.foot, *charge_note(n) ? "Kyiv   %s" : "Kyiv", n->charge);
    int off = kyiv_offset_min(up) * 60, a = (int)((up + off + 30) % 86400 / 60), b = (int)((down + kyiv_offset_min(down) * 60 + 30) % 86400 / 60);
    lv_label_set_text_fmt(f.so.rise, "%02d:%02d", a / 60, a % 60);
    lv_label_set_text_fmt(f.so.set, "%02d:%02d", b / 60, b % 60);
    lv_obj_align(f.so.rise, LV_ALIGN_TOP_LEFT, (int)so_x(from, up) + 4, LAND + 8); /* inside the day, where no line runs */
    lv_obj_align(f.so.set, LV_ALIGN_TOP_RIGHT, (int)so_x(from, down) - 4 - SCR, LAND + 8);
    bool rises = n->utc < up || n->utc >= down;
    if (n->utc >= down) sun_day(n->utc + 86400, &next, &down);
    else next = rises ? up : down;
    span(s, sizeof s, (int)((next - n->utc + 59) / 60));
    lv_label_set_text_fmt(f.so.next, "%s in %s", rises ? "Sunrise" : "Sunset", s);
}

/* ---------- for watch.c ---------- */

void fx_build(int i, lv_obj_t *page)
{
    static void (*const build[FX_COUNT])(lv_obj_t *) = {build_california, build_rings, build_typograph, build_modular, build_solar};
    if (i >= 0 && i < FX_COUNT) build[i](page);
}

void fx_news(const fx_news_t *n)
{
    bool dial = strcmp(n->date, f.news.date) || strcmp(charge_note(n), charge_note(&f.news));
    f.news = *n;
    if (dial) repaint(FX_CALIFORNIA); /* these are painted on it */
    if (f.ri.time) news_rings(n);
    if (f.ty.day) news_typograph(n);
    if (f.mo.time) news_modular(n);
    if (f.so.time) news_solar(n);
    fx_second(n->tm.tm_sec);
}

void fx_second(int sec)
{
    if (f.ty.line) lv_obj_set_width(f.ty.line, LV_MAX(LINE * sec / 59, 1));
}

void fx_tick(int i, bool calm)
{
    if (i != FX_CALIFORNIA) f.ca.stale = true;
    else if (!f.ca.stale && f.pic[i].ready) ca_hands(true);
    if (i >= 0 && i < FX_COUNT && f.pic[i].obj && !f.pic[i].ready) { lv_obj_invalidate(f.pic[i].obj); return; } /* there was no memory: try again */
    for (int k = i - 1; calm && k <= i + 1; k += 2)
        if (k >= 0 && k < FX_COUNT && f.pic[k].obj && !f.pic[k].ready) { pic_make(k, false); return; } /* one at a time */
}

void fx_drop(void)
{
    for (int i = 0; i < FX_COUNT; i++)
        if (f.pic[i].buf) lv_draw_buf_destroy(f.pic[i].buf);
    lv_free(f.ca.over.at), lv_free(f.ca.over.was);
    memset(&f, 0, sizeof f);
}

void fx_aside(bool on)
{
    static fx_t live;
    if (on) live = f, memset(&f, 0, sizeof f);
    else fx_drop(), f = live;
}
