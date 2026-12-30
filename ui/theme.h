/* Visual themes for the menu, the apps and the watchfaces. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

/* The numbers are saved in flash. 1 and 6 looked like Ultra and Silence and have become them. */
enum { TH_SILENCE, TH_WAS_INSTRUMENT, TH_APPLE, TH_DIAG, TH_ULTRA, TH_TITAN, TH_WAS_NOTHING, TH_MATRIX, TH_COUNT };
enum { ICONS_OUTLINE, ICONS_GLASS, ICONS_BLOCKS };      /* how app icons are drawn */
enum { CLOCK_DOTS, CLOCK_DIAL, CLOCK_BIG, CLOCK_BLOCKS }; /* the clock app's face */
enum { METER_DOTS, METER_SEGMENTS, METER_BAR, METER_BLOCKS };

typedef struct {
    const char *name;
    uint32_t bg, text, dim, faint, panel, accent, good, grid; /* grid: dot pattern colour, 0 = none */
    uint32_t mute, off;                       /* terminal only: third ink, an unlit cell */
    const lv_font_t *small, *body, *digits, *big, *title; /* no small letters in the last three. digits: 0-9 % . : - and degrees;
                                                               big: capitals, digits, signs; title: capitals, may be NULL */
    const lv_font_t *tiny, *tiny_bold, *button; /* terminal only: 16 px data rows and headers, 20 px semibold buttons */
    bool caps;   /* labels in capitals */
    int radius;  /* buttons and cards; LV_RADIUS_CIRCLE for pills */
    int icons, clock, meter, menu; /* menu: MENU_* from shell.h */
    bool hidden;                   /* a number that is now another theme: theme_select() gives that one */
} theme_t;

extern const theme_t themes[TH_COUNT];
extern const theme_t *th; /* the current one */
void theme_select(int i);
int theme_index(void);
uint32_t th_mute(void);
uint32_t th_off(void);

/* helpers the apps share */
const char *th_label(const char *text);              /* upper-cased when the theme writes in capitals */
lv_obj_t *th_text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);
lv_obj_t *th_button(lv_obj_t *parent, const char *text, bool primary, lv_event_cb_t cb);
void th_press(lv_obj_t *o, uint32_t fill); /* lights up under the finger; fill: its usual colour */
void th_fit(lv_obj_t *label, int width);              /* the largest font its text fits in; digits and capitals only */
void th_screen(lv_obj_t *scr);                        /* background colour and the dot grid */

/* ---------- the controls (controls.c); every target is at least 48 px ---------- */
uint32_t th_on_accent(void);                          /* the ink on an accent fill */
void th_fill(lv_obj_t *o, uint32_t fill, uint32_t ink); /* recolours a key or a chip */
lv_obj_t *th_key(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font, const char *text, uint32_t fill, uint32_t ink,
                 lv_event_cb_t cb, void *user);
lv_obj_t *th_chip(lv_obj_t *parent, int x, int y, int w, int h, const char *text, bool on, lv_event_cb_t cb, void *user); /* on or off */
void th_chip_set(lv_obj_t *chip, bool on);
lv_obj_t *th_title(lv_obj_t *parent, const char *text);  /* the small line at the top */
lv_obj_t *th_list(lv_obj_t *scr, const char *title);  /* scrolls; add th_row()s */
lv_obj_t *th_row(lv_obj_t *list, const char *name, const char *value, lv_event_cb_t cb, void *user);
/* 362x84: text() writes its line; cb gets every step, and done once when the finger leaves */
lv_obj_t *th_slider(lv_obj_t *parent, int y, int min, int max, int step, int v, void (*text)(char *out, size_t n, int v),
                    void (*cb)(int v, bool done));
/* 156 px high, 0..count-1; cb gets every number, and done once it rests */
lv_obj_t *th_wheel(lv_obj_t *parent, int x, int y, int w, int count, int v, void (*cb)(lv_obj_t *wheel, int v, bool done));
void th_wheel_set(lv_obj_t *wheel, int v);

/* ---------- "Diagnostics": the terminal look, built from cells on an 11 px pitch (see the design canvas) ---------- */
#define TH_TERMINAL (th == &themes[TH_DIAG])
#define TH_UP "\xE2\x96\xB2" /* triangles for the hardware button hints, in the terminal fonts only */
#define TH_DOWN "\xE2\x96\xBC"
#define TH_LEFT "\xE2\x97\x80"
#define TH_RIGHT "\xE2\x96\xB6"

#define TH_NONE 0xFF000000u /* a cell colour that draws nothing */
typedef struct { int16_t x, y; uint8_t w, h; uint32_t color; } th_cell_t;
lv_obj_t *th_cells(lv_obj_t *parent, th_cell_t *cells, int n); /* one object draws them all; the array outlives it */
void th_cell_set(lv_obj_t *o, th_cell_t *c, uint32_t color);   /* recolour one, redraw just it */
lv_obj_t *th_cursor(lv_obj_t *parent, int w, int h, uint32_t color); /* a blinking block, 500/500 ms */
lv_obj_t *th_header(lv_obj_t *scr, const char *text, int y);       /* "FOB-01 // ..." with the cursor and a rule; returns the label */
lv_obj_t *th_footer(lv_obj_t *scr, const char *text, int y);       /* the button hints */
void th_leader(lv_obj_t *label, const char *key, const char *val, int width); /* KEY ...... value, monospace */
void th_wipe(lv_obj_t *scr, uint32_t bg);                            /* load a screen with a top-down scan, 220 ms */
lv_obj_t *th_box(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color); /* a plain filled rectangle */
extern const char *const th_glyph[10][7];                     /* 5x7 digits, rows of '1' */
int th_blocks(th_cell_t *c, int x0, int y0, const char *shape, int pitch, int size); /* cells for "00:00"-like digits */
void th_blocks_show(lv_obj_t *o, th_cell_t *c, const char *s, uint32_t on);
void th_blocks_hide(lv_obj_t *o, th_cell_t *c, int n);
void th_ring(th_cell_t *c, int n, float r, int size);         /* n cells round the centre, clockwise from 12 */
int th_pattern(th_cell_t *c, const char *const *rows, int nrows, int x0, int y0, int pitch, int size, uint32_t color);
lv_obj_t *th_text_at(lv_obj_t *scr, const lv_font_t *font, uint32_t color, const char *text, int x, int y); /* x < 0: centred */
lv_obj_t *th_button_at(lv_obj_t *scr, int x, int y, int w, const char *text, bool primary, lv_event_cb_t cb); /* 44 px high */
lv_obj_t *th_plate(lv_obj_t *scr, int x, int y, int w, int h, const lv_font_t *font, const char *text, bool left, lv_obj_t **label);
