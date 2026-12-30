/* Headless checks of the pure logic: the pedometer, the generator, the battery and lift-to-wake. The screens are covered by sim/check.py. */
#include "alarms.h"
#include "battery.h"
#include "clock.h"
#include "imu.h"
#include "rng.h"
#include "step.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

static void alarms(void)
{
    int64_t mon = 4 * 1440; /* Monday 5 January 1970, 00:00 */
    alarm_t a = {.h = 7, .m = 30, .days = 0x1F, .on = 1};
    assert(alarm_at(&a, mon + 450) && !alarm_at(&a, mon + 451) && !alarm_at(&a, mon + 5 * 1440 + 450));
    assert(alarm_wait(&a, mon) == 450 && alarm_wait(&a, mon + 450) == 1440); /* in its own minute: the next day */
    assert(alarm_wait(&a, mon + 4 * 1440 + 451) == 3 * 1440 - 1);            /* Friday evening: on Monday */
    a.days = 0;
    assert(alarm_wait(&a, mon + 451) == 1439);
    a.days = 1;
    assert(alarm_wait(&a, mon + 450) == 7 * 1440);
    a.on = 0;
    assert(alarm_wait(&a, mon) == -1 && !alarm_at(&a, mon + 450));
    assert(alarm_from(100, 100) == 101 && alarm_from(100, 101) == 101); /* minute by minute */
    assert(alarm_from(100, 103) == 101 && alarm_from(179, 240) == 180); /* a sync, summer time: nothing is skipped */
    assert(alarm_from(240, 180) > 180);                                 /* winter time: not twice */
    assert(alarm_from(0, 5000) == 5000 && alarm_from(5000, 100) == 100);
    char t[40];
    alarm_days(0, t, sizeof t), assert(!strcmp(t, "Once"));
    alarm_days(0x7F, t, sizeof t), assert(!strcmp(t, "Every day"));
    alarm_days(0x1F, t, sizeof t), assert(!strcmp(t, "Workdays"));
    alarm_days(0x11, t, sizeof t), assert(!strcmp(t, "Mon Fri"));
    alarm_days(0x3F, t, sizeof t), assert(!strcmp(t, "Mo Tu We Th Fr Sa"));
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

/* our Kyiv rules against the time zone database of this computer: every hour to 2037, and the seconds around each change */
static void kyiv(void)
{
    setenv("TZ", "Europe/Kyiv", 1), tzset();
    struct tm tm;
    time_t t = 1767225600; /* 2026-01-01 */
    localtime_r(&t, &tm);
    assert(tm.tm_gmtoff == 7200); /* the database knows Kyiv */
    int changes = 0;
    for (int was = 120; t < 2114380800; t += 3600) { /* 2037-01-01 */
        localtime_r(&t, &tm);
        assert(tm.tm_gmtoff == kyiv_offset_min(t) * 60);
        if (kyiv_offset_min(t) != was) {
            was = kyiv_offset_min(t), changes++;
            time_t before = t - 1;
            localtime_r(&before, &tm);
            assert(tm.tm_gmtoff == kyiv_offset_min(before) * 60 && kyiv_offset_min(before) != was);
        }
    }
    assert(changes == 22);
}

static void phone_clock(void)
{
    /* 2026-12-30 19:39:02.5 in Kyiv, winter time */
    const uint8_t w[10] = {2026 & 255, 2026 >> 8, 12, 30, 19, 39, 2, 3, 128, 0}, wz[2] = {8, 0};
    int64_t utc = clock_from_civil(2026, 12, 30, 17, 39, 2) * 1000 + 500;
    assert(utc == 1798652342500);
    assert(clock_from_cts(w, 10, wz, 2) == utc);
    assert(clock_from_cts(w, 10, NULL, 0) == utc); /* no zone from the phone: Kyiv */
    const uint8_t s[10] = {2027 & 255, 2027 >> 8, 7, 1, 12, 0, 0, 4, 0, 0}, sz[2] = {8, 4}, la[2] = {(uint8_t)-32, 4};
    assert(clock_from_cts(s, 10, sz, 2) == clock_from_civil(2027, 7, 1, 9, 0, 0) * 1000);
    assert(clock_from_cts(s, 10, NULL, 0) == clock_from_civil(2027, 7, 1, 9, 0, 0) * 1000);
    assert(clock_from_cts(s, 10, la, 2) == clock_from_civil(2027, 7, 1, 19, 0, 0) * 1000); /* a phone abroad: UTC is still right */
    const uint8_t twice[2] = {12, 4};
    assert(clock_from_cts(s, 10, twice, 2) == clock_from_civil(2027, 7, 1, 9, 0, 0) * 1000);
    const uint8_t bad[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, unknown[2] = {(uint8_t)-128, 255};
    assert(clock_from_cts(bad, 10, wz, 2) == -1 && clock_from_cts(w, 5, wz, 2) == -1);
    assert(clock_from_cts(w, 10, unknown, 2) == utc);
}

int main(void)
{
    kyiv();
    phone_clock();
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
        rng_password(pw, 16, true, true, true);
        assert(strlen(pw) == 16);
        assert(has(pw, "23456789"));
        assert(has(pw, "!@#$%^&*_-+=?"));
        assert(!has(pw, "O0Il1"));
        assert(!has(pw, " "));
    }
    rng_password(pw, 2, false, false, false); /* clamped to 4 */
    assert(strlen(pw) == 4 && !has(pw, "0123456789!@#$%^&*_-+=?"));
    for (int i = 0; i < 200; i++) {
        rng_password(pw, 24, false, true, false);
        assert(strlen(pw) == 24 && strspn(pw, "0123456789") == 24);
        rng_password(pw, 4, true, true, true);
        assert(strlen(pw) == 4 && has(pw, "23456789") && has(pw, "!@#$%^&*_-+=?"));
    }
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
