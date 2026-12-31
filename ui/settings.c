/* Settings: a list and its pages. "Display" in the menu is one of the pages. */
#include "extra.h"
#include "phone.h"
#include "power.h"
#include "shell.h"
#include "sound.h"
#include "theme.h"
#include "watch.h"
#include <stdio.h>

#define SCR 466

enum { PAGE_LIST, PAGE_FACE, PAGE_THEME, PAGE_DISPLAY, PAGE_SLEEP, PAGE_MESSAGES, PAGE_BT, PAGES };
static const char *const page_name[PAGES] = {"Settings", "Face", "Theme", "Light & sound", "Screen off", "Messages", "Bluetooth"};
static struct { lv_obj_t *scr; int page, bright; void (*bright_cb)(int); } st = {.bright = 80};

void tools_on_brightness(void (*cb)(int pct)) { st.bright_cb = cb; }
void tool_settings_brightness(int pct) { st.bright = LV_CLAMP(10, pct, 100); }

/* ---------- light and sound ---------- */

static struct { lv_obj_t *silent; } ds;

static void light_text(char *out, size_t n, int v) { snprintf(out, n, "Light: %d%%", v); }
static void sound_text(char *out, size_t n, int v)
{
    if (v) snprintf(out, n, "Sound: %d%%", v);
    else snprintf(out, n, "Sound: off");
}

static void ds_state(void) { shell_state("display light=%d sound=%d silent=%d", st.bright, (int)(sound_level() * 100 + 0.5f), sound_muted()); }

static void light_to(int v, bool done)
{
    st.bright = v;
    if (st.bright_cb) st.bright_cb(v);
    if (done) tools_save();
    ds_state();
}

static void sound_to(int v, bool done)
{
    sound_set_volume(v / 100.0f);
    sound_mute(!v);
    th_chip_set(ds.silent, !v);
    if (done) sound_play(SFX_OK), tools_save(); /* hear it */
    ds_state();
}

static void silent_tap(lv_event_t *e)
{
    (void)e;
    if (sound_level() < 0.01f) return; /* the slider is at zero already */
    sound_mute(!sound_muted());
    th_chip_set(ds.silent, sound_muted());
    sound_play(SFX_TAP);
    tools_save();
    ds_state();
}

void tool_display_open(lv_obj_t *scr)
{
    th_title(scr, page_name[PAGE_DISPLAY]);
    th_slider(scr, 82, 10, 100, 5, st.bright, light_text, light_to);
    th_slider(scr, 178, 0, 100, 5, (int)(sound_level() * 100 + 0.5f), sound_text, sound_to);
    ds.silent = th_chip(scr, 93, 278, 280, 60, "Silent mode", sound_muted() || sound_level() < 0.01f, silent_tap, NULL);
    lv_obj_align(th_text(scr, th->small, th->dim, "Alarms still ring"), LV_ALIGN_TOP_MID, 0, 352);
    ds_state();
}

void tool_display_close(void) { ds.silent = NULL; }

/* ---------- faces and themes: real pictures of them, side by side ---------- */

#define PIC 233
#define GAP 18
#define PICKS 12 /* as many faces or themes at most */
static struct {
    lv_obj_t *strip, *item[PICKS], *name, *use;
    lv_draw_buf_t *pic[PICKS];
    lv_timer_t *draw;
    int kind[PICKS], n, at, now; /* kind: the theme or the face of each */
} pk;

static const char *pick_name(int i) { return st.page == PAGE_THEME ? themes[pk.kind[i]].name : watch_face_name(pk.kind[i]); }

static void pick_paint(void)
{
    lv_label_set_text(pk.name, th_label(pick_name(pk.at)));
    bool now = pk.at == pk.now;
    lv_label_set_text(lv_obj_get_child(pk.use, 0), th_label(now ? "In use" : "Use"));
    th_fill(pk.use, now ? th->panel : th->accent, now ? th->dim : th_on_accent());
    shell_state("pick page=%d at=%d now=%d", st.page, pk.kind[pk.at], pk.kind[pk.now]);
}

static void pick_draw(lv_timer_t *t) /* one a tick, the one in the middle first */
{
    int next = -1;
    for (int i = 0; i < pk.n; i++)
        if (!pk.pic[i] && (next < 0 || LV_ABS(i - pk.at) < LV_ABS(next - pk.at))) next = i;
    if (next < 0) { lv_timer_delete(t), pk.draw = NULL; return; }
    if (lv_obj_is_scrolling(pk.strip)) return;
    lv_draw_buf_t *b = pk.pic[next] = lv_draw_buf_create(PIC, PIC, LV_COLOR_FORMAT_RGB565, 0);
    if (!b) { lv_timer_delete(t), pk.draw = NULL; return; } /* no memory: the names still work */
    bool theme = st.page == PAGE_THEME;
    watch_picture(theme ? watch_face() : pk.kind[next], theme ? pk.kind[next] : theme_index(), b);
    lv_image_set_src(pk.item[next], b);
}

static void pick_scroll(lv_event_t *e)
{
    (void)e;
    int at = (lv_obj_get_scroll_x(pk.strip) + (PIC + GAP) / 2) / (PIC + GAP);
    at = LV_CLAMP(0, at, pk.n - 1);
    if (at == pk.at) return;
    pk.at = at;
    sound_play(SFX_TICK);
    pick_paint();
}

static void page_open(int page);

static void pick_use(lv_event_t *e)
{
    (void)e;
    if (pk.at == pk.now) return;
    int k = pk.kind[pk.at];
    sound_play(SFX_OK);
    if (st.page == PAGE_FACE) {
        shell_set_face(k);
        pk.now = pk.at;
        pick_paint();
    } else {
        shell_set_theme(k); /* closes this app: open it again in the new look */
        shell_open("settings");
        page_open(PAGE_THEME);
    }
    tools_save();
}

static void pick_tap(lv_event_t *e) /* a tap on a side one brings it here; on the middle one, uses it */
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i == pk.at) pick_use(NULL);
    else lv_obj_scroll_to_x(pk.strip, i * (PIC + GAP), LV_ANIM_ON);
}

static void pick_open(lv_obj_t *scr)
{
    bool theme = st.page == PAGE_THEME;
    pk.n = pk.now = 0;
    for (int i = 0; i < (theme ? TH_COUNT : watch_faces()); i++) {
        if (theme && themes[i].hidden) continue;
        if (i == (theme ? theme_index() : watch_face())) pk.now = pk.n;
        if (pk.n < PICKS) pk.kind[pk.n++] = i;
    }
    pk.at = pk.now;
    lv_obj_set_style_bg_image_src(scr, NULL, 0); /* the pictures have plain corners */
    pk.name = th_text(scr, th->body, th->text, "");
    lv_obj_align(pk.name, LV_ALIGN_TOP_MID, 0, 44);
    pk.strip = lv_obj_create(scr);
    lv_obj_remove_style_all(pk.strip);
    lv_obj_set_size(pk.strip, SCR, PIC);
    lv_obj_set_pos(pk.strip, 0, 92);
    lv_obj_set_style_pad_hor(pk.strip, (SCR - PIC) / 2, 0);
    lv_obj_set_style_pad_column(pk.strip, GAP, 0);
    lv_obj_set_flex_flow(pk.strip, LV_FLEX_FLOW_ROW);
    lv_obj_set_scroll_dir(pk.strip, LV_DIR_HOR);
    lv_obj_add_flag(pk.strip, LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_set_scroll_snap_x(pk.strip, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(pk.strip, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < pk.n; i++) {
        pk.item[i] = lv_image_create(pk.strip);
        lv_obj_set_size(pk.item[i], PIC, PIC);
        lv_obj_add_flag(pk.item[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(pk.item[i], pick_tap, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_update_layout(pk.strip);
    lv_obj_scroll_to_x(pk.strip, pk.at * (PIC + GAP), LV_ANIM_OFF);
    lv_obj_add_event_cb(pk.strip, pick_scroll, LV_EVENT_SCROLL, NULL);
    pk.use = th_key(scr, 143, 344, 180, 60, th->small, "", 0, 0, pick_use, NULL);
    pick_paint();
    pk.draw = lv_timer_create(pick_draw, 30, NULL);
    pick_draw(pk.draw);
}

static void pick_close(void)
{
    if (pk.draw) lv_timer_delete(pk.draw), pk.draw = NULL;
    for (int i = 0; i < PICKS; i++) {
        if (!pk.pic[i]) continue;
        lv_image_set_src(pk.item[i], NULL);
        lv_draw_buf_destroy(pk.pic[i]), pk.pic[i] = NULL;
    }
}

/* ---------- one of a few ---------- */

static const struct { int s; const char *name; } sleeps[] = {{15, "15 s"}, {30, "30 s"}, {60, "1 min"}, {120, "2 min"}, {300, "5 min"}, {0, "Never"}};
static const char *const privacy[PHONE_PRIV_COUNT] = {"Show text", "Hide text", "Off"};

static void sleep_name(char *out, size_t n)
{
    snprintf(out, n, "%d s", shell_timeout()); /* the web panel may set another one */
    for (int i = 0; i < 6; i++)
        if (sleeps[i].s == shell_timeout()) snprintf(out, n, "%s", sleeps[i].name);
}

static void choice_tap(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (st.page == PAGE_SLEEP) shell_set_timeout(sleeps[i].s);
    else phone_set_privacy(i);
    sound_play(SFX_OK);
    tools_save();
    page_open(PAGE_LIST);
}

static void choice_open(lv_obj_t *scr)
{
    lv_obj_t *list = th_list(scr, page_name[st.page]);
    bool sleep = st.page == PAGE_SLEEP;
    for (int i = 0; i < (sleep ? 6 : PHONE_PRIV_COUNT); i++) {
        bool on = sleep ? sleeps[i].s == shell_timeout() : i == phone_privacy();
        lv_obj_t *r = th_row(list, sleep ? sleeps[i].name : privacy[i], on ? LV_SYMBOL_OK : NULL, choice_tap, (void *)(intptr_t)i);
        if (on) lv_obj_set_style_text_color(lv_obj_get_child(r, 1), lv_color_hex(th->accent), 0);
    }
    shell_state("settings page=%d", st.page);
}

/* ---------- the list ---------- */

static void row_tap(lv_event_t *e)
{
    sound_play(SFX_TAP);
    page_open((int)(intptr_t)lv_event_get_user_data(e));
}

static void list_open(lv_obj_t *scr)
{
    lv_obj_t *list = th_list(scr, page_name[PAGE_LIST]);
    char off[16];
    sleep_name(off, sizeof off);
    const char *const value[PAGES] = {NULL, watch_face_name(watch_face()), th->name, "", off, privacy[phone_privacy()], phone_connected() ? "iPhone" : ""};
    for (int i = PAGE_FACE; i < PAGES; i++) th_row(list, page_name[i], value[i], row_tap, (void *)(intptr_t)i);
    shell_state("settings page=0");
}

static void page_close(void)
{
    if (st.page == PAGE_FACE || st.page == PAGE_THEME) pick_close();
    else if (st.page == PAGE_DISPLAY) tool_display_close();
    else if (st.page == PAGE_BT) phone_bt_close();
}

static void page_open(int page)
{
    page_close();
    lv_obj_clean(st.scr);
    th_screen(st.scr);
    st.page = page;
    if (page == PAGE_LIST) list_open(st.scr);
    else if (page == PAGE_FACE || page == PAGE_THEME) pick_open(st.scr);
    else if (page == PAGE_DISPLAY) tool_display_open(st.scr);
    else if (page == PAGE_BT) phone_bt_open(st.scr);
    else choice_open(st.scr);
}

void tool_settings_open(lv_obj_t *scr)
{
    st.scr = scr, st.page = PAGE_LIST;
    list_open(scr);
}

void tool_settings_close(void) { page_close(), st.page = PAGE_LIST; }

bool tool_settings_back(void)
{
    if (st.page == PAGE_LIST) return false;
    page_open(PAGE_LIST);
    return true;
}

bool tool_settings_button(int id) { return id == FOB_BTN_BOOT && tool_settings_back(); }
