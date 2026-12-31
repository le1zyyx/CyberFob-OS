/* What the board glue in main.c shares with ble.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "nvs.h"

#define NVS_NS "cyberfob" /* everything we keep across restarts */

void ui_lock(void);   /* LVGL is not thread-safe: every touch of the UI from another task goes inside */
void ui_unlock(void);

/* the wall clock (timekeep.c), UTC inside; ui/clock.h turns it into Kyiv time */
enum { CLOCK_PANEL, CLOCK_PHONE, CLOCK_NET };
void clock_start(int64_t saved);          /* at boot: goes on from before the restart, or from the time saved in flash */
void clock_tick(void);                    /* once a second */
void clock_set(int64_t utc_ms, int src);  /* an exact time */
bool clock_sure(void);                    /* false after a power-off, until the first clock_set */
int64_t clock_now(void);
void clock_save(int64_t utc);             /* into NVS */
void clock_dump(void (*out)(const char *)); /* "@T" lines: the time, and how far off each sync found us */
void trace(const char *what, int v);       /* a rare event, kept over restarts */
void trace_dump(void (*out)(const char *)); /* "@E utc what value" lines */
void perf_dump(void (*out)(const char *)); /* "@F": how smooth it was since the last call */
uint16_t *screen_copy(int *w, int *h);     /* what is on the screen, to be freed; NULL: no memory */
void touch_fake(int x, int y, bool down); /* a pretend finger, for the bench */
void usb_nap(int seconds);                /* for tests: leave the USB bus, so the chip sleeps as if it was unplugged */

void net_start(void);                      /* net.c: Wi-Fi, the weather, the time from the network */
void net_poll(void);                       /* while the screen is lit, under ui_lock: loads the weather when it is old */
void net_command(const char *what);        /* load, setup, stop, or only the state; under ui_lock */
void net_keep(nvs_handle_t h);             /* writes the network into flash */
void net_keep_later(void);
void settings_set_weather(int temp, int code, int hum, int wind, const int *nt, const int *nc, int n);

void ble_start(void); /* the iPhone link: ANCS notifications and calls, AMS music, CTS time */
void ble_dark(bool dark); /* the screen is off: the links stay but slow down; false: quick again */
void batlog_dump(void (*out)(const char *)); /* the battery log as "@B seq uptime_s mV % flags lit%" rows, then "@B end" */
void batlog_clear(void);
void pmu_dump(void (*out)(const char *)); /* the charger's settings and state as "@P" lines */

void debug_start(void);
void settings_save(void);       /* power, features, brightness, privacy into NVS */
void settings_bright(int pct);  /* the panel's full brightness, 10..100 */
int settings_brightness(void);
void debug_line(char *line);              /* a command line from the BLE debug link (queued for the debug task) */
bool ble_debug_on(void);
void ble_bonds(void (*put)(const char *)); /* the pairings we hold, over the debug link */
void ble_debug_send(const char *s, int n); /* to the BLE debug page */
 /* the USB debug link: status out, commands in (tools/fobdebug.py) */
