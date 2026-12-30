/* The rules of the board games and the watch's moves, without any screen. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* 2048: dir 0 left, 1 right, 2 up, 3 down. to[i]: where the tile of i goes; grew[k]: two met in k. Points, or -1: nothing moved */
int r48_move(uint16_t v[16], int dir, int8_t to[16], bool grew[16]);
bool r48_stuck(const uint16_t v[16]);

/* Blocks: an 8x8 board; a shape is bits in a 4x4 square, bit y * 4 + x */
#define BLK_N 8
typedef struct { uint8_t w, h; uint16_t bits; } blk_shape_t;
extern const blk_shape_t blk_shapes[];
extern const int blk_shape_n;
bool blk_fits(const uint8_t b[BLK_N * BLK_N], int shape, int x, int y);
bool blk_fits_any(const uint8_t b[BLK_N * BLK_N], int shape);
int blk_lines(const uint8_t b[BLK_N * BLK_N], bool full[BLK_N * BLK_N]); /* full rows and columns, and their cells */

/* Tic-tac-toe: three = only the last three marks of each stay */
typedef struct { uint8_t b[9]; int8_t q[2][3]; uint8_t n[2]; } xo_t; /* b: 0, 1 (X), 2 (O); q: the last three, oldest first */
void xo_place(xo_t *s, bool three, int p, int c);
int xo_line(const xo_t *s, int p);  /* the winning line, or -1 */
extern const uint8_t xo_lines[8][3];
bool xo_full(const xo_t *s);
int xo_pick(const xo_t *s, bool three, uint32_t rnd); /* the best cell for O */

/* Four in a row, 7 columns of 6; b: 0, 1, 2, row by row from the top */
#define C4_COLS 7
#define C4_ROWS 6
int c4_row(const uint8_t *b, int col);                 /* where a disc lands, -1: the column is full */
bool c4_won(const uint8_t *b, int cell, uint8_t win[C4_COLS * C4_ROWS]); /* by the disc in this cell; marks the line */
int c4_pick(const uint8_t *b, int who, int depth, uint32_t rnd);
