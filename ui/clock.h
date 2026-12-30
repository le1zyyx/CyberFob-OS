/* Wall clock arithmetic: Kyiv time and the iPhone's Current Time Service. Pure C, no platform code. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

int kyiv_offset_min(int64_t utc); /* minutes east of UTC at that moment: 120 in winter, 180 in summer */
int64_t clock_from_civil(int year, int mon, int day, int hour, int min, int sec); /* seconds since 1970, no time zone */
/* Current Time (0x2A2B) and Local Time Information (0x2A0F, may be missing: ln 0) to UTC in ms; -1 if it makes no sense */
int64_t clock_from_cts(const uint8_t *ct, int n, const uint8_t *lt, int ln);
