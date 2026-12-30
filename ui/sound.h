/* UI sound: short, quiet sine and triangle chimes. Pure C; the audio side pulls PCM with sound_render(). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    SFX_TAP,    /* a touch: a soft wooden tick */
    SFX_TICK,   /* the launcher passing a row: barely there */
    SFX_POP,    /* a tile lands or clears */
    SFX_OK,     /* a confirmation: two rising notes */
    SFX_ERR,    /* a refusal: two falling notes, still gentle */
    SFX_WIN,    /* a short major arpeggio */
    SFX_LOSE,   /* a soft descending pair */
    SFX_ALARM,  /* the alarm: a calm ascending phrase, never harsh */
    SFX_NOTIFY, /* a new notification */
    SFX_NOTE1, SFX_NOTE2, SFX_NOTE3, SFX_NOTE4, /* the four lights of Simon */
    SFX_COUNT
};

void sound_init(int sample_rate);
void sound_play(int id);          /* replaces whatever is playing */
void sound_stop(void);
void sound_set_volume(float v);   /* 0 = mute .. 1 */
float sound_volume(void);      /* what the UI shows: 0 when muted */
float sound_level(void);       /* the stored level, mute aside */
void sound_mute(bool on);         /* the persisted global mute */
bool sound_muted(void);
void sound_force(bool on);        /* the alarm: full volume and no mute while on; the stored level stays as it was */
bool sound_forced(void);
bool sound_busy(void);
/* Fill n mono 16-bit samples (silence when idle); returns true if anything was audible. */
bool sound_render(int16_t *out, int n);
const char *sound_name(int id);
