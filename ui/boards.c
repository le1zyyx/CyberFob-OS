/* The board games: 2048, mines, blocks, tic-tac-toe and four in a row. An unfinished one waits until it is opened again. */
#include "extra.h"
#include "game.h"
#include "rules.h"
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCR 466

static bool near_press(int what, int x, int y) /* a finger rolls a little: that is still a tap on the cell it came down on */
{
    static lv_point_t at;
    if (what == GAME_DOWN) at = (lv_point_t){x, y};
    return abs(x - at.x) < 24 && abs(y - at.y) < 24;
}

static uint32_t cell_ink(void) { return game_mix(th->text, th->panel, 9); } /* a cell that can be told from the glass */

/* ================= 2048 ================= */
#define G48_CELL 70
#define G48_STEP (G48_CELL + 8)
#define G48_X ((SCR - 4 * G48_STEP + 8) / 2)
#define G48_Y 92
#define G48_MS 90

static struct {
    lv_obj_t *tile[16];
    uint16_t v[16], from[16];
    int8_t to[16];
    bool grew[16], used, told;
    int sc, born;
    lv_point_t press;
} g48;

static uint32_t g48_ink(int v)
{
    static const uint32_t inks[] = {0xFFB340, 0xFF8A00, 0xFF5E3A, 0xE5302A, 0xFFE14D, 0xB6E04A, 0x30D158, 0x2FA8FF, 0xBF5AF2, 0xFF5FA8};
    if (v < 8) return game_mix(th->text, th->panel, v == 2 ? 16 : 32);
    int i = 0;
    while (v > 8 && i < 9) v /= 2, i++;
    return inks[i];
}

static void g48_tile(int i, int v, int x, int y, int size)
{
    lv_obj_t *t = g48.tile[i];
    lv_obj_set_flag(t, LV_OBJ_FLAG_HIDDEN, !v);
    if (!v) return;
    lv_obj_set_size(t, size, size);
    lv_obj_set_pos(t, x + (G48_CELL - size) / 2, y + (G48_CELL - size) / 2);
    lv_obj_set_style_bg_color(t, lv_color_hex(g48_ink(v)), 0);
    lv_obj_t *l = lv_obj_get_child(t, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(v < 8 || v == 64 ? th->text : 0x111116), 0);
    lv_label_set_text_fmt(l, "%d", v);
}

static int g48_x(int i) { return G48_X + i % 4 * G48_STEP; }
static int g48_y(int i) { return G48_Y + i / 4 * G48_STEP; }

static void g48_draw(void)
{
    int most = 0;
    for (int i = 0; i < 16; i++) g48_tile(i, g48.v[i], g48_x(i), g48_y(i), G48_CELL), most = LV_MAX(most, g48.v[i]);
    game_score(g48.sc);
    game_state("g2048 score=%d over=%d max=%d", g48.sc, r48_stuck(g48.v), most);
}

static void g48_glide(void *o, int32_t k) /* 0..100: the tiles go; ..200: the grown and the new one come up */
{
    (void)o;
    if (k <= 100) {
        for (int i = 0; i < 16; i++)
            if (g48.from[i]) {
                int a = i, b = g48.to[i];
                lv_obj_set_pos(g48.tile[i], g48_x(a) + (g48_x(b) - g48_x(a)) * k / 100, g48_y(a) + (g48_y(b) - g48_y(a)) * k / 100);
            }
        return;
    }
    if (g48.from[0] != 0xFFFF) g48.from[0] = 0xFFFF, g48_draw(); /* once: the board as it is now */
    for (int i = 0; i < 16; i++)
        if (g48.grew[i] || i == g48.born)
            g48_tile(i, g48.v[i], g48_x(i), g48_y(i), i == g48.born ? G48_CELL * (k - 60) / 140 : G48_CELL + 6 - (k - 100) * 6 / 100);
}

static void g48_spawn(void)
{
    int empty[16], n = 0;
    for (int i = 0; i < 16; i++)
        if (!g48.v[i]) empty[n++] = i;
    if (n) g48.v[g48.born = empty[lv_rand(0, (uint32_t)n - 1)]] = lv_rand(0, 9) ? 2 : 4;
}

static void g48_fresh(void)
{
    lv_anim_delete(&g48, g48_glide);
    memset(g48.v, 0, sizeof g48.v);
    g48.sc = 0, g48.told = false;
    g48_spawn();
    g48_spawn();
    g48_draw();
}

static void g48_go(int dir)
{
    if (lv_anim_delete(&g48, g48_glide)) g48_draw(); /* a fast finger: the last move ends at once */
    memcpy(g48.from, g48.v, sizeof g48.v);
    int points = r48_move(g48.v, dir, g48.to, g48.grew);
    if (points < 0) return;
    game_go();
    g48.sc += points;
    g48_spawn();
    sound_play(points ? SFX_POP : SFX_TICK);
    for (int i = 0; i < 16; i++) if (g48.from[i]) lv_obj_move_foreground(g48.tile[i]);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &g48);
    lv_anim_set_exec_cb(&a, g48_glide);
    lv_anim_set_values(&a, 0, 200);
    lv_anim_set_duration(&a, G48_MS * 2);
    lv_anim_start(&a);
    bool won = false;
    for (int i = 0; i < 16; i++) won |= g48.v[i] == 2048;
    if (r48_stuck(g48.v)) {
        game_score(g48.sc);
        sound_play(SFX_LOSE);
        game_over("Game over", NULL);
    } else if (won && !g48.told) {
        g48.told = true;
        sound_play(SFX_WIN);
        game_score(g48.sc);
        game_stop("You made 2048");
    }
}

static void g48_touch(int what, int x, int y) /* the move comes as soon as the direction is clear, not when the finger leaves */
{
    if (what == GAME_DOWN) g48.press = (lv_point_t){x, y}, g48.used = false;
    if (what != GAME_MOVE || g48.used) return;
    int dx = x - g48.press.x, dy = y - g48.press.y;
    if (abs(dx) < 28 && abs(dy) < 28) return;
    g48.used = true;
    g48_go(abs(dx) > abs(dy) ? dx > 0 : dy > 0 ? 3 : 2);
}

static game_t g48_game = {.at = AT_2048, .hint = "Swipe to move", .hint_y = 412, .keeps = true, .fresh = g48_fresh, .draw = g48_draw, .touch = g48_touch};

void g_2048_open(lv_obj_t *scr)
{
    for (int i = 0; i < 16; i++) th_box(scr, g48_x(i), g48_y(i), G48_CELL, G48_CELL, 10, game_mix(th->panel, th->bg, 70));
    for (int i = 0; i < 16; i++) {
        g48.tile[i] = th_box(scr, 0, 0, G48_CELL, G48_CELL, 10, th->panel);
        lv_obj_center(th_text(g48.tile[i], th->body, th->text, ""));
    }
    game_open(scr, &g48_game);
}

void g_2048_close(void)
{
    lv_anim_delete(&g48, g48_glide);
    game_close();
}

/* ================= mines: six by six; a tap opens, a long press or the Flag key marks ================= */
#define MN_N 6
#define MN_ALL (MN_N * MN_N)
#define MN_MINES 6
#define MN_CELL 49
#define MN_X ((SCR - MN_N * MN_CELL) / 2)
#define MN_Y 90

static struct {
    lv_obj_t *cell[MN_ALL], *flag_key;
    bool mine[MN_ALL], open[MN_ALL], flag[MN_ALL], laid, flagging;
    int over, down;
    float t;
} mn;

static int mn_near(int i, int *out)
{
    int x = i % MN_N, y = i / MN_N, n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx, ny = y + dy;
            if ((dx || dy) && nx >= 0 && ny >= 0 && nx < MN_N && ny < MN_N) out[n++] = ny * MN_N + nx;
        }
    return n;
}

static int mn_count(int i, const bool *what)
{
    int nb[8], n = mn_near(i, nb), c = 0;
    for (int k = 0; k < n; k++) c += what[nb[k]];
    return c;
}

static int mn_left(void)
{
    int n = MN_MINES;
    for (int i = 0; i < MN_ALL; i++) n -= mn.flag[i];
    return n;
}

static void mn_head(void)
{
    char a[24], b[16];
    int s = (int)mn.t;
    snprintf(a, sizeof a, "%d left", mn_left());
    snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    if (!mn.over) game_head(a, b);
    game_state("mines left=%d opened=%d over=%d", mn_left(), (int)mn.laid, mn.over);
}

static void mn_draw(void)
{
    static const uint32_t inks[9] = {0, 0x5AC8FA, 0x30D158, 0xFF9F0A, 0xFF453A, 0xBF5AF2, 0x64D2FF, 0xFFFFFF, 0x8E8E93};
    for (int i = 0; i < MN_ALL; i++) {
        lv_obj_t *c = mn.cell[i], *num = lv_obj_get_child(c, 0);
        bool boom = mn.over == 2 && mn.mine[i], flag = mn.flag[i] && !boom;
        int n = mn.open[i] && !mn.mine[i] ? mn_count(i, mn.mine) : 0;
        lv_obj_set_style_bg_color(c, lv_color_hex(mn.open[i] && !boom ? game_mix(th->panel, th->bg, 45) : cell_ink()), 0);
        if (n) lv_label_set_text_fmt(num, "%d", n);
        else lv_label_set_text(num, "");
        lv_obj_set_style_text_color(num, lv_color_hex(inks[n]), 0);
        while (lv_obj_get_child_count(c) > 1) lv_obj_delete(lv_obj_get_child(c, 1)); /* made when needed: 36 sets take too much memory */
        if (boom) lv_obj_center(th_box(c, 0, 0, 20, 20, LV_RADIUS_CIRCLE, 0xFF453A));
        if (flag) th_box(c, 15, 10, 3, 26, 0, th->text), th_box(c, 18, 10, 15, 12, 2, 0xFF453A);
    }
    th_chip_set(mn.flag_key, mn.flagging);
    lv_obj_set_flag(mn.flag_key, LV_OBJ_FLAG_HIDDEN, mn.over != 0);
    mn_head();
}

static void mn_fresh(void)
{
    memset(mn.mine, 0, sizeof mn.mine), memset(mn.open, 0, sizeof mn.open), memset(mn.flag, 0, sizeof mn.flag);
    mn.laid = mn.flagging = false, mn.over = 0, mn.t = 0, mn.down = -1;
    mn_draw();
}

static void mn_lay(int first) /* after the first tap: neither under it nor next to it */
{
    int nb[8], n = mn_near(first, nb);
    for (int placed = 0; placed < MN_MINES;) {
        int i = (int)lv_rand(0, MN_ALL - 1);
        bool close = i == first || mn.mine[i];
        for (int k = 0; k < n; k++) close |= nb[k] == i;
        if (!close) mn.mine[i] = true, placed++;
    }
    mn.laid = true;
}

static void mn_open(int i)
{
    if (mn.open[i] || mn.flag[i]) return;
    int stack[MN_ALL], sp = 0; /* a cell opens as it goes in, so it goes in once and the stack cannot overflow */
    mn.open[i] = true;
    if (mn.mine[i]) { mn.over = 2; return; }
    stack[sp++] = i;
    while (sp) {
        int k = stack[--sp], nb[8], n = mn_near(k, nb);
        if (mn_count(k, mn.mine)) continue;
        for (int j = 0; j < n; j++)
            if (!mn.open[nb[j]] && !mn.flag[nb[j]]) mn.open[nb[j]] = true, stack[sp++] = nb[j];
    }
}

static void mn_mark(int i)
{
    if (mn.open[i]) return;
    game_go();
    mn.flag[i] = !mn.flag[i];
    sound_play(SFX_TICK);
    mn_draw();
}

static void mn_tap(int i)
{
    if (mn.flag[i]) return;
    if (!mn.laid) mn_lay(i);
    game_go();
    if (mn.open[i]) { /* a number with all its flags set opens the rest around it */
        int nb[8], n = mn_near(i, nb), about = mn_count(i, mn.mine);
        if (!about || mn_count(i, mn.flag) != about) return;
        for (int k = 0; k < n; k++) mn_open(nb[k]);
    } else mn_open(i);
    int closed = 0;
    for (int k = 0; k < MN_ALL; k++) closed += !mn.open[k];
    if (!mn.over && closed == MN_MINES) mn.over = 1;
    mn_draw();
    if (!mn.over) { sound_play(SFX_TAP); return; }
    sound_play(mn.over == 1 ? SFX_WIN : SFX_LOSE);
    if (mn.over == 1) game_record((int)mn.t);
    game_over(mn.over == 1 ? "You win" : "Boom", "");
}

static void mn_touch(int what, int x, int y)
{
    int cx = (x - MN_X) / MN_CELL, cy = (y - MN_Y) / MN_CELL;
    int i = x < MN_X || y < MN_Y || cx >= MN_N || cy >= MN_N ? -1 : cy * MN_N + cx;
    bool near = near_press(what, x, y);
    if (what == GAME_DOWN) mn.down = i;
    else if (!near) mn.down = -1;
    if ((i = mn.down) < 0) return;
    if (what == GAME_HOLD) mn.down = -1, mn_mark(i);
    else if (what == GAME_UP) mn.down = -1, mn.flagging ? mn_mark(i) : mn_tap(i);
}

static void mn_tick(float dt)
{
    int was = (int)mn.t;
    mn.t = fminf(mn.t + dt, 5999);
    if ((int)mn.t != was) mn_head();
}

static void mn_flag_cb(lv_event_t *e)
{
    (void)e;
    mn.flagging = !mn.flagging;
    th_chip_set(mn.flag_key, mn.flagging);
    sound_play(SFX_TAP);
}

static game_t mn_game = {.at = AT_MINES, .kind = BEST_TIME, .keeps = true, .open_end = true, .period = 200, .tick = mn_tick,
                         .fresh = mn_fresh, .draw = mn_draw, .touch = mn_touch};

void g_mines_open(lv_obj_t *scr)
{
    for (int i = 0; i < MN_ALL; i++) {
        lv_obj_t *c = mn.cell[i] = th_box(scr, MN_X + i % MN_N * MN_CELL + 2, MN_Y + i / MN_N * MN_CELL + 2, MN_CELL - 4, MN_CELL - 4, 6, th->panel);
        lv_obj_center(th_text(c, th->body, th->text, ""));
    }
    mn.flag_key = th_chip(scr, SCR / 2 - 75, GAME_FOOT_Y, 150, 48, "Flag", false, mn_flag_cb, NULL);
    game_open(scr, &mn_game);
}

void g_mines_close(void) { game_close(); }

/* ================= blocks: drag the three pieces on to an 8x8 board, full rows and columns go ================= */
#define BLK_CELL 33
#define BLK_X ((SCR - BLK_N * BLK_CELL) / 2)
#define BLK_Y 88
#define BLK_ALL (BLK_N * BLK_N)
#define BLK_LIFT 70 /* the piece hangs over the finger, in sight */
#define SLOT_W 86
#define SLOT_X (SCR / 2 - SLOT_W * 3 / 2)
#define SLOT_Y 356

static const uint32_t blk_ink[6] = {0x3B82F6, 0xF59E0B, 0x10B981, 0xA855F7, 0xEF4444, 0x06B6D4};

static struct {
    lv_obj_t *cell[BLK_ALL], *mini[3][9], *held, *part[9];
    uint8_t b[BLK_ALL], drawn[BLK_ALL];
    bool full[BLK_ALL];
    int8_t piece[3], hue[3];
    int sc, run, drag, at, lines;
} blk;

static void blk_cell(int i, int v) /* v: 0 empty, 1..6 a colour, +16 where the piece would land, 32 a full line */
{
    if (blk.drawn[i] == v) return;
    blk.drawn[i] = (uint8_t)v;
    uint32_t ink = v == 32 ? th->text : v ? blk_ink[(v - 1) & 7] : game_mix(th->text, th->bg, 9);
    lv_obj_set_style_bg_color(blk.cell[i], lv_color_hex(v & 16 ? game_mix(ink, th->bg, 45) : ink), 0);
}

static void blk_board(void)
{
    int s = blk.drag;
    for (int i = 0; i < BLK_ALL; i++) {
        int x = i % BLK_N, y = i / BLK_N, v = blk.b[i];
        if (s >= 0 && blk.at >= 0) {
            const blk_shape_t *p = &blk_shapes[blk.piece[s]];
            int px = x - blk.at % BLK_N, py = y - blk.at / BLK_N;
            if (px >= 0 && py >= 0 && px < p->w && py < p->h && p->bits >> (py * 4 + px) & 1) v = blk.hue[s] + 16;
        }
        blk_cell(i, v);
    }
}

static void blk_shape(lv_obj_t **part, int id, int hue, int size, int ox, int oy)
{
    int n = 0;
    for (int k = 0; k < 16 && id >= 0; k++) {
        if (!(blk_shapes[id].bits >> k & 1)) continue;
        lv_obj_remove_flag(part[n], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(part[n], ox + k % 4 * size, oy + k / 4 * size);
        lv_obj_set_style_bg_color(part[n++], lv_color_hex(blk_ink[hue - 1]), 0);
    }
    while (n < 9) lv_obj_add_flag(part[n++], LV_OBJ_FLAG_HIDDEN);
}

static void blk_draw(void)
{
    blk_board();
    int left = 0;
    for (int s = 0; s < 3; s++) {
        int id = blk.piece[s];
        const blk_shape_t *p = &blk_shapes[id < 0 ? 0 : id];
        blk_shape(blk.mini[s], s == blk.drag ? -1 : id, blk.hue[s], 15, SLOT_X + s * SLOT_W + (SLOT_W - p->w * 15) / 2, SLOT_Y + (66 - p->h * 15) / 2);
        left += id >= 0;
    }
    game_score(blk.sc);
    game_state("block score=%d left=%d done=%d drag=%d", blk.sc, left, game_phase() == GAME_OVER, blk.drag);
}

static void blk_deal(void) /* three new ones; at least one of them fits */
{
    bool fits = false;
    for (int tries = 0; tries < 60 && !fits; tries++)
        for (int s = 0; s < 3; s++) {
            blk.piece[s] = (int8_t)lv_rand(0, (uint32_t)blk_shape_n - 1), blk.hue[s] = (int8_t)lv_rand(1, 6);
            fits |= blk_fits_any(blk.b, blk.piece[s]);
        }
}

static void blk_fresh(void)
{
    lv_anim_delete(&blk, NULL);
    memset(blk.b, 0, sizeof blk.b);
    blk.sc = blk.run = blk.lines = 0, blk.drag = -1, blk.at = -1;
    blk_deal();
    blk_draw();
}

static void blk_next(void) /* the full lines go; more pieces, or the end */
{
    if (blk.lines) for (int i = 0; i < BLK_ALL; i++) if (blk.full[i]) blk.b[i] = 0;
    blk.lines = 0;
    if (blk.piece[0] < 0 && blk.piece[1] < 0 && blk.piece[2] < 0) blk_deal();
    bool fits = false;
    for (int s = 0; s < 3; s++) fits |= blk.piece[s] >= 0 && blk_fits_any(blk.b, blk.piece[s]);
    blk_draw();
    if (!fits) sound_play(SFX_LOSE), game_over("No more room", NULL);
    blk_draw();
}

static void blk_flash(void *o, int32_t v) { (void)o; (void)v; }
static void blk_flashed(lv_anim_t *a) { (void)a; blk_next(); }

static void blk_drop(void)
{
    int s = blk.drag, id = blk.piece[s];
    blk.drag = -1;
    lv_obj_add_flag(blk.held, LV_OBJ_FLAG_HIDDEN);
    if (blk.at < 0) { blk_draw(); return; } /* back to its place */
    const blk_shape_t *p = &blk_shapes[id];
    int cells = 0;
    for (int k = 0; k < 16; k++)
        if (p->bits >> k & 1) blk.b[blk.at + k / 4 * BLK_N + k % 4] = (uint8_t)blk.hue[s], cells++;
    blk.at = -1, blk.piece[s] = -1;
    game_go();
    blk.lines = blk_lines(blk.b, blk.full);
    blk.run = blk.lines ? blk.run + 1 : 0; /* lines move after move are worth more */
    blk.sc += cells + blk.lines * blk.lines * 80 + (blk.run > 1 ? (blk.run - 1) * 40 : 0);
    sound_play(blk.lines ? SFX_WIN : SFX_POP);
    if (!blk.lines) { blk_next(); return; }
    blk_draw();
    for (int i = 0; i < BLK_ALL; i++) if (blk.full[i]) blk_cell(i, 32);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &blk);
    lv_anim_set_exec_cb(&a, blk_flash);
    lv_anim_set_duration(&a, 160);
    lv_anim_set_completed_cb(&a, blk_flashed);
    lv_anim_start(&a);
}

static int blk_near(int id, int left, int top) /* the place under the piece, or the nearest one it fits in, less than a cell away */
{
    float fx = (float)(left - BLK_X) / BLK_CELL, fy = (float)(top - BLK_Y) / BLK_CELL, least = 0.85f * 0.85f;
    int at = -1;
    for (int cy = (int)floorf(fy); cy <= (int)floorf(fy) + 1; cy++)
        for (int cx = (int)floorf(fx); cx <= (int)floorf(fx) + 1; cx++) {
            float d = (cx - fx) * (cx - fx) + (cy - fy) * (cy - fy);
            if (d < least && blk_fits(blk.b, id, cx, cy)) least = d, at = cy * BLK_N + cx;
        }
    return at;
}

static void blk_touch(int what, int x, int y)
{
    if (blk.lines) return; /* the lines are going */
    if (what == GAME_DOWN && y >= SLOT_Y - 8) {
        int s = (x - SLOT_X) / SLOT_W;
        if (x < SLOT_X || s > 2 || blk.piece[s] < 0) return;
        blk.drag = s;
        const blk_shape_t *p = &blk_shapes[blk.piece[s]];
        lv_obj_set_size(blk.held, p->w * BLK_CELL, p->h * BLK_CELL);
        blk_shape(blk.part, blk.piece[s], blk.hue[s], BLK_CELL, 1, 1);
        lv_obj_remove_flag(blk.held, LV_OBJ_FLAG_HIDDEN);
        sound_play(SFX_TICK);
    }
    if (blk.drag < 0) return;
    if (what == GAME_UP) { blk_drop(); return; }
    const blk_shape_t *p = &blk_shapes[blk.piece[blk.drag]];
    int left = x - p->w * BLK_CELL / 2, top = y - BLK_LIFT - p->h * BLK_CELL / 2;
    lv_obj_set_pos(blk.held, left, top);
    int at = blk_near(blk.piece[blk.drag], left, top);
    if (what == GAME_DOWN) blk.at = at, blk_draw();
    else if (at != blk.at) blk.at = at, blk_board();
}

static game_t blk_game = {.at = AT_BLOCKS, .hint = "Drag a piece", .hint_y = 424, .keeps = true, .fresh = blk_fresh, .draw = blk_draw, .touch = blk_touch};

void g_block_open(lv_obj_t *scr)
{
    memset(blk.drawn, 0xFF, sizeof blk.drawn);
    blk.drag = -1, blk.at = -1;
    for (int i = 0; i < BLK_ALL; i++)
        blk.cell[i] = th_box(scr, BLK_X + i % BLK_N * BLK_CELL + 1, BLK_Y + i / BLK_N * BLK_CELL + 1, BLK_CELL - 2, BLK_CELL - 2, 5, th->panel);
    for (int s = 0; s < 3; s++)
        for (int k = 0; k < 9; k++) blk.mini[s][k] = th_box(scr, 0, 0, 13, 13, 3, th->text);
    blk.held = th_box(scr, 0, 0, 10, 10, 0, th->bg);
    lv_obj_set_style_bg_opa(blk.held, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(blk.held, LV_OBJ_FLAG_HIDDEN);
    for (int k = 0; k < 9; k++) blk.part[k] = th_box(blk.held, 0, 0, BLK_CELL - 2, BLK_CELL - 2, 5, th->text);
    game_open(scr, &blk_game);
}

void g_block_close(void)
{
    if (blk.lines) { /* closed while a line was going */
        for (int i = 0; i < BLK_ALL; i++) if (blk.full[i]) blk.b[i] = 0;
        blk.lines = 0;
        if (blk.piece[0] < 0 && blk.piece[1] < 0 && blk.piece[2] < 0) blk_deal();
    }
    lv_anim_delete(&blk, NULL);
    game_close();
}

/* ================= tic-tac-toe, against the watch or a friend; "3 marks": the fourth takes the oldest away ================= */
#define XO_CELL 96
#define XO_X (SCR / 2 - 144)
#define XO_Y 92

static const char *const xo_modes[] = {"Vs watch", "Vs friend", "3 marks", "3 marks duo"};
static struct {
    xo_t st;
    lv_obj_t *x[9][2], *o[9];
    lv_timer_t *think;
    int turn, won, line, first, down;
    bool draw;
} xo;
#define XO_FRIEND (game_mode() & 1)
#define XO_THREE (game_mode() >= 2)

static uint32_t xo_o_ink(void) { return th->accent == th->text ? th->dim : th->accent; }

static void xo_draw(void)
{
    bool ended = xo.won >= 0 || xo.draw;
    int marks = 0;
    for (int c = 0; c < 9; c++) {
        int who = xo.st.b[c];
        marks += who != 0;
        /* the oldest mark of the one who moves is faint: it is the next to go */
        bool going = XO_THREE && who && !ended && who - 1 == xo.turn && xo.st.n[who - 1] >= 3 && xo.st.q[who - 1][0] == c;
        bool lit = xo.won >= 0 && (xo_lines[xo.line][0] == c || xo_lines[xo.line][1] == c || xo_lines[xo.line][2] == c);
        int part = going || (ended && !lit) ? 30 : 100;
        for (int k = 0; k < 2; k++) {
            lv_obj_set_flag(xo.x[c][k], LV_OBJ_FLAG_HIDDEN, who != 1);
            lv_obj_set_style_line_color(xo.x[c][k], lv_color_hex(game_mix(th->text, th->bg, part)), 0);
        }
        lv_obj_set_flag(xo.o[c], LV_OBJ_FLAG_HIDDEN, who != 2);
        lv_obj_set_style_border_color(xo.o[c], lv_color_hex(game_mix(xo_o_ink(), th->bg, part)), 0);
    }
    static const char *const turns[2][2] = {{"Your turn", "Watch thinks"}, {"X, your turn", "O, your turn"}};
    if (!ended) game_head(turns[XO_FRIEND][xo.turn], "");
    game_state("xo turn=%d won=%d draw=%d marks=%d", xo.turn, xo.won, xo.draw, marks);
}

static void xo_move(int p, int c)
{
    xo_place(&xo.st, XO_THREE, p, c);
    xo.line = xo_line(&xo.st, p);
    if (xo.line >= 0) xo.won = p;
    else if (xo_full(&xo.st)) xo.draw = true;
    else xo.turn = !p;
    bool ended = xo.won >= 0 || xo.draw;
    xo_draw();
    if (!ended) { sound_play(SFX_TICK); return; }
    xo.first = !xo.first; /* the next game begins with the other one */
    bool lost = !XO_FRIEND && p == 1 && !xo.draw;
    sound_play(xo.draw ? SFX_OK : lost ? SFX_LOSE : SFX_WIN);
    if (!XO_FRIEND && xo.won == 0) game_record(1);
    game_over(xo.draw ? "Draw" : XO_FRIEND ? (p ? "O wins" : "X wins") : p ? "Watch wins" : "You win", "");
}

static void xo_watch_moves(lv_timer_t *t)
{
    (void)t;
    xo.think = NULL;
    int c = xo_pick(&xo.st, XO_THREE, lv_rand(0, 8));
    xo_t win = xo.st;
    xo_place(&win, XO_THREE, 1, c);
    if (xo_line(&win, 1) < 0 && lv_rand(0, 99) < 20) /* it slips sometimes, so it can be beaten */
        do c = (int)lv_rand(0, 8); while (xo.st.b[c]);
    xo_move(1, c);
}

static void xo_quiet(void)
{
    if (xo.think) lv_timer_delete(xo.think), xo.think = NULL;
}

static void xo_wait(void) /* the watch's turn: it takes its time */
{
    if (XO_FRIEND || !xo.turn || xo.won >= 0 || xo.draw || xo.think) return;
    xo.think = lv_timer_create(xo_watch_moves, 550, NULL), lv_timer_set_repeat_count(xo.think, 1);
}

static void xo_show(void) { xo_draw(); xo_wait(); }

static void xo_fresh(void)
{
    xo_quiet();
    memset(&xo.st, 0, sizeof xo.st);
    xo.turn = XO_FRIEND ? 0 : xo.first, xo.won = -1, xo.line = -1, xo.draw = false;
    xo_show();
}

static void xo_touch(int what, int x, int y)
{
    int cx = (x - XO_X) / XO_CELL, cy = (y - XO_Y) / XO_CELL;
    int c = x < XO_X || y < XO_Y || cx > 2 || cy > 2 ? -1 : cy * 3 + cx;
    bool near = near_press(what, x, y);
    if (what == GAME_DOWN) xo.down = c;
    c = xo.down;
    if (what != GAME_UP || c < 0 || !near || xo.st.b[c] || (xo.turn && !XO_FRIEND)) return;
    game_go();
    xo_move(xo.turn, c);
    xo_wait();
}

static game_t xo_game = {.at = AT_XO, .kind = BEST_WINS, .modes = xo_modes, .mode_n = 4, .keeps = true, .open_end = true,
                         .fresh = xo_fresh, .draw = xo_show, .touch = xo_touch};

void g_xo_open(lv_obj_t *scr)
{
    for (int i = 1; i < 3; i++) { /* the grid */
        th_box(scr, XO_X + i * XO_CELL - 2, XO_Y + 8, 4, 272, 2, th->faint);
        th_box(scr, XO_X + 8, XO_Y + i * XO_CELL - 2, 272, 4, 2, th->faint);
    }
    static lv_point_precise_t diag[2][2] = {{{0, 0}, {48, 48}}, {{48, 0}, {0, 48}}};
    for (int c = 0; c < 9; c++) {
        int cx = XO_X + c % 3 * XO_CELL + XO_CELL / 2, cy = XO_Y + c / 3 * XO_CELL + XO_CELL / 2;
        for (int k = 0; k < 2; k++) {
            lv_obj_t *l = xo.x[c][k] = lv_line_create(scr);
            lv_line_set_points(l, diag[k], 2);
            lv_obj_set_style_line_width(l, 9, 0);
            lv_obj_set_style_line_rounded(l, th->radius > 0, 0);
            lv_obj_set_pos(l, cx - 24, cy - 24);
            lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        }
        lv_obj_t *o = xo.o[c] = th_box(scr, cx - 29, cy - 29, 58, 58, th->radius ? LV_RADIUS_CIRCLE : 0, th->bg);
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(o, 9, 0);
    }
    game_open(scr, &xo_game);
}

void g_xo_close(void)
{
    xo_quiet();
    game_close();
}

/* ================= four in a row, against the watch or a friend: slide to a column, let go to drop ================= */
#define C4_CELL 46
#define C4_X ((SCR - C4_COLS * C4_CELL) / 2)
#define C4_Y 98
#define C4_ALL (C4_COLS * C4_ROWS)

static const char *const c4_modes[] = {"Vs watch", "Vs friend"};
static const uint32_t c4_ink[2] = {0xFF453A, 0xFFD60A}; /* the same in every theme: two themes have one colour only */
static struct {
    lv_obj_t *disc[C4_ALL], *falls;
    lv_timer_t *think;
    uint8_t b[C4_ALL], win[C4_ALL];
    int turn, won, moves, first, col, cell;
} c4;
#define C4_FRIEND (game_mode() == 1)

static void c4_draw(void)
{
    int aim = c4.col >= 0 ? c4_row(c4.b, c4.col) * C4_COLS + c4.col : -1;
    for (int i = 0; i < C4_ALL; i++) {
        int v = i == c4.cell ? 0 : c4.b[i];
        bool lost = c4.won && !c4.win[i];
        lv_obj_set_style_bg_color(c4.disc[i], lv_color_hex(!v ? th->bg : lost ? game_mix(c4_ink[v - 1], th->bg, 35) : c4_ink[v - 1]), 0);
        lv_obj_set_style_border_width(c4.disc[i], i == aim ? 4 : 0, 0);
        lv_obj_set_style_border_color(c4.disc[i], lv_color_hex(c4_ink[c4.turn]), 0);
    }
    static const char *const turns[2][2] = {{"Your turn", "Watch thinks"}, {"Red's turn", "Yellow's turn"}};
    bool draw = !c4.won && c4.moves == C4_ALL;
    if (!c4.won && !draw) game_head(turns[C4_FRIEND][c4.turn], "");
    game_state("c4 turn=%d won=%d draw=%d moves=%d col=%d", c4.turn, c4.won, draw, c4.moves, c4.col);
}

static void c4_wait(void);

static void c4_landed(void)
{
    int i = c4.cell, who = c4.b[i];
    c4.cell = -1;
    lv_obj_add_flag(c4.falls, LV_OBJ_FLAG_HIDDEN);
    if (c4_won(c4.b, i, c4.win)) c4.won = who;
    bool draw = !c4.won && c4.moves == C4_ALL;
    if (!c4.won && !draw) {
        c4.turn = !c4.turn;
        sound_play(SFX_TICK);
        c4_draw();
        c4_wait();
        return;
    }
    c4_draw();
    c4.first = !c4.first;
    sound_play(draw ? SFX_OK : !C4_FRIEND && who == 2 ? SFX_LOSE : SFX_WIN);
    if (!C4_FRIEND && c4.won == 1) game_record(1);
    game_over(draw ? "Draw" : C4_FRIEND ? (who == 1 ? "Red wins" : "Yellow wins") : who == 1 ? "You win" : "Watch wins", "");
}

static void c4_fall(void *o, int32_t y) { lv_obj_set_y(o, y); }
static void c4_fell(lv_anim_t *a) { (void)a; c4_landed(); }

static void c4_drop(int col)
{
    int y = c4_row(c4.b, col);
    c4.col = -1;
    if (y < 0) { sound_play(SFX_ERR); c4_draw(); return; }
    c4.cell = y * C4_COLS + col;
    c4.b[c4.cell] = (uint8_t)(c4.turn + 1), c4.moves++;
    c4_draw();
    lv_obj_set_style_bg_color(c4.falls, lv_color_hex(c4_ink[c4.turn]), 0);
    lv_obj_set_pos(c4.falls, C4_X + col * C4_CELL + 3, C4_Y + 3);
    lv_obj_remove_flag(c4.falls, LV_OBJ_FLAG_HIDDEN);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, c4.falls);
    lv_anim_set_exec_cb(&a, c4_fall);
    lv_anim_set_values(&a, C4_Y + 3, C4_Y + y * C4_CELL + 3);
    lv_anim_set_duration(&a, (uint32_t)(80 + 45 * y));
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&a, c4_fell);
    lv_anim_start(&a);
}

static void c4_watch_moves(lv_timer_t *t)
{
    (void)t;
    c4.think = NULL;
    c4_drop(c4_pick(c4.b, 2, 4, lv_rand(0, 127)));
}

static void c4_quiet(void)
{
    if (c4.think) lv_timer_delete(c4.think), c4.think = NULL;
    lv_anim_delete(c4.falls, c4_fall);
}

static void c4_wait(void)
{
    if (C4_FRIEND || !c4.turn || c4.won || c4.moves == C4_ALL || c4.think) return;
    c4.think = lv_timer_create(c4_watch_moves, 400, NULL), lv_timer_set_repeat_count(c4.think, 1);
}

static void c4_show(void) { c4_draw(); c4_wait(); }

static void c4_fresh(void)
{
    c4_quiet();
    lv_obj_add_flag(c4.falls, LV_OBJ_FLAG_HIDDEN);
    memset(c4.b, 0, sizeof c4.b);
    c4.turn = C4_FRIEND ? 0 : c4.first, c4.won = 0, c4.moves = 0, c4.col = c4.cell = -1;
    c4_show();
}

static void c4_touch(int what, int x, int y)
{
    if (c4.cell >= 0 || (c4.turn && !C4_FRIEND)) return;
    int w = C4_COLS * C4_CELL, in = x - C4_X; /* a finger beside the board means the column at its edge */
    int col = in < -30 || in >= w + 30 || y < C4_Y - 12 || y > C4_Y + C4_ROWS * C4_CELL + 12 ? -1 : LV_CLAMP(0, in, w - 1) / C4_CELL;
    if ((col >= 0 && c4_row(c4.b, col) < 0)) col = -1;
    if (what == GAME_UP) {
        if (c4.col < 0) return;
        game_go();
        c4_drop(c4.col);
    } else if (col != c4.col && (what == GAME_DOWN || what == GAME_MOVE)) {
        c4.col = col;
        c4_draw();
    }
}

static game_t c4_game = {.at = AT_C4, .kind = BEST_WINS, .modes = c4_modes, .mode_n = 2, .keeps = true, .open_end = true,
                         .fresh = c4_fresh, .draw = c4_show, .touch = c4_touch};

void g_c4_open(lv_obj_t *scr)
{
    th_box(scr, C4_X - 5, C4_Y - 5, C4_COLS * C4_CELL + 10, C4_ROWS * C4_CELL + 10, 18, cell_ink());
    for (int i = 0; i < C4_ALL; i++)
        c4.disc[i] = th_box(scr, C4_X + i % C4_COLS * C4_CELL + 3, C4_Y + i / C4_COLS * C4_CELL + 3, C4_CELL - 6, C4_CELL - 6, LV_RADIUS_CIRCLE, th->bg);
    c4.falls = th_box(scr, 0, 0, C4_CELL - 6, C4_CELL - 6, LV_RADIUS_CIRCLE, th->bg);
    lv_obj_add_flag(c4.falls, LV_OBJ_FLAG_HIDDEN);
    c4.col = -1;
    game_open(scr, &c4_game);
}

void g_c4_close(void)
{
    if (c4.cell >= 0) { /* closed while a disc was falling: it is there already */
        int who = c4.b[c4.cell];
        if (c4_won(c4.b, c4.cell, c4.win) || c4.moves == C4_ALL) c4_game.live = false;
        else c4.turn = who == 1;
        c4.cell = -1;
    }
    c4_quiet();
    game_close();
}
