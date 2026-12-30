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

void rng_password(char *out, int len, bool letters, bool digits, bool symbols)
{
    if (len < 4) len = 4;
    if (len > 24) len = 24;
    if (!digits && !symbols) letters = true;
    const char *set[3];
    int sets = 0, total = 0, n = 0;
    if (letters) set[sets++] = LETTERS;
    if (digits) set[sets++] = letters || symbols ? DIGITS : "0123456789"; /* digits alone cannot be taken for letters */
    if (symbols) set[sets++] = SYMBOLS;
    for (int i = 0; i < sets; i++) total += (int)strlen(set[i]), out[n++] = pick(set[i]); /* one of each */
    while (n < len) {
        int k = (int)(rng_u32() % (uint32_t)total), i = 0;
        while (k >= (int)strlen(set[i])) k -= (int)strlen(set[i++]);
        out[n++] = set[i][k];
    }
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
