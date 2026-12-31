/* CyberFob OS firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75C.
   The UI (ui/) is the same code as the simulator; this file only wires the board to it. */
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "driver/spi_master.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_commands.h"
#include "esp_lcd_panel_ops.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_pm.h"
#include "driver/usb_serial_jtag.h"
#include "hal/usb_serial_jtag_ll.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "board.h"
#include "battery.h"
#include "clock.h"
#include "charge.h"
#include "shell.h"
#include "slide.h"
#include "theme.h"
#include "phone.h"
#include "profile.h"
#include "mic.h"
#include "sound.h"
#include "power.h"
#include "step.h"
#include "extra.h"

static const char *TAG = "cyberfob";

#define BOOT_GPIO GPIO_NUM_0
#define SAVE_EVERY_S 60

/* the style picked in the Style app, kept across restarts */
static int theme_saved = -1;
static void theme_load(void)
{
    nvs_handle_t h;
    int8_t v;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_i8(h, "theme", &v) == ESP_OK && v >= 0 && v < TH_COUNT) theme_select(v), theme_saved = v;
    nvs_close(h);
}

/* Writing flash stops both cores, so nothing is written on the spot: the sensors task does it, not under ui_lock, when no
   finger is down and nothing moves (or 10 s later at the latest). */
enum { KEEP_SETTINGS = 1, KEEP_PROFILE = 2, KEEP_WEATHER = 4, KEEP_NET = 8 };
static portMUX_TYPE keep_mux = portMUX_INITIALIZER_UNLOCKED;
static int keep_what;
static int64_t keep_since, keep_at;
static void keep_later(int what)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&keep_mux);
    if (!keep_what) keep_since = now;
    keep_what |= what, keep_at = now + 1000000;
    portEXIT_CRITICAL(&keep_mux);
}
void settings_save(void) { keep_later(KEEP_SETTINGS); }
void net_keep_later(void) { keep_later(KEEP_NET); }
static void profile_save(void) { keep_later(KEEP_PROFILE); }
static void privacy_save(int mode) { (void)mode; keep_later(KEEP_SETTINGS); }

static void privacy_load(void)
{
    nvs_handle_t h;
    int8_t v;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_i8(h, "privacy", &v) == ESP_OK) phone_set_privacy(v);
        nvs_close(h);
    }
    phone_on_privacy(privacy_save);
}

/* The owner's settings and profile (the badge, the QR links), kept in NVS: what the panel changes */
static int bright = 80; /* the panel's full brightness, % */
static volatile bool bright_changed; /* the panel task applies it */
int settings_brightness(void) { return bright; }
static void panel_kick(void);
void settings_bright(int pct) { bright = pct < 10 ? 10 : pct > 100 ? 100 : pct, bright_changed = true, panel_kick(); }

typedef struct { int16_t temp, code, hum, wind, ht[4], hc[4], hn; } weather_nvs_t;
static weather_nvs_t weather;

static void keep_now(void)
{
    portENTER_CRITICAL(&keep_mux);
    int what = keep_what;
    keep_what = 0;
    portEXIT_CRITICAL(&keep_mux);
    nvs_handle_t h;
    if (!what || nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    int ah, am;
    bool aon;
    profile_t *pr = what & KEEP_PROFILE ? malloc(sizeof *pr) : NULL;
    ui_lock();
    int privacy = phone_privacy(), face = shell_face(), timeout = shell_timeout(), mute = shell_muted(), theme = theme_index();
    int light = bright, steps = step_count(), best = step_best(), day = step_day_key(), active = step_active();
    float vol = sound_level();
    weather_nvs_t w = weather;
    int64_t weather_from = weather_at();
    tools_keep_t tools;
    tools_keep(&tools);
    tool_alarm_get(&ah, &am, &aon);
    if (pr) *pr = profile;
    ui_unlock();
    if (what & KEEP_SETTINGS) {
        nvs_set_u8(h, "bright", (uint8_t)light);
        nvs_set_i8(h, "privacy", (int8_t)privacy);
        nvs_set_i8(h, "face", (int8_t)face);
        nvs_set_i8(h, "theme", (int8_t)theme);
        nvs_set_i16(h, "timeout", (int16_t)timeout);
        nvs_set_u8(h, "mute", (uint8_t)mute);
        nvs_set_u8(h, "vol", (uint8_t)(vol * 100 + 0.5f));
        nvs_set_i8(h, "alh", (int8_t)ah), nvs_set_i8(h, "alm", (int8_t)am), nvs_set_u8(h, "alon", aon);
        nvs_set_blob(h, "tools", &tools, sizeof tools);
        nvs_set_i32(h, "steps", steps);
        nvs_set_i16(h, "goal", (int16_t)10000);
        nvs_set_i16(h, "best", (int16_t)best);
        nvs_set_i32(h, "day", day);
        nvs_set_i16(h, "active", (int16_t)active);
        nvs_set_i64(h, "epoch", clock_now());
    }
    if (pr) nvs_set_blob(h, "profile", pr, sizeof *pr);
    if (what & KEEP_WEATHER) nvs_set_blob(h, "weather", &w, sizeof w), nvs_set_i64(h, "wx_at", weather_from);
    if (what & KEEP_NET) net_keep(h);
    nvs_commit(h);
    nvs_close(h);
    free(pr);
}

static void weather_load(void)
{
    weather_nvs_t w;
    size_t n = sizeof w;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "weather", &w, &n) == ESP_OK && n == sizeof w) {
        int ht[4], hc[4], hn = w.hn < 0 ? 0 : w.hn > 4 ? 4 : w.hn;
        for (int i = 0; i < hn; i++) ht[i] = w.ht[i], hc[i] = w.hc[i];
        int64_t from = 0;
        nvs_get_i64(h, "wx_at", &from);
        tool_weather_set(w.temp, w.code, w.hum, w.wind, ht, hc, hn);
        weather_set_at(from);
        weather = w;
    }
    nvs_close(h);
}

void settings_set_weather(int temp, int code, int hum, int wind, const int *nt, const int *nc, int n)
{
    tool_weather_set(temp, code, hum, wind, nt, nc, n);
    weather = (weather_nvs_t){.temp = temp, .code = code, .hum = hum, .wind = wind, .hn = n > 4 ? 4 : n};
    for (int i = 0; i < weather.hn; i++) weather.ht[i] = nt ? nt[i] : 0, weather.hc[i] = nc ? nc[i] : 0;
    keep_later(KEEP_WEATHER);
}

void clock_save(int64_t utc)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_i64(h, "epoch", utc) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

static void settings_load(void)
{
    nvs_handle_t h;
    int64_t epoch = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        int8_t face, privacy = phone_privacy(), alh = 7, alm = 0;
        int16_t timeout = shell_timeout(), goal = 10000, best = 0, active = 0;
        uint8_t b, mute = 0, vol = 50, aon = 0;
        int32_t steps = 0, day = 0;
        size_t n = sizeof profile;
        if (nvs_get_u8(h, "bright", &b) == ESP_OK) bright = b < 10 ? 10 : b > 100 ? 100 : b;
        if (nvs_get_i8(h, "privacy", &privacy) == ESP_OK) phone_set_privacy(privacy);
        if (nvs_get_i8(h, "face", &face) == ESP_OK) shell_set_face(face);
        if (nvs_get_i16(h, "timeout", &timeout) == ESP_OK) shell_set_timeout(timeout);
        if (nvs_get_u8(h, "mute", &mute) == ESP_OK) shell_set_mute(mute != 0);
        if (nvs_get_u8(h, "vol", &vol) == ESP_OK && vol <= 100) shell_set_volume(vol / 100.0f);
        if (nvs_get_i32(h, "steps", &steps) == ESP_OK) step_init(steps, 10000);
        if (nvs_get_i16(h, "goal", &goal) == ESP_OK) step_set_goal(goal);
        step_set_goal(10000);
        if (nvs_get_i16(h, "best", &best) == ESP_OK) step_set_best(best);
        if (nvs_get_i16(h, "active", &active) == ESP_OK) step_set_active(active);
        if (nvs_get_i32(h, "day", &day) == ESP_OK) step_set_day_key((int)day);
        if (nvs_get_i8(h, "alh", &alh) == ESP_OK && nvs_get_i8(h, "alm", &alm) == ESP_OK) {
            if (nvs_get_u8(h, "alon", &aon) == ESP_OK) tool_alarm_set(alh, alm, aon != 0); /* from before "tools" */
        }
        tools_keep_t tools = {0};
        size_t tn = sizeof tools;
        if (nvs_get_blob(h, "tools", &tools, &tn) == ESP_OK) tools_restore(&tools);
        nvs_get_i64(h, "epoch", &epoch);
        if (nvs_get_blob(h, "profile", &profile, &n) != ESP_OK || n != sizeof profile) n = 0;
        nvs_close(h);
    }
    clock_start(epoch);
    profile_on_change(profile_save);
}

static void clock_show(void)
{
    int64_t t = clock_now();
    shell_clock_sure(clock_sure());
    shell_time(t, kyiv_offset_min(t));
}

static void theme_keep(void)
{
    if (theme_index() == theme_saved) return;
    theme_saved = theme_index();
    keep_later(KEEP_SETTINGS);
}

/* QMI8658 accelerometer. ponytail: register setup from the datasheet, untested until the board arrives */
#define QMI_WHO_AM_I 0x00 /* reads 0x05 */
#define QMI_CTRL1 0x02    /* 0x40: register auto-increment, little endian */
#define QMI_CTRL2 0x03    /* accel: bits 6..4 range (001 = ±4 g), bits 3..0 rate (0110 = ~117 Hz) */
#define QMI_CTRL3 0x04    /* gyro: bits 6..4 range (101 = ±512 deg/s), bits 3..0 rate, as the accel's */
#define QMI_CTRL7 0x08    /* bit 0: accel enable, bit 1: gyro enable */
#define QMI_AX_L 0x35     /* accel x, y, z, then gyro x, y, z (0x3B): 12 bytes, little endian */
#define QMI_LSB_PER_G 8192.0f
#define QMI_LSB_PER_DPS 64.0f /* at ±512 deg/s */
/* Calibration knob: board axes -> device axes (x right, y toward the top of the screen, z out of the glass).
   Check on the real board: hold it upright facing you, the log must show about (0, +1, 0). */
static const struct { int src; float sign; } AXIS[3] = {{1, -1}, {0, 1}, {2, 1}}; /* sensor turned 90 deg on the board */

static i2c_master_dev_handle_t qmi;
static float stream_rows_per_ms, te_wait_ms, stream_mb_s;
static volatile int frames_sent;
static int64_t render_start;
static float render_ms; /* LVGL's own drawing, without waiting for the panel */ /* frames that reached the panel, for the status line */
static float refr_ms; /* LVGL refresh time, see refr_cb */
static volatile int panel_want = 100, panel_lit = 100; /* the screen: 0 off (asleep), 25 dimmed, 100; the panel task applies it */
/* Wait between polls. Dark, every task wakes on the same grid, so the chip sleeps in one long stretch in between. */
static void nap(uint32_t lit_ms, uint32_t dark_ms)
{
    if (panel_want) { vTaskDelay(pdMS_TO_TICKS(lit_ms)); return; }
    TickType_t step = pdMS_TO_TICKS(dark_ms);
    vTaskDelay(step - xTaskGetTickCount() % step);
}
static struct { int frames, refreshes; float refresh_sum, refresh_max, render_sum; int64_t since; } perf;
static struct { int x, y; bool down, tap; } touch; /* tap: went down since LVGL last looked */
static float refr_worst; /* the slowest refresh since the last status line, ms */
static const char *refr_worst_on = ""; /* the screen it was on */

static esp_err_t qmi_write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(qmi, buf, 2, 50);
}

/* Bring-up helper: list every chip on the shared bus (touch, codec, PMIC, IMU, RTC) */
static void i2c_scan(i2c_master_bus_handle_t bus)
{
    for (uint8_t a = 0x08; a < 0x78; a++)
        if (i2c_master_probe(bus, a, 20) == ESP_OK) ESP_LOGI(TAG, "i2c device at 0x%02X", a);
}

static bool qmi_init(i2c_master_bus_handle_t bus)
{
    for (uint8_t addr = 0x6B; addr >= 0x6A; addr--) {
        if (i2c_master_probe(bus, addr, 20) != ESP_OK) continue;
        i2c_device_config_t cfg = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = 400000};
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &cfg, &qmi));
        uint8_t reg = QMI_WHO_AM_I, id = 0;
        i2c_master_transmit_receive(qmi, &reg, 1, &id, 1, 50);
        ESP_LOGI(TAG, "QMI8658 at 0x%02X, WHO_AM_I=0x%02X (expect 0x05)", addr, id);
        return qmi_write(QMI_CTRL1, 0x40) == ESP_OK && qmi_write(QMI_CTRL2, 0x16) == ESP_OK &&
               qmi_write(QMI_CTRL3, 0x56) == ESP_OK && qmi_write(QMI_CTRL7, 0x01) == ESP_OK;
    }
    ESP_LOGW(TAG, "QMI8658 not found at 0x6A/0x6B, running without motion");
    return false;
}

static void qmi_gyro(bool on) { qmi_write(QMI_CTRL7, on ? 0x03 : 0x01); }

static bool qmi_read(float a[3], float g[3]) /* accel in g, gyro in deg/s, both in device axes (the gyro turns with the chip too) */
{
    uint8_t reg = QMI_AX_L, raw[12];
    if (i2c_master_transmit_receive(qmi, &reg, 1, raw, 12, 50) != ESP_OK) return false;
    float v[6];
    for (int i = 0; i < 6; i++) v[i] = (int16_t)(raw[2 * i] | raw[2 * i + 1] << 8) / (i < 3 ? QMI_LSB_PER_G : QMI_LSB_PER_DPS);
    for (int i = 0; i < 3; i++) a[i] = AXIS[i].sign * v[AXIS[i].src], g[i] = AXIS[i].sign * v[3 + AXIS[i].src];
    return true;
}

/* ---------- AXP2101 power manager (0x34): battery gauge and the PWR key ---------- */
#define AXP_STATUS1 0x00      /* bit 5 VBUS good, bit 3 battery present */
#define AXP_STATUS2 0x01      /* bits 6..5: 01 charging; bits 2..0: the charger's state, see CHG_STATE */
#define AXP_COMMON 0x10       /* bit 0: switch everything off */
#define AXP_INPUT_LIMIT 0x16
#define AXP_GAUGE_CTRL 0x18   /* bit 3: fuel gauge on */
#define AXP_ADC_CTRL 0x30     /* bit 0: battery voltage ADC on */
#define AXP_TS_CTRL 0x50      /* the battery's thermistor */
#define AXP_PRECHARGE 0x61    /* bits 3..0: x 25 mA, below 3 V */
#define AXP_CHARGE_CUR 0x62
#define AXP_CHARGE_END 0x63   /* bits 3..0: x 25 mA, the charge is done below this; bit 4: on */
#define AXP_CHARGE_VOLT 0x64
#define AXP_VOFF 0x24
#define AXP_IRQ_EN2 0x41      /* what may raise a flag in AXP_IRQ_STATUS2 */
#define IRQ_KEY 0x08          /* PWR key short press */
#define IRQ_USB 0xC0          /* VBUS plugged in, pulled out */
#define AXP_IRQ_STATUS2 0x49  /* same bit, write 1 to clear */
#define AXP_BAT_PERCENT 0xA4
#define AXP_VBAT_H 0x34       /* battery voltage, mV: 6 bits here, 8 in the next register */
static i2c_master_dev_handle_t pmu;

static int pmu_get(uint8_t reg)
{
    uint8_t v;
    return i2c_master_transmit_receive(pmu, &reg, 1, &v, 1, 50) == ESP_OK ? v : -1;
}

static void pmu_set(uint8_t reg, uint8_t v)
{
    uint8_t buf[2] = {reg, v};
    i2c_master_transmit(pmu, buf, 2, 50);
}

static bool pmu_init(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t cfg = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x34, .scl_speed_hz = 400000};
    if (!pmu && i2c_master_bus_add_device(bus, &cfg, &pmu) != ESP_OK) return false;
    int g = pmu_get(AXP_GAUGE_CTRL), adc = pmu_get(AXP_ADC_CTRL), irq = pmu_get(AXP_IRQ_EN2);
    if (g < 0) return false;
    pmu_set(AXP_GAUGE_CTRL, (uint8_t)(g | 0x08));
    pmu_set(AXP_ADC_CTRL, (uint8_t)(adc | 0x01));
    pmu_set(AXP_IRQ_EN2, (uint8_t)(irq | IRQ_KEY | IRQ_USB));
    pmu_set(AXP_IRQ_STATUS2, 0xFF); /* forget presses from before we started */
    /* The chip starts with 125 mA for both: a lot for an empty 500 mAh cell, and it ends the charge early. These are the
       board maker's values. The charge current (200 mA) and voltage (4.2 V) are fine as they come. */
    int pre = pmu_get(AXP_PRECHARGE), end = pmu_get(AXP_CHARGE_END);
    if (pre >= 0) pmu_set(AXP_PRECHARGE, (uint8_t)((pre & 0xF0) | 50 / 25));
    if (end >= 0) pmu_set(AXP_CHARGE_END, (uint8_t)((end & 0xF0) | 25 / 25));
    return true;
}

#define CHG_DONE 4
static const char *const CHG_STATE[8] = {"trickle", "precharge", "constant current", "constant voltage", "done", "not charging", "?", "?"};
static struct { int mv, pct, chg; bool charging, usb; } bat = {.pct = -1, .chg = 5}; /* pct: the chip's own gauge */

static void pmu_battery(float dt)
{
    int s1 = pmu_get(AXP_STATUS1), s2 = pmu_get(AXP_STATUS2), pct = pmu_get(AXP_BAT_PERCENT);
    int vh = pmu_get(AXP_VBAT_H), vl = pmu_get(AXP_VBAT_H + 1);
    if (s1 < 0 || s2 < 0 || vh < 0 || vl < 0) return; /* a failed read: keep what we know */
    bool present = s1 & 0x08, charging = ((s2 >> 5) & 0x03) == 0x01;
    bat.pct = present && pct >= 0 && pct <= 100 ? pct : -1, bat.charging = charging, bat.usb = s1 & 0x20, bat.chg = s2 & 0x07;
    bat.mv = present ? (vh & 0x3F) << 8 | vl : 0;
    int state = charging ? BAT_CHARGING : bat.usb && (bat.chg == CHG_DONE || bat.pct == 100) ? BAT_FULL : BAT_NORMAL;
    battery_feed(bat.mv, bat.pct, bat.usb, state, dt);
    shell_battery(battery_percent(), state);
}

/* the charger as it is set up and what it does now, for the "pmu" command and the boot log */
void pmu_dump(void (*out)(const char *))
{
    static const int limit[8] = {100, 500, 900, 1000, 1500, 2000, 0, 0}, volt[8] = {0, 4000, 4100, 4200, 4350, 4400, 0, 0};
    if (!pmu) { out("@P no power chip\n"); return; }
    char b[200];
    int icc = pmu_get(AXP_CHARGE_CUR), cv = pmu_get(AXP_CHARGE_VOLT), in = pmu_get(AXP_INPUT_LIMIT);
    int ma = icc < 0 ? -1 : (icc & 0x1F) <= 8 ? (icc & 0x1F) * 25 : ((icc & 0x1F) - 6) * 100;
    snprintf(b, sizeof b, "@P usb=%d charging=%d charger=\"%s\" mv=%d gauge=%d shown=%d\n", bat.usb, bat.charging,
             CHG_STATE[bat.chg], bat.mv, bat.pct, battery_percent());
    out(b);
    snprintf(b, sizeof b, "@P set: charge %d mA to %d mV, input limit %d mA\n", ma, cv < 0 ? -1 : volt[cv & 7], in < 0 ? -1 : limit[in & 7]);
    out(b);
    int n = snprintf(b, sizeof b, "@P raw:");
    static const uint8_t regs[] = {AXP_STATUS1, AXP_STATUS2, AXP_INPUT_LIMIT, AXP_GAUGE_CTRL, AXP_VOFF, AXP_ADC_CTRL, 0x36, 0x37,
                                   AXP_TS_CTRL, AXP_PRECHARGE, AXP_CHARGE_CUR, AXP_CHARGE_END, AXP_CHARGE_VOLT};
    for (int i = 0; i < (int)sizeof regs; i++) n += snprintf(b + n, sizeof b - n, " %02X=%02X", regs[i], pmu_get(regs[i]) & 0xFF);
    snprintf(b + n, sizeof b - n, "\n");
    out(b);
}

/* ---------- the battery log: a row a minute in flash, to measure what a charge lasts ----------
   Charge it full, unplug, let it run down, plug in and read it with "bat" (the panel saves it as CSV). A ring of
   16-byte rows in the "storage" partition: ~17 h, kept across restarts; the uptime starts
   again at 0 on every boot, so each run is easy to tell apart. */
#define BATLOG_AT (64 * 1024) /* kept where older versions wrote it */
#define BATLOG_SECTORS 4
#define BATLOG_SLOTS (BATLOG_SECTORS * 4096 / 16)
typedef struct { uint32_t seq, up_s; uint16_t mv; uint8_t pct, flags, lit, tag[3]; } batrow_t; /* flags: 1 charging, 2 USB, 4 eco */
_Static_assert(sizeof(batrow_t) == 16, "a flash slot");
#define BATROW_OK(r) ((r).tag[0] == 'P' && (r).tag[1] == 'b' && (r).tag[2] == '1')
static const esp_partition_t *batlog;
static int batlog_next;
static uint32_t batlog_seq;

static void batlog_load(void)
{
    batlog = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (!batlog) return;
    batrow_t r;
    for (int i = 0; i < BATLOG_SLOTS; i++)
        if (esp_partition_read(batlog, BATLOG_AT + i * 16, &r, 16) == ESP_OK && BATROW_OK(r) && r.seq >= batlog_seq)
            batlog_seq = r.seq + 1, batlog_next = (i + 1) % BATLOG_SLOTS;
}

static void batlog_put(int lit_pct)
{
    if (!batlog || bat.pct < 0) return;
    batrow_t r = {batlog_seq++, (uint32_t)(esp_timer_get_time() / 1000000), (uint16_t)bat.mv, (uint8_t)bat.pct,
                  (uint8_t)(bat.charging | bat.usb << 1 | sound_muted() << 2), (uint8_t)lit_pct, {'P', 'b', '1'}};
    if (batlog_next % 256 == 0) esp_partition_erase_range(batlog, BATLOG_AT + batlog_next * 16, 4096);
    esp_partition_write(batlog, BATLOG_AT + batlog_next * 16, &r, 16);
    batlog_next = (batlog_next + 1) % BATLOG_SLOTS;
}

void batlog_dump(void (*out)(const char *))
{
    char b[64];
    batrow_t r;
    for (int k = 0; batlog && k < BATLOG_SLOTS; k++) { /* oldest first: from the slot after the newest, round the ring */
        int i = (batlog_next + k) % BATLOG_SLOTS;
        if (esp_partition_read(batlog, BATLOG_AT + i * 16, &r, 16) != ESP_OK || !BATROW_OK(r)) continue;
        snprintf(b, sizeof b, "@B %lu %lu %u %u %u %u\n", (unsigned long)r.seq, (unsigned long)r.up_s, r.mv, r.pct, r.flags, r.lit);
        out(b);
        if (k % 32 == 31) vTaskDelay(1); /* let the USB drain */
    }
    out("@B end\n");
}

void batlog_clear(void)
{
    if (batlog) esp_partition_erase_range(batlog, BATLOG_AT, BATLOG_SECTORS * 4096);
    batlog_next = 0;
}

static int pmu_events(void) /* IRQ_* since the last call */
{
    int st = pmu_get(AXP_IRQ_STATUS2);
    if (st < 0 || !(st &= IRQ_KEY | IRQ_USB)) return 0;
    pmu_set(AXP_IRQ_STATUS2, (uint8_t)st);
    return st;
}

/* 50 Hz: accelerometer and the BOOT key into the UI, plus a status line every 5 s */
/* While the screen is lit the chip runs flat out (the face needs both cores at 240 MHz); dark, these locks go and
   it drops to 80 MHz and light-sleeps between wakeups, unless something else holds it (Bluetooth between its radio
   events, an open I2S, the USB host on the debug port). */
static esp_pm_lock_handle_t lit_cpu, lit_awake, usb_awake; /* usb: asleep, the chip would miss a computer being plugged in */
static void pm_start(void)
{
    esp_pm_config_t pm = {.max_freq_mhz = 240, .min_freq_mhz = 80, .light_sleep_enable = true};
    esp_err_t e = esp_pm_configure(&pm);
    if (e != ESP_OK) ESP_LOGW(TAG, "power management off: %s", esp_err_to_name(e));
    esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "lit", &lit_cpu);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "lit", &lit_awake);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "usb", &usb_awake);
    esp_pm_lock_acquire(lit_cpu), esp_pm_lock_acquire(lit_awake);
}

/* light sleep isolates every pin (an S3 workaround, not optional); these must hold through it: the panel's and the
   touch's resets (floating, they reset the chips), the panel's select, the amplifier, the I2C pull-ups, the bottom key */
static void pm_keep_pins(void)
{
    const gpio_num_t keep[] = {BSP_LCD_RST, BSP_LCD_TOUCH_RST, BSP_LCD_CS, BSP_POWER_AMP_IO, BSP_I2C_SCL, BSP_I2C_SDA, BOOT_GPIO};
    for (int k = 0; k < sizeof keep / sizeof keep[0]; k++) gpio_sleep_sel_dis(keep[k]);
}

static void pm_lit(bool lit)
{
    if (lit) esp_pm_lock_acquire(lit_cpu), esp_pm_lock_acquire(lit_awake);
    else esp_pm_lock_release(lit_awake), esp_pm_lock_release(lit_cpu);
    ESP_LOGI(TAG, "chip %s", lit ? "awake" : "sleeping between wakeups");
}

/* The battery is empty: say so, save, and switch the board off. Plugging in meanwhile calls it off. */
static void switch_off(void)
{
    ESP_LOGW(TAG, "battery empty at %d mV: switching off", bat.mv);
    pm_lit(true);
    ui_lock();
    charge_empty(true);
    settings_save();
    ui_unlock();
    keep_now();
    panel_want = 100, panel_kick();
    for (int i = 0; i < 20; i++) {
        vTaskDelay(pdMS_TO_TICKS(200));
        int s1 = pmu_get(AXP_STATUS1);
        if (s1 < 0 || !(s1 & 0x20)) continue;
        ui_lock();
        charge_empty(false);
        pmu_battery(0); /* shows the charging screen */
        ui_unlock();
        pm_lit(false);
        return;
    }
    batlog_put(100);
    panel_want = 0, panel_kick();
    vTaskDelay(pdMS_TO_TICKS(300));
    int v = pmu_get(AXP_COMMON);
    if (v >= 0) pmu_set(AXP_COMMON, (uint8_t)(v | 0x01));
    vTaskDelay(pdMS_TO_TICKS(2000));
    ESP_LOGE(TAG, "still on: the power chip did not switch off");
    ui_lock();
    charge_empty(false);
    ui_unlock();
    pm_lit(false);
}

static volatile int64_t nap_until;
void usb_nap(int seconds)
{
    nap_until = esp_timer_get_time() + seconds * 1000000LL;
    usb_serial_jtag_ll_phy_enable_pad(false);
}

static void log_line(const char *s) { ESP_LOGI(TAG, "%.*s", (int)strcspn(s, "\n"), s); }

static void sensors_task(void *arg)
{
    bool imu = qmi_init(bsp_i2c_get_handle());
    bool power = pmu_init(bsp_i2c_get_handle());
    if (!power) ESP_LOGW(TAG, "AXP2101 not answering: no battery level, no PWR key");
    else pmu_dump(log_line);
    int64_t last_tick = 0, last_bat = 0, next_off = 0, usb_moved = 0, last_batlog = esp_timer_get_time();
    int lit = 0, ticks = 0;
    bool ble_slow = false, lit_held = true, usb_held = false, gyro = false;
    batlog_load();
    gpio_config_t io = {.pin_bit_mask = 1ULL << BOOT_GPIO, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&io);
    int64_t last = esp_timer_get_time(), last_log = last, last_save = last;
    int boot_prev = 1, last_day = -1;
    float mic_peak = 0;
    for (;;) {
        nap(gyro ? 10 : 20, 50); /* the pointer follows the hand: twice as often */
        int64_t now = esp_timer_get_time();
        float dt = (now - last) / 1e6f, a[3], g[3];
        last = now;
        int boot = gpio_get_level(BOOT_GPIO);
        bool have_a = imu && qmi_read(a, g), pwr;
        if (!power && now - last_bat > 3000000) last_bat = now, power = pmu_init(bsp_i2c_get_handle()); /* without it: no battery level, no top key */
        int ev = power ? pmu_events() : 0;
        pwr = ev & IRQ_KEY;
        if (ev & IRQ_USB) usb_moved = now; /* look often for a while: the charger takes a moment to start */

        ui_lock();
        if (have_a) shell_imu(a[0], a[1], a[2], dt), shell_gyro(g[0], g[1], g[2], dt);
        if (mic_db() > mic_peak) mic_peak = mic_db();
        clock_show();
        if (now - last_tick > 1000000) last_tick = now, clock_tick();
        /* a new local day: archive yesterday and reset today's counter */
        time_t lt = (time_t)shell_local_time();
        struct tm tm;
        gmtime_r(&lt, &tm);
        int day_key = (tm.tm_year + 1900) * 1000 + tm.tm_yday;
        if (last_day >= 0 && tm.tm_yday != last_day) { step_sync_day(day_key); settings_save(); }
        else step_sync_day(day_key);
        last_day = tm.tm_yday;
        if (now - last_save > (panel_want ? 1 : 10) * SAVE_EVERY_S * 1000000LL) last_save = now, settings_save();
        /* the bottom key is GPIO 0; the top one reaches us as the AXP2101's short-press interrupt
           (a long press is the PMU's own power off) */
        if (boot_prev && !boot) shell_button(FOB_BTN_BOOT);
        if (!boot_prev && boot) shell_button_up(FOB_BTN_BOOT); /* let go: the remote scrolls while it is held */
        if (pwr) shell_button(FOB_BTN_PWR);
        int64_t every = usb_moved && now - usb_moved < 5000000 ? 300000 : panel_want ? 2000000 : 5000000;
        if (power && now - last_bat > every) pmu_battery((now - last_bat) / 1e6f), last_bat = now;
        theme_keep();
        int want = power_display_level();
        bool gyro_want = shell_wants_gyro();
        static int64_t net_asked;
        if (want > 0 && now - net_asked > 5000000 && now > 20000000 && (bat.usb || bat.pct > 10)) net_asked = now, net_poll();
        bool dark = !want;
        static bool rang;
        if (sound_forced() != rang) rang = !rang, trace("ring", rang);
        ui_unlock();
        boot_prev = boot;
        if (dark != ble_slow) ble_slow = dark, ble_dark(dark), trace(dark ? "dark" : "lit", bat.pct);
        if (keep_what && now > keep_at && ((!touch.down && !slide_moving()) || now > keep_since + 10000000)) keep_now();
        if (lit_held != (want > 0)) lit_held = want > 0, pm_lit(lit_held);
        if (want != panel_want) panel_want = want, panel_kick();
        bool on_usb = (bat.usb || usb_serial_jtag_is_connected()) && now > nap_until;
        if (nap_until && now > nap_until) nap_until = 0, usb_serial_jtag_ll_phy_enable_pad(true);
        if (on_usb != usb_held) {
            usb_held = on_usb;
            if (usb_held) esp_pm_lock_acquire(usb_awake);
            else esp_pm_lock_release(usb_awake);
        }
        if (imu && gyro_want != gyro) gyro = gyro_want, qmi_gyro(gyro);
        if (battery_empty() && now > next_off) switch_off(), next_off = esp_timer_get_time() + 60000000;
        lit += panel_want > 0, ticks++;
        if (now - last_batlog > 60000000) last_batlog = now, batlog_put(lit * 100 / ticks), lit = ticks = 0;

        if (now - last_log > 5000000 && (panel_want || bat.usb)) {
            last_log = now;
            ESP_LOGI(TAG, "screen %s face=%d theme=%d steps=%d/%d refresh=%.1f ms accel=(%.2f %.2f %.2f) free psram=%u internal=%u",
                     shell_where(), shell_face(), theme_index(), step_count(), step_goal(), refr_ms, have_a ? a[0] : 0,
                     have_a ? a[1] : 0, have_a ? a[2] : 0, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
            ESP_LOGI(TAG, "battery %s (gauge %d%%) %d mV%s, charger: %s, brightness %d%%, %s", shell_battery_text(), bat.pct, bat.mv,
                     bat.usb ? ", USB" : "", CHG_STATE[bat.chg], bright, power_asleep() ? "asleep" : "awake");
            ESP_LOGI(TAG, "screen %s: %d frames/s to the panel, render %.1f ms", shell_where(), frames_sent / 5, render_ms);
            frames_sent = 0;
            ESP_LOGI(TAG, "panel: TE wait %.1f ms (in parallel), stream %.0f rows/ms (%.1f MB/s)", te_wait_ms, stream_rows_per_ms, stream_mb_s);
            /* the averages above hide a single slow frame: the worst of the last 5 s, and what was on */
            ESP_LOGI(TAG, "worst in 5 s: refresh %.0f ms (%s)", refr_worst, refr_worst_on);
            refr_worst = 0;
            if (mic_on()) ESP_LOGI(TAG, "mic: %.0f dB, loudest %.0f dB in 5 s", mic_db(), mic_peak);
            mic_peak = 0;
        }
    }
}

/* The quiet UI chimes through the ES8311 codec: the task sleeps instead of streaming silence. */
#define AUDIO_RATE 16000
#define MIC_GAIN_DB 24 /* ui/mic.c's MIC_SPL_OFFSET assumes this */

/* The board support leaves the receive half of the I2S running, and opening the microphone alone leaves the send half
   running. Either one keeps the chip out of light sleep for good. A microphone open and close stops the first; the
   speaker's own open and close (this flag asks for one) stops the second. */
static volatile bool i2s_release;

/* the ES7210 microphones on the same I2S as the speaker (so the same rate): 20 ms at a time into the meter */
static void mic_task(void *arg)
{
    esp_codec_dev_handle_t mic = bsp_audio_codec_microphone_init();
    esp_codec_dev_sample_info_t fs = {.sample_rate = AUDIO_RATE, .channel = 1, .bits_per_sample = 16};
    if (!mic) {
        ESP_LOGW(TAG, "microphone init failed: no noise meter");
        vTaskDeleteWithCaps(NULL);
    }
    static int16_t buf[AUDIO_RATE / 50];
    bool open = false;
    if (esp_codec_dev_open(mic, &fs) == ESP_CODEC_DEV_OK) esp_codec_dev_close(mic);
    i2s_release = true;
    for (int k = 0;; k++) {
        if (!open || k % 25 == 0) { /* twice a second: does anyone listen? (the noise meter) */
            ui_lock();
            bool want = power_display_on() && !strcmp(shell_where(), "noise");
            ui_unlock();
            if (want != open) {
                if (want) {
                    if (esp_codec_dev_open(mic, &fs) == ESP_CODEC_DEV_OK) {
                        esp_codec_dev_set_in_gain(mic, MIC_GAIN_DB);
                        open = true;
                    }
                } else {
                    esp_codec_dev_close(mic);
                    i2s_release = true;
                    mic_stop();
                    open = false;
                }
                ESP_LOGI(TAG, "microphone %s", open ? "on" : "off");
            }
        }
        if (!open) { nap(250, 1000); continue; }
        if (esp_codec_dev_read(mic, buf, sizeof buf) == ESP_CODEC_DEV_OK) mic_feed(buf, AUDIO_RATE / 50, AUDIO_RATE);
        else vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static void audio_task(void *arg)
{
    esp_codec_dev_handle_t spk = bsp_audio_codec_speaker_init();
    if (!spk) {
        ESP_LOGW(TAG, "speaker init failed: no UI sounds");
        vTaskDeleteWithCaps(NULL);
    }
    esp_codec_dev_sample_info_t fs = {.sample_rate = AUDIO_RATE, .channel = 1, .bits_per_sample = 16};
    /* open once quietly to set up the shared I2S, then close until a sound is actually needed */
    if (esp_codec_dev_open(spk, &fs) == ESP_CODEC_DEV_OK) {
        esp_codec_dev_set_out_vol(spk, 0);
        static int16_t zero[256];
        memset(zero, 0, sizeof zero);
        for (int i = 0; i < 4; i++) esp_codec_dev_write(spk, zero, sizeof zero);
        esp_codec_dev_close(spk);
    }
    xTaskCreateWithCaps(mic_task, "mic", 3072, NULL, 4, NULL, MALLOC_CAP_SPIRAM); /* after the speaker: it set up the I2S both share */
    static int16_t buf[256];
    bool open = false;
    for (;;) {
        if (!sound_busy() && !(i2s_release && !open)) {
            if (open) {
                memset(buf, 0, sizeof buf);
                esp_codec_dev_write(spk, buf, sizeof buf);
                esp_codec_dev_close(spk);
                open = false;
            }
            nap(20, 100);
            continue;
        }
        if (!open) {
            i2s_release = false;
            if (esp_codec_dev_open(spk, &fs) != ESP_CODEC_DEV_OK) {
                vTaskDelay(pdMS_TO_TICKS(50));
                continue;
            }
            open = true;
        }
        int vol = sound_forced() ? 100 : (int)(sound_volume() * 100.0f + 0.5f);
        if (vol < 0) vol = 0;
        if (vol > 100) vol = 100;
        esp_codec_dev_set_out_vol(spk, vol);
        sound_render(buf, 256);
        esp_codec_dev_write(spk, buf, sizeof buf);
    }
}

/* ---------- the display: our own LVGL port, synced to the panel's scan ----------
   The panel's TE (tearing effect) pulse is wired to GPIO 13 (found by probing: 60 Hz, high in vertical blanking);
   the BSP does not use it. LVGL draws only what changed into a full frame buffer in PSRAM (direct mode). When a
   frame is done the changed rows wait for TE and then stream to the panel without a pause, byte-swapped through two
   internal DMA bounce buffers at 80 MHz QSPI: faster than the scan, so the scan, starting right behind us, never
   overtakes a half-sent eye. LVGL draws byte-swapped, so the rows go straight from the frame. */
#define LCD_TE_GPIO 13
#define LCD_QSPI_HZ (80 * 1000 * 1000)
#define LCD_W BSP_LCD_H_RES
#define LCD_H BSP_LCD_V_RES
#define LCD_CHUNK 8192 /* rows go out in chunks this big through two internal DMA buffers (12 KB: barely faster) */
#define LCD_QUEUE 3     /* SPI transactions in flight (the two chunks and the window commands) */
static esp_lcd_panel_io_handle_t lcd_io;
static esp_lcd_panel_handle_t lcd_panel;
static esp_lcd_touch_handle_t lcd_touch;
static SemaphoreHandle_t te_sem, chunk_free, ui_mutex, stream_req, flushed;
static uint8_t *chunk_buf[2]; /* internal DMA buffers the rows go out through, allocated once */
static lv_area_t box, dirty = {0, LCD_H, LCD_W - 1, -1}; /* the rows to send, the rows changed so far */
static const uint16_t *frame;
static uint16_t *fb; /* the whole screen as LVGL drew it */
static volatile bool frame_ready;
static lv_display_t *disp_flushing;
static portMUX_TYPE slide_mux = portMUX_INITIALIZER_UNLOCKED;
static slide_frame_t slide_next; /* the newest frame of a motion; one that comes too early replaces the one before */
static volatile bool slide_ready, slide_busy;
/* stream_rows_per_ms must stay well above the scan's ~28 rows/ms */

void ui_lock(void) { xSemaphoreTakeRecursive(ui_mutex, portMAX_DELAY); }
void ui_unlock(void) { xSemaphoreGiveRecursive(ui_mutex); }

static void brightness(int percent) /* the CO5300's 0x51, as the BSP sends it */
{
    uint8_t v = (uint8_t)(percent * 255 / 100);
    esp_lcd_panel_io_tx_param(lcd_io, 0x02 << 24 | 0x51 << 8, &v, 1);
}

static void IRAM_ATTR te_isr(void *arg)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(te_sem, &woken);
    if (woken) portYIELD_FROM_ISR();
}

static bool IRAM_ATTR chunk_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *ev, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(chunk_free, &woken);
    return woken == pdTRUE;
}

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    /* direct mode, drawn byte-swapped as the panel wants it: px is the whole frame. Collect the changed rows and,
       when the frame is complete, hand them to the panel task; LVGL may not draw into the frame again until they
       are out (flush_ready comes from there), but the face can render the next frame meanwhile. */
    if (a->y1 < dirty.y1) dirty.y1 = a->y1;
    if (a->y2 > dirty.y2) dirty.y2 = a->y2;
    if (!lv_display_flush_is_last(d)) { lv_display_flush_ready(d); return; }
    render_ms += ((esp_timer_get_time() - render_start) / 1000.0f - render_ms) * 0.1f;
    box = (lv_area_t){0, dirty.y1 & ~1, LCD_W - 1, dirty.y2 | 1}; /* whole rows: contiguous in the frame */
    if (box.y2 >= LCD_H) box.y2 = LCD_H - 1;
    dirty = (lv_area_t){0, LCD_H, LCD_W - 1, -1};
    frame = (const uint16_t *)px, disp_flushing = d;
    xSemaphoreTake(flushed, 0); /* a "done" left over from a flush nobody waited for */
    frame_ready = true;
    xSemaphoreGive(stream_req);
}

static void panel_kick(void) { if (stream_req) xSemaphoreGive(stream_req); }

/* One address window for the rows, then the pixels in chunks: copied from the PSRAM frame into one internal
   buffer while the other goes out by DMA (RAMWR, then "memory write continue"). No allocation per frame: the SPI
   driver's own bounce buffers came from the little internal RAM left with BLE on and slowed the stream. */
static void rows_out(int y1, int y2, const uint16_t *src, const slide_frame_t *slide)
{
    const int x1 = 6, x2 = LCD_W - 1 + 6; /* the panel's column offset, as the BSP sets it */
    uint8_t ca[4] = {x1 >> 8, x1 & 0xFF, x2 >> 8, x2 & 0xFF}, ra[4] = {y1 >> 8, y1 & 0xFF, y2 >> 8, y2 & 0xFF};
    esp_lcd_panel_io_tx_param(lcd_io, 0x02 << 24 | 0x2A << 8, ca, 4);
    esp_lcd_panel_io_tx_param(lcd_io, 0x02 << 24 | 0x2B << 8, ra, 4);
    const size_t row = LCD_W * 2, chunk = slide ? LCD_CHUNK / row * row : LCD_CHUNK;
    size_t total = (size_t)(y2 - y1 + 1) * row, off = 0;
    for (int n = 0; off < total; n ^= 1) {
        size_t len = total - off < chunk ? total - off : chunk;
        if (xSemaphoreTake(chunk_free, pdMS_TO_TICKS(100)) != pdTRUE) break; /* a lost frame beats a frozen screen */
        if (slide) slide_rows(slide, y1 + (int)(off / row), (int)(len / row), (uint16_t *)chunk_buf[n]);
        else memcpy(chunk_buf[n], (const uint8_t *)src + off, len);
        esp_lcd_panel_io_tx_color(lcd_io, 0x32 << 24 | (off ? 0x3C : 0x2C) << 8, chunk_buf[n], len);
        off += len;
    }
    for (int k = 0; k < 2; k++) xSemaphoreTake(chunk_free, pdMS_TO_TICKS(100)); /* all out */
    for (int k = 0; k < 2; k++) xSemaphoreGive(chunk_free);
}

/* sends the changed rows: on the next blanking, in one go (one address window, the SPI driver streams the rest).
   Above LVGL's priority so it starts the moment the pulse comes. (Pausing the face meanwhile was tried: the stream
   got no faster, the face 8 ms slower.) */
#define PANEL_SETTLE_MS 120 /* the CO5300 needs this long after going to sleep or waking up */
static void panel_power(bool on)
{
    static int64_t changed;
    int64_t wait = PANEL_SETTLE_MS - (esp_timer_get_time() - changed) / 1000;
    if (changed && wait > 0) vTaskDelay(pdMS_TO_TICKS(wait));
    if (on) {
        esp_lcd_panel_io_tx_param(lcd_io, 0x02 << 24 | LCD_CMD_SLPOUT << 8, NULL, 0);
        vTaskDelay(pdMS_TO_TICKS(PANEL_SETTLE_MS));
        rows_out(0, LCD_H - 1, fb, NULL); /* nothing was sent while it slept */
        esp_lcd_panel_disp_on_off(lcd_panel, true);
    } else {
        brightness(0);
        esp_lcd_panel_disp_on_off(lcd_panel, false);
        esp_lcd_panel_io_tx_param(lcd_io, 0x02 << 24 | LCD_CMD_SLPIN << 8, NULL, 0);
    }
    changed = esp_timer_get_time();
}

static int64_t blanking(void) /* waits for it, returns when it came */
{
    int64_t t0 = esp_timer_get_time();
    xSemaphoreTake(te_sem, 0);                 /* an old pulse does not count */
    xSemaphoreTake(te_sem, pdMS_TO_TICKS(25)); /* go on regardless if TE ever stops */
    int64_t t1 = esp_timer_get_time();
    te_wait_ms += ((t1 - t0) / 1000.0f - te_wait_ms) * 0.1f;
    return t1;
}

static void slide_out(void)
{
    while (slide_ready) {
        blanking();
        portENTER_CRITICAL(&slide_mux);
        slide_frame_t f = slide_next;
        bool go = slide_ready;
        slide_busy = go, slide_ready = false;
        portEXIT_CRITICAL(&slide_mux);
        if (!go) break;
        if (panel_lit) rows_out(0, LCD_H - 1, NULL, &f), frames_sent++, perf.frames++;
        slide_busy = false;
    }
}

static void slide_show(const slide_frame_t *f)
{
    portENTER_CRITICAL(&slide_mux);
    if (f) slide_next = *f;
    slide_ready = f != NULL;
    portEXIT_CRITICAL(&slide_mux);
    if (f) panel_kick();
    else while (slide_busy) vTaskDelay(1);
}

static void panel_task(void *arg)
{
    int shown = -1;
    for (;;) {
        xSemaphoreTake(stream_req, portMAX_DELAY);
        int light = power_light(bright); /* the flashlight's first and last frames change it */
        if (panel_want != panel_lit || bright_changed || light != shown) { /* on or off: from here, so nothing else talks to the panel meanwhile */
            bright_changed = false, shown = light;
            int was = panel_lit;
            panel_lit = panel_want;
            if (!panel_lit != !was) panel_power(panel_lit);
            if (panel_lit) brightness(light * panel_lit / 100);
            ESP_LOGI(TAG, "screen %s", !panel_lit ? "off" : panel_lit < 100 ? "dimmed" : "on");
        }
        if (!frame_ready) { slide_out(); continue; }
        frame_ready = false;
        if (!panel_lit) { /* asleep: the frame stays in fb and goes out on waking */
            lv_display_flush_ready(disp_flushing);
            xSemaphoreGive(flushed);
            continue;
        }
        int64_t t1 = blanking();
        lv_area_t r = box;
        frames_sent++, perf.frames++;
        rows_out(r.y1, r.y2, frame + r.y1 * LCD_W, NULL);
        int64_t t2 = esp_timer_get_time();
        lv_display_flush_ready(disp_flushing);
        xSemaphoreGive(flushed);
        if (t2 > t1) stream_rows_per_ms += ((r.y2 - r.y1 + 1) * 1000.0f / (t2 - t1) - stream_rows_per_ms) * 0.1f;
        if (t2 > t1) stream_mb_s += ((float)LCD_W * (r.y2 - r.y1 + 1) * 2 / (t2 - t1) - stream_mb_s) * 0.1f;
        slide_out();
    }
}

/* LVGL waits for a flush by spinning unless given this: block instead, and leave core 0 to the face and BLE */
static void flush_wait(lv_display_t *d)
{
    (void)d;
    xSemaphoreTake(flushed, pdMS_TO_TICKS(200)); /* given by the panel task right after flush_ready */
}

/* a pretend finger over USB, to time the same swipes before and after a change (tools/bench.py) */
static volatile struct { int x, y; bool on, down; } fake;
void touch_fake(int x, int y, bool down) { fake.x = x, fake.y = y, fake.down = down, fake.on = true; }

uint16_t *screen_copy(int *w, int *h)
{
    uint16_t *px = heap_caps_malloc(LCD_W * LCD_H * 2, MALLOC_CAP_SPIRAM);
    if (!px) return NULL;
    ui_lock();
    memcpy(px, fb, LCD_W * LCD_H * 2);
    ui_unlock();
    *w = LCD_W, *h = LCD_H;
    return px;
}

void perf_dump(void (*out)(const char *)) /* since the last call */
{
    char b[160];
    ui_lock();
    float s = (esp_timer_get_time() - perf.since) / 1e6f;
    int n = perf.refreshes ? perf.refreshes : 1;
    snprintf(b, sizeof b, "@F %s fps=%.1f refresh=%.1f worst=%.0f render=%.1f internal=%u\n", shell_where(), perf.frames / s,
             perf.refresh_sum / n, perf.refresh_max, perf.render_sum / n, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    perf = (typeof(perf)){.since = esp_timer_get_time()};
    ui_unlock();
    out(b);
}

/* The touch chip pulls its line low when it has news: a task of its own reads it then, so a slow or failed read never
   holds up the drawing, and a quick tap is not lost while a frame is being drawn. */
static TaskHandle_t touch_task_h, lvgl_task_h;
static portMUX_TYPE touch_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t touch_irqs;

static void IRAM_ATTR touch_isr(esp_lcd_touch_handle_t tp)
{
    (void)tp;
    BaseType_t woken = pdFALSE;
    touch_irqs++;
    vTaskNotifyGiveFromISR(touch_task_h, &woken);
    if (woken) portYIELD_FROM_ISR();
}

static void touch_task(void *arg)
{
    for (;;) {
        /* the line only tells of news: keep asking while a finger is down, and now and then in case one is missed */
        if (!panel_want) nap(0, 50);
        else ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(touch.down || !touch_irqs ? 16 : 60));
        esp_lcd_touch_point_data_t p;
        uint8_t n = 0;
        esp_lcd_touch_read_data(lcd_touch);
        esp_lcd_touch_get_data(lcd_touch, &p, &n, 1);
        if (fake.on) p.x = fake.x, p.y = fake.y, n = fake.down, fake.on = fake.down;
        portENTER_CRITICAL(&touch_mux);
        bool news = n ? !touch.down || touch.x != p.x || touch.y != p.y : touch.down;
        if (n) touch.x = p.x, touch.y = p.y, touch.tap |= !touch.down;
        touch.down = n > 0;
        portEXIT_CRITICAL(&touch_mux);
        if (news) xTaskNotifyGive(lvgl_task_h);
    }
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    portENTER_CRITICAL(&touch_mux);
    data->point.x = touch.x, data->point.y = touch.y;
    bool down = touch.down || touch.tap;
    touch.tap = false;
    portEXIT_CRITICAL(&touch_mux);
    static bool swallow;
    if (down) {
        if (!power_display_on()) { power_wake(); swallow = true; }
        else power_touch();
    }
    if (swallow && !down) swallow = false; /* swallowed until the wake finger lifts */
    data->state = down && !swallow ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static lv_indev_t *finger;
static void lvgl_task(void *arg)
{
    for (;;) {
        ui_lock();
        uint32_t wait = lv_timer_handler();
        ui_unlock();
        wait = pdMS_TO_TICKS(wait < 1 ? 1 : wait > 10 ? 10 : wait);
        if (!panel_want) wait = pdMS_TO_TICKS(50) - xTaskGetTickCount() % pdMS_TO_TICKS(50); /* dark: see nap() */
        if (!ulTaskNotifyTake(pdTRUE, wait)) continue;
        ui_lock();
        lv_indev_read(finger); /* the finger moved: do not wait for LVGL's next look */
        ui_unlock();
    }
}

static lv_display_t *display_start(void)
{
    /* the panel as bsp_display_new() sets it up, but at 80 MHz instead of 40 */
    const co5300_lcd_init_cmd_t init[] = { /* used during esp_lcd_panel_init only */
        {0xFE, (uint8_t[]){0x20}, 1, 0}, {0x19, (uint8_t[]){0x10}, 1, 0}, {0x1C, (uint8_t[]){0xA0}, 1, 0},
        {0xFE, (uint8_t[]){0x00}, 1, 0}, {0xC4, (uint8_t[]){0x80}, 1, 0}, {0x3A, (uint8_t[]){0x55}, 1, 0},
        {0x35, (uint8_t[]){0x00}, 1, 0}, /* TE on: the pulse on GPIO 13 */
        {0x53, (uint8_t[]){0x20}, 1, 0}, {0x51, (uint8_t[]){0xFF}, 1, 0}, {0x63, (uint8_t[]){0xFF}, 1, 0},
        {0x2A, (uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0}, {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 600},
        {0x11, NULL, 0, 600}, {0x29, NULL, 0, 0},
    };
    const spi_bus_config_t bus = CO5300_PANEL_BUS_QSPI_CONFIG(BSP_LCD_PCLK, BSP_LCD_DATA0, BSP_LCD_DATA1, BSP_LCD_DATA2, BSP_LCD_DATA3,
                                                              LCD_CHUNK);
    ESP_ERROR_CHECK(spi_bus_initialize(BSP_LCD_SPI_NUM, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t io_cfg = CO5300_PANEL_IO_QSPI_CONFIG(BSP_LCD_CS, chunk_sent, NULL);
    io_cfg.pclk_hz = LCD_QSPI_HZ;
    io_cfg.trans_queue_depth = LCD_QUEUE;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_NUM, &io_cfg, &lcd_io));
    co5300_vendor_config_t vendor = {.init_cmds = init, .init_cmds_size = sizeof init / sizeof init[0], .flags = {.use_qspi_interface = 1}};
    const esp_lcd_panel_dev_config_t pcfg = {.reset_gpio_num = BSP_LCD_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
                                             .bits_per_pixel = BSP_LCD_BITS_PER_PIXEL, .vendor_config = &vendor};
    ESP_ERROR_CHECK(esp_lcd_new_panel_co5300(lcd_io, &pcfg, &lcd_panel));
    esp_lcd_panel_set_gap(lcd_panel, 0x06, 0);
    esp_lcd_panel_reset(lcd_panel);
    esp_lcd_panel_init(lcd_panel);
    esp_lcd_panel_disp_on_off(lcd_panel, true);

    te_sem = xSemaphoreCreateBinary();
    chunk_free = xSemaphoreCreateCounting(2, 2);
    for (int k = 0; k < 2; k++) chunk_buf[k] = heap_caps_malloc(LCD_CHUNK, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(chunk_buf[0] && chunk_buf[1]);
    stream_req = xSemaphoreCreateBinary();
    flushed = xSemaphoreCreateBinary();
    ui_mutex = xSemaphoreCreateRecursiveMutex();
    gpio_config_t te = {.pin_bit_mask = 1ULL << LCD_TE_GPIO, .mode = GPIO_MODE_INPUT, .intr_type = GPIO_INTR_POSEDGE};
    gpio_config(&te);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(LCD_TE_GPIO, te_isr, NULL);

    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_display_t *disp = lv_display_create(LCD_W, LCD_H);
    size_t fb_size = LCD_W * LCD_H * 2;
    fb = heap_caps_aligned_alloc(64, fb_size, MALLOC_CAP_SPIRAM);
    assert(fb);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565_SWAPPED); /* big-endian, as the panel takes it */
    lv_display_set_buffers(disp, fb, NULL, fb_size, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_display_set_flush_wait_cb(disp, flush_wait);

    bsp_display_cfg_t tcfg = {.touch_flags = {.swap_xy = 0, .mirror_x = 1, .mirror_y = 1}};
    ESP_ERROR_CHECK(bsp_touch_new(&tcfg, &lcd_touch));
    lv_indev_t *indev = finger = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);
    lv_indev_set_scroll_throw(indev, 35);
    lv_indev_set_scroll_limit(indev, 8);
    xTaskCreatePinnedToCore(panel_task, "panel", 4096, NULL, 7, NULL, 0);
    return disp;
}

/* how long LVGL spends on a refresh (render + flush to the panel), averaged, for the status line */
static int64_t refr_start;
static void refr_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) { render_start = esp_timer_get_time(); return; }
    if (lv_event_get_code(e) == LV_EVENT_REFR_START) refr_start = esp_timer_get_time();
    else {
        float ms = (esp_timer_get_time() - refr_start) / 1000.0f;
        refr_ms += (ms - refr_ms) * 0.1f;
        if (ms > refr_worst) refr_worst = ms, refr_worst_on = shell_where();
        if (render_start > refr_start) {
            perf.refreshes++, perf.refresh_sum += ms, perf.render_sum += (esp_timer_get_time() - render_start) / 1000.0f;
            if (ms > perf.refresh_max) perf.refresh_max = ms;
        }
    }
}

void app_main(void)
{
    pm_start();
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    lv_display_t *disp = display_start();
    brightness(bright);
    pm_keep_pins(); /* after the drivers set them up */
    i2c_scan(bsp_i2c_get_handle());

    ui_lock();
    lv_rand_set_seed(esp_random());
    theme_load(); /* before the UI is built in it */
    privacy_load();
    lv_display_add_event_cb(disp, refr_cb, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(disp, refr_cb, LV_EVENT_REFR_READY, NULL);
    lv_display_add_event_cb(disp, refr_cb, LV_EVENT_RENDER_START, NULL);
    slide_on_show(slide_show);
    shell_create();
    settings_load(); /* the saved face, timeout, volume, alarm and steps go in after the UI exists */
    weather_load();
    tool_settings_brightness(bright);
    tools_on_brightness(settings_bright);
    tools_on_save(settings_save);
    clock_show();
    ui_unlock();
    xTaskCreatePinnedToCore(lvgl_task, "lvgl", 8192, NULL, 6, &lvgl_task_h, 0); /* core 0 */
    xTaskCreatePinnedToCore(touch_task, "touch", 3072, NULL, 7, &touch_task_h, 0);
    esp_lcd_touch_register_interrupt_callback(lcd_touch, touch_isr);

    sound_init(AUDIO_RATE);
    xTaskCreate(sensors_task, "sensors", 5120, NULL, 5, NULL);
    xTaskCreateWithCaps(audio_task, "audio", 4096, NULL, 6, NULL, MALLOC_CAP_SPIRAM); /* these two never write flash */
    ble_start();
    net_start();
    debug_start();
}
