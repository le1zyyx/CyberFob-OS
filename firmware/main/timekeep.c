/* The wall clock. The board has no clock chip, so the ESP32's own always-on counter carries the time over restarts and
   the iPhone corrects it. Only a real power-off loses it: then the last saved time shows, marked as not sure. */
#include "board.h"
#include "clock.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "shell.h"
#include "soc/rtc.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "clock";

#define MAGIC 0x54494D32
#define YEAR_2025 1735689600LL
#define SYNCS 48
typedef struct { uint32_t at, since; int32_t err_ms; uint8_t src; } sync_t; /* when, seconds since the one before, how far off we were */
static RTC_NOINIT_ATTR struct {
    uint32_t magic, inverse;
    int64_t utc_us;  /* the time at that count of the always-on counter */
    uint64_t ticks;
    int64_t synced;  /* the last exact time we got, 0 = none since power came on */
    uint32_t restarts;
    int64_t slept_us; /* in light sleep, since power came on */
    int n;
    sync_t log[SYNCS];
} keep;
static SemaphoreHandle_t lock;

static int64_t now_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec * 1000000 + tv.tv_usec;
}

static void put_us(int64_t us)
{
    struct timeval tv = {.tv_sec = (time_t)(us / 1000000), .tv_usec = (suseconds_t)(us % 1000000)};
    settimeofday(&tv, NULL);
}

static void anchor(void) { keep.ticks = rtc_time_get(), keep.utc_us = now_us(); }

static IRAM_ATTR esp_err_t slept(int64_t us, void *arg) { (void)arg; keep.slept_us += us; return ESP_OK; }

void clock_start(int64_t saved)
{
    esp_pm_sleep_cbs_register_config_t cbs = {.exit_cb = slept};
    esp_pm_light_sleep_register_cbs(&cbs);
    lock = xSemaphoreCreateMutex();
    if (keep.magic == MAGIC && keep.inverse == ~MAGIC && keep.utc_us > YEAR_2025 * 1000000 && rtc_time_get() >= keep.ticks) {
        int64_t gone = (int64_t)rtc_time_slowclk_to_us(rtc_time_get() - keep.ticks, esp_clk_slowclk_cal_get());
        put_us(keep.utc_us + gone);
        keep.restarts++;
        ESP_LOGI(TAG, "kept over the restart, %lld ms went by", gone / 1000);
    } else {
        memset(&keep, 0, sizeof keep);
        keep.magic = MAGIC, keep.inverse = ~MAGIC;
        put_us((saved > YEAR_2025 ? saved : YEAR_2025) * 1000000);
        ESP_LOGW(TAG, "the power was off: the saved time is a guess until a sync");
    }
    anchor();
}

/* once a second: after a crash or a reset the count goes on from here */
void clock_tick(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    anchor();
    xSemaphoreGive(lock);
}

bool clock_sure(void) { return keep.synced != 0; }
int64_t clock_now(void) { return now_us() / 1000000; }

void clock_set(int64_t utc_ms, int src)
{
    if (utc_ms < YEAR_2025 * 1000) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = now_us() / 1000, at = utc_ms / 1000, err = now - utc_ms;
    if (err > INT32_MAX) err = INT32_MAX;
    if (err < INT32_MIN) err = INT32_MIN;
    put_us(utc_ms * 1000);
    if (keep.n < 0 || keep.n >= SYNCS) keep.n = SYNCS - 1, memmove(keep.log, keep.log + 1, sizeof keep.log - sizeof keep.log[0]);
    int64_t since = keep.synced && at > keep.synced ? at - keep.synced : 0;
    keep.log[keep.n++] = (sync_t){(uint32_t)at, (uint32_t)since, (int32_t)err, (uint8_t)src};
    bool save = !keep.synced || err > 2000 || err < -2000;
    keep.synced = at;
    anchor();
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "set by %s: was %+lld ms off after %lld s", src == CLOCK_PHONE ? "the iPhone" : src == CLOCK_NET ? "the network" : "the panel", err, since);
    if (save) clock_save(at);
}

void clock_dump(void (*out)(const char *))
{
    char b[160];
    int64_t us = now_us();
    snprintf(b, sizeof b, "@T now=%lld.%03lld sure=%d synced=%lld restarts=%lu why=%d up=%lld slept=%lld zone=%d\n", us / 1000000, us / 1000 % 1000,
             clock_sure(), keep.synced, (unsigned long)keep.restarts, esp_reset_reason(), esp_timer_get_time() / 1000000, keep.slept_us / 1000000, kyiv_offset_min(us / 1000000));
    out(b);
    for (int i = 0; i < keep.n && i < SYNCS; i++) {
        snprintf(b, sizeof b, "@T sync at=%lu after=%lu off_ms=%ld by=%d\n", (unsigned long)keep.log[i].at,
                 (unsigned long)keep.log[i].since, (long)keep.log[i].err_ms, keep.log[i].src);
        out(b);
    }
    out("@T end\n");
}
