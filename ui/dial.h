/* The look of the clock apps, in the faces' letters: a bezel with ticks and an arc, digits that stand still, round keys. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

LV_FONT_DECLARE(font_apple_20) LV_FONT_DECLARE(font_apple_28) LV_FONT_DECLARE(font_apple_56) LV_FONT_DECLARE(font_apple_96)
LV_FONT_DECLARE(font_face_120) LV_FONT_DECLARE(font_face_144) LV_FONT_DECLARE(font_icons_34)
#define DL_SMALL (&font_apple_20)
#define DL_BODY (&font_apple_28)
#define DL_BIG (&font_apple_56)
#define DL_ICONS (&font_icons_34)

#define DI_PLAY "\xEF\x81\x8B"
#define DI_PAUSE "\xEF\x81\x8C"
#define DI_CLOSE "\xEF\x80\x8D"
#define DI_CHECK "\xEF\x80\x8C"
#define DI_PLUS "\xEF\x81\xA7"
#define DI_BELL "\xEF\x83\xB3"
#define DI_FLAG "\xEF\x80\xA4"
#define DI_RESET "\xEF\x8B\xAA"
#define DI_TRASH "\xEF\x8B\xAD"
#define DI_CLOCK "\xEF\x80\x97"
#define DI_MOON "\xEF\x86\x86"

/* The bezel. turn(): the knob was dragged to these minutes (it goes round and round, an hour a turn); NULL: just an arc. */
lv_obj_t *dl_rim(lv_obj_t *scr, void (*turn)(int minutes, bool done));
void dl_rim_set(lv_obj_t *rim, float deg, uint32_t ink);   /* the arc from 12 o'clock on */
void dl_rim_minutes(lv_obj_t *rim, int minutes);           /* with a knob: where it stands */
void dl_rim_mark(lv_obj_t *rim, float deg);                /* a small mark that stays, < 0: none */

/* A time. The seconds stand in places of their own, so nothing shifts as they run; from '.' on they are small. */
lv_obj_t *dl_digits(lv_obj_t *scr, const lv_font_t *font, int dx, int dy);
void dl_digits_font(lv_obj_t *digits, const lv_font_t *font);
void dl_digits_set(lv_obj_t *digits, const char *text, uint32_t ink);

lv_obj_t *dl_label(lv_obj_t *scr, const lv_font_t *font, uint32_t ink, const char *text, int dx, int dy); /* from the middle */
lv_obj_t *dl_key(lv_obj_t *scr, int dx, int dy, int size, const char *icon, bool main, lv_event_cb_t cb);
void dl_key_set(lv_obj_t *key, const char *icon, bool main);
lv_obj_t *dl_pill(lv_obj_t *scr, int dy, int w, const char *icon, const char *text, bool main, lv_event_cb_t cb);
lv_obj_t *dl_switch(lv_obj_t *parent, bool on, lv_event_cb_t cb, void *user);
void dl_switch_set(lv_obj_t *sw, bool on);
uint32_t dl_soft(void); /* the fill of a key that is not the main one */
