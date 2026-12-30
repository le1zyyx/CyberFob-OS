#include "mic.h"
#include <math.h>

/* dB SPL = dBFS + this. ponytail: a guess from a typical MEMS mic (-26 dBFS at 94 dB SPL) and the gain the
   firmware sets; calibrate against a phone meter app held next to it and change the one number. */
#define MIC_SPL_OFFSET 96.0f
#define HP_HZ 120.0f        /* rumble and DC out: what a studio calls silence is not the building's hum */

static struct {
    bool on;
    float hp_lp;             /* filter state */
    double e;                /* energy of the current 25 ms block */
    int n, block;
    float power, db;         /* smoothed */
} m = {.db = 0};

void mic_feed(const int16_t *s, int n, int rate)
{
    float a_hp = 1 - expf(-2 * 3.14159f * HP_HZ / rate);
    m.block = rate / 40;
    m.on = true;
    for (int i = 0; i < n; i++) {
        float x = s[i] / 32768.0f;
        m.hp_lp += (x - m.hp_lp) * a_hp;
        float y = x - m.hp_lp; /* the meter leaves the rumble out */
        m.e += y * y;
        if (++m.n < m.block) continue;
        /* a block: the level (RMS against full scale, so a full-scale sine is -3 dBFS), smoothed like a meter's "fast" */
        float p = (float)(m.e / m.n), dt = (float)m.n / rate;
        m.power += (p - m.power) * (1 - expf(-dt / 0.125f));
        m.db = 10 * log10f(m.power + 1e-12f) + MIC_SPL_OFFSET;
        if (m.db < 0) m.db = 0;
        m.e = 0, m.n = 0;
    }
}

bool mic_on(void) { return m.on; }
void mic_stop(void) { m.on = false, m.power = 0, m.db = 0; }
float mic_db(void) { return m.db; }
