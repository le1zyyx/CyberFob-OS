#include "step.h"

static struct { int today, goal, best, day_key, active, in_minute; int64_t minute; } st = {.goal = 10000};

void step_init(int restored_steps, int goal)
{
    (void)goal;
    st.today = restored_steps < 0 ? 0 : restored_steps;
    st.goal = 10000;
    if (st.today > st.best) st.best = st.today;
}

void step_add(int n)
{
    if (n <= 0) return;
    st.today += n;
    if (st.today > st.best) st.best = st.today;
}

void step_walked(int64_t minute)
{
    if (minute != st.minute) st.minute = minute, st.in_minute = 0;
    if (++st.in_minute == ACTIVE_STEPS) st.active++;
}

int step_active(void) { return st.active; }
void step_set_active(int minutes) { st.active = minutes < 0 || minutes > 1440 ? 0 : minutes; }
int step_count(void) { return st.today; }
int step_goal(void) { return st.goal; }
int step_best(void) { return st.best; }
void step_set_best(int best) { if (best > st.best) st.best = best; }

void step_set_goal(int goal)
{
    (void)goal;
    st.goal = 10000;
}

void step_reset(void) { st.today = st.active = 0; }

void step_new_day(void)
{
    if (st.today > st.best) st.best = st.today;
    st.today = st.active = 0;
}

void step_set_day_key(int day_key) { st.day_key = day_key; }
int step_day_key(void) { return st.day_key; }

void step_sync_day(int day_key)
{
    if (day_key <= 0) return;
    if (st.day_key == 0) { st.day_key = day_key; return; }
    if (day_key != st.day_key) {
        if (st.today > st.best) st.best = st.today;
        st.today = st.active = 0;
        st.day_key = day_key;
    }
}
