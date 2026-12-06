/* The utility apps: anti-AFK, macro pad, bezel wheel, passwords, steps, compass, alarm, find my iPhone. */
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

static lv_obj_t *chip(lv_obj_t *scr, int x, int y, int w, const char *text, bool on, lv_event_cb_t cb, void *data)
{
    lv_obj_t *b = lv_button_create(scr);
    lv_obj_set_size(b, w, 38);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_radius(b, th->radius, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(on ? th->accent : 0x2A2A2A), 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
    lv_obj_t *l = th_text(b, th->small, on ? th->text : th->dim, text);
    lv_obj_center(l);
    return b;
}

/* ================= anti-AFK / mouse jiggler ================= */
static struct {
    lv_obj_t *btn, *sent, *label, *iv;
    lv_timer_t *timer;
    bool on;
    int mode; /* 0 jitter, 1 scroll, 2 click */
    int every; /* seconds */
    int left, count;
} jg;

static const int jg_every[] = {5, 15, 30, 60};

static void jg_paint(void)
{
    if (!jg.btn) return;
    lv_obj_set_style_bg_color(jg.btn, lv_color_hex(jg.on ? th->good : th->panel), 0);
    lv_obj_set_style_bg_opa(jg.btn, LV_OPA_COVER, 0);
    lv_obj_t *l = lv_obj_get_child(jg.btn, 0);
    lv_label_set_text(l, th_label(jg.on ? "СТОП" : "ПУСК"));
    lv_obj_set_style_text_color(l, lv_color_hex(jg.on ? th->bg : th->text), 0);
    lv_label_set_text_fmt(jg.sent, "%d", jg.count);
    const char *m = jg.mode == 0 ? "ДРОЖЬ" : jg.mode == 1 ? "СКРОЛЛ" : "КЛИК";
    lv_label_set_text(jg.label, th_label(m));
    if (jg.iv) lv_label_set_text_fmt(lv_obj_get_child(jg.iv, 0), th_label("ИНТЕРВАЛ %d С"), jg.every);
}

static void jg_fire(void)
{
    if (!phone_host_on()) return;
    if (jg.mode == 0) {
        int dx = (int)(rng_u32() % 3) - 1, dy = (int)(rng_u32() % 3) - 1;
        if (!dx && !dy) dx = 1;
        phone_host_send(HOST_MOVE, dx, dy);
    } else if (jg.mode == 1) {
        phone_host_send(HOST_SCROLL, 0, (jg.count & 1) ? 1 : -1);
    } else {
        phone_host_send(HOST_CLICK, 0, 0);
    }
    jg.count++;
}

static void jg_tick(lv_timer_t *t)
{
    (void)t;
    if (!jg.on) return;
    if (--jg.left <= 0) {
        jg_fire();
        jg.left = jg.every;
        sound_play(SFX_TICK);
    }
    jg_paint();
}

static void jg_toggle(lv_event_t *e)
{
    (void)e;
    jg.on = !jg.on;
    jg.left = jg.on ? 1 : jg.every;
    if (jg.on) power_wake();
    jg_paint();
    sound_play(jg.on ? SFX_OK : SFX_TAP);
}

static void jg_mode(lv_event_t *e)
{
    jg.mode = (int)(intptr_t)lv_event_get_user_data(e);
    jg_paint();
    sound_play(SFX_TICK);
}

static void jg_interval(lv_event_t *e)
{
    (void)e;
    int i = 0;
    while (i < 3 && jg_every[i] != jg.every) i++;
    jg.every = jg_every[(i + 1) % 4];
    jg.left = jg.every;
    jg_paint();
    sound_play(SFX_TICK);
}

void tool_jiggler_open(lv_obj_t *scr)
{
    title(scr, "АНТИ-AFK");
    th_box(scr, CX - 105, CX - 40 - 105, 210, 210, LV_RADIUS_CIRCLE, th->panel);
    jg.btn = th_button(scr, "ПУСК", true, jg_toggle);
    lv_obj_set_size(jg.btn, 132, 58);
    lv_obj_align(jg.btn, LV_ALIGN_CENTER, 0, -40);
    jg.label = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, "ДРОЖЬ");
    lv_obj_align(jg.label, LV_ALIGN_CENTER, 0, 10);
    jg.sent = th_text(scr, th->body, th->text, "0");
    lv_obj_align(jg.sent, LV_ALIGN_CENTER, 0, 52);

    chip(scr, 66, 356, 100, "ДРОЖЬ", jg.mode == 0, jg_mode, (void *)0);
    chip(scr, 182, 356, 100, "СКРОЛЛ", jg.mode == 1, jg_mode, (void *)1);
    chip(scr, 298, 356, 100, "КЛИК", jg.mode == 2, jg_mode, (void *)2);
    jg.iv = th_button(scr, "ИНТЕРВАЛ 5 С", false, jg_interval);
    lv_obj_set_size(jg.iv, 160, 42);
    lv_obj_align(jg.iv, LV_ALIGN_CENTER, 0, 96);
    if (!jg.every) jg.every = 5;
    jg.on = false;
    jg.left = jg.every;
    jg.count = 0;
    jg_paint();
    jg.timer = lv_timer_create(jg_tick, 1000, NULL);
    power_keep(PWR_APP, true);
}

void tool_jiggler_close(void)
{
    if (jg.timer) lv_timer_delete(jg.timer), jg.timer = NULL;
    jg.on = false;
    jg.btn = NULL;
}

/* ================= macro pad ================= */
static struct { lv_obj_t *toast; lv_timer_t *tm; int mac; } mp;

static void mp_flash(const char *what)
{
    if (!mp.toast) return;
    lv_label_set_text(mp.toast, th_label(what));
    lv_obj_set_style_opa(mp.toast, LV_OPA_COVER, 0);
    if (mp.tm) lv_timer_delete(mp.tm);
    mp.tm = NULL;
}

static void mp_fade(lv_timer_t *t)
{
    (void)t;
    mp.tm = NULL;
    if (mp.toast) lv_obj_set_style_opa(mp.toast, LV_OPA_TRANSP, 0);
}

static void mp_send(lv_event_t *e)
{
    int act = (int)(intptr_t)lv_event_get_user_data(e);
    bool mac = shell_platform() != 0;
    uint8_t mod = mac ? 0x08 : 0x01; /* Cmd on a Mac, Ctrl on a PC */
    static const char *const names[] = {"ЗАМОК", "СКРИНШОТ", "КОПИЯ", "ВСТАВКА", "ОТМЕНА", "ВЫДЕЛИТЬ", "ПАУЗА", "ТРЕК", "НАЗАД", "ВВОД"};
    switch (act) {
    case 0: /* lock */
        if (!phone_host_on()) break;
        if (mac) phone_host_send(HOST_COMBO, 0x09, 0x14); /* Ctrl+Cmd+Q */
        else phone_host_send(HOST_COMBO, 0x08, 0x0F);     /* Win+L */
        break;
    case 1: /* screenshot */
        if (!phone_host_on()) break;
        if (mac) phone_host_send(HOST_COMBO, 0x0A, 0x21); /* Cmd+Shift+4 */
        else phone_host_send(HOST_COMBO, 0x0A, 0x16);     /* Win+Shift+S */
        break;
    case 2: phone_host_send(HOST_COMBO, mod, 0x06); break; /* C */
    case 3: phone_host_send(HOST_COMBO, mod, 0x19); break; /* V */
    case 4: phone_host_send(HOST_COMBO, mod, 0x1D); break; /* Z */
    case 5: phone_host_send(HOST_COMBO, mod, 0x04); break; /* A */
    case 6: phone_host_send(HOST_PLAY_PAUSE, 0, 0); break;
    case 7: phone_host_send(HOST_TRACK_NEXT, 0, 0); break;
    case 8: phone_host_send(HOST_TRACK_PREV, 0, 0); break;
    case 9: phone_host_send(HOST_COMBO, 0, 0x28); break; /* Enter */
    }
    sound_play(SFX_TAP);
    mp_flash(names[act]);
    if (mp.tm) lv_timer_delete(mp.tm);
    mp.tm = lv_timer_create(mp_fade, 900, NULL);
    lv_timer_set_repeat_count(mp.tm, 1);
}

static void mp_platform(lv_event_t *e)
{
    (void)e;
    shell_set_platform(!shell_platform());
    mp.mac = shell_platform();
    lv_obj_t *l = lv_obj_get_child(lv_event_get_target(e), 0);
    lv_label_set_text(l, mp.mac ? "MAC" : "PC");
    sound_play(SFX_TICK);
}

void tool_macro_open(lv_obj_t *scr)
{
    title(scr, "МАКРОСЫ");
    lv_obj_t *pb = th_button(scr, shell_platform() ? "MAC" : "PC", false, mp_platform);
    lv_obj_set_style_min_height(pb, 0, 0);
    lv_obj_set_style_pad_ver(pb, 4, 0);
    lv_obj_set_size(pb, 86, 34);
    lv_obj_align(pb, LV_ALIGN_TOP_MID, 0, 80);
    static const char *const names[] = {"ЗАМОК", "СКРИН", "КОПИЯ", "ВСТАВКА", "ОТМЕНА", "ВЫДЕЛИТЬ", "ПАУЗА", "ТРЕК", "НАЗАД", "ВВОД"};
    for (int i = 0; i < 10; i++) {
        int col = i % 2, row = i / 2;
        lv_obj_t *b = th_button(scr, names[i], false, NULL);
        lv_obj_set_style_min_height(b, 0, 0);
        lv_obj_set_style_pad_ver(b, 5, 0);
        lv_obj_set_size(b, 178, 44);
        lv_obj_set_pos(b, 48 + col * 190, 124 + row * 48);
        lv_obj_add_event_cb(b, mp_send, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    mp.toast = th_text(scr, th->small, th->accent, "");
    lv_obj_align(mp.toast, LV_ALIGN_BOTTOM_MID, 0, -34);
    mp.mac = shell_platform();
    power_keep(PWR_APP, true);
}

void tool_macro_close(void)
{
    if (mp.tm) lv_timer_delete(mp.tm), mp.tm = NULL;
    mp.toast = NULL;
}

/* ================= bezel wheel ================= */
static struct {
    lv_obj_t *knob, *value, *mode;
    lv_timer_t *timer;
    float angle, last;
    int volume, scroll_mode, accum;
} wh = {.volume = 60};

static void wh_paint(void)
{
    if (!wh.value) return;
    if (wh.scroll_mode) lv_label_set_text_fmt(wh.value, "%+d", wh.accum);
    else lv_label_set_text_fmt(wh.value, "%d%%", wh.volume);
    float a = wh.angle * 3.14159265f / 180.0f;
    lv_obj_set_pos(wh.knob, CX + (int)(sinf(a) * 196) - 11, CX - (int)(cosf(a) * 196) - 11);
    lv_label_set_text(wh.mode, th_label(wh.scroll_mode ? "СКРОЛЛ" : "ГРОМКОСТЬ"));
}

static void wh_step(int dir)
{
    if (wh.scroll_mode) {
        phone_host_send(HOST_SCROLL, 0, dir);
        wh.accum += dir;
    } else {
        wh.volume += dir * 4;
        if (wh.volume < 0) wh.volume = 0;
        if (wh.volume > 100) wh.volume = 100;
        phone_host_send(dir > 0 ? HOST_VOL_UP : HOST_VOL_DOWN, 0, 0);
    }
    sound_play(SFX_TICK);
}

static void wh_input(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    float dx = p.x - CX, dy = p.y - CX;
    float dist = hypotf(dx, dy);
    if (dist < 100 || dist > 230) return;
    float a = atan2f(dx, -dy) * 57.2958f;
    if (a < 0) a += 360;
    if (code == LV_EVENT_PRESSED) {
        wh.last = a;
        wh.angle = a;
        wh_paint();
    } else if (code == LV_EVENT_PRESSING) {
        float d = a - wh.last;
        if (d > 180) d -= 360;
        if (d < -180) d += 360;
        wh.angle += d;
        wh.accum += (int)d;
        while (wh.accum >= 14) wh.accum -= 14, wh_step(1);
        while (wh.accum <= -14) wh.accum += 14, wh_step(-1);
        wh.last = a;
        wh_paint();
    }
}

static void wh_flip(lv_event_t *e)
{
    (void)e;
    wh.scroll_mode = !wh.scroll_mode;
    wh.accum = 0;
    wh_paint();
    sound_play(SFX_TAP);
}

static void wh_tick(lv_timer_t *t)
{
    (void)t;
    wh_paint();
}

void tool_wheel_open(lv_obj_t *scr)
{
    title(scr, "КОЛЕСО");
    int n = 60;
    for (int i = 0; i < n; i++) {
        float a = i * 360.0f / n * 3.14159265f / 180.0f;
        int major = (i % 5 == 0);
        int w = major ? 5 : 3;
        int h = major ? 14 : 8;
        int r = 196;
        lv_obj_t *t = th_box(scr, CX + (int)(sinf(a) * r) - w / 2, CX - (int)(cosf(a) * r) - h / 2, w, h, 2,
                             major ? th->dim : th->faint);
        lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
    }
    lv_obj_t *ring = lv_arc_create(scr);
    lv_obj_set_size(ring, 420, 420);
    lv_obj_center(ring);
    lv_arc_set_bg_angles(ring, 0, 360);
    lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(ring, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(ring, lv_color_hex(th->faint), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(ring, LV_OPA_40, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    wh.knob = th_box(scr, CX - 11, CX - 196 - 11, 22, 22, LV_RADIUS_CIRCLE, th->accent);
    wh.value = th_text(scr, th->body, th->text, "60%");
    lv_obj_align(wh.value, LV_ALIGN_CENTER, 0, -6);
    wh.mode = th_text(scr, th->small, th->dim, "ГРОМКОСТЬ");
    lv_obj_align(wh.mode, LV_ALIGN_CENTER, 0, 48);
    lv_obj_t *hint = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, th_label("ВЕДИ ПО КРАЮ"));
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, 112);
    lv_obj_t *flip = th_button(scr, "ГРОМКОСТЬ / СКРОЛЛ", false, wh_flip);
    lv_obj_set_size(flip, 250, 40);
    lv_obj_align(flip, LV_ALIGN_CENTER, 0, 152);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, wh_input, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, wh_input, LV_EVENT_PRESSING, NULL);
    wh.accum = 0;
    wh_paint();
    wh.timer = lv_timer_create(wh_tick, 80, NULL);
    power_keep(PWR_APP, true);
}

void tool_wheel_close(void)
{
    if (wh.timer) lv_timer_delete(wh.timer), wh.timer = NULL;
    wh.value = NULL;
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
    if (pw.modelab) lv_label_set_text(pw.modelab, th_label(pw.pin ? "ЦИФРЫ" : "ЦИФРЫ + БУКВЫ"));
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
    title(scr, "ПАРОЛИ");
    pw.modelab = th_text(scr, th->small, th->accent, "ЦИФРЫ + БУКВЫ");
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
    lv_obj_add_event_cb(pw.m1, pw_toggle, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    { lv_obj_t *l = th_text(pw.m1, th->small, th->text, "ЦИФРЫ"); lv_obj_center(l); }

    pw.m2 = lv_button_create(scr);
    lv_obj_set_size(pw.m2, 170, 42);
    lv_obj_align(pw.m2, LV_ALIGN_CENTER, 86, 70);
    lv_obj_set_style_radius(pw.m2, th->radius, 0);
    lv_obj_set_style_bg_opa(pw.m2, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pw.m2, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(pw.m2, 1, 0);
    lv_obj_set_style_border_color(pw.m2, lv_color_hex(th->accent), 0);
    lv_obj_add_event_cb(pw.m2, pw_toggle, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    { lv_obj_t *l = th_text(pw.m2, th->small, th->text, "ЦИФРЫ+БУКВЫ"); lv_obj_center(l); }

    lv_obj_t *gen = th_button(scr, "СОЗДАТЬ", true, pw_make);
    lv_obj_set_size(gen, 220, 54);
    lv_obj_align(gen, LV_ALIGN_CENTER, 0, 140);

    pw.len = 12;
    pw.pin = 0;
    pw.sym = 0;
    pw.num = 1;
    pw_gen();
}

void tool_pass_close(void) { pw.out = NULL; pw.m1 = NULL; pw.m2 = NULL; }

/* ================= pedometer ================= */
static struct { lv_obj_t *arc, *steps, *goal, *best; lv_timer_t *timer; } pd;

static void pd_paint(void)
{
    if (!pd.steps) return;
    int s = step_count(), g = step_goal();
    if (g < 1) g = 8000;
    lv_label_set_text_fmt(pd.steps, "%d", s);
    lv_label_set_text_fmt(pd.goal, "ЦЕЛЬ %d", g);
    lv_label_set_text_fmt(pd.best, "РЕКОРД %d", step_best());
    lv_arc_set_range(pd.arc, 0, g);
    lv_arc_set_value(pd.arc, s > g ? g : s);
    shell_state("steps %d/%d best=%d", s, g, step_best());
}

static void pd_tick(lv_timer_t *t) { (void)t; pd_paint(); }

void tool_steps_open(lv_obj_t *scr)
{
    title(scr, "ШАГИ");
    pd.arc = lv_arc_create(scr);
    lv_obj_set_size(pd.arc, 300, 300);
    lv_obj_align(pd.arc, LV_ALIGN_CENTER, 0, -10);
    lv_arc_set_bg_angles(pd.arc, 135, 45);
    lv_arc_set_rotation(pd.arc, 0);
    lv_arc_set_range(pd.arc, 0, step_goal() > 0 ? step_goal() : 8000);
    lv_obj_remove_style(pd.arc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(pd.arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(pd.arc, 18, LV_PART_MAIN);
    lv_obj_set_style_arc_width(pd.arc, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(pd.arc, lv_color_hex(th->faint), LV_PART_MAIN);
    lv_obj_set_style_arc_color(pd.arc, lv_color_hex(th->good), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(pd.arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(pd.arc, true, LV_PART_INDICATOR);

    pd.steps = th_text(scr, th->digits ? th->digits : th->big, th->text, "0");
    lv_obj_align(pd.steps, LV_ALIGN_CENTER, 0, -18);
    pd.goal = th_text(scr, th->small, th->dim, "");
    lv_obj_align(pd.goal, LV_ALIGN_CENTER, 0, 34);
    pd.best = th_text(scr, th->small, th->accent, "");
    lv_obj_align(pd.best, LV_ALIGN_CENTER, 0, 148);
    lv_obj_t *hint = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, th_label("АВТОСБРОС В 00:00"));
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, 176);

    pd_paint();
    pd.timer = lv_timer_create(pd_tick, 1000, NULL);
}

void tool_steps_close(void)
{
    if (pd.timer) lv_timer_delete(pd.timer), pd.timer = NULL;
    pd.steps = NULL; pd.goal = NULL; pd.best = NULL; pd.arc = NULL;
}

/* ================= gyro compass ================= */
static struct {
    lv_obj_t *needle, *label, *deg;
    lv_point_precise_t pts[2];
    lv_timer_t *timer;
    float heading;
} cp;

static void cp_paint(void)
{
    if (!cp.needle) return;
    float a = cp.heading * 3.14159265f / 180.0f;
    cp.pts[0] = (lv_point_precise_t){CX - sinf(a) * 26, CX + cosf(a) * 26};
    cp.pts[1] = (lv_point_precise_t){CX + sinf(a) * 120, CX - cosf(a) * 120};
    lv_line_set_points(cp.needle, cp.pts, 2);
    int d = (int)cp.heading % 360;
    if (d < 0) d += 360;
    static const char *const dirs[] = {"С", "СВ", "В", "ЮВ", "Ю", "ЮЗ", "З", "СЗ"};
    lv_label_set_text(cp.label, th_label(dirs[((d + 22) / 45) % 8]));
    lv_label_set_text_fmt(cp.deg, "%d°", d);
}

static void cp_tick(lv_timer_t *t) { (void)t; cp_paint(); }

void tool_compass_gyro(float gx, float gy, float gz, float dt)
{
    (void)gx, (void)gy;
    cp.heading -= gz * dt;
    if (cp.heading >= 360) cp.heading -= 360;
    if (cp.heading < 0) cp.heading += 360;
}

static void cp_zero(lv_event_t *e)
{
    (void)e;
    cp.heading = 0;
    cp_paint();
    sound_play(SFX_OK);
}

void tool_compass_open(lv_obj_t *scr)
{
    title(scr, "КОМПАС");
    for (int i = 0; i < 36; i++) {
        float a = i * 10.0f * 3.14159265f / 180.0f;
        int r0 = i % 9 ? 192 : 182, r1 = 200;
        lv_obj_t *t = lv_line_create(scr);
        static lv_point_precise_t pts[36][2];
        pts[i][0] = (lv_point_precise_t){CX + sinf(a) * r0, CX - cosf(a) * r0};
        pts[i][1] = (lv_point_precise_t){CX + sinf(a) * r1, CX - cosf(a) * r1};
        lv_line_set_points(t, pts[i], 2);
        lv_obj_set_style_line_width(t, i % 9 ? 1 : 3, 0);
        lv_obj_set_style_line_color(t, lv_color_hex(i % 9 ? th->faint : th->dim), 0);
    }
    static const char *const dirs[] = {"С", "В", "Ю", "З"};
    for (int i = 0; i < 4; i++) {
        float a = i * 90.0f * 3.14159265f / 180.0f;
        lv_obj_t *l = th_text(scr, th->body, i == 0 ? th->accent : th->dim, dirs[i]);
        lv_obj_align(l, LV_ALIGN_CENTER, (int)(sinf(a) * 148), (int)(-cosf(a) * 148));
    }
    cp.pts[0] = (lv_point_precise_t){CX, CX + 26};
    cp.pts[1] = (lv_point_precise_t){CX, CX - 120};
    cp.needle = lv_line_create(scr);
    lv_line_set_points(cp.needle, cp.pts, 2);
    lv_obj_set_style_line_width(cp.needle, 6, 0);
    lv_obj_set_style_line_color(cp.needle, lv_color_hex(th->accent), 0);
    lv_obj_set_style_line_rounded(cp.needle, true, 0);
    th_box(scr, CX - 8, CX - 8, 16, 16, LV_RADIUS_CIRCLE, th->text);
    cp.label = th_text(scr, th->big ? th->big : th->body, th->text, "С");
    lv_obj_align(cp.label, LV_ALIGN_CENTER, 0, 56);
    cp.deg = th_text(scr, th->small, th->dim, "0°");
    lv_obj_align(cp.deg, LV_ALIGN_CENTER, 0, 96);
    lv_obj_t *z = th_button(scr, "КАЛИБРОВКА", false, cp_zero);
    lv_obj_set_size(z, 190, 42);
    lv_obj_align(z, LV_ALIGN_CENTER, 0, 168);
    cp.heading = 0;
    cp_paint();
    cp.timer = lv_timer_create(cp_tick, 50, NULL);
    power_keep(PWR_APP, true);
}

void tool_compass_close(void)
{
    if (cp.timer) lv_timer_delete(cp.timer), cp.timer = NULL;
    cp.needle = NULL;
}

/* ================= alarm ================= */
static struct {
    int h, m;
    bool on, ringing;
    lv_obj_t *time, *status, *enable;
    lv_timer_t *check, *repeat;
    lv_obj_t *overlay;
    int last_day;
} al = {.h = 7, .m = 30, .last_day = -1};

static void alarm_save(void);
static void alarm_overlay(void);

static int alarm_minutes(void)
{
    time_t now = (time_t)shell_local_time();
    struct tm tm;
    gmtime_r(&now, &tm);
    int nowm = tm.tm_hour * 60 + tm.tm_min, want = al.h * 60 + al.m;
    int d = want - nowm;
    if (d <= 0) d += 24 * 60;
    return d;
}

static void al_paint(void)
{
    if (!al.time) return;
    lv_label_set_text_fmt(al.time, "%02d:%02d", al.h, al.m);
    int d = alarm_minutes();
    lv_label_set_text_fmt(al.status, th_label(al.on ? "ЧЕРЕЗ %d Ч %02d М" : "НЕ ВКЛЮЧЁН"), d / 60, d % 60);
    lv_obj_t *l = lv_obj_get_child(al.enable, 0);
    lv_label_set_text(l, th_label(al.on ? "ВЫКЛЮЧИТЬ" : "ВКЛЮЧИТЬ"));
    lv_obj_set_style_bg_color(al.enable, lv_color_hex(al.on ? th->good : th->panel), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(al.on ? th->bg : th->text), 0);
}

static void (*alarm_cb)(void);
void tools_on_alarm_save(void (*cb)(void)) { alarm_cb = cb; }

static void alarm_save(void)
{
    if (alarm_cb) alarm_cb();
}
void tool_alarm_save(void) { alarm_save(); }

static void al_step(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    int d = k & 1 ? 1 : -1;
    if (k < 2) al.h = (al.h + d + 24) % 24;
    else al.m = (al.m + d + 60) % 60;
    al_paint();
    sound_play(SFX_TICK);
    alarm_save();
}

static void al_toggle(lv_event_t *e)
{
    (void)e;
    al.on = !al.on;
    al_paint();
    sound_play(al.on ? SFX_OK : SFX_TAP);
    alarm_save();
}

static void al_stop(lv_event_t *e)
{
    (void)e;
    al.ringing = false;
    power_keep(PWR_ALARM, false);
    sound_stop();
    if (al.overlay) lv_obj_delete(al.overlay), al.overlay = NULL;
    if (al.repeat) lv_timer_delete(al.repeat), al.repeat = NULL;
    al_paint();
}

static void al_repeat(lv_timer_t *t)
{
    (void)t;
    if (al.ringing) {
        if (sound_muted()) sound_mute(false);
        if (sound_level() < 0.8f) sound_set_volume(1.0f);
        sound_play(SFX_ALARM);
    }
}

static void alarm_overlay(void)
{
    al.overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(al.overlay);
    lv_obj_set_size(al.overlay, SCR, SCR);
    th_screen(al.overlay);
    lv_obj_add_flag(al.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = th_text(al.overlay, th->big ? th->big : th->body, th->accent, "БУДИЛЬНИК");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, -110);
    lv_obj_t *t = th_text(al.overlay, th->digits, th->text, "");
    lv_label_set_text_fmt(t, "%02d:%02d", al.h, al.m);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *b = th_button(al.overlay, "СТОП", true, al_stop);
    lv_obj_set_size(b, 200, 64);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 150);
}

static void alarm_check(lv_timer_t *t)
{
    (void)t;
    if (!al.on || al.ringing) return;
    time_t now = (time_t)shell_local_time();
    struct tm tm;
    gmtime_r(&now, &tm);
    int day = tm.tm_yday;
    if (tm.tm_hour != al.h || tm.tm_min != al.m || al.last_day == day) return;
    al.last_day = day;
    al.ringing = true;
    power_wake();
    power_keep(PWR_ALARM, true);
    if (sound_muted()) sound_mute(false);
    if (sound_level() < 0.8f) sound_set_volume(1.0f);
    sound_play(SFX_ALARM);
    alarm_overlay();
    al.repeat = lv_timer_create(al_repeat, 3200, NULL);
}

static void al_plus(lv_event_t *e) { al_step(e); }

void tool_alarm_open(lv_obj_t *scr)
{
    al.time = th_text(scr, th->digits, th->text, "");
    lv_obj_align(al.time, LV_ALIGN_CENTER, 0, -20);
    static const int bx[4] = {-110, 110, -110, 110}, by[4] = {-56, -56, 26, 26};
    static const char *sym[] = {"-", "+", "-", "+"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *b = th_button(scr, sym[i], false, NULL);
        lv_obj_set_size(b, 52, 40);
        lv_obj_align(b, LV_ALIGN_CENTER, bx[i], by[i]);
        lv_obj_add_event_cb(b, al_plus, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    al.status = th_text(scr, th->small, th->dim, "");
    lv_obj_align(al.status, LV_ALIGN_CENTER, 0, 96);
    al.enable = th_button(scr, "ВКЛ", true, al_toggle);
    lv_obj_set_size(al.enable, 180, 48);
    lv_obj_align(al.enable, LV_ALIGN_CENTER, 0, 146);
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
    if (fp.left > 0) lv_label_set_text(fp.status, th_label("ПОСЫЛАЮ СИГНАЛ"));
    else if (!phone_connected() && !phone_host_on()) lv_label_set_text(fp.status, th_label("НЕТ ПОДКЛЮЧЕНИЯ"));
    else lv_label_set_text(fp.status, th_label("ГОТОВ"));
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
        if (fp.status) lv_label_set_text(fp.status, th_label("ПОДКЛЮЧИ IPHONE В BLUETOOTH"));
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
    title(scr, "НАЙТИ IPHONE");
    fp.pulse = th_box(scr, CX - 120, CX - 140, 240, 240, LV_RADIUS_CIRCLE, th->accent);
    lv_obj_set_style_bg_opa(fp.pulse, LV_OPA_10, 0);
    lv_obj_t *i = th_text(scr, th->body, th->text, ")))");
    lv_obj_align(i, LV_ALIGN_CENTER, 0, -18);
    fp.status = th_text(scr, th->small, th->dim, "");
    lv_obj_set_width(fp.status, 320);
    lv_label_set_long_mode(fp.status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(fp.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(fp.status, LV_ALIGN_CENTER, 0, 58);
    lv_obj_t *b = th_button(scr, "ПОЗВАТЬ", true, fp_go);
    lv_obj_set_size(b, 200, 56);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 136);
    lv_obj_t *h = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, th_label("BLUETOOTH -> ГРОМКОСТЬ/МЕДИА"));
    lv_obj_align(h, LV_ALIGN_CENTER, 0, 182);
    fp.left = 0;
    fp_paint();
    power_keep(PWR_APP, true);
}

void tool_find_close(void)
{
    if (fp.timer) lv_timer_delete(fp.timer), fp.timer = NULL;
    fp.left = 0;
    fp.status = NULL;
}


/* ================= level / tilt + step counter ================= */
static struct {
    lv_obj_t *bubble, *xlab, *ylab, *step;
    lv_timer_t *tm;
} lv_;

static void level_paint(float ax, float ay)
{
    if (!lv_.bubble) return;
    /* clamp to +/-1g and map to pixels */
    float nx = ax < -1 ? -1 : ax > 1 ? 1 : ax;
    float ny = ay < -1 ? -1 : ay > 1 ? 1 : ay;
    int r = 86;
    int cx = CX + (int)(nx * r);
    int cy = CX + 10 + (int)(ny * r);
    lv_obj_set_pos(lv_.bubble, cx - 18, cy - 18);
    int tx = (int)(nx * 90);
    int ty = (int)(ny * 90);
    lv_label_set_text_fmt(lv_.xlab, "X %d°", tx);
    lv_label_set_text_fmt(lv_.ylab, "Y %d°", ty);
    lv_label_set_text_fmt(lv_.step, "ШАГИ %d", step_count());
    shell_state("level x=%d y=%d steps=%d", tx, ty, step_count());
}

static void level_tick(lv_timer_t *t) { (void)t; if (lv_.step) lv_label_set_text_fmt(lv_.step, "ШАГИ %d", step_count()); }
void tool_level_imu(float ax, float ay, float az, float dt) { (void)az; (void)dt; level_paint(ax, ay); }

void tool_level_open(lv_obj_t *scr)
{
    title(scr, "УРОВЕНЬ");
    lv_obj_t *ring = th_box(scr, CX - 110, CX - 100, 220, 220, LV_RADIUS_CIRCLE, th->panel);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(th->faint), 0);
    th_box(scr, CX - 1, CX - 90, 2, 200, 0, th->faint);
    th_box(scr, CX - 100, CX + 9, 200, 2, 0, th->faint);
    th_box(scr, CX - 28, CX - 18, 56, 56, LV_RADIUS_CIRCLE, th->bg);
    lv_obj_set_style_border_width(lv_obj_get_child(scr, lv_obj_get_child_count(scr)-1), 2, 0);
    lv_obj_set_style_border_color(lv_obj_get_child(scr, lv_obj_get_child_count(scr)-1), lv_color_hex(th->accent), 0);
    lv_.bubble = th_box(scr, CX - 18, CX - 8, 36, 36, LV_RADIUS_CIRCLE, th->accent);
    lv_obj_set_style_bg_opa(lv_.bubble, LV_OPA_80, 0);
    lv_.xlab = th_text(scr, th->small, th->dim, "X 0°");
    lv_obj_align(lv_.xlab, LV_ALIGN_CENTER, -70, 140);
    lv_.ylab = th_text(scr, th->small, th->dim, "Y 0°");
    lv_obj_align(lv_.ylab, LV_ALIGN_CENTER, 70, 140);
    lv_.step = th_text(scr, th->small, th->text, "КРОКИ 0");
    lv_obj_align(lv_.step, LV_ALIGN_CENTER, 0, 174);
    level_paint(0, 0);
    lv_.tm = lv_timer_create(level_tick, 1000, NULL);
}

void tool_level_close(void)
{
    if (lv_.tm) lv_timer_delete(lv_.tm), lv_.tm = NULL;
    lv_.bubble = NULL; lv_.xlab = lv_.ylab = lv_.step = NULL;
}

/* ================= settings ================= */
static struct { lv_obj_t *val[3]; int bright; void (*bright_cb)(int); void (*save_cb)(void); } stg = {.bright = 80};
void tools_on_settings_save(void (*cb)(void)) { stg.save_cb = cb; }
void tools_on_brightness(void (*cb)(int pct)) { stg.bright_cb = cb; }
void tool_settings_brightness(int pct) { stg.bright = pct < 10 ? 10 : pct > 100 ? 100 : pct; }
int tool_settings_brightness_get(void) { return stg.bright; }

static void stg_save(void) { if (stg.save_cb) stg.save_cb(); }

static void stg_paint(void)
{
    if (!stg.val[0]) return;
    static const char *faces[] = {"Киберпанк", "Матрица", "Аналог", "Минимал", "Спорт"};
    lv_label_set_text(stg.val[0], faces[shell_face() % 5]);
    lv_label_set_text(stg.val[1], th->name);
    char b[32];
    int to = power_timeout();
    if (to <= 0) snprintf(b, sizeof b, "Никогда"); else snprintf(b, sizeof b, "%d с", to);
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
    title(scr, "СИСТЕМА");
    static const char *names[] = {"Циферблат", "Тема", "Автосон"};
    for (int i = 0; i < 3; i++) {
        int y = 138 + i * 78;
        lv_obj_t *row = th_box(scr, 83, y, 300, 62, 18, 0x141414);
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

/* ================= quick brightness / volume ================= */
static struct { lv_obj_t *val, *bar; } qb;
static struct { lv_obj_t *val, *bar; } qv;

static void qb_paint(void)
{
    if (!qb.val) return;
    lv_label_set_text_fmt(qb.val, "%d%%", stg.bright);
    lv_bar_set_value(qb.bar, stg.bright, LV_ANIM_OFF);
}
static void qb_step(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    stg.bright += d;
    if (stg.bright < 10) stg.bright = 10;
    if (stg.bright > 100) stg.bright = 100;
    if (stg.bright_cb) stg.bright_cb(stg.bright);
    qb_paint();
    stg_save();
    sound_play(SFX_TICK);
}
void tool_bright_open(lv_obj_t *scr)
{
    title(scr, "ЯРКОСТЬ");
    qb.val = th_text(scr, th->digits ? th->digits : th->big, th->text, "");
    lv_obj_align(qb.val, LV_ALIGN_CENTER, 0, -40);
    qb.bar = lv_bar_create(scr);
    lv_obj_set_size(qb.bar, 260, 18);
    lv_obj_align(qb.bar, LV_ALIGN_CENTER, 0, 40);
    lv_bar_set_range(qb.bar, 10, 100);
    lv_obj_set_style_bg_color(qb.bar, lv_color_hex(th->faint), 0);
    lv_obj_set_style_bg_color(qb.bar, lv_color_hex(th->accent), LV_PART_INDICATOR);
    lv_obj_set_style_radius(qb.bar, 9, 0);
    lv_obj_set_style_radius(qb.bar, 9, LV_PART_INDICATOR);
    lv_obj_t *m = th_button(scr, "-", false, NULL); lv_obj_set_size(m, 90, 56); lv_obj_align(m, LV_ALIGN_CENTER, -90, 120); lv_obj_add_event_cb(m, qb_step, LV_EVENT_CLICKED, (void *)(intptr_t)-10);
    lv_obj_t *p = th_button(scr, "+", false, NULL); lv_obj_set_size(p, 90, 56); lv_obj_align(p, LV_ALIGN_CENTER, 90, 120); lv_obj_add_event_cb(p, qb_step, LV_EVENT_CLICKED, (void *)(intptr_t)10);
    qb_paint();
}
void tool_bright_close(void) { qb.val = NULL; qb.bar = NULL; }

static void qv_paint(void)
{
    if (!qv.val) return;
    if (sound_muted()) lv_label_set_text(qv.val, "0%");
    else lv_label_set_text_fmt(qv.val, "%d%%", (int)(sound_level() * 100 + 0.5f));
    lv_bar_set_value(qv.bar, sound_muted() ? 0 : (int)(sound_level() * 100 + 0.5f), LV_ANIM_OFF);
}
static void qv_step(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    int v = sound_muted() ? 0 : (int)(sound_level() * 100 + 0.5f);
    v += d;
    if (v <= 0) { sound_mute(true); sound_set_volume(0); }
    else { if (v > 100) v = 100; sound_mute(false); sound_set_volume(v / 100.0f); }
    qv_paint();
    stg_save();
    sound_play(SFX_TICK);
}
static void qv_mute(lv_event_t *e) { (void)e; sound_mute(!sound_muted()); qv_paint(); stg_save(); }
void tool_volume_open(lv_obj_t *scr)
{
    title(scr, "ГРОМКОСТЬ");
    qv.val = th_text(scr, th->digits ? th->digits : th->big, th->text, "");
    lv_obj_align(qv.val, LV_ALIGN_CENTER, 0, -40);
    qv.bar = lv_bar_create(scr);
    lv_obj_set_size(qv.bar, 260, 18);
    lv_obj_align(qv.bar, LV_ALIGN_CENTER, 0, 40);
    lv_bar_set_range(qv.bar, 0, 100);
    lv_obj_set_style_bg_color(qv.bar, lv_color_hex(th->faint), 0);
    lv_obj_set_style_bg_color(qv.bar, lv_color_hex(th->accent), LV_PART_INDICATOR);
    lv_obj_set_style_radius(qv.bar, 9, 0);
    lv_obj_set_style_radius(qv.bar, 9, LV_PART_INDICATOR);
    lv_obj_t *m = th_button(scr, "-", false, NULL); lv_obj_set_size(m, 90, 56); lv_obj_align(m, LV_ALIGN_CENTER, -90, 120); lv_obj_add_event_cb(m, qv_step, LV_EVENT_CLICKED, (void *)(intptr_t)-10);
    lv_obj_t *p = th_button(scr, "+", false, NULL); lv_obj_set_size(p, 90, 56); lv_obj_align(p, LV_ALIGN_CENTER, 90, 120); lv_obj_add_event_cb(p, qv_step, LV_EVENT_CLICKED, (void *)(intptr_t)10);
    lv_obj_t *mu = th_button(scr, "ТИХО", false, qv_mute); lv_obj_set_size(mu, 120, 44); lv_obj_align(mu, LV_ALIGN_CENTER, 0, 182);
    qv_paint();
}
void tool_volume_close(void) { qv.val = NULL; qv.bar = NULL; }

/* ================= screen and sound ================= */
static struct { lv_obj_t *bval, *vval, *bbar, *vbar, *bmute, *bcol, *vcol; } ds;

static void ds_paint(void)
{
    if (!ds.bval) return;
    int b = stg.bright;
    if (b < 10) b = 10;
    if (b > 100) b = 100;
    lv_label_set_text_fmt(ds.bval, "%d%%", b);
    lv_bar_set_value(ds.bbar, b, LV_ANIM_ON);

    int v = sound_muted() ? 0 : (int)(sound_level() * 100 + 0.5f);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (sound_muted() || v == 0) lv_label_set_text(ds.vval, "ВЫКЛ");
    else lv_label_set_text_fmt(ds.vval, "%d%%", v);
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
    lv_obj_t *col = th_box(scr, x, 96, 150, 290, 28, 0x101010);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_add_flag(col, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(col, drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(col, drag, LV_EVENT_PRESSING, NULL);

    lv_obj_t *n = th_text(col, th->small, th->dim, name);
    lv_obj_align(n, LV_ALIGN_TOP_MID, 0, 10);

    *val = th_text(col, th->big ? th->big : th->body, th->text, "");
    lv_obj_align(*val, LV_ALIGN_TOP_MID, 0, 40);

    *bar = lv_bar_create(col);
    lv_obj_set_size(*bar, 72, 170);
    lv_obj_align(*bar, LV_ALIGN_TOP_MID, 0, 84);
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
    title(scr, "ЭКРАН И ЗВУК");
    ds.bcol = ds_col(scr, 72, "ЯРКОСТЬ", &ds.bval, &ds.bbar, ds_bdrag);
    ds.vcol = ds_col(scr, 244, "ЗВУК", &ds.vval, &ds.vbar, ds_vdrag);

    ds.bmute = lv_button_create(ds.vcol);
    lv_obj_set_size(ds.bmute, 100, 36);
    lv_obj_align(ds.bmute, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_radius(ds.bmute, th->radius, 0);
    lv_obj_set_style_bg_opa(ds.bmute, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ds.bmute, lv_color_hex(0x141414), 0);
    lv_obj_set_style_border_width(ds.bmute, 1, 0);
    lv_obj_set_style_border_color(ds.bmute, lv_color_hex(0x2A2A2A), 0);
    lv_obj_add_event_cb(ds.bmute, ds_mute, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = th_text(ds.bmute, th->small, th->dim, "ВЫКЛ");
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
} wt = {.temp = 12, .code = 2, .hum = 55, .wind = 3, .ht = {12, 11, 10, 9}, .hc = {2, 3, 3, 61}, .hn = 4, .has = true};

static const char *wt_label(int code)
{
    if (code == 0) return "Ясно";
    if (code <= 3) return "Облачно";
    if (code <= 48) return "Туман";
    if (code <= 67) return "Дождь";
    if (code <= 77) return "Снег";
    if (code <= 82) return "Ливень";
    if (code <= 99) return "Гроза";
    return "Погода";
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
    title(scr, "ПОГОДА");
    char b[64];
    lv_obj_t *t = th_text(scr, th->digits ? th->digits : th->big, th->text, "");
    if (wt.has) snprintf(b, sizeof b, "%d°", wt.temp); else snprintf(b, sizeof b, "--");
    lv_label_set_text(t, b);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 86);

    lv_obj_t *cond = th_text(scr, th->body, th->accent, wt.has ? wt_label(wt.code) : "НЕТ ДАННЫХ");
    lv_obj_align(cond, LV_ALIGN_TOP_MID, 0, 148);

    snprintf(b, sizeof b, "Ветер %d м/с   Влажн. %d%%", wt.wind, wt.hum);
    lv_obj_t *meta = th_text(scr, th->small, th->dim, wt.has ? b : "Синхр. через панель");
    lv_obj_align(meta, LV_ALIGN_TOP_MID, 0, 184);

    static const char *lbl[4] = {"+1ч", "+3ч", "+6ч", "+12ч"};
    for (int i = 0; i < 4; i++) {
        int x = 72 + i * 84;
        lv_obj_t *card = th_box(scr, x, 250, 74, 108, 12, 0x141414);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0x2A2A2A), 0);
        lv_obj_t *h = th_text(card, th->tiny ? th->tiny : th->small, th->dim, lbl[i]);
        lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 8);
        lv_obj_t *it = th_text(card, th->tiny ? th->tiny : th->small, th->accent, (wt.has && i < wt.hn) ? wt_icon(wt.hc[i]) : "--");
        lv_obj_align(it, LV_ALIGN_TOP_MID, 0, 38);
        if (wt.has && i < wt.hn) snprintf(b, sizeof b, "%d°", wt.ht[i]); else snprintf(b, sizeof b, "--");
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
    const char *r = ca.err ? "Ошибка" : (ca.entering_b ? (ca.b[0] ? ca.b : "0") : (ca.a[0] ? ca.a : "0"));
    lv_label_set_text(ca.res, r);
    shell_state("calc %s", r);
}

static void ca_clear(void) { memset(&ca, 0, sizeof ca); ca_show(); }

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
    if (isnan(v) || isinf(v) || fabs(v) > 999999999.0) { snprintf(out, n, "Ошибка"); return; }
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
    if (!strcmp(ca.a, "Ошибка")) { ca.err = true; return false; }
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
        if (!strcmp(t, "Ошибка")) ca.err = true;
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
    lv_obj_set_width(ca.res, 260);
    lv_obj_set_height(ca.res, 48);
    lv_label_set_long_mode(ca.res, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(ca.res, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ca.res, LV_ALIGN_TOP_MID, 0, 108);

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
