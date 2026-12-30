/* The frame around every game: the header with the score and the best one, pause, restart, the way out and the end.
   A game makes its widgets, then calls game_open(); the frame asks it to start over, ticks it and passes touches on. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

enum { GAME_DOWN, GAME_MOVE, GAME_UP, GAME_HOLD }; /* touches */
enum { GAME_READY, GAME_PLAY, GAME_PAUSED, GAME_OVER };
enum { BEST_HIGH, BEST_TIME, BEST_MS, BEST_WINS }; /* what the best is: the most points, the least seconds or ms, games won */

/* The places of the bests in flash, one per mode: never move them. */
enum { AT_2048, AT_MINES, AT_BLOCKS, AT_SNAKE, AT_SIMON = 7, AT_ORBIT, AT_PONG, AT_XO = 12, AT_C4 = 16, AT_DUEL = 18, GAMES_BEST = 24 };
typedef struct { int32_t best[GAMES_BEST]; uint8_t mode[GAMES_BEST]; } games_keep_t;
void games_keep(games_keep_t *k);
void games_restore(const games_keep_t *k);

typedef struct {
    int at, kind;               /* AT_*, BEST_* */
    const char *const *modes;   /* chosen before the first move */
    int mode_n;
    const char *hint;           /* shown until the first move */
    int hint_y;
    bool action;                /* it moves by itself: going on after a pause waits for a finger */
    bool keeps;                 /* an unfinished game is there again when it is opened */
    bool open_end;              /* the end leaves the board in sight, with a key under it */
    int period;                 /* ms between ticks, 0: none */
    void (*tick)(float dt);
    void (*fresh)(void);        /* start over and draw */
    void (*draw)(void);         /* draw all of it again (keeps) */
    void (*touch)(int what, int x, int y);
    bool live;                  /* the frame's: a game has begun and has not ended */
} game_t;

#define GAME_FOOT_Y 393         /* keys under a board: 48 px high */

void game_open(lv_obj_t *scr, game_t *g);
void game_close(void);
bool game_button(int id);       /* top: pause and go on; bottom: out */
lv_obj_t *game_exit_key(lv_obj_t *scr); /* for the toys that have no frame */
int game_mode(void);
int game_phase(void);
void game_go(void);             /* the first move is made */
void game_period(int ms);
void game_score(int v);
void game_head(const char *text, const char *sub); /* in place of the score; sub NULL: the best */
void game_record(int v);        /* a result to compare with the best; BEST_WINS: one more won */
void game_over(const char *title, const char *big); /* big: capitals and digits, NULL: the score */
void game_stop(const char *title); /* the pause card with another title */
void game_state(const char *fmt, ...); /* shell_state() plus what the frame knows */
uint32_t game_mix(uint32_t a, uint32_t b, int percent); /* that much of a over b */

/* ---------- a small canvas: its pixels written straight ---------- */
typedef struct {
    lv_obj_t *obj;
    lv_draw_buf_t *buf;
    uint16_t *px;
    int w, h, stride;
} cvs_t;
bool cvs_make(cvs_t *c, lv_obj_t *parent, int x, int y, int w, int h, uint32_t rim); /* with a thin rim around */
void cvs_free(cvs_t *c);
void cvs_rect(cvs_t *c, int x, int y, int w, int h, uint32_t col);
void cvs_disc(cvs_t *c, int cx, int cy, int r, uint32_t col);
void cvs_clear(cvs_t *c, uint32_t col);
void cvs_show(cvs_t *c, int x, int y, int w, int h); /* only this part is sent to the panel */
