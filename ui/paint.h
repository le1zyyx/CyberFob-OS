/* Still pictures for the watchfaces: soft shapes painted once in full colour, then kept in the display's own format.
   On top of such a picture move the hands: only the pixels under them are put back and drawn again. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

#define PT_SIZE 466

/* pt_begin, any of the shapes, pt_end. Angles in degrees, clockwise from 12. a: 0..1 */
extern int pt_starve; /* for tests: this many times there is no memory */
bool pt_begin(uint32_t bg); /* false: no memory */
void pt_end(lv_draw_buf_t *out);
void pt_mix(int x, int y, uint32_t ink, float a);
void pt_line(float x0, float y0, float x1, float y1, float width, bool round, uint32_t ink, float a);
void pt_ray(float deg, float r0, float r1, float width, bool round, uint32_t ink, float a); /* from the middle of the screen */
void pt_disc(float cx, float cy, float r, float soft, uint32_t ink, float a);                /* soft: width of the edge, 1 for a sharp one */
void pt_ring(float r, float width, uint32_t ink, float a);
void pt_text(const lv_font_t *font, const char *text, float cx, float cy, float deg, uint32_t top, uint32_t bottom, float a);
int pt_text_width(const lv_font_t *font, const char *text);

/* a hand: its half width at some distances from the middle; between them it is straight */
typedef struct { float r, half; } pt_knot_t;
typedef struct { const pt_knot_t *knot; int n; uint32_t left, right; } pt_hand_t; /* two sides: it catches the light */

#define PT_UNDO 16000
typedef struct { lv_draw_buf_t *on; uint32_t *at; uint16_t *was; int n; } pt_over_t;
void pt_undo(pt_over_t *o, int keep); /* puts the pixels back, down to that mark */
void pt_hand(pt_over_t *o, const pt_hand_t *h, float deg, float dx, float dy, float soft, float a);
void pt_spot(pt_over_t *o, float cx, float cy, float r, uint32_t ink, float a);
