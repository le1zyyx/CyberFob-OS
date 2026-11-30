/* The games: ten of their own; the eight ball and noughts and crosses live in apps.c. Each one
   is a screen with its own state and timer, reset on open and torn down on close. */
#include "extra.h"
#include "lvgl.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define SCR 466
#define CX (SCR / 2)

/* ---------- a small canvas: its pixels written straight, no per-pixel LVGL objects ---------- */
typedef struct {
    lv_obj_t *obj;
    lv_draw_buf_t *buf;
    uint16_t *px;
    int w, h, stride;
} cvs_t;

static bool cvs_make(cvs_t *c, lv_obj_t *parent, int x, int y, int w, int h)
{
    c->obj = lv_canvas_create(parent);
    lv_obj_set_pos(c->obj, x, y);
    lv_obj_set_size(c->obj, w, h);
    c->buf = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, 0);
    if (!c->buf) {
        lv_obj_delete(c->obj);
        c->obj = NULL;
        return false;
    }
    lv_canvas_set_draw_buf(c->obj, c->buf);
    c->w = w, c->h = h, c->stride = c->buf->header.stride, c->px = (uint16_t *)c->buf->data;
    return true;
}

static void cvs_free(cvs_t *c)
{
    /* the screen lives until the fade ends: drop the source first, or the refresh reads freed pixels */
    if (c->obj) lv_image_set_src(c->obj, NULL);
    if (c->buf) lv_draw_buf_destroy(c->buf);
    c->buf = NULL, c->obj = NULL, c->px = NULL;
}

static void cvs_rect(cvs_t *c, int x, int y, int w, int h, uint32_t col)
{
    if (!c->px || w <= 0 || h <= 0) return;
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

static void cvs_clear(cvs_t *c, uint32_t col) { cvs_rect(c, 0, 0, c->w, c->h, col); }

static void cvs_disc(cvs_t *c, int cx, int cy, int r, uint32_t col)
{
    for (int y = -r; y <= r; y++) {
        int span = (int)(sqrtf((float)(r * r - y * y)) + 0.5f);
        cvs_rect(c, cx - span, cy + y, span * 2 + 1, 1, col);
    }
}

static lv_obj_t *cap(lv_obj_t *scr, const char *text, int y)
{
    lv_obj_t *l = th_text(scr, th->small, th->dim, text);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_text_letter_space(l, 4, 0);
    return l;
}

static lv_obj_t *pill(lv_obj_t *scr, int y, int w, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *b = th_button(scr, text, false, cb);
    lv_obj_set_style_min_height(b, 0, 0); /* th_button wants 52: too tall this close to the rim */
    lv_obj_set_style_pad_ver(b, 6, 0);
    lv_obj_set_size(b, w, 40);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, y);
    return b;
}

/* ================= block blast: fill rows and columns of an 8x8 board ================= */
#define BLK_N 8
#define BLK_CELL 34
#define BLK_X ((SCR - BLK_N * BLK_CELL) / 2)
#define BLK_Y 86

static const struct { uint8_t n, w, h; int8_t x[5], y[5]; } blk_sh[] = {
    {1, 1, 1, {0}, {0}},
    {2, 2, 1, {0, 1}, {0, 0}},
    {2, 1, 2, {0, 0}, {0, 1}},
    {3, 3, 1, {0, 1, 2}, {0, 0, 0}},
    {3, 1, 3, {0, 0, 0}, {0, 1, 2}},
    {4, 2, 2, {0, 1, 0, 1}, {0, 0, 1, 1}},
    {4, 3, 2, {0, 1, 2, 0}, {0, 0, 0, 1}},
    {4, 3, 2, {0, 1, 2, 2}, {0, 0, 0, 1}},
    {4, 3, 2, {0, 1, 2, 1}, {0, 0, 0, 1}},
    {5, 3, 2, {0, 1, 2, 0, 2}, {0, 0, 0, 1, 1}},
    {3, 2, 2, {1, 0, 1}, {0, 1, 1}},
};
#define BLK_SHAPES ((int)(sizeof blk_sh / sizeof blk_sh[0]))
static const uint32_t blk_ink[6] = {0x3B82F6, 0xF59E0B, 0x10B981, 0xA855F7, 0xEF4444, 0x06B6D4};

static struct {
    lv_obj_t *cell[BLK_N * BLK_N], *slot[3], *mini[3][5], *score, *over, *again;
    uint8_t b[BLK_N * BLK_N];
    int8_t pid[3];
    int sel, sc;
    bool done;
} blk;

static void blk_paint(void)
{
    for (int i = 0; i < BLK_N * BLK_N; i++) {
        uint8_t v = blk.b[i];
        lv_obj_set_style_bg_color(blk.cell[i], lv_color_hex(v ? blk_ink[(v - 1) % 6] : th->panel), 0);
        lv_obj_set_style_bg_opa(blk.cell[i], v ? LV_OPA_COVER : LV_OPA_50, 0);
    }
    lv_label_set_text_fmt(blk.score, "%d", blk.sc);
    for (int s = 0; s < 3; s++) {
        int id = blk.pid[s];
        lv_obj_set_style_border_width(blk.slot[s], blk.sel == s ? 2 : 0, 0);
        lv_obj_set_style_border_color(blk.slot[s], lv_color_hex(th->accent), 0);
        for (int k = 0; k < 5; k++) {
            bool on = id >= 0 && k < blk_sh[id].n;
            if (!on) {
                lv_obj_add_flag(blk.mini[s][k], LV_OBJ_FLAG_HIDDEN);
                continue;
            }
            const int u = 10;
            int px = (80 - blk_sh[id].w * u) / 2 + blk_sh[id].x[k] * u;
            int py = (44 - blk_sh[id].h * u) / 2 + blk_sh[id].y[k] * u;
            lv_obj_set_pos(blk.mini[s][k], px, py);
            lv_obj_set_style_bg_color(blk.mini[s][k], lv_color_hex(blk_ink[id % 6]), 0);
            lv_obj_remove_flag(blk.mini[s][k], LV_OBJ_FLAG_HIDDEN);
        }
    }
    bool show = blk.done;
    lv_obj_set_flag(blk.over, LV_OBJ_FLAG_HIDDEN, !show);
    lv_obj_set_flag(blk.again, LV_OBJ_FLAG_HIDDEN, !show);
    int left = 0;
    for (int s = 0; s < 3; s++) left += blk.pid[s] >= 0;
    shell_state("block score=%d left=%d done=%d", blk.sc, left, blk.done);
}

static bool blk_fits(int id, int bx, int by)
{
    for (int i = 0; i < blk_sh[id].n; i++) {
        int x = bx + blk_sh[id].x[i], y = by + blk_sh[id].y[i];
        if (x < 0 || x >= BLK_N || y < 0 || y >= BLK_N || blk.b[y * BLK_N + x]) return false;
    }
    return true;
}

static bool blk_any_fit(void)
{
    for (int s = 0; s < 3; s++) {
        if (blk.pid[s] < 0) continue;
        for (int y = 0; y < BLK_N; y++)
            for (int x = 0; x < BLK_N; x++)
                if (blk_fits(blk.pid[s], x, y)) return true;
    }
    return false;
}

static void blk_refill(void)
{
    for (int s = 0; s < 3; s++) blk.pid[s] = (int8_t)(lv_rand(0, BLK_SHAPES - 1));
    blk.sel = -1;
}

static void blk_new(void)
{
    memset(blk.b, 0, sizeof blk.b);
    blk.sc = 0;
    blk.done = false;
    blk.sel = -1;
    blk_refill();
    blk_paint();
}

static void blk_score_lines(void)
{
    bool row[BLK_N] = {0}, col[BLK_N] = {0};
    int cleared = 0;
    for (int y = 0; y < BLK_N; y++) {
        bool all = true;
        for (int x = 0; x < BLK_N; x++) all = all && blk.b[y * BLK_N + x];
        row[y] = all;
    }
    for (int x = 0; x < BLK_N; x++) {
        bool all = true;
        for (int y = 0; y < BLK_N; y++) all = all && blk.b[y * BLK_N + x];
        col[x] = all;
    }
    for (int y = 0; y < BLK_N; y++)
        for (int x = 0; x < BLK_N; x++)
            if ((row[y] || col[x]) && blk.b[y * BLK_N + x]) blk.b[y * BLK_N + x] = 0, cleared++;
    if (cleared) blk.sc += cleared * 10, sound_play(SFX_WIN);
}

static void blk_cell_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (blk.done || blk.sel < 0) return;
    int id = blk.pid[blk.sel];
    if (id < 0) return;
    int cx = i % BLK_N, cy = i / BLK_N;
    int bx = cx - blk_sh[id].w / 2, by = cy - blk_sh[id].h / 2;
    if (!blk_fits(id, bx, by)) {
        sound_play(SFX_ERR);
        return;
    }
    for (int k = 0; k < blk_sh[id].n; k++) blk.b[(by + blk_sh[id].y[k]) * BLK_N + bx + blk_sh[id].x[k]] = (uint8_t)(id % 6 + 1);
    blk.sc += blk_sh[id].n;
    blk.pid[blk.sel] = -1;
    blk.sel = -1;
    sound_play(SFX_POP);
    blk_score_lines();
    bool empty = blk.pid[0] < 0 && blk.pid[1] < 0 && blk.pid[2] < 0;
    if (empty) blk_refill();
    if (!empty && !blk_any_fit()) blk.done = true;
    blk_paint();
}

static void blk_slot_cb(lv_event_t *e)
{
    int s = (int)(intptr_t)lv_event_get_user_data(e);
    if (blk.done || blk.pid[s] < 0) return;
    blk.sel = blk.sel == s ? -1 : s;
    sound_play(SFX_TICK);
    blk_paint();
}

static void blk_again_cb(lv_event_t *e)
{
    (void)e;
    blk_new();
    sound_play(SFX_TAP);
}

void g_block_open(lv_obj_t *scr)
{
    cap(scr, "БЛОКИ", 30);
    blk.score = th_text(scr, th->body, th->text, "0");
    lv_obj_align(blk.score, LV_ALIGN_TOP_MID, 0, 54);
    for (int i = 0; i < BLK_N * BLK_N; i++) {
        lv_obj_t *c = blk.cell[i] = th_box(scr, BLK_X + (i % BLK_N) * BLK_CELL + 2, BLK_Y + (i / BLK_N) * BLK_CELL + 2,
                                          BLK_CELL - 4, BLK_CELL - 4, 5, th->panel);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, blk_cell_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    for (int s = 0; s < 3; s++) {
        lv_obj_t *b = blk.slot[s] = th_box(scr, 107 + s * 84, 364, 80, 40, 6, th->panel);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, blk_slot_cb, LV_EVENT_CLICKED, (void *)(intptr_t)s);
        for (int k = 0; k < 5; k++) {
            lv_obj_t *m = blk.mini[s][k] = th_box(b, 0, 0, 9, 9, 2, th->text);
            lv_obj_add_flag(m, LV_OBJ_FLAG_IGNORE_LAYOUT);
        }
    }
    blk.over = th_text(scr, th->big ? th->big : th->body, th->accent, "ИГРА ОКОНЧЕНА");
    lv_obj_align(blk.over, LV_ALIGN_CENTER, 0, -40);
    blk.again = pill(scr, 40, 190, "ЗАНОВО", blk_again_cb);
    blk_new();
}

void g_block_close(void) { blk.score = NULL, blk.over = NULL, blk.done = true; }

/* ================= snake: wrap, boxed, a maze, or turbo ================= */
#define SN_N 20
#define SN_CELL 15
#define SN_X ((SCR - SN_N * SN_CELL) / 2)
#define SN_Y 80

static struct {
    cvs_t c;
    int8_t x[SN_N * SN_N], y[SN_N * SN_N];
    int len, dx, dy, fx, fy, sc, mode;
    bool alive;
    lv_obj_t *score, *mode_l, *over;
    lv_timer_t *tm;
} sn;

static const char *const sn_modes[4] = {"КЛАССИКА", "СТЕНЫ", "ЛАБИРИНТ", "ТУРБО"};

static bool sn_wall(int x, int y)
{
    if (sn.mode != 2) return false;
    if ((y == 6 && x >= 3 && x <= 9) || (x == 9 && y >= 6 && y <= 12)) return true;
    if ((y == 13 && x >= 10 && x <= 16) || (x == 15 && y >= 8 && y <= 13)) return true;
    if ((y == 3 && x >= 13 && x <= 17) || (x == 3 && y >= 14 && y <= 17)) return true;
    return false;
}

static bool sn_snake(int x, int y, int skip)
{
    for (int i = 0; i < sn.len - skip; i++)
        if (sn.x[i] == x && sn.y[i] == y) return true;
    return false;
}

static void sn_food(void)
{
    for (int tries = 0; tries < 400; tries++) {
        int x = (int)lv_rand(0, SN_N - 1), y = (int)lv_rand(0, SN_N - 1);
        if (!sn_snake(x, y, 0) && !sn_wall(x, y)) {
            sn.fx = x, sn.fy = y;
            return;
        }
    }
}

static void sn_draw(void)
{
    if (!sn.c.px) return;
    cvs_clear(&sn.c, th->bg);
    for (int y = 0; y < SN_N; y++)
        for (int x = 0; x < SN_N; x++)
            if (sn_wall(x, y)) cvs_rect(&sn.c, x * SN_CELL + 1, y * SN_CELL + 1, SN_CELL - 2, SN_CELL - 2, th->faint);
    cvs_disc(&sn.c, sn.fx * SN_CELL + SN_CELL / 2, sn.fy * SN_CELL + SN_CELL / 2, 6, th->good);
    for (int i = sn.len - 1; i >= 0; i--) {
        uint32_t ink = i == 0 ? th->accent : i < 4 ? th->text : th->dim;
        cvs_rect(&sn.c, sn.x[i] * SN_CELL + 2, sn.y[i] * SN_CELL + 2, SN_CELL - 4, SN_CELL - 4, ink);
    }
    lv_obj_invalidate(sn.c.obj);
    shell_state("snake score=%d len=%d mode=%d alive=%d", sn.sc, sn.len, sn.mode, sn.alive);
}

static void sn_over(void)
{
    sn.alive = false;
    lv_label_set_text(sn.over, "КОНЕЦ");
    lv_obj_remove_flag(sn.over, LV_OBJ_FLAG_HIDDEN);
    sound_play(SFX_LOSE);
}

static void sn_tick(lv_timer_t *t)
{
    (void)t;
    if (!sn.alive) return;
    int nx = sn.x[0] + sn.dx, ny = sn.y[0] + sn.dy;
    if (sn.mode == 0) {
        nx = (nx + SN_N) % SN_N;
        ny = (ny + SN_N) % SN_N;
    } else if (nx < 0 || ny < 0 || nx >= SN_N || ny >= SN_N) {
        sn_over();
        return;
    }
    if (sn_wall(nx, ny) || sn_snake(nx, ny, 1)) {
        sn_over();
        return;
    }
    if (nx == sn.fx && ny == sn.fy) {
        if (sn.len < SN_N * SN_N) sn.len++;
        sn.sc += 10;
        lv_label_set_text_fmt(sn.score, "%d", sn.sc);
        sn_food();
        sound_play(SFX_POP);
    }
    for (int i = sn.len - 1; i > 0; i--) sn.x[i] = sn.x[i - 1], sn.y[i] = sn.y[i - 1];
    sn.x[0] = (int8_t)nx, sn.y[0] = (int8_t)ny;
    sn_draw();
}

static void sn_new(void)
{
    sn.len = 4, sn.dx = 1, sn.dy = 0, sn.sc = 0, sn.alive = true;
    for (int i = 0; i < 4; i++) sn.x[i] = (int8_t)(SN_N / 2 - i), sn.y[i] = (int8_t)(SN_N / 2);
    sn_food();
    lv_label_set_text(sn.score, "0");
    lv_obj_add_flag(sn.over, LV_OBJ_FLAG_HIDDEN);
    sn_draw();
}

static void sn_input(lv_event_t *e)
{
    (void)e;
    if (!sn.alive) {
        sn_new();
        return;
    }
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int dx = p.x - CX, dy = p.y - (SN_Y + SN_N * SN_CELL / 2);
    if (abs(dx) < 14 && abs(dy) < 14) return;
    if (abs(dx) > abs(dy)) {
        if (dx > 0 && sn.dx < 0) return;
        if (dx < 0 && sn.dx > 0) return;
        sn.dx = dx > 0 ? 1 : -1, sn.dy = 0;
    } else {
        if (dy > 0 && sn.dy < 0) return;
        if (dy < 0 && sn.dy > 0) return;
        sn.dx = 0, sn.dy = dy > 0 ? 1 : -1;
    }
    sound_play(SFX_TICK);
}

static void sn_mode_cb(lv_event_t *e)
{
    (void)e;
    sn.mode = (sn.mode + 1) % 4;
    lv_label_set_text(sn.mode_l, sn_modes[sn.mode]);
    lv_timer_set_period(sn.tm, sn.mode == 3 ? 110 : 190);
    sn_new();
    sound_play(SFX_TAP);
}

void g_snake_open(lv_obj_t *scr)
{
    cap(scr, "ЗМЕЙКА", 22);
    sn.score = th_text(scr, th->body, th->text, "0");
    lv_obj_align(sn.score, LV_ALIGN_TOP_MID, 0, 50);
    cvs_make(&sn.c, scr, SN_X, SN_Y, SN_N * SN_CELL, SN_N * SN_CELL);
    lv_obj_add_flag(sn.c.obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sn.c.obj, sn_input, LV_EVENT_CLICKED, NULL);
    sn.over = th_text(scr, th->big ? th->big : th->body, th->accent, "КОНЕЦ");
    lv_obj_align(sn.over, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(sn.over, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *b = pill(scr, 184, 190, "КЛАССИКА", sn_mode_cb);
    sn.mode_l = lv_obj_get_child(b, 0);
    sn.mode = 0;
    sn.tm = lv_timer_create(sn_tick, 190, NULL);
    sn_new();
}

void g_snake_close(void)
{
    if (sn.tm) lv_timer_delete(sn.tm), sn.tm = NULL;
    cvs_free(&sn.c);
    sn.score = NULL, sn.mode_l = NULL, sn.over = NULL, sn.alive = false;
}

/* ================= minesweeper: six by six, mines on the first tap ================= */
#define MN_N 6
#define MN_CELL 50
#define MN_X ((SCR - MN_N * MN_CELL) / 2)
#define MN_Y 92

static struct {
    lv_obj_t *cell[MN_N * MN_N], *num[MN_N * MN_N], *status, *mode_b;
    uint8_t mine[MN_N * MN_N], open[MN_N * MN_N], flag[MN_N * MN_N];
    int flags, left, over;
    bool flagging;
    lv_timer_t *tm;
} mn;

static int mn_neighbors(int i, int *out)
{
    int x = i % MN_N, y = i / MN_N, n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            int nx = x + dx, ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= MN_N || ny >= MN_N) continue;
            out[n++] = ny * MN_N + nx;
        }
    return n;
}

static int mn_around(int i)
{
    int nb[8], n = mn_neighbors(i, nb), c = 0;
    for (int k = 0; k < n; k++) c += mn.mine[nb[k]] != 0;
    return c;
}

static void mn_paint(void)
{
    static const uint32_t inks[9] = {0x8E8E93, 0x5AC8FA, 0x30D158, 0xFF9F0A, 0xFF453A, 0xBF5AF2, 0x64D2FF, 0xFFFFFF, 0x8E8E93};
    for (int i = 0; i < MN_N * MN_N; i++) {
        uint32_t bg = mn.flag[i] ? th->accent : mn.open[i] ? th->bg : th->panel;
        lv_obj_set_style_bg_color(mn.cell[i], lv_color_hex(bg), 0);
        lv_obj_set_style_bg_opa(mn.cell[i], LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(mn.cell[i], mn.open[i] ? 1 : 0, 0);
        lv_obj_set_style_border_color(mn.cell[i], lv_color_hex(th->faint), 0);
        char t[4] = "";
        if (mn.flag[i]) snprintf(t, sizeof t, "!");
        else if (mn.over && mn.mine[i]) snprintf(t, sizeof t, "*");
        else if (mn.open[i]) {
            int n = mn_around(i);
            if (n) snprintf(t, sizeof t, "%d", n);
        }
        lv_label_set_text(mn.num[i], t);
        uint32_t ink = mn.over && mn.mine[i] ? 0xFF453A : mn.flag[i] ? th->bg : inks[mn.open[i] ? mn_around(i) : 0];
        lv_obj_set_style_text_color(mn.num[i], lv_color_hex(ink), 0);
    }
    if (mn.over == 1) lv_label_set_text(mn.status, "ПОБЕДА");
    else if (mn.over == 2) lv_label_set_text(mn.status, "ВЗРЫВ");
    else lv_label_set_text_fmt(mn.status, "%d МИН", mn.left);
    shell_state("mines left=%d flags=%d over=%d", mn.left, mn.flags, mn.over);
}

static void mn_reveal(int i)
{
    if (i < 0 || i >= MN_N * MN_N || mn.open[i] || mn.flag[i]) return;
    int stack[MN_N * MN_N], sp = 0;
    stack[sp++] = i;
    while (sp) {
        int k = stack[--sp];
        if (mn.open[k] || mn.flag[k]) continue;
        mn.open[k] = 1;
        if (mn.mine[k]) continue;
        if (mn_around(k)) continue;
        int nb[8], n = mn_neighbors(k, nb);
        for (int j = 0; j < n; j++)
            if (!mn.open[nb[j]] && !mn.flag[nb[j]]) stack[sp++] = nb[j];
    }
}

static bool mn_win(void)
{
    for (int i = 0; i < MN_N * MN_N; i++)
        if (!mn.mine[i] && !mn.open[i]) return false;
    return true;
}

static void mn_new(void)
{
    memset(mn.mine, 0, sizeof mn.mine);
    memset(mn.open, 0, sizeof mn.open);
    memset(mn.flag, 0, sizeof mn.flag);
    mn.flags = 0, mn.left = 6, mn.over = 0, mn.flagging = false;
    lv_label_set_text(mn.mode_b, "ФЛАГ");
    mn_paint();
}

static void mn_sow(int avoid)
{
    int placed = 0;
    while (placed < 6) {
        int i = (int)lv_rand(0, MN_N * MN_N - 1);
        if (i == avoid || mn.mine[i]) continue;
        mn.mine[i] = 1, placed++;
    }
}

static void mn_cell_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (mn.over) {
        mn_new();
        return;
    }
    if (!mn.flagging && !mn.open[i]) { /* the first tap lays the mines, never under it */
        bool fresh = true;
        for (int k = 0; k < MN_N * MN_N; k++) fresh = fresh && !mn.open[k] && !mn.flag[k];
        if (fresh) mn_sow(i);
    }
    if (mn.flagging) {
        if (mn.open[i]) return;
        mn.flag[i] = !mn.flag[i];
        mn.flags += mn.flag[i] ? 1 : -1;
        mn.left = 6 - mn.flags;
        sound_play(SFX_TICK);
        mn_paint();
        return;
    }
    if (mn.flag[i] || mn.open[i]) return;
    if (mn.mine[i]) {
        mn.over = 2;
        sound_play(SFX_LOSE);
    } else {
        mn_reveal(i);
        sound_play(SFX_TAP);
        if (mn_win()) mn.over = 1, sound_play(SFX_WIN);
    }
    mn_paint();
}

static void mn_mode_cb(lv_event_t *e)
{
    (void)e;
    mn.flagging = !mn.flagging;
    lv_label_set_text(mn.mode_b, mn.flagging ? "ОТКРЫТЬ" : "ФЛАГ");
    sound_play(SFX_TAP);
}

void g_mines_open(lv_obj_t *scr)
{
    cap(scr, "САПЁР", 30);
    mn.status = th_text(scr, th->body, th->text, "");
    lv_obj_align(mn.status, LV_ALIGN_TOP_MID, 0, 60);
    for (int i = 0; i < MN_N * MN_N; i++) {
        lv_obj_t *c = mn.cell[i] = th_box(scr, MN_X + (i % MN_N) * MN_CELL + 2, MN_Y + (i / MN_N) * MN_CELL + 2,
                                         MN_CELL - 4, MN_CELL - 4, 6, th->panel);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, mn_cell_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        mn.num[i] = th_text(c, th->body, th->text, "");
        lv_obj_center(mn.num[i]);
    }
    lv_obj_t *b = pill(scr, 184, 150, "ФЛАГ", mn_mode_cb);
    mn.mode_b = lv_obj_get_child(b, 0);
    mn_new();
}

void g_mines_close(void)
{
    if (mn.tm) lv_timer_delete(mn.tm), mn.tm = NULL;
    mn.status = NULL, mn.mode_b = NULL;
}

/* ================= 2048 ================= */
#define G48_CELL 70
#define G48_X ((SCR - 4 * G48_CELL - 3 * 8) / 2)
#define G48_Y 92

static struct {
    lv_obj_t *tile[16], *lab[16], *score, *over;
    uint16_t v[16];
    int sc;
    bool done;
    lv_point_t press;
} g48;

static uint32_t g48_ink(uint16_t v)
{
    switch (v) {
    case 2: return 0x2E2E36;
    case 4: return 0x3C3C47;
    case 8: return 0xFF9F0A;
    case 16: return 0xFF7A00;
    case 32: return 0xFF453A;
    case 64: return 0xF0322C;
    case 128: return 0xFFD60A;
    case 256: return 0xFFCC00;
    case 512: return 0x30D158;
    case 1024: return 0x0A84FF;
    default: return 0xBF5AF2;
    }
}

static void g48_paint(void)
{
    for (int i = 0; i < 16; i++) {
        uint16_t v = g48.v[i];
        lv_obj_set_style_bg_color(g48.tile[i], lv_color_hex(v ? g48_ink(v) : th->panel), 0);
        lv_obj_set_style_bg_opa(g48.tile[i], v ? LV_OPA_COVER : LV_OPA_40, 0);
        lv_obj_set_style_text_color(g48.lab[i], lv_color_hex(v >= 8 ? 0x111116 : th->text), 0);
        if (v) lv_label_set_text_fmt(g48.lab[i], "%d", (int)v);
        else lv_label_set_text(g48.lab[i], "");
    }
    lv_label_set_text_fmt(g48.score, "%d", g48.sc);
    lv_obj_set_flag(g48.over, LV_OBJ_FLAG_HIDDEN, !g48.done);
    int best = 0;
    for (int i = 0; i < 16; i++) best = g48.v[i] > best ? g48.v[i] : best;
    shell_state("g2048 score=%d over=%d max=%d", g48.sc, g48.done, best);
}

static void g48_spawn(void)
{
    int empty[16], n = 0;
    for (int i = 0; i < 16; i++)
        if (!g48.v[i]) empty[n++] = i;
    if (!n) return;
    g48.v[empty[lv_rand(0, (uint32_t)n - 1)]] = lv_rand(0, 9) ? 2 : 4;
}

static bool g48_can_move(void)
{
    for (int i = 0; i < 16; i++) {
        if (!g48.v[i]) return true;
        if (i % 4 < 3 && g48.v[i] == g48.v[i + 1]) return true;
        if (i / 4 < 3 && g48.v[i] == g48.v[i + 4]) return true;
    }
    return false;
}

static bool g48_slide(int dir) /* 0 left, 1 right, 2 up, 3 down */
{
    bool moved = false;
    for (int line = 0; line < 4; line++) {
        uint16_t in[4], out[4] = {0};
        for (int i = 0; i < 4; i++) {
            int idx = dir == 0 ? line * 4 + i : dir == 1 ? line * 4 + 3 - i : dir == 2 ? i * 4 + line : (3 - i) * 4 + line;
            in[i] = g48.v[idx];
        }
        int n = 0;
        for (int i = 0; i < 4; i++) {
            if (!in[i]) continue;
            if (n && out[n - 1] == in[i]) out[n - 1] = (uint16_t)(in[i] * 2), g48.sc += in[i] * 2;
            else out[n++] = in[i];
        }
        for (int i = 0; i < 4; i++) {
            int idx = dir == 0 ? line * 4 + i : dir == 1 ? line * 4 + 3 - i : dir == 2 ? i * 4 + line : (3 - i) * 4 + line;
            if (g48.v[idx] != out[i]) moved = true;
            g48.v[idx] = out[i];
        }
    }
    return moved;
}

static void g48_move(int dir)
{
    if (g48.done) return;
    if (g48_slide(dir)) {
        g48_spawn();
        sound_play(SFX_TICK);
        if (!g48_can_move()) g48.done = true, sound_play(SFX_LOSE);
    }
    g48_paint();
}

static void g48_touch(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_get_point(lv_indev_active(), &g48.press);
    } else if (code == LV_EVENT_RELEASED) {
        if (g48.done) {
            memset(g48.v, 0, sizeof g48.v);
            g48.sc = 0, g48.done = false;
            g48_spawn();
            g48_spawn();
            g48_paint();
            return;
        }
        lv_point_t p;
        lv_indev_get_point(lv_indev_active(), &p);
        int dx = p.x - g48.press.x, dy = p.y - g48.press.y;
        if (abs(dx) < 30 && abs(dy) < 30) return;
        g48_move(abs(dx) > abs(dy) ? (dx > 0 ? 1 : 0) : (dy > 0 ? 3 : 2));
    }
}

void g_2048_open(lv_obj_t *scr)
{
    cap(scr, "2048", 30);
    g48.score = th_text(scr, th->body, th->text, "0");
    lv_obj_align(g48.score, LV_ALIGN_TOP_MID, 0, 58);
    for (int i = 0; i < 16; i++) {
        int x = G48_X + (i % 4) * (G48_CELL + 8), y = G48_Y + (i / 4) * (G48_CELL + 8);
        lv_obj_t *t = g48.tile[i] = th_box(scr, x, y, G48_CELL, G48_CELL, 10, th->panel);
        g48.lab[i] = th_text(t, th->body, th->text, "");
        lv_obj_center(g48.lab[i]);
    }
    g48.over = th_text(scr, th->big ? th->big : th->body, th->accent, "КОНЕЦ");
    lv_obj_align(g48.over, LV_ALIGN_CENTER, 0, -60);
    lv_obj_add_flag(g48.over, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, g48_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, g48_touch, LV_EVENT_RELEASED, NULL);
    memset(g48.v, 0, sizeof g48.v);
    g48.sc = 0, g48.done = false;
    g48_spawn();
    g48_spawn();
    g48_paint();
}

void g_2048_close(void) { g48.score = NULL, g48.over = NULL; }

/* ================= Simon says ================= */
static struct {
    lv_obj_t *pad[4], *status, *center;
    uint8_t seq[64];
    int len, pos, input, sc, lit, flash;
    uint32_t flash_at;
    bool playing, over;
    lv_timer_t *tm;
} sm;

static const uint32_t sm_ink[4] = {0xE5484D, 0x30A46C, 0x3E63DD, 0xF5A524};
static const int sm_tone[4] = {SFX_TICK, SFX_POP, SFX_TAP, SFX_OK};

static void sm_state(void)
{
    shell_state("simon score=%d len=%d playing=%d over=%d", sm.sc, sm.len, sm.playing, sm.over);
}

static void sm_light(int i, bool on)
{
    if (i < 0 || i >= 4) return;
    lv_obj_set_style_bg_opa(sm.pad[i], on ? LV_OPA_COVER : LV_OPA_40, 0);
    if (on) sound_play(sm_tone[i]);
}

static void sm_play(void)
{
    sm.playing = true, sm.pos = -1, sm.lit = -1, sm.input = 0;
    lv_label_set_text(sm.status, "СМОТРИ");
}

static void sm_new(void)
{
    sm.len = 1, sm.sc = 0, sm.over = false;
    sm.seq[0] = (uint8_t)lv_rand(0, 3);
    lv_label_set_text_fmt(sm.center, "%d", sm.sc);
    for (int i = 0; i < 4; i++) sm_light(i, false);
    sm_play();
    sm_state();
}

static void sm_tick(lv_timer_t *t)
{
    (void)t;
    if (sm.flash >= 0 && lv_tick_elaps(sm.flash_at) > 110) {
        sm_light(sm.flash, false);
        sm.flash = -1;
    }
    if (!sm.playing) return;
    if (sm.lit >= 0) {
        sm_light(sm.lit, false);
        sm.lit = -1;
        return;
    }
    if (++sm.pos >= sm.len) {
        sm.playing = false;
        lv_label_set_text(sm.status, "ПОВТОРИ");
        sm_state();
        return;
    }
    sm.lit = sm.seq[sm.pos];
    sm_light(sm.lit, true);
}

static void sm_pad_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (sm.over || sm.playing) return;
    sm_light(i, true);
    sm.flash = i, sm.flash_at = lv_tick_get();
    if (sm.seq[sm.input] != i) {
        sm.over = true;
        lv_label_set_text_fmt(sm.status, "ОШИБКА %d", sm.sc);
        shell_state("simon score=%d len=%d playing=%d over=%d", sm.sc, sm.len, sm.playing, sm.over);
        sound_play(SFX_LOSE);
        return;
    }
    if (++sm.input >= sm.len) {
        sm.sc++;
        lv_label_set_text_fmt(sm.center, "%d", sm.sc);
        if (sm.len < 64) sm.seq[sm.len++] = (uint8_t)lv_rand(0, 3);
        sm.playing = true, sm.pos = -1, sm.lit = -1, sm.input = 0;
        lv_label_set_text(sm.status, "СМОТРИ");
        sm_state();
    }
}

static void sm_restart(lv_event_t *e)
{
    (void)e;
    sm_new();
    sound_play(SFX_TAP);
}

void g_simon_open(lv_obj_t *scr)
{
    cap(scr, "САЙМОН", 30);
    sm.status = th_text(scr, th->small, th->dim, "СМОТРИ");
    lv_obj_align(sm.status, LV_ALIGN_TOP_MID, 0, 62);
    for (int i = 0; i < 4; i++) {
        int x = i % 2 ? 238 : 88, y = i / 2 ? 248 : 104;
        lv_obj_t *p = sm.pad[i] = th_box(scr, x, y, 140, 140, 26, sm_ink[i]);
        lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(p, sm_pad_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    th_box(scr, 183, 194, 100, 100, LV_RADIUS_CIRCLE, th->bg);
    sm.center = th_text(scr, th->body, th->text, "0");
    lv_obj_align(sm.center, LV_ALIGN_CENTER, 0, 11);
    pill(scr, 190, 150, "ЗАНОВО", sm_restart);
    sm.flash = -1, sm.lit = -1;
    sm.tm = lv_timer_create(sm_tick, 240, NULL);
    sm_new();
}

void g_simon_close(void)
{
    if (sm.tm) lv_timer_delete(sm.tm), sm.tm = NULL;
    sm.status = NULL, sm.center = NULL, sm.playing = false, sm.over = true;
}

/* ================= flappy orb ================= */
static struct {
    cvs_t c;
    float y, vy;
    int px, gap, sc;
    bool over, started;
    lv_obj_t *score, *hint;
    lv_timer_t *tm;
} fl;

static void fl_reset(void)
{
    fl.y = 160, fl.vy = 0, fl.px = fl.c.w, fl.gap = 70 + (int)lv_rand(0, 90);
    fl.sc = 0, fl.over = false, fl.started = false;
    lv_label_set_text(fl.score, "0");
    lv_label_set_text(fl.hint, "ТАП: ПРЫЖОК");
}

static void fl_draw(void)
{
    if (!fl.c.px) return;
    cvs_clear(&fl.c, th->bg);
    cvs_rect(&fl.c, fl.px, 0, 46, fl.gap, th->accent);
    cvs_rect(&fl.c, fl.px, fl.gap + 118, 46, fl.c.h - fl.gap - 118, th->accent);
    cvs_disc(&fl.c, 60, (int)fl.y, 12, fl.over ? th->dim : th->text);
    cvs_disc(&fl.c, 64, (int)fl.y - 4, 3, th->bg);
    lv_obj_invalidate(fl.c.obj);
    shell_state("flappy score=%d over=%d", fl.sc, fl.over);
}

static void fl_tick(lv_timer_t *t)
{
    (void)t;
    if (!fl.started || fl.over) return;
    const float dt = 0.025f;
    fl.vy += 620 * dt;
    fl.y += fl.vy * dt;
    if (fl.y < 12) fl.y = 12, fl.vy = 0;
    fl.px -= 2;
    if (fl.px + 46 < 0) {
        fl.px = fl.c.w, fl.gap = 60 + (int)lv_rand(0, 100);
        fl.sc++;
        lv_label_set_text_fmt(fl.score, "%d", fl.sc);
        sound_play(SFX_POP);
    }
    bool hit = fl.y > fl.c.h - 12;
    if (fl.px < 72 && fl.px + 46 > 48 && (fl.y - 10 < fl.gap || fl.y + 10 > fl.gap + 118)) hit = true;
    if (hit) {
        fl.over = true;
        lv_label_set_text(fl.hint, "ТАП: ЗАНОВО");
        sound_play(SFX_LOSE);
    }
    fl_draw();
}

static void fl_tap(lv_event_t *e)
{
    (void)e;
    if (fl.over) {
        fl_reset();
        sound_play(SFX_TAP);
        return;
    }
    if (!fl.started) fl.started = true, lv_label_set_text(fl.hint, "ДЕРЖИСЬ");
    fl.vy = -250;
    sound_play(SFX_TICK);
}

void g_flappy_open(lv_obj_t *scr)
{
    cap(scr, "ОРБИТА", 30);
    fl.score = th_text(scr, th->body, th->text, "0");
    lv_obj_align(fl.score, LV_ALIGN_TOP_MID, 0, 58);
    cvs_make(&fl.c, scr, 103, 92, 260, 320);
    lv_obj_add_flag(fl.c.obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fl.c.obj, fl_tap, LV_EVENT_CLICKED, NULL);
    fl.hint = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, "ТАП: ПРЫЖОК");
    lv_obj_align(fl.hint, LV_ALIGN_TOP_MID, 0, 416);
    fl_reset();
    fl_draw();
    fl.tm = lv_timer_create(fl_tick, 25, NULL);
}

void g_flappy_close(void)
{
    if (fl.tm) lv_timer_delete(fl.tm), fl.tm = NULL;
    cvs_free(&fl.c);
    fl.score = NULL, fl.hint = NULL, fl.started = false, fl.over = true;
}

/* ================= pong against the device ================= */
static struct {
    cvs_t c;
    float bx, by, vx, vy, py, ai, target;
    int ps, as, serve;
    bool over, pressed;
    lv_obj_t *score, *hint;
    lv_timer_t *tm;
} pg;

static void pg_reset_ball(int to)
{
    pg.bx = pg.c.w / 2.0f, pg.by = pg.c.h / 2.0f;
    pg.vx = to ? 220.0f : -220.0f;
    pg.vy = (lv_rand(0, 1) ? 1 : -1) * 120.0f;
}

static void pg_draw(void)
{
    if (!pg.c.px) return;
    cvs_clear(&pg.c, th->bg);
    for (int y = 6; y < pg.c.h; y += 26) cvs_rect(&pg.c, pg.c.w / 2 - 1, y, 2, 12, th->faint);
    cvs_rect(&pg.c, 12, (int)pg.py - 38, 10, 76, th->text);
    cvs_rect(&pg.c, pg.c.w - 22, (int)pg.ai - 38, 10, 76, th->accent);
    cvs_disc(&pg.c, (int)pg.bx, (int)pg.by, 8, th->text);
    lv_obj_invalidate(pg.c.obj);
    shell_state("pong %d:%d over=%d", pg.ps, pg.as, pg.over);
}

static void pg_point(bool player)
{
    if (player) pg.ps++;
    else pg.as++;
    lv_label_set_text_fmt(pg.score, "%d : %d", pg.ps, pg.as);
    sound_play(player ? SFX_POP : SFX_ERR);
    if (pg.ps >= 7 || pg.as >= 7) {
        pg.over = true;
        lv_label_set_text(pg.hint, pg.ps >= 7 ? "ТЫ ВЫИГРАЛ" : "ПРОИГРАЛ");
        sound_play(pg.ps >= 7 ? SFX_WIN : SFX_LOSE);
        return;
    }
    pg.serve ^= 1;
    pg_reset_ball(pg.serve);
}

static void pg_tick(lv_timer_t *t)
{
    (void)t;
    const float dt = 0.02f;
    if (pg.over) return;
    if (pg.pressed) {
        float d = pg.target - pg.py;
        float step = 420 * dt;
        pg.py += d > step ? step : d < -step ? -step : d;
    }
    float d = pg.by - pg.ai, step = 190 * dt;
    pg.ai += d > step ? step : d < -step ? -step : d;
    pg.bx += pg.vx * dt;
    pg.by += pg.vy * dt;
    if (pg.by < 9) pg.by = 9, pg.vy = -pg.vy;
    if (pg.by > pg.c.h - 9) pg.by = pg.c.h - 9, pg.vy = -pg.vy;
    if (pg.vx < 0 && pg.bx < 28 && pg.bx > 12 && fabsf(pg.by - pg.py) < 44) {
        pg.vx = fabsf(pg.vx) * 1.05f, pg.vy += (pg.by - pg.py) * 3;
        sound_play(SFX_TICK);
    }
    if (pg.vx > 0 && pg.bx > pg.c.w - 28 && pg.bx < pg.c.w - 12 && fabsf(pg.by - pg.ai) < 44) {
        pg.vx = -fabsf(pg.vx) * 1.05f, pg.vy += (pg.by - pg.ai) * 3;
        sound_play(SFX_TICK);
    }
    if (pg.bx < -10) pg_point(false);
    else if (pg.bx > pg.c.w + 10) pg_point(true);
    pg_draw();
}

static void pg_touch(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_point_t p;
        lv_indev_get_point(lv_indev_active(), &p);
        pg.target = p.y - 76;
        if (pg.target < 38) pg.target = 38;
        if (pg.target > pg.c.h - 38) pg.target = pg.c.h - 38;
        pg.pressed = true;
        if (pg.over) {
            pg.ps = pg.as = 0, pg.over = false;
            lv_label_set_text(pg.score, "0 : 0");
            lv_label_set_text(pg.hint, "ВЕДИ ПАЛЬЦЕМ");
            pg_reset_ball(0);
            pg_draw();
        }
    } else if (code == LV_EVENT_RELEASED) {
        pg.pressed = false;
    }
}

void g_pong_open(lv_obj_t *scr)
{
    cap(scr, "ПИНГ-ПОНГ", 30);
    pg.score = th_text(scr, th->body, th->text, "0 : 0");
    lv_obj_align(pg.score, LV_ALIGN_TOP_MID, 0, 58);
    cvs_make(&pg.c, scr, 93, 92, 280, 310);
    lv_obj_add_flag(pg.c.obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pg.c.obj, pg_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(pg.c.obj, pg_touch, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(pg.c.obj, pg_touch, LV_EVENT_RELEASED, NULL);
    pg.hint = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, "ВЕДИ ПАЛЬЦЕМ");
    lv_obj_align(pg.hint, LV_ALIGN_TOP_MID, 0, 408);
    pg.ps = pg.as = 0, pg.over = false, pg.pressed = false, pg.serve = 0;
    pg.py = pg.ai = 155, pg.target = 155;
    pg_reset_ball(0);
    pg_draw();
    pg.tm = lv_timer_create(pg_tick, 20, NULL);
}

void g_pong_close(void)
{
    if (pg.tm) lv_timer_delete(pg.tm), pg.tm = NULL;
    cvs_free(&pg.c);
    pg.score = NULL, pg.hint = NULL, pg.over = true;
}

/* ================= yes / no wheel ================= */
static struct {
    lv_obj_t *needle, *result, *hint, *go;
    lv_point_precise_t pts[2];
    float angle;
    bool spinning;
    lv_anim_t anim;
} dw;

static void dw_needle(void)
{
    float a = dw.angle * 3.14159265f / 180.0f;
    dw.pts[0] = (lv_point_precise_t){CX - sinf(a) * 26, CX + cosf(a) * 26};
    dw.pts[1] = (lv_point_precise_t){CX + sinf(a) * 130, CX - cosf(a) * 130};
    if (dw.needle) lv_line_set_points(dw.needle, dw.pts, 2);
}

static void dw_exec(void *o, int32_t v)
{
    (void)o;
    dw.angle = (float)v / 10.0f;
    dw_needle();
}

static void dw_done(lv_anim_t *a)
{
    (void)a;
    dw.spinning = false;
    float a2 = dw.angle * 3.14159265f / 180.0f;
    bool yes = cosf(a2) > 0;
    lv_label_set_text(dw.result, yes ? "ДА" : "НЕТ");
    lv_obj_set_style_text_color(dw.result, lv_color_hex(yes ? th->good : th->accent), 0);
    lv_label_set_text(dw.hint, "ЕЩЁ РАЗ?");
    shell_state("decide result=%s angle=%d", yes ? "yes" : "no", (int)dw.angle % 360);
    sound_play(yes ? SFX_WIN : SFX_LOSE);
}

static void dw_spin(lv_event_t *e)
{
    (void)e;
    if (dw.spinning) return;
    dw.spinning = true;
    lv_label_set_text(dw.result, "");
    lv_label_set_text(dw.hint, "КРУТИМ");
    float from = dw.angle;
    float to = from + 1080.0f + (float)lv_rand(0, 720);
    lv_anim_init(&dw.anim);
    lv_anim_set_var(&dw.anim, &dw);
    lv_anim_set_exec_cb(&dw.anim, dw_exec);
    lv_anim_set_values(&dw.anim, (int32_t)(from * 10), (int32_t)(to * 10));
    lv_anim_set_duration(&dw.anim, 2200);
    lv_anim_set_path_cb(&dw.anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&dw.anim, dw_done);
    lv_anim_start(&dw.anim);
    sound_play(SFX_OK);
}

void g_decide_open(lv_obj_t *scr)
{
    cap(scr, "ВЫБОР", 30);
    lv_anim_delete(&dw, dw_exec);
    for (int i = 0; i < 40; i++) {
        float a = i * 9.0f * 3.14159265f / 180.0f;
        bool top = cosf(a) > 0;
        lv_obj_t *t = th_box(scr, CX + (int)(sinf(a) * 190) - 2, CX + 20 - (int)(cosf(a) * 190) - 9, 4, 18, 2,
                             top ? th->accent : th->faint);
        lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
    }
    lv_obj_t *y = th_text(scr, th->body, th->accent, "ДА");
    lv_obj_align(y, LV_ALIGN_TOP_MID, 0, 80);
    lv_obj_t *n = th_text(scr, th->body, th->dim, "НЕТ");
    lv_obj_align(n, LV_ALIGN_BOTTOM_MID, 0, -80);
    dw.needle = lv_line_create(scr);
    lv_line_set_points(dw.needle, dw.pts, 2);
    lv_obj_set_style_line_width(dw.needle, 6, 0);
    lv_obj_set_style_line_rounded(dw.needle, true, 0);
    lv_obj_set_style_line_color(dw.needle, lv_color_hex(th->text), 0);
    th_box(scr, CX - 9, CX - 9, 18, 18, LV_RADIUS_CIRCLE, th->accent);
    dw.result = th_text(scr, th->body, th->text, "");
    lv_obj_align(dw.result, LV_ALIGN_CENTER, 0, 44);
    dw.hint = th_text(scr, th->small, th->dim, "ТАП: КРУТИТЬ");
    lv_obj_align(dw.hint, LV_ALIGN_CENTER, 0, 92);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, dw_spin, LV_EVENT_CLICKED, NULL);
    dw.go = NULL;
    dw.angle = 0;
    dw.spinning = false;
    dw_needle();
}

void g_decide_close(void)
{
    lv_anim_delete(&dw, dw_exec);
    dw.needle = NULL, dw.result = NULL, dw.hint = NULL, dw.go = NULL, dw.spinning = false;
}

/* ================= four in a row, two players ================= */
#define C4_COLS 7
#define C4_ROWS 6
#define C4_CELL 42
#define C4_X ((SCR - C4_COLS * C4_CELL) / 2)
#define C4_Y 92

static struct {
    lv_obj_t *disc[C4_ROWS * C4_COLS], *status, *again;
    uint8_t b[C4_ROWS * C4_COLS];
    int turn, won, moves;
    bool done;
} c4;

static void c4_paint(void)
{
    for (int i = 0; i < C4_ROWS * C4_COLS; i++) {
        uint8_t v = c4.b[i];
        lv_obj_set_style_bg_color(c4.disc[i], lv_color_hex(v == 1 ? th->accent : v == 2 ? th->good : th->bg), 0);
        lv_obj_set_style_border_width(c4.disc[i], v ? 0 : 2, 0);
        lv_obj_set_style_border_color(c4.disc[i], lv_color_hex(th->faint), 0);
    }
    if (c4.done) lv_label_set_text_fmt(c4.status, "%d ВЫИГРАЛ", c4.won);
    else if (c4.moves >= C4_ROWS * C4_COLS) lv_label_set_text(c4.status, "НИЧЬЯ");
    else lv_label_set_text_fmt(c4.status, "ХОД %d", c4.turn + 1);
    shell_state("c4 turn=%d won=%d moves=%d", c4.turn, c4.won, c4.moves);
}

static int c4_find(int x, int y, int dx, int dy, int who)
{
    int n = 1;
    for (int s = -1; s <= 1; s += 2)
        for (int k = 1; k < 4; k++) {
            int nx = x + dx * k * s, ny = y + dy * k * s;
            if (nx < 0 || ny < 0 || nx >= C4_COLS || ny >= C4_ROWS || c4.b[ny * C4_COLS + nx] != who) break;
            n++;
        }
    return n;
}

static bool c4_wins(int x, int y, int who)
{
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    for (int d = 0; d < 4; d++)
        if (c4_find(x, y, dirs[d][0], dirs[d][1], who) >= 4) return true;
    return false;
}

static void c4_new(void)
{
    memset(c4.b, 0, sizeof c4.b);
    c4.turn = 0, c4.won = 0, c4.moves = 0, c4.done = false;
    c4_paint();
}

static void c4_tap(lv_event_t *e)
{
    (void)e;
    if (c4.done) {
        c4_new();
        sound_play(SFX_TAP);
        return;
    }
    if (c4.moves >= C4_ROWS * C4_COLS) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (p.y < C4_Y - 20 || p.y > C4_Y + C4_ROWS * C4_CELL + 20) return;
    int x = (p.x - C4_X) / C4_CELL;
    if (x < 0 || x >= C4_COLS) return;
    int y = C4_ROWS - 1;
    while (y >= 0 && c4.b[y * C4_COLS + x]) y--;
    if (y < 0) {
        sound_play(SFX_ERR);
        return;
    }
    int who = c4.turn + 1;
    c4.b[y * C4_COLS + x] = (uint8_t)who;
    c4.moves++;
    if (c4_wins(x, y, who)) {
        c4.done = true, c4.won = who;
        sound_play(SFX_WIN);
    } else {
        c4.turn ^= 1;
        sound_play(SFX_TICK);
    }
    c4_paint();
}

void g_c4_open(lv_obj_t *scr)
{
    cap(scr, "ЧЕТЫРЕ В РЯД", 30);
    c4.status = th_text(scr, th->body, th->text, "ХОД 1");
    lv_obj_align(c4.status, LV_ALIGN_TOP_MID, 0, 60);
    th_box(scr, C4_X - 6, C4_Y - 6, C4_COLS * C4_CELL + 12, C4_ROWS * C4_CELL + 12, 14, th->panel);
    for (int i = 0; i < C4_ROWS * C4_COLS; i++) {
        int x = C4_X + (i % C4_COLS) * C4_CELL + 2, y = C4_Y + (i / C4_COLS) * C4_CELL + 2;
        c4.disc[i] = th_box(scr, x, y, C4_CELL - 4, C4_CELL - 4, LV_RADIUS_CIRCLE, th->bg);
    }
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, c4_tap, LV_EVENT_CLICKED, NULL);
    c4.again = NULL;
    c4_new();
}

void g_c4_close(void) { c4.status = NULL, c4.again = NULL, c4.done = true; }

/* ================= reaction duel, two players, first to five ================= */
static struct {
    lv_obj_t *top, *bot, *msg, *score, *hint;
    int sa, sb, need;
    bool armed, done, forfeit;
    uint32_t armed_at;
    lv_timer_t *tm;
} du;

static void du_paint(void)
{
    lv_label_set_text_fmt(du.score, "%d : %d", du.sa, du.sb);
    if (du.done) {
        lv_label_set_text(du.msg, du.sa >= du.need ? "ВЕРХ ВЫИГРАЛ" : "НИЗ ВЫИГРАЛ");
        lv_obj_set_style_bg_opa(du.top, LV_OPA_20, 0);
        lv_obj_set_style_bg_opa(du.bot, LV_OPA_20, 0);
    } else if (du.armed) {
        lv_label_set_text(du.msg, "ЖМИ");
        lv_obj_set_style_bg_opa(du.top, LV_OPA_70, 0);
        lv_obj_set_style_bg_opa(du.bot, LV_OPA_70, 0);
    } else {
        lv_label_set_text(du.msg, "ЖДИ");
        lv_obj_set_style_bg_opa(du.top, LV_OPA_20, 0);
        lv_obj_set_style_bg_opa(du.bot, LV_OPA_20, 0);
    }
    shell_state("duel %d:%d armed=%d done=%d", du.sa, du.sb, du.armed, du.done);
}

static void du_next(int after_ms)
{
    du.armed = false;
    du.forfeit = false;
    du.armed_at = lv_tick_get() + (uint32_t)after_ms;
    du_paint();
}

static void du_tick(lv_timer_t *t)
{
    (void)t;
    if (du.done || du.armed) return;
    if ((int32_t)(lv_tick_get() - du.armed_at) >= 0) {
        du.armed = true;
        sound_play(SFX_OK);
        du_paint();
    }
}

static void du_hit(int who) /* 0 = top, 1 = bottom */
{
    if (du.done) {
        du.sa = du.sb = 0, du.done = false;
        du_next(900 + (int)lv_rand(0, 1600));
        return;
    }
    if (!du.armed) { /* a false start: the point goes to the other player */
        if (who == 0) du.sb++;
        else du.sa++;
        sound_play(SFX_ERR);
    } else {
        if (who == 0) du.sa++;
        else du.sb++;
        sound_play(SFX_POP);
    }
    if (du.sa >= du.need || du.sb >= du.need) {
        du.done = true;
        sound_play(du.sa >= du.need ? SFX_WIN : SFX_LOSE);
        du_paint();
        return;
    }
    du_next(800 + (int)lv_rand(0, 1700));
}

static void du_top_cb(lv_event_t *e)
{
    (void)e;
    du_hit(0);
}

static void du_bot_cb(lv_event_t *e)
{
    (void)e;
    du_hit(1);
}

void g_duel_open(lv_obj_t *scr)
{
    cap(scr, "ДУЭЛЬ", 30);
    du.score = th_text(scr, th->body, th->text, "0 : 0");
    lv_obj_align(du.score, LV_ALIGN_TOP_MID, 0, 58);
    du.top = th_box(scr, 108, 96, 250, 112, 24, th->accent);
    du.bot = th_box(scr, 108, 300, 250, 112, 24, th->good);
    lv_obj_add_flag(du.top, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(du.bot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(du.top, du_top_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(du.bot, du_bot_cb, LV_EVENT_CLICKED, NULL);
    du.msg = th_text(scr, th->big ? th->big : th->body, th->text, "ЖДИ");
    lv_obj_align(du.msg, LV_ALIGN_CENTER, 0, 0);
    du.hint = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, "ПЕРВЫЙ ДО 5");
    lv_obj_align(du.hint, LV_ALIGN_CENTER, 0, 46);
    du.sa = du.sb = 0, du.done = false, du.need = 5;
    du.tm = lv_timer_create(du_tick, 40, NULL);
    du_next(1000 + (int)lv_rand(0, 1500));
}

void g_duel_close(void)
{
    if (du.tm) lv_timer_delete(du.tm), du.tm = NULL;
    du.top = NULL, du.bot = NULL, du.msg = NULL, du.score = NULL, du.hint = NULL, du.done = true, du.armed = false;
}
