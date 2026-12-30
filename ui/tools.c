/* The utility apps: passwords, alarm, find my iPhone, settings, screen and sound, weather, calculator. */
#include "extra.h"
#include "lvgl.h"
#include "phone.h"
#include "power.h"
#include "rng.h"
#include "shell.h"
#include "sound.h"
#include "step.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SCR 466
#define CX (SCR / 2)

static lv_obj_t *title(lv_obj_t *scr, const char *text)
{
    lv_obj_t *l = th_text(scr, th->small, th->dim, text);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_set_style_text_letter_space(l, 3, 0);
    return l;
}

/* ================= password generator ================= */
static struct {
    lv_obj_t *out, *lenlab, *modelab, *m1, *m2;
    lv_timer_t *tm;
    char pw[32];
    int len, pin, sym, num;
} pw = {.len = 16, .sym = 1, .num = 1};

static void pw_gen(void)
{
    if (pw.pin) {
        /* digits only */
        if (pw.len < 4) pw.len = 4;
        if (pw.len > 20) pw.len = 20;
        for (int i = 0; i < pw.len; i++) pw.pw[i] = (char)('0' + (rng_u32() % 10));
        pw.pw[pw.len] = 0;
    } else {
        if (pw.len < 4) pw.len = 4;
        if (pw.len > 20) pw.len = 20;
        rng_password(pw.pw, pw.len, false, true);
    }
    if (pw.out) lv_label_set_text(pw.out, pw.pw);
    if (pw.lenlab) lv_label_set_text_fmt(pw.lenlab, "%d", pw.len);
    if (pw.modelab) lv_label_set_text(pw.modelab, th_label(pw.pin ? "Digits" : "Letters and digits"));
    if (pw.m1) lv_obj_set_style_border_color(pw.m1, lv_color_hex(pw.pin ? th->accent : 0x2A2A2A), 0);
    if (pw.m2) lv_obj_set_style_border_color(pw.m2, lv_color_hex(!pw.pin ? th->accent : 0x2A2A2A), 0);
    sound_play(SFX_OK);
}

static void pw_more(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    pw.len += d;
    if (pw.len < 4) pw.len = 4;
    if (pw.len > 20) pw.len = 20;
    pw_gen();
}

static void pw_toggle(lv_event_t *e)
{
    pw.pin = (int)(intptr_t)lv_event_get_user_data(e);
    if (pw.len > 20) pw.len = 20;
    if (pw.len < 4) pw.len = 4;
    pw_gen();
}

static void pw_make(lv_event_t *e) { (void)e; pw_gen(); }

void tool_pass_open(lv_obj_t *scr)
{
    title(scr, "Passwords");
    pw.modelab = th_text(scr, th->small, th->accent, "Letters and digits");
    lv_obj_align(pw.modelab, LV_ALIGN_CENTER, 0, -142);

    pw.out = th_text(scr, th->body, th->text, "");
    lv_obj_set_width(pw.out, 340);
    lv_label_set_long_mode(pw.out, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(pw.out, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(pw.out, LV_ALIGN_CENTER, 0, -78);

    lv_obj_t *minus = th_button(scr, "-", false, NULL);
    lv_obj_set_size(minus, 58, 44);
    lv_obj_align(minus, LV_ALIGN_CENTER, -98, -10);
    lv_obj_add_event_cb(minus, pw_more, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    pw.lenlab = th_text(scr, th->body, th->text, "12");
    lv_obj_align(pw.lenlab, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *plus = th_button(scr, "+", false, NULL);
    lv_obj_set_size(plus, 58, 44);
    lv_obj_align(plus, LV_ALIGN_CENTER, 98, -10);
    lv_obj_add_event_cb(plus, pw_more, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    pw.m1 = lv_button_create(scr);
    lv_obj_set_size(pw.m1, 132, 42);
    lv_obj_align(pw.m1, LV_ALIGN_CENTER, -72, 70);
    lv_obj_set_style_radius(pw.m1, th->radius, 0);
    lv_obj_set_style_bg_opa(pw.m1, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pw.m1, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(pw.m1, 1, 0);
    lv_obj_set_style_border_color(pw.m1, lv_color_hex(0x2A2A2A), 0);
    th_press(pw.m1, 0x141414);
    lv_obj_add_event_cb(pw.m1, pw_toggle, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    { lv_obj_t *l = th_text(pw.m1, th->small, th->text, "Digits"); lv_obj_center(l); }

    pw.m2 = lv_button_create(scr);
    lv_obj_set_size(pw.m2, 170, 42);
    lv_obj_align(pw.m2, LV_ALIGN_CENTER, 86, 70);
    lv_obj_set_style_radius(pw.m2, th->radius, 0);
    lv_obj_set_style_bg_opa(pw.m2, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pw.m2, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(pw.m2, 1, 0);
    lv_obj_set_style_border_color(pw.m2, lv_color_hex(th->accent), 0);
    th_press(pw.m2, 0x141414);
    lv_obj_add_event_cb(pw.m2, pw_toggle, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    { lv_obj_t *l = th_text(pw.m2, th->small, th->text, "Letters"); lv_obj_center(l); }

    lv_obj_t *gen = th_button(scr, "New password", true, pw_make);
    lv_obj_set_size(gen, 220, 54);
    lv_obj_align(gen, LV_ALIGN_CENTER, 0, 140);

    pw.len = 12;
    pw.pin = 0;
    pw.sym = 0;
    pw.num = 1;
    pw_gen();
}

void tool_pass_close(void) { pw.out = NULL; pw.m1 = NULL; pw.m2 = NULL; }

/* ================= alarm ================= */
static struct {
    int h, m;
    bool on, ringing;
    lv_obj_t *time, *status, *enable;
    lv_timer_t *check, *repeat;
    lv_obj_t *overlay;
    int64_t last; /* the minute it last rang in, or was set in: that minute does not ring (again) */
} al = {.h = 7, .m = 30, .last = -1};

static void alarm_save(void);
static void alarm_overlay(void);

static int64_t alarm_now(void) { return shell_local_time() / 60; } /* minutes, local */

static int alarm_minutes(void)
{
    int d = al.h * 60 + al.m - (int)(alarm_now() % (24 * 60));
    return d <= 0 ? d + 24 * 60 : d;
}

static void al_paint(void)
{
    if (!al.time) return;
    lv_label_set_text_fmt(al.time, "%02d:%02d", al.h, al.m);
    int d = alarm_minutes();
    lv_label_set_text_fmt(al.status, th_label(al.on ? "In %d h %02d min" : "Alarm is off"), d / 60, d % 60);
    lv_obj_t *l = lv_obj_get_child(al.enable, 0);
    lv_label_set_text(l, th_label(al.on ? "Turn off" : "Turn on"));
    lv_obj_set_style_bg_color(al.enable, lv_color_hex(al.on ? th->good : th->panel), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(al.on ? th->bg : th->text), 0);
}

static void (*alarm_cb)(void);
void tools_on_alarm_save(void (*cb)(void)) { alarm_cb = cb; }

static void alarm_save(void)
{
    if (alarm_cb) alarm_cb();
}

static void al_step(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    int d = k & 1 ? 1 : -1;
    if (k < 2) al.h = (al.h + d + 24) % 24;
    else al.m = (al.m + d + 60) % 60;
    al.last = alarm_now();
    al_paint();
    sound_play(SFX_TICK);
    alarm_save();
}

void tool_alarm_toggle(void)
{
    al.on = !al.on;
    al.last = alarm_now();
    al_paint();
    sound_play(al.on ? SFX_OK : SFX_TAP);
    alarm_save();
}

static void al_toggle(lv_event_t *e) { (void)e; tool_alarm_toggle(); }

static void al_stop(lv_event_t *e)
{
    (void)e;
    al.ringing = false;
    power_keep(PWR_ALARM, false);
    sound_stop();
    sound_force(false);
    if (al.overlay) lv_obj_delete(al.overlay), al.overlay = NULL;
    if (al.repeat) lv_timer_delete(al.repeat), al.repeat = NULL;
    al_paint();
}

static void al_repeat(lv_timer_t *t)
{
    (void)t;
    if (al.ringing) sound_play(SFX_ALARM);
}

static void alarm_overlay(void)
{
    al.overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(al.overlay);
    lv_obj_set_size(al.overlay, SCR, SCR);
    th_screen(al.overlay);
    lv_obj_add_flag(al.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = th_text(al.overlay, th->big ? th->big : th->body, th->accent, "ALARM");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, -110);
    lv_obj_t *t = th_text(al.overlay, th->digits, th->text, "");
    lv_label_set_text_fmt(t, "%02d:%02d", al.h, al.m);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *b = th_button(al.overlay, "Stop", true, al_stop);
    lv_obj_set_size(b, 200, 64);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 150);
}

static void alarm_check(lv_timer_t *t)
{
    (void)t;
    if (!al.on || al.ringing) return;
    int64_t now = alarm_now();
    if (now % (24 * 60) != al.h * 60 + al.m || now == al.last) return;
    al.last = now;
    al.ringing = true;
    power_wake();
    power_keep(PWR_ALARM, true);
    sound_force(true);
    sound_play(SFX_ALARM);
    alarm_overlay();
    al.repeat = lv_timer_create(al_repeat, 3200, NULL);
}

static void al_plus(lv_event_t *e) { al_step(e); }

void tool_alarm_open(lv_obj_t *scr)
{
    al.time = th_text(scr, th->digits, th->text, "");
    lv_obj_align(al.time, LV_ALIGN_CENTER, 0, -20);
    static const int bx[4] = {-86, -86, 86, 86}, by[4] = {58, -98, 58, -98}; /* hours, minutes: - below, + above */
    static const char *sym[] = {"-", "+", "-", "+"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *b = th_button(scr, sym[i], false, NULL);
        lv_obj_set_size(b, 96, 48), lv_obj_set_style_min_height(b, 0, 0);
        lv_obj_align(b, LV_ALIGN_CENTER, bx[i], by[i]);
        lv_obj_add_event_cb(b, al_plus, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    al.status = th_text(scr, th->small, th->dim, "");
    lv_obj_align(al.status, LV_ALIGN_CENTER, 0, 104);
    al.enable = th_button(scr, "Turn on", true, al_toggle);
    lv_obj_set_size(al.enable, 190, 52);
    lv_obj_align(al.enable, LV_ALIGN_CENTER, 0, 154);
    al_paint();
}

void tool_alarm_close(void) { al.time = NULL; }

void tool_alarm_get(int *h, int *m, bool *on)
{
    if (h) *h = al.h;
    if (m) *m = al.m;
    if (on) *on = al.on;
}

void tool_alarm_set(int h, int m, bool on)
{
    al.h = h < 0 ? 0 : h > 23 ? 23 : h;
    al.m = m < 0 ? 0 : m > 59 ? 59 : m;
    al.on = on;
}

/* ================= find my iPhone ================= */
static struct {
    lv_obj_t *status, *pulse;
    lv_timer_t *timer;
    int left;
} fp;

static void fp_paint(void)
{
    if (!fp.status) return;
    if (fp.left > 0) lv_label_set_text(fp.status, th_label("Sending the signal"));
    else if (!phone_connected() && !phone_host_on()) lv_label_set_text(fp.status, th_label("Not connected"));
    else lv_label_set_text(fp.status, th_label("Ready"));
    lv_obj_set_style_bg_opa(fp.pulse, fp.left > 0 ? LV_OPA_40 : LV_OPA_10, 0);
}

static void fp_tick(lv_timer_t *t)
{
    (void)t;
    if (fp.left <= 0) {
        sound_stop();
        lv_timer_delete(fp.timer), fp.timer = NULL;
        fp.timer = NULL;
        fp_paint();
        return;
    }
    /* send media/volume pulses over BLE HID (phone and/or computer) */
    if (phone_connected()) {
        phone_send(PHONE_VOL_UP, 0);
        if ((fp.left % 4) == 1) phone_send(PHONE_PLAY_PAUSE, 0);
    }
    if (phone_host_on()) {
        phone_host_send(HOST_VOL_UP, 0, 0);
        if ((fp.left % 4) == 1) phone_host_send(HOST_PLAY_PAUSE, 0, 0);
    }
    sound_play(SFX_TICK);
    fp.left--;
    fp_paint();
}

static void fp_go(lv_event_t *e)
{
    (void)e;
    if (fp.left > 0) return;
    if (!phone_connected() && !phone_host_on()) {
        if (fp.status) lv_label_set_text(fp.status, th_label("Connect the iPhone first"));
        sound_play(SFX_ERR);
        return;
    }
    if (fp.timer) lv_timer_delete(fp.timer);
    fp.left = 18;
    fp_paint();
    if (phone_connected()) { phone_send(PHONE_VOL_UP, 0); phone_send(PHONE_PLAY_PAUSE, 0); }
    if (phone_host_on()) { phone_host_send(HOST_VOL_UP, 0, 0); phone_host_send(HOST_PLAY_PAUSE, 0, 0); }
    sound_play(SFX_OK);
    fp.timer = lv_timer_create(fp_tick, 350, NULL);
}

void tool_find_open(lv_obj_t *scr)
{
    title(scr, "Find iPhone");
    fp.pulse = th_box(scr, CX - 120, CX - 140, 240, 240, LV_RADIUS_CIRCLE, th->accent);
    lv_obj_set_style_bg_opa(fp.pulse, LV_OPA_10, 0);
    lv_obj_t *i = th_text(scr, th->body, th->text, ")))");
    lv_obj_align(i, LV_ALIGN_CENTER, 0, -18);
    fp.status = th_text(scr, th->small, th->dim, "");
    lv_obj_set_width(fp.status, 320);
    lv_label_set_long_mode(fp.status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(fp.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(fp.status, LV_ALIGN_CENTER, 0, 58);
    lv_obj_t *b = th_button(scr, "Start", true, fp_go);
    lv_obj_set_size(b, 200, 56);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 136);
    lv_obj_t *h = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, th_label("Plays loud music"));
    lv_obj_align(h, LV_ALIGN_CENTER, 0, 182);
    fp.left = 0;
    fp_paint();
}

void tool_find_close(void)
{
    if (fp.timer) lv_timer_delete(fp.timer), fp.timer = NULL;
    fp.left = 0;
    fp.status = NULL;
}


/* ================= settings ================= */
static struct { lv_obj_t *val[3]; int bright; void (*bright_cb)(int); void (*save_cb)(void); } stg = {.bright = 80};
void tools_on_settings_save(void (*cb)(void)) { stg.save_cb = cb; }
void tools_on_brightness(void (*cb)(int pct)) { stg.bright_cb = cb; }
void tool_settings_brightness(int pct) { stg.bright = pct < 10 ? 10 : pct > 100 ? 100 : pct; }

static void stg_save(void) { if (stg.save_cb) stg.save_cb(); }

static void stg_paint(void)
{
    if (!stg.val[0]) return;
    static const char *faces[] = {"Cyberpunk", "Matrix", "Analog", "Minimal", "Sport"};
    lv_label_set_text(stg.val[0], faces[shell_face() % 5]);
    lv_label_set_text(stg.val[1], th->name);
    char b[32];
    int to = power_timeout();
    if (to <= 0) snprintf(b, sizeof b, "Never"); else snprintf(b, sizeof b, "%d s", to);
    lv_label_set_text(stg.val[2], b);
}

static void stg_tap(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    switch (idx) {
    case 0:
        shell_set_face((shell_face() + 1) % 5);
        break;
    case 1:
        shell_set_theme((theme_index() + 1) % TH_COUNT);
        return; /* rebuilds screen */
    case 2: {
        static const int opts[] = {15, 30, 60, 120, 300, 0};
        static int oi = 1;
        int cur = power_timeout();
        for (int i = 0; i < 6; i++) if (opts[i] == cur) { oi = i; break; }
        oi = (oi + 1) % 6;
        shell_set_timeout(opts[oi]);
        break;
    }
    }
    stg_paint();
    stg_save();
    sound_play(SFX_TICK);
}

void tool_settings_open(lv_obj_t *scr)
{
    title(scr, "Settings");
    static const char *names[] = {"Face", "Theme", "Sleep"};
    for (int i = 0; i < 3; i++) {
        int y = 138 + i * 78;
        lv_obj_t *row = th_box(scr, 58, y, 350, 62, 18, 0x141414);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, stg_tap, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(0x2A2A2A), 0);
        lv_obj_set_style_pad_hor(row, 20, 0);
        lv_obj_t *l = th_text(row, th->small, th->dim, names[i]);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 20, 0);
        stg.val[i] = th_text(row, th->body, th->text, "");
        lv_obj_align(stg.val[i], LV_ALIGN_RIGHT_MID, -20, 0);
    }
    stg_paint();
}

void tool_settings_close(void)
{
    for (int i = 0; i < 3; i++) stg.val[i] = NULL;
}

/* ================= screen and sound ================= */
static struct { lv_obj_t *bval, *vval, *bbar, *vbar, *bmute, *bcol, *vcol; } ds;

static void ds_paint(void)
{
    if (!ds.bval) return;
    int b = stg.bright;
    if (b < 10) b = 10;
    if (b > 100) b = 100;
    lv_label_set_text_fmt(ds.bval, "%d%%", b);
    th_fit(ds.bval, 142);
    lv_bar_set_value(ds.bbar, b, LV_ANIM_ON);

    int v = sound_muted() ? 0 : (int)(sound_level() * 100 + 0.5f);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (sound_muted() || v == 0) lv_label_set_text(ds.vval, "OFF");
    else lv_label_set_text_fmt(ds.vval, "%d%%", v);
    th_fit(ds.vval, 142);
    lv_bar_set_value(ds.vbar, sound_muted() ? 0 : v, LV_ANIM_ON);
    if (ds.bmute) {
        bool on = sound_muted() || v == 0;
        lv_obj_set_style_bg_color(ds.bmute, lv_color_hex(0x141414), 0);
        lv_obj_set_style_border_color(ds.bmute, lv_color_hex(on ? th->accent : 0x2A2A2A), 0);
        lv_obj_t *l = lv_obj_get_child(ds.bmute, 0);
        if (l) lv_obj_set_style_text_color(l, lv_color_hex(on ? th->text : th->dim), 0);
    }
}

static int ds_snap10(int v)
{
    v = (v + 5) / 10 * 10;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return v;
}

static void ds_set_bright(int v)
{
    v = ds_snap10(v);
    if (v < 10) v = 10;
    if (v == stg.bright) return;
    stg.bright = v;
    if (stg.bright_cb) stg.bright_cb(stg.bright);
    stg_save();
    ds_paint();
}

static void ds_set_vol(int v)
{
    v = ds_snap10(v);
    int cur = sound_muted() ? 0 : (int)(sound_level() * 100 + 0.5f);
    if (v <= 0) {
        if (cur == 0 && sound_muted()) return;
        sound_mute(true);
        sound_set_volume(0);
    } else {
        if (!sound_muted() && v == cur) return;
        sound_mute(false);
        sound_set_volume(v / 100.0f);
    }
    stg_save();
    ds_paint();
}

static int ds_y_to_val(lv_obj_t *bar)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    lv_area_t a;
    lv_obj_get_coords(bar, &a);
    int h = a.y2 - a.y1;
    if (h < 1) h = 1;
    int v = (a.y2 - p.y) * 100 / h;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return v;
}

static void ds_bdrag(lv_event_t *e)
{
    (void)e;
    ds_set_bright(ds_y_to_val(ds.bbar));
}

static void ds_vdrag(lv_event_t *e)
{
    (void)e;
    ds_set_vol(ds_y_to_val(ds.vbar));
}

static void ds_mute(lv_event_t *e)
{
    (void)e;
    if (sound_muted() || sound_level() < 0.01f) {
        sound_mute(false);
        sound_set_volume(0.5f);
    } else {
        sound_mute(true);
        sound_set_volume(0);
    }
    stg_save();
    ds_paint();
    sound_play(SFX_TAP);
}

static lv_obj_t *ds_col(lv_obj_t *scr, int x, const char *name, lv_obj_t **val, lv_obj_t **bar,
                        lv_event_cb_t drag)
{
    lv_obj_t *col = th_box(scr, x, 92, 150, 304, 28, 0x101010);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_add_flag(col, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(col, drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(col, drag, LV_EVENT_PRESSING, NULL);

    lv_obj_t *n = th_text(col, th->small, th->dim, name);
    lv_obj_align(n, LV_ALIGN_TOP_MID, 0, 10);

    *val = th_text(col, th->big ? th->big : th->body, th->text, "");
    lv_obj_align(*val, LV_ALIGN_CENTER, 0, 65 - 152);

    *bar = lv_bar_create(col);
    lv_obj_set_size(*bar, 72, 140);
    lv_obj_align(*bar, LV_ALIGN_TOP_MID, 0, 94);
    lv_bar_set_range(*bar, 0, 100);
    lv_bar_set_orientation(*bar, LV_BAR_ORIENTATION_VERTICAL);
    lv_obj_set_style_bg_color(*bar, lv_color_hex(0x1C1C1E), 0);
    lv_obj_set_style_bg_opa(*bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(*bar, lv_color_hex(th->accent), LV_PART_INDICATOR);
    lv_obj_set_style_radius(*bar, 28, 0);
    lv_obj_set_style_radius(*bar, 28, LV_PART_INDICATOR);
    lv_obj_set_style_anim_duration(*bar, 80, 0);
    lv_obj_add_flag(*bar, LV_OBJ_FLAG_EVENT_BUBBLE);
    return col;
}

void tool_display_open(lv_obj_t *scr)
{
    title(scr, "Display & sound");
    ds.bcol = ds_col(scr, 72, "Light", &ds.bval, &ds.bbar, ds_bdrag);
    ds.vcol = ds_col(scr, 244, "Sound", &ds.vval, &ds.vbar, ds_vdrag);

    ds.bmute = lv_button_create(ds.vcol);
    lv_obj_set_size(ds.bmute, 110, 48);
    lv_obj_align(ds.bmute, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_radius(ds.bmute, th->radius, 0);
    lv_obj_set_style_bg_opa(ds.bmute, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ds.bmute, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(ds.bmute, 1, 0);
    lv_obj_set_style_border_color(ds.bmute, lv_color_hex(0x2A2A2A), 0);
    lv_obj_add_event_cb(ds.bmute, ds_mute, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = th_text(ds.bmute, th->small, th->dim, "Off");
    lv_obj_center(l);
    ds_paint();
}

void tool_display_close(void)
{
    ds.bval = ds.vval = ds.bbar = ds.vbar = ds.bmute = ds.bcol = ds.vcol = NULL;
}

/* ================= weather ================= */
static struct {
    int temp, code, hum, wind;
    int ht[4], hc[4], hn;
    bool has;
} wt; /* empty until real data comes */

static const char *wt_label(int code)
{
    if (code == 0) return "Clear";
    if (code <= 3) return "Cloudy";
    if (code <= 48) return "Fog";
    if (code <= 67) return "Rain";
    if (code <= 77) return "Snow";
    if (code <= 82) return "Heavy rain";
    if (code <= 99) return "Storm";
    return "Unknown";
}

static const char *wt_icon(int code)
{
    if (code == 0) return "SUN";
    if (code <= 3) return "CLOUD";
    if (code <= 48) return "FOG";
    if (code <= 67) return "RAIN";
    if (code <= 77) return "SNOW";
    if (code <= 99) return "STORM";
    return "--";
}

void tool_weather_set(int temp_c, int code, int hum, int wind_ms, const int *next_temp, const int *next_code, int n)
{
    wt.temp = temp_c; wt.code = code; wt.hum = hum; wt.wind = wind_ms; wt.has = true;
    wt.hn = n > 4 ? 4 : n;
    for (int i = 0; i < wt.hn; i++) { wt.ht[i] = next_temp ? next_temp[i] : 0; wt.hc[i] = next_code ? next_code[i] : 0; }
}

void tool_weather_open(lv_obj_t *scr)
{
    title(scr, "Weather");
    char b[64];
    lv_obj_t *t = th_text(scr, th->digits, th->text, "");
    if (wt.has) snprintf(b, sizeof b, "%d°", wt.temp); else snprintf(b, sizeof b, "--");
    lv_label_set_text(t, b);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 128 - CX);
    shell_state("weather has=%d temp=%d hours=%d", wt.has, wt.temp, wt.hn);

    lv_obj_t *cond = th_text(scr, th->body, th->accent, wt.has ? wt_label(wt.code) : "No data yet");
    lv_obj_align(cond, LV_ALIGN_TOP_MID, 0, 172);
    if (!wt.has) {
        lv_obj_align(th_text(scr, th->small, th->dim, "Open the web panel\nto load the weather"), LV_ALIGN_TOP_MID, 0, 230);
        return;
    }

    snprintf(b, sizeof b, "Wind %d m/s   Humidity %d%%", wt.wind, wt.hum);
    lv_obj_t *meta = th_text(scr, th->small, th->dim, b);
    lv_obj_align(meta, LV_ALIGN_TOP_MID, 0, 212);

    static const char *lbl[4] = {"+1 h", "+3 h", "+6 h", "+12 h"};
    for (int i = 0; i < wt.hn; i++) {
        int x = 67 + i * 84;
        lv_obj_t *card = th_box(scr, x, 254, 80, 108, 12, 0x141414);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0x2A2A2A), 0);
        lv_obj_t *h = th_text(card, th->tiny ? th->tiny : th->small, th->dim, lbl[i]);
        lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 8);
        lv_obj_t *it = th_text(card, th->tiny ? th->tiny : th->small, th->accent, wt_icon(wt.hc[i]));
        lv_obj_align(it, LV_ALIGN_TOP_MID, 0, 38);
        snprintf(b, sizeof b, "%d°", wt.ht[i]);
        lv_obj_t *vt = th_text(card, th->body, th->text, b);
        lv_obj_align(vt, LV_ALIGN_TOP_MID, 0, 68);
    }
}

void tool_weather_close(void) {}

/* ================= calculator ================= */
static struct {
    lv_obj_t *expr, *res;
    char a[32], b[32], op;
    bool entering_b, just_eq, err;
} ca;

static void ca_show(void)
{
    if (!ca.res) return;
    char ex[80] = "";
    if (ca.a[0]) {
        snprintf(ex, sizeof ex, "%s", ca.a);
        if (ca.op) {
            char o = ca.op == '/' ? '/' : ca.op == '*' ? 'x' : ca.op;
            size_t n = strlen(ex);
            snprintf(ex + n, sizeof ex - n, " %c %s", o, ca.entering_b ? ca.b : "");
        }
    }
    lv_label_set_text(ca.expr, ex);
    const char *r = ca.err ? "ERROR" : (ca.entering_b ? (ca.b[0] ? ca.b : "0") : (ca.a[0] ? ca.a : "0"));
    lv_label_set_text(ca.res, r);
    th_fit(ca.res, 270);
    shell_state("calc %s", r);
}

static void ca_clear(void) /* the numbers only: the labels stay */
{
    ca.a[0] = ca.b[0] = ca.op = 0;
    ca.entering_b = ca.just_eq = ca.err = false;
    ca_show();
}

static double ca_val(const char *s)
{
    double v = 0, sign = 1, base = 1;
    bool frac = false;
    if (!s || !*s) return 0;
    if (*s == '-') sign = -1, s++;
    for (; *s; s++) {
        if (*s == '.') { frac = true; continue; }
        if (*s < '0' || *s > '9') continue;
        if (!frac) v = v * 10 + (*s - '0');
        else base *= 10, v = v + (*s - '0') / base;
    }
    return sign * v;
}

static void ca_fmt(double v, char *out, size_t n)
{
    if (isnan(v) || isinf(v) || fabs(v) > 999999999.0) { snprintf(out, n, "ERROR"); return; }
    double r = round(v * 100000000.0) / 100000000.0;
    if (fabs(r - round(r)) < 0.0000001) snprintf(out, n, "%.0f", r);
    else {
        snprintf(out, n, "%.8f", r);
        size_t L = strlen(out);
        while (L > 1 && out[L - 1] == '0') out[--L] = 0;
        if (L > 1 && out[L - 1] == '.') out[--L] = 0;
    }
    if (!strcmp(out, "-0")) strcpy(out, "0");
}

static bool ca_eval(void)
{
    if (!ca.a[0] || !ca.op || !ca.b[0]) return false;
    double a = ca_val(ca.a), b = ca_val(ca.b), v = 0;
    switch (ca.op) {
    case '+': v = a + b; break;
    case '-': v = a - b; break;
    case '*': v = a * b; break;
    case '/': if (fabs(b) < 1e-12) { ca.err = true; return false; } v = a / b; break;
    default: return false;
    }
    ca_fmt(v, ca.a, sizeof ca.a);
    if (!strcmp(ca.a, "ERROR")) { ca.err = true; return false; }
    ca.b[0] = 0; ca.op = 0; ca.entering_b = false;
    return true;
}

static void ca_input(const char *key)
{
    if (!key || !*key) return;
    if (!strcmp(key, "C") || !strcmp(key, "AC")) { ca_clear(); sound_play(SFX_TAP); return; }
    if (ca.err) ca_clear();
    if (!strcmp(key, "±")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!t[0] || !strcmp(t, "0")) return;
        if (t[0] == '-') memmove(t, t + 1, strlen(t));
        else { size_t n = strlen(t); if (n < 15) { memmove(t + 1, t, n + 1); t[0] = '-'; } }
        ca_show(); sound_play(SFX_TICK); return;
    }
    if (!strcmp(key, "<")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        size_t n = strlen(t);
        if (n) t[n - 1] = 0;
        ca_show(); sound_play(SFX_TICK); return;
    }
    if (!strcmp(key, "%")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!t[0]) return;
        double v = ca_val(t) / 100.0;
        ca_fmt(v, t, 32);
        if (!strcmp(t, "ERROR")) ca.err = true;
        ca_show(); sound_play(SFX_TICK); return;
    }
    if (!strcmp(key, "=")) {
        if (ca.op && ca.b[0]) { ca_eval(); ca.just_eq = true; ca_show(); sound_play(ca.err ? SFX_ERR : SFX_OK); }
        return;
    }
    if (!strcmp(key, "+") || !strcmp(key, "-") || !strcmp(key, "*") || !strcmp(key, "/")) {
        if (ca.a[0] && ca.op && ca.b[0]) ca_eval();
        if (ca.err) { ca_show(); return; }
        if (!ca.a[0]) strcpy(ca.a, "0");
        ca.op = key[0]; ca.entering_b = true; ca.just_eq = false;
        ca_show(); sound_play(SFX_TICK); return;
    }
    if (!strcmp(key, ".")) {
        if (ca.just_eq && !ca.entering_b) ca_clear();
        char *t = ca.entering_b ? ca.b : ca.a;
        if (strchr(t, '.')) return;
        if (!t[0]) strcpy(t, "0");
        size_t n = strlen(t);
        if (n < 12) { t[n] = '.'; t[n + 1] = 0; }
        ca_show(); sound_play(SFX_TICK); return;
    }
    if (key[0] >= '0' && key[0] <= '9') {
        if (ca.just_eq && !ca.entering_b) { ca.a[0] = 0; ca.just_eq = false; }
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!strcmp(t, "0")) t[0] = 0;
        size_t n = strlen(t);
        if (n < 12) { t[n] = key[0]; t[n + 1] = 0; }
        ca_show(); sound_play(SFX_TICK);
    }
}

static void ca_btn_cb(lv_event_t *e)
{
    ca_input((const char *)lv_event_get_user_data(e));
}

static lv_obj_t *ca_key(lv_obj_t *scr, int x, int y, int w, int h, const char *txt, uint32_t fill, uint32_t ink, const char *key)
{
    lv_obj_t *b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, h / 2, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    th_press(b, fill);
    lv_obj_add_event_cb(b, ca_btn_cb, LV_EVENT_CLICKED, (void *)key);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, th->body, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(ink), 0);
    lv_obj_center(l);
    return b;
}

void tool_calc_open(lv_obj_t *scr)
{
    memset(&ca, 0, sizeof ca);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);

    ca.expr = th_text(scr, th->small, 0x8E8E93, "");
    lv_obj_set_width(ca.expr, 260);
    lv_obj_set_height(ca.expr, 22);
    lv_label_set_long_mode(ca.expr, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ca.expr, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ca.expr, LV_ALIGN_TOP_MID, 0, 82);

    ca.res = th_text(scr, th->big ? th->big : th->body, 0xFFFFFF, "0");
    lv_obj_set_width(ca.res, 272);
    lv_label_set_long_mode(ca.res, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ca.res, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ca.res, LV_ALIGN_CENTER, 0, 134 - CX);

    /* Apple Watch style: C ± % /  7 8 9 x  4 5 6 -  1 2 3 +  0 . = */
    static const char *const keys[5][4] = {
        {"C", "±", "%", "/"},
        {"7", "8", "9", "*"},
        {"4", "5", "6", "-"},
        {"1", "2", "3", "+"},
        {"0", ".", "=", "="}
    };
    static const char *const show[5][4] = {
        {"C", "±", "%", "÷"},
        {"7", "8", "9", "×"},
        {"4", "5", "6", "-"},
        {"1", "2", "3", "+"},
        {"0", ".", "=", "="}
    };

    int bw = 62, bh = 46, gap = 8;
    int grid_w = bw * 4 + gap * 3;
    int x0 = (SCR - grid_w) / 2;
    int y0 = 164;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            uint32_t fill = 0x1C1C1E;
            uint32_t ink = 0xFFFFFF;
            if (c == 3) { fill = 0xFF9F0A; ink = 0xFFFFFF; }
            else if (r == 0) { fill = 0x333333; ink = 0xFFFFFF; }
            ca_key(scr, x0 + c * (bw + gap), y0 + r * (bh + gap), bw, bh, show[r][c], fill, ink, keys[r][c]);
        }
    }
    int y4 = y0 + 4 * (bh + gap);
    ca_key(scr, x0, y4, bw * 2 + gap, bh, "0", 0x1C1C1E, 0xFFFFFF, "0");
    ca_key(scr, x0 + 2 * (bw + gap), y4, bw, bh, ".", 0x1C1C1E, 0xFFFFFF, ".");
    ca_key(scr, x0 + 3 * (bw + gap), y4, bw, bh, "=", 0xFF9F0A, 0xFFFFFF, "=");
    ca_show();
}

void tool_calc_close(void)
{
    ca.expr = NULL;
    ca.res = NULL;
}

void tools_init(void)
{
    al.check = lv_timer_create(alarm_check, 5000, NULL);
}
