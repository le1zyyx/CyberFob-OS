#include "sun.h"
#include "clock.h"
#include <math.h>

#define LAT 50.45
#define LON 30.52
#define RAD (3.14159265358979 / 180)
#define EDGE (-0.833) /* the upper edge of the sun touches the horizon, with the bending of light in the air */

/* The short formulas of the Astronomical Almanac: right to 0.01 degree for this century. */
static void sun_at(int64_t utc, double *dec, double *ra, double *noon_shift)
{
    double d = (double)(utc - 946728000) / 86400; /* days since 2000-01-01 12:00 */
    double g = (357.529 + 0.98560028 * d) * RAD, q = fmod(280.459 + 0.98564736 * d, 360);
    double l = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * RAD, e = (23.439 - 0.00000036 * d) * RAD;
    *dec = asin(sin(e) * sin(l));
    *ra = atan2(cos(e) * sin(l), cos(l)) / RAD;
    *noon_shift = remainder(q - *ra, 360); /* the equation of time, in degrees */
}

float sun_height(int64_t utc)
{
    double dec, ra, shift, d = (double)(utc - 946728000) / 86400;
    sun_at(utc, &dec, &ra, &shift);
    double turn = fmod((18.697374558 + 24.06570982441908 * d) * 15 + LON - ra, 360) * RAD;
    return (float)(asin(sin(LAT * RAD) * sin(dec) + cos(LAT * RAD) * cos(dec) * cos(turn)) / RAD);
}

void sun_day(int64_t utc, int64_t *rise, int64_t *set)
{
    int64_t local = utc + kyiv_offset_min(utc) * 60, noon = local - local % 86400 + 43200, *out[2] = {rise, set};
    for (int i = 0; i < 2; i++) {
        int64_t t = noon - (int64_t)(LON * 240);
        for (int k = 0; k < 3; k++) { /* the sun moves a little between noon and the edge */
            double dec, ra, shift;
            sun_at(t, &dec, &ra, &shift);
            double half = acos((sin(EDGE * RAD) - sin(LAT * RAD) * sin(dec)) / (cos(LAT * RAD) * cos(dec))) / RAD;
            t = noon + (int64_t)((-LON - shift + (i ? half : -half)) * 240);
        }
        *out[i] = t;
    }
}
