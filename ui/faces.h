/* The painted watchfaces: California, Activity Rings, Typograph, Modular, Solar. watch.c shows them and tells them the news. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <time.h>

enum { FX_CALIFORNIA, FX_RINGS, FX_TYPOGRAPH, FX_MODULAR, FX_SOLAR, FX_COUNT };

typedef struct {
    struct tm tm;
    int64_t utc;
    bool sure, plugged;                   /* sure: the time is right */
    int bat;                              /* percent, -1: not known */
    uint32_t bat_ink;
    int steps, goal, active;              /* active: minutes of walking */
    int alarm_in, alarm_h, alarm_m;       /* alarm_in: minutes, -1: none */
    char date[40], charge[24];
} fx_news_t;

const char *fx_name(int i);
void fx_build(int i, lv_obj_t *page);
void fx_news(const fx_news_t *n);         /* once a minute, and when something else changes */
void fx_second(int sec);
void fx_tick(int i, bool calm);           /* that face is on the glass, 30 times a second; below 0 or above: none of these.
                                             calm: no swipe lately, so the ones beside it may be painted for the next */
void fx_drop(void);                       /* its objects are gone: free the pictures */
void fx_aside(bool on);                   /* on: a second set for a small picture; off: drop it, back to the live one */

float watch_seconds(void);                /* 0..60, smooth */
void fx_dirty_ray(lv_obj_t *o, float deg, float r0, float r1, int width); /* redraw only the boxes along a ray */
void fx_short(char *out, size_t n, int v); /* 842, 6.4k, 12k */
