/* Timer, stopwatch and alarms: three apps, and the screen that rings over everything. */
#include "alarms.h"
#include "extra.h"
#include "power.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>

#define SCR 466

static lv_obj_t *big_ring(lv_obj_t *scr) /* what is left, round the edge */
{
    lv_obj_t *a = lv_arc_create(scr);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_set_size(a, 446, 446);
    lv_obj_center(a);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_rotation(a, 270);
    lv_arc_set_range(a, 0, 1000);
    lv_obj_set_style_arc_width(a, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(th->faint), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(th->accent), LV_PART_INDICATOR);
    return a;
}

static lv_obj_t *wide_key(lv_obj_t *scr, int x, int y, int w, const char *text, bool main, lv_event_cb_t cb)
{
    uint32_t fill = main ? th->accent : th->panel, ink = main ? th_on_accent() : th->text;
    return th_key(scr, x, y, w, 64, th->small, text, fill, ink, cb, NULL);
}

/* ================= the ringing screen ================= */

enum { RING_ALARM, RING_TIMER };
#define BEEP_MS 3200
#define ALARM_RING_MS 180000 /* nobody came: the alarm snoozes itself */
#define ALARM_ROUNDS 3       /* and after so many times it gives up */
#define TIMER_RING_MS 60000
#define SNOOZE_MIN 9

static struct {
    lv_obj_t *box, *head;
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
    lv_obj_t *scr, *days, *next;
    lv_timer_t *tick;
} al = {.list = {{7, 30, ALARM_DAILY, 0}}, .n = 1, .edit = -1};
static struct {
    int set; /* s, as on the wheels */
    bool running;
    uint32_t end, left; /* the tick it ends at; ms left while it stands */
    lv_obj_t *scr, *arc, *time, *ends, *wheel[3], *chip[4];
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
    if (ring.kind == RING_ALARM) lv_label_set_text(ring.head, th_label("You missed it"));
}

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
    ring.head = th_text(o, th->body, th->accent, alarm ? "Alarm" : "Time is up");
    lv_obj_align(ring.head, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_t *t = th_text(o, th->digits, th->text, "");
    if (alarm) lv_label_set_text_fmt(t, "%02d:%02d", al.h, al.m);
    else if (tm_.set < 3600) lv_label_set_text_fmt(t, "%02d:%02d", tm_.set / 60, tm_.set % 60);
    else lv_label_set_text_fmt(t, "%d:%02d:%02d", tm_.set / 3600, tm_.set / 60 % 60, tm_.set % 60), lv_obj_set_style_text_font(t, th->big, 0);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, -72);
    wide_key(o, 63, 232, 340, alarm ? "Snooze 9 min" : "Start again", false, alarm ? alarm_snooze : timer_again);
    wide_key(o, 93, 308, 280, "Stop", true, ring_stop);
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
    if (s >= 3600) lv_label_set_text_fmt(tm_.time, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    else lv_label_set_text_fmt(tm_.time, "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    lv_obj_set_style_text_font(tm_.time, s >= 3600 ? th->big : th->digits, 0);
    lv_arc_set_value(tm_.arc, (int)((uint64_t)left / (uint32_t)tm_.set));
    int at = (int)((shell_local_time() + s) / 60 % 1440);
    if (tm_.running) lv_label_set_text_fmt(tm_.ends, th_label("Ends at %02d:%02d"), at / 60, at % 60);
    else lv_label_set_text(tm_.ends, th_label("Paused"));
    timer_state();
}

static void timer_chips(void)
{
    static const int ps[4] = {60, 180, 300, 600};
    for (int i = 0; i < 4; i++) th_chip_set(tm_.chip[i], tm_.set == ps[i]);
}

static void timer_set(int s)
{
    tm_.set = s, tm_.left = (uint32_t)s * 1000;
    timer_chips();
    timer_state();
}

static void timer_wheel(lv_obj_t *o, int v, bool done)
{
    int hms[3] = {tm_.set / 3600, tm_.set / 60 % 60, tm_.set % 60};
    for (int i = 0; i < 3; i++) if (o == tm_.wheel[i]) hms[i] = v;
    timer_set(hms[0] * 3600 + hms[1] * 60 + hms[2]);
    if (done) tools_save();
}

static void timer_preset(lv_event_t *e)
{
    int s = (int)(intptr_t)lv_event_get_user_data(e);
    timer_set(s);
    th_wheel_set(tm_.wheel[0], 0), th_wheel_set(tm_.wheel[1], s / 60), th_wheel_set(tm_.wheel[2], 0);
    sound_play(SFX_TAP);
    tools_save();
}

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
    if (timer_fresh()) {
        static const char *const unit[] = {"h", "min", "s"}, *const name[] = {"1m", "3m", "5m", "10m"};
        static const int ps[4] = {60, 180, 300, 600};
        for (int i = 0; i < 3; i++) {
            int x = 71 + i * 112, v = i == 0 ? tm_.set / 3600 : i == 1 ? tm_.set / 60 % 60 : tm_.set % 60;
            tm_.wheel[i] = th_wheel(tm_.scr, x, 86, 100, i ? 60 : 24, v, timer_wheel);
            lv_obj_align(th_text(tm_.scr, th->small, th->dim, unit[i]), LV_ALIGN_TOP_MID, x + 50 - SCR / 2, 46);
        }
        for (int i = 0; i < 4; i++) tm_.chip[i] = th_chip(tm_.scr, 57 + i * 90, 256, 82, 54, name[i], false, timer_preset, (void *)(intptr_t)ps[i]);
        timer_chips();
        wide_key(tm_.scr, 123, 326, 220, "Start", true, timer_start);
        timer_state();
        return;
    }
    tm_.arc = big_ring(tm_.scr);
    tm_.ends = th_text(tm_.scr, th->small, th->dim, "");
    lv_obj_align(tm_.ends, LV_ALIGN_TOP_MID, 0, 92);
    tm_.time = th_text(tm_.scr, th->digits, th->text, "");
    lv_obj_align(tm_.time, LV_ALIGN_CENTER, 0, -36);
    wide_key(tm_.scr, 78, 290, 150, "Cancel", false, timer_cancel);
    wide_key(tm_.scr, 238, 290, 150, tm_.running ? "Pause" : "Go on", true, timer_start);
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
    tm_.scr = lv_obj_create(scr);
    lv_obj_remove_style_all(tm_.scr);
    lv_obj_set_size(tm_.scr, SCR, SCR);
    lv_obj_remove_flag(tm_.scr, LV_OBJ_FLAG_SCROLLABLE);
    timer_paint();
    tm_.ui = lv_timer_create(timer_tick, 200, NULL);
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
    lv_obj_t *time, *cs, *rows[3], *left, *right;
    lv_timer_t *ui;
    lv_obj_t *grid; /* terminal */
    th_cell_t tc[147];
} sw;

static uint32_t sw_elapsed(void) { return sw.acc + (sw.running ? lv_tick_elaps(sw.start) : 0); }

static void sw_draw(lv_timer_t *t)
{
    (void)t;
    if (!sw.cs) return;
    uint32_t e = sw_elapsed();
    unsigned s = e / 1000, min = s / 60;
    char b[32];
    bool hours = min >= 60; /* 59:59.99, then 1:00:00 */
    if (TH_TERMINAL) {
        snprintf(b, sizeof b, "%02u:%02u", hours ? min / 60 % 100 : min, hours ? min % 60 : s % 60);
        th_blocks_show(sw.grid, sw.tc, b, sw.running || !e ? th->text : th->dim);
        if (hours) lv_label_set_text_fmt(sw.cs, ":%02u", s % 60);
    } else {
        if (hours) snprintf(b, sizeof b, "%u:%02u:%02u", min / 60, min % 60, s % 60);
        else snprintf(b, sizeof b, "%02u:%02u", min, s % 60);
        lv_label_set_text(sw.time, b);
        lv_obj_set_style_text_font(sw.time, hours ? th->big : th->digits, 0);
        lv_obj_set_style_text_color(sw.time, lv_color_hex(sw.running || !e ? th->text : th->dim), 0);
        if (hours) lv_label_set_text(sw.cs, "");
    }
    if (!hours) lv_label_set_text_fmt(sw.cs, ".%02u", (unsigned)(e / 10 % 100));
}

static void sw_paint(void) /* the keys and the last laps, newest first */
{
    if (!sw.cs) return;
    bool used = sw.running || sw.acc;
    for (int k = 0; k < 3; k++) {
        int i = sw.n - 1 - k;
        if (i < 0) { lv_label_set_text(sw.rows[k], ""); continue; }
        uint32_t lap = sw.laps[i] - (i ? sw.laps[i - 1] : 0);
        char name[16], v[24];
        snprintf(name, sizeof name, "Lap %d", i + 1);
        snprintf(v, sizeof v, "%02u:%02u.%02u", (unsigned)(lap / 60000), (unsigned)(lap / 1000 % 60), (unsigned)(lap / 10 % 100));
        if (TH_TERMINAL) th_leader(sw.rows[k], name, v, 234);
        else lv_label_set_text_fmt(sw.rows[k], "%s   %s", th_label(name), v);
    }
    lv_label_set_text(lv_obj_get_child(sw.left, 0), th_label(sw.running ? "Lap" : "Reset"));
    lv_obj_set_style_opa(sw.left, used ? LV_OPA_COVER : LV_OPA_40, 0);
    lv_label_set_text(lv_obj_get_child(sw.right, 0), th_label(sw.running ? "Stop" : used ? "Go on" : "Start"));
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
    int y = 0;
    if (TH_TERMINAL) {
        th_blocks(sw.tc, 97, 82, "00:00", 11, 9);
        sw.grid = th_cells(scr, sw.tc, 147);
        sw.cs = th_text_at(scr, th->body, th->dim, "", -1, 164);
        y = 4;
    } else {
        sw.time = th_text(scr, th->digits, th->text, "");
        lv_obj_align(sw.time, LV_ALIGN_CENTER, 0, -112);
        sw.cs = th_text(scr, th->body, th->dim, "");
        lv_obj_align(sw.cs, LV_ALIGN_CENTER, 0, -50);
    }
    for (int k = 0; k < 3; k++) {
        sw.rows[k] = th_text(scr, th->small, k ? th->dim : th->text, "");
        lv_obj_align(sw.rows[k], LV_ALIGN_TOP_MID, 0, 208 + y + k * 27);
    }
    sw.left = wide_key(scr, 78, 304, 150, "Reset", false, sw_lap);
    sw.right = wide_key(scr, 238, 304, 150, "Start", true, sw_go);
    sw_paint();
    sw.ui = lv_timer_create(sw_draw, 33, NULL);
}

void stopwatch_close(void)
{
    if (sw.ui) lv_timer_delete(sw.ui);
    sw.ui = NULL, sw.cs = NULL;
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
    char t[48];
    if (al.snoozed) {
        int left = (int)((int32_t)(al.snooze_at - lv_tick_get()) + 59999) / 60000;
        snprintf(t, sizeof t, "Snooze: %d min", left < 0 ? 0 : left);
    } else if (next < 0) snprintf(t, sizeof t, "Alarms");
    else if (next >= 1440) snprintf(t, sizeof t, "In %d d %d h", next / 1440, next / 60 % 24);
    else snprintf(t, sizeof t, "In %d h %02d min", next / 60, next % 60);
    lv_label_set_text(al.next, th_label(t));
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

static void alarm_toggle(lv_event_t *e)
{
    alarm_t *a = &al.list[(int)(intptr_t)lv_event_get_user_data(e)];
    a->on = !a->on;
    lv_obj_t *chip = lv_event_get_current_target_obj(e);
    th_chip_set(chip, a->on);
    lv_label_set_text(lv_obj_get_child(chip, 0), th_label(a->on ? "On" : "Off"));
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

static void alarm_day(lv_event_t *e)
{
    alarm_t *a = &al.list[al.edit];
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    a->days ^= (uint8_t)(1 << d);
    th_chip_set(lv_event_get_current_target_obj(e), a->days >> d & 1);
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
        for (int i = 0; i < al.n; i++) {
            const alarm_t *a = &al.list[i];
            char t[40];
            snprintf(t, sizeof t, "%02d:%02d", a->h, a->m);
            lv_obj_t *r = th_row(list, t, NULL, alarm_edit, (void *)(intptr_t)i), *l = lv_obj_get_child(r, 0);
            lv_obj_set_height(r, 80);
            lv_obj_set_style_text_font(l, th->body, 0);
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 20, -15);
            alarm_days(a->days, t, sizeof t);
            lv_obj_align(th_text(r, th->small, th->dim, t), LV_ALIGN_LEFT_MID, 20, 17);
            th_chip(r, 270, 14, 78, 52, a->on ? "On" : "Off", a->on, alarm_toggle, (void *)(intptr_t)i);
        }
        if (al.n < ALARMS) th_row(list, "+ New alarm", NULL, alarm_edit, (void *)(intptr_t)al.n);
        alarm_state();
        return;
    }
    const alarm_t *a = &al.list[al.edit];
    al.days = th_title(al.scr, "");
    char t[40];
    alarm_days(a->days, t, sizeof t);
    lv_label_set_text(al.days, th_label(t));
    al_wheel[0] = th_wheel(al.scr, 113, 66, 112, 24, a->h, alarm_wheel);
    al_wheel[1] = th_wheel(al.scr, 241, 66, 112, 60, a->m, alarm_wheel);
    static const char *const day[] = {"M", "T", "W", "T", "F", "S", "S"};
    for (int i = 0; i < 7; i++) th_chip(al.scr, 41 + i * 55, 236, 50, 54, day[i], a->days >> i & 1, alarm_day, (void *)(intptr_t)i);
    wide_key(al.scr, 78, 310, 150, "Delete", false, alarm_delete);
    wide_key(al.scr, 238, 310, 150, "Done", true, alarm_done);
    alarm_state();
}

void alarms_open(lv_obj_t *scr)
{
    al.edit = -1;
    al.scr = lv_obj_create(scr);
    lv_obj_remove_style_all(al.scr);
    lv_obj_set_size(al.scr, SCR, SCR);
    lv_obj_remove_flag(al.scr, LV_OBJ_FLAG_SCROLLABLE);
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
