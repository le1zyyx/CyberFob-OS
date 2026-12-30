/* Headless checks of the pure logic: the pedometer, the generator, the battery and lift-to-wake. The screens are covered by sim/check.py. */
#include "battery.h"
#include "imu.h"
#include "rng.h"
#include "step.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool has(const char *s, const char *set)
{
    for (const char *p = s; *p; p++)
        if (strchr(set, *p)) return true;
    return false;
}

static void battery(void)
{
    /* after a deep discharge the chip said 82 % at 2975 mV (from the watch's own log) */
    battery_feed(2975, 82, true, BAT_CHARGING, 2);
    assert(battery_percent() <= 5 && !battery_empty());
    battery_feed(0, -1, false, BAT_NORMAL, 2); /* no battery: nothing is known */
    assert(battery_percent() == -1);
    battery_feed(3870, 57, false, BAT_NORMAL, 2);
    assert(battery_percent() == 57); /* a gauge that agrees with the voltage is shown as it is */
    battery_feed(3900, 60, false, BAT_NORMAL, 2);
    assert(battery_percent() == 57); /* it does not climb on battery */
    battery_feed(4080, 99, true, BAT_FULL, 2);
    assert(battery_percent() == 100);
    /* empty: only when low for long enough, and never on USB */
    battery_feed(3250, 1, false, BAT_NORMAL, 5);
    battery_feed(3500, 1, false, BAT_NORMAL, 5); /* it was only a dip */
    battery_feed(3250, 1, false, BAT_NORMAL, 5), battery_feed(3250, 1, false, BAT_NORMAL, 5);
    assert(!battery_empty());
    battery_feed(3250, 1, false, BAT_NORMAL, 5);
    assert(battery_empty());
    battery_feed(3250, 1, true, BAT_CHARGING, 5);
    assert(!battery_empty());
    for (int mv = 3000, was = 0; mv < 4200; mv += 5) {
        int p = battery_from_mv(mv);
        assert(p >= was && p <= 100), was = p;
    }
}

/* s seconds at one pose (degrees the screen is tilted up from lying flat); swing: degrees at the walking pace, bump: g */
static int hold_pose(imu_t *m, float s, float dt, float deg, float swing, float bump)
{
    int lifts = 0;
    for (float t = 0; t < s; t += dt) {
        float a = (deg + swing * sinf(6.28f * 0.9f * t)) * 0.01745f, g = 1 + bump * sinf(6.28f * 1.8f * t);
        lifts += !!(imu_feed(m, 0, g * sinf(a), g * cosf(a), dt) & IMU_LIFT);
    }
    return lifts;
}

static void lift(void)
{
    for (int k = 0; k < 2; k++) {
        float dt = k ? 0.05f : 0.02f; /* asleep and lit */
        imu_t m = {0};
        assert(hold_pose(&m, 120, dt, 40, 15, 0.35f) == 0); /* walking with the screen in view */
        m = (imu_t){0};
        assert(hold_pose(&m, 120, dt, 5, 0, 0) == 0);        /* on a table */
        assert(hold_pose(&m, 2, dt, 55, 0, 0) >= 1);         /* picked up to look at */
        m = (imu_t){0};
        hold_pose(&m, 5, dt, 180, 0, 0);
        assert(hold_pose(&m, 2, dt, 30, 0, 0) >= 1);         /* turned over from face down */
    }
}

int main(void)
{
    battery();
    lift();
    step_init(0, 8000);
    assert(step_count() == 0 && step_goal() == 10000 && step_best() == 0);
    step_add(1234);
    assert(step_count() == 1234 && step_best() == 1234);
    step_set_goal(50); /* fixed goal */
    assert(step_goal() == 10000);
    step_set_goal(99999);
    assert(step_goal() == 10000);
    step_new_day();
    assert(step_count() == 0 && step_best() == 1234);
    step_reset();

    char pw[32];
    for (int i = 0; i < 200; i++) {
        rng_password(pw, 16, true, true);
        assert(strlen(pw) == 16);
        assert(has(pw, "23456789"));
        assert(has(pw, "!@#$%^&*_-+=?"));
        assert(!has(pw, "O0Il1"));
        assert(!has(pw, " "));
    }
    rng_password(pw, 2, false, false); /* clamped to 4 */
    assert(strlen(pw) == 4);
    for (int i = 0; i < 200; i++) {
        rng_pin(pw, 6);
        assert(strlen(pw) == 6);
        for (int k = 0; k < 6; k++) assert(pw[k] >= '0' && pw[k] <= '9');
    }
    rng_pin(pw, 4);
    assert(strlen(pw) == 4);
    uint32_t a = rng_u32(), b = rng_u32();
    assert(a != b);
    puts("logic: ok");
    return 0;
}
