/* The utility apps: passwords, find my iPhone, weather, calculator. */
#include "extra.h"
#include "watch.h"
#include "lvgl.h"
#include "phone.h"
#include "rng.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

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
#define PW_HIDE_MS 30000
static struct {
    lv_obj_t *out, *head, *chip[3];
    lv_timer_t *hide;
    char pw[28];
    int len, set; /* PASS_* */
    bool hidden;
} pw = {.len = 16, .set = PASS_LETTERS | PASS_DIGITS | PASS_SYMBOLS};

static void pw_show(void)
{
    char t[2 * 28 * 3] = "";
    int half = pw.len > 12 ? (pw.len + 1) / 2 : pw.len; /* a long one in two equal lines */
    size_t n = 0;
    for (int i = 0; i < pw.len; i++) {
        if (i == half) t[n++] = '\n';
        if (pw.hidden) memcpy(t + n, LV_SYMBOL_BULLET, 3), n += 3;
        else t[n++] = pw.pw[i];
    }
    lv_obj_set_style_text_font(pw.out, pw.set == PASS_DIGITS && pw.len <= 8 && !pw.hidden ? th->big : th->body, 0);
    lv_label_set_text(pw.out, t);
    lv_label_set_text(pw.head, th_label(pw.hidden ? "Tap to show" : "Password"));
    for (int i = 0; i < 3; i++) th_chip_set(pw.chip[i], pw.set >> i & 1);
    shell_state("pass len=%d set=%d hidden=%d", pw.len, pw.set, pw.hidden); /* never the password: the debug link reads this */
}

static void pw_hide(lv_timer_t *t) { lv_timer_pause(t), pw.hidden = true, pw_show(); }

static void pw_unhide(void)
{
    pw.hidden = false;
    lv_timer_reset(pw.hide), lv_timer_resume(pw.hide);
    pw_show();
}

static void pw_gen(void)
{
    rng_password(pw.pw, pw.len, pw.set & PASS_LETTERS, pw.set & PASS_DIGITS, pw.set & PASS_SYMBOLS);
    pw_unhide();
}

static void pw_tap(lv_event_t *e)
{
    (void)e;
    if (pw.hidden) pw_unhide();
    else pw_hide(pw.hide);
}

static void pw_len_text(char *out, size_t n, int v) { snprintf(out, n, "Length: %d", v); }

static void pw_len(int v, bool done)
{
    pw.len = v;
    pw_gen();
    if (done) tools_save();
}

static void pw_kind(lv_event_t *e)
{
    int set = pw.set ^ 1 << (int)(intptr_t)lv_event_get_user_data(e);
    if (!set) { sound_play(SFX_ERR); return; } /* the last one stays */
    pw.set = set;
    sound_play(SFX_TICK);
    pw_gen();
    tools_save();
}

static void pw_make(lv_event_t *e) { (void)e; sound_play(SFX_OK); pw_gen(); }

void tool_pass_open(lv_obj_t *scr)
{
    pw.head = th_title(scr, "Password");
    lv_obj_t *box = th_box(scr, 58, 60, 350, 92, 0, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(box, pw_tap, LV_EVENT_CLICKED, NULL);
    pw.out = th_text(box, th->body, th->text, "");
    lv_obj_center(pw.out);
    th_slider(scr, 160, 4, 24, 1, pw.len, pw_len_text, pw_len);
    static const char *const kind[] = {"abc", "123", "#$&"};
    for (int i = 0; i < 3; i++) pw.chip[i] = th_chip(scr, 62 + i * 116, 256, 110, 56, kind[i], false, pw_kind, (void *)(intptr_t)i);
    th_key(scr, 113, 324, 240, 64, th->small, "New", th->accent, th_on_accent(), pw_make, NULL);
    pw.hide = lv_timer_create(pw_hide, PW_HIDE_MS, NULL);
    pw_gen();
}

void tool_pass_close(void)
{
    lv_timer_delete(pw.hide);
    memset(pw.pw, 0, sizeof pw.pw);
}

/* ================= find my iPhone =================
   iOS gives a watch without an app no alarm to ring, so it plays the iPhone's music, a step louder each time. Only the
   iPhone: a computer in the next room is not lost. Stop, leaving the app, a pause on the iPhone or 30 seconds end it,
   and the music and the volume go back to what they were. */
#define FP_STEP_MS 400
#define FP_STEPS 75
static struct {
    lv_obj_t *status, *key, *word;
    lv_timer_t *timer;
    int left, ups;    /* steps to go; how many times it asked for more volume */
    float vol;        /* the volume before */
    bool was, heard;  /* it played before; it plays because of us */
} fp;

static void fp_paint(const char *text)
{
    if (!fp.status) return;
    bool on = fp.timer != NULL;
    lv_label_set_text(fp.status, th_label(text ? text : !phone_connected() ? "Connect the iPhone first" : on ? "It gets louder" : "Plays music on it"));
    lv_label_set_text(fp.word, th_label(on ? "Stop" : "Start"));
    lv_obj_set_style_bg_color(fp.key, lv_color_hex(on ? 0xE5342B : th->accent), 0);
    lv_obj_set_style_text_color(fp.word, on ? lv_color_white() : lv_color_hex(th_on_accent()), 0);
    shell_state("find on=%d ups=%d vol=%.2f playing=%d", on, fp.ups, (double)phone_volume_now(), phone_playing());
}

static void fp_stop(const char *text)
{
    if (!fp.timer) return;
    lv_timer_delete(fp.timer), fp.timer = NULL;
    if (phone_connected()) {
        if (!fp.was) phone_hush();
        int room = (int)ceilf((1 - fp.vol) * 16 - 0.01f); /* above the top nothing was added */
        for (int i = 0; i < fp.ups && i < room; i++) phone_send(PHONE_VOL_DOWN, 0);
    }
    fp_paint(text);
}

static void fp_tick(lv_timer_t *t)
{
    (void)t;
    if (!phone_connected()) { fp_stop("The iPhone is gone"); return; }
    if (phone_playing()) fp.heard = true;
    else if (fp.heard) { fp_stop("Found"); return; } /* someone paused it there */
    if (--fp.left <= 0) { fp_stop(NULL); return; }
    if (fp.ups < 16 && phone_volume_now() < 0.99f) phone_send(PHONE_VOL_UP, 0), fp.ups++;
    fp_paint(NULL);
}

static void fp_go(lv_event_t *e)
{
    (void)e;
    if (fp.timer) { fp_stop(NULL); return; }
    if (!phone_connected()) { sound_play(SFX_ERR), fp_paint(NULL); return; }
    fp.vol = phone_volume_now(), fp.was = fp.heard = phone_playing();
    fp.left = FP_STEPS, fp.ups = 0;
    if (!fp.was) phone_send(PHONE_PLAY, 0);
    fp.timer = lv_timer_create(fp_tick, FP_STEP_MS, NULL);
    fp_paint(NULL);
}

void tool_find_open(lv_obj_t *scr)
{
    title(scr, "Find iPhone");
    fp.key = th_box(scr, CX - 95, CX - 105, 190, 190, LV_RADIUS_CIRCLE, th->accent);
    lv_obj_add_flag(fp.key, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fp.key, fp_go, LV_EVENT_CLICKED, NULL);
    fp.word = th_text(fp.key, th->body, th_on_accent(), "");
    lv_obj_center(fp.word);
    fp.status = th_text(scr, th->small, th->dim, "");
    lv_obj_align(fp.status, LV_ALIGN_CENTER, 0, 125);
    fp.ups = 0;
    fp_paint(NULL);
}

void tool_find_close(void)
{
    fp.status = NULL;
    fp_stop(NULL);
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
    watch_refresh();
}

bool tool_weather_now(int *temp, const char **sky)
{
    *temp = wt.temp, *sky = wt_label(wt.code);
    return wt.has;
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

/* ================= calculator: goes on where you left it ================= */
#define CA_ORANGE 0xFF9F0A
static struct {
    lv_obj_t *expr, *res, *op_key[4]; /* / * - + */
    char a[32], b[32], op;
    char last_op, last_b[32]; /* what "=" repeats */
    bool entering_b, just_eq, err;
} ca;
static const char ca_ops[] = "/*-+";

static void ca_show(void)
{
    if (!ca.res) return;
    char ex[80] = "";
    if (ca.a[0]) {
        snprintf(ex, sizeof ex, "%s", ca.a);
        if (ca.op) {
            const char *o = ca.op == '/' ? "÷" : ca.op == '*' ? "×" : ca.op == '-' ? "−" : "+";
            size_t n = strlen(ex);
            snprintf(ex + n, sizeof ex - n, " %s %s", o, ca.entering_b ? ca.b : "");
        }
    }
    lv_label_set_text(ca.expr, ex);
    const char *r = ca.err ? "ERROR" : ca.b[0] ? ca.b : ca.a[0] ? ca.a : "0";
    lv_label_set_text(ca.res, r);
    th_fit(ca.res, 290);
    for (int i = 0; i < 4; i++) { /* the sign that waits for its number */
        bool on = ca.op == ca_ops[i] && !ca.b[0];
        th_fill(ca.op_key[i], on ? 0xFFFFFF : CA_ORANGE, on ? CA_ORANGE : 0xFFFFFF);
    }
    shell_state("calc %s", r);
}

static void ca_clear(void) /* the numbers only: the labels stay */
{
    ca.a[0] = ca.b[0] = ca.op = ca.last_op = 0;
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
    if (!strcmp(key, "C") || !strcmp(key, "AC")) { ca_clear(); return; }
    if (ca.err) ca_clear();
    if (!strcmp(key, "±")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!t[0] || !strcmp(t, "0")) return;
        if (t[0] == '-') memmove(t, t + 1, strlen(t));
        else { size_t n = strlen(t); if (n < 15) { memmove(t + 1, t, n + 1); t[0] = '-'; } }
        ca_show(); return;
    }
    if (!strcmp(key, "<")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        size_t n = strlen(t);
        if (ca.just_eq && !ca.entering_b) n = t[0] = 0; /* a result goes whole */
        if (n) t[n - 1] = 0;
        if (!strcmp(t, "-")) t[0] = 0;
        ca_show(); return;
    }
    if (!strcmp(key, "%")) {
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!t[0]) return;
        double v = ca_val(t) / 100.0;
        ca_fmt(v, t, 32);
        if (!strcmp(t, "ERROR")) ca.err = true;
        ca_show(); return;
    }
    if (!strcmp(key, "=")) {
        if (ca.op) { /* "5 + =" is 5 + 5 */
            if (!ca.b[0]) strcpy(ca.b, ca.a);
            ca.last_op = ca.op, strcpy(ca.last_b, ca.b);
        } else if (ca.last_op && ca.a[0]) ca.op = ca.last_op, strcpy(ca.b, ca.last_b); /* once more */
        else return;
        ca_eval();
        ca.just_eq = true;
        ca_show();
        return;
    }
    if (!strcmp(key, "+") || !strcmp(key, "-") || !strcmp(key, "*") || !strcmp(key, "/")) {
        if (ca.a[0] && ca.op && ca.b[0]) ca_eval();
        if (ca.err) { ca_show(); return; }
        if (!ca.a[0]) strcpy(ca.a, "0");
        ca.op = key[0]; ca.entering_b = true; ca.just_eq = false;
        ca_show(); return;
    }
    if (!strcmp(key, ".")) {
        if (ca.just_eq && !ca.entering_b) ca_clear();
        char *t = ca.entering_b ? ca.b : ca.a;
        if (strchr(t, '.')) return;
        if (!t[0]) strcpy(t, "0");
        size_t n = strlen(t);
        if (n < 12) { t[n] = '.'; t[n + 1] = 0; }
        ca_show(); return;
    }
    if (key[0] >= '0' && key[0] <= '9') {
        if (ca.just_eq && !ca.entering_b) { ca.a[0] = 0; ca.just_eq = false; }
        char *t = ca.entering_b ? ca.b : ca.a;
        if (!strcmp(t, "0")) t[0] = 0;
        size_t n = strlen(t);
        if (n < 12) { t[n] = key[0]; t[n + 1] = 0; }
        ca_show();
    }
}

static void ca_btn_cb(lv_event_t *e)
{
    ca_input((const char *)lv_event_get_user_data(e));
}

static lv_obj_t *ca_key(lv_obj_t *scr, int x, int y, int w, const char *text, uint32_t fill, const char *key)
{
    lv_obj_t *b = th_key(scr, x, y, w, 57, th->body, text, fill, 0xFFFFFF, NULL, NULL);
    lv_obj_set_style_radius(b, 28, 0);
    lv_obj_add_event_cb(b, ca_btn_cb, LV_EVENT_CLICKED, (void *)key);
    return b;
}

static void ca_erase_icon(lv_obj_t *key) /* the fonts have none */
{
    static const lv_point_precise_t body[] = {{0, 10}, {10, 0}, {32, 0}, {32, 20}, {10, 20}, {0, 10}}, x1[] = {{14, 5}, {24, 15}}, x2[] = {{24, 5}, {14, 15}};
    static const lv_point_precise_t *const part[] = {body, x1, x2};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *l = lv_line_create(key);
        lv_line_set_points(l, part[i], i ? 2 : 6);
        lv_obj_set_style_line_width(l, 3, 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        lv_obj_set_style_line_color(l, lv_color_white(), 0);
        lv_obj_set_pos(l, 27, 18);
    }
}

void tool_calc_open(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_image_src(scr, NULL, 0);
    ca.expr = th_text(scr, th->small, 0x8E8E93, "");
    lv_obj_set_width(ca.expr, 230);
    lv_label_set_long_mode(ca.expr, LV_LABEL_LONG_CLIP);
    lv_obj_align(ca.expr, LV_ALIGN_TOP_MID, 0, 30);
    ca.res = th_text(scr, th->big ? th->big : th->body, 0xFFFFFF, "0");
    lv_obj_align(ca.res, LV_ALIGN_CENTER, 0, 84 - CX);

    /* the rows follow the glass: the last one is shorter */
    static const char *const keys[5][4] = {
        {"C", "<", "%", "/"}, {"7", "8", "9", "*"}, {"4", "5", "6", "-"}, {"1", "2", "3", "+"}, {"±", "0", ".", "="}};
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 4; c++) {
            const char *k = keys[r][c], *text = c < 3 ? k : r == 0 ? "÷" : r == 1 ? "×" : r == 2 ? "−" : k;
            int w = r < 4 ? 90 : 72;
            lv_obj_t *b = ca_key(scr, CX - (4 * w + 15) / 2 + c * (w + 5), 118 + r * 62, w, *k == '<' ? "" : text,
                                 c == 3 ? CA_ORANGE : r ? 0x1C1C1E : 0x3A3A3C, k);
            if (*k == '<') ca_erase_icon(b);
            if (c == 3 && r < 4) ca.op_key[r] = b;
        }
    ca_show();
}

void tool_calc_close(void)
{
    ca.expr = NULL;
    ca.res = NULL;
}

/* ---------- kept in flash ---------- */

static void (*save_cb)(void);
void tools_on_save(void (*cb)(void)) { save_cb = cb; }
void tools_save(void) { if (save_cb) save_cb(); }

void tools_keep(tools_keep_t *k)
{
    memset(k, 0, sizeof *k);
    k->pass_len = (uint8_t)pw.len, k->pass_set = (uint8_t)pw.set;
    timers_keep(k);
    games_keep(&k->games);
}

void tools_restore(const tools_keep_t *k)
{
    if (k->pass_len >= 4 && k->pass_len <= 24) pw.len = k->pass_len;
    if (k->pass_set >= 1 && k->pass_set <= 7) pw.set = k->pass_set;
    timers_restore(k);
    games_restore(&k->games);
}
