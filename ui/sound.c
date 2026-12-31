#include "sound.h"
#include <math.h>
#include <string.h>

#define TWO_PI 6.2831853f
#define MAX_NOTES 32

typedef struct {
    float f0, f1; /* pitch glide, Hz */
    float dur, gap;
    float amp;    /* 0..1, before the master volume */
    uint8_t wave; /* 0 sine + a whisper of second harmonic, 1 triangle */
} note_t;

typedef struct { note_t n[MAX_NOTES]; int count; } phrase_t;

static struct {
    int rate;
    float volume;
    bool mute, force;
    phrase_t cur;
    volatile int pending;
    int i;
    float t, phase, env;
    uint32_t rng;
} s = {.rate = 16000, .volume = 0.5f, .pending = -1};

static void add(phrase_t *p, float f0, float f1, float dur, float gap, float amp, uint8_t wave)
{
    if (p->count >= MAX_NOTES) return;
    p->n[p->count++] = (note_t){f0, f1, dur, gap, amp, wave};
}

static void compose(phrase_t *p, int id)
{
    memset(p, 0, sizeof *p);
    switch (id) {
    case SFX_TAP:
        add(p, 760, 620, .028f, .01f, .11f, 0);
        add(p, 480, 420, .018f, 0, .05f, 1);
        break;
    case SFX_TICK:
        add(p, 1850, 1600, .008f, 0, .045f, 0);
        break;
    case SFX_POP:
        add(p, 520, 840, .055f, 0, .07f, 0);
        add(p, 1040, 980, .030f, 0, .02f, 0);
        break;
    case SFX_OK:
        add(p, 659, 659, .085f, .025f, .065f, 0);
        add(p, 880, 880, .13f, 0, .065f, 0);
        break;
    case SFX_ERR:
        add(p, 370, 330, .11f, .03f, .06f, 1);
        add(p, 277, 247, .16f, 0, .055f, 1);
        break;
    case SFX_WIN:
        add(p, 523, 523, .09f, .02f, .07f, 0);
        add(p, 659, 659, .09f, .02f, .07f, 0);
        add(p, 784, 784, .09f, .02f, .07f, 0);
        add(p, 1046, 1046, .22f, 0, .075f, 0);
        break;
    case SFX_LOSE:
        add(p, 392, 370, .13f, .03f, .06f, 1);
        add(p, 294, 262, .24f, 0, .055f, 1);
        break;
    case SFX_NOTE1: case SFX_NOTE2: case SFX_NOTE3: case SFX_NOTE4: { /* a chord, note by note: none sounds wrong next to another */
        static const float f[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
        add(p, f[id - SFX_NOTE1], f[id - SFX_NOTE1], .22f, 0, .12f, 0);
        break;
    }
    case SFX_NOTIFY:
        add(p, 1046, 1046, .09f, .04f, .09f, 0);
        add(p, 1318, 1318, .14f, 0, .08f, 0);
        break;
    case SFX_ALARM: { /* three calm phrases: C5 E5 G5 C6, then a breath */
        static const float f[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
        for (int r = 0; r < 3; r++) {
            for (int k = 0; k < 4; k++)
                add(p, f[k], f[k] * 1.003f, .17f, k == 3 ? .48f : .035f, .16f, 0);
        }
        break;
    }
    }
}

void sound_init(int rate) { s.rate = rate > 0 ? rate : 16000, s.i = s.cur.count = 0, s.rng = 0x9E3779B9u; }
void sound_stop(void) { s.pending = -1, s.i = s.cur.count = 0, s.t = 0; }
void sound_play(int id) { if (id >= 0 && id < SFX_COUNT) s.pending = id; }
void sound_set_volume(float v) { s.volume = v < 0 ? 0 : v > 1 ? 1 : v; }
float sound_volume(void) { return s.mute ? 0 : s.volume; }
float sound_level(void) { return s.volume; }
void sound_mute(bool on) { s.mute = on; }
bool sound_muted(void) { return s.mute; }
void sound_force(bool on) { s.force = on; }
bool sound_forced(void) { return s.force; }
bool sound_busy(void) { return s.pending >= 0 || s.i < s.cur.count; }

const char *sound_name(int id)
{
    static const char *const names[SFX_COUNT] = {"tap", "tick", "pop", "ok", "err", "win", "lose", "alarm", "notify", "note1", "note2", "note3", "note4"};
    return id >= 0 && id < SFX_COUNT ? names[id] : "";
}

static float tri(float phase) { return phase < .5f ? phase * 4 - 1 : 3 - phase * 4; }

bool sound_render(int16_t *out, int n)
{
    int id = s.pending;
    if (id >= 0) {
        s.pending = -1;
        compose(&s.cur, id);
        s.i = 0, s.t = 0, s.env = 0;
    }
    bool audible = false;
    const float dt = 1.0f / s.rate;
    const float master = s.force ? 1 : s.mute ? 0 : s.volume;
    for (int k = 0; k < n; k++) {
        float y = 0;
        if (s.i < s.cur.count) {
            const note_t *nt = &s.cur.n[s.i];
            if (s.t < nt->dur) {
                float x = s.t / nt->dur;
                float f = nt->f0 + (nt->f1 - nt->f0) * x;
                s.phase += f * dt;
                if (s.phase >= 1) s.phase -= floorf(s.phase);
                float src = nt->wave ? tri(s.phase) : sinf(TWO_PI * s.phase) + .18f * sinf(2 * TWO_PI * s.phase);
                /* a 7 ms attack and a long release keep every click soft */
                float atk = fminf(1, s.t / .007f);
                float rel = x > .55f ? 1 - (x - .55f) / .45f : 1;
                y = src * nt->amp * atk * rel * rel;
                s.t += dt;
            } else {
                s.t += dt;
                if (s.t >= nt->dur + nt->gap) s.i++, s.t = 0;
            }
        }
        y *= master * 0.5f;
        y = y / (1 + fabsf(y) * 1.4f); /* soft clip, well below full scale */
        int16_t v = (int16_t)(y * 30000);
        out[k] = v;
        if (v) audible = true;
    }
    return audible;
}
