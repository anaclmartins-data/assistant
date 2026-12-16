// Alma's face, simplified (Ana, 16 Dec 2026): for a 70-year-old user
// there are no Tamagotchi controls on screen — no Feed/Sleep buttons,
// no need bars, no stage/alert or diagnostics lines. What remains is
// Alma herself (face + weather outfit, drawn by the SDK/avatar), the
// ritual line, and petting: any tap on her makes her happy. The needs
// system still runs silently underneath (alma_pet.c); mood and
// happiness work as before, they are just not displayed or managed.
#include "alma_ui.h"

#include <stdio.h>

#include "alma_intentions.h"
#include "alma_learn.h"
#include "alma_pet.h"
#include "alma_pomodoro.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "alma_spinner.h"

static lv_obj_t *s_line_lbl;      // ritual line, hidden unless a ritual is showing it
static lv_timer_t *s_line_timer;
static char s_line_text[192];     // pending line text (applied on the LVGL task)
static int s_line_secs;

// LVGL is not thread-safe: the ritual task runs on another task, so
// show/hide never touch LVGL objects directly. They stash the request
// and ask the LVGL task to apply it (lv_async_call, the same mechanism
// the SDK itself uses in muse_perf.c). The one-shot hide timer already
// runs on the LVGL task, so it is safe as-is.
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

/*
 * Face-canvas touch events (registered in the SDK patch; this runs on
 * the LVGL task). The long-press fidget-spinner entry is gone — a hold
 * does nothing now. Kept as a no-op because the patch registers it.
 */
void alma_ui_canvas_event(lv_event_t *e)
{
    (void)e;
}

/*
 * Taps on Alma herself: any tap pets her (+happiness; alma_pet_pet()
 * throttles to one counted pet per 3 s). The old 2-tap feed and 3-tap
 * sleep/wake gestures are gone — every tap means the same kind thing.
 */
void alma_ui_tap(void)
{
    // While a panel owns the face, taps belong to the panel.
    if (alma_spinner_is_open()) return;
    if (alma_intentions_is_open()) return;
    if (alma_pomodoro_is_open()) return;
    if (alma_learn_is_open()) return;
    // A tap during the goodnight wind-down cancels it: she stays up.
    // The tap then still counts as a pet below.
    if (alma_ritual_winding_down()) alma_ritual_skip();
    if (!alma_settings_get().tap_gestures) return;
    alma_pet_pet();
}

void alma_ui_build(lv_obj_t *face)
{
    alma_spinner_set_face(face);   // panel host (console-opened only now)
    alma_pomodoro_set_face(face);  // panel host (console-opened only now)
    alma_learn_set_face(face);     // Learn English opens its panel on the face
    /* Ritual line near the bottom: one short sentence (goodnight /
     * good morning), shown for a few seconds by alma_ui_show_line()
     * and hidden by a one-shot timer. Hidden until a ritual shows it. */
    s_line_lbl = lv_label_create(face);
    lv_obj_set_style_text_font(s_line_lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_line_lbl, lv_color_hex(0xD8E4FF), 0);
    lv_label_set_text(s_line_lbl, "");
    lv_obj_align(s_line_lbl, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_add_flag(s_line_lbl, LV_OBJ_FLAG_HIDDEN);
}
