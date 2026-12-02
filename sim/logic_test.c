/* Headless checks of the pure logic: the pedometer and the generator. The screens are covered by sim/check.py. */
#include "rng.h"
#include "step.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool has(const char *s, const char *set)
{
    for (const char *p = s; *p; p++)
        if (strchr(set, *p)) return true;
    return false;
}

int main(void)
{
    step_init(0, 8000);
    assert(step_count() == 0 && step_goal() == 8000 && step_best() == 0);
    step_add(1234);
    assert(step_count() == 1234 && step_best() == 1234);
    step_set_goal(50); /* below the floor */
    assert(step_goal() == 1000);
    step_set_goal(99999);
    assert(step_goal() == 50000);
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
