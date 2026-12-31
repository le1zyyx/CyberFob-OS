/* Apps that live outside apps.c: the tools and the games. Registered in the app table. */
#pragma once
#include "alarms.h"
#include "game.h"
#include "lvgl.h"

/* What the tools remember, one blob in flash. Append only: a shorter saved one is read too, the rest is zero. */
#define ALARMS 5
enum { PASS_LETTERS = 1, PASS_DIGITS = 2, PASS_SYMBOLS = 4 };
typedef struct {
    uint8_t pass_len, pass_set, alarms, spare;
    int32_t timer_s;
    alarm_t alarm[ALARMS];
    games_keep_t games;
} tools_keep_t;
void tools_keep(tools_keep_t *k);
void tools_restore(const tools_keep_t *k);
void tools_on_save(void (*cb)(void));
void tools_save(void); /* a setting has changed: the host keeps it */

void timers_init(void);
void timers_keep(tools_keep_t *k);
void timers_restore(const tools_keep_t *k);
bool timers_button(int id); /* a side key while it rings; false: nothing rings */
void timer_open(lv_obj_t *scr);
void timer_close(void);
bool timer_button(int id);
void stopwatch_open(lv_obj_t *scr);
void stopwatch_close(void);
bool stopwatch_button(int id);
void alarms_open(lv_obj_t *scr);
void alarms_close(void);
bool alarms_button(int id);
bool alarms_back(void);
int alarms_next(int *h, int *m); /* minutes until the next alarm and its time, -1: none is on */
void tool_pass_open(lv_obj_t *scr);
void tool_pass_close(void);
void tool_find_open(lv_obj_t *scr);
void tool_find_close(void);
void tool_calc_open(lv_obj_t *scr);
void tool_calc_close(void);
void tool_settings_open(lv_obj_t *scr);
void tool_settings_close(void);
bool tool_settings_button(int id);
bool tool_settings_back(void);
void tool_display_open(lv_obj_t *scr);
void tool_display_close(void);
void tool_weather_open(lv_obj_t *scr);
void tool_weather_close(void);
bool tool_weather_now(int *temp, const char **sky); /* false: nothing has come yet */
void tool_weather_set(int temp_c, int code, int hum, int wind_ms, const int *next_temp, const int *next_code, int n);
bool weather_back(void);
void weather_set_at(int64_t local);  /* the data above is a saved one, from then */
int64_t weather_at(void);
int weather_age_min(void);           /* -1: there is none, or nobody knows */
int weather_code(bool *night);       /* for weather_icon(): -1 when there is none or it is too old */
void weather_icon(lv_layer_t *l, int x, int y, int size, int code, bool night);
/* Wi-Fi: how far the host is, and what the screen asks it to do */
enum { NET_NONE, NET_SAVED, NET_LOADING, NET_FAILED, NET_QR, NET_PHONE, NET_JOINING, NET_WRONG };
enum { NET_DO_LOAD, NET_DO_SETUP, NET_DO_STOP };
void weather_net(int net, const char *text); /* NET_QR: the code's text; NET_JOINING: the network's name */
void weather_on_net(void (*cb)(int what));
void tool_alarm_get(int *h, int *m, bool *on); /* the first alarm, for the web panel */
void tool_alarm_set(int h, int m, bool on);
void tools_on_brightness(void (*cb)(int pct));
void tool_settings_brightness(int pct);

void g_block_open(lv_obj_t *scr);
void g_block_close(void);
void g_snake_open(lv_obj_t *scr);
void g_snake_close(void);
void g_mines_open(lv_obj_t *scr);
void g_mines_close(void);
void g_2048_open(lv_obj_t *scr);
void g_2048_close(void);
void g_simon_open(lv_obj_t *scr);
void g_simon_close(void);
void g_flappy_open(lv_obj_t *scr);
void g_flappy_close(void);
void g_pong_open(lv_obj_t *scr);
void g_pong_close(void);
void g_decide_open(lv_obj_t *scr);
void g_decide_close(void);
void g_xo_open(lv_obj_t *scr);
void g_xo_close(void);
void g_c4_open(lv_obj_t *scr);
void g_c4_close(void);
void g_duel_open(lv_obj_t *scr);
void g_duel_close(void);
