/* The games that move by themselves: snake, simon, orbit, ping-pong, duel; and the yes or no wheel.
   The board games are in boards.c, the frame around all of them in game.c, the magic 8 ball in apps.c. */
#include "extra.h"
#include "game.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCR 466
#define CX (SCR / 2)

/* ================= snake: swipe to turn, without lifting the finger if you like ================= */
#define SN_N 15
#define SN_ALL (SN_N * SN_N)
#define SN_CELL 20
#define SN_X ((SCR - SN_N * SN_CELL) / 2)
#define SN_Y 86
#define SN_SWIPE 18

enum { SN_CLASSIC, SN_WALLS, SN_MAZE, SN_FAST };
static const char *const sn_modes[] = {"Classic", "Walls", "Maze", "Fast"};

static struct {
    cvs_t c;
    int8_t x[SN_ALL], y[SN_ALL];
    int len, dx, dy, fx, fy, sc, turns;
    int8_t turn[2][2]; /* a second quick swipe waits for the next step */
    lv_point_t from;
    bool alive;
} sn;

static bool sn_wall(int x, int y)
{
    if (game_mode() != SN_MAZE) return false;
    return ((y == 3 || y == 11) && x >= 4 && x <= 10) || ((x == 2 || x == 12) && (y == 5 || y == 6 || y == 8 || y == 9));
}

static bool sn_on(int x, int y, int n) /* on the first n pieces */
{
    for (int i = 0; i < n; i++)
        if (sn.x[i] == x && sn.y[i] == y) return true;
    return false;
}

static void sn_cell(int x, int y)
{
    uint32_t snake = th->accent, body = game_mix(snake, th->bg, 62);
    int px = x * SN_CELL, py = y * SN_CELL;
    cvs_rect(&sn.c, px, py, SN_CELL, SN_CELL, th->bg);
    if (sn_wall(x, y)) cvs_rect(&sn.c, px + 1, py + 1, SN_CELL - 2, SN_CELL - 2, game_mix(th->text, th->bg, 45));
    else if (sn.x[0] == x && sn.y[0] == y) {
        cvs_rect(&sn.c, px, py, SN_CELL, SN_CELL, sn.alive ? snake : 0xFF453A);
        for (int k = -1; k <= 1; k += 2) /* the eyes look ahead */
            cvs_rect(&sn.c, px + 8 + sn.dx * 4 + sn.dy * k * 5, py + 8 + sn.dy * 4 + sn.dx * k * 5, 4, 4, th->bg);
    } else if (sn_on(x, y, sn.len)) cvs_rect(&sn.c, px + 1, py + 1, SN_CELL - 2, SN_CELL - 2, body);
    else if (x == sn.fx && y == sn.fy) cvs_disc(&sn.c, px + SN_CELL / 2, py + SN_CELL / 2, 7, 0xFF453A);
    cvs_show(&sn.c, px, py, SN_CELL, SN_CELL);
}

static void sn_state(void)
{
    game_state("snake score=%d len=%d alive=%d dx=%d dy=%d", sn.sc, sn.len, sn.alive, sn.dx, sn.dy);
}

static void sn_draw(void)
{
    for (int i = 0; i < SN_ALL; i++) sn_cell(i % SN_N, i / SN_N);
    sn_state();
}

static void sn_food(void)
{
    int free[SN_ALL], n = 0;
    for (int i = 0; i < SN_ALL; i++)
        if (!sn_on(i % SN_N, i / SN_N, sn.len) && !sn_wall(i % SN_N, i / SN_N)) free[n++] = i;
    int at = n ? free[lv_rand(0, (uint32_t)n - 1)] : -1;
    sn.fx = n ? at % SN_N : -1, sn.fy = n ? at / SN_N : -1;
}

static void sn_speed(void)
{
    bool fast = game_mode() == SN_FAST;
    int ms = (fast ? 125 : 200) - (sn.len - 4) * 2;
    game_period(LV_MAX(ms, fast ? 80 : 110));
}

static void sn_fresh(void)
{
    sn.len = 4, sn.dx = 1, sn.dy = 0, sn.sc = 0, sn.alive = true, sn.turns = 0;
    for (int i = 0; i < 4; i++) sn.x[i] = (int8_t)(6 - i), sn.y[i] = SN_N / 2;
    sn_food();
    sn_speed();
    game_score(0);
    lv_obj_t *rim = lv_obj_get_sibling(sn.c.obj, -1);
    bool open = game_mode() == SN_CLASSIC || game_mode() == SN_FAST; /* a faint rim: the snake comes out on the other side */
    lv_obj_set_style_border_color(rim, lv_color_hex(open ? th->faint : th->accent), 0);
    sn_draw();
}

static void sn_tick(float dt)
{
    (void)dt;
    if (sn.turns) {
        sn.dx = sn.turn[0][0], sn.dy = sn.turn[0][1];
        memcpy(sn.turn[0], sn.turn[1], sizeof sn.turn[0]), sn.turns--;
    }
    int nx = sn.x[0] + sn.dx, ny = sn.y[0] + sn.dy;
    if (game_mode() == SN_CLASSIC || game_mode() == SN_FAST) nx = (nx + SN_N) % SN_N, ny = (ny + SN_N) % SN_N;
    bool out = nx < 0 || ny < 0 || nx >= SN_N || ny >= SN_N;
    if (out || sn_wall(nx, ny) || sn_on(nx, ny, sn.len - 1)) { /* the tail moves away in time */
        sn.alive = false;
        sn_cell(sn.x[0], sn.y[0]);
        sn_state();
        sound_play(SFX_LOSE);
        game_over("Game over", NULL);
        return;
    }
    bool ate = nx == sn.fx && ny == sn.fy;
    int tx = sn.x[sn.len - 1], ty = sn.y[sn.len - 1], hx = sn.x[0], hy = sn.y[0];
    if (ate) sn.len++;
    for (int i = sn.len - 1; i > 0; i--) sn.x[i] = sn.x[i - 1], sn.y[i] = sn.y[i - 1];
    sn.x[0] = (int8_t)nx, sn.y[0] = (int8_t)ny;
    if (ate) {
        sn.sc += 10;
        sn_food();
        sn_speed();
        game_score(sn.sc);
        sound_play(SFX_POP);
        if (sn.fx >= 0) sn_cell(sn.fx, sn.fy);
    }
    sn_cell(tx, ty), sn_cell(hx, hy), sn_cell(nx, ny);
    sn_state();
    if (sn.fx < 0) sound_play(SFX_WIN), game_over("You win", NULL); /* no place left */
}

static void sn_touch(int what, int x, int y)
{
    if (what == GAME_DOWN) sn.from = (lv_point_t){x, y};
    int mx = x - sn.from.x, my = y - sn.from.y;
    if (what != GAME_MOVE || (abs(mx) < SN_SWIPE && abs(my) < SN_SWIPE)) return;
    sn.from = (lv_point_t){x, y};
    int dx = abs(mx) > abs(my) ? (mx > 0 ? 1 : -1) : 0, dy = dx ? 0 : my > 0 ? 1 : -1;
    bool first = game_phase() == GAME_READY;
    if (first && sn.sc == 0 && dx == -1 && sn.dx == 1) { /* the first swipe is to the left: it turns round */
        for (int i = 0; i < sn.len / 2; i++) { int8_t t = sn.x[i]; sn.x[i] = sn.x[sn.len - 1 - i], sn.x[sn.len - 1 - i] = t; }
        sn.dx = -1;
        sn_draw();
    }
    int lx = sn.turns ? sn.turn[sn.turns - 1][0] : sn.dx, ly = sn.turns ? sn.turn[sn.turns - 1][1] : sn.dy;
    if (sn.turns < 2 && dx != -lx && dy != -ly) {
        sn.turn[sn.turns][0] = (int8_t)dx, sn.turn[sn.turns++][1] = (int8_t)dy;
        sound_play(SFX_TICK);
    }
    game_go();
}

static game_t sn_game = {.at = AT_SNAKE, .modes = sn_modes, .mode_n = 4, .hint = "Swipe to go", .hint_y = 300, .action = true, .period = 200,
                         .tick = sn_tick, .fresh = sn_fresh, .touch = sn_touch};

void g_snake_open(lv_obj_t *scr)
{
    cvs_make(&sn.c, scr, SN_X, SN_Y, SN_N * SN_CELL, SN_N * SN_CELL, th->faint);
    game_open(scr, &sn_game);
}

void g_snake_close(void)
{
    game_close();
    cvs_free(&sn.c);
}

/* ================= simon: repeat the lights ================= */
static struct {
    lv_obj_t *pad[4], *center, *word;
    uint8_t seq[100];
    int len, pos, lit;
    bool showing;
    float wait;
} sm;

static const uint32_t sm_ink[4] = {0xFF453A, 0x30D158, 0x2F7BFF, 0xFFC400};

static void sm_light(int i, bool on)
{
    if (i < 0) return;
    lv_obj_set_style_bg_color(sm.pad[i], lv_color_hex(on ? game_mix(0xFFFFFF, sm_ink[i], 25) : game_mix(sm_ink[i], 0, 34)), 0);
    sm.lit = on ? i : -1;
    if (on) sound_play(SFX_NOTE1 + i);
}

static void sm_state(void)
{
    game_state("simon len=%d next=%d showing=%d", sm.len, sm.showing ? -1 : sm.seq[sm.pos], sm.showing);
}

static void sm_show(void) /* from the first light */
{
    sm.showing = true, sm.pos = 0, sm.wait = 0.7f;
    sm_light(sm.lit, false);
    game_head("Watch", NULL);
    sm_state();
}

static void sm_fresh(void)
{
    for (int i = 0; i < 4; i++) sm_light(i, false);
    sm.len = 1, sm.showing = true, sm.pos = 0;
    sm.seq[0] = (uint8_t)lv_rand(0, 3);
    game_score(0);
    lv_label_set_text(sm.center, "0");
    sm_state();
}

static void sm_tick(float dt)
{
    if (!sm.showing || (sm.wait -= dt) > 0) return;
    float on = fmaxf(0.2f, 0.45f - sm.len * 0.015f); /* longer rows go faster */
    if (sm.lit >= 0) { /* a short gap: the same light twice is two lights */
        sm_light(sm.lit, false);
        sm.wait = on * 0.4f, sm.pos++;
        if (sm.pos < sm.len) return;
        sm.showing = false, sm.pos = 0;
        game_head("Your turn", NULL);
        sm_state();
        return;
    }
    sm_light(sm.seq[sm.pos], true);
    sm.wait = on;
}

static void sm_touch(int what, int x, int y)
{
    if (what == GAME_DOWN && game_phase() == GAME_READY) { game_go(); sm_show(); return; }
    if (sm.showing) return;
    if (what == GAME_UP) sm_light(sm.lit, false);
    int dx = x - CX, dy = y - 245;
    if (what != GAME_DOWN || dx * dx + dy * dy < 50 * 50 || abs(dx) > 156 || abs(dy) > 156) return;
    int i = (dx > 0) + (dy > 0) * 2;
    sm_light(sm.lit, false);
    sm_light(i, true);
    if (sm.seq[sm.pos] != i) {
        sm_light(i, false);
        sm_light(sm.seq[sm.pos], true); /* it was this one */
        sound_play(SFX_LOSE);
        game_over("Wrong light", NULL);
        return;
    }
    if (++sm.pos >= sm.len) {
        game_score(sm.len);
        lv_label_set_text_fmt(sm.center, "%d", sm.len);
        if (sm.len >= (int)sizeof sm.seq) { sound_play(SFX_WIN); game_over("You win", NULL); return; }
        sm.seq[sm.len++] = (uint8_t)lv_rand(0, 3);
        sm_show();
        sm_light(i, true); /* the pressed one stays lit for its moment */
        sm.pos = -1, sm.wait = 0.25f;
        return;
    }
    sm_state();
}

static game_t sm_game = {.at = AT_SIMON, .hint = "Tap to start", .hint_y = 404, .action = true, .period = 30, .tick = sm_tick, .fresh = sm_fresh,
                         .touch = sm_touch};

void g_simon_open(lv_obj_t *scr)
{
    sm.lit = -1;
    for (int i = 0; i < 4; i++) sm.pad[i] = th_box(scr, i % 2 ? 238 : 80, i / 2 ? 250 : 92, 148, 148, 34, sm_ink[i]);
    th_box(scr, CX - 50, 245 - 50, 100, 100, LV_RADIUS_CIRCLE, th->bg);
    sm.center = th_text(scr, th->body, th->text, "0");
    lv_obj_align(sm.center, LV_ALIGN_CENTER, 0, 245 - CX);
    game_open(scr, &sm_game);
}

void g_simon_close(void) { game_close(); }

/* ================= orbit: tap to fly through the gates ================= */
#define FL_W 340
#define FL_H 300
#define FL_X ((SCR - FL_W) / 2)
#define FL_Y 88
#define FL_GATE 48
#define FL_EVERY 200
#define FL_AT 76 /* the orb stays here */
#define FL_R 12

static struct {
    cvs_t c;
    float y, vy, x[2];
    int hole[2], sc;
    bool passed[2], dead;
} fl;

static int fl_open(void) { return LV_MAX(100, 128 - fl.sc); }

static void fl_gate(int k, bool on)
{
    int x = (int)fl.x[k], top = fl.hole[k] - fl_open() / 2, low = fl.hole[k] + fl_open() / 2;
    if (!on) { cvs_rect(&fl.c, x, 0, FL_GATE, FL_H, th->bg); cvs_show(&fl.c, x, 0, FL_GATE, FL_H); return; }
    uint32_t ink = game_mix(th->accent, th->bg, 55);
    cvs_rect(&fl.c, x + 3, 0, FL_GATE - 6, top, ink), cvs_rect(&fl.c, x + 3, low, FL_GATE - 6, FL_H - low, ink);
    cvs_rect(&fl.c, x, top - 14, FL_GATE, 14, th->accent), cvs_rect(&fl.c, x, low, FL_GATE, 14, th->accent);
    cvs_show(&fl.c, x, 0, FL_GATE, FL_H);
}

static void fl_orb(bool on)
{
    int y = (int)fl.y;
    cvs_disc(&fl.c, FL_AT, y, FL_R, !on ? th->bg : fl.dead ? 0xFF453A : th->text);
    if (on) cvs_disc(&fl.c, FL_AT + 5, y - 4, 3, th->bg);
    cvs_show(&fl.c, FL_AT - FL_R, y - FL_R, 2 * FL_R + 1, 2 * FL_R + 1);
}

static void fl_state(void) { game_state("flappy score=%d over=%d y=%d", fl.sc, fl.dead, (int)fl.y); }

static void fl_hole(int k) { fl.hole[k] = (int)lv_rand(80, FL_H - 80), fl.passed[k] = false; }

static void fl_fresh(void)
{
    fl.y = FL_H / 2 - 20, fl.vy = 0, fl.sc = 0, fl.dead = false;
    for (int k = 0; k < 2; k++) fl.x[k] = FL_W + 60 + (float)(k * FL_EVERY), fl_hole(k);
    game_score(0);
    cvs_clear(&fl.c, th->bg);
    fl_orb(true);
    cvs_show(&fl.c, 0, 0, FL_W, FL_H);
    fl_state();
}

static void fl_tick(float dt)
{
    fl_orb(false);
    fl.vy += 900 * dt, fl.y += fl.vy * dt;
    if (fl.y < FL_R) fl.y = FL_R, fl.vy = 0;
    if (fl.y > FL_H - FL_R - 1) fl.y = FL_H - FL_R - 1, fl.dead = true;
    float go = fminf(105 + 3 * fl.sc, 175) * dt;
    for (int k = 0; k < 2; k++) {
        fl_gate(k, false);
        fl.x[k] -= go;
        if (fl.x[k] < -FL_GATE) fl.x[k] += 2 * FL_EVERY, fl_hole(k);
        bool in = FL_AT + FL_R - 2 > fl.x[k] && FL_AT - FL_R + 2 < fl.x[k] + FL_GATE;
        if (in && fabsf(fl.y - fl.hole[k]) > fl_open() / 2.0f - FL_R + 2) fl.dead = true;
        fl_gate(k, true);
        if (!fl.passed[k] && !fl.dead && fl.x[k] + FL_GATE < FL_AT - FL_R + 2) {
            fl.passed[k] = true;
            game_score(++fl.sc);
            sound_play(SFX_POP);
        }
    }
    fl_orb(true);
    fl_state();
    if (fl.dead) sound_play(SFX_LOSE), game_over("Game over", NULL);
}

static void fl_touch(int what, int x, int y)
{
    (void)x, (void)y;
    if (what != GAME_DOWN) return; /* on the press, not when the finger leaves */
    game_go();
    fl.vy = -295;
    sound_play(SFX_TICK);
}

static game_t fl_game = {.at = AT_ORBIT, .hint = "Tap to fly", .hint_y = 330, .action = true, .period = 20, .tick = fl_tick, .fresh = fl_fresh,
                         .touch = fl_touch};

void g_flappy_open(lv_obj_t *scr)
{
    cvs_make(&fl.c, scr, FL_X, FL_Y, FL_W, FL_H, th->faint);
    game_open(scr, &fl_game);
}

void g_flappy_close(void)
{
    game_close();
    cvs_free(&fl.c);
}

/* ================= ping-pong against the watch, up to 5 ================= */
#define PG_W 304
#define PG_H 296
#define PG_X ((SCR - PG_W) / 2)
#define PG_Y 88
#define PG_BAT 72
#define PG_R 8
#define PG_TO 5

static const char *const pg_modes[] = {"Easy", "Normal", "Hard"};
static struct {
    cvs_t c;
    float bx, by, vx, vy, me, it, want, rest;
    int mine, its;
} pg;

static void pg_bat(bool left, bool on)
{
    int x = left ? 8 : PG_W - 18, y = (int)(left ? pg.me : pg.it) - PG_BAT / 2;
    cvs_rect(&pg.c, x, y, 10, PG_BAT, !on ? th->bg : left ? th->text : 0xFF453A);
    cvs_show(&pg.c, x, y, 10, PG_BAT);
}

static void pg_net(void)
{
    for (int y = 6; y < PG_H; y += 26) cvs_rect(&pg.c, PG_W / 2 - 1, y, 2, 12, th->faint);
}

static void pg_ball(bool on)
{
    int x = (int)pg.bx, y = (int)pg.by;
    cvs_disc(&pg.c, x, y, PG_R, on ? th->text : th->bg);
    cvs_show(&pg.c, x - PG_R, y - PG_R, 2 * PG_R + 1, 2 * PG_R + 1);
}

static void pg_state(void)
{
    game_state("pong %d:%d me=%d ball=%d,%d", pg.mine, pg.its, (int)pg.me, (int)pg.bx, (int)pg.by);
}

static void pg_score(void)
{
    char t[16];
    snprintf(t, sizeof t, "%d : %d", pg.mine, pg.its);
    game_head(t, NULL);
}

static void pg_serve(bool to_me)
{
    pg.bx = PG_W / 2, pg.by = PG_H / 2, pg.rest = 0.7f;
    pg.vx = to_me ? -230 : 230;
    pg.vy = (lv_rand(0, 1) ? 1 : -1) * (float)lv_rand(50, 130);
}

static void pg_fresh(void)
{
    pg.mine = pg.its = 0, pg.me = pg.it = pg.want = PG_H / 2;
    pg_serve(true);
    pg_score();
    cvs_clear(&pg.c, th->bg);
    pg_net(), pg_bat(true, true), pg_bat(false, true), pg_ball(true);
    cvs_show(&pg.c, 0, 0, PG_W, PG_H);
    pg_state();
}

static float pg_step(float from, float to, float most) { float d = to - from; return from + (d > most ? most : d < -most ? -most : d); }

static bool pg_hit(float bat, float away) /* the ball is at a bat: where it hits decides the way it goes */
{
    float off = pg.by - bat;
    if (fabsf(off) > PG_BAT / 2.0f + PG_R) return false;
    pg.vx = away * fminf(fabsf(pg.vx) * 1.05f, 440);
    pg.vy = off * 6.5f;
    sound_play(SFX_TICK);
    return true;
}

static void pg_tick(float dt)
{
    static const float speed[3] = {105, 150, 215};
    pg_ball(false), pg_bat(true, false), pg_bat(false, false);
    pg.me = pg_step(pg.me, pg.want, 1400 * dt);
    pg.it = pg_step(pg.it, pg.vx > 0 ? pg.by : PG_H / 2, speed[game_mode()] * dt);
    pg.it = fminf(fmaxf(pg.it, PG_BAT / 2), PG_H - PG_BAT / 2);
    if (pg.rest > 0) pg.rest -= dt;
    else {
        pg.bx += pg.vx * dt, pg.by += pg.vy * dt;
        if (pg.by < PG_R) pg.by = PG_R, pg.vy = fabsf(pg.vy);
        if (pg.by > PG_H - PG_R - 1) pg.by = PG_H - PG_R - 1, pg.vy = -fabsf(pg.vy);
        if (pg.vx < 0 && pg.bx < 18 + PG_R && pg.bx > 6) pg_hit(pg.me, 1);
        else if (pg.vx > 0 && pg.bx > PG_W - 18 - PG_R && pg.bx < PG_W - 6) pg_hit(pg.it, -1);
        if (pg.bx < -PG_R || pg.bx > PG_W + PG_R) {
            bool won = pg.bx > 0;
            won ? pg.mine++ : pg.its++;
            pg_score();
            sound_play(won ? SFX_POP : SFX_ERR);
            pg_serve(!won);
        }
    }
    pg_net(), pg_bat(true, true), pg_bat(false, true), pg_ball(true);
    pg_state();
    if (pg.mine < PG_TO && pg.its < PG_TO) return;
    char t[16];
    snprintf(t, sizeof t, "%d:%d", pg.mine, pg.its);
    bool won = pg.mine > pg.its;
    if (won) game_record(1);
    sound_play(won ? SFX_WIN : SFX_LOSE);
    game_over(won ? "You win" : "Watch wins", t);
}

static void pg_touch(int what, int x, int y)
{
    (void)x;
    if (what != GAME_DOWN && what != GAME_MOVE) return;
    pg.want = LV_CLAMP(PG_BAT / 2, y - PG_Y, PG_H - PG_BAT / 2);
    if (what == GAME_DOWN) game_go();
}

static game_t pg_game = {.at = AT_PONG, .kind = BEST_WINS, .modes = pg_modes, .mode_n = 3, .hint = "Touch and move", .hint_y = 330,
                         .action = true, .period = 20, .tick = pg_tick, .fresh = pg_fresh, .touch = pg_touch};

void g_pong_open(lv_obj_t *scr)
{
    cvs_make(&pg.c, scr, PG_X, PG_Y, PG_W, PG_H, th->faint);
    game_open(scr, &pg_game);
}

void g_pong_close(void)
{
    game_close();
    cvs_free(&pg.c);
}

/* ================= duel: who is faster; the players take turns ================= */
#define DU_ROUNDS 3
#define DU_LATE 999

enum { DU_ASK, DU_WAIT, DU_GO, DU_SHOWN };
static const char *const du_modes[] = {"2 players", "Alone"};
static struct {
    lv_obj_t *disc, *big, *small;
    int step, who, round, sum[2], got;
    float wait;
    uint32_t at;
} du;
#define DU_PLAYERS (game_mode() ? 1 : 2)

static void du_say(uint32_t ink, const char *big, const char *small)
{
    lv_obj_set_style_bg_color(du.disc, lv_color_hex(ink), 0);
    lv_obj_set_style_text_color(du.big, lv_color_hex(du.step == DU_GO ? 0x06280F : 0xFFFFFF), 0);
    lv_label_set_text(du.big, big);
    lv_label_set_text(du.small, th_label(small));
    static const char *const names[] = {"ask", "wait", "go", "shown"};
    game_state("duel step=%s who=%d round=%d got=%d sums=%d:%d", names[du.step], du.who, du.round, du.got, du.sum[0], du.sum[1]);
}

static void du_ask(void)
{
    char t[24], h[24];
    du.step = DU_ASK;
    snprintf(h, sizeof h, "Round %d of %d", du.round + 1, DU_ROUNDS);
    game_head(h, "");
    if (DU_PLAYERS == 2) snprintf(t, sizeof t, "PLAYER %d", du.who + 1);
    else snprintf(t, sizeof t, "READY?");
    du_say(du.who ? 0x7A4A00 : 0x1D3F8F, t, "Tap to start");
}

static void du_fresh(void)
{
    du.who = du.round = du.got = du.sum[0] = du.sum[1] = 0;
    du_ask();
}

static void du_took(int ms)
{
    char t[16];
    du.step = DU_SHOWN, du.got = ms, du.at = lv_tick_get();
    du.sum[du.who] += ms;
    if (ms < DU_LATE) game_record(ms), snprintf(t, sizeof t, "%d", ms);
    else snprintf(t, sizeof t, "%s", du.wait > 0 ? "TOO EARLY" : "TOO LATE");
    bool last = du.round == DU_ROUNDS - 1 && du.who == DU_PLAYERS - 1;
    sound_play(ms < DU_LATE ? SFX_POP : SFX_ERR);
    du_say(0x2C2C30, t, last ? "See the result" : DU_PLAYERS == 1 ? "Tap to go on" : du.who ? "Now player 1" : "Now player 2");
}

static void du_end(void)
{
    char t[24];
    int a = du.sum[0] / DU_ROUNDS, b = du.sum[1] / DU_ROUNDS;
    if (DU_PLAYERS == 1) snprintf(t, sizeof t, "%d", a);
    else snprintf(t, sizeof t, "%d:%d", a, b);
    sound_play(SFX_WIN);
    game_over(DU_PLAYERS == 1 ? "Your average, ms" : a == b ? "Draw" : a < b ? "Player 1 wins" : "Player 2 wins", t);
}

static void du_tick(float dt)
{
    if (du.step == DU_WAIT && (du.wait -= dt) <= 0) {
        du.step = DU_GO, du.at = lv_tick_get();
        du_say(0x30D158, "TAP!", "");
    } else if (du.step == DU_GO && lv_tick_elaps(du.at) > 2000) du_took(DU_LATE);
}

static void du_touch(int what, int x, int y)
{
    (void)x, (void)y;
    if (what != GAME_DOWN) return;
    if (game_phase() == GAME_READY) game_go(), du_ask(); /* the first tap, or after a pause: this turn again */
    if (du.step == DU_ASK) {
        du.step = DU_WAIT, du.wait = 1.2f + (float)lv_rand(0, 2500) / 1000;
        du_say(0x8A1F1A, "WAIT", "Tap when it is green");
    } else if (du.step == DU_WAIT) du_took(DU_LATE);
    else if (du.step == DU_GO) du_took(LV_MIN((int)lv_tick_elaps(du.at), DU_LATE));
    else if (lv_tick_elaps(du.at) > 600) { /* a late second tap does not skip the result */
        if (++du.who >= DU_PLAYERS) du.who = 0, du.round++;
        if (du.round >= DU_ROUNDS) du_end();
        else du_ask();
    }
}

static game_t du_game = {.at = AT_DUEL, .kind = BEST_MS, .modes = du_modes, .mode_n = 2, .action = true, .period = 20, .tick = du_tick,
                         .fresh = du_fresh, .touch = du_touch};

void g_duel_open(lv_obj_t *scr)
{
    du.disc = th_box(scr, CX - 146, 92, 292, 292, LV_RADIUS_CIRCLE, th->panel);
    du.big = th_text(du.disc, th->title ? th->title : th->body, th->text, "");
    lv_obj_align(du.big, LV_ALIGN_CENTER, 0, -16);
    du.small = th_text(du.disc, th->small, 0xFFFFFF, "");
    lv_obj_align(du.small, LV_ALIGN_CENTER, 0, 36);
    game_open(scr, &du_game);
}

void g_duel_close(void) { game_close(); }

/* ================= yes or no: a bead runs round the ring, the half it stops in is the answer ================= */
#define DW_CY (CX + 18) /* a little low: the exit key is above */
#define DW_R 168
#define DW_YES 0x30D158
#define DW_NO 0xFF453A

static struct {
    lv_obj_t *bead, *word, *hint;
    int angle; /* tenths of a degree from the top */
    bool spinning, yes;
} dw;

static void dw_at(void *o, int32_t v)
{
    (void)o;
    dw.angle = v;
    float a = (float)v * 3.14159265f / 1800.0f;
    lv_obj_set_pos(dw.bead, CX - 15 + (int)(sinf(a) * DW_R), DW_CY - 15 - (int)(cosf(a) * DW_R));
    bool yes = cosf(a) > 0;
    if (yes == dw.yes && lv_label_get_text(dw.word)[0] != '?') return;
    dw.yes = yes;
    lv_label_set_text(dw.word, yes ? "YES" : "NO");
    lv_obj_set_style_text_color(dw.word, lv_color_hex(game_mix(yes ? DW_YES : DW_NO, th->bg, 45)), 0); /* not final yet */
    if (dw.spinning) sound_play(SFX_TICK);
}

static void dw_state(void)
{
    shell_state("decide result=%s angle=%d", dw.spinning ? "none" : dw.yes ? "yes" : "no", dw.angle / 10 % 360);
}

static void dw_done(lv_anim_t *a)
{
    (void)a;
    dw.spinning = false;
    lv_obj_set_style_text_color(dw.word, lv_color_hex(dw.yes ? DW_YES : DW_NO), 0);
    lv_label_set_text(dw.hint, th_label("Tap to ask again"));
    dw_state();
    sound_play(dw.yes ? SFX_WIN : SFX_LOSE);
}

static void dw_spin(lv_event_t *e)
{
    (void)e;
    if (dw.spinning) return;
    dw.spinning = true;
    lv_label_set_text(dw.hint, "");
    int to = dw.angle + 3 * 3600 + (int)lv_rand(0, 3599), off = to % 1800 - 900; /* any place is as likely as another */
    if (abs(off) < 40) to += off < 0 ? -40 : 40;                                /* but not right on the line */
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &dw);
    lv_anim_set_exec_cb(&a, dw_at);
    lv_anim_set_values(&a, dw.angle, to);
    lv_anim_set_duration(&a, 2000);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, dw_done);
    lv_anim_start(&a);
    sound_play(SFX_POP);
    dw_state();
}

void g_decide_open(lv_obj_t *scr)
{
    dw.angle = 0, dw.spinning = false, dw.yes = true;
    for (int i = 0; i < 40; i++) {
        float a = (i + 0.5f) * 9 * 3.14159265f / 180;
        th_box(scr, CX - 5 + (int)(sinf(a) * DW_R), DW_CY - 5 - (int)(cosf(a) * DW_R), 10, 10, th->radius ? LV_RADIUS_CIRCLE : 0,
               game_mix(cosf(a) > 0 ? DW_YES : DW_NO, th->bg, 60));
    }
    dw.bead = th_box(scr, 0, 0, 30, 30, LV_RADIUS_CIRCLE, th->text);
    dw.word = th_text(scr, th->big, th->dim, "?");
    lv_obj_align(dw.word, LV_ALIGN_CENTER, 0, DW_CY - CX - 10);
    dw_at(NULL, 0);
    lv_label_set_text(dw.word, "?");
    lv_obj_set_style_text_color(dw.word, lv_color_hex(th->text), 0);
    dw.hint = th_text(scr, th->small, th->dim, "Think and tap");
    lv_obj_align(dw.hint, LV_ALIGN_CENTER, 0, DW_CY - CX + 46);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, dw_spin, LV_EVENT_PRESSED, NULL);
    game_exit_key(scr);
}

void g_decide_close(void) { lv_anim_delete(&dw, dw_at); }
