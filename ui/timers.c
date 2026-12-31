/* Timer, stopwatch and alarms: three apps, and the screen that rings over everything. Their look is in dial.c. */
#include "alarms.h"
#include "dial.h"
#include "extra.h"
#include "game.h"
#include "power.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>

#define SCR 466

#define HOT 0xFF453A /* the last seconds */

static lv_obj_t *page(lv_obj_t *scr)
{
    lv_obj_t *o = lv_obj_create(scr);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void clock_text(char *t, size_t n, uint32_t s) /* 5:00 as 05:00, from an hour on 1:05:00 */
{
    if (s >= 3600) snprintf(t, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    else snprintf(t, n, "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

static void span_text(char *t, size_t n, int s) /* 1 h 05 min, 5 min, 1 min 30 s */
{
    if (s >= 3600) snprintf(t, n, s / 60 % 60 ? "%d h %02d min" : "%d h", s / 3600, s / 60 % 60);
    else if (s >= 60) snprintf(t, n, s % 60 ? "%d min %02d s" : "%d min", s / 60, s % 60);
    else snprintf(t, n, "%d s", s);
}

/* ================= the ringing screen ================= */

enum { RING_ALARM, RING_TIMER };
#define BEEP_MS 3200
#define ALARM_RING_MS 180000 /* nobody came: the alarm snoozes itself */
#define ALARM_ROUNDS 3       /* and after so many times it gives up */
#define TIMER_RING_MS 60000
#define SNOOZE_MIN 9

static struct {
    lv_obj_t *box, *head, *halo;
    lv_timer_t *beep;
    int kind, rounds;
    uint32_t since;
} ring;
static struct {
    alarm_t list[ALARMS];
    int n;
    int64_t seen;       /* the last minute looked at */
    bool snoozed;
    uint32_t snooze_at; /* tick */
    int h, m;           /* the one that rings */
    int edit;           /* the open one, -1: the list */
    lv_obj_t *scr, *days, *next, *when;
    lv_timer_t *tick;
} al = {.list = {{7, 30, ALARM_DAILY, 0}}, .n = 1, .edit = -1};
static struct {
    int set; /* s, as on the wheels */
    bool running;
    uint32_t end, left; /* the tick it ends at; ms left while it stands */
    bool exact; /* the wheels instead of the bezel */
    lv_obj_t *scr, *rim, *time, *ends, *wheel[3], *chip[4];
    lv_timer_t *ui;
} tm_ = {.set = 300, .left = 300000};

static void timer_go(uint32_t ms) { tm_.end = lv_tick_get() + ms, tm_.running = true; }

static void ring_quiet(void)
{
    if (!ring.beep) return;
    lv_timer_delete(ring.beep), ring.beep = NULL;
    sound_stop();
    sound_force(false);
    power_keep(PWR_ALARM, false);
}

static void ring_close(void)
{
    ring_quiet();
    if (ring.box) lv_obj_delete_async(ring.box), ring.box = NULL;
}

static void ring_stop(lv_event_t *e) { (void)e; ring_close(); }

static void alarm_snooze(lv_event_t *e)
{
    (void)e;
    ring_close();
    al.snoozed = true, al.snooze_at = lv_tick_get() + SNOOZE_MIN * 60000u;
}

static void timer_paint(void);
static void timer_again(lv_event_t *e)
{
    (void)e;
    ring_close();
    timer_go((uint32_t)tm_.set * 1000);
    timer_paint();
}

static void ring_beep(lv_timer_t *t)
{
    (void)t;
    if (lv_tick_elaps(ring.since) < (ring.kind == RING_ALARM ? ALARM_RING_MS : TIMER_RING_MS)) { sound_play(SFX_ALARM); return; }
    if (ring.kind == RING_ALARM && ++ring.rounds < ALARM_ROUNDS) { alarm_snooze(NULL); return; }
    ring_quiet(); /* the screen stays, dark and silent, until someone looks */
    lv_anim_delete(ring.halo, NULL);
    if (ring.kind == RING_ALARM) lv_label_set_text(ring.head, th_label("You missed it"));
}

static void halo_breath(void *o, int32_t v) { lv_obj_set_style_bg_opa(o, (lv_opa_t)v, 0); }

static void ring_start(int kind)
{
    ring_close();
    ring.kind = kind, ring.since = lv_tick_get();
    power_wake();
    power_keep(PWR_ALARM, true);
    sound_force(true);
    sound_play(SFX_ALARM);
    ring.beep = lv_timer_create(ring_beep, BEEP_MS, NULL);

    lv_obj_t *o = ring.box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    th_screen(o);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    bool alarm = kind == RING_ALARM;
    ring.halo = th_box(o, 0, 0, 108, 108, LV_RADIUS_CIRCLE, th->accent);
    lv_obj_align(ring.halo, LV_ALIGN_CENTER, 0, -152);
    lv_anim_t a; /* small and slow: it costs little */
    lv_anim_init(&a);
    lv_anim_set_var(&a, ring.halo);
    lv_anim_set_exec_cb(&a, halo_breath);
    lv_anim_set_values(&a, 20, 110);
    lv_anim_set_duration(&a, 800), lv_anim_set_playback_duration(&a, 800);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
    lv_obj_t *disc = th_box(o, 0, 0, 76, 76, LV_RADIUS_CIRCLE, th->accent), *icon = lv_label_create(disc);
    lv_obj_align(disc, LV_ALIGN_CENTER, 0, -152);
    lv_obj_set_style_text_font(icon, DL_ICONS, 0), lv_obj_set_style_text_color(icon, lv_color_hex(th_on_accent()), 0);
    lv_label_set_text(icon, alarm ? DI_BELL : DI_CLOCK), lv_obj_center(icon);
    ring.head = dl_label(o, DL_SMALL, th->dim, alarm ? "Alarm" : "Time is up", 0, -80);
    char t[16];
    if (alarm) snprintf(t, sizeof t, "%02d:%02d", al.h, al.m);
    else clock_text(t, sizeof t, (uint32_t)tm_.set);
    lv_obj_t *time = dl_label(o, strlen(t) > 5 ? &font_apple_96 : &font_face_120, th->text, t, 0, -14);
    lv_obj_set_style_text_letter_space(time, 0, 0);
    dl_pill(o, 84, 320, alarm ? DI_MOON : DI_RESET, alarm ? "Snooze 9 min" : "Start again", false, alarm ? alarm_snooze : timer_again);
    dl_pill(o, 158, 220, NULL, "Stop", true, ring_stop);
}

bool timers_button(int id)
{
    (void)id;
    if (!ring.box) return false;
    if (ring.kind == RING_ALARM && ring.beep) alarm_snooze(NULL); /* half asleep, any key will do */
    else ring_close();
    return true;
}

/* ================= timer: goes on when you leave ================= */

static uint32_t timer_left(void)
{
    if (!tm_.running) return tm_.left;
    int32_t left = (int32_t)(tm_.end - lv_tick_get());
    return left > 0 ? (uint32_t)left : 0;
}
static bool timer_fresh(void) { return !tm_.running && tm_.left == (uint32_t)tm_.set * 1000; }

static void timer_state(void)
{
    shell_state("timer set=%d left=%d run=%d", tm_.set, (int)((timer_left() + 999) / 1000), tm_.running);
}

static void timer_tick(lv_timer_t *t)
{
    (void)t;
    if (!tm_.scr || !tm_.time) return;
    uint32_t left = timer_left(), s = (left + 999) / 1000;
    int at = (int)((shell_local_time() + s) / 60 % 1440);
    char b[32];
    bool fresh = timer_fresh(), hot = tm_.running && s <= 10;
    clock_text(b, sizeof b, s);
    if (fresh) dl_digits_font(tm_.time, s >= 3600 ? DL_BIG : &font_apple_96); /* between the numbers of the bezel */
    dl_digits_set(tm_.time, b, !fresh && !tm_.running ? th->dim : hot ? HOT : th->text);
    if (fresh || tm_.running) snprintf(b, sizeof b, "Ends at %02d:%02d", at / 60, at % 60);
    else snprintf(b, sizeof b, "Paused");
    if (strcmp(lv_label_get_text(tm_.ends), th_label(b))) lv_label_set_text(tm_.ends, th_label(b));
    if (!fresh) dl_rim_set(tm_.rim, 360.0f * (float)left / ((float)tm_.set * 1000), hot ? HOT : tm_.running ? th->accent : game_mix(th->accent, th->bg, 60));
    timer_state();
}

static const int preset[4] = {60, 180, 300, 600};
static void timer_chips(void)
{
    for (int i = 0; i < 4 && !tm_.exact; i++) {
        bool on = tm_.set == preset[i];
        if (lv_obj_get_user_data(tm_.chip[i]) == (void *)(intptr_t)(on + 1)) continue; /* the knob comes here at every step */
        lv_obj_set_user_data(tm_.chip[i], (void *)(intptr_t)(on + 1));
        th_fill(tm_.chip[i], on ? game_mix(th->accent, th->bg, 34) : dl_soft(), on ? th->text : game_mix(th->text, th->bg, 72));
    }
}

static void timer_set(int s)
{
    tm_.set = s, tm_.left = (uint32_t)s * 1000;
    timer_chips();
    timer_state();
    timer_tick(NULL);
}

static void timer_wheel(lv_obj_t *o, int v, bool done)
{
    int hms[3] = {tm_.set / 3600, tm_.set / 60 % 60, tm_.set % 60};
    for (int i = 0; i < 3; i++) if (o == tm_.wheel[i]) hms[i] = v;
    timer_set(hms[0] * 3600 + hms[1] * 60 + hms[2]);
    if (done) tools_save();
}

static void timer_turn(int minutes, bool done) /* the bezel's knob */
{
    timer_set(minutes * 60);
    if (done) tools_save();
}

static void timer_preset(lv_event_t *e)
{
    int s = (int)(intptr_t)lv_event_get_user_data(e);
    timer_set(s);
    dl_rim_minutes(tm_.rim, s / 60);
    sound_play(SFX_TAP);
    tools_save();
}

static void timer_paint(void);
static void timer_exact(lv_event_t *e) { (void)e; tm_.exact = !tm_.exact, sound_play(SFX_TAP), timer_paint(); }

static void timer_start(lv_event_t *e) /* start, pause, go on */
{
    (void)e;
    if (!tm_.set) return;
    if (tm_.running) tm_.left = timer_left(), tm_.running = false;
    else timer_go(tm_.left);
    sound_play(SFX_TAP);
    timer_paint();
}

static void timer_cancel(lv_event_t *e)
{
    (void)e;
    tm_.running = false, tm_.left = (uint32_t)tm_.set * 1000;
    timer_paint();
}

static void timer_paint(void)
{
    if (!tm_.scr) return;
    lv_obj_clean(tm_.scr);
    tm_.time = NULL;
    lv_obj_t *o = tm_.scr;
    if (timer_fresh() && tm_.exact) { /* hours, minutes and seconds */
        static const char *const unit[] = {"hours", "min", "sec"};
        th_box(o, 45, 142, 376, 76, 24, game_mix(th->text, th->bg, 10));
        for (int i = 0; i < 3; i++) {
            int v = i == 0 ? tm_.set / 3600 : i == 1 ? tm_.set / 60 % 60 : tm_.set % 60;
            tm_.wheel[i] = th_wheel(o, 57 + i * 120, 85, 112, i ? 60 : 24, v, timer_wheel);
            dl_label(o, DL_SMALL, th->dim, unit[i], (i - 1) * 120, 58);
        }
        dl_key(o, 0, 142, 84, DI_CHECK, true, timer_exact);
        timer_state();
        return;
    }
    tm_.exact = false;
    if (timer_fresh()) { /* the bezel sets the minutes; a tap on the time opens the wheels */
        static const char *const name[] = {"1m", "3m", "5m", "10m"};
        tm_.ends = dl_label(o, DL_SMALL, th->dim, "", 0, -112);
        tm_.time = dl_digits(o, &font_apple_96, 0, -52);
        lv_obj_t *hit = lv_obj_create(o);
        lv_obj_remove_style_all(hit);
        lv_obj_set_size(hit, 290, 100), lv_obj_align(hit, LV_ALIGN_CENTER, 0, -52);
        lv_obj_add_event_cb(hit, timer_exact, LV_EVENT_CLICKED, NULL);
        for (int i = 0; i < 4; i++) {
            tm_.chip[i] = th_key(o, 0, 0, 60, 52, DL_SMALL, name[i], dl_soft(), th->text, timer_preset, (void *)(intptr_t)preset[i]);
            lv_obj_set_style_radius(tm_.chip[i], 26, 0);
            lv_obj_align(tm_.chip[i], LV_ALIGN_CENTER, -102 + i * 68, 32);
        }
        dl_key(o, 0, 112, 84, DI_PLAY, true, timer_start);
        tm_.rim = dl_rim(o, timer_turn);
        dl_rim_minutes(tm_.rim, tm_.set / 60);
        timer_chips();
        timer_tick(NULL);
        return;
    }
    tm_.rim = dl_rim(o, NULL);
    char of[32];
    span_text(of, sizeof of, tm_.set);
    dl_label(o, DL_BODY, th->accent, of, 0, -112);
    tm_.time = dl_digits(o, tm_.set >= 3600 ? &font_apple_96 : &font_face_120, 0, -32);
    tm_.ends = dl_label(o, DL_SMALL, th->dim, "", 0, 44);
    dl_key(o, -56, 116, 84, DI_CLOSE, false, timer_cancel);
    dl_key(o, 56, 116, 84, tm_.running ? DI_PAUSE : DI_PLAY, true, timer_start);
    timer_tick(NULL);
}

static void timer_watch(lv_timer_t *t) /* always there: rings even when the app is closed */
{
    (void)t;
    if (!tm_.running || timer_left() || (ring.box && ring.beep)) return; /* one at a time */
    tm_.running = false, tm_.left = (uint32_t)tm_.set * 1000;
    timer_paint();
    ring_start(RING_TIMER);
}

void timer_open(lv_obj_t *scr)
{
    tm_.scr = page(scr), tm_.exact = false;
    timer_paint();
    tm_.ui = lv_timer_create(timer_tick, 100, NULL);
}

void timer_close(void)
{
    if (tm_.ui) lv_timer_delete(tm_.ui);
    tm_.ui = NULL, tm_.scr = tm_.time = NULL;
}

/* top: start and pause; bottom: cancel a used timer, or leave a fresh one */
bool timer_button(int id)
{
    if (id == FOB_BTN_PWR) timer_start(NULL);
    else if (!timer_fresh()) timer_cancel(NULL);
    else return false;
    return true;
}

/* ================= stopwatch ================= */

#define MAX_LAPS 99
static struct {
    bool running;
    uint32_t start, acc; /* ms: when it last started, and what came before */
    uint32_t laps[MAX_LAPS];
    int n;
    lv_obj_t *rim, *time, *rows[2], *left, *right;
    lv_timer_t *ui;
} sw;

static uint32_t sw_elapsed(void) { return sw.acc + (sw.running ? lv_tick_elaps(sw.start) : 0); }

static uint32_t sw_lap_ms(int i) { return sw.laps[i] - (i ? sw.laps[i - 1] : 0); }

static void sw_draw(lv_timer_t *t)
{
    (void)t;
    if (!sw.time || (t && !sw.running)) return;
    uint32_t e = sw_elapsed();
    char b[24];
    clock_text(b, sizeof b, e / 1000);
    if (e < 3600000) snprintf(b + 5, sizeof b - 5, ".%02u", (unsigned)(e / 10 % 100)); /* 59:59.99, then 1:00:00 */
    dl_digits_set(sw.time, b, sw.running || !e ? th->text : th->dim);
    dl_rim_set(sw.rim, (float)(e % 60000) * .006f, sw.running || !e ? th->accent : game_mix(th->accent, th->bg, 60)); /* once round in a minute */
}

static void sw_paint(void) /* the keys and the last laps, newest first */
{
    if (!sw.time) return;
    bool used = sw.running || sw.acc;
    int best = 0;
    for (int i = 1; i < sw.n; i++) if (sw_lap_ms(i) < sw_lap_ms(best)) best = i;
    for (int k = 0; k < 2; k++) {
        int i = sw.n - 1 - k;
        if (i < 0) { lv_label_set_text(sw.rows[k], ""); continue; }
        uint32_t lap = sw_lap_ms(i);
        bool fast = sw.n > 1 && i == best;
        lv_label_set_text_fmt(sw.rows[k], th_label(fast ? "Lap %d   %02u:%02u.%02u   best" : "Lap %d   %02u:%02u.%02u"), i + 1,
                              (unsigned)(lap / 60000), (unsigned)(lap / 1000 % 60), (unsigned)(lap / 10 % 100));
        lv_obj_set_style_text_color(sw.rows[k], lv_color_hex(fast ? th->accent : k ? th->dim : th->text), 0);
    }
    dl_rim_mark(sw.rim, sw.n ? (float)(sw.laps[sw.n - 1] % 60000) * .006f : -1); /* where the last lap was taken */
    dl_key_set(sw.left, sw.running ? DI_FLAG : DI_RESET, false);
    lv_obj_set_style_opa(sw.left, used ? LV_OPA_COVER : LV_OPA_40, 0);
    dl_key_set(sw.right, sw.running ? DI_PAUSE : DI_PLAY, true);
    shell_state("stopwatch run=%d ms=%u laps=%d", sw.running, (unsigned)sw_elapsed(), sw.n);
    sw_draw(NULL);
}

static void sw_go(lv_event_t *e)
{
    (void)e;
    if (sw.running) sw.acc = sw_elapsed(), sw.running = false;
    else sw.start = lv_tick_get(), sw.running = true;
    sound_play(SFX_TAP);
    sw_paint();
}

static void sw_lap(lv_event_t *e) /* running: a lap; standing: back to zero */
{
    (void)e;
    if (!sw.running) sw.acc = 0, sw.n = 0;
    else if (sw.n < MAX_LAPS) sw.laps[sw.n++] = sw_elapsed();
    sound_play(SFX_TICK);
    sw_paint();
}

bool stopwatch_button(int id) /* top: start, then a lap each time; bottom: stop, reset, leave */
{
    if (id == FOB_BTN_PWR) {
        if (sw.running) sw_lap(NULL);
        else sw_go(NULL);
    } else if (sw.running) sw_go(NULL);
    else if (sw.acc) sw_lap(NULL);
    else return false;
    return true;
}

void stopwatch_open(lv_obj_t *scr)
{
    sw.rim = dl_rim(scr, NULL);
    sw.time = dl_digits(scr, &font_apple_96, 0, -58);
    for (int k = 0; k < 2; k++) sw.rows[k] = dl_label(scr, DL_SMALL, th->dim, "", 0, 12 + k * 30);
    sw.left = dl_key(scr, -56, 116, 84, DI_RESET, false, sw_lap);
    sw.right = dl_key(scr, 56, 116, 84, DI_PLAY, true, sw_go);
    sw_paint();
    sw.ui = lv_timer_create(sw_draw, 33, NULL);
}

void stopwatch_close(void)
{
    if (sw.ui) lv_timer_delete(sw.ui);
    sw.ui = NULL, sw.time = NULL;
}

/* ================= alarms ================= */

static int64_t alarm_now(void) { return shell_local_time() / 60; }

static void alarm_check(lv_timer_t *t)
{
    (void)t;
    if (ring.beep) return; /* what comes meanwhile waits */
    if (al.snoozed && (int32_t)(lv_tick_get() - al.snooze_at) >= 0) {
        al.snoozed = false;
        ring_start(RING_ALARM);
        return;
    }
    int64_t now = alarm_now();
    for (int64_t m = alarm_from(al.seen, now); m <= now; m++)
        for (int i = 0; i < al.n; i++) {
            alarm_t *a = &al.list[i];
            if (!alarm_at(a, m)) continue;
            al.h = a->h, al.m = a->m, al.seen = m, al.snoozed = false;
            for (int k = 0; k < al.n; k++) /* once: it is off now */
                if (alarm_at(&al.list[k], m) && !al.list[k].days) al.list[k].on = 0;
            tools_save();
            ring.rounds = 0;
            ring_start(RING_ALARM);
            return;
        }
    if (now > al.seen || alarm_from(al.seen, now) == now) al.seen = now;
}

int alarms_next(int *h, int *m)
{
    int next = -1;
    for (int i = 0; i < al.n; i++) {
        int w = alarm_wait(&al.list[i], alarm_now());
        if (w < 0 || (next >= 0 && w >= next)) continue;
        next = w;
        if (h) *h = al.list[i].h, *m = al.list[i].m;
    }
    return next;
}

static void alarm_state(void)
{
    int next = alarms_next(NULL, NULL);
    const alarm_t *a = &al.list[al.edit < 0 ? 0 : al.edit];
    shell_state("alarms n=%d edit=%d next=%d first=%d:%02d days=%d on=%d snoozed=%d", al.n, al.edit, next, a->h, a->m, a->days, a->on, al.snoozed);
    if (!al.next) return;
    char t[48], what[16] = "Next alarm in";
    if (al.snoozed) {
        int left = (int)((int32_t)(al.snooze_at - lv_tick_get()) + 59999) / 60000;
        snprintf(what, sizeof what, "Snoozed"), snprintf(t, sizeof t, "%d min", left < 0 ? 0 : left);
    } else if (next < 0) snprintf(what, sizeof what, "Alarms"), snprintf(t, sizeof t, "All off");
    else if (next >= 1440) snprintf(t, sizeof t, "%d d %d h", next / 1440, next / 60 % 24);
    else snprintf(t, sizeof t, "%d h %02d min", next / 60, next % 60);
    lv_label_set_text(al.next, th_label(what));
    lv_label_set_text(al.when, th_label(t));
    lv_obj_set_style_text_color(al.when, lv_color_hex(next < 0 && !al.snoozed ? th->dim : th->accent), 0);
}

static void alarm_tick(lv_timer_t *t) { (void)t; alarm_state(); }

static void alarm_changed(void)
{
    al.seen = alarm_now(); /* set for this very minute: it rings next time */
    alarm_state();
}

static void alarm_paint(void);

static void alarm_edit(lv_event_t *e)
{
    al.edit = (int)(intptr_t)lv_event_get_user_data(e);
    if (al.edit == al.n) al.list[al.n++] = (alarm_t){7, 0, 0, 1}, alarm_changed(), tools_save();
    alarm_paint();
}

static void alarm_ink(lv_obj_t *row, const alarm_t *a) /* an alarm that is off steps back */
{
    lv_obj_set_style_text_color(lv_obj_get_child(row, 0), lv_color_hex(a->on ? th->text : game_mix(th->text, th->bg, 45)), 0);
    for (int d = 0; d < 7 && a->days; d++)
        lv_obj_set_style_text_color(lv_obj_get_child(row, 1 + d), lv_color_hex(!(a->days >> d & 1) ? game_mix(th->text, th->bg, 26) : a->on ? th->accent : th->dim), 0);
}

static void alarm_toggle(lv_event_t *e)
{
    alarm_t *a = &al.list[(int)(intptr_t)lv_event_get_user_data(e)];
    a->on = !a->on;
    lv_obj_t *sw_ = lv_event_get_current_target_obj(e);
    dl_switch_set(sw_, a->on);
    alarm_ink(lv_obj_get_parent(sw_), a);
    if (!a->on) al.snoozed = false;
    alarm_changed();
    sound_play(a->on ? SFX_OK : SFX_TAP);
    tools_save();
}

static lv_obj_t *al_wheel[2];
static void alarm_wheel(lv_obj_t *o, int v, bool done)
{
    alarm_t *a = &al.list[al.edit];
    if (o == al_wheel[0]) a->h = (uint8_t)v;
    else a->m = (uint8_t)v;
    a->on = 1;
    alarm_changed();
    if (done) tools_save();
}

static const char *const day[] = {"M", "T", "W", "T", "F", "S", "S"};
static void day_set(lv_obj_t *o, bool on) { th_fill(o, on ? th->accent : dl_soft(), on ? th_on_accent() : th->dim); }

static void alarm_day(lv_event_t *e)
{
    alarm_t *a = &al.list[al.edit];
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    a->days ^= (uint8_t)(1 << d);
    day_set(lv_event_get_current_target_obj(e), a->days >> d & 1);
    char t[40];
    alarm_days(a->days, t, sizeof t);
    lv_label_set_text(al.days, th_label(t));
    alarm_changed();
    sound_play(SFX_TICK);
    tools_save();
}

bool alarms_back(void) /* from an alarm to the list */
{
    if (al.edit < 0) return false;
    al.edit = -1;
    alarm_paint();
    return true;
}

static void alarm_done(lv_event_t *e) { (void)e; alarms_back(); }

static void alarm_delete(lv_event_t *e)
{
    (void)e;
    al.n--;
    memmove(&al.list[al.edit], &al.list[al.edit + 1], (size_t)(al.n - al.edit) * sizeof al.list[0]);
    tools_save();
    alarms_back();
}

static void alarm_paint(void)
{
    if (!al.scr) return;
    lv_obj_clean(al.scr);
    al.next = NULL;
    if (al.edit < 0) {
        lv_obj_t *list = th_list(al.scr, "");
        al.next = lv_obj_get_child(list, 0);
        lv_obj_set_style_text_font(al.next, DL_SMALL, 0), lv_obj_set_style_pad_bottom(al.next, 0, 0);
        al.when = th_text(list, DL_BODY, th->accent, "");
        lv_obj_set_style_pad_bottom(al.when, 10, 0);
        for (int i = 0; i < al.n; i++) {
            const alarm_t *a = &al.list[i];
            char t[8];
            snprintf(t, sizeof t, "%02d:%02d", a->h, a->m);
            lv_obj_t *r = th_row(list, t, NULL, alarm_edit, (void *)(intptr_t)i), *l = lv_obj_get_child(r, 0);
            lv_obj_set_size(r, 372, 112), lv_obj_set_style_radius(r, 34, 0);
            th_fill(r, game_mix(th->text, th->bg, 10), th->text);
            lv_obj_set_style_text_font(l, DL_BIG, 0), lv_obj_set_style_text_letter_space(l, 0, 0);
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 26, -14);
            if (!a->days) lv_obj_align(th_text(r, DL_SMALL, th->dim, "Once"), LV_ALIGN_LEFT_MID, 28, 32);
            for (int d = 0; d < 7 && a->days; d++) {
                lv_obj_t *n = th_text(r, DL_SMALL, th->dim, day[d]);
                lv_obj_set_width(n, 24), lv_obj_align(n, LV_ALIGN_LEFT_MID, 24 + d * 24, 32);
            }
            lv_obj_align(dl_switch(r, a->on, alarm_toggle, (void *)(intptr_t)i), LV_ALIGN_RIGHT_MID, -26, 0);
            alarm_ink(r, a);
        }
        if (al.n < ALARMS) {
            lv_obj_t *k = dl_key(list, 0, 0, 76, DI_PLUS, !al.n, NULL);
            lv_obj_add_event_cb(k, alarm_edit, LV_EVENT_CLICKED, (void *)(intptr_t)al.n);
        }
        alarm_state();
        return;
    }
    const alarm_t *a = &al.list[al.edit];
    char t[40];
    alarm_days(a->days, t, sizeof t);
    al.days = dl_label(al.scr, DL_SMALL, th->dim, t, 0, -186);
    th_box(al.scr, 83, 116, 300, 76, 24, game_mix(th->text, th->bg, 10));
    dl_label(al.scr, DL_BIG, th->accent, ":", 0, -83);
    al_wheel[0] = th_wheel(al.scr, 95, 59, 124, 24, a->h, alarm_wheel);
    al_wheel[1] = th_wheel(al.scr, 247, 59, 124, 60, a->m, alarm_wheel);
    static const int8_t arc[7] = {-8, -2, 2, 4, 2, -2, -8}; /* they follow the glass a little */
    for (int i = 0; i < 7; i++) {
        lv_obj_t *k = th_key(al.scr, 0, 0, 50, 50, DL_SMALL, day[i], dl_soft(), th->text, alarm_day, (void *)(intptr_t)i);
        lv_obj_set_style_radius(k, 25, 0), lv_obj_set_ext_click_area(k, 3);
        lv_obj_align(k, LV_ALIGN_CENTER, (i - 3) * 57, 44 + arc[i]);
        day_set(k, a->days >> i & 1);
    }
    dl_key(al.scr, -56, 136, 84, DI_TRASH, false, alarm_delete);
    dl_key(al.scr, 56, 136, 84, DI_CHECK, true, alarm_done);
    alarm_state();
}

void alarms_open(lv_obj_t *scr)
{
    al.edit = -1;
    al.scr = page(scr);
    alarm_paint();
    al.tick = lv_timer_create(alarm_tick, 5000, NULL);
}

void alarms_close(void)
{
    if (al.tick) lv_timer_delete(al.tick), al.tick = NULL;
    al.scr = al.next = NULL, al.edit = -1;
}

bool alarms_button(int id) { return id == FOB_BTN_BOOT && alarms_back(); }

/* the web panel knows one alarm: the first */
void tool_alarm_get(int *h, int *m, bool *on)
{
    *h = al.n ? al.list[0].h : 7, *m = al.n ? al.list[0].m : 30, *on = al.n && al.list[0].on;
}

void tool_alarm_set(int h, int m, bool on)
{
    if (!al.n) al.list[al.n++].days = ALARM_DAILY;
    al.list[0].h = (uint8_t)LV_CLAMP(0, h, 23), al.list[0].m = (uint8_t)LV_CLAMP(0, m, 59), al.list[0].on = on;
    al.seen = alarm_now();
    if (al.edit < 0) alarm_paint();
}

/* ---------- kept in flash ---------- */

void timers_keep(tools_keep_t *k)
{
    k->timer_s = tm_.set, k->alarms = (uint8_t)al.n;
    memcpy(k->alarm, al.list, sizeof al.list);
}

void timers_restore(const tools_keep_t *k)
{
    if (k->timer_s > 0 && k->timer_s < 86400 && timer_fresh()) tm_.set = k->timer_s, tm_.left = (uint32_t)tm_.set * 1000;
    al.n = 0;
    for (int i = 0; i < k->alarms && i < ALARMS; i++)
        if (k->alarm[i].h < 24 && k->alarm[i].m < 60) al.list[al.n++] = k->alarm[i];
}

void timers_init(void)
{
    lv_timer_create(timer_watch, 250, NULL);
    lv_timer_create(alarm_check, 5000, NULL);
}
