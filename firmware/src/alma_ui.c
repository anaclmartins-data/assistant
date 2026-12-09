// Alma's care row at the bottom of the face: [Feed] [4 need bars] [Sleep/Wake]. Gentle colours, no alarms.
//
// Why the buttons were untouchable (fixed here, see FIX-NOTES.md):
// alma_ui_build() used to run in build_screen() BEFORE build_answer(), so the
// answer/bubble layer was created on top of the care row and swallowed the
// taps. The patch now calls alma_ui_build() AFTER build_answer(), and the
// buttons are also moved to the foreground here and made much bigger
// (96x52, was 66x38). Even so, a button is a small target on a 368x448
// screen, so the same actions are also available as taps on Alma herself
// (alma_ui_tap, below): they do not depend on the buttons at all.
#include "alma_ui.h"

#include <stdio.h>

#include "alma_battery.h"
#include "alma_diag.h"
#include "alma_pet.h"
#include "alma_settings.h"
#include "alma_weather.h"
#include "esp_timer.h"

#define BAR_W 26
#define BAR_H 8
#define ROW_Y (-8)

static lv_obj_t *s_bar[ALMA_NEED_COUNT];
static lv_obj_t *s_sleep_lbl, *s_info_lbl, *s_diag_lbl;
static lv_obj_t *s_feed_btn, *s_sleep_btn;

static void on_feed(lv_event_t *e) { (void)e; alma_pet_feed(); }
static void on_sleep(lv_event_t *e)
{
    (void)e;
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_pet_set_sleeping(!v.sleeping);
}

static lv_obj_t *mini_button(lv_obj_t *face, const char *text, lv_align_t al, int x, lv_event_cb_t cb, lv_obj_t **lbl)
{
    lv_obj_t *b = lv_button_create(face);
    lv_obj_set_size(b, 96, 52);   /* was 66x38: too small to hit reliably */
    lv_obj_align(b, al, x, ROW_Y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_move_foreground(b);    /* sit above anything already on the face */
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    lv_obj_center(l);
    if (lbl) *lbl = l;
    return b;
}

/*
 * Taps on Alma herself, counted from the face canvas click handler.
 * A tap burst is taps less than 600 ms apart; a gap over 600 ms starts
 * a new burst. The first tap pets immediately (the old behaviour), so a
 * single tap never feels dead; the second tap in the burst also feeds,
 * and the third also toggles sleep. Petting is harmless (+happiness, and
 * alma_pet_pet() itself throttles to one counted pet per 3 s), so the
 * extra pet on a double/triple tap costs nothing.
 *
 *   1 tap  -> pet Alma
 *   2 taps -> pet + feed Alma (hunger +35)
 *   3 taps -> pet + feed + sleep/wake toggle
 * A fourth tap starts a new burst (pet again).
 */
void alma_ui_tap(void)
{
    // Tap gestures can be turned off in the settings portal (the Feed /
    // Sleep buttons keep working). A tap on a sleeping Alma still wakes
    // her through alma_pet_pet() when gestures are on.
    if (!alma_settings_get().tap_gestures) return;
    static int64_t s_last_tap_us;
    static int s_tap_count;
    int64_t now = esp_timer_get_time();
    if (now - s_last_tap_us > 600000) s_tap_count = 0;
    s_last_tap_us = now;
    s_tap_count++;
    if (s_tap_count == 1) {
        alma_pet_pet();
        return;
    }
    if (s_tap_count == 2) {
        alma_pet_feed();
        return;
    }
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_pet_set_sleeping(!v.sleeping);
    s_tap_count = 0;
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    alma_pet_view_t v;
    alma_pet_get(&v);
    for (int i = 0; i < ALMA_NEED_COUNT; i++) {
        lv_bar_set_value(s_bar[i], v.need[i], LV_ANIM_OFF);
        uint32_t c = v.need[i] < 25 ? 0xE8A04A : 0x5CC8F0;   // amber when low (gentle), sky blue otherwise
        lv_obj_set_style_bg_color(s_bar[i], lv_color_hex(c), LV_PART_INDICATOR);
    }
    lv_label_set_text(s_sleep_lbl, v.sleeping ? "Wake" : "Sleep");
    /* Gentle alert text: one line under the clock area, never during quiet hours or sleep. */
    const char *msg = "";
    if (!v.sleeping && !alma_pet_quiet_hours()) {
        if (v.need[ALMA_NEED_HUNGER] < 25) msg = "Alma is hungry";
        else if (v.need[ALMA_NEED_HAPPY] < 25) msg = "Alma wants a cuddle";
        else if (v.need[ALMA_NEED_ENERGY] < 20) msg = "Alma is sleepy";
        else if (v.need[ALMA_NEED_HEALTH] < 25) msg = "Alma needs care";
    } else if (!v.sleeping) {
        msg = "Time to wind down";   /* evening: suggest bed instead of nagging */
    }
    char buf[48];
    snprintf(buf, sizeof(buf), "%s  -  %s", alma_stage_name(v.stage), msg[0] ? msg : "all good");
    lv_label_set_text(s_info_lbl, buf);
    /* Diagnostics line, refreshed every 5 s (not every second: the weather
     * string only changes when a fetch finishes). Outfit + last fetch, so
     * Ana can see on the device itself why Alma is — or isn't — dressed
     * for the weather, with no console at all. */
    static int s_diag_tick;
    if (s_diag_lbl && (++s_diag_tick % 5) == 0) {
        char wl[96];
        int64_t age_s = -1;
        alma_weather_last(wl, sizeof(wl), &age_s);
        alma_batt_view_t batt;
        alma_battery_get(&batt);
        char dbuf[48];   // short on purpose: the 368 px screen fits ~44 tiny chars
        if (batt.present && batt.pct >= 0)
            snprintf(dbuf, sizeof(dbuf), "%s %d%% | %.30s", alma_diag_outfit_name((int)v.outfit), batt.pct, wl);
        else
            snprintf(dbuf, sizeof(dbuf), "%s | %.36s", alma_diag_outfit_name((int)v.outfit), wl);
        lv_label_set_text(s_diag_lbl, dbuf);
    }
}

void alma_ui_build(lv_obj_t *face)
{
    s_feed_btn = mini_button(face, "Feed", LV_ALIGN_BOTTOM_LEFT, 10, on_feed, NULL);
    s_sleep_btn = mini_button(face, "Sleep", LV_ALIGN_BOTTOM_RIGHT, -10, on_sleep, &s_sleep_lbl);
    /* Buttons must stay above the answer layer even if the build order
     * changes again later: foreground them once more at the end. */
    lv_obj_move_foreground(s_feed_btn);
    lv_obj_move_foreground(s_sleep_btn);
    static const char *const letters[] = {"Food", "Joy", "Rest", "Care"};
    for (int i = 0; i < ALMA_NEED_COUNT; i++) {
        int x = (i - 1) * (BAR_W + 6) - (BAR_W + 6) / 2;   // centred between the buttons
        lv_obj_t *b = lv_bar_create(face);
        lv_obj_set_size(b, BAR_W, BAR_H);
        lv_obj_align(b, LV_ALIGN_BOTTOM_MID, x, ROW_Y - 14);
        lv_bar_set_range(b, 0, 100);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x1C2438), LV_PART_MAIN);
        lv_obj_set_style_radius(b, 4, LV_PART_MAIN);
        lv_obj_set_style_radius(b, 4, LV_PART_INDICATOR);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
        s_bar[i] = b;
        lv_obj_t *l = lv_label_create(face);
        lv_label_set_text(l, letters[i]);
        lv_obj_set_style_text_font(l, &lv_font_unscii_8, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x8A94B0), 0);
        lv_obj_align_to(l, b, LV_ALIGN_OUT_BOTTOM_MID, 0, 3);
    }
    s_info_lbl = lv_label_create(face);
    lv_obj_set_style_text_font(s_info_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_info_lbl, lv_color_hex(0xA8B4D0), 0);
    lv_obj_align(s_info_lbl, LV_ALIGN_BOTTOM_MID, 0, ROW_Y - 44);
    /* Diagnostics line above the info line: outfit + last weather fetch.
     * Small dim font; it is information, not an alert. */
    s_diag_lbl = lv_label_create(face);
    lv_obj_set_style_text_font(s_diag_lbl, &lv_font_unscii_8, 0);
    lv_obj_set_style_text_color(s_diag_lbl, lv_color_hex(0x8A94B0), 0);
    lv_label_set_text(s_diag_lbl, "none | not fetched yet");
    lv_obj_align(s_diag_lbl, LV_ALIGN_BOTTOM_MID, 0, ROW_Y - 62);
    lv_timer_create(refresh, 1000, NULL);
    refresh(NULL);
}
