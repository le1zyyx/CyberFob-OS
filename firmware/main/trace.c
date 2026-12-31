/* A short diary of rare events (Bluetooth links, the screen, alarms) that outlives a restart: opening the USB port
   restarts the watch, so what happened off the cable could not be read otherwise. "trace" on the debug link. */
#include "board.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include <stdio.h>
#include <string.h>

#define MAGIC 0x54524332
#define ROWS 96
static RTC_NOINIT_ATTR struct { uint32_t magic, next; struct { uint32_t at; char what[12]; int32_t v; } row[ROWS]; } log_;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

void trace(const char *what, int v)
{
    uint32_t at = (uint32_t)clock_now();
    portENTER_CRITICAL(&mux);
    if (log_.magic != MAGIC) memset(&log_, 0, sizeof log_), log_.magic = MAGIC;
    uint32_t i = log_.next++ % ROWS;
    log_.row[i].at = at, log_.row[i].v = v;
    strlcpy(log_.row[i].what, what, sizeof log_.row[i].what);
    portEXIT_CRITICAL(&mux);
}

void trace_dump(void (*out)(const char *))
{
    char b[64];
    uint32_t end = log_.magic == MAGIC ? log_.next : 0;
    for (uint32_t k = end > ROWS ? end - ROWS : 0; k < end; k++) {
        const uint32_t i = k % ROWS;
        snprintf(b, sizeof b, "@E %lu %.11s %ld\n", (unsigned long)log_.row[i].at, log_.row[i].what, (long)log_.row[i].v);
        out(b);
    }
    out("@E end\n");
}
