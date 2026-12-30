#include "charge.h"
#include "battery.h"
#include "lvgl.h"
#include "power.h"
#include "sound.h"
#include "theme.h"

#define SCR 466
#define SHOW_MS 4000
#define GREEN 0x34C759
#define RED 0xFF453A

static const int warn_at[] = {15, 5};

static struct {
    lv_obj_t *box, *arc, *num;
    lv_timer_t *timer;
    const char *where;
    int state, warned; /* warned: how many of warn_at were shown since the last charge */
    bool started;
} c;

static void hide(void)
{
    if (c.timer) lv_timer_delete(c.timer), c.timer = NULL;
    if (c.box) lv_obj_delete(c.box), c.box = NULL;
    c.arc = c.num = NULL, c.where = NULL;
}
static void on_timer(lv_timer_t *t) { (void)t; hide(); }
static void on_tap(lv_event_t *e)
{
    (void)e;
    if (c.timer) lv_timer_ready(c.timer); /* from the timer, not inside the object's own event */
}

static void show(const char *where, int percent, uint32_t color, const char *title, const char *hint, bool stay)
{
    hide();
    power_wake();
    c.where = where;
    lv_obj_t *o = c.box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, SCR, SCR);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_black(), 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, on_tap, LV_EVENT_CLICKED, NULL);

    lv_obj_t *a = c.arc = lv_arc_create(o);
    lv_obj_set_size(a, 410, 410);
    lv_obj_center(a);
    lv_arc_set_rotation(a, 270);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_range(a, 0, 100);
    lv_arc_set_value(a, percent < 0 ? 0 : percent);
    lv_obj_set_style_arc_width(a, 16, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 16, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(0x2A2A2C), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *icon = lv_label_create(o);
    lv_obj_set_style_text_font(icon, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(icon, lv_color_hex(color), 0);
    lv_label_set_text(icon, color == RED ? LV_SYMBOL_BATTERY_EMPTY : LV_SYMBOL_CHARGE);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -108);
    if (percent >= 0) {
        c.num = th_text(o, th->digits, 0xFFFFFF, "");
        lv_label_set_text_fmt(c.num, "%d%%", percent);
        lv_obj_align(c.num, LV_ALIGN_CENTER, 0, -14);
    }
    lv_obj_align(th_text(o, th->body, 0xFFFFFF, title), LV_ALIGN_CENTER, 0, percent >= 0 ? 68 : -10);
    lv_obj_align(th_text(o, th->small, 0xA1A1A6, hint), LV_ALIGN_CENTER, 0, percent >= 0 ? 106 : 34);
    if (!stay) c.timer = lv_timer_create(on_timer, SHOW_MS, NULL);
}

void charge_update(int percent, int state)
{
    if (percent < 0) return;
    int was = c.state;
    bool first = !c.started;
    c.state = state, c.started = true;
    if (state != BAT_NORMAL) {
        c.warned = 0;
        if (was == BAT_NORMAL && !first) {
            if (state == BAT_FULL) show("charging", percent, GREEN, "Full", "You can unplug", false);
            else show("charging", percent, GREEN, "Charging", percent < 80 ? "Connected to power" : "Almost full", false);
            sound_play(SFX_OK);
        } else if (c.num) lv_label_set_text_fmt(c.num, "%d%%", percent), lv_arc_set_value(c.arc, percent);
        return;
    }
    if (was != BAT_NORMAL && c.where) hide(); /* unplugged */
    int due = 0;
    while (due < 2 && percent <= warn_at[due]) due++;
    if (due > c.warned) {
        c.warned = due;
        show("low", percent, RED, "Low battery", "Please charge soon", false);
        sound_play(SFX_OK);
    }
}

void charge_empty(bool on)
{
    if (on) show("empty", -1, RED, "Battery empty", "Plug in to charge", true);
    else if (c.where) hide();
}

bool charge_dismiss(void)
{
    if (!c.timer) return false;
    hide();
    return true;
}

const char *charge_where(void) { return c.where; }
