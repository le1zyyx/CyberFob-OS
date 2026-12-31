/* The sun over Kyiv, computed on the watch: no network needed. Pure C, no platform code. */
#pragma once
#include <stdint.h>

float sun_height(int64_t utc); /* degrees over the horizon, negative at night */
/* Sunrise and sunset of the Kyiv day that has this moment in it: UTC seconds, right to a minute or two. */
void sun_day(int64_t utc, int64_t *rise, int64_t *set);
