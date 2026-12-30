/* Sleep policy for the watchface and the apps: idle, the screen dims and then sleeps. An open app may ask for more
   time (power_hold); only an alarm or an update keeps the screen on. The host turns the panel off at level 0. */
#pragma once
#include <stdbool.h>

enum { PWR_ALARM = 1u << 1, PWR_UPDATE = 1u << 2 };

void power_init(int timeout_s);
void power_tick(void);                     /* call often; uses lv_tick */
void power_keep(unsigned reason, bool on);
void power_hold(int seconds);              /* the open app: sleep only after this long; 0: the usual timeout */
void power_full(bool on);                  /* the flashlight: the panel at its brightest, whatever the setting */
int power_light(int setting);              /* what the panel should do for this setting, % */
void power_touch(void);                    /* a touch: reset the idle timer and wake */
void power_wake(void);                     /* a button or a lift: full brightness */
void power_face_down(void);                /* the screen was laid on the table */
void power_set_timeout(int seconds);       /* 0 = never sleep on the watchface */
int power_timeout(void);
int power_display_level(void);             /* 0 off, 25 dimmed, 100 */
bool power_display_on(void);
bool power_asleep(void);
