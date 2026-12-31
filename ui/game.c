#include "game.h"
#include "extra.h"
#include "phone.h"
#include "power.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define SCR 466
#define TICK_MOST 200 /* a hitch slows the game down, it does not jump */
#define CARD_MS 400 /* a finger still busy with the game does not press the card that comes up under it */
#define END_MS 800 /* a look at the last position before the card */

static games_keep_t keep;

static struct {
    game_t *g;
    lv_obj_t *scr, *top, *head, *sub, *hint, *foot, *card;
    lv_timer_t *tick, *end;
    int phase, score;
    uint32_t card_at;
    bool new_best, unsaved, touched;
    uint32_t last;
    char title[32], big[16], state[96];
} gm;

void games_keep(games_keep_t *k) { *k = keep; }
void games_restore(const games_keep_t *k) { keep = *k; }

uint32_t game_mix(uint32_t a, uint32_t b, int percent)
{
    return lv_color_to_u32(lv_color_mix(lv_color_hex(a), lv_color_hex(b), (lv_opa_t)(percent * 255 / 100))) & 0xFFFFFF;
}

int game_mode(void)
{
    int m = gm.g ? keep.mode[gm.g->at] : 0;
    return gm.g && m < gm.g->mode_n ? m : 0;
}

int game_phase(void) { return gm.phase; }
static int32_t *best(void) { return &keep.best[gm.g->at + game_mode()]; }

static void best_text(char *t, size_t n)
{
    int b = *best();
    if (!b) t[0] = 0;
    else if (gm.g->kind == BEST_WINS) snprintf(t, n, "Wins %d", b);
    else if (gm.g->kind == BEST_TIME) snprintf(t, n, "Best %d:%02d", b / 60, b % 60);
    else snprintf(t, n, gm.g->kind == BEST_MS ? "Best %d ms" : "Best %d", b);
}

static void report(void)
{
    if (!gm.g) return;
    static const char *const names[] = {"ready", "play", "paused", "over"};
    shell_state("%s phase=%s best=%d mode=%d", gm.state, names[gm.phase], (int)*best(), game_mode());
}

void game_state(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vsnprintf(gm.state, sizeof gm.state, fmt, a);
    va_end(a);
    report();
}

void game_head(const char *text, const char *sub)
{
    char t[32];
    if (!sub) best_text(t, sizeof t), sub = t;
    lv_label_set_text(gm.head, th_label(text));
    lv_label_set_text(gm.sub, th_label(sub));
    lv_obj_set_flag(gm.sub, LV_OBJ_FLAG_HIDDEN, !sub[0]);
}

static void took_best(int v)
{
    *best() = v;
    gm.unsaved = true, gm.new_best = gm.g->kind != BEST_WINS;
}

void game_score(int v)
{
    gm.score = v;
    if (gm.g->kind == BEST_HIGH && v > *best()) took_best(v);
    char t[12];
    snprintf(t, sizeof t, "%d", v);
    game_head(t, NULL);
}

void game_record(int v)
{
    if (gm.g->kind == BEST_WINS) took_best(*best() + 1);
    else if (!*best() || v < *best()) took_best(v < 1 ? 1 : v);
}

static void save(void)
{
    if (gm.unsaved) gm.unsaved = false, tools_save();
}

/* ---------- the card: paused or ended ---------- */

static void look(void);

static void begin(void)
{
    if (gm.card) lv_obj_delete(gm.card), gm.card = NULL;
    gm.g->live = false, gm.phase = GAME_READY, gm.score = 0, gm.new_best = false;
    gm.g->fresh();
    look();
}

static bool hasty(void) { return gm.g && gm.card && lv_tick_elaps(gm.card_at) < CARD_MS; }
static void restart_cb(lv_event_t *e) { (void)e; if (hasty()) return; sound_play(SFX_TAP); begin(); }
static void exit_cb(lv_event_t *e) { (void)e; if (!hasty()) shell_menu(); }

static void resume(void)
{
    if (gm.card) lv_obj_delete(gm.card), gm.card = NULL;
    gm.phase = gm.g->action ? GAME_READY : GAME_PLAY;
    look();
}
static void resume_cb(lv_event_t *e) { (void)e; sound_play(SFX_TAP); resume(); }

static void card(const char *title, const char *big, bool paused)
{
    if (gm.card) lv_obj_delete(gm.card);
    gm.card_at = lv_tick_get();
    lv_obj_t *o = gm.card = th_box(gm.scr, 0, 0, SCR, SCR, 0, th->bg);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); /* the board under it takes nothing */
    lv_obj_t *t = th_text(o, th->body, big[0] ? th->accent : th->text, title);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, big[0] ? 62 : 120);
    if (big[0]) {
        lv_obj_t *n = th_text(o, th->big, th->text, big);
        th_fit(n, 340);
        lv_obj_align(n, LV_ALIGN_TOP_MID, 0, 112);
    }
    char b[32];
    best_text(b, sizeof b);
    bool first = gm.new_best && !paused;
    lv_obj_align(th_text(o, th->small, first ? th->accent : th->dim, first ? "New best" : b), LV_ALIGN_TOP_MID, 0, 184);
    uint32_t ink = th_on_accent();
    th_key(o, 93, 228, 280, 64, th->small, paused ? "Go on" : "Play again", th->accent, ink, paused ? resume_cb : restart_cb, NULL);
    if (paused) {
        th_key(o, 93, 302, 136, 64, th->small, "Restart", th->panel, th->text, restart_cb, NULL);
        th_key(o, 237, 302, 136, 64, th->small, "Exit", th->panel, th->text, exit_cb, NULL);
    } else {
        th_key(o, 133, 302, 200, 64, th->small, "Exit", th->panel, th->text, exit_cb, NULL);
    }
}

void game_stop(const char *title)
{
    if (!gm.g || gm.card || gm.phase == GAME_OVER) return;
    char t[16] = "";
    if (gm.g->kind == BEST_HIGH) snprintf(t, sizeof t, "%d", gm.score);
    gm.phase = GAME_PAUSED;
    card(title, t, true);
    save();
    look();
}

static void top_cb(lv_event_t *e)
{
    (void)e;
    if (!gm.g->live) { shell_menu(); return; }
    sound_play(SFX_TAP);
    game_stop("Paused");
}

static void end_card(lv_timer_t *t)
{
    (void)t;
    gm.end = NULL;
    card(gm.title, gm.big, false);
}

void game_over(const char *title, const char *big)
{
    if (gm.phase == GAME_OVER) return;
    if (gm.card) lv_obj_delete(gm.card), gm.card = NULL; /* it ended under the pause: the watch had one more move */
    gm.phase = GAME_OVER, gm.g->live = false;
    snprintf(gm.title, sizeof gm.title, "%s", title);
    if (big) snprintf(gm.big, sizeof gm.big, "%s", big);
    else snprintf(gm.big, sizeof gm.big, "%d", gm.score);
    save();
    if (gm.g->open_end) game_head(title, NULL);
    else gm.end = lv_timer_create(end_card, END_MS, NULL), lv_timer_set_repeat_count(gm.end, 1);
    look();
}

/* ---------- the frame ---------- */

static void foot_cb(lv_event_t *e)
{
    (void)e;
    sound_play(SFX_TAP);
    if (gm.phase == GAME_READY) { /* another mode: nothing is lost before the first move */
        keep.mode[gm.g->at] = (uint8_t)((game_mode() + 1) % gm.g->mode_n);
        gm.unsaved = true;
    }
    begin();
}

static void look(void) /* which keys and hints this phase has */
{
    bool ready = gm.phase == GAME_READY, first = ready && !gm.g->live, ended = gm.phase == GAME_OVER;
    lv_label_set_text(lv_obj_get_child(gm.top, 0), gm.g->live ? LV_SYMBOL_PAUSE : LV_SYMBOL_CLOSE);
    bool foot = (first && gm.g->mode_n) || (ended && gm.g->open_end);
    lv_obj_set_flag(gm.foot, LV_OBJ_FLAG_HIDDEN, !foot);
    if (foot) {
        char t[40];
        snprintf(t, sizeof t, LV_SYMBOL_REFRESH " %s", ended ? "Play again" : gm.g->modes[game_mode()]);
        lv_label_set_text(lv_obj_get_child(gm.foot, 0), th_label(t));
        th_fill(gm.foot, ended ? th->accent : th->panel, ended ? th_on_accent() : th->text);
    }
    bool hint = ready && gm.g->hint;
    lv_obj_set_flag(gm.hint, LV_OBJ_FLAG_HIDDEN, !hint);
    if (hint) lv_label_set_text(gm.hint, th_label(gm.g->hint));
    if (gm.tick) (gm.phase == GAME_PLAY ? lv_timer_resume : lv_timer_pause)(gm.tick);
    gm.last = lv_tick_get();
    report();
}

void game_go(void)
{
    if (gm.phase != GAME_READY) return;
    gm.phase = GAME_PLAY, gm.g->live = true;
    look();
}

void game_period(int ms) { if (gm.tick) lv_timer_set_period(gm.tick, (uint32_t)ms); }

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    if (!power_display_on() || sound_forced() || phone_where()) { game_stop("Paused"); return; } /* dark, an alarm, a call */
    uint32_t now = lv_tick_get(), ms = now - gm.last;
    gm.last = now;
    gm.g->tick((float)LV_MIN(ms, TICK_MOST) / 1000.0f);
}

static void touch_cb(lv_event_t *e)
{
    lv_indev_t *in = lv_indev_active();
    if (!in || !gm.g || gm.card || gm.phase == GAME_OVER) return;
    lv_event_code_t code = lv_event_get_code(e);
    int what = code == LV_EVENT_PRESSED ? GAME_DOWN : code == LV_EVENT_PRESSING ? GAME_MOVE : code == LV_EVENT_LONG_PRESSED ? GAME_HOLD : GAME_UP;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if (what == GAME_MOVE && !gm.touched) gm.g->touch(GAME_DOWN, p.x, p.y); /* it slid here from a key: LVGL does not say "pressed" */
    gm.touched = what != GAME_UP;
    gm.g->touch(what, p.x, p.y);
}

static lv_obj_t *top_key(lv_obj_t *scr, lv_event_cb_t cb) /* the round key at the very top */
{
    return th_key(scr, SCR / 2 - 30, 3, 60, 50, th->small, LV_SYMBOL_CLOSE, th->panel, th->text, cb, NULL);
}
lv_obj_t *game_exit_key(lv_obj_t *scr) { return top_key(scr, exit_cb); }

void game_open(lv_obj_t *scr, game_t *g)
{
    memset(&gm, 0, sizeof gm);
    gm.g = g, gm.scr = scr;
    lv_obj_set_style_bg_image_src(scr, NULL, 0); /* no dots behind a board */
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 54);
    gm.head = th_text(row, th->body, th->text, "");
    gm.sub = th_text(row, th->small, th->dim, "");
    gm.hint = th_text(scr, th->small, th->dim, "");
    lv_obj_align(gm.hint, LV_ALIGN_TOP_MID, 0, g->hint_y);
    gm.foot = th_key(scr, SCR / 2 - 113, GAME_FOOT_Y, 226, 48, th->small, "", th->panel, th->text, foot_cb, NULL);
    gm.top = top_key(scr, top_cb);
    lv_obj_remove_flag(gm.top, LV_OBJ_FLAG_PRESS_LOCK), lv_obj_remove_flag(gm.foot, LV_OBJ_FLAG_PRESS_LOCK); /* a swipe that starts on a key is a swipe */
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    static const lv_event_code_t codes[] = {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_LONG_PRESSED, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST};
    for (int i = 0; i < 5; i++) lv_obj_add_event_cb(scr, touch_cb, codes[i], NULL);
    if (g->tick) gm.tick = lv_timer_create(tick_cb, (uint32_t)g->period, NULL);
    if (g->live && g->keeps) {
        gm.phase = GAME_PLAY;
        g->draw();
        look();
    } else begin();
}

void game_close(void)
{
    if (gm.tick) lv_timer_delete(gm.tick);
    if (gm.end) lv_timer_delete(gm.end);
    if (gm.g && !gm.g->keeps) gm.g->live = false;
    save();
    gm.tick = gm.end = NULL, gm.g = NULL, gm.card = NULL;
}

bool game_button(int id)
{
    if (id != FOB_BTN_PWR || !gm.g) return false;
    if (gm.phase == GAME_PAUSED) resume();
    else if (gm.phase == GAME_OVER) { if (gm.end) return true; begin(); } /* not before the card is up */
    else if (gm.g->live) game_stop("Paused");
    else return false;
    return true;
}

/* ---------- the canvas ---------- */

bool cvs_make(cvs_t *c, lv_obj_t *parent, int x, int y, int w, int h, uint32_t rim)
{
    lv_obj_t *r = th_box(parent, x - 4, y - 4, w + 8, h + 8, 6, th->bg);
    lv_obj_set_style_border_width(r, 2, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(rim), 0);
    c->obj = lv_canvas_create(parent);
    lv_obj_set_pos(c->obj, x, y);
    lv_obj_set_size(c->obj, w, h);
    lv_obj_remove_flag(c->obj, LV_OBJ_FLAG_CLICKABLE);
    c->buf = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, 0);
    if (!c->buf) {
        lv_obj_delete(c->obj);
        c->obj = NULL, c->px = NULL;
        return false;
    }
    lv_canvas_set_draw_buf(c->obj, c->buf);
    c->w = w, c->h = h, c->stride = c->buf->header.stride, c->px = (uint16_t *)c->buf->data;
    return true;
}

void cvs_free(cvs_t *c)
{
    /* the screen lives until the fade ends: drop the source first, or the refresh reads freed pixels */
    if (c->obj) lv_image_set_src(c->obj, NULL);
    if (c->buf) lv_draw_buf_destroy(c->buf);
    c->buf = NULL, c->obj = NULL, c->px = NULL;
}

void cvs_rect(cvs_t *c, int x, int y, int w, int h, uint32_t col)
{
    if (!c->px) return;
    if (x < 0) w += x, x = 0;
    if (y < 0) h += y, y = 0;
    if (x + w > c->w) w = c->w - x;
    if (y + h > c->h) h = c->h - y;
    if (w <= 0 || h <= 0) return;
    uint16_t v = lv_color_to_u16(lv_color_hex(col));
    for (int j = 0; j < h; j++) {
        uint16_t *row = (uint16_t *)((uint8_t *)c->px + (size_t)(y + j) * c->stride) + x;
        for (int i = 0; i < w; i++) row[i] = v;
    }
}

void cvs_clear(cvs_t *c, uint32_t col) { cvs_rect(c, 0, 0, c->w, c->h, col); }

void cvs_disc(cvs_t *c, int cx, int cy, int r, uint32_t col)
{
    for (int y = -r; y <= r; y++) {
        int span = (int)(sqrtf((float)(r * r - y * y)) + 0.5f);
        cvs_rect(c, cx - span, cy + y, span * 2 + 1, 1, col);
    }
}

void cvs_show(cvs_t *c, int x, int y, int w, int h)
{
    if (!c->obj) return;
    lv_area_t o, a;
    lv_obj_get_coords(c->obj, &o);
    a.x1 = o.x1 + LV_MAX(x, 0), a.y1 = o.y1 + LV_MAX(y, 0);
    a.x2 = LV_MIN(o.x1 + x + w - 1, o.x2), a.y2 = LV_MIN(o.y1 + y + h - 1, o.y2);
    if (a.x1 <= a.x2 && a.y1 <= a.y2) lv_obj_invalidate_area(c->obj, &a);
}
