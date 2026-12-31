/* Navigation: the watchfaces <-> the numbered launcher <-> apps. Hosts call these instead of platform code. */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

void shell_create(void);
void shell_time(int64_t unix_s, int tz_min);            /* wall clock */
void shell_clock_sure(bool sure);                        /* false: the faces warn that the time may be wrong */
bool shell_clock_is_sure(void);
void shell_imu(float ax, float ay, float az, float dt); /* accelerometer in g, device axes */
void shell_gyro(float gx, float gy, float gz, float dt); /* gyroscope in deg/s, the same axes */
void shell_button(int id);                              /* top = menu / open, bottom = back */
void shell_button_up(int id);                           /* a key let go */
const char *shell_where(void);                          /* "watch", "menu" or the open app's id */
enum { MENU_LIST, MENU_HONEYCOMB, MENU_CAROUSEL };
void shell_set_menu_style(int style);
void shell_set_theme(int theme);                        /* TH_* from theme.h */
int shell_menu_style(void);
bool shell_open(const char *id);
void shell_menu(void);                                  /* open the launcher from the watchface */
void shell_home(void);                                  /* back to the watchface */
void shell_updating(void);                              /* "Updating" over everything, held lit */
int64_t shell_local_time(void);
int64_t shell_utc(void);
void shell_battery(int percent, int state);             /* BAT_* from battery.h */
int shell_battery_state(void);
bool shell_wants_gyro(void);                            /* the open app reads it; otherwise the host keeps it off */
int shell_battery_level(bool *charging);
const char *shell_battery_text(void);
lv_draw_buf_t *shell_icon(int icon);
int shell_icons_kept(void);                             /* how many of these are in memory */
int shell_steps(void);
int shell_steps_goal(void);
int shell_active(void); /* minutes of walking today */
int shell_face(void);
void shell_set_face(int i);
void shell_set_timeout(int seconds);
int shell_timeout(void);
void shell_set_mute(bool muted);
bool shell_muted(void);
void shell_set_volume(float v);
float shell_volume(void);
void shell_state(const char *fmt, ...); /* what a game is doing, for the headless suite */
const char *shell_state_text(void);

enum { FOB_BTN_PWR, FOB_BTN_BOOT }; /* the top and bottom side buttons */

/* ---------- for the apps ---------- */
typedef struct {
    const char *id, *name;
    int icon;
    uint32_t color;
    void (*open)(lv_obj_t *scr);
    void (*close)(void);
    void (*imu)(float ax, float ay, float az, float dt);
    void (*gyro)(float gx, float gy, float gz, float dt);
    bool (*button)(int id);
    bool (*back)(void); /* a swipe down on an inner page: true if it went back to the app's first one */
    void (*button_up)(int id);
    bool vertical;  /* the app uses vertical drags itself: no swipe-down back */
    bool rim;       /* it draws on the very edge: no handle at the top */
    int awake;      /* s without a touch before the screen may sleep; it stays open meanwhile. 0: the usual timeout, then home */
    const char *group;
} app_t;

extern const app_t apps[];
extern const int app_count; /* the menu's first ones; grouped ones follow up to app_total */
extern const int app_total;
void apps_init(void);
