#include "slide.h"
#include "power.h"
#include <string.h>

#define PAGES 12
static slide_show_t show;
static struct {
    bool on;
    lv_obj_t *to;            /* the screen that comes, NULL: pages */
    bool open;
    uint32_t ms;
    lv_draw_buf_t *pic[2];   /* pictures taken for this motion */
    lv_timer_t *timer;
} s;
static struct { lv_obj_t *tv, *page[PAGES]; int n, glass, of[2]; } p; /* glass: the page on the glass when it began; of: the pages in pic */

void slide_on_show(slide_show_t cb) { show = cb; }
bool slide_moving(void) { return s.on; }

void slide_rows(const slide_frame_t *f, int y, int n, uint16_t *out)
{
    int W = LV_HOR_RES, x = f->x;
    for (int r = y; r < y + n; r++, out += W) {
        if (x > 0) {
            memcpy(out, f->a + r * W + x, (size_t)(W - x) * 2);
            memcpy(out + W - x, f->b + r * W, (size_t)x * 2);
        } else if (r >= f->y) memcpy(out, f->b + (r - f->y) * W, (size_t)W * 2);
        else memcpy(out, f->a + r * W, (size_t)W * 2);
    }
}

static const uint16_t *glass(void) { return (const uint16_t *)lv_display_get_buf_active(NULL)->data; }

static bool popup(void) /* something lies over the screens: it cannot move with them */
{
    lv_obj_t *top = lv_layer_top();
    for (uint32_t i = 0; i < lv_obj_get_child_count(top); i++)
        if (!lv_obj_has_flag(lv_obj_get_child(top, (int32_t)i), LV_OBJ_FLAG_HIDDEN)) return true;
    return false;
}

static bool picture(int k, lv_obj_t *o)
{
    if (!s.pic[k]) s.pic[k] = lv_draw_buf_create((uint32_t)LV_HOR_RES, (uint32_t)LV_VER_RES, LV_COLOR_FORMAT_RGB565, (uint32_t)LV_HOR_RES * 2);
    if (!s.pic[k] || lv_snapshot_take_to_draw_buf(o, LV_COLOR_FORMAT_RGB565, s.pic[k]) != LV_RESULT_OK) return false;
    if (lv_display_get_color_format(NULL) == LV_COLOR_FORMAT_RGB565_SWAPPED)
        lv_draw_sw_rgb565_swap(s.pic[k]->data, (uint32_t)(LV_HOR_RES * LV_VER_RES));
    return true;
}

static void screen_step(void *var, int32_t y)
{
    (void)var;
    const uint16_t *pic = (const uint16_t *)s.pic[0]->data;
    slide_frame_t f = {s.open ? glass() : pic, s.open ? pic : glass(), 0, y};
    show(&f);
}

static void end(void)
{
    if (!s.on) return;
    lv_anim_delete(&s, screen_step);
    if (s.timer) lv_timer_delete(s.timer);
    show(NULL);
    for (int k = 0; k < 2; k++)
        if (s.pic[k]) lv_draw_buf_destroy(s.pic[k]);
    memset(&s, 0, sizeof s);
    lv_display_enable_invalidation(NULL, true);
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    lv_timer_resume(lv_display_get_refr_timer(NULL)); /* what was waiting to be drawn at the start hides the new areas, and they do not wake it */
}

static void begin(lv_timer_cb_t cb, uint32_t period) /* LVGL's own frames stop, its buffer stays what the glass shows */
{
    s.on = true;
    lv_display_enable_invalidation(NULL, false);
    lv_timer_pause(lv_display_get_refr_timer(NULL));
    s.timer = lv_timer_create(cb, period, NULL);
}

/* ---------- from one screen to another ---------- */
static void screen_done(lv_anim_t *a) { (void)a; end(); }

static void screen_go(lv_timer_t *t) /* from LVGL's own task: the caller's stack may be too small to draw a screen */
{
    lv_timer_delete(t), s.timer = NULL;
    if (lv_screen_active() != s.to || popup() || !power_display_on() || !picture(0, s.to)) { end(); return; }
    lv_anim_t an;
    lv_anim_init(&an);
    lv_anim_set_var(&an, &s);
    lv_anim_set_exec_cb(&an, screen_step);
    lv_anim_set_values(&an, s.open ? LV_VER_RES : 0, s.open ? 0 : LV_VER_RES);
    lv_anim_set_duration(&an, s.ms);
    lv_anim_set_path_cb(&an, s.open ? lv_anim_path_ease_out : lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&an, screen_done);
    lv_anim_start(&an);
}

void slide_screen(lv_obj_t *to, bool open, uint32_t ms, bool drop_old)
{
    lv_obj_t *from = lv_screen_active();
    lv_indev_t *in = lv_indev_active();
    if (in) lv_indev_wait_release(in); /* the finger that opened this one does not press the next */
    bool was = s.on;
    end();
    if (show && !was && from != to && power_display_on() && !popup()) {
        begin(screen_go, 0);
        s.to = to, s.open = open, s.ms = ms;
    }
    lv_screen_load(to);
    if (drop_old && from != to) lv_obj_delete_async(from);
}

/* ---------- pages ---------- */
static const uint16_t *page_picture(int i, int other)
{
    if (i == p.glass) return glass();
    for (int k = 0; k < 2; k++)
        if (p.of[k] == i) return (const uint16_t *)s.pic[k]->data;
    int k = p.of[0] >= 0 && p.of[0] == other;
    p.of[k] = -1;
    show(NULL); /* the frame before may still be going out of this picture */
    if (!picture(k, p.page[i])) return NULL;
    p.of[k] = i;
    return (const uint16_t *)s.pic[k]->data;
}

static bool between(void)
{
    int x = lv_obj_get_scroll_x(p.tv);
    return x > 0 && x < (p.n - 1) * LV_HOR_RES && x % LV_HOR_RES;
}

static void pages_watch(lv_timer_t *t) /* the end, also if no event tells; and a call or an alarm must be seen */
{
    (void)t;
    if (popup() || !power_display_on() || (!between() && !lv_obj_is_scrolling(p.tv))) end();
}

static void pages_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (lv_event_get_target(e) != p.tv) return;
    if (code == LV_EVENT_DELETE) {
        if (s.on && !s.to) end();
        p.tv = NULL, p.n = 0;
        return;
    }
    if (s.on && s.to) return;
    if (code == LV_EVENT_SCROLL_END) {
        if (s.on && !between()) end();
        return;
    }
    if (!between() || !show || popup() || !power_display_on() || lv_screen_active() != lv_obj_get_screen(p.tv)) return;
    int x = lv_obj_get_scroll_x(p.tv), left = x / LV_HOR_RES;
    if (!s.on) {
        p.glass = x % LV_HOR_RES < LV_HOR_RES / 2 ? left : left + 1;
        p.of[0] = p.of[1] = -1;
        begin(pages_watch, 50);
    }
    const uint16_t *a = page_picture(left, left + 1), *b = a ? page_picture(left + 1, left) : NULL;
    if (!b) { end(); return; } /* no memory: LVGL draws them */
    slide_frame_t f = {a, b, x % LV_HOR_RES & ~1, 0};
    if (f.x) show(&f);
}

void slide_pages(lv_obj_t *tv, lv_obj_t *const *page, int n)
{
    p.tv = tv, p.n = n < PAGES ? n : PAGES;
    for (int i = 0; i < p.n; i++) p.page[i] = page[i];
    lv_obj_add_event_cb(tv, pages_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(tv, pages_cb, LV_EVENT_SCROLL_END, NULL);
    lv_obj_add_event_cb(tv, pages_cb, LV_EVENT_DELETE, NULL);
}
