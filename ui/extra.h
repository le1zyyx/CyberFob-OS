/* Apps that live outside apps.c: the tools and the games. Registered in the app table. */
#pragma once
#include "lvgl.h"

void tools_init(void);
void tool_pass_open(lv_obj_t *scr);
void tool_pass_close(void);
void tool_alarm_open(lv_obj_t *scr);
void tool_alarm_close(void);
void tool_find_open(lv_obj_t *scr);
void tool_find_close(void);
void tool_calc_open(lv_obj_t *scr);
void tool_calc_close(void);
void tool_settings_open(lv_obj_t *scr);
void tool_settings_close(void);
void tool_display_open(lv_obj_t *scr);
void tool_display_close(void);
void tool_weather_open(lv_obj_t *scr);
void tool_weather_close(void);
void tool_weather_set(int temp_c, int code, int hum, int wind_ms, const int *next_temp, const int *next_code, int n);
void tool_alarm_tick(void);
void tool_alarm_get(int *h, int *m, bool *on);
void tool_alarm_set(int h, int m, bool on);
void tool_alarm_save(void);
void tools_on_alarm_save(void (*cb)(void));
void tools_on_settings_save(void (*cb)(void));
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
void g_c4_open(lv_obj_t *scr);
void g_c4_close(void);
void g_duel_open(lv_obj_t *scr);
void g_duel_close(void);
