/* The weather in Kyiv, how old it is, and the page that lets the iPhone give the watch a Wi-Fi network.
   The host does the network part: it tells us where it is (weather_net) and we tell it what to do (NET_DO_*). */
#include "clock.h"
#include "extra.h"
#include "game.h"
#include "power.h"
#include "shell.h"
#include "sound.h"
#include "sun.h"
#include "theme.h"
#include "watch.h"
#include <stdio.h>
#include <string.h>

#define SCR 466
#define OLD_MIN 360 /* older than this is not the weather any more */
#define SETUP_S 600 /* the screen stays on while the password is typed */

static struct {
    int temp, code, hum, wind;
    int ht[4], hc[4], hn;
    bool has;
    int64_t at; /* local seconds, 0: nobody knows */
} wt; /* empty until real data comes */

static struct {
    lv_obj_t *scr, *page, *key;
    lv_timer_t *timer;
    bool setup;
    int net;
    char name[33], qr[96];
    void (*cb)(int what);
} wx;

/* ---------- what the codes mean (WMO 4677, the ones Open-Meteo sends) ---------- */
enum { SKY_CLEAR, SKY_PARTLY, SKY_CLOUDY, SKY_FOG, SKY_RAIN, SKY_SNOW, SKY_STORM };

static int sky_of(int code)
{
    if (code <= 1) return SKY_CLEAR;
    if (code == 2) return SKY_PARTLY;
    if (code == 3) return SKY_CLOUDY;
    if (code <= 48) return SKY_FOG;
    if (code <= 67) return SKY_RAIN;
    if (code <= 77) return SKY_SNOW;
    if (code <= 82) return SKY_RAIN;
    if (code <= 86) return SKY_SNOW;
    return SKY_STORM;
}

static const char *sky_name(int code)
{
    static const char *const names[] = {"Clear", "Some clouds", "Cloudy", "Fog", "Rain", "Snow", "Storm"};
    if (code >= 51 && code <= 57) return "Light rain";
    if (code >= 80 && code <= 82) return "Showers";
    return names[sky_of(code)];
}

static bool night(int hours) /* in Kyiv, that many hours from now */
{
    int64_t t = shell_local_time() + hours * 3600;
    return sun_height(t - kyiv_offset_min(t) * 60) < 0;
}

/* size 64 is the drawing's own; code -1: a grey one, nothing is known */
void weather_icon(lv_layer_t *l, int x, int y, int size, int code, bool dark)
{
    int sky = code < 0 ? SKY_PARTLY : sky_of(code), up = sky >= SKY_FOG ? 7 : 0;
    uint32_t cloud = game_mix(th->text, th->panel, code < 0 ? 42 : 92), back = game_mix(th->text, th->panel, 50);
    uint32_t sun = code < 0 ? game_mix(th->accent, th->panel, 62) : dark ? 0xD8DCEB : 0xFFC83D;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
#define AT(v) ((v) * size / 64)
#define BOX(ink, x1, y1, x2, y2) (d.bg_color = lv_color_hex(ink), lv_draw_rect(l, &d, &(lv_area_t){x + AT(x1), y + AT(y1), x + AT(x2), y + AT(y2)}))
#define DISC(ink, cx, cy, r) BOX(ink, (cx) - (r), (cy) - (r), (cx) + (r), (cy) + (r))
    if (sky == SKY_CLEAR) {
        DISC(sun, 32, 32, 18);
        if (dark) DISC(0xB4BAD0, 26, 27, 4), DISC(0xB4BAD0, 38, 36, 5), DISC(0xB4BAD0, 29, 41, 3);
        return;
    }
    if (sky == SKY_PARTLY) DISC(sun, 42, 20, 14);
    else DISC(back, 43, 24 - up, 11);
    DISC(cloud, 18, 38 - up, 11), DISC(cloud, 33, 31 - up, 15), DISC(cloud, 47, 38 - up, 11);
    BOX(cloud, 18, 34 - up, 47, 49 - up);
    if (sky == SKY_FOG) BOX(back, 10, 47, 54, 50), BOX(back, 16, 54, 48, 57);
    if (sky == SKY_RAIN) for (int i = 0; i < 3; i++) BOX(0x5AB8F5, 20 + i * 11, 47, 23 + i * 11, 57);
    if (sky == SKY_SNOW) for (int i = 0; i < 3; i++) DISC(0xBFE6FF, 21 + i * 11, i % 2 ? 56 : 50, 2);
    if (sky == SKY_STORM) {
        lv_draw_triangle_dsc_t t;
        lv_draw_triangle_dsc_init(&t);
        t.color = lv_color_hex(0xFFC83D);
        static const int8_t p[2][3][2] = {{{36, 40}, {24, 53}, {35, 53}}, {{30, 49}, {41, 49}, {28, 63}}};
        for (int i = 0; i < 2; i++) {
            for (int k = 0; k < 3; k++) t.p[k].x = x + AT(p[i][k][0]), t.p[k].y = y + AT(p[i][k][1]);
            lv_draw_triangle(l, &t);
        }
    }
#undef DISC
#undef BOX
#undef AT
}

/* ---------- the data ---------- */
static int age_min(void) { return wt.has && wt.at ? (int)((shell_local_time() - wt.at) / 60) : -1; }
static bool fresh(void) { int a = age_min(); return wt.at && a > -90 && a < OLD_MIN; } /* -60: the clocks went back */

int weather_age_min(void) { int a = age_min(); return !wt.has || !wt.at ? -1 : a < 0 ? 0 : a; }
int64_t weather_at(void) { return wt.at; }

static void build(void);

void tool_weather_set(int temp_c, int code, int hum, int wind_ms, const int *next_temp, const int *next_code, int n)
{
    wt.temp = temp_c, wt.code = code, wt.hum = hum, wt.wind = wind_ms, wt.has = true, wt.at = shell_local_time();
    wt.hn = n > 4 ? 4 : n;
    for (int i = 0; i < wt.hn; i++) wt.ht[i] = next_temp ? next_temp[i] : 0, wt.hc[i] = next_code ? next_code[i] : 0;
    watch_refresh();
    if (wx.scr && !wx.setup) build();
}

void weather_set_at(int64_t local) { wt.at = local; watch_refresh(); } /* saved data: it is from then, not from now */

bool tool_weather_now(int *temp, const char **sky)
{
    *temp = wt.temp, *sky = sky_name(wt.code);
    return wt.has && fresh();
}

int weather_code(bool *dark) { *dark = night(0); return wt.has && fresh() ? wt.code : -1; }

/* ---------- the pages ---------- */
void weather_on_net(void (*cb)(int what)) { wx.cb = cb; }
static void ask(int what) { if (wx.cb) wx.cb(what); }

static void icon_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    weather_icon(lv_event_get_layer(e), a.x1, a.y1, lv_area_get_width(&a), v >> 1, v & 1);
}

static lv_obj_t *icon(lv_obj_t *p, int size, int code, bool dark)
{
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, size, size);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, icon_cb, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)(code * 2 + dark));
    return o;
}

static void key_text(char *t, size_t n)
{
    int a = weather_age_min();
    if (wx.net == NET_LOADING) snprintf(t, n, "Loading...");
    else if (wx.net == NET_FAILED) snprintf(t, n, LV_SYMBOL_REFRESH " Try again");
    else if (wx.net == NET_NONE) snprintf(t, n, "Set up Wi-Fi");
    else if (a < 0) snprintf(t, n, LV_SYMBOL_REFRESH " Load");
    else if (a < 1) snprintf(t, n, LV_SYMBOL_REFRESH " Just now");
    else if (a < 60) snprintf(t, n, LV_SYMBOL_REFRESH " %d min ago", a);
    else snprintf(t, n, LV_SYMBOL_REFRESH " %d h ago", a / 60);
}

static void state(void)
{
    static const char *const names[] = {"none", "saved", "loading", "failed", "qr", "phone", "joining", "wrong"};
    shell_state("weather has=%d temp=%d hours=%d age=%d net=%s setup=%d", wt.has, wt.temp, wt.hn, weather_age_min(), names[wx.net], wx.setup);
}

static void setup_cb(lv_event_t *e)
{
    (void)e;
    sound_play(SFX_TAP);
    wx.setup = true;
    power_hold(SETUP_S);
    build();
    ask(NET_DO_SETUP);
}

static void key_cb(lv_event_t *e)
{
    if (wx.net == NET_NONE) { setup_cb(e); return; }
    if (wx.net == NET_LOADING) return;
    sound_play(SFX_TAP);
    ask(NET_DO_LOAD);
}

static void words(lv_obj_t *p, const char *text, int y)
{
    lv_obj_t *l = th_text(p, th->small, th->text, text);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(l, 4, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
}

static void setup_page(lv_obj_t *p)
{
    char t[80];
    bool code = wx.qr[0] && (wx.net == NET_QR || wx.net == NET_WRONG);
    if (code) {
        lv_obj_t *q = lv_qrcode_create(p);
        lv_qrcode_set_size(q, 208);
        lv_qrcode_set_dark_color(q, lv_color_black());
        lv_qrcode_set_light_color(q, lv_color_white());
        lv_qrcode_set_quiet_zone(q, true);
        lv_qrcode_update(q, wx.qr, (uint32_t)strlen(wx.qr));
        lv_obj_align(q, LV_ALIGN_TOP_MID, 0, 88);
        th_title(p, wx.net == NET_WRONG ? "Wrong password?" : "Wi-Fi");
        words(p, "Scan with the\niPhone camera", 312);
    } else if (wx.net == NET_PHONE) {
        th_title(p, "Wi-Fi");
        words(p, "The iPhone is here.\nChoose your Wi-Fi\non its screen.\n\nNo page? Open\n192.168.4.1", 130);
    } else {
        th_title(p, "Wi-Fi");
        if (wx.net == NET_JOINING) snprintf(t, sizeof t, "Connecting to\n%.20s", wx.name);
        else if (wx.net == NET_FAILED) snprintf(t, sizeof t, "Wi-Fi did not start.\nTry again later");
        else snprintf(t, sizeof t, "Getting ready...");
        words(p, t, 200);
    }
}

static void main_page(lv_obj_t *p)
{
    char b[64];
    th_title(p, "Kyiv");
    if (!wt.has) {
        lv_obj_align(icon(p, 128, -1, false), LV_ALIGN_TOP_MID, 0, 90);
        words(p, "No weather yet", 236);
        if (!wx.cb) words(p, "Open the web panel\nto load it", 276);
    } else {
        lv_obj_t *t = th_text(p, th->digits, th->text, "");
        lv_label_set_text_fmt(t, "%d°", wt.temp);
        lv_obj_update_layout(t);
        int w = lv_obj_get_width(t), left = SCR / 2 - (w + 112) / 2;
        lv_obj_set_pos(icon(p, 96, wt.code, night(0)), left, 70);
        lv_obj_set_pos(t, left + 112, 118 - lv_obj_get_height(t) / 2);
        lv_obj_align(th_text(p, th->body, th->accent, sky_name(wt.code)), LV_ALIGN_TOP_MID, 0, 170);
        snprintf(b, sizeof b, "Wind %d m/s   Humidity %d%%", wt.wind, wt.hum);
        lv_obj_align(th_text(p, th->tiny ? th->tiny : th->small, th->dim, b), LV_ALIGN_TOP_MID, 0, 208);
        static const int8_t later[4] = {1, 3, 6, 12};
        for (int i = 0; i < wt.hn; i++) {
            lv_obj_t *c = th_box(p, 66 + i * 85, 244, 79, 118, 18, th->panel);
            snprintf(b, sizeof b, "+%dh", later[i]);
            lv_obj_align(th_text(c, th->tiny ? th->tiny : th->small, th->dim, b), LV_ALIGN_TOP_MID, 0, 8);
            lv_obj_align(icon(c, 44, wt.hc[i], night(later[i])), LV_ALIGN_TOP_MID, 0, 33);
            snprintf(b, sizeof b, "%d°", wt.ht[i]);
            lv_obj_align(th_text(c, th->small, th->text, b), LV_ALIGN_TOP_MID, 0, 84);
        }
    }
    if (!wx.cb) return;
    key_text(b, sizeof b);
    bool both = wx.net == NET_FAILED; /* the network may be another one now */
    wx.key = th_key(p, both ? 92 : SCR / 2 - 115, 374, both ? 170 : 230, 50, th->small, b, th->panel, th->text, key_cb, NULL);
    if (both) th_key(p, 270, 374, 104, 50, th->small, "Wi-Fi", th->panel, th->text, setup_cb, NULL);
}

static void build(void) /* the old page goes a moment later: this may run in an event of one of its keys */
{
    if (wx.page) lv_obj_add_flag(wx.page, LV_OBJ_FLAG_HIDDEN), lv_obj_delete_async(wx.page);
    lv_obj_t *p = wx.page = lv_obj_create(wx.scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, SCR, SCR);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_CLICKABLE), lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    wx.key = NULL;
    wx.setup ? setup_page(p) : main_page(p);
    state();
}

static void tick(lv_timer_t *t) /* the age goes on */
{
    (void)t;
    char b[40];
    if (wx.setup || !wx.key || wx.net != NET_SAVED) return;
    key_text(b, sizeof b);
    lv_label_set_text(lv_obj_get_child(wx.key, 0), th_label(b));
    state();
}

static void end_setup(void)
{
    if (!wx.setup) return;
    wx.setup = false;
    power_hold(0);
}

void weather_net(int net, const char *text) /* NET_QR: what the code says; NET_JOINING: the network's name */
{
    if (net == NET_QR && text) snprintf(wx.qr, sizeof wx.qr, "%s", text);
    if (net == NET_JOINING && text) snprintf(wx.name, sizeof wx.name, "%s", text);
    wx.net = net;
    if (net == NET_LOADING || net == NET_SAVED || net == NET_NONE) wx.qr[0] = 0;
    if (!wx.scr) return;
    if (net == NET_LOADING || net == NET_SAVED) end_setup();
    build();
}

void tool_weather_open(lv_obj_t *scr)
{
    wx.scr = scr, wx.page = NULL, wx.setup = false;
    build();
    wx.timer = lv_timer_create(tick, 10000, NULL);
    int a = weather_age_min();
    if (wx.net >= NET_SAVED && wx.net != NET_LOADING && (a < 0 || a >= 15)) ask(NET_DO_LOAD);
}

bool weather_back(void) /* out of the Wi-Fi page first */
{
    if (!wx.setup) return false;
    end_setup();
    ask(NET_DO_STOP);
    build();
    return true;
}

void tool_weather_close(void)
{
    lv_timer_delete(wx.timer);
    if (wx.setup) end_setup(), ask(NET_DO_STOP);
    wx.scr = wx.page = wx.key = NULL;
}
