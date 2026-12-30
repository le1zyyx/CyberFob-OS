#include "alarms.h"
#include <stdio.h>

#define DAY 1440
#define JUMP 61 /* minutes */

static int weekday(int64_t min) { return (int)((min / DAY + 3) % 7); } /* 0 = Monday; 1970 began on a Thursday */

bool alarm_at(const alarm_t *a, int64_t min)
{
    return a->on && min % DAY == a->h * 60 + a->m && (!a->days || a->days >> weekday(min) & 1);
}

int alarm_wait(const alarm_t *a, int64_t now)
{
    for (int d = 0; a->on && d <= 7; d++) {
        int64_t t = (now / DAY + d) * DAY + a->h * 60 + a->m;
        if (t > now && alarm_at(a, t)) return (int)(t - now);
    }
    return -1;
}

int64_t alarm_from(int64_t seen, int64_t now)
{
    if (now > seen + JUMP || now < seen - JUMP) return now;
    return seen + 1;
}

void alarm_days(uint8_t days, char *out, size_t n)
{
    static const char *const names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    days &= ALARM_DAILY;
    if (!days || days == ALARM_DAILY || days == 0x1F || days == 0x60) {
        snprintf(out, n, "%s", !days ? "Once" : days == ALARM_DAILY ? "Every day" : days == 0x1F ? "Workdays" : "Weekend");
        return;
    }
    int count = 0;
    size_t k = 0;
    for (int i = 0; i < 7; i++) count += days >> i & 1;
    out[0] = 0;
    for (int i = 0; i < 7 && k < n; i++) /* four and more: "Mo Tu We Th" */
        if (days >> i & 1) k += (size_t)snprintf(out + k, n - k, "%s%.*s", k ? " " : "", count > 3 ? 2 : 3, names[i]);
}
