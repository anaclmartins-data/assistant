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
#include "alma_intentions.h"
#include "alma_learn.h"
#include "alma_pet.h"
#include "alma_pomodoro.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "alma_spinner.h"
#include "alma_weather.h"
#include "esp_timer.h"

#define BAR_W 26
#define BAR_H 8
#define ROW_Y (-8)

static lv_obj_t *s_bar[ALMA_NEED_COUNT];
static lv_obj_t *s_sleep_lbl, *s_info_lbl, *s_diag_lbl;
static lv_obj_t *s_feed_btn, *s_sleep_btn;
static lv_obj_t *s_face;   // the face tile, handed to the spinner so it can open its panel
static lv_obj_t *s_line_lbl;      // ritual line, hidden unless a ritual is showing it
static lv_timer_t *s_line_timer;
static char s_line_text[192];     // pending line text (applied on the LVGL task)
static int s_line_secs;
// Long-press entry state (canvas touch, alma_ui_canvas_event below).
static int64_t s_press_us;
static int s_press_x, s_press_y;
static int s_press_moved_px;
static bool s_press_down;
static bool s_suppress_tap;   // this press was a hold: its CLICKED (if any) is not a pet

// LVGL is not thread-safe: the ritual task, the pet timer and the portal
// all run on other tasks, so show/hide never touch LVGL objects directly.
// They stash the request and ask the LVGL task to apply it (lv_async_call,
// the same mechanism the SDK itself uses in muse_perf.c). The one-shot
// hide timer already runs on the LVGL task, so it is safe as-is.
static void hide_line_cb(lv_timer_t *t)
{
    (void)t;
    s_line_timer = NULL;
    if (s_line_lbl) lv_obj_add_flag(s_line_lbl, LV_OBJ_FLAG_HIDDEN);
}

static void apply_line_cb(void *arg)
{
    (void)arg;
    if (!s_line_lbl) return;
    lv_label_set_text(s_line_lbl, s_line_text);
    lv_obj_clear_flag(s_line_lbl, LV_OBJ_FLAG_HIDDEN);
    if (s_line_timer) lv_timer_del(s_line_timer);
    s_line_timer = lv_timer_create(hide_line_cb, (uint32_t)s_line_secs * 1000, NULL);
    if (s_line_timer) lv_timer_set_repeat_count(s_line_timer, 1);
}

static void hide_line_async_cb(void *arg)
{
    (void)arg;
    if (s_line_timer) {
        lv_timer_del(s_line_timer);
        s_line_timer = NULL;
    }
    if (s_line_lbl) lv_obj_add_flag(s_line_lbl, LV_OBJ_FLAG_HIDDEN);
}

void alma_ui_hide_line(void)
{
    lv_async_call(hide_line_async_cb, NULL);
}

void alma_ui_show_line(const char *text, int seconds)
{
    if (!text || !text[0] || seconds <= 0) {
        alma_ui_hide_line();
        return;
    }
    snprintf(s_line_text, sizeof(s_line_text), "%s", text);
    s_line_secs = seconds;
    lv_async_call(apply_line_cb, NULL);
}

static void on_feed(lv_event_t *e) { (void)e; alma_pet_feed(); }
static void on_sleep(lv_event_t *e)
{
    (void)e;
    // Sleep from the game or the morning prompt: put the toy / panel
    // away first, then the goodnight ritual runs as usual (the panel is
    // gone by the time she sleeps). The Pomodoro panel is deliberately
    // left alone: the timer keeps counting while she sleeps, and Ana
    // wakes to the live countdown (X cancels it).
    alma_spinner_close_ui();
    alma_intentions_close_ui();
    alma_learn_close_ui();
    alma_pet_view_t v;
    alma_pet_get(&v);
    // Sleep/wake goes through the ritual: a goodnight wind-down on the
    // way down, a greeting on the way up (or plain sleep/wake when the
    // rituals are off in settings).
    if (v.sleeping) alma_ritual_wake("button");
    else alma_ritual_goodnight("button");
}

/*
 * The fidget spinner's entry gesture, on the face canvas (registered in
 * the SDK patch; this runs on the LVGL task).
 *
 * Hold Alma's face for >= 900 ms without moving more than 24 px and the
 * spinner opens. It cannot clash with the care taps: taps are CLICKED
 * events, and LVGL does not send CLICKED after a long press, so a hold
 * never pets, feeds or sleeps her. A drag is a volume swipe (the SDK
 * claims vertical drags) or a flick inside the game, and moving more
 * than 24 px vetoes the entry. A hold while she is asleep does nothing
 * — a tap (or pickup, or the Sleep button) wakes her first.
 */
void alma_ui_canvas_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    int64_t now_us = esp_timer_get_time();
    if (code == LV_EVENT_PRESSED) {
        s_press_down = true;
        s_press_us = now_us;
        s_press_x = pt.x;
        s_press_y = pt.y;
        s_press_moved_px = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!s_press_down) return;
        int dx = pt.x - s_press_x, dy = pt.y - s_press_y;
        int d = dx < 0 ? -dx : dx;
        int e2 = dy < 0 ? -dy : dy;
        if (d + e2 > s_press_moved_px) s_press_moved_px = d + e2;   // Manhattan distance is enough here
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!s_press_down) return;
        s_press_down = false;
        if (alma_spinner_is_open()) return;   // already playing
        if (alma_pomodoro_is_open()) return;  // the timer panel owns the face
        if (alma_learn_is_open()) return;     // the Learn English panel owns the face
        if (!alma_spinner_long_press((now_us - s_press_us) / 1000, s_press_moved_px)) return;
        // A hold is not a tap: if LVGL still sends a CLICKED for this
        // press, alma_ui_tap() must ignore it (no pet/feed/sleep).
        s_suppress_tap = true;
        alma_pet_view_t v;
        alma_pet_get(&v);
        if (v.sleeping) return;
        alma_spinner_open_ui();
    }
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
    // A hold that opened (or tried to open) the game is not a pet: its
    // CLICKED, if LVGL sends one, is swallowed here.
    if (s_suppress_tap) {
        s_suppress_tap = false;
        return;
    }
    // While the spinner is open, taps on the face belong to the game
    // (the panel handles them); they must not pet, feed or sleep her.
    if (alma_spinner_is_open()) return;
    // While the morning intentions prompt is open, taps on the face
    // belong to the prompt (its own buttons); they must not pet, feed
    // or sleep her.
    if (alma_intentions_is_open()) return;
    // While the Pomodoro panel is open, taps on the face belong to the
    // timer (tap pauses/resumes); they must not pet, feed or sleep her.
    if (alma_pomodoro_is_open()) return;
    // While the Learn English panel is open, taps on the face belong
    // to the panel (its own buttons); they must not pet, feed or
    // sleep her.
    if (alma_learn_is_open()) return;
    // A tap during the goodnight wind-down cancels it: Ana changed her
    // mind, so Alma stays up. The tap then still counts as a pet below.
    if (alma_ritual_winding_down()) alma_ritual_skip();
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
    if (v.sleeping) alma_ritual_wake("tap");
    else alma_ritual_goodnight("tap");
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
    s_face = face;
    alma_spinner_set_face(face);   // the game opens its panel on the face
    alma_pomodoro_set_face(face);  // the timer opens its panel on the face
    alma_learn_set_face(face);     // Learn English opens its panel on the face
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
    /* Ritual line, above the info line: one short sentence (goodnight /
     * good morning), shown for a few seconds by alma_ui_show_line() and
     * hidden by a one-shot timer. Hidden until a ritual shows it. */
    s_line_lbl = lv_label_create(face);
    lv_obj_set_style_text_font(s_line_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_line_lbl, lv_color_hex(0xD8E4FF), 0);
    lv_label_set_text(s_line_lbl, "");
    lv_obj_align(s_line_lbl, LV_ALIGN_BOTTOM_MID, 0, ROW_Y - 84);
    lv_obj_add_flag(s_line_lbl, LV_OBJ_FLAG_HIDDEN);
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
