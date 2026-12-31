#include "dial.h"
#include "game.h"
#include "src/core/lv_obj_event_private.h" /* the hit test */
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <string.h>

#define SCR 466
#define MID 233.0f
#define RAD (3.14159265f / 180)
#define R_ARC 224.0f /* the middle of the arc */
#define W_ARC 12
#define R_KNOB 15

uint32_t dl_soft(void) { return game_mix(th->text, th->bg, 14); }

lv_obj_t *dl_label(lv_obj_t *scr, const lv_font_t *font, uint32_t ink, const char *text, int dx, int dy)
{
    lv_obj_t *l = th_text(scr, font, ink, text);
    lv_obj_align(l, LV_ALIGN_CENTER, dx, dy);
    return l;
}

/* ---------- the bezel ---------- */

typedef struct {
    void (*turn)(int, bool);
    float deg, mark, at; /* at: the angle under the finger */
    float total;         /* minutes, while it is dragged */
    int minutes;
    uint32_t ink;
} rim_t;

static void spot(lv_layer_t *l, float cx, float cy, int r, uint32_t ink, lv_opa_t opa)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE, d.bg_color = lv_color_hex(ink), d.bg_opa = opa;
    lv_area_t a = {(int)lroundf(cx) - r, (int)lroundf(cy) - r, (int)lroundf(cx) + r - 1, (int)lroundf(cy) + r - 1};
    lv_draw_rect(l, &d, &a);
}

static bool seen(const lv_area_t *clip, float x, float y, int m) { return x + m >= clip->x1 && x - m <= clip->x2 && y + m >= clip->y1 && y - m <= clip->y2; }

static float far_corner(const lv_area_t *clip, float ox, float oy)
{
    float x = fmaxf(fabsf(clip->x1 - ox), fabsf(clip->x2 - ox)), y = fmaxf(fabsf(clip->y1 - oy), fabsf(clip->y2 - oy));
    return sqrtf(x * x + y * y);
}

static void rim_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    const rim_t *r = lv_event_get_user_data(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const lv_area_t clip = layer->_clip_area;
    lv_area_t box;
    lv_obj_get_coords(o, &box);
    float ox = box.x1 + MID, oy = box.y1 + MID;

    lv_draw_arc_dsc_t a;
    lv_draw_arc_dsc_init(&a);
    a.center.x = (int)ox, a.center.y = (int)oy, a.radius = (uint16_t)(R_ARC + W_ARC / 2), a.width = W_ARC;
    bool edge = far_corner(&clip, ox, oy) > R_ARC - W_ARC;
    for (int bright = 0; bright < 2 && edge; bright++) { /* in short pieces: a big arc costs a lot even where nothing of it shows */
        int from = bright ? 0 : (int)r->deg / 15 * 15, to = bright ? (int)ceilf(r->deg) : 360;
        for (int s = from; s < to && (!bright || r->deg > .5f); s += 15) {
            float mid = (s + 7.5f) * RAD;
            if (!seen(&clip, ox + sinf(mid) * R_ARC, oy - cosf(mid) * R_ARC, 40)) continue;
            a.color = lv_color_hex(game_mix(r->ink, th->bg, bright ? 66 + s * 34 / 360 : 17)); /* brighter on its way round, like Rings */
            a.start_angle = (270 + s) % 360, a.end_angle = (270 + LV_MIN(s + 16, to)) % 360; /* a degree over the next piece: no seam */
            lv_draw_arc(layer, &a);
        }
    }
    if (edge && r->deg > .5f) spot(layer, ox, oy - R_ARC, W_ARC / 2, game_mix(r->ink, th->bg, 66), LV_OPA_COVER);
    lv_draw_line_dsc_t t;
    lv_draw_line_dsc_init(&t);
    t.round_start = t.round_end = 1;
    for (int i = 0; i < 60; i++) {
        float s = sinf(i * 6 * RAD), c = -cosf(i * 6 * RAD), in = i % 5 ? 204 : 198;
        if (!seen(&clip, ox + s * 205, oy + c * 205, 12)) continue;
        bool past = i * 6 <= r->deg;
        t.width = i % 5 ? 2 : 3;
        t.color = lv_color_hex(i % 5 ? game_mix(th->text, th->bg, past ? 45 : 22) : game_mix(th->text, th->bg, past ? 90 : 48));
        t.p1.x = (int)lroundf(ox + s * in), t.p1.y = (int)lroundf(oy + c * in);
        t.p2.x = (int)lroundf(ox + s * 210), t.p2.y = (int)lroundf(oy + c * 210);
        lv_draw_line(layer, &t);
    }
    if (r->turn) { /* the minutes, as on a diver's bezel */
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.font = DL_SMALL, d.align = LV_TEXT_ALIGN_CENTER;
        static const char *const num[12] = {"60", "5", "10", "15", "20", "25", "30", "35", "40", "45", "50", "55"};
        int h = lv_font_get_line_height(d.font);
        for (int i = 0; i < 12; i++) {
            float x = ox + sinf(i * 30 * RAD) * 176, y = oy - cosf(i * 30 * RAD) * 176;
            if (!seen(&clip, x, y, 20)) continue;
            bool past = i ? i * 30 <= r->deg : r->minutes >= 60;
            d.color = lv_color_hex(past ? th->text : game_mix(th->text, th->bg, 50)), d.text = num[i];
            lv_area_t at = {(int)x - 20, (int)y - h / 2, (int)x + 20, (int)y - h / 2 + h - 1};
            lv_draw_label(layer, &d, &at);
        }
    }
    if (r->mark >= 0) spot(layer, ox + sinf(r->mark * RAD) * R_ARC, oy - cosf(r->mark * RAD) * R_ARC, 4, th->text, LV_OPA_70);
    float hx = ox + sinf(r->deg * RAD) * R_ARC, hy = oy - cosf(r->deg * RAD) * R_ARC;
    if (!seen(&clip, hx, hy, 24)) return;
    if (r->turn) {
        spot(layer, ox + sinf(r->deg * RAD) * (R_ARC - 8), oy - cosf(r->deg * RAD) * (R_ARC - 8), R_KNOB + 4, th->bg, LV_OPA_COVER);
        spot(layer, ox + sinf(r->deg * RAD) * (R_ARC - 8), oy - cosf(r->deg * RAD) * (R_ARC - 8), R_KNOB, r->ink, LV_OPA_COVER);
        spot(layer, ox + sinf(r->deg * RAD) * (R_ARC - 8), oy - cosf(r->deg * RAD) * (R_ARC - 8), 5, th_on_accent(), LV_OPA_COVER);
    } else {
        spot(layer, hx, hy, W_ARC / 2 + 4, r->ink, LV_OPA_30); /* a glow round a bright head */
        spot(layer, hx, hy, W_ARC / 2, r->ink, LV_OPA_COVER);
        spot(layer, hx, hy, 3, th->text, LV_OPA_COVER);
    }
}

static void dirty(lv_obj_t *o, float from, float to, float deep) /* the bezel between two angles */
{
    if (from > to) { float x = from; from = to, to = x; }
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    if (to - from > 180) { lv_obj_invalidate(o); return; }
    for (float d = from;; d = fminf(d + 12, to)) {
        float s = sinf(d * RAD), c = -cosf(d * RAD), next = fminf(d + 12, to), s2 = sinf(next * RAD), c2 = -cosf(next * RAD);
        float x[4] = {s * deep, s * 232, s2 * deep, s2 * 232}, y[4] = {c * deep, c * 232, c2 * deep, c2 * 232};
        float x1 = x[0], x2 = x[0], y1 = y[0], y2 = y[0];
        for (int k = 1; k < 4; k++) x1 = fminf(x1, x[k]), x2 = fmaxf(x2, x[k]), y1 = fminf(y1, y[k]), y2 = fmaxf(y2, y[k]);
        lv_area_t a = {at.x1 + (int)(MID + x1) - 13, at.y1 + (int)(MID + y1) - 13, at.x1 + (int)(MID + x2) + 13, at.y1 + (int)(MID + y2) + 13};
        lv_obj_invalidate_area(o, &a);
        if (next >= to) break;
    }
}

void dl_rim_set(lv_obj_t *o, float deg, uint32_t ink)
{
    rim_t *r = lv_obj_get_user_data(o);
    deg = fmaxf(0, fminf(deg, 360));
    if (ink != r->ink) lv_obj_invalidate(o);
    else if (fabsf(deg - r->deg) < .2f) return;
    else dirty(o, r->deg, deg, r->turn ? 156 : 196);
    r->deg = deg, r->ink = ink;
}

static void rim_to(lv_obj_t *o, int minutes, float exact) /* exact: where the knob is, between two minutes while it is dragged */
{
    rim_t *r = lv_obj_get_user_data(o);
    bool hour = (minutes >= 60) != (r->minutes >= 60);
    r->minutes = minutes;
    if (hour) dirty(o, 0, 1, 156);
    float turn = fmodf(exact, 60);
    dl_rim_set(o, turn > 0 || exact <= 0 ? turn * 6 : 360, r->ink);
}
void dl_rim_minutes(lv_obj_t *o, int minutes) { rim_to(o, minutes, (float)minutes); }

void dl_rim_mark(lv_obj_t *o, float deg)
{
    rim_t *r = lv_obj_get_user_data(o);
    if (r->mark == deg) return;
    if (r->mark >= 0) dirty(o, r->mark, r->mark, 210);
    r->mark = deg;
    if (deg >= 0) dirty(o, deg, deg, 210);
}

static float angle_of(lv_obj_t *o, const lv_point_t *p, float *radius)
{
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    float dx = p->x - (at.x1 + MID), dy = p->y - (at.y1 + MID);
    if (radius) *radius = sqrtf(dx * dx + dy * dy);
    float d = atan2f(dx, -dy) / RAD;
    return d < 0 ? d + 360 : d;
}
static float apart(float a, float b) { float d = fmodf(a - b + 540, 360) - 180; return d; }

static void rim_input(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    rim_t *r = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) { lv_free(r); return; }
    if (code == LV_EVENT_HIT_TEST) { /* only round the knob: everything else goes to what lies below */
        lv_hit_test_info_t *h = lv_event_get_param(e);
        float far, d = angle_of(o, h->point, &far);
        h->res = r->turn && far > 160 && fabsf(apart(d, r->deg)) < 24;
        return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    float far, d = angle_of(o, &p, &far);
    if (code == LV_EVENT_PRESSED) { r->at = d, r->total = (float)r->minutes; return; }
    if (code == LV_EVENT_PRESSING) {
        if (far < 60) return; /* near the middle the angle means nothing */
        r->total += apart(d, r->at) / 6, r->at = d;
        r->total = fmaxf(0, fminf(r->total, 23 * 60 + 59));
        int m = (int)lroundf(r->total);
        bool step = m != r->minutes;
        rim_to(o, m, r->total);
        if (!step) return;
        sound_play(SFX_TICK);
        r->turn(m, false);
        return;
    }
    dl_rim_minutes(o, r->minutes); /* it settles on the minute */
    r->turn(r->minutes, true);
}

lv_obj_t *dl_rim(lv_obj_t *scr, void (*turn)(int, bool))
{
    rim_t *r = lv_malloc(sizeof *r);
    LV_ASSERT_MALLOC(r);
    *r = (rim_t){.turn = turn, .mark = -1, .ink = th->accent};
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE); /* turning it is not a swipe */
    lv_obj_add_flag(o, LV_OBJ_FLAG_ADV_HITTEST);
    if (!turn) lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(o, r);
    lv_obj_add_event_cb(o, rim_draw, LV_EVENT_DRAW_MAIN, r);
    lv_obj_add_event_cb(o, rim_input, LV_EVENT_ALL, r);
    return o;
}

/* ---------- digits ---------- */

typedef struct { const lv_font_t *font; char text[16]; uint32_t ink; int dx, dy; } digits_t;

static int cell(const lv_font_t *f, const char *text, int i) /* the widest digit's place after the last ':', its own width before */
{
    const char *last = strrchr(text, ':');
    if (text[i] < '0' || text[i] > '9' || !last || text + i < last) return lv_font_get_glyph_width(f, (uint32_t)text[i], 0);
    int w = 0;
    for (char k = '0'; k <= '9'; k++) w = LV_MAX(w, (int)lv_font_get_glyph_width(f, (uint32_t)k, 0));
    return w;
}

static void digits_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    const digits_t *d = lv_event_get_user_data(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    lv_draw_label_dsc_t l;
    lv_draw_label_dsc_init(&l);
    l.align = LV_TEXT_ALIGN_CENTER, l.text_local = 1, l.color = lv_color_hex(d->ink);
    const lv_font_t *f = d->font;
    int x = at.x1, base = at.y1 + lv_font_get_line_height(f) - f->base_line;
    for (const char *c = d->text; *c; c++) {
        if (*c == '.') f = DL_BIG, l.color = lv_color_hex(d->ink == th->text ? th->accent : d->ink);
        char t[2] = {*c, 0};
        int w = cell(f, d->text, (int)(c - d->text)), h = lv_font_get_line_height(f), y = base - (h - f->base_line);
        lv_area_t a = {x - 4, y, x + w + 3, y + h - 1};
        l.font = f, l.text = t;
        if (a.x2 >= layer->_clip_area.x1 && a.x1 <= layer->_clip_area.x2) lv_draw_label(layer, &l, &a);
        x += w;
    }
}

void dl_digits_set(lv_obj_t *o, const char *text, uint32_t ink)
{
    digits_t *d = lv_obj_get_user_data(o);
    if (ink == d->ink && !strcmp(text, d->text)) return;
    lv_area_t at;
    lv_obj_get_coords(o, &at);
    const lv_font_t *f = d->font;
    int w = 0;
    bool same = strlen(text) == strlen(d->text);
    for (size_t i = 0; same && text[i]; i++) if (text[i] != d->text[i] && cell(d->font, text, (int)i) != cell(d->font, d->text, (int)i)) same = false; /* the minutes moved it */
    for (size_t i = 0; text[i]; i++) {
        if (text[i] == '.') f = DL_BIG;
        int c = cell(f, text, (int)i);
        if (same && ink == d->ink && text[i] != d->text[i]) { /* only the digits that changed */
            lv_area_t a = {at.x1 + w - 3, at.y1, at.x1 + w + c + 3, at.y2};
            lv_obj_invalidate_area(o, &a);
        }
        w += c;
    }
    if (ink != d->ink) lv_obj_invalidate(o);
    d->ink = ink;
    strlcpy(d->text, text, sizeof d->text);
    if (same) return;
    lv_obj_set_size(o, w, lv_font_get_line_height(d->font));
    lv_obj_align(o, LV_ALIGN_CENTER, d->dx, d->dy);
    lv_obj_invalidate(o);
}

void dl_digits_font(lv_obj_t *o, const lv_font_t *font)
{
    digits_t *d = lv_obj_get_user_data(o);
    if (d->font != font) d->font = font, d->text[0] = 0; /* laid out again by the next text */
}

static void digits_free(lv_event_t *e) { lv_free(lv_event_get_user_data(e)); }

lv_obj_t *dl_digits(lv_obj_t *scr, const lv_font_t *font, int dx, int dy)
{
    digits_t *d = lv_malloc(sizeof *d);
    LV_ASSERT_MALLOC(d);
    *d = (digits_t){.font = font, .dx = dx, .dy = dy};
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(o, d);
    lv_obj_add_event_cb(o, digits_draw, LV_EVENT_DRAW_MAIN, d);
    lv_obj_add_event_cb(o, digits_free, LV_EVENT_DELETE, d);
    return o;
}

/* ---------- keys and switches ---------- */

void dl_key_set(lv_obj_t *k, const char *icon, bool main)
{
    lv_label_set_text(lv_obj_get_child(k, 0), icon);
    th_fill(k, main ? th->accent : dl_soft(), main ? th_on_accent() : th->text);
}

lv_obj_t *dl_key(lv_obj_t *scr, int dx, int dy, int size, const char *icon, bool main, lv_event_cb_t cb)
{
    lv_obj_t *k = th_box(scr, 0, 0, size, size, LV_RADIUS_CIRCLE, th->bg), *l = lv_label_create(k);
    lv_obj_align(k, LV_ALIGN_CENTER, dx, dy);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(l, DL_ICONS, 0);
    lv_obj_center(l);
    dl_key_set(k, icon, main);
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, NULL);
    return k;
}

lv_obj_t *dl_pill(lv_obj_t *scr, int dy, int w, const char *icon, const char *text, bool main, lv_event_cb_t cb)
{
    uint32_t fill = main ? th->accent : dl_soft(), ink = main ? th_on_accent() : th->text;
    lv_obj_t *k = th_box(scr, 0, 0, w, 64, 32, fill);
    lv_obj_align(k, LV_ALIGN_CENTER, 0, dy);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    th_press(k, fill);
    lv_obj_t *l = th_text(k, DL_BODY, ink, text);
    lv_obj_align(l, LV_ALIGN_CENTER, icon ? 20 : 0, 0);
    if (icon) {
        lv_obj_t *i = lv_label_create(k);
        lv_obj_set_style_text_font(i, DL_ICONS, 0), lv_obj_set_style_text_color(i, lv_color_hex(ink), 0);
        lv_label_set_text(i, icon);
        lv_obj_align_to(i, l, LV_ALIGN_OUT_LEFT_MID, -10, 0);
    }
    lv_obj_add_event_cb(k, cb, LV_EVENT_CLICKED, NULL);
    return k;
}

void dl_switch_set(lv_obj_t *s, bool on)
{
    lv_obj_set_style_bg_color(s, lv_color_hex(on ? th->accent : game_mix(th->text, th->bg, 24)), 0);
    lv_obj_t *k = lv_obj_get_child(s, 0);
    lv_obj_set_style_bg_color(k, lv_color_hex(on ? th_on_accent() : game_mix(th->text, th->bg, 78)), 0);
    lv_obj_set_x(k, on ? 34 : 4);
}

lv_obj_t *dl_switch(lv_obj_t *parent, bool on, lv_event_cb_t cb, void *user)
{
    lv_obj_t *s = th_box(parent, 0, 0, 72, 42, LV_RADIUS_CIRCLE, th->panel);
    lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s, 16);
    th_box(s, 4, 4, 34, 34, LV_RADIUS_CIRCLE, th->text);
    dl_switch_set(s, on);
    lv_obj_add_event_cb(s, cb, LV_EVENT_CLICKED, user);
    return s;
}
