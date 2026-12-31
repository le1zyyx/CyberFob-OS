/* The debug link over USB and Bluetooth: a status line a second, the settings out, and text commands in.
   tools/fobdebug.py talks to it over USB; docs/debug.html over Bluetooth. Lines out start with '@':
     @S {json}   now: screen, watchface, theme, steps, battery, sound, alarm, the worst frame lately
     @C {json}   everything the settings page shows (profile, links, face, timeout, volume, alarm, goal)
   Commands in (the panel sends the same): name first|last|org, link i service|handle|url, config, open <app>,
                home, btn <0|1>, theme <i>, face <0-9>, power <s>, bright <10-100>, privacy <i>,
                vol <0-100>, mute <0|1>, goal <n>, alarm <h> <m> <0|1>, update, pm, pmu, bat [clear] */
#include "board.h"
#include "esp_pm.h"
#include "driver/usb_serial_jtag.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "mbedtls/base64.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "extra.h"
#include "game.h"
#include "mic.h"
#include "phone.h"
#include "power.h"
#include "profile.h"
#include "shell.h"
#include "sound.h"
#include "step.h"
#include "theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

void settings_set_weather(int temp,int code,int hum,int wind,const int*nt,const int*nc,int n);

static QueueHandle_t ble_lines; /* commands from the BLE link, run here rather than in the BLE host task */

static void put(const char *s) /* to USB, and to the page over Bluetooth when it is there */
{
    fputs(s, stdout), fflush(stdout);
    if (ble_debug_on()) ble_debug_send(s, (int)strlen(s));
}

void debug_line(char *line)
{
    char l[160];
    snprintf(l, sizeof l, "%s", line);
    if (ble_lines) xQueueSend(ble_lines, l, 0);
}

static void json_str(char *b, size_t n, const char *s) /* a JSON string, quoted, with " and \ escaped */
{
    size_t k = 0;
    if (k + 1 < n) b[k++] = '"';
    for (; *s && k + 3 < n; s++) {
        if (*s == '"' || *s == '\\') b[k++] = '\\';
        b[k++] = *s;
    }
    if (k + 1 < n) b[k++] = '"';
    b[k] = 0;
}

static void status(void)
{
    bool ch;
    int bat = shell_battery_level(&ch);
    int ah, am;
    bool aon;
    tool_alarm_get(&ah, &am, &aon);
    static char b[640];
    snprintf(b, sizeof b,
             "@S {\"scr\":\"%s\",\"face\":%d,\"theme\":%d,\"steps\":%d,\"goal\":%d,\"best\":%d,\"bat\":%d,\"ch\":%d,"
             "\"db\":%.0f,\"timeout\":%d,\"muted\":%d,\"vol\":%.2f,\"alarm\":[%d,%d,%d],\"state\":\"%s\",\"t\":%lld,\"sure\":%d}\n",
             shell_where(), shell_face(), theme_index(), step_count(), step_goal(), step_best(), bat, ch,
             mic_on() ? mic_db() : -1, shell_timeout(), shell_muted(), sound_level(), ah, am, aon,
             shell_state_text(), (long long)clock_now(), clock_sure());
    put(b);
}

static void bests(bool clear) /* the best scores by their places in flash (game.h) */
{
    games_keep_t k;
    ui_lock();
    games_keep(&k);
    if (clear) memset(k.best, 0, sizeof k.best), games_restore(&k);
    ui_unlock();
    if (clear) settings_save();
    char t[24 + GAMES_BEST * 12];
    int at = snprintf(t, sizeof t, "@G");
    for (int i = 0; i < GAMES_BEST; i++) if (k.best[i]) at += snprintf(t + at, sizeof t - at, " %d:%d", i, (int)k.best[i]);
    snprintf(t + at, sizeof t - at, "\n");
    put(t);
}

static void config(void) /* @C: everything the settings page shows */
{
    static char b[1600], t[260];
    int ah, am;
    bool aon;
    tool_alarm_get(&ah, &am, &aon);
    int n = snprintf(b, sizeof b, "@C {\"ver\":\"%s\",\"bright\":%d,\"theme\":%d,\"privacy\":%d,\"timeout\":%d,"
                                  "\"muted\":%d,\"vol\":%.2f,\"face\":%d,\"goal\":%d,\"steps\":%d,\"best\":%d,\"alarm\":[%d,%d,%d]",
                     esp_app_get_description()->version, settings_brightness(), theme_index(), phone_privacy(),
                     shell_timeout(), shell_muted(), sound_level(), shell_face(), step_goal(), step_count(), step_best(),
                     ah, am, aon);
    n += snprintf(b + n, sizeof b - n, ",\"links\":[");
    for (int i = 0; i < PROFILE_LINKS; i++) {
        const profile_link_t *l = &profile.link[i];
        n += snprintf(b + n, sizeof b - n, "%s[", i ? "," : "");
        json_str(t, sizeof t, l->service), n += snprintf(b + n, sizeof b - n, "%s,", t);
        json_str(t, sizeof t, l->handle), n += snprintf(b + n, sizeof b - n, "%s,", t);
        json_str(t, sizeof t, l->url), n += snprintf(b + n, sizeof b - n, "%s]", t);
    }
    snprintf(b + n, sizeof b - n, "]}\n");
    put(b);
}

static void field(char *dst, size_t n, char **s) /* the next "|"-separated field of *s */
{
    char *e = strchr(*s, '|');
    if (e) *e = 0;
    snprintf(dst, n, "%s", *s);
    *s = e ? e + 1 : *s + strlen(*s);
}

static void shot(void) /* the screen as it is, over USB only: "@I row base64" lines, RGB565 big-endian; tools/shot.py makes a PNG */
{
    int w, h;
    uint16_t *px = screen_copy(&w, &h);
    if (!px) { put("@I end\n"); return; }
    static char b[8 + 4 * (480 * 2 / 3 + 1) + 2];
    esp_log_level_set("*", ESP_LOG_NONE); /* past stdout, which also goes to the slow UART; no log line may come in between */
    for (int y = 0; y < h; y++) {
        size_t got = 0;
        int n = snprintf(b, 8, "@I %d ", y);
        mbedtls_base64_encode((unsigned char *)b + n, sizeof b - 2 - (size_t)n, &got, (const unsigned char *)(px + y * w), (size_t)w * 2);
        b[n + got] = '\n';
        size_t all = (size_t)n + got + 1;
        for (size_t at = 0; at < all; at += 256) usb_serial_jtag_write_bytes(b + at, all - at < 256 ? all - at : 256, pdMS_TO_TICKS(500)); /* the buffer is 1 KB */
        if (y % 32 == 0) esp_task_wdt_reset();
    }
    free(px);
    usb_serial_jtag_write_bytes("@I end\n", 7, pdMS_TO_TICKS(500));
    vTaskDelay(pdMS_TO_TICKS(30));
    esp_log_level_set("*", ESP_LOG_INFO);
}

static void command(char *line)
{
    /* a Quick QR link, with spaces in it: link i service|handle|url (an empty url clears it) */
    if (!strncmp(line, "link ", 5)) {
        char *s = line + 5;
        ui_lock();
        int i = atoi(s);
        char *sp = strchr(s, ' ');
        if (i >= 0 && i < PROFILE_LINKS) {
            profile_link_t *l = &profile.link[i];
            s = sp ? sp + 1 : s + strlen(s);
            field(l->service, sizeof l->service, &s), field(l->handle, sizeof l->handle, &s), field(l->url, sizeof l->url, &s);
        }
        profile_changed();
        ui_unlock();
        config();
        return;
    }
    char *arg[20];
    int n = 0;
    for (char *t = strtok(line, " \t\r"); t && n < 20; t = strtok(NULL, " \t\r")) arg[n++] = t;
    if (!n) return;
    const char *c = arg[0];
    int a1 = n > 1 ? atoi(arg[1]) : 0, a2 = n > 2 ? atoi(arg[2]) : 0;
    if (!strcmp(c, "config")) { config(); return; }
    if (!strcmp(c, "pm")) { esp_pm_dump_locks(stdout); return; } /* who keeps the chip awake */
    if (!strcmp(c, "pmu")) { pmu_dump(put); return; } /* the charger: its settings and what it does */
    if (!strcmp(c, "bat")) { if (n > 1 && !strcmp(arg[1], "clear")) batlog_clear(); batlog_dump(put); return; }
    if (!strcmp(c, "time") && n > 1) {
        if (n < 3 || !clock_sure()) clock_set((int64_t)(atof(arg[1]) * 1000), CLOCK_PANEL); /* "auto": only if we do not know it */
        config(); return;
    }
    if (!strcmp(c, "trace")) { trace_dump(put); return; }
    if (!strcmp(c, "clock")) { clock_dump(put); return; }
    if (!strcmp(c, "bonds")) { ble_bonds(put); return; }
    if (!strcmp(c, "games")) { bests(n > 1 && !strcmp(arg[1], "clear")); return; }
    if (!strcmp(c, "restart")) esp_restart();
    if (!strcmp(c, "perf")) { perf_dump(put); return; }
    if (!strcmp(c, "shot")) { shot(); return; }
    if (!strcmp(c, "touch")) { touch_fake(a1, a2, n > 2); return; }
    if (!strcmp(c, "nap") && n > 1) { usb_nap(a1); return; }
    if (!strcmp(c, "weather") && n > 4) {
        int temp = a1, code = a2, hum = n > 3 ? atoi(arg[3]) : 0, wind = n > 4 ? atoi(arg[4]) : 0;
        int nt[4] = {0}, nc[4] = {0}; int hn = 0;
        for (int i = 5; i + 1 < n && hn < 4; i += 2) { nt[hn] = atoi(arg[i]); nc[hn] = atoi(arg[i+1]); hn++; }
        ui_lock(); settings_set_weather(temp, code, hum, wind, nt, nc, hn); ui_unlock();
        config(); return;
    }
    ui_lock();
    if (!strcmp(c, "open") && n > 1) shell_open(arg[1]);
    else if (!strcmp(c, "home")) shell_home();
    else if (!strcmp(c, "btn") && n > 1) shell_button(a1), shell_button_up(a1); /* a press, let go at once */
    else if (!strcmp(c, "update")) shell_updating(); /* the panel flashes next */
    else if (!strcmp(c, "theme") && n > 1) shell_set_theme(a1);
    else if (!strcmp(c, "face") && n > 1) shell_set_face(a1);
    else if (!strcmp(c, "power") && n > 1) shell_set_timeout(a1);
    else if (!strcmp(c, "bright") && n > 1) settings_bright(a1);
    else if (!strcmp(c, "privacy") && n > 1) phone_set_privacy(a1);
    else if (!strcmp(c, "vol") && n > 1) shell_set_volume(a1 < 0 ? 0 : a1 > 100 ? 1.0f : a1 / 100.0f);
    else if (!strcmp(c, "mute") && n > 1) shell_set_mute(a1 != 0);
    else if (!strcmp(c, "goal") && n > 1) step_set_goal(10000);
    else if (!strcmp(c, "alarm") && n > 3) tool_alarm_set(a1, a2, atoi(arg[3]) != 0);
    ui_unlock();
    if (strcmp(c, "config") && strcmp(c, "pm") && strcmp(c, "pmu") && strcmp(c, "bat")) settings_save();
    config();
}

static void debug_task(void *arg)
{
    (void)arg;
    ble_lines = xQueueCreateWithCaps(8, 160, MALLOC_CAP_SPIRAM); /* internal RAM is the scarce one */
    if (!ble_lines) ble_lines = xQueueCreate(8, 160);
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.rx_buffer_size = 512, cfg.tx_buffer_size = 1024;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        /* keep running for BLE commands and status */
    }
    esp_task_wdt_add(NULL);
    static char line[200];
    int len = 0;
    int64_t next_status = 0;
    for (;;) {
        uint8_t buf[64];
        bool usb = usb_serial_jtag_is_connected();
        int r = usb_serial_jtag_read_bytes(buf, sizeof buf, pdMS_TO_TICKS(usb || power_display_on() ? 50 : 1000));
        for (int i = 0; i < r; i++) {
            if (buf[i] == '\n') line[len] = 0, command(line), len = 0;
            else if (len < (int)sizeof line - 1) line[len++] = (char)buf[i];
        }
        if (ble_lines) {
            char bl[160];
            while (xQueueReceive(ble_lines, bl, 0)) command(bl);
        }
        int64_t now = esp_timer_get_time();
        if (now >= next_status && (usb || ble_debug_on())) next_status = now + 1000000, status();
        esp_task_wdt_reset();
    }
}

void debug_start(void) { xTaskCreate(debug_task, "debug", 4096, NULL, 3, NULL); }
