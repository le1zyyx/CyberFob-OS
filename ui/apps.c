/* The menu's apps. Each one builds its screen in open() and cleans its timers in close().
   Colours, fonts, the clock face and the meters come from the current theme (theme.h). */
#include "doodle.h"
#include "mic.h"
#include "phone.h"
#include "power.h"
#include "profile.h"
#include "extra.h"
#include "shell.h"
#include "theme.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SCR 466

static lv_obj_t *dot(lv_obj_t *parent, int x, int y, int size, uint32_t color)
{
    return th_box(parent, x - size / 2, y - size / 2, size, size, LV_RADIUS_CIRCLE, color);
}

/* ================= timer: custom H:M:S, keeps running when you leave ================= */

static struct {
    int set_sec; /* configured duration */
    bool running, open;
    uint32_t end_tick, left_ms; /* left_ms when paused */
    lv_obj_t *arc, *time, *start, *h, *m, *s;
    lv_timer_t *ui;
    /* the terminal face: a ring of 60 one-minute cells with a knob, block digits, two buttons */
    lv_obj_t *grid, *head, *sub, *go, *pause, *foot;
    th_cell_t tc[70 + 147 + 60 + 2]; /* "MM" while setting, "MM:SS" while counting, the ring, the knob */
} tm_ = {.set_sec = 300, .left_ms = 300000};
#define TM_MM 0
#define TM_MMSS 70
#define TM_RING (70 + 147)
#define TM_KNOB (70 + 147 + 60)

static uint32_t timer_left(void)
{
    if (!tm_.running) return tm_.left_ms;
    int32_t left = (int32_t)(tm_.end_tick - lv_tick_get());
    return left > 0 ? (uint32_t)left : 0;
}

static void timer_sync_labels(void)
{
    if (!tm_.h) return;
    int sec = tm_.set_sec; if (sec < 0) sec = 0;
    lv_label_set_text_fmt(tm_.h, "%02d", sec / 3600);
    lv_label_set_text_fmt(tm_.m, "%02d", (sec / 60) % 60);
    lv_label_set_text_fmt(tm_.s, "%02d", sec % 60);
}

static void timer_ui_term(void)
{
    uint32_t left = timer_left();
    bool fresh = !tm_.running && left == (uint32_t)tm_.set_sec * 1000U;
    char t[32];
    lv_label_set_text(tm_.head, th_label(fresh ? "cyberfob // таймер" : tm_.running ? "таймер // идёт" : "таймер // пауза"));
    int mm = tm_.set_sec / 60;
    if (mm > 99) mm = 99;
    if (fresh) {
        snprintf(t, sizeof t, "%02d", mm);
        th_blocks_hide(tm_.grid, tm_.tc + TM_MMSS, 147);
        th_blocks_show(tm_.grid, tm_.tc + TM_MM, t, th->text);
        lv_label_set_text(tm_.sub, th_label("минут"));
    } else {
        unsigned sec = (unsigned)(left / 1000);
        snprintf(t, sizeof t, "%02u:%02u", sec / 60, sec % 60);
        th_blocks_hide(tm_.grid, tm_.tc + TM_MM, 70);
        th_blocks_show(tm_.grid, tm_.tc + TM_MMSS, t, tm_.running ? th->text : th->dim);
        snprintf(t, sizeof t, "из %02d:%02d", tm_.set_sec / 60, tm_.set_sec % 60);
        lv_label_set_text(tm_.sub, th_label(t));
    }
    int lit = fresh ? (tm_.set_sec / 60) : (int)((left + 59999) / 60000);
    if (lit > 60) lit = 60;
    bool blink = tm_.running && lv_tick_get() / 500 % 2;
    for (int i = 0; i < 60; i++)
        th_cell_set(tm_.grid, &tm_.tc[TM_RING + i], i < lit - 1 || (i == lit - 1 && !blink) ? th->text : i == lit - 1 ? th->dim : th->off);
    th_cell_t *k = &tm_.tc[TM_KNOB];
    float a = ((tm_.set_sec / 60) - 0.5f) * 6.2831853f / 60 - 1.5707963f;
    int kx = (int)lroundf(SCR / 2 + cosf(a) * 196), ky = (int)lroundf(SCR / 2 + sinf(a) * 196);
    if (k[0].x != kx - 11 || k[0].y != ky - 11 || (k[0].color == TH_NONE) == fresh) {
        k[0] = (th_cell_t){(int16_t)(kx - 11), (int16_t)(ky - 11), 22, 22, fresh ? th->text : TH_NONE};
        k[1] = (th_cell_t){(int16_t)(kx - 4), (int16_t)(ky - 4), 8, 8, fresh ? th->bg : TH_NONE};
        lv_obj_invalidate(tm_.grid);
    }
    lv_obj_set_flag(tm_.go, LV_OBJ_FLAG_HIDDEN, tm_.running);
    lv_obj_set_flag(tm_.pause, LV_OBJ_FLAG_HIDDEN, !tm_.running);
    lv_label_set_text(tm_.foot, th_label(fresh ? TH_DOWN " назад" : TH_DOWN " сброс"));
}

static void timer_ui(lv_timer_t *t)
{
    (void)t;
    if (!tm_.open) return;
    if (TH_TERMINAL) { timer_ui_term(); return; }
    uint32_t left = timer_left();
    bool fresh = !tm_.running && left == (uint32_t)tm_.set_sec * 1000U;
    unsigned sec = (unsigned)(left / 1000);
    if (tm_.time) lv_label_set_text_fmt(tm_.time, "%02u:%02u:%02u", sec / 3600, (sec / 60) % 60, sec % 60);
    if (tm_.start) lv_label_set_text(lv_obj_get_child(tm_.start, 0), tm_.running ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    if (tm_.arc) {
        uint32_t total = (uint32_t)tm_.set_sec * 1000U;
        int pct = total ? (int)(left * 100 / total) : 0;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        lv_bar_set_value(tm_.arc, pct, LV_ANIM_OFF); /* reused as bar */
    }
    if (tm_.h) {
        if (fresh) { lv_obj_clear_state(tm_.h, LV_STATE_DISABLED); lv_obj_clear_state(tm_.m, LV_STATE_DISABLED); lv_obj_clear_state(tm_.s, LV_STATE_DISABLED); }
        else { lv_obj_add_state(tm_.h, LV_STATE_DISABLED); lv_obj_add_state(tm_.m, LV_STATE_DISABLED); lv_obj_add_state(tm_.s, LV_STATE_DISABLED); }
    }
}

static void timer_watch(lv_timer_t *t) /* runs always: rings even when the app is closed */
{
    (void)t;
    if (tm_.running && timer_left() == 0) {
        tm_.running = false;
        tm_.left_ms = (uint32_t)tm_.set_sec * 1000U;
        power_wake();
        shell_home();
        sound_play(SFX_ALARM);
    }
}

static void timer_apply_set(void)
{
    if (tm_.set_sec < 1) tm_.set_sec = 1;
    if (tm_.set_sec > 23 * 3600 + 59 * 60 + 59) tm_.set_sec = 23 * 3600 + 59 * 60 + 59;
    tm_.left_ms = (uint32_t)tm_.set_sec * 1000U;
    timer_sync_labels();
    timer_ui(NULL);
}

static void timer_adj(lv_event_t *e)
{
    if (tm_.running || timer_left() != (uint32_t)tm_.set_sec * 1000U) return;
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    tm_.set_sec += delta;
    timer_apply_set();
}

static void timer_preset(lv_event_t *e)
{
    if (tm_.running) return;
    tm_.set_sec = (int)(intptr_t)lv_event_get_user_data(e);
    timer_apply_set();
}

static void timer_start(lv_event_t *e)
{
    (void)e;
    if (tm_.running) { tm_.left_ms = timer_left(); tm_.running = false; }
    else {
        if (timer_left() == 0) tm_.left_ms = (uint32_t)tm_.set_sec * 1000U;
        tm_.end_tick = lv_tick_get() + tm_.left_ms;
        tm_.running = true;
    }
    timer_ui(NULL);
}

static void timer_reset(lv_event_t *e)
{
    (void)e;
    tm_.running = false;
    tm_.left_ms = (uint32_t)tm_.set_sec * 1000U;
    timer_sync_labels();
    timer_ui(NULL);
}

/* top: start and pause; bottom: reset a used timer, or leave a fresh one */
static bool timer_button(int id)
{
    bool fresh = !tm_.running && timer_left() == (uint32_t)tm_.set_sec * 1000U;
    if (id == FOB_BTN_PWR) timer_start(NULL);
    else if (!fresh) timer_reset(NULL);
    else return false;
    return true;
}

static void timer_drag(lv_event_t *e)
{
    (void)e; /* replaced by explicit +/- controls */
}

static void timer_open_term(lv_obj_t *scr)
{
    tm_.head = th_header(scr, "", 92);
    th_blocks(tm_.tc + TM_MM, 174, 163, "00", 11, 9);
    th_blocks(tm_.tc + TM_MMSS, 97, 163, "00:00", 11, 9);
    th_ring(tm_.tc + TM_RING, 60, 196, 9);
    tm_.tc[TM_KNOB] = tm_.tc[TM_KNOB + 1] = (th_cell_t){0, 0, 1, 1, TH_NONE};
    tm_.grid = th_cells(scr, tm_.tc, TM_KNOB + 2);
    tm_.sub = th_text_at(scr, th->tiny, th->dim, "", -1, 251);
    lv_obj_set_style_text_letter_space(tm_.sub, 2, 0);
    tm_.go = th_button_at(scr, 163, 286, 140, TH_UP " старт", true, timer_start);
    tm_.pause = th_button_at(scr, 163, 286, 140, TH_UP " пауза", false, timer_start);
    tm_.foot = th_footer(scr, "", 347);
}

static void timer_open(lv_obj_t *scr)
{
    if (!tm_.running && !tm_.left_ms) tm_.left_ms = (uint32_t)tm_.set_sec * 1000U;
    tm_.open = true;
    if (TH_TERMINAL) {
        timer_open_term(scr);
        timer_ui(NULL);
        tm_.ui = lv_timer_create(timer_ui, 100, NULL);
        return;
    }

    tm_.time = th_text(scr, th->big ? th->big : th->body, th->text, "00:05:00");
    lv_obj_align(tm_.time, LV_ALIGN_TOP_MID, 0, 118);

    /* progress bar */
    tm_.arc = (lv_obj_t *)lv_bar_create(scr); /* stored in arc field as bar */
    lv_obj_set_size(tm_.arc, 240, 8);
    lv_obj_align(tm_.arc, LV_ALIGN_TOP_MID, 0, 166);
    lv_bar_set_range((lv_obj_t *)tm_.arc, 0, 100);
    lv_obj_set_style_bg_color((lv_obj_t *)tm_.arc, lv_color_hex(th->faint), 0);
    lv_obj_set_style_bg_color((lv_obj_t *)tm_.arc, lv_color_hex(th->accent), LV_PART_INDICATOR);
    lv_obj_set_style_radius((lv_obj_t *)tm_.arc, 4, 0);
    lv_obj_set_style_radius((lv_obj_t *)tm_.arc, 4, LV_PART_INDICATOR);

    /* H M S adjust */
    static const char *lbl[] = {"Ч", "М", "С"};
    static const int deltas[] = {3600, 60, 1};
    for (int i = 0; i < 3; i++) {
        int x = (i - 1) * 86;
        lv_obj_t *up = th_button(scr, "+", false, NULL);
        lv_obj_set_size(up, 56, 38); lv_obj_align(up, LV_ALIGN_TOP_MID, x, 190);
        lv_obj_add_event_cb(up, timer_adj, LV_EVENT_CLICKED, (void *)(intptr_t)deltas[i]);
        lv_obj_t *val = th_text(scr, th->body, th->text, "00");
        lv_obj_align(val, LV_ALIGN_TOP_MID, x, 236);
        if (i == 0) tm_.h = val; else if (i == 1) tm_.m = val; else tm_.s = val;
        lv_obj_t *dn = th_button(scr, "-", false, NULL);
        lv_obj_set_size(dn, 56, 38); lv_obj_align(dn, LV_ALIGN_TOP_MID, x, 268);
        lv_obj_add_event_cb(dn, timer_adj, LV_EVENT_CLICKED, (void *)(intptr_t)(-deltas[i]));
        lv_obj_t *cap = th_text(scr, th->tiny ? th->tiny : th->small, th->dim, lbl[i]);
        lv_obj_align(cap, LV_ALIGN_TOP_MID, x, 312);
    }

    /* presets */
    static const int ps[] = {60, 180, 300, 600};
    static const char *pn[] = {"1м", "3м", "5м", "10м"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *p = th_button(scr, pn[i], false, NULL);
        lv_obj_set_size(p, 58, 34);
        lv_obj_align(p, LV_ALIGN_TOP_MID, (i - 1) * 64 - 32, 334);
        lv_obj_add_event_cb(p, timer_preset, LV_EVENT_CLICKED, (void *)(intptr_t)ps[i]);
    }

    tm_.start = th_button(scr, LV_SYMBOL_PLAY, true, timer_start);
    lv_obj_set_size(tm_.start, 84, 56);
    lv_obj_align(tm_.start, LV_ALIGN_TOP_MID, -50, 382);
    lv_obj_t *reset = th_button(scr, LV_SYMBOL_REFRESH, false, timer_reset);
    lv_obj_set_size(reset, 84, 56);
    lv_obj_align(reset, LV_ALIGN_TOP_MID, 50, 382);

    timer_sync_labels();
    timer_ui(NULL);
    tm_.ui = lv_timer_create(timer_ui, 200, NULL);
}

static void timer_close(void)
{
    if (tm_.ui) lv_timer_delete(tm_.ui);
    tm_.ui = NULL;
    tm_.arc = NULL;
    tm_.time = NULL;
    tm_.start = NULL;
    tm_.h = tm_.m = tm_.s = NULL;
    tm_.open = false;
}

/* ================= torch: the whole AMOLED as a lamp; tap for colour, drag up/down for brightness ================= */

static struct {
    lv_obj_t *scr, *hint;
    int color;
    float level;
    int32_t drag_y;
} tc = {.level = 1};

static void torch_paint(void)
{
    static const uint32_t colors[] = {0xFFFFFF, 0xFFD9A0, 0xFF2A1A};
    uint32_t c = colors[tc.color];
    lv_obj_set_style_bg_image_src(tc.scr, NULL, 0);
    lv_obj_set_style_bg_color(tc.scr, lv_color_make((uint8_t)((c >> 16 & 255) * tc.level), (uint8_t)((c >> 8 & 255) * tc.level),
                                                    (uint8_t)((c & 255) * tc.level)), 0);
}

static void torch_input(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (code == LV_EVENT_PRESSED) tc.drag_y = p.y;
    else if (code == LV_EVENT_PRESSING) {
        tc.level = fmaxf(0.15f, fminf(1, tc.level - (p.y - tc.drag_y) / 300.0f));
        tc.drag_y = p.y;
        torch_paint();
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        tc.color = (tc.color + 1) % 3;
        torch_paint();
    }
}

static void torch_open(lv_obj_t *scr)
{
    tc.scr = scr;
    torch_paint();
    tc.hint = th_text(scr, th->small, 0x777777, "тап — цвет\nвверх/вниз — яркость");
    lv_obj_center(tc.hint);
    lv_obj_fade_out(tc.hint, 600, 1800);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, torch_input, LV_EVENT_ALL, NULL);
}

/* ================= quick QR: your links to show people; swipe left/right ================= */
/* Built here with qrcodegen at HIGH error correction (30%) instead of lv_qrcode (15%),
   so the brand mark in the middle can cover modules and the code still scans. */
#include "src/libs/qrcode/qrcodegen.h"

#define QR_COUNT (profile_links() ? profile_links() : 1) /* the links set in the panel (profile.h) */
#define QR_PX 240
#define QR_TERM 252 /* the terminal's code fills its ink plate, modules in the background colour */
static struct {
    lv_obj_t *pg[2], *img[2], *service[2], *name[2]; /* two pages: the one up and the one sliding in */
    lv_obj_t *dots[8], *head, *grid;
    th_cell_t pages[8];
    lv_draw_buf_t *buf[8];   /* every code drawn once: the Telegram plane takes longer than a frame */
    lv_timer_t *warm;
    int i, size, dir, theme, cur, rev; /* rev: the profile the codes were drawn from */
    uint8_t done;             /* which bufs hold their code for this theme */
} qr;

static void qr_render(int i)
{
    if (qr.done >> i & 1) return;
    qr.done |= (uint8_t)(1 << i);
    const char *text = profile_link(i)->url;
    int brand = profile_brand(text);
    static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    uint32_t *px = (uint32_t *)qr.buf[i]->data, size = qr.size;
    uint32_t light = TH_TERMINAL ? 0xFF000000 | th->text : 0xFFFFFFFF, dark = TH_TERMINAL ? 0xFF000000 | th->bg : 0xFF000000;
    for (uint32_t i = 0; i < size * size; i++) px[i] = light;
    if (!qrcodegen_encodeText(text, tmp, code, qrcodegen_Ecc_HIGH, 1, 10, qrcodegen_Mask_AUTO, true)) return;
    /* whole pixels per module and a quiet zone: four modules on white, the plate's 10 px edge in the terminal */
    int n = qrcodegen_getSize(code), m = TH_TERMINAL ? (int)(size - 20) / n : (int)size / (n + 4), off = ((int)size - m * n) / 2;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (qrcodegen_getModule(code, x, y))
                for (int dy = 0; dy < m; dy++)
                    for (int dx = 0; dx < m; dx++) px[(off + y * m + dy) * size + off + x * m + dx] = dark;
    int logo = (int)(m * n * 0.26f); /* about a quarter of the code: well inside what HIGH can lose */
    if (brand && TH_TERMINAL) doodle_brand_ink(brand, px, (int)size, ((int)size - logo) / 2, ((int)size - logo) / 2, logo, dark, light);
    else if (brand) doodle_brand(brand, px, (int)size, ((int)size - logo) / 2, ((int)size - logo) / 2, logo);
}

static void qr_warm(lv_timer_t *t) /* the others, one a tick, while nobody is swiping yet */
{
    for (int i = 0; i < QR_COUNT && i < 8; i++)
        if (!(qr.done >> i & 1)) { qr_render(i); return; }
    lv_timer_delete(t), qr.warm = NULL;
}

static void qr_fill(int p, int i) /* page p shows code i */
{
    qr_render(i);
    lv_image_set_src(qr.img[p], qr.buf[i]);
    if (TH_TERMINAL) {
        char t[96];
        snprintf(t, sizeof t, "%s #%06X // %s#", profile_link(i)->service, (unsigned)th->dim, profile_link(i)->handle);
        lv_label_set_text(qr.service[p], th_label(t));
        return;
    }
    lv_label_set_text(qr.service[p], th_label(profile_link(i)->service));
    lv_label_set_text(qr.name[p], profile_link(i)->handle); /* handles stay as they are */
}

static void qr_marks(void) /* where we are: the header and the page cells, or the dots */
{
    if (TH_TERMINAL) {
        char t[48];
        snprintf(t, sizeof t, "cyberfob // qr %d/%d", qr.i + 1, QR_COUNT);
        lv_label_set_text(qr.head, th_label(t));
        for (int k = 0; k < QR_COUNT && k < 8; k++) th_cell_set(qr.grid, &qr.pages[k], k == qr.i ? th->text : th->off);
    } else
        for (int k = 0; k < QR_COUNT && k < 8; k++) lv_obj_set_style_bg_opa(qr.dots[k], k == qr.i ? LV_OPA_COVER : LV_OPA_30, 0);
}

/* a carousel: the code goes with the finger and the next one comes in right behind it */
static void qr_slide(void *v, int32_t t)
{
    (void)v;
    int x = qr.dir * SCR * t / 1000;
    lv_obj_set_style_translate_x(qr.pg[qr.cur], -x, 0);
    lv_obj_set_style_translate_x(qr.pg[!qr.cur], qr.dir * SCR - x, 0);
}

static void qr_landed(lv_anim_t *a)
{
    (void)a;
    qr.cur = !qr.cur;
    lv_obj_add_flag(qr.pg[!qr.cur], LV_OBJ_FLAG_HIDDEN);
}

static void qr_gesture(lv_event_t *e)
{
    (void)e;
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    if (d != LV_DIR_LEFT && d != LV_DIR_RIGHT) return;
    if (lv_anim_delete(&qr, qr_slide)) qr_slide(NULL, 1000), qr_landed(NULL); /* a swipe mid-slide: land the last one first */
    qr.dir = d == LV_DIR_LEFT ? 1 : -1;
    qr.i = (qr.i + QR_COUNT + qr.dir) % QR_COUNT;
    qr_fill(!qr.cur, qr.i);
    lv_obj_remove_flag(qr.pg[!qr.cur], LV_OBJ_FLAG_HIDDEN);
    qr_marks();
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &qr);
    lv_anim_set_exec_cb(&a, qr_slide);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 320);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, qr_landed);
    lv_anim_start(&a);
}

static void qr_close(void)
{
    lv_anim_delete(&qr, qr_slide);
    if (qr.warm) lv_timer_delete(qr.warm), qr.warm = NULL;
}

static void qr_open(lv_obj_t *scr)
{
    int size = TH_TERMINAL ? QR_TERM : QR_PX;
    if (qr.theme != theme_index() + 1) qr.done = 0, qr.theme = theme_index() + 1; /* other colours */
    if (qr.rev != profile_rev) qr.done = 0, qr.rev = profile_rev, qr.i = 0;  /* other links */
    for (int k = 0; k < QR_COUNT && k < 8; k++) {
        if (qr.buf[k] && qr.size != size) lv_draw_buf_destroy(qr.buf[k]), qr.buf[k] = NULL, qr.done = 0;
        if (!qr.buf[k]) qr.buf[k] = lv_draw_buf_create(size, size, LV_COLOR_FORMAT_ARGB8888, 0);
    }
    qr.size = size;
    if (!qr.warm) qr.warm = lv_timer_create(qr_warm, 60, NULL);
    lv_obj_add_event_cb(scr, qr_gesture, LV_EVENT_GESTURE, NULL);
    for (int p = 0; p < 2; p++) {
        lv_obj_t *pg = qr.pg[p] = th_box(scr, 0, 0, SCR, SCR, 0, 0);
        lv_obj_set_style_bg_opa(pg, LV_OPA_TRANSP, 0);
        if (TH_TERMINAL) {
            qr.img[p] = lv_image_create(pg);
            lv_obj_set_pos(qr.img[p], 107, 78);
            qr.service[p] = th_text_at(pg, th->tiny_bold, th->text, "", -1, 345);
            lv_label_set_recolor(qr.service[p], true);
            continue;
        }
        lv_obj_t *card = th_box(pg, (SCR - 270) / 2, (SCR - 270) / 2 + 18, 270, 270, th->radius ? 22 : 0, 0xFFFFFF);
        qr.img[p] = lv_image_create(card);
        lv_obj_center(qr.img[p]);
        qr.service[p] = th_text(pg, th->small, th->dim, "");
        lv_obj_align(qr.service[p], LV_ALIGN_TOP_MID, 0, 30);
        qr.name[p] = th_text(pg, th->body, th->text, "");
        lv_obj_set_style_text_letter_space(qr.name[p], 0, 0);
        lv_obj_align(qr.name[p], LV_ALIGN_TOP_MID, 0, 56);
    }
    if (TH_TERMINAL) {
        qr.head = th_header(scr, "", 40);
        for (int k = 0; k < QR_COUNT && k < 8; k++) qr.pages[k] = (th_cell_t){(int16_t)(SCR / 2 - (QR_COUNT * 11 - 2) / 2 + k * 11), 376, 9, 9, th->off};
        qr.grid = th_cells(scr, qr.pages, QR_COUNT < 8 ? QR_COUNT : 8);
        th_footer(scr, TH_LEFT " " TH_RIGHT " свайп   " TH_DOWN " назад", 399);
    } else
        for (int k = 0; k < QR_COUNT && k < 8; k++)
            qr.dots[k] = dot(scr, SCR / 2 + (int)((k - (QR_COUNT - 1) / 2.0f) * 18), SCR - 54, 8, th->text);
    qr.cur = 0;
    lv_obj_add_flag(qr.pg[1], LV_OBJ_FLAG_HIDDEN);
    qr_fill(0, qr.i);
    qr_marks();
}

/* ================= stopwatch: top button starts and marks laps, bottom resets; tap pauses ================= */

#define MAX_LAPS 99
static struct {
    bool running;
    uint32_t start, acc; /* ms: when it last started, and what came before */
    uint32_t laps[MAX_LAPS];
    int n;
    lv_obj_t *time, *cs, *list;
    lv_timer_t *ui;
    lv_obj_t *grid, *lap_rows[3], *foot; /* terminal */
    th_cell_t tc[147];
    int drawn;
} sw;

static uint32_t sw_elapsed(void) { return sw.acc + (sw.running ? lv_tick_elaps(sw.start) : 0); }

static void sw_draw_term(void)
{
    uint32_t e = sw_elapsed();
    char t[32];
    snprintf(t, sizeof t, "%02u:%02u", (unsigned)(e / 60000 % 100), (unsigned)(e / 1000 % 60));
    th_blocks_show(sw.grid, sw.tc, t, sw.running || !e ? th->text : th->dim);
    lv_label_set_text_fmt(sw.cs, ".%02u", (unsigned)(e / 10 % 100));
    int state = sw.n * 4 + sw.running * 2 + (e > 0);
    if (state == sw.drawn) return;
    sw.drawn = state;
    for (int k = 0; k < 3; k++) { /* the last three laps, newest first */
        int i = sw.n - 1 - k;
        if (i < 0) { lv_label_set_text(sw.lap_rows[k], ""); continue; }
        uint32_t lap = sw.laps[i] - (i ? sw.laps[i - 1] : 0);
        char key[16];
        snprintf(key, sizeof key, "кр %02d", i + 1);
        snprintf(t, sizeof t, "%02u:%02u.%02u", (unsigned)(lap / 60000), (unsigned)(lap / 1000 % 60), (unsigned)(lap / 10 % 100));
        th_leader(sw.lap_rows[k], key, t, 234);
    }
    lv_label_set_text(sw.foot, th_label(sw.running ? TH_UP " круг   " TH_DOWN " сброс" : e ? TH_UP " дальше   " TH_DOWN " сброс"
                                                                                       : TH_UP " старт   " TH_DOWN " назад"));
}

static void sw_draw(lv_timer_t *t)
{
    (void)t;
    if (!sw.time) return;
    if (TH_TERMINAL) { sw_draw_term(); return; }
    uint32_t e = sw_elapsed();
    lv_label_set_text_fmt(sw.time, "%02u:%02u", (unsigned)(e / 60000 % 100), (unsigned)(e / 1000 % 60));
    lv_label_set_text_fmt(sw.cs, ".%02u", (unsigned)(e / 10 % 100));
    char buf[160] = "", line[48];
    for (int i = sw.n - 1; i >= 0 && i >= sw.n - 3; i--) { /* the last three laps, newest first */
        uint32_t lap = sw.laps[i] - (i ? sw.laps[i - 1] : 0);
        snprintf(line, sizeof line, "%sкруг %d   %02u:%02u.%02u", buf[0] ? "\n" : "", i + 1, (unsigned)(lap / 60000),
                 (unsigned)(lap / 1000 % 60), (unsigned)(lap / 10 % 100));
        strncat(buf, line, sizeof buf - strlen(buf) - 1);
    }
    lv_label_set_text(sw.list, th_label(buf));
    lv_obj_set_style_text_color(sw.time, lv_color_hex(sw.running || !e ? th->text : th->dim), 0);
}

static bool sw_button(int id)
{
    if (id == FOB_BTN_PWR) { /* start, then a lap mark every press */
        if (!sw.running) sw.start = lv_tick_get(), sw.running = true;
        else if (sw.n < MAX_LAPS) sw.laps[sw.n++] = sw_elapsed();
    } else { /* reset, or leave once there is nothing to reset */
        if (!sw.running && !sw_elapsed()) return false;
        sw.running = false, sw.acc = 0, sw.n = 0;
    }
    sw_draw(NULL);
    return true;
}

static void sw_tap(lv_event_t *e) /* pause and go on */
{
    (void)e;
    if (sw.running) sw.acc = sw_elapsed(), sw.running = false;
    else if (sw.acc) sw.start = lv_tick_get(), sw.running = true;
    sw_draw(NULL);
}

static void sw_open(lv_obj_t *scr)
{
    if (TH_TERMINAL) {
        th_header(scr, "cyberfob // секундомер", 40);
        th_blocks(sw.tc, 97, 97, "00:00", 11, 9);
        sw.grid = th_cells(scr, sw.tc, 147);
        sw.time = sw.grid; /* "open" */
        sw.cs = th_text_at(scr, th->body, th->dim, "", -1, 186);
        const uint32_t ink[3] = {th->text, th->dim, th->mute};
        for (int k = 0; k < 3; k++) sw.lap_rows[k] = th_text_at(scr, th->tiny, ink[k], "", 116, 237 + k * 26);
        th_text_at(scr, th->tiny, th->mute, "тап: пауза", -1, 341);
        sw.foot = th_footer(scr, "", 367);
        sw.drawn = -1;
        lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(scr, sw_tap, LV_EVENT_SHORT_CLICKED, NULL);
        sw_draw(NULL);
        sw.ui = lv_timer_create(sw_draw, 33, NULL);
        return;
    }
    sw.time = th_text(scr, th->digits, th->text, "");
    lv_obj_align(sw.time, LV_ALIGN_CENTER, 0, -60);
    sw.cs = th_text(scr, th->body, th->dim, "");
    lv_obj_align(sw.cs, LV_ALIGN_CENTER, 0, 4);
    sw.list = th_text(scr, th->small, th->text, "");
    lv_obj_align(sw.list, LV_ALIGN_CENTER, 0, 74);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, sw_tap, LV_EVENT_SHORT_CLICKED, NULL);
    sw_draw(NULL);
    sw.ui = lv_timer_create(sw_draw, 33, NULL);
}

static void sw_close(void)
{
    lv_timer_delete(sw.ui);
    sw.time = NULL;
}

/* ================= timer + stopwatch: one menu item ================= */
static struct { lv_obj_t *scr; int mode; } clock_app; /* 0=pick, 1=timer, 2=stopwatch */

static void clock_show(void);

static void clock_pick(lv_event_t *e)
{
    int next = (int)(intptr_t)lv_event_get_user_data(e);
    if (next == clock_app.mode) return;
    if (clock_app.mode == 1) timer_close();
    else if (clock_app.mode == 2) sw_close();
    else if (clock_app.mode == 3) tool_alarm_close();
    clock_app.mode = next;
    clock_show();
}

static void clock_back_pick(lv_event_t *e)
{
    (void)e;
    if (clock_app.mode == 1) timer_close();
    else if (clock_app.mode == 2) sw_close();
    else if (clock_app.mode == 3) tool_alarm_close();
    clock_app.mode = 0;
    clock_show();
}

static void clock_show(void)
{
    lv_obj_t *scr = clock_app.scr;
    if (!scr) return;
    int mode = clock_app.mode ? clock_app.mode : 1;
    lv_obj_clean(scr);
    th_screen(scr);
    clock_app.mode = mode;
    if (mode == 1) timer_open(scr);
    else if (mode == 2) sw_open(scr);
    else tool_alarm_open(scr);

    /* tabs on top (drawn last so they stay clickable above content) */
    static const char *names[] = {"ТАЙМЕР", "СЕКУНД", "БУДИЛ."};
    for (int i = 0; i < 3; i++) {
        bool on = (mode == i + 1);
        lv_obj_t *b = lv_button_create(scr);
        lv_obj_set_size(b, 96, 36);
        lv_obj_align(b, LV_ALIGN_TOP_MID, (i - 1) * 100, 64);
        lv_obj_set_style_radius(b, th->radius, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x141414), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(on ? th->accent : 0x2A2A2A), 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b, clock_pick, LV_EVENT_CLICKED, (void *)(intptr_t)(i + 1));
        lv_obj_t *l = th_text(b, th->tiny ? th->tiny : th->small, on ? th->text : th->dim, names[i]);
        lv_obj_center(l);
        lv_obj_move_foreground(b);
    }
}

static void clock_open(lv_obj_t *scr)
{
    clock_app.scr = scr;
    clock_app.mode = 1;
    clock_show();
}

static void clock_close(void)
{
    if (clock_app.mode == 1) timer_close();
    else if (clock_app.mode == 2) sw_close();
    else if (clock_app.mode == 3) tool_alarm_close();
    clock_app.mode = 0;
    clock_app.scr = NULL;
}

static bool clock_button(int id)
{
    if (clock_app.mode == 1) return timer_button(id);
    if (clock_app.mode == 2) return sw_button(id);
    /* alarm tab: top toggles, bottom no-op */
    if (clock_app.mode == 3) {
        if (id == FOB_BTN_PWR) {
            int h=0,m=0; bool on=false; tool_alarm_get(&h,&m,&on);
            tool_alarm_set(h,m,!on);
            tool_alarm_save();
            clock_show();
            return true;
        }
        return false;
    }
    return false;
}

/* ================= badge: the name, big; a tap or the top button changes the layout ================= */

#ifdef CYBERFOB_AITU /* the owner's own build: the AITU mark (not part of the public firmware) */
extern const lv_image_dsc_t aitu_mark_420, aitu_mark_118; /* drawn at these sizes from the vector: tools/aitu.py */
#endif
#define BADGE_FIRST profile.first /* set in the panel */
#define BADGE_LAST profile.last

static struct { lv_obj_t *box; int look; } bd; /* the look stays while the badge is closed */

/* the AITU rings are round about the dot at (137, 120) of the 240 px mask: that dot goes to (cx, cy) */
static void badge_mark(int size, int cx, int cy, uint32_t color)
{
#ifndef CYBERFOB_AITU
    /* the mark: an open ring, the gap filled by a dot */
    lv_obj_t *a = lv_arc_create(bd.box);
    lv_obj_set_size(a, size, size);
    lv_obj_set_pos(a, cx - size / 2, cy - size / 2);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_angles(a, 34, 326);
    lv_obj_set_style_arc_width(a, size / 9, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, size / 9, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *d = th_box(bd.box, cx + size * 42 / 100 - size / 18, cy - size / 18, size / 9, size / 9, LV_RADIUS_CIRCLE, color);
    lv_obj_add_flag(d, LV_OBJ_FLAG_IGNORE_LAYOUT);
#else
    /* each size has its own mask made from the logo's vector: a scaled raster goes soft */
    const lv_image_dsc_t *src = size == 118 ? &aitu_mark_118 : &aitu_mark_420;
    int w = (int)src->header.w;
    lv_obj_t *m = lv_image_create(bd.box);
    lv_image_set_src(m, src);
    lv_obj_set_style_image_recolor(m, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(m, LV_OPA_COVER, 0);
    lv_obj_set_pos(m, cx - 137 * w / 240, cy - 120 * w / 240);
    if (w != size) lv_image_set_pivot(m, 137 * w / 240, 120 * w / 240), lv_image_set_scale(m, (uint32_t)(256 * size / w));
#endif
}

static void badge_line(const char *text, const lv_font_t *font, uint32_t color, int y, int space)
{
    lv_obj_set_style_text_letter_space(th_text_at(bd.box, font, color, text, -1, y), space, 0);
}

static void badge_build(void)
{
    lv_obj_clean(bd.box);
    const lv_font_t *big = th->big ? th->big : th->body;
    if (bd.look == 0) { /* the name alone, on a dial */
        if (TH_TERMINAL) {
            static th_cell_t ring[72];
            th_ring(ring, 72, 214, 5);
            for (int i = 0; i < 72; i += 6) ring[i].color = th->mute;
            th_cells(bd.box, ring, 72);
        } else {
            lv_obj_t *sc = lv_scale_create(bd.box);
            lv_obj_set_size(sc, 444, 444);
            lv_obj_center(sc);
            lv_scale_set_mode(sc, LV_SCALE_MODE_ROUND_INNER);
            lv_scale_set_angle_range(sc, 360);
            lv_scale_set_rotation(sc, 270);
            lv_scale_set_total_tick_count(sc, 61);
            lv_scale_set_major_tick_every(sc, 5);
            lv_scale_set_label_show(sc, false);
            lv_obj_set_style_arc_width(sc, 0, 0);
            lv_obj_set_style_length(sc, 7, LV_PART_ITEMS);
            lv_obj_set_style_line_width(sc, 2, LV_PART_ITEMS);
            lv_obj_set_style_line_color(sc, lv_color_hex(th->faint), LV_PART_ITEMS);
            lv_obj_set_style_length(sc, 14, LV_PART_INDICATOR);
            lv_obj_set_style_line_width(sc, 2, LV_PART_INDICATOR);
            lv_obj_set_style_line_color(sc, lv_color_hex(th->dim), LV_PART_INDICATOR);
        }
        badge_line(BADGE_FIRST, big, th->text, 152, 2);
        badge_line(BADGE_LAST, big, th->text, 224, 2);
        th_box(bd.box, SCR / 2 - 40, 310, 80, 4, 0, th->accent);
        if (profile.org[0]) badge_line(profile.org, th->tiny_bold, th->dim, 336, 6);
    } else if (bd.look == 1) { /* the mark small on top, the name under it */
        badge_mark(118, SCR / 2, 112, th->text);
        badge_line(BADGE_FIRST, big, th->text, 204, 1);
        badge_line(BADGE_LAST, big, th->text, 266, 1);
        th_box(bd.box, SCR / 2 - 80, 350, 160, 2, 0, th->faint);
        if (profile.org[0]) badge_line(profile.org, th->tiny_bold, th->accent, 366, 6);
    } else { /* the mark faint behind the name */
        badge_mark(420, SCR / 2, SCR / 2, th->faint);
        badge_line(BADGE_FIRST, big, th->text, 164, 2);
        badge_line(BADGE_LAST, big, th->text, 236, 2);
        th_box(bd.box, SCR / 2 - 20, 320, 40, 4, 0, th->accent);
    }
}

static void badge_next(void) { bd.look = (bd.look + 1) % 3, badge_build(); }
static void badge_tap(lv_event_t *e) { (void)e; badge_next(); }

static bool badge_button(int id)
{
    if (id != FOB_BTN_PWR) return false;
    badge_next();
    return true;
}

static void badge_open(lv_obj_t *scr)
{
    bd.box = th_box(scr, 0, 0, SCR, SCR, 0, 0);
    lv_obj_set_style_bg_opa(bd.box, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, badge_tap, LV_EVENT_CLICKED, NULL);
    badge_build();
}

/* ================= noise: a sound level meter for the studio, the colour says how quiet it is ================= */

#define NZ_LO 20  /* the dial's range, dB */
#define NZ_HI 100
#define NZ_BARS 40 /* the last 20 s, a bar per half second */

static const struct { float below; uint32_t color; const char *word; } nz_bands[] = {
    {30, 0x34C759, "тишина"}, {40, 0x9BE15D, "тихо"}, {55, 0xFFD60A, "разговор"}, {70, 0xFF9F0A, "шумно"}, {999, 0xFF453A, "громко"},
};

static struct {
    lv_obj_t *arc, *num, *unit, *word, *span, *bars;
    th_cell_t cells[NZ_BARS];
    lv_timer_t *timer;
    float slow, peak, lo, hi, hist[NZ_BARS];
    int n, ticks;
} nz;

static int nz_band(float db)
{
    int i = 0;
    while (db >= nz_bands[i].below) i++;
    return i;
}

static void nz_reset(void) { nz.lo = 999, nz.hi = 0, nz.n = 0, nz.slow = 0; }

static void nz_update(lv_timer_t *t)
{
    (void)t;
    if (!mic_on()) return;
    float db = mic_db();
    nz.slow = nz.slow ? nz.slow + (db - nz.slow) * 0.1f : db; /* about a second: the number holds still enough to read */
    nz.peak = fmaxf(nz.peak, db);
    int b = nz_band(nz.slow);
    uint32_t c = nz_bands[b].color;
    lv_arc_set_value(nz.arc, (int32_t)fminf(NZ_HI, fmaxf(NZ_LO, db)));
    lv_obj_set_style_arc_color(nz.arc, lv_color_hex(nz_bands[nz_band(db)].color), LV_PART_INDICATOR);
    lv_label_set_text_fmt(nz.num, "%d", (int)lroundf(nz.slow));
    lv_obj_set_style_text_color(nz.num, lv_color_hex(c), 0);
    lv_label_set_text(nz.word, th_label(nz_bands[b].word));
    lv_obj_set_style_text_color(nz.word, lv_color_hex(c), 0);
    if (++nz.ticks % 5) return;
    /* every half second: a bar of the loudest moment in it, and the session's quietest and loudest */
    nz.lo = fminf(nz.lo, nz.slow), nz.hi = fmaxf(nz.hi, nz.peak);
    memmove(nz.hist, nz.hist + 1, sizeof nz.hist - sizeof nz.hist[0]);
    nz.hist[NZ_BARS - 1] = nz.peak, nz.peak = 0, nz.n++;
    for (int i = 0; i < NZ_BARS; i++) {
        float v = nz.hist[i];
        int h = v > 0 ? 3 + (int)(fminf(1, fmaxf(0, (v - NZ_LO) / (NZ_HI - NZ_LO))) * 44) : 3;
        nz.cells[i].y = (int16_t)(352 - h), nz.cells[i].h = (int16_t)h;
        nz.cells[i].color = v > 0 ? nz_bands[nz_band(v)].color : th_off();
    }
    lv_obj_invalidate(nz.bars);
    char s[48];
    snprintf(s, sizeof s, "мин %d   макс %d", (int)lroundf(nz.lo), (int)lroundf(nz.hi));
    lv_label_set_text(nz.span, th_label(s));
}

static void nz_tap(lv_event_t *e) { (void)e; nz_reset(), memset(nz.hist, 0, sizeof nz.hist), nz.ticks = 4, nz_update(NULL); }

static void nz_close(void)
{
    if (nz.timer) lv_timer_delete(nz.timer), nz.timer = NULL;
}

static void nz_open(lv_obj_t *scr)
{
    nz_reset();
    memset(nz.hist, 0, sizeof nz.hist);
    nz.peak = 0, nz.ticks = 0;
    /* the dial: 20..100 dB over three quarters of a turn, open at the bottom */
    lv_obj_t *a = nz.arc = lv_arc_create(scr);
    lv_obj_set_size(a, 420, 420);
    lv_obj_center(a);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(a, 135);
    lv_arc_set_bg_angles(a, 0, 270);
    lv_arc_set_range(a, NZ_LO, NZ_HI);
    lv_arc_set_value(a, NZ_LO);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(a, 0, LV_PART_KNOB);
    lv_obj_set_style_arc_width(a, 10, 0);
    lv_obj_set_style_arc_color(a, lv_color_hex(th->faint), 0);
    lv_obj_set_style_arc_width(a, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, th->radius > 0, 0);
    lv_obj_set_style_arc_rounded(a, th->radius > 0, LV_PART_INDICATOR);
    nz.num = th_text(scr, th->digits, th->text, mic_on() ? "" : "");
    lv_obj_align(nz.num, LV_ALIGN_CENTER, 0, -50);
    nz.unit = th_text(scr, th->small, th->dim, "");
    lv_label_set_text(nz.unit, "дБ"); /* the unit keeps its case */
    lv_obj_align(nz.unit, LV_ALIGN_CENTER, 0, 14);
    nz.word = th_text(scr, th->body, th->dim, mic_on() ? "" : "нет микрофона");
    lv_obj_align(nz.word, LV_ALIGN_CENTER, 0, 52);
    for (int i = 0; i < NZ_BARS; i++) nz.cells[i] = (th_cell_t){(int16_t)(SCR / 2 - NZ_BARS * 6 / 2 + i * 6), 349, 4, 3, th_off()};
    nz.bars = th_cells(scr, nz.cells, NZ_BARS);
    nz.span = th_text(scr, th->tiny, th_mute(), "");
    lv_obj_align(nz.span, LV_ALIGN_TOP_MID, 0, 364);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE); /* a tap starts the min/max and the bars over */
    lv_obj_add_event_cb(scr, nz_tap, LV_EVENT_SHORT_CLICKED, NULL);
    nz.timer = lv_timer_create(nz_update, 100, NULL);
    nz_update(NULL);
}

/* ================= style: pick a theme ================= */

static void style_apply(void *i) { shell_set_theme((int)(intptr_t)i); }
static void style_pick(lv_event_t *e) { lv_async_call(style_apply, lv_event_get_user_data(e)); } /* after this screen is gone */

/* the themes on offer (some are hidden for now), in order */
static struct { int focus, n, ids[TH_COUNT]; lv_obj_t *rows[TH_COUNT], *labels[TH_COUNT], *cursors[TH_COUNT]; th_cell_t swatch[TH_COUNT * 3]; } st;

static void style_list(void)
{
    st.n = 0;
    for (int i = 0; i < TH_COUNT; i++)
        if (!themes[i].hidden) st.ids[st.n++] = i;
}

static void style_show(void) /* terminal: the focus is the inverted row, [X] the theme in use */
{
    for (int k = 0; k < st.n; k++) {
        int i = st.ids[k];
        bool f = i == st.focus;
        char t[48];
        snprintf(t, sizeof t, "[%s] %s", i == theme_index() ? "X" : " ", themes[i].name);
        lv_label_set_text(st.labels[k], th_label(t));
        lv_obj_set_style_text_color(st.labels[k], lv_color_hex(f ? th->bg : th->dim), 0);
        lv_obj_set_style_bg_opa(st.rows[k], f ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_flag(st.cursors[k], LV_OBJ_FLAG_HIDDEN, !f);
    }
}

static void style_row(lv_event_t *e) /* tap moves the focus; tap the focused row to apply it */
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i == st.focus) lv_async_call(style_apply, (void *)(intptr_t)i);
    else st.focus = i, style_show();
}

static bool style_button(int id)
{
    if (!TH_TERMINAL || id != FOB_BTN_PWR) return false;
    lv_async_call(style_apply, (void *)(intptr_t)st.focus);
    return true;
}

static void style_open_term(lv_obj_t *scr)
{
    th_header(scr, "cyberfob // стиль", 40);
    st.focus = theme_index();
    style_list();
    for (int k = 0; k < st.n; k++) {
        int i = st.ids[k], y = 96 + k * 36;
        lv_obj_t *r = st.rows[k] = th_box(scr, 92, y, 282, 32, 0, th->text);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, style_row, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_left(r, 16, 0);
        lv_obj_set_style_pad_column(r, 6, 0);
        st.labels[k] = th_text(r, th->tiny, th->dim, "");
        st.cursors[k] = th_cursor(r, 10, 14, th->bg);
        /* the theme's own background and accent, framed */
        st.swatch[k * 3] = (th_cell_t){384, (int16_t)(y + 3), 24, 26, th->mute};
        st.swatch[k * 3 + 1] = (th_cell_t){386, (int16_t)(y + 5), 9, 22, themes[i].bg};
        st.swatch[k * 3 + 2] = (th_cell_t){397, (int16_t)(y + 5), 9, 22, themes[i].accent};
    }
    th_cells(scr, st.swatch, st.n * 3);
    th_text_at(scr, th->tiny, th->mute, "меняются обои и меню", -1, 331);
    th_footer(scr, TH_UP " применить   " TH_DOWN " назад", 396);
    style_show();
}

static void style_open(lv_obj_t *scr)
{
    if (TH_TERMINAL) { style_open_term(scr); return; }
    lv_obj_t *title = th_text(scr, th->body, th->text, "Стиль");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 50);
    style_list();
    for (int k = 0; k < st.n; k++) {
        int i = st.ids[k];
        lv_obj_t *b = th_button(scr, themes[i].name, i == theme_index(), style_pick);
        lv_obj_remove_event_cb(b, style_pick);
        lv_obj_add_event_cb(b, style_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_set_width(b, 190);
        lv_obj_align(b, LV_ALIGN_TOP_MID, (k % 2 ? 100 : -100), 108 + (k / 2) * 64);
    }
}

/* ================= games: a list of its own in the menu ================= */

static void games_go(void *id) { shell_open(id); }
static void games_pick(lv_event_t *e) { lv_async_call(games_go, lv_event_get_user_data(e)); } /* after this screen is gone */

static void games_open(lv_obj_t *scr)
{
    th_header(scr, "cyberfob // игры", 46);
    int n = 0;
    for (int i = app_count; i < app_total; i++) n += apps[i].group && !strcmp(apps[i].group, "games");
    (void)n;
    int k = 0;
    for (int i = app_count; i < app_total; i++) {
        if (!apps[i].group || strcmp(apps[i].group, "games")) continue;
        int col = k % 3, row = k / 3;
        lv_obj_t *r = th_box(scr, 27 + col * 140, 116 + row * 58, 132, 52, th->radius, th->panel);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, games_pick, LV_EVENT_CLICKED, (void *)apps[i].id);
        lv_obj_t *l = th_text(r, th->tiny ? th->tiny : th->small, th->text, apps[i].name);
        lv_obj_center(l);
        k++;
    }
}

/* a shake for the toys: the jolt over gravity, with a rest so one shake is one throw */
static bool jolt(float ax, float ay, float az, float dt, float *rest)
{
    float j = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1);
    if ((*rest -= dt) > 0 || j < 0.7f) return false;
    *rest = 1.0f;
    return true;
}

/* ================= endless noughts and crosses: three marks each, the fourth takes the oldest away ================= */
/* Against the chip (you are X and start, it is O) or with a friend, passing it over. The mark that goes next is shown faint.
   No draws: someone wins sooner or later. */

typedef struct { uint8_t b[9]; int8_t q[2][3]; uint8_t n[2]; } xo_t;

static struct {
    xo_t st;
    lv_obj_t *x[9][2], *o[9], *status, *chips[3];
    lv_timer_t *think;
    int turn, won, line, mode, wins[2][2]; /* mode 0: against the chip, 1: with a friend; wins per mode */
    bool endless, draw;
} xo;

static const uint8_t xo_lines[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};

static void xo_place(xo_t *s, int p, int c)
{
    if (!xo.endless) { /* classic: standard 3x3, all 9 cells playable */
        if (c < 0 || c > 8 || s->b[c]) return;
        s->b[c] = (uint8_t)(p + 1);
        if (s->n[p] < 3) s->q[p][s->n[p]] = (int8_t)c;
        s->n[p]++;
        return;
    }
    if (s->b[c]) return;
    if (s->n[p] == 3) { /* the oldest goes */
        s->b[s->q[p][0]] = 0;
        s->q[p][0] = s->q[p][1], s->q[p][1] = s->q[p][2], s->n[p] = 2;
    }
    s->b[c] = (uint8_t)(p + 1), s->q[p][s->n[p]++] = (int8_t)c;
}

static int xo_line(const xo_t *s, int p) /* the winning line, or -1 */
{
    for (int i = 0; i < 8; i++)
        if (s->b[xo_lines[i][0]] == p + 1 && s->b[xo_lines[i][1]] == p + 1 && s->b[xo_lines[i][2]] == p + 1) return i;
    return -1;
}

static int xo_search(const xo_t *s, int p, int depth) /* the best the chip (1) can force, looking depth moves ahead */
{
    int best = p ? -100 : 100;
    for (int c = 0; c < 9; c++) {
        if (s->b[c]) continue;
        xo_t t = *s;
        xo_place(&t, p, c);
        int v = xo_line(&t, p) >= 0 ? (p ? 50 + depth : -50 - depth) : depth ? xo_search(&t, !p, depth - 1) : 0;
        best = p ? (v > best ? v : best) : (v < best ? v : best);
    }
    return best;
}

static int xo_pick(void)
{
    int moves[9], n = 0, best = -1000, pick = -1;
    for (int c = 0; c < 9; c++) if (!xo.st.b[c]) moves[n++] = c;
    for (int i = n - 1; i > 0; i--) { int j = (int)lv_rand(0, (uint32_t)i), t = moves[i]; moves[i] = moves[j], moves[j] = t; }
    for (int i = 0; i < n; i++) {
        xo_t t = xo.st;
        xo_place(&t, 1, moves[i]);
        if (xo_line(&t, 1) >= 0) return moves[i]; /* a win is never missed */
        int v = xo_search(&t, 0, 4);
        if (v > best) best = v, pick = moves[i];
    }
    if (lv_rand(0, 99) < 20) pick = moves[lv_rand(0, (uint32_t)n - 1)]; /* he is a pet, not a computer: sometimes he slips */
    return pick;
}

static bool xo_full(void)
{
    for (int c = 0; c < 9; c++)
        if (!xo.st.b[c]) return false;
    return true;
}

static int xo_marks(void)
{
    int n = 0;
    for (int c = 0; c < 9; c++) n += xo.st.b[c] != 0;
    return n;
}

static void xo_draw(void)
{
    bool ended = xo.won >= 0 || xo.draw;
    for (int c = 0; c < 9; c++) {
        int who = xo.st.b[c];
        /* endless: the oldest mark of whoever moves next fades, it is the one that goes */
        bool going = xo.endless && who && !ended && xo.st.n[who - 1] >= 3 && xo.st.q[who - 1][0] == c && who - 1 == xo.turn;
        bool lit = xo.won >= 0 && xo.line >= 0 && (xo_lines[xo.line][0] == c || xo_lines[xo.line][1] == c || xo_lines[xo.line][2] == c);
        lv_opa_t opa = going ? LV_OPA_30 : ended && !lit ? LV_OPA_40 : LV_OPA_COVER;
        for (int k = 0; k < 2; k++) lv_obj_set_flag(xo.x[c][k], LV_OBJ_FLAG_HIDDEN, who != 1), lv_obj_set_style_opa(xo.x[c][k], opa, 0);
        lv_obj_set_flag(xo.o[c], LV_OBJ_FLAG_HIDDEN, who != 2), lv_obj_set_style_opa(xo.o[c], opa, 0);
    }
    static const char *const win[2][2] = {{"ты выиграл", "чип выиграл"}, {"крестики", "нолики"}};
    static const char *const turn[2][2] = {{"твой ход", "чип думает"}, {"ход крестиков", "ход ноликов"}};
    char s[64];
    if (xo.draw) snprintf(s, sizeof s, "ничья   %d:%d", xo.wins[xo.mode][0], xo.wins[xo.mode][1]);
    else if (xo.won >= 0) snprintf(s, sizeof s, "%s   %d:%d", win[xo.mode][xo.won], xo.wins[xo.mode][0], xo.wins[xo.mode][1]);
    else snprintf(s, sizeof s, "%s   %d:%d", turn[xo.mode][xo.turn], xo.wins[xo.mode][0], xo.wins[xo.mode][1]);
    lv_label_set_text(xo.status, th_label(s));
    shell_state("xo turn=%d won=%d draw=%d marks=%d mode=%d endless=%d", xo.turn, xo.won, xo.draw, xo_marks(), xo.mode, xo.endless);
    for (int i = 0; i < 3; i++) {
        bool on = i == 2 ? xo.endless : i == xo.mode;
        lv_obj_set_style_bg_opa(xo.chips[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(xo.chips[i], on ? 0 : 2, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(xo.chips[i], 0), lv_color_hex(on ? th->bg : th->dim), 0);
    }
}

static void xo_end(int p)
{
    if (p < 0) {
        xo.draw = true, xo.line = -1;
        sound_play(SFX_TICK);
        return;
    }
    xo.won = p, xo.line = xo_line(&xo.st, p), xo.wins[xo.mode][p]++;
    shell_state("xo turn=%d won=%d marks=%d mode=%d endless=%d", xo.turn, xo.won, xo_marks(), xo.mode, xo.endless);
    sound_play(xo.mode || p == 0 ? SFX_WIN : SFX_LOSE);
}

static void xo_chip(lv_timer_t *t)
{
    (void)t;
    xo.think = NULL;
    xo_place(&xo.st, 1, xo_pick());
    sound_play(SFX_TICK);
    if (xo_line(&xo.st, 1) >= 0) xo_end(1);
    else if (xo_full()) xo_end(-1);
    else xo.turn = 0;
    xo_draw();
}

static void xo_new(void)
{
    memset(&xo.st, 0, sizeof xo.st);
    xo.turn = 0, xo.won = -1, xo.line = -1, xo.draw = false;
    xo_draw();
}

static void xo_tap(lv_event_t *e)
{
    (void)e;
    if (xo.won >= 0 || xo.draw) { xo_new(); return; }
    if (xo.turn && !xo.mode) return; /* the chip's move */
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int cx = (p.x - (SCR / 2 - 144)) / 96, cy = (p.y - (SCR / 2 - 144)) / 96;
    if (p.x < SCR / 2 - 144 || p.y < SCR / 2 - 144 || cx > 2 || cy > 2) return;
    int c = cy * 3 + cx;
    if (xo.st.b[c]) return;
    int me = xo.mode ? xo.turn : 0;
    xo_place(&xo.st, me, c);
    sound_play(SFX_TICK);
    if (xo_line(&xo.st, me) >= 0) xo_end(me);
    else if (xo_full()) xo_end(-1);
    else if (xo.mode) xo.turn = !xo.turn; /* hand it over */
    else xo.turn = 1, xo.think = lv_timer_create(xo_chip, 550, NULL), lv_timer_set_repeat_count(xo.think, 1);
    xo_draw();
}

static void xo_close(void)
{
    if (xo.think) lv_timer_delete(xo.think), xo.think = NULL;
}

static void xo_mode(lv_event_t *e)
{
    xo_close();
    xo.mode = (int)(intptr_t)lv_event_get_user_data(e);
    xo_new();
}

static void xo_variant(lv_event_t *e)
{
    (void)e;
    xo_close();
    xo.endless = !xo.endless;
    sound_play(SFX_TICK);
    xo_new();
}

static void xo_open(lv_obj_t *scr)
{
    int x0 = SCR / 2 - 144, y0 = SCR / 2 - 144;
    uint32_t o_ink = TH_TERMINAL ? th->dim : th->accent;
    for (int i = 1; i < 3; i++) { /* the grid */
        th_box(scr, x0 + i * 96 - 2, y0 + 10, 4, 288 - 20, 2, th->faint);
        th_box(scr, x0 + 10, y0 + i * 96 - 2, 288 - 20, 4, 2, th->faint);
    }
    static lv_point_precise_t diag[2][2] = {{{0, 0}, {48, 48}}, {{48, 0}, {0, 48}}};
    for (int c = 0; c < 9; c++) {
        int cx = x0 + c % 3 * 96 + 48, cy = y0 + c / 3 * 96 + 48;
        for (int k = 0; k < 2; k++) {
            lv_obj_t *l = xo.x[c][k] = lv_line_create(scr);
            lv_line_set_points(l, diag[k], 2);
            lv_obj_set_style_line_width(l, 8, 0);
            lv_obj_set_style_line_rounded(l, th->radius > 0, 0);
            lv_obj_set_style_line_color(l, lv_color_hex(th->text), 0);
            lv_obj_set_pos(l, cx - 24, cy - 24);
        }
        lv_obj_t *o = xo.o[c] = th_box(scr, cx - 28, cy - 28, 56, 56, th->radius ? LV_RADIUS_CIRCLE : 0, th->bg);
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(o, 8, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(o_ink), 0);
    }
    xo.status = th_text_at(scr, th->small, th->dim, "", -1, 44);
    /* who you play with, and whether the fourth mark pushes the oldest out: two rows, the circle is narrow here */
    static const char *const names[3] = {"с чипом", "с другом", "3 метки"};
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 372);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *c = xo.chips[i] = lv_obj_create(i < 2 ? row : scr);
        lv_obj_remove_style_all(c);
        lv_obj_set_size(c, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(c, 12, 0);
        lv_obj_set_style_pad_ver(c, 5, 0);
        lv_obj_set_style_radius(c, th->radius, 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(TH_TERMINAL ? th->text : th->accent), 0);
        lv_obj_set_style_border_color(c, lv_color_hex(th->faint), 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, i == 2 ? xo_variant : xo_mode, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        th_text(c, th->tiny_bold, th->dim, names[i]);
        if (i == 2) lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 406);
    }
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, xo_tap, LV_EVENT_CLICKED, NULL);
    xo.endless = false;
    xo_new();
}

/* ================= the magic 8 ball: shake it or tap, a triangle floats up with the answer ================= */

static const char *const eight_says[] = {
    "Бесспорно", "Предрешено", "Никаких сомнений", "Определённо да", "Можешь быть уверен в этом",
    "Мне кажется, да", "Вероятнее всего", "Хорошие перспективы", "Знаки говорят, да", "Да",
    "Пока не ясно, попробуй снова", "Спроси позже", "Лучше не рассказывать", "Сейчас нельзя предсказать", "Сконцентрируйся и спроси опять",
    "Даже не думай", "Мой ответ: нет", "По моим данным, нет", "Перспективы не очень хорошие", "Весьма сомнительно",
};

static struct {
    lv_obj_t *ball, *eight, *tri, *says;
    lv_draw_buf_t *tri_buf;
    float rest;
    bool asking;
} e8;

static void e8_shake_exec(void *o, int32_t v) /* the ball rocks, less and less */
{
    lv_obj_set_style_translate_x(o, (int32_t)(sinf(v * 0.05f) * (1000 - v) / 60), 0);
}

static void e8_float_exec(void *o, int32_t v) /* up out of the dark liquid */
{
    lv_obj_set_style_opa(o, (lv_opa_t)(v * 255 / 1000), 0);
    lv_obj_set_style_translate_y(o, (1000 - v) / 50, 0);
}

static void e8_shown(lv_anim_t *a) { (void)a; e8.asking = false; }

static void e8_reveal(lv_anim_t *a)
{
    (void)a;
    lv_obj_add_flag(e8.eight, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(e8.says, th_label(eight_says[lv_rand(0, sizeof eight_says / sizeof eight_says[0] - 1)]));
    lv_obj_remove_flag(e8.tri, LV_OBJ_FLAG_HIDDEN);
    lv_anim_t b;
    lv_anim_init(&b);
    lv_anim_set_var(&b, e8.tri);
    lv_anim_set_exec_cb(&b, e8_float_exec);
    lv_anim_set_values(&b, 0, 1000);
    lv_anim_set_duration(&b, 1400);
    lv_anim_set_path_cb(&b, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&b, e8_shown);
    lv_anim_start(&b);
}

static void e8_ask(void)
{
    if (e8.asking) return;
    e8.asking = true;
    lv_obj_add_flag(e8.tri, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(e8.eight, LV_OBJ_FLAG_HIDDEN);
    sound_play(SFX_POP);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, e8.eight); /* only the white disc rocks: moving the whole window redraws all of it */
    lv_anim_set_exec_cb(&a, e8_shake_exec);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 700);
    lv_anim_set_completed_cb(&a, e8_reveal);
    lv_anim_start(&a);
}

static void e8_tap(lv_event_t *e) { (void)e; e8_ask(); }
static bool e8_button(int id) { if (id != FOB_BTN_PWR) return false; e8_ask(); return true; }
static void e8_imu(float ax, float ay, float az, float dt) { if (jolt(ax, ay, az, dt, &e8.rest)) e8_ask(); }

static void e8_close(void)
{
    lv_anim_delete(e8.eight, e8_shake_exec);
    lv_anim_delete(e8.tri, e8_float_exec);
    e8.asking = false;
}

static float edge(float px, float py, float x1, float y1, float x2, float y2) /* signed distance, inside positive */
{
    return ((x2 - x1) * (py - y1) - (y2 - y1) * (px - x1)) / hypotf(x2 - x1, y2 - y1);
}

static void e8_open(lv_obj_t *scr)
{
    e8.rest = 0.5f, e8.asking = false;
    /* the window of the ball: a dark disc; the triangle of the die inside, point down, drawn once */
    lv_obj_t *b = e8.ball = th_box(scr, SCR / 2 - 190, SCR / 2 - 190, 380, 380, LV_RADIUS_CIRCLE, 0x0A0A1E);
    lv_obj_set_style_border_width(b, 3, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x1E1E3C), 0);
    lv_obj_t *disc = e8.eight = th_box(b, 190 - 80, 190 - 80, 160, 160, LV_RADIUS_CIRCLE, 0xF2F2F2);
    lv_obj_t *n8 = th_text(disc, th->digits, 0x0A0A1E, "8");
    lv_obj_center(n8);
    const int tw = 300, tht = 250;
    if (!e8.tri_buf) {
        e8.tri_buf = lv_draw_buf_create(tw, tht, LV_COLOR_FORMAT_ARGB8888, 0);
        uint32_t *px = (uint32_t *)e8.tri_buf->data;
        for (int y = 0; y < tht; y++)
            for (int x = 0; x < tw; x++) { /* inside all three edges, antialiased by the nearest one */
                float d = fminf(edge(x + 0.5f, y + 0.5f, 2, 2, tw - 2, 2), fminf(edge(x + 0.5f, y + 0.5f, tw - 2, 2, tw / 2.0f, tht - 2),
                                                                             edge(x + 0.5f, y + 0.5f, tw / 2.0f, tht - 2, 2, 2)));
                float a = d > 1 ? 1 : d < 0 ? 0 : d;
                px[(size_t)y * (e8.tri_buf->header.stride / 4) + x] = (uint32_t)(a * 255) << 24 | 0x2B3BBF;
            }
    }
    e8.tri = lv_image_create(b);
    lv_image_set_src(e8.tri, e8.tri_buf);
    lv_obj_align(e8.tri, LV_ALIGN_CENTER, 0, 12);
    e8.says = th_text(e8.tri, th->small, 0xFFFFFF, "");
    lv_obj_set_width(e8.says, 190);
    lv_label_set_long_mode(e8.says, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(e8.says, 2, 0);
    lv_obj_align(e8.says, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_add_flag(e8.tri, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scr, e8_tap, LV_EVENT_CLICKED, NULL);
}

/* ================= the list: the first one sits in the middle of the honeycomb ================= */

const app_t apps[] = {
    /* top: daily tools */
    {.id = "settings", .name = "Система", .icon = ICON_GEAR, .color = 0x8E8E93, .open = tool_settings_open, .close = tool_settings_close},
    {.id = "calc", .name = "Калькулятор", .icon = ICON_CALC, .color = 0x30D158, .open = tool_calc_open, .close = tool_calc_close},
    {.id = "torch", .name = "Фонарик", .icon = ICON_TORCH, .color = 0xFFD600, .open = torch_open, .awake = true},
    {.id = "timer", .name = "Время", .icon = ICON_TIMER, .color = 0xFF9230, .open = clock_open, .close = clock_close, .button = clock_button, .awake = true},
    {.id = "pass", .name = "Пароли", .icon = ICON_KEY, .color = 0xFF453A, .open = tool_pass_open, .close = tool_pass_close, .awake = true},
    {.id = "noise", .name = "Шумомер", .icon = ICON_NOISE, .color = 0x34C759, .open = nz_open, .close = nz_close, .awake = true},
    {.id = "display", .name = "Экран и звук", .icon = ICON_WHEEL, .color = 0xFF9F0A, .open = tool_display_open, .close = tool_display_close},
    {.id = "weather", .name = "Погода", .icon = ICON_COMPASS, .color = 0x0A84FF, .open = tool_weather_open, .close = tool_weather_close},
    {.id = "remote", .name = "Пульт", .icon = ICON_REMOTE, .color = 0x5E5CE6, .open = phone_remote_open, .close = phone_remote_close,
     .button = phone_remote_button, .button_up = phone_remote_button_up, .imu = phone_remote_imu, .gyro = phone_remote_gyro, .awake = true},
    {.id = "camera", .name = "Камера", .icon = ICON_CAMERA, .color = 0x30D158, .open = phone_camera_open, .close = phone_camera_close,
     .button = phone_camera_button, .awake = true},
    {.id = "music", .name = "Музыка", .icon = ICON_MUSIC, .color = 0xFF375F, .open = phone_music_open, .close = phone_music_close,
     .button = phone_music_button, .vertical = true},
    {.id = "find", .name = "Найти iPhone", .icon = ICON_FIND, .color = 0xFF375F, .open = tool_find_open, .close = tool_find_close, .awake = true},
    {.id = "qr", .name = "Quick QR", .icon = ICON_QR, .color = 0x48484A, .open = qr_open, .close = qr_close, .awake = true},
    {.id = "games", .name = "Игры", .icon = ICON_GAME, .color = 0xDB34F2, .open = games_open},
    /* hidden from the menu but openable (from settings / deep links) */
    {.id = "notify", .name = "Уведомления", .icon = ICON_BELL, .color = 0xFF375F, .open = phone_notify_open, .close = phone_notify_close,
     .button = phone_notify_button, .vertical = true},
    {.id = "bt", .name = "Bluetooth", .icon = ICON_BT, .color = 0x0A84FF, .open = phone_bt_open, .close = phone_bt_close},
    /* the games, listed by "games" and not in the menu */
    {.id = "g2048", .name = "2048", .icon = ICON_2048, .color = 0xFF9F0A, .open = g_2048_open, .close = g_2048_close, .awake = true, .group = "games"},
    {.id = "mines", .name = "Сапёр", .icon = ICON_MINES, .color = 0xFF453A, .open = g_mines_open, .close = g_mines_close, .awake = true, .group = "games"},
    {.id = "block", .name = "Блоки", .icon = ICON_BLOCKS, .color = 0x0A84FF, .open = g_block_open, .close = g_block_close, .awake = true, .group = "games"},
    {.id = "snake", .name = "Змейка", .icon = ICON_SNAKE, .color = 0x34C759, .open = g_snake_open, .close = g_snake_close, .awake = true, .group = "games"},
    {.id = "simon", .name = "Саймон", .icon = ICON_SIMON, .color = 0xDB34F2, .open = g_simon_open, .close = g_simon_close, .awake = true, .group = "games"},
    {.id = "flappy", .name = "Орбита", .icon = ICON_FLAPPY, .color = 0x30D158, .open = g_flappy_open, .close = g_flappy_close, .awake = true, .group = "games"},
    {.id = "pong", .name = "Пинг-понг", .icon = ICON_PONG, .color = 0x0A84FF, .open = g_pong_open, .close = g_pong_close, .awake = true, .group = "games"},
    {.id = "xo", .name = "Крестики-нолики", .icon = ICON_XO, .color = 0x3CD3FE, .open = xo_open, .close = xo_close, .awake = true, .group = "games"},
    {.id = "c4", .name = "Четыре в ряд", .icon = ICON_C4, .color = 0xFF453A, .open = g_c4_open, .close = g_c4_close, .awake = true, .group = "games"},
    {.id = "duel", .name = "Дуэль", .icon = ICON_DUEL, .color = 0xFFD600, .open = g_duel_open, .close = g_duel_close, .awake = true, .group = "games"},
    {.id = "decide", .name = "Выбор", .icon = ICON_DECIDE, .color = 0xFF9F0A, .open = g_decide_open, .close = g_decide_close, .awake = true, .group = "games"},
    {.id = "eight", .name = "Шар-восьмёрка", .icon = ICON_EIGHT, .color = 0x5E5CE6, .open = e8_open, .close = e8_close, .imu = e8_imu, .button = e8_button, .awake = true, .group = "games"},
};
const int app_total = sizeof apps / sizeof apps[0];
const int app_count = 14; /* the games and hidden apps above are not in the menu */

void apps_init(void)
{
    lv_timer_create(timer_watch, 250, NULL);
    tools_init();
}
