/* The pedometer: steps today, a daily goal, and the 30-day best. Pure C, no platform code. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

void step_init(int restored_steps, int goal);
void step_add(int n);
int step_count(void);
int step_goal(void);
void step_set_goal(int goal);
int step_best(void);
void step_set_best(int best);
void step_walked(int64_t minute); /* one step was made in this minute of the clock */
int step_active(void); /* minutes of walking today: the ones with ACTIVE_STEPS or more */
void step_set_active(int minutes);
#define ACTIVE_STEPS 60
#define ACTIVE_GOAL 30
void step_reset(void);
void step_new_day(void);
void step_sync_day(int day_key); /* local year*1000+yday; auto rollover at midnight */
int step_day_key(void);
void step_set_day_key(int day_key);
