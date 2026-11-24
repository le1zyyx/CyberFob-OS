#include "rng.h"
#include <stdbool.h>
#include <string.h>
#include <time.h>

#if defined(ESP_PLATFORM)
#include "esp_random.h"
void rng_fill(void *buf, size_t n) { esp_fill_random(buf, n); }
uint32_t rng_u32(void) { return esp_random(); }
#else
static uint64_t state = 0x243F6A8885A308D3ull;
static uint32_t mix(void)
{
    state ^= state << 13, state ^= state >> 7, state ^= state << 17;
    return (uint32_t)(state >> 16);
}
void rng_fill(void *buf, size_t n)
{
    static bool seeded;
    if (!seeded) {
        seeded = true;
        state ^= (uint64_t)time(NULL) * 0x9E3779B97F4A7C15ull ^ (uintptr_t)buf;
        for (int i = 0; i < 8; i++) mix();
    }
    uint8_t *p = buf;
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)mix();
}
uint32_t rng_u32(void) { uint32_t v; rng_fill(&v, sizeof v); return v; }
#endif

static const char LETTERS[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
static const char DIGITS[] = "23456789";
static const char SYMBOLS[] = "!@#$%^&*_-+=?";

static char pick(const char *set) { return set[rng_u32() % strlen(set)]; }

void rng_password(char *out, int len, bool symbols, bool digits)
{
    /* symbols/digits act as toggles; letters are always available as fallback */
    if (len < 4) len = 4;
    if (len > 24) len = 24;
    char pool[128];
    int pn = 0;
    /* always include letters to keep passwords usable */
    for (const char *p = LETTERS; *p && pn < (int)sizeof pool - 1; p++) pool[pn++] = *p;
    if (digits) for (const char *p = DIGITS; *p && pn < (int)sizeof pool - 1; p++) pool[pn++] = *p;
    if (symbols) for (const char *p = SYMBOLS; *p && pn < (int)sizeof pool - 1; p++) pool[pn++] = *p;
    pool[pn] = 0;
    if (pn == 0) { strcpy(pool, LETTERS); pn = (int)strlen(pool); }

    int n = 0;
    out[n++] = pick(LETTERS);
    if (digits && n < len) out[n++] = pick(DIGITS);
    if (symbols && n < len) out[n++] = pick(SYMBOLS);
    while (n < len) out[n++] = pool[rng_u32() % (uint32_t)pn];
    for (int i = len - 1; i > 0; i--) {
        int j = (int)(rng_u32() % (uint32_t)(i + 1));
        char t = out[i]; out[i] = out[j]; out[j] = t;
    }
    out[len] = 0;
}

void rng_pin(char *out, int len)
{
    if (len < 4) len = 4;
    if (len > 8) len = 8;
    for (int i = 0; i < len; i++) out[i] = (char)('0' + rng_u32() % 10);
    out[len] = 0;
}
