/* The controls every app shares: keys, chips, the slider with - and +, the number wheel, lists and their rows. */
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SCR 466

uint32_t th_on_accent(void) /* dark or light, whichever reads better */
{
    if (th == &themes[TH_APPLE]) return 0xFFFFFF;
    return lv_color_luminance(lv_color_hex(th->accent)) < 80 ? th->text : th->bg;
}

void th_fill(lv_obj_t *o, uint32_t fill, uint32_t ink)
{
    lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0);
    th_press(o, fill);
    lv_obj_t *l = lv_obj_get_child(o, 0);
    if (l) lv_obj_set_style_text_color(l, lv_color_hex(ink), 0);
}

lv_obj_t *th_key(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font, const char *text, uint32_t fill, uint32_t ink,
                 lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = th_box(parent, x, y, w, h, th->radius < h / 2 ? th->radius : h / 2, fill);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(th_text(b, font, ink, text));
    th_press(b, fill);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

void th_chip_set(lv_obj_t *chip, bool on) /* on: tinted, with a rim; a full accent fill is for the main key */
{
    th_fill(chip, on ? lv_color_to_u32(lv_color_mix(lv_color_hex(th->accent), lv_color_hex(th->bg), LV_OPA_30)) & 0xFFFFFF : th->panel, on ? th->text : th->dim);
    lv_obj_set_style_border_color(chip, lv_color_hex(th->accent), 0);
    lv_obj_set_style_border_width(chip, on ? 2 : 0, 0);
}

lv_obj_t *th_chip(lv_obj_t *parent, int x, int y, int w, int h, const char *text, bool on, lv_event_cb_t cb, void *user)
{
    lv_obj_t *c = th_key(parent, x, y, w, h, th->small, text, th->panel, th->text, cb, user);
    th_chip_set(c, on);
    return c;
}

lv_obj_t *th_title(lv_obj_t *parent, const char *text)
{
    lv_obj_t *l = th_text(parent, th->small, th->dim, text);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 32);
    return l;
}

/* ---------- a list of rows that scrolls; at its top a swipe down still goes back ---------- */

static void list_scrolled(lv_event_t *e) /* a list at its top must not take a pull down, or no gesture comes of it */
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    lv_obj_set_scroll_dir(o, lv_obj_get_scroll_y(o) > 0 ? LV_DIR_VER : LV_DIR_BOTTOM);
}

lv_obj_t *th_list(lv_obj_t *scr, const char *title)
{
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(o, 8, 0);
    lv_obj_set_style_pad_top(o, 36, 0);
    lv_obj_set_style_pad_bottom(o, 96, 0); /* the last row can come up to where the glass is wide */
    lv_obj_set_scroll_dir(o, LV_DIR_BOTTOM);
    lv_obj_add_event_cb(o, list_scrolled, LV_EVENT_SCROLL, NULL);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_t *l = th_text(o, th->small, th->dim, title);
    lv_obj_set_style_pad_bottom(l, 12, 0);
    return o;
}

lv_obj_t *th_row(lv_obj_t *list, const char *name, const char *value, lv_event_cb_t cb, void *user)
{
    lv_obj_t *r = th_box(list, 0, 0, 362, 68, th->radius < 22 ? th->radius : 22, th->panel);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    th_press(r, th->panel);
    lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *l = th_text(r, th->small, th->text, name);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 20, 0);
    if (value) {
        lv_obj_t *v = th_text(r, th->small, th->dim, value);
        lv_obj_align(v, LV_ALIGN_RIGHT_MID, -20, 0);
    }
    return r;
}

/* ---------- the slider: drag it anywhere, or tap its ends for one step ---------- */

typedef struct {
    int min, max, step, v, from, x;
    bool moved, stepped;
    void (*text)(char *out, size_t n, int v);
    void (*cb)(int v, bool done);
    lv_obj_t *label, *bar, *less, *more;
} slider_t;
#define SL_END 70 /* the width of an end */

static void slider_show(slider_t *s)
{
    char t[40];
    s->text(t, sizeof t, s->v);
    lv_label_set_text(s->label, th_label(t));
    lv_bar_set_value(s->bar, s->v, LV_ANIM_OFF);
}

static bool slider_to(slider_t *s, int v)
{
    v = s->min + (v - s->min + s->step / 2) / s->step * s->step;
    v = v < s->min ? s->min : v > s->max ? s->max : v;
    if (v == s->v) return false;
    s->v = v;
    slider_show(s);
    return true;
}

static void slider_input(lv_event_t *e)
{
    slider_t *s = lv_event_get_user_data(e);
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) { lv_free(s); return; }
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    int end = p.x < a.x1 + SL_END ? -1 : p.x > a.x2 - SL_END ? 1 : 0;
    switch (code) {
    case LV_EVENT_PRESSED:
        s->from = s->v, s->x = p.x, s->moved = s->stepped = false;
        if (end) lv_obj_set_style_text_color(end < 0 ? s->less : s->more, lv_color_hex(th->accent), 0);
        break;
    case LV_EVENT_PRESSING:
        if (!s->moved && LV_ABS(p.x - s->x) > 10) s->moved = true, s->x = p.x, s->from = s->v;
        if (s->moved && slider_to(s, s->from + (p.x - s->x) * (s->max - s->min) / lv_obj_get_width(s->bar))) s->cb(s->v, false);
        break;
    case LV_EVENT_SHORT_CLICKED:
        if (!s->moved && end && slider_to(s, s->v + end * s->step)) s->cb(s->v, true);
        break;
    case LV_EVENT_LONG_PRESSED_REPEAT:
        if (!s->moved && end && slider_to(s, s->v + end * s->step)) s->stepped = true, s->cb(s->v, false);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        lv_obj_set_style_text_color(s->less, lv_color_hex(th->text), 0);
        lv_obj_set_style_text_color(s->more, lv_color_hex(th->text), 0);
        if (s->moved || s->stepped) s->cb(s->v, true);
        break;
    default: break;
    }
}

lv_obj_t *th_slider(lv_obj_t *parent, int y, int min, int max, int step, int v, void (*text)(char *, size_t, int), void (*cb)(int, bool))
{
    slider_t *s = lv_malloc(sizeof *s);
    LV_ASSERT_MALLOC(s);
    *s = (slider_t){.min = min, .max = max, .step = step, .v = v, .text = text, .cb = cb};
    lv_obj_t *o = th_box(parent, (SCR - 362) / 2, y, 362, 84, th->radius < 28 ? th->radius : 28, th->panel);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    s->label = th_text(o, th->small, th->text, "");
    lv_obj_align(s->label, LV_ALIGN_TOP_MID, 0, 13);
    s->bar = lv_bar_create(o);
    lv_obj_remove_flag(s->bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s->bar, 362 - 2 * SL_END, 16);
    lv_obj_align(s->bar, LV_ALIGN_TOP_MID, 0, 50);
    lv_bar_set_range(s->bar, min, max);
    for (int part = 0; part < 2; part++) {
        lv_style_selector_t sel = part ? LV_PART_INDICATOR : LV_PART_MAIN;
        lv_obj_set_style_radius(s->bar, th->radius < 8 ? th->radius : 8, sel);
        lv_obj_set_style_bg_opa(s->bar, LV_OPA_COVER, sel);
        lv_obj_set_style_bg_color(s->bar, lv_color_hex(part ? th->accent : th->faint), sel);
    }
    s->less = th_text(o, th->body, th->text, "\xE2\x88\x92"); /* minus */
    s->more = th_text(o, th->body, th->text, "+");
    lv_obj_align(s->less, LV_ALIGN_CENTER, SL_END / 2 - 181, 0);
    lv_obj_align(s->more, LV_ALIGN_CENTER, 181 - SL_END / 2, 0);
    slider_show(s);
    lv_obj_add_event_cb(o, slider_input, LV_EVENT_ALL, s);
    return o;
}

/* ---------- the number wheel: 0..count-1 round and round; the middle reads big, like the menu's lens ---------- */

#define WH_PITCH 60
typedef struct {
    int count, v;
    float pos, speed, from, to; /* rows */
    int y;
    uint32_t t;
    bool moved;
    void (*cb)(lv_obj_t *wheel, int v, bool done);
} wheel_t;

static int wheel_mod(const wheel_t *w, int i) { return ((i % w->count) + w->count) % w->count; }

static void wheel_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    const wheel_t *w = lv_event_get_user_data(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t box, clip = layer->_clip_area;
    lv_obj_get_coords(o, &box);
    int cy = (box.y1 + box.y2) / 2, mid = (int)lroundf(w->pos);
    lv_area_t band[3] = {{box.x1, cy - WH_PITCH / 2, box.x2, cy + WH_PITCH / 2 - 1},
                         {box.x1, box.y1, box.x2, cy - WH_PITCH / 2 - 1},
                         {box.x1, cy + WH_PITCH / 2, box.x2, box.y2}};
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = lv_color_hex(th->panel), r.radius = th->radius < 16 ? th->radius : 16;
    lv_draw_rect(layer, &r, &band[0]);
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.align = LV_TEXT_ALIGN_CENTER, d.text_local = 1;
    for (int b = 0; b < 3; b++) {
        lv_area_t c = {LV_MAX(clip.x1, band[b].x1), LV_MAX(clip.y1, band[b].y1), LV_MIN(clip.x2, band[b].x2), LV_MIN(clip.y2, band[b].y2)};
        if (c.x1 > c.x2 || c.y1 > c.y2) continue;
        layer->_clip_area = c;
        d.font = b ? th->body : th->big, d.color = lv_color_hex(b ? th->dim : th->text);
        int h = lv_font_get_line_height(d.font);
        for (int i = mid - 2; i <= mid + 2; i++) {
            char t[12];
            snprintf(t, sizeof t, "%02d", wheel_mod(w, i));
            int y = cy + (int)lroundf((i - w->pos) * WH_PITCH) - h / 2;
            lv_area_t a = {box.x1, y, box.x2, y + h - 1};
            d.text = t;
            lv_draw_label(layer, &d, &a);
        }
    }
    layer->_clip_area = clip;
}

static void wheel_pos(lv_obj_t *o, wheel_t *w, float pos)
{
    w->pos = pos;
    lv_obj_invalidate(o);
    int v = wheel_mod(w, (int)lroundf(pos));
    if (v == w->v) return;
    w->v = v;
    sound_play(SFX_TICK);
    w->cb(o, v, false);
}

static void wheel_roll(void *var, int32_t t)
{
    wheel_t *w = lv_obj_get_user_data(var);
    wheel_pos(var, w, w->from + (w->to - w->from) * t / 1024);
}

static void wheel_rest(lv_anim_t *a)
{
    wheel_t *w = lv_obj_get_user_data(a->var);
    w->pos = (float)wheel_mod(w, (int)lroundf(w->pos));
    w->cb(a->var, w->v, true);
}

static void wheel_input(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    wheel_t *w = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) { lv_free(w); return; }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (code == LV_EVENT_PRESSED) {
        lv_anim_delete(o, wheel_roll);
        w->y = p.y, w->t = lv_tick_get(), w->speed = 0, w->moved = false;
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        uint32_t ms = lv_tick_elaps(w->t);
        if (!w->moved && LV_ABS(p.y - w->y) < 6) return;
        w->moved = true;
        if (!ms) return;
        float d = (float)(w->y - p.y) / WH_PITCH;
        w->speed += (d / ms - w->speed) * 0.4f;
        w->y = p.y, w->t = lv_tick_get();
        if (d != 0) wheel_pos(o, w, w->pos + d);
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    int off = p.y - (a.y1 + a.y2) / 2;
    if (lv_tick_elaps(w->t) > 80) w->speed = 0; /* it stood still before the finger left */
    w->from = w->pos;
    w->to = w->moved ? roundf(w->pos + fmaxf(-8, fminf(8, w->speed * 220))) /* a flick rolls on */
                     : roundf(w->pos) + (off > WH_PITCH / 2 ? 1 : off < -WH_PITCH / 2 ? -1 : 0);
    lv_anim_t an;
    lv_anim_init(&an);
    lv_anim_set_var(&an, o);
    lv_anim_set_exec_cb(&an, wheel_roll);
    lv_anim_set_values(&an, 0, 1024);
    lv_anim_set_duration(&an, 180 + (uint32_t)(fabsf(w->to - w->from) * 70));
    lv_anim_set_path_cb(&an, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&an, wheel_rest);
    lv_anim_start(&an);
}

lv_obj_t *th_wheel(lv_obj_t *parent, int x, int y, int w, int count, int v, void (*cb)(lv_obj_t *, int, bool))
{
    wheel_t *wh = lv_malloc(sizeof *wh);
    LV_ASSERT_MALLOC(wh);
    *wh = (wheel_t){.count = count, .v = v, .pos = (float)v, .cb = cb};
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, WH_PITCH + 2 * 48);
    lv_obj_set_pos(o, x, y);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE); /* rolling it down is not "back" */
    lv_obj_set_user_data(o, wh);
    lv_obj_add_event_cb(o, wheel_draw, LV_EVENT_DRAW_MAIN, wh);
    lv_obj_add_event_cb(o, wheel_input, LV_EVENT_ALL, wh);
    return o;
}

void th_wheel_set(lv_obj_t *o, int v)
{
    wheel_t *w = lv_obj_get_user_data(o);
    lv_anim_delete(o, wheel_roll);
    w->v = v, w->pos = (float)v;
    lv_obj_invalidate(o);
}
