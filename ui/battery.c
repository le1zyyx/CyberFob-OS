#include "battery.h"

#define TRUST 10          /* the gauge may be this far from the voltage estimate, %; less when almost empty */
#define EMPTY_S 10.0f     /* low for this long (a load makes the voltage dip) */
#define EMPTY_READS 3
#define CHARGE_LIFT 160   /* mV the charge current adds at the cell; fades out toward full */
#define CHARGE_LIFT_FROM 3900
#define CHARGE_LIFT_TO 4080

/* measured on the real cell: an 8.7 h discharge at a steady load, 0 % at BATTERY_EMPTY_MV */
static const struct { int mv, pct; } curve[] = {
    {4060, 100}, {4037, 90}, {4014, 79}, {3961, 69}, {3882, 59}, {3849, 48}, {3808, 38},
    {3728, 28}, {3657, 23}, {3594, 18}, {3535, 12}, {3482, 7}, {3398, 2}, {BATTERY_EMPTY_MV, 0},
};
#define CURVE_N (int)(sizeof curve / sizeof curve[0])

static struct { int pct, state, reads; float low_s; bool known; } b = {.pct = -1};

int battery_from_mv(int mv)
{
    if (mv >= curve[0].mv) return 100;
    for (int i = 1; i < CURVE_N; i++)
        if (mv >= curve[i].mv)
            return curve[i].pct + (mv - curve[i].mv) * (curve[i - 1].pct - curve[i].pct) / (curve[i - 1].mv - curve[i].mv);
    return 0;
}

void battery_feed(int mv, int gauge, bool usb, int state, float dt)
{
    if (mv <= 0) { /* no battery, or the chip did not answer */
        b.pct = gauge, b.known = false, b.low_s = 0, b.reads = 0;
        return;
    }
    int lift = 0;
    if (state == BAT_CHARGING)
        lift = mv <= CHARGE_LIFT_FROM ? CHARGE_LIFT : mv >= CHARGE_LIFT_TO ? 0
             : CHARGE_LIFT * (CHARGE_LIFT_TO - mv) / (CHARGE_LIFT_TO - CHARGE_LIFT_FROM);
    int est = battery_from_mv(mv - lift), pct = gauge < 0 ? est : gauge;
    int over = est / 2 + 2 < TRUST ? est / 2 + 2 : TRUST;
    if (pct > est + over) pct = est + over;
    if (pct < est - TRUST && state != BAT_CHARGING) pct = est - TRUST;
    if (state == BAT_FULL) pct = 100;
    if (pct > 100) pct = 100;
    if (pct < 0) pct = 0;
    if (b.known && state == b.state && !usb && pct > b.pct) pct = b.pct; /* never climbs on battery */
    b.pct = pct, b.state = state, b.known = true;

    if (!usb && mv < BATTERY_EMPTY_MV) b.low_s += dt, b.reads++;
    else b.low_s = 0, b.reads = 0;
}

int battery_percent(void) { return b.pct; }
bool battery_empty(void) { return b.reads >= EMPTY_READS && b.low_s >= EMPTY_S; }
