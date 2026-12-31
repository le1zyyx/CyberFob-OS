#include "paint.h"
#include <math.h>
#include <string.h>

#define S PT_SIZE
#define MID (S / 2.0f)
#define RAD (3.14159265f / 180)
static uint8_t *px; /* r, g, b */
int pt_starve;

static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

bool pt_begin(uint32_t bg)
{
    if (pt_starve > 0) { pt_starve--; return false; }
    if (!px) px = lv_malloc(S * S * 3);
    if (!px) return false;
    for (uint8_t *p = px, *end = px + S * S * 3; p < end; p += 3) p[0] = (uint8_t)(bg >> 16), p[1] = (uint8_t)(bg >> 8), p[2] = (uint8_t)bg;
    return true;
}

void pt_end(lv_draw_buf_t *out) /* to 16 bits; an ordered pattern hides the steps of dark gradients */
{
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    bool swapped = out->header.cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    const uint8_t *p = px;
    for (int y = 0; y < S; y++) {
        uint16_t *o = (uint16_t *)(out->data + (size_t)y * out->header.stride);
        for (int x = 0; x < S; x++, p += 3) {
            int d = bayer[y & 3][x & 3], r = (p[0] * 31 * 16 / 255 + d) >> 4, g = (p[1] * 63 * 16 / 255 + d) >> 4, b = (p[2] * 31 * 16 / 255 + d) >> 4;
            uint16_t c = (uint16_t)(r << 11 | g << 5 | b);
            o[x] = swapped ? (uint16_t)(c << 8 | c >> 8) : c;
        }
    }
    lv_free(px), px = NULL;
}

void pt_mix(int x, int y, uint32_t ink, float a)
{
    if (a <= 0 || x < 0 || y < 0 || x >= S || y >= S) return;
    int k = a >= 1 ? 256 : (int)(a * 256);
    uint8_t *p = px + (y * S + x) * 3;
    p[0] = (uint8_t)(p[0] + (((int)(ink >> 16 & 255) - p[0]) * k >> 8));
    p[1] = (uint8_t)(p[1] + (((int)(ink >> 8 & 255) - p[1]) * k >> 8));
    p[2] = (uint8_t)(p[2] + (((int)(ink & 255) - p[2]) * k >> 8));
}

void pt_line(float x0, float y0, float x1, float y1, float width, bool round, uint32_t ink, float a)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), m = width / 2 + 1.5f;
    if (len < .01f) return;
    dx /= len, dy /= len;
    for (int y = (int)(fminf(y0, y1) - m); y <= (int)(fmaxf(y0, y1) + m); y++)
        for (int x = (int)(fminf(x0, x1) - m); x <= (int)(fmaxf(x0, x1) + m); x++) {
            float px_ = x + .5f - x0, py = y + .5f - y0, along = px_ * dx + py * dy, off = fabsf(py * dx - px_ * dy);
            float past = along < 0 ? -along : along > len ? along - len : 0;
            float c = round ? clamp01(width / 2 - sqrtf(off * off + past * past) + .5f)
                            : clamp01(width / 2 - off + .5f) * clamp01(fminf(along, len - along) + .5f);
            pt_mix(x, y, ink, c * a);
        }
}

void pt_ray(float deg, float r0, float r1, float width, bool round, uint32_t ink, float a)
{
    float s = sinf(deg * RAD), c = -cosf(deg * RAD);
    pt_line(MID + s * r0, MID + c * r0, MID + s * r1, MID + c * r1, width, round, ink, a);
}

void pt_disc(float cx, float cy, float r, float soft, uint32_t ink, float a)
{
    float m = r + soft / 2 + 1;
    for (int y = (int)(cy - m); y <= (int)(cy + m); y++)
        for (int x = (int)(cx - m); x <= (int)(cx + m); x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy, c = clamp01((r - sqrtf(dx * dx + dy * dy)) / soft + .5f);
            pt_mix(x, y, ink, (soft > 2 ? c * c * (3 - 2 * c) : c) * a);
        }
}

void pt_ring(float r, float width, uint32_t ink, float a)
{
    float in = r - width / 2 - 1, out = r + width / 2 + 1;
    for (int y = 0; y < S; y++) {
        float dy = y + .5f - MID;
        for (int x = 0; x < S; x++) {
            float dx = x + .5f - MID, d = dx * dx + dy * dy;
            if (d < in * in || d > out * out) continue;
            pt_mix(x, y, ink, clamp01(width / 2 - fabsf(sqrtf(d) - r) + .5f) * a);
        }
    }
}

static uint32_t next_letter(const char **t) /* UTF-8, up to three bytes: enough for the icons */
{
    const uint8_t *s = (const uint8_t *)*t;
    int n = s[0] < 0x80 || !s[1] ? 1 : s[0] < 0xE0 || !s[2] ? 2 : 3;
    *t += n;
    return n == 1 ? s[0] : n == 2 ? (s[0] & 31u) << 6 | (s[1] & 63u) : (s[0] & 15u) << 12 | (s[1] & 63u) << 6 | (s[2] & 63u);
}

int pt_text_width(const lv_font_t *font, const char *text)
{
    int w = 0;
    while (*text) w += lv_font_get_glyph_width(font, next_letter(&text), 0);
    return w;
}

/* the middle of the line's capitals is at cx, cy, and all of it turned round this point */
void pt_text(const lv_font_t *font, const char *text, float cx, float cy, float deg, uint32_t top, uint32_t bottom, float a)
{
    lv_font_glyph_dsc_t g;
    float s = sinf(deg * RAD), c = cosf(deg * RAD), left = -pt_text_width(font, text) / 2.0f, high = 0;
    for (const char *t = text; *t;)
        if (lv_font_get_glyph_dsc(font, &g, next_letter(&t), 0)) high = fmaxf(high, (float)(g.box_h + g.ofs_y));
    while (*text) {
        if (!lv_font_get_glyph_dsc(font, &g, next_letter(&text), 0)) continue;
        float x0 = left + g.ofs_x, y0 = high / 2 - g.ofs_y - g.box_h; /* its box, from the middle, before the turn */
        left += g.adv_w;
        lv_draw_buf_t *b = g.box_w ? lv_draw_buf_create(g.box_w, g.box_h, LV_COLOR_FORMAT_A8, 0) : NULL;
        const lv_draw_buf_t *m = b ? lv_font_get_glyph_bitmap(&g, b) : NULL;
        if (m) {
            float mx = x0 + g.box_w / 2.0f, my = y0 + g.box_h / 2.0f, X = cx + mx * c - my * s, Y = cy + mx * s + my * c;
            float hw = (fabsf(c) * g.box_w + fabsf(s) * g.box_h) / 2 + 1, hh = (fabsf(s) * g.box_w + fabsf(c) * g.box_h) / 2 + 1;
            for (int y = (int)(Y - hh); y <= (int)(Y + hh); y++)
                for (int x = (int)(X - hw); x <= (int)(X + hw); x++) {
                    float dx = x + .5f - cx, dy = y + .5f - cy, u = dx * c + dy * s - x0 - .5f, v = -dx * s + dy * c - y0 - .5f;
                    int iu = (int)floorf(u), iv = (int)floorf(v);
                    if (iu < -1 || iv < -1 || iu >= g.box_w || iv >= g.box_h) continue;
                    float fu = u - iu, fv = v - iv, sum = 0;
                    for (int k = 0; k < 4; k++) {
                        int gx = iu + (k & 1), gy = iv + (k >> 1);
                        if (gx < 0 || gy < 0 || gx >= g.box_w || gy >= g.box_h) continue;
                        sum += m->data[(uint32_t)gy * m->header.stride + (uint32_t)gx] * (k & 1 ? fu : 1 - fu) * (k >> 1 ? fv : 1 - fv);
                    }
                    if (sum < 1) continue;
                    uint32_t ink = top;
                    if (top != bottom) {
                        float t = clamp01((v + y0 + high / 2) / high);
                        ink = lv_color_to_u32(lv_color_mix(lv_color_hex(bottom), lv_color_hex(top), (lv_opa_t)(t * 255)));
                    }
                    pt_mix(x, y, ink, sum / 255 * a);
                }
        }
        if (b) lv_draw_buf_destroy(b);
    }
}

/* ---------- hands over a finished picture ---------- */

static void over(pt_over_t *o, int x, int y, uint32_t ink, float a)
{
    if (a <= .01f || x < 0 || y < 0 || x >= S || y >= S || o->n >= PT_UNDO) return;
    uint32_t at = (uint32_t)y * (o->on->header.stride / 2) + (uint32_t)x;
    uint16_t *p = (uint16_t *)o->on->data + at, c = *p;
    o->at[o->n] = at, o->was[o->n++] = c;
    bool swapped = o->on->header.cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    if (swapped) c = (uint16_t)(c << 8 | c >> 8);
    int k = a >= 1 ? 256 : (int)(a * 256), r = c >> 11, g = c >> 5 & 63, b = c & 31;
    r += (((int)(ink >> 19 & 31) - r) * k + 128) >> 8, g += (((int)(ink >> 10 & 63) - g) * k + 128) >> 8, b += (((int)(ink >> 3 & 31) - b) * k + 128) >> 8;
    c = (uint16_t)(r << 11 | g << 5 | b);
    *p = swapped ? (uint16_t)(c << 8 | c >> 8) : c;
}

void pt_undo(pt_over_t *o, int keep)
{
    while (o->n > keep) o->n--, ((uint16_t *)o->on->data)[o->at[o->n]] = o->was[o->n];
}

void pt_hand(pt_over_t *o, const pt_hand_t *h, float deg, float dx, float dy, float soft, float a)
{
    float s = sinf(deg * RAD), c = cosf(deg * RAD), ox = MID + dx, oy = MID + dy, wide = 0;
    float r0 = h->knot[0].r, r1 = h->knot[h->n - 1].r;
    for (int i = 0; i < h->n; i++) wide = fmaxf(wide, h->knot[i].half);
    wide += soft;
    for (int y = 0; y < S; y++) { /* on each row only the part near the hand: across = u, along = v */
        float Y = y + .5f - oy, lo = -S, hi = S;
        if (fabsf(c) > .001f) {
            float p = (-wide - Y * s) / c, q = (wide - Y * s) / c;
            lo = fmaxf(lo, fminf(p, q)), hi = fminf(hi, fmaxf(p, q));
        } else if (fabsf(Y * s) > wide) continue;
        if (fabsf(s) > .001f) {
            float p = (r0 - soft + Y * c) / s, q = (r1 + soft + Y * c) / s;
            lo = fmaxf(lo, fminf(p, q)), hi = fminf(hi, fmaxf(p, q));
        } else if (-Y * c < r0 - soft || -Y * c > r1 + soft) continue;
        for (int x = (int)floorf(ox + lo); x <= (int)ceilf(ox + hi) && lo <= hi; x++) {
            float X = x + .5f - ox, u = X * c + Y * s, v = X * s - Y * c, half = 0;
            for (int i = 1; i < h->n; i++)
                if (v <= h->knot[i].r || i == h->n - 1) {
                    const pt_knot_t *p = &h->knot[i - 1], *q = &h->knot[i];
                    half = p->half + (q->half - p->half) * clamp01((v - p->r) / (q->r - p->r));
                    break;
                }
            float in = clamp01((half - fabsf(u)) / soft + .5f) * clamp01((v - r0) / soft + .5f) * clamp01((r1 - v) / soft + .5f);
            if (in <= 0) continue;
            float t = clamp01(u + .5f); /* the ridge in the middle */
            over(o, x, y, t <= 0 ? h->left : t >= 1 ? h->right : lv_color_to_u32(lv_color_mix(lv_color_hex(h->right), lv_color_hex(h->left), (lv_opa_t)(t * 255))), in * a);
        }
    }
}

void pt_spot(pt_over_t *o, float cx, float cy, float r, uint32_t ink, float a)
{
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy;
            over(o, x, y, ink, clamp01(r - sqrtf(dx * dx + dy * dy) + .5f) * a);
        }
}
