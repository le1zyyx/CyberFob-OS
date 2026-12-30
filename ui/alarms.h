/* When an alarm rings. Pure C, in local minutes since 1970: covered by sim/logic_test.c. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALARM_DAILY 0x7F
typedef struct { uint8_t h, m, days, on; } alarm_t; /* days: bit 0 is Monday; 0 = once. Saved in flash: append only */

bool alarm_at(const alarm_t *a, int64_t min);  /* it rings in this minute */
int alarm_wait(const alarm_t *a, int64_t now); /* minutes until it rings next, 1..7 days; -1: it is off */
/* The first minute to look at, when `seen` was the last one looked at and it is `now`: a small jump of the clock (a sync,
   summer time) must not skip an alarm or ring it twice; after a big one only this minute counts. */
int64_t alarm_from(int64_t seen, int64_t now);
void alarm_days(uint8_t days, char *out, size_t n); /* "Once", "Every day", "Mon Fri" */
