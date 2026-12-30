#include "power.h"
#include "lvgl.h"

static struct {
    int after, hold; /* s without a touch before sleep; hold: the open app asks for longer */
    uint32_t last;
    uint32_t idle;
    unsigned keep;
    bool asleep;
    int level;
    bool face_down;
} p = {.after = 30, .level = 100};

void power_init(int timeout_s)
{
    p.after = timeout_s < 0 ? 0 : timeout_s > 3600 ? 3600 : timeout_s;
    p.last = lv_tick_get();
    p.idle = 0;
    p.keep = 0;
    p.hold = 0;
    p.asleep = false;
    p.level = 100;
    p.face_down = false;
}

void power_touch(void)
{
    p.idle = 0;
    if (p.asleep) p.asleep = false, p.level = 100;
    else if (p.level == 0) p.level = 100;
}

void power_wake(void)
{
    p.face_down = false;
    p.idle = 0;
    p.asleep = false;
    p.level = 100;
}

void power_keep(unsigned reason, bool on)
{
    if (on) p.keep |= reason;
    else p.keep &= ~reason;
    if (on) {
        p.idle = 0;
        if (p.asleep) p.asleep = false;
        p.level = 100;
    }
}

void power_hold(int seconds) { p.hold = seconds, p.idle = 0; }

static bool full;
void power_full(bool on) { full = on; }
int power_light(int setting) { return full ? 100 : setting; }

void power_face_down(void)
{
    p.face_down = true;
    if (!p.keep) {
        p.idle = (uint32_t)(p.after > 0 ? p.after : 1) * 1000u;
        p.asleep = true;
        p.level = 0;
    }
}

void power_set_timeout(int seconds)
{
    p.after = seconds < 0 ? 0 : seconds > 3600 ? 3600 : seconds;
    p.idle = 0;
}
int power_timeout(void) { return p.after; }
int power_display_level(void) { return p.level; }
bool power_display_on(void) { return p.level > 0; }
bool power_asleep(void) { return p.asleep; }

void power_tick(void)
{
    uint32_t now = lv_tick_get();
    uint32_t delta = now - p.last;
    p.last = now;
    if (p.keep) { /* a game or an active tool: stay lit, never count down */
        p.idle = 0;
        p.asleep = false;
        p.level = 100;
        return;
    }
    if (p.asleep) return;
    p.idle += delta;
    if (p.after == 0) {
        p.level = 100;
        return;
    }
    bool held = p.hold > p.after;
    uint32_t off = (uint32_t)(held ? p.hold : p.after) * 1000u;
    uint32_t dim = off > 5000u ? off - 5000u : off / 2u;
    uint32_t dim10 = 10000u;
    if (p.idle >= off) {
        p.asleep = true;
        p.level = 0;
    } else if (p.idle >= dim) {
        p.level = 10;
    } else if (!held && p.idle >= dim10 && dim10 < dim) {
        p.level = 25;
    } else {
        p.level = 100;
    }
}
