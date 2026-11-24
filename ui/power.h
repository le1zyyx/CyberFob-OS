/* Sleep policy for the watchface and the apps. The rule: a game or an active tool is never put to sleep;
   an idle watchface dims and then sleeps. The host turns the panel off at level 0. */
#pragma once
#include <stdbool.h>

enum { PWR_APP = 1u << 0, PWR_ALARM = 1u << 1, PWR_UPDATE = 1u << 2, PWR_CHARGE = 1u << 3 };

void power_init(int timeout_s);
void power_tick(void);                     /* call often; uses lv_tick */
void power_keep(unsigned reason, bool on);
void power_touch(void);                    /* a touch: reset the idle timer and wake */
void power_wake(void);                     /* a button or a lift: full brightness */
void power_face_down(void);                /* the screen was laid on the table */
void power_set_timeout(int seconds);       /* 0 = never sleep on the watchface */
int power_timeout(void);
int power_display_level(void);             /* 0 off, 25 dimmed, 100 */
bool power_display_on(void);
bool power_asleep(void);
