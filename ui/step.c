#include "step.h"

static struct { int today, goal, best, day_key; } st = {0, 8000, 0, 0};

void step_init(int restored_steps, int goal)
{
    st.today = restored_steps < 0 ? 0 : restored_steps;
    st.goal = goal < 1000 ? 8000 : goal > 50000 ? 50000 : goal;
    if (st.today > st.best) st.best = st.today;
}

void step_add(int n)
{
    if (n <= 0) return;
    st.today += n;
    if (st.today > st.best) st.best = st.today;
}

int step_count(void) { return st.today; }
int step_goal(void) { return st.goal; }
int step_best(void) { return st.best; }
void step_set_best(int best) { if (best > st.best) st.best = best; }

void step_set_goal(int goal)
{
    st.goal = goal < 1000 ? 1000 : goal > 50000 ? 50000 : goal;
}

void step_reset(void) { st.today = 0; }

void step_new_day(void)
{
    if (st.today > st.best) st.best = st.today;
    st.today = 0;
}

void step_set_day_key(int day_key) { st.day_key = day_key; }
int step_day_key(void) { return st.day_key; }

void step_sync_day(int day_key)
{
    if (day_key <= 0) return;
    if (st.day_key == 0) { st.day_key = day_key; return; }
    if (day_key != st.day_key) {
        if (st.today > st.best) st.best = st.today;
        st.today = 0;
        st.day_key = day_key;
    }
}
