#include "clock.h"

int64_t clock_from_civil(int year, int mon, int day, int hour, int min, int sec)
{
    /* days since 1970 in the Gregorian calendar, years counted from March so the leap day comes last */
    int64_t y = mon <= 2 ? year - 1 : year, era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400, doy = (153 * (mon + (mon > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int64_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * 86400 + hour * 3600 + min * 60 + sec;
}

static int64_t last_sunday(int year, int mon) /* 01:00 UTC on the last Sunday of a month of 31 days */
{
    int64_t t = clock_from_civil(year, mon, 31, 1, 0, 0);
    int wday = (int)((t / 86400 + 4) % 7); /* 1970-01-01 was a Thursday */
    return t - wday * 86400;
}

int kyiv_offset_min(int64_t utc)
{
    int year = 1970 + (int)(utc / 31556952); /* the average year: right for March to October, which is all we ask it */
    return utc >= last_sunday(year, 3) && utc < last_sunday(year, 10) ? 180 : 120;
}

int64_t clock_from_cts(const uint8_t *ct, int n, const uint8_t *lt, int ln)
{
    if (n < 7) return -1;
    int year = ct[0] | ct[1] << 8;
    if (year < 2025 || year > 2099 || ct[2] < 1 || ct[2] > 12 || ct[3] < 1 || ct[3] > 31 || ct[4] > 23 || ct[5] > 59 || ct[6] > 59) return -1;
    int64_t local = clock_from_civil(year, ct[2], ct[3], ct[4], ct[5], ct[6]), utc;
    int zone = ln >= 2 ? (int8_t)lt[0] : -128, dst = ln >= 2 ? lt[1] : 255; /* both in quarters of an hour */
    int home = kyiv_offset_min(local - 7200) / 15;
    if (zone == home && dst == 4) dst = 0; /* summer time already counted in the zone */
    if (zone >= -48 && zone <= 56 && dst <= 8) utc = local - (zone + dst) * 900;
    else utc = local - home * 900; /* the phone does not say: then it is in Kyiv, like us */
    return utc * 1000 + (n >= 9 ? ct[8] * 1000 / 256 : 0);
}
