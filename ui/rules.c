#include "rules.h"
#include <string.h>

/* ---------- 2048 ---------- */

static int at48(int dir, int line, int i)
{
    return dir == 0 ? line * 4 + i : dir == 1 ? line * 4 + 3 - i : dir == 2 ? i * 4 + line : (3 - i) * 4 + line;
}

int r48_move(uint16_t v[16], int dir, int8_t to[16], bool grew[16])
{
    uint16_t out[16] = {0};
    int points = 0;
    bool moved = false;
    memset(grew, 0, 16 * sizeof *grew);
    for (int line = 0; line < 4; line++) {
        int n = 0;
        for (int i = 0; i < 4; i++) {
            int from = at48(dir, line, i);
            to[from] = (int8_t)from;
            if (!v[from]) continue;
            int last = n ? at48(dir, line, n - 1) : -1;
            if (n && out[last] == v[from] && !grew[last]) { /* a tile grows once a move */
                out[last] = (uint16_t)(v[from] * 2), grew[last] = true, points += v[from] * 2;
                to[from] = (int8_t)last;
            } else {
                to[from] = (int8_t)at48(dir, line, n++);
                out[to[from]] = v[from];
            }
            moved |= to[from] != from;
        }
    }
    memcpy(v, out, sizeof out);
    return moved ? points : -1;
}

bool r48_stuck(const uint16_t v[16])
{
    for (int i = 0; i < 16; i++)
        if (!v[i] || (i % 4 < 3 && v[i] == v[i + 1]) || (i / 4 < 3 && v[i] == v[i + 4])) return false;
    return true;
}

/* ---------- blocks ---------- */

const blk_shape_t blk_shapes[] = {
    {1, 1, 0x1}, {2, 1, 0x3}, {1, 2, 0x11}, {3, 1, 0x7}, {1, 3, 0x111}, {4, 1, 0xF}, {1, 4, 0x1111},
    {2, 2, 0x33}, {3, 2, 0x77}, {2, 3, 0x333}, {3, 3, 0x777},
    {2, 2, 0x13}, {2, 2, 0x23}, {2, 2, 0x31}, {2, 2, 0x32},                   /* small corners */
    {3, 2, 0x17}, {3, 2, 0x47}, {3, 2, 0x71}, {3, 2, 0x74},                   /* L, lying */
    {2, 3, 0x113}, {2, 3, 0x223}, {2, 3, 0x311}, {2, 3, 0x322},               /* L, standing */
    {3, 2, 0x27}, {3, 2, 0x72}, {2, 3, 0x131}, {2, 3, 0x232},                 /* T */
    {3, 2, 0x36}, {3, 2, 0x63}, {2, 3, 0x132}, {2, 3, 0x231},                 /* S and Z */
};
const int blk_shape_n = sizeof blk_shapes / sizeof blk_shapes[0];

bool blk_fits(const uint8_t b[BLK_N * BLK_N], int shape, int x, int y)
{
    const blk_shape_t *s = &blk_shapes[shape];
    if (x < 0 || y < 0 || x + s->w > BLK_N || y + s->h > BLK_N) return false;
    for (int k = 0; k < 16; k++)
        if (s->bits >> k & 1 && b[(y + k / 4) * BLK_N + x + k % 4]) return false;
    return true;
}

bool blk_fits_any(const uint8_t b[BLK_N * BLK_N], int shape)
{
    for (int i = 0; i < BLK_N * BLK_N; i++)
        if (blk_fits(b, shape, i % BLK_N, i / BLK_N)) return true;
    return false;
}

int blk_lines(const uint8_t b[BLK_N * BLK_N], bool full[BLK_N * BLK_N])
{
    int n = 0;
    memset(full, 0, BLK_N * BLK_N * sizeof *full);
    for (int k = 0; k < 2 * BLK_N; k++) { /* rows, then columns */
        int first = k < BLK_N ? k * BLK_N : k - BLK_N, step = k < BLK_N ? 1 : BLK_N, have = 0;
        for (int i = 0; i < BLK_N; i++) have += b[first + i * step] != 0;
        if (have < BLK_N) continue;
        for (int i = 0; i < BLK_N; i++) full[first + i * step] = true;
        n++;
    }
    return n;
}

/* ---------- tic-tac-toe ---------- */

const uint8_t xo_lines[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};

void xo_place(xo_t *s, bool three, int p, int c)
{
    if (s->b[c]) return;
    if (s->n[p] == 3) { /* the oldest leaves the list, and with three marks the board too */
        if (three) s->b[s->q[p][0]] = 0;
        s->q[p][0] = s->q[p][1], s->q[p][1] = s->q[p][2], s->n[p] = 2;
    }
    s->b[c] = (uint8_t)(p + 1), s->q[p][s->n[p]++] = (int8_t)c;
}

int xo_line(const xo_t *s, int p)
{
    for (int i = 0; i < 8; i++)
        if (s->b[xo_lines[i][0]] == p + 1 && s->b[xo_lines[i][1]] == p + 1 && s->b[xo_lines[i][2]] == p + 1) return i;
    return -1;
}

bool xo_full(const xo_t *s)
{
    for (int c = 0; c < 9; c++)
        if (!s->b[c]) return false;
    return true;
}

static int xo_search(const xo_t *s, bool three, int p, int depth) /* what O can force: > 0 a win, 0 a draw or unknown */
{
    int best = p ? -100 : 100;
    if (xo_full(s)) return 0;
    for (int c = 0; c < 9; c++) {
        if (s->b[c]) continue;
        xo_t t = *s;
        xo_place(&t, three, p, c);
        int v = xo_line(&t, p) >= 0 ? (p ? 50 + depth : -50 - depth) : depth ? xo_search(&t, three, !p, depth - 1) : 0;
        if (p ? v > best : v < best) best = v;
    }
    return best;
}

int xo_pick(const xo_t *s, bool three, uint32_t rnd)
{
    int best = -1000, pick = -1;
    for (int i = 0; i < 9; i++) {
        int c = (int)((i + rnd) % 9); /* equal moves: not always the same one */
        if (s->b[c]) continue;
        xo_t t = *s;
        xo_place(&t, three, 1, c);
        int v = xo_line(&t, 1) >= 0 ? 100 : xo_search(&t, three, 0, 4);
        if (v > best) best = v, pick = c;
    }
    return pick;
}

/* ---------- four in a row: a column is 7 bits, the lowest cell first, the 7th always empty ---------- */

int c4_row(const uint8_t *b, int col)
{
    int y = C4_ROWS - 1;
    while (y >= 0 && b[y * C4_COLS + col]) y--;
    return y;
}

bool c4_won(const uint8_t *b, int cell, uint8_t win[C4_COLS * C4_ROWS])
{
    static const int8_t dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    int x0 = cell % C4_COLS, y0 = cell / C4_COLS, who = b[cell];
    bool won = false;
    if (win) memset(win, 0, C4_COLS * C4_ROWS);
    for (int d = 0; d < 4; d++) {
        int n = 0, line[2 * C4_COLS];
        for (int k = -3; k <= 3; k++) {
            int x = x0 + dirs[d][0] * k, y = y0 + dirs[d][1] * k;
            bool mine = x >= 0 && y >= 0 && x < C4_COLS && y < C4_ROWS && b[y * C4_COLS + x] == who;
            if (mine) line[n++] = y * C4_COLS + x;
            if ((!mine || k == 3) && n >= 4) {
                won = true;
                for (int i = 0; win && i < n; i++) win[line[i]] = 1;
            }
            if (!mine) n = 0;
        }
    }
    return won;
}

static bool c4_four(uint64_t p)
{
    static const int steps[4] = {1, 7, 6, 8};
    for (int i = 0; i < 4; i++) {
        uint64_t m = p & p >> steps[i];
        if (m & m >> 2 * steps[i]) return true;
    }
    return false;
}

static const int8_t c4_order[C4_COLS] = {3, 2, 4, 1, 5, 0, 6};

static int c4_search(uint64_t me, uint64_t other, int depth, int low, int high) /* for the one to move: > 0 wins */
{
    uint64_t all = me | other;
    bool room = false;
    for (int i = 0; i < C4_COLS; i++) {
        int c = c4_order[i];
        if (all >> (c * 7 + 5) & 1) continue;
        room = true;
        uint64_t cell = (all + (1ull << c * 7)) & 0x3Full << c * 7;
        cell &= ~all;
        if (c4_four(me | cell)) return 50 + depth;
        if (!depth) continue;
        int v = -c4_search(other, me | cell, depth - 1, -high, -low);
        if (v > low) low = v;
        if (low >= high) return low;
    }
    return room && depth ? low : 0;
}

int c4_pick(const uint8_t *b, int who, int depth, uint32_t rnd)
{
    uint64_t me = 0, other = 0;
    for (int i = 0; i < C4_COLS * C4_ROWS; i++) {
        uint64_t bit = 1ull << (i % C4_COLS * 7 + C4_ROWS - 1 - i / C4_COLS);
        if (b[i] == who) me |= bit;
        else if (b[i]) other |= bit;
    }
    int best = -1000, pick = -1;
    for (int i = 0; i < C4_COLS; i++) {
        int c = c4_order[i];
        uint64_t all = me | other;
        if (all >> (c * 7 + 5) & 1) continue;
        uint64_t cell = (all + (1ull << c * 7)) & 0x3Full << c * 7 & ~all;
        int v = c4_four(me | cell) ? 100 : -c4_search(other, me | cell, depth, -100, 100);
        v = v * 8 - i / 2 + (int)(rnd >> i & 1) * 2; /* equal ones: rather the middle, not always the same */
        if (v > best) best = v, pick = c;
    }
    return pick;
}
