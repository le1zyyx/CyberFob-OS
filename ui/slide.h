#pragma once
#include "lvgl.h"
#include <stdint.h>

/* Smooth motion between screens and between faces. The new screen is drawn once, into a picture; then nothing is drawn
   at all: the panel gets its rows straight from the old picture and the new one, a little further every frame. */

/* What the glass shows: b, moved by x or down by y, over a. When b moves along x, a is pushed out by it.
   Both are whole screens in the display's byte order. */
typedef struct { const uint16_t *a, *b; int x, y; } slide_frame_t;
void slide_rows(const slide_frame_t *f, int y, int n, uint16_t *out); /* n rows of the frame, from row y */

/* The platform shows a frame, soon and without waiting; NULL: back to the LVGL frames, and by the return the pictures
   are no longer in use. Without it the screens change at once. */
typedef void (*slide_show_t)(const slide_frame_t *f);
void slide_on_show(slide_show_t show);

/* Loads `to`. Open: it comes up over the old screen. Close: the old one goes down off it. drop_old deletes the old one. */
void slide_screen(lv_obj_t *to, bool open, uint32_t ms, bool drop_old);
void slide_pages(lv_obj_t *tv, lv_obj_t *const *page, int n); /* the pages of a horizontal tileview move the same way */
bool slide_moving(void);
