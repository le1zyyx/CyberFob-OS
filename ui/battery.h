/* The battery percent people see, and when to switch off. The power chip's gauge drifts (it read 82 % on an empty cell
   after a deep discharge), so it is held close to what the voltage says. Pure C, no platform code. */
#pragma once
#include <stdbool.h>

#define BATTERY_EMPTY_MV 3300 /* below this without USB: switch off, a deep discharge harms the cell */

enum { BAT_NORMAL, BAT_CHARGING, BAT_FULL };

/* mv: the cell voltage, 0 if there is no battery; gauge: the chip's own percent, -1 if unknown; dt: s since the last call */
void battery_feed(int mv, int gauge, bool usb, int state, float dt);
int battery_percent(void);     /* 0..100, -1 unknown */
bool battery_empty(void);      /* low for long enough, no USB: switch off now */
int battery_from_mv(int mv);   /* the percent a resting cell has at this voltage */
