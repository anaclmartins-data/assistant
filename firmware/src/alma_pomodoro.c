// Alma's Pomodoro timer. Pure state machine at the top (host-tested),
// ESP-IDF glue below.
#include "alma_pomodoro.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Pure state machine. Time is injected (now_ms, any monotonic clock);
 * phase lengths come from the config the caller passes each step, so a
 * length changed in the portal applies from the next phase that starts.
 * ------------------------------------------------------------------------- */

alma_pomodoro_cfg_t alma_pomodoro_cfg_sanitise(alma_pomodoro_cfg_t cfg)
{
    if (cfg.focus_min < 1) cfg.focus_min = 1;
    if (cfg.break_min < 1) cfg.break_min = 1;
    if (cfg.long_break_min < 1) cfg.long_break_min = 1;
    return cfg;
}

static int64_t phase_ms(alma_pomodoro_state_t s, alma_pomodoro_cfg_t cfg)
{
    int min = s == ALMA_POMODORO_FOCUS ? cfg.focus_min
              : s == ALMA_POMODORO_LONG_BREAK ? cfg.long_break_min
                                              : cfg.break_min;
    return (int64_t)min * 60 * 1000;
}

const char *alma_pomodoro_state_name(alma_pomodoro_state_t s)
{
    switch (s) {
    case ALMA_POMODORO_IDLE: return "idle";
    case ALMA_POMODORO_FOCUS: return "focus";
    case ALMA_POMODORO_BREAK: return "break";
    case ALMA_POMODORO_LONG_BREAK: return "long break";
    }
    return "?";
}

void alma_pomodoro_init_state(alma_pomodoro_t *p)
{
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->state = ALMA_POMODORO_IDLE;
}

bool alma_pomodoro_start(alma_pomodoro_t *p, int64_t now_ms, alma_pomodoro_cfg_t cfg)
{
    if (!p || p->state != ALMA_POMODORO_IDLE) return false;
    cfg = alma_pomodoro_cfg_sanitise(cfg);
    p->state = ALMA_POMODORO_FOCUS;
    p->paused = false;
    p->focus_done = 0;
    p->remaining_ms = phase_ms(ALMA_POMODORO_FOCUS, cfg);
    p->deadline_ms = now_ms + p->remaining_ms;
    return true;
}

bool alma_pomodoro_pause(alma_pomodoro_t *p, int64_t now_ms)
{
    if (!p || p->state == ALMA_POMODORO_IDLE || p->paused) return false;
    p->remaining_ms = p->deadline_ms - now_ms;
    if (p->remaining_ms < 0) p->remaining_ms = 0;
    p->paused = true;
    return true;
}

bool alma_pomodoro_resume(alma_pomodoro_t *p, int64_t now_ms)
{
    if (!p || p->state == ALMA_POMODORO_IDLE || !p->paused) return false;
    p->deadline_ms = now_ms + p->remaining_ms;
    p->paused = false;
    return true;
}

bool alma_pomodoro_cancel(alma_pomodoro_t *p)
{
    if (!p || p->state == ALMA_POMODORO_IDLE) return false;
    // No reward, no penalty, and the set resets: the next session
    // starts a fresh set of four.
    p->state = ALMA_POMODORO_IDLE;
    p->paused = false;
    p->focus_done = 0;
    p->remaining_ms = 0;
    return true;
}

alma_pomodoro_events_t alma_pomodoro_step(alma_pomodoro_t *p, int64_t now_ms,
                                          alma_pomodoro_cfg_t cfg)
{
    alma_pomodoro_events_t ev;
    memset(&ev, 0, sizeof(ev));
    if (!p || p->state == ALMA_POMODORO_IDLE || p->paused) return ev;
    cfg = alma_pomodoro_cfg_sanitise(cfg);
    // Cross every deadline that has passed (the chip may have slept
    // through whole phases). Each next deadline is anchored to the
    // previous one, so the schedule never drifts. The iteration cap
    // is a safety net only: at >= 1 minute per phase it covers days.
    for (int i = 0; i < 10000 && now_ms >= p->deadline_ms; i++) {
        alma_pomodoro_state_t next;
        if (p->state == ALMA_POMODORO_FOCUS) {
            ev.focus_completed++;
            p->total_focus++;
            p->focus_done++;
            next = p->focus_done >= ALMA_POMODORO_SESSIONS_PER_SET
                       ? ALMA_POMODORO_LONG_BREAK
                       : ALMA_POMODORO_BREAK;
        } else {
            if (p->state == ALMA_POMODORO_LONG_BREAK) p->focus_done = 0;
            next = ALMA_POMODORO_FOCUS;
        }
        p->state = next;
        p->deadline_ms += phase_ms(next, cfg);
        ev.entered_break = next == ALMA_POMODORO_BREAK;
        ev.entered_long_break = next == ALMA_POMODORO_LONG_BREAK;
        ev.entered_focus = next == ALMA_POMODORO_FOCUS;
    }
    p->remaining_ms = p->deadline_ms - now_ms;
    if (p->remaining_ms < 0) p->remaining_ms = 0;
    return ev;
}

int64_t alma_pomodoro_remaining_ms(const alma_pomodoro_t *p, int64_t now_ms)
{
    if (!p || p->state == ALMA_POMODORO_IDLE) return 0;
    if (p->paused) return p->remaining_ms;
    int64_t left = p->deadline_ms - now_ms;
    return left < 0 ? 0 : left;
}

#ifndef ALMA_POMODORO_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue: esp_timer engine, LVGL panel, chirp, reward, console.
 * ------------------------------------------------------------------------- */
#include "alma_learn.h"
#include "alma_ui.h"
#include "alma_pet.h"
#include "alma_settings.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "lvgl.h"
#include "muse_audio.h"
#include "muse_state.h"
#include <stdlib.h>

static const char *TAG = "alma.pomodoro";

// Panel geometry, as the spinner's: a centred card that leaves the top
// strip (status/mic) and the bottom care row (Feed / need bars /
// Sleep) uncovered, transparent so Alma shows through around the
// countdown. The Sleep button still works with the panel open;
// sleeping Alma does not cancel the timer.
#define PANEL_W 320
#define PANEL_H 340
#define TICK_MS 1000

static alma_pomodoro_t s_pomo;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static lv_obj_t *s_face;
static lv_obj_t *s_panel, *s_phase_lbl, *s_count_lbl, *s_dots_lbl, *s_hint_lbl;
static bool s_panel_open;          // panel requested (object work is async, below)
static bool s_label_update_pending; // one label refresh queued at a time

// LVGL is not thread-safe: the panel must only be created/deleted/
// relabelled on the LVGL task, but the engine runs on an esp_timer
// task and open/close can be asked for from any task (menu row,
// console, tap). So panel work is queued with lv_async_call — the
// same mechanism the spinner and rituals use — and the pure state is
// guarded by s_lock wherever it is touched.

static alma_pomodoro_cfg_t cfg_from_settings(void)
{
    alma_settings_t s = alma_settings_get();
    alma_pomodoro_cfg_t cfg = { s.pomodoro_focus_min, s.pomodoro_break_min,
                                s.pomodoro_long_break_min };
    return cfg;
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// "24:31" from milliseconds, rounding up so a fresh 25:00 shows 25:00
// and the last second shows 0:01, never 0:00 while running.
static void fmt_countdown(char buf[16], int64_t remaining_ms)
{
    int64_t secs = (remaining_ms + 999) / 1000;
    if (secs < 0) secs = 0;
    if (secs > 5999) secs = 5999;   // display cap 99:59 (phases are <= 90 min)
    snprintf(buf, 16, "%d:%02d", (int)(secs / 60), (int)(secs % 60));
}

// Runs on the LVGL task: refresh the panel labels from the live state.
static void update_labels_cb(void *arg)
{
    (void)arg;
    s_label_update_pending = false;
    if (!s_panel) return;
    taskENTER_CRITICAL(&s_lock);
    alma_pomodoro_state_t state = s_pomo.state;
    bool paused = s_pomo.paused;
    int done = s_pomo.focus_done;
    int64_t left = alma_pomodoro_remaining_ms(&s_pomo, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    if (state == ALMA_POMODORO_IDLE) return;   // cancelled under us; close is queued
    const char *phase = state == ALMA_POMODORO_FOCUS ? "Focus"
                        : state == ALMA_POMODORO_LONG_BREAK ? "Long break"
                                                            : "Break";
    lv_label_set_text(s_phase_lbl, phase);
    char buf[16];
    fmt_countdown(buf, left);
    lv_label_set_text(s_count_lbl, buf);
    char dots[32];
    snprintf(dots, sizeof(dots), "%d of %d done", done, ALMA_POMODORO_SESSIONS_PER_SET);
    lv_label_set_text(s_dots_lbl, dots);
    lv_label_set_text(s_hint_lbl, paused ? "paused - tap to resume" : "tap to pause - X to cancel");
}

static void queue_label_update(void)
{
    if (!s_panel_open || s_label_update_pending) return;
    s_label_update_pending = true;
    lv_async_call(update_labels_cb, NULL);
}

// Alma celebrates every timer end with a hop, a happy face and hearts (the
// avatar provides this; weak so a build without it still links).
extern void alma_avatar_cheer(int kind) __attribute__((weak));

// The phase-end chirp. muse_audio_chirp does not check the volume
// itself, so gate here: volume 0 is silent, like the breathing tone.
static void chirp(bool rising)
{
    if (alma_settings_get().volume <= 0) return;
    muse_audio_chirp(rising ? 1 : 0);
}

// The engine: one tick a second, whether or not the panel is open and
// whether or not the screen is awake. Phase transitions chirp, bounce
// and reward from here; the panel is only a view.
static void tick_cb(void *arg)
{
    (void)arg;
    taskENTER_CRITICAL(&s_lock);
    bool running = s_pomo.state != ALMA_POMODORO_IDLE;
    alma_pomodoro_events_t ev = alma_pomodoro_step(&s_pomo, now_ms(), cfg_from_settings());
    taskEXIT_CRITICAL(&s_lock);
    if (!running) return;
    if (ev.focus_completed > 0) {
        // A focus session (or several, if the chip slept through them)
        // completed: reward each, capped at one set per tick so a long
        // sleep cannot swing her needs in one jump. The pet module
        // clamps both; mood is derived, never set.
        int n = ev.focus_completed;
        if (n > ALMA_POMODORO_SESSIONS_PER_SET) n = ALMA_POMODORO_SESSIONS_PER_SET;
        alma_pet_play_reward(ALMA_POMODORO_REWARD_HAPPY * n,
                             ALMA_POMODORO_REWARD_ENERGY * n);
        muse_state_make_happy();   // the happy bounce, as the break starts
        if (alma_avatar_cheer) alma_avatar_cheer(1);   // big celebration: she is proud of you
        alma_ui_show_line("Focus done! Well done!", 4);
        chirp(true);               // rising: "go" — break time
        ESP_LOGI(TAG, "focus complete x%d, break started", ev.focus_completed);
    } else if (ev.entered_focus) {
        if (alma_avatar_cheer) alma_avatar_cheer(0);   // a cheerful nudge back to it
        alma_ui_show_line("Break's over. You've got this!", 4);
        chirp(false);              // falling: "done" — back to focus
        ESP_LOGI(TAG, "break over, focus started");
    }
    queue_label_update();
}

static void on_close(lv_event_t *e)
{
    (void)e;
    alma_pomodoro_close_ui();   // X cancels the session, no penalty
}

// Tap on the panel (not the X): pause / resume. Bubbled events from
// the X button are ignored: the button has its own handler.
static void on_panel_tap(lv_event_t *e)
{
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) return;
    taskENTER_CRITICAL(&s_lock);
    if (s_pomo.paused) alma_pomodoro_resume(&s_pomo, now_ms());
    else alma_pomodoro_pause(&s_pomo, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    update_labels_cb(NULL);   // already on the LVGL task: refresh now
}

static lv_obj_t *pill_label(lv_obj_t *parent, const char *text, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xD8E4FF), 0);
    lv_obj_set_style_bg_color(l, lv_color_hex(0x10182A), 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_80, 0);
    lv_obj_set_style_radius(l, 8, 0);
    lv_obj_set_style_pad_hor(l, 10, 0);
    lv_obj_set_style_pad_ver(l, 4, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static lv_obj_t *big_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, "");
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(l, lv_color_hex(0x10182A), 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_80, 0);
    lv_obj_set_style_radius(l, 12, 0);
    lv_obj_set_style_pad_hor(l, 16, 0);
    lv_obj_set_style_pad_ver(l, 6, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

// Runs on the LVGL task: build the panel. (Called via lv_async_call
// from open_ui, so open_ui is safe from any task.)
static void open_async_cb(void *arg)
{
    (void)arg;
    if (!s_face || s_panel || !s_panel_open) return;
    s_panel = lv_obj_create(s_face);
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, PANEL_W, PANEL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, -10);  // top clear of status/mic, bottom clear of the care row
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_TRANSP, 0);  // Alma shows through around the countdown
    lv_obj_add_event_cb(s_panel, on_panel_tap, LV_EVENT_CLICKED, NULL);
    // X to cancel, top-right of the panel (as the spinner's X).
    lv_obj_t *x = lv_button_create(s_panel);
    lv_obj_set_size(x, 44, 44);
    lv_obj_align(x, LV_ALIGN_TOP_RIGHT, -4, 4);
    lv_obj_set_style_bg_color(x, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(x, 12, 0);
    lv_obj_t *xl = lv_label_create(x);
    lv_label_set_text(xl, "X");
    lv_obj_set_style_text_font(xl, &lv_font_montserrat_14, 0);
    lv_obj_center(xl);
    lv_obj_add_event_cb(x, on_close, LV_EVENT_CLICKED, NULL);
    s_phase_lbl = big_label(s_panel, &lv_font_montserrat_20, 0xD8E4FF, 64);
    s_count_lbl = big_label(s_panel, &lv_font_montserrat_28, 0xFFFFFF, 112);
    s_dots_lbl = pill_label(s_panel, "", 176);
    s_hint_lbl = pill_label(s_panel, "tap to pause - X to cancel", 308);
    update_labels_cb(NULL);
    ESP_LOGI(TAG, "panel open");
}

// Runs on the LVGL task: tear the panel down. (Called via lv_async_call
// from close_panel_ui, so it is safe from any task.)
static void close_async_cb(void *arg)
{
    (void)arg;
    if (s_panel) {
        lv_obj_del(s_panel);
        s_panel = NULL;
        s_phase_lbl = s_count_lbl = s_dots_lbl = s_hint_lbl = NULL;
    }
    ESP_LOGI(TAG, "panel closed");
}

bool alma_pomodoro_open_ui(void)
{
    if (!s_face) return false;
    if (alma_learn_is_open()) return false;  // the Learn English panel owns the face
    taskENTER_CRITICAL(&s_lock);
    // One tap to start: opening while idle begins the first focus.
    // Opening while running just brings the panel back.
    alma_pomodoro_start(&s_pomo, now_ms(), cfg_from_settings());
    taskEXIT_CRITICAL(&s_lock);
    s_panel_open = true;
    lv_async_call(open_async_cb, NULL);   // panel built on the LVGL task
    queue_label_update();
    return true;
}

void alma_pomodoro_close_panel_ui(void)
{
    if (!s_panel_open) return;
    s_panel_open = false;
    lv_async_call(close_async_cb, NULL);   // panel deleted on the LVGL task
}

void alma_pomodoro_close_ui(void)
{
    taskENTER_CRITICAL(&s_lock);
    alma_pomodoro_cancel(&s_pomo);
    taskEXIT_CRITICAL(&s_lock);
    alma_pomodoro_close_panel_ui();
}

bool alma_pomodoro_is_open(void)
{
    return s_panel_open;
}

bool alma_pomodoro_is_running(void)
{
    taskENTER_CRITICAL(&s_lock);
    bool running = s_pomo.state != ALMA_POMODORO_IDLE;
    taskEXIT_CRITICAL(&s_lock);
    return running;
}

void alma_pomodoro_menu_value(char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    taskENTER_CRITICAL(&s_lock);
    alma_pomodoro_state_t state = s_pomo.state;
    bool paused = s_pomo.paused;
    int64_t left = alma_pomodoro_remaining_ms(&s_pomo, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    if (state == ALMA_POMODORO_IDLE) {
        buf[0] = '\0';
        return;
    }
    char count[16];
    fmt_countdown(count, left);
    if (paused) snprintf(buf, cap, "paused %s", count);
    else if (state == ALMA_POMODORO_BREAK) snprintf(buf, cap, "break %s", count);
    else if (state == ALMA_POMODORO_LONG_BREAK) snprintf(buf, cap, "long %s", count);
    else snprintf(buf, cap, "%s", count);
}

alma_pomodoro_state_t alma_pomodoro_state(void)
{
    taskENTER_CRITICAL(&s_lock);
    alma_pomodoro_state_t state = s_pomo.state;
    taskEXIT_CRITICAL(&s_lock);
    return state;
}

bool alma_pomodoro_paused(void)
{
    taskENTER_CRITICAL(&s_lock);
    bool paused = s_pomo.paused;
    taskEXIT_CRITICAL(&s_lock);
    return paused;
}

int alma_pomodoro_remaining_s(void)
{
    taskENTER_CRITICAL(&s_lock);
    int64_t left = alma_pomodoro_remaining_ms(&s_pomo, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    return (int)((left + 999) / 1000);
}

int alma_pomodoro_focus_done(void)
{
    taskENTER_CRITICAL(&s_lock);
    int done = s_pomo.focus_done;
    taskEXIT_CRITICAL(&s_lock);
    return done;
}

void alma_pomodoro_set_face(void *face)
{
    s_face = (lv_obj_t *)face;
}

void alma_pomodoro_init(void)
{
    alma_pomodoro_init_state(&s_pomo);
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t ta = { .callback = tick_cb, .name = "alma_pomo" };
    if (esp_timer_create(&ta, &timer) == ESP_OK) {
        esp_timer_start_periodic(timer, (int64_t)TICK_MS * 1000);
    }
    alma_pomodoro_cfg_t cfg = cfg_from_settings();
    ESP_LOGI(TAG, "ready: focus %d break %d long %d (portal)", cfg.focus_min,
             cfg.break_min, cfg.long_break_min);
}

bool alma_pomodoro_console(const char *line)
{
    static const char P[] = "alma_pomodoro";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=open")) {
        alma_pomodoro_open_ui();
    } else if (!strcmp(a, "=close")) {
        alma_pomodoro_close_ui();
    } else if (strcmp(a, "?") != 0) {
        return false;
    }
    taskENTER_CRITICAL(&s_lock);
    alma_pomodoro_state_t state = s_pomo.state;
    bool paused = s_pomo.paused;
    int done = s_pomo.focus_done;
    uint32_t total = s_pomo.total_focus;
    int64_t left = alma_pomodoro_remaining_ms(&s_pomo, now_ms());
    taskEXIT_CRITICAL(&s_lock);
    char count[16];
    fmt_countdown(count, left);
    alma_pomodoro_cfg_t cfg = cfg_from_settings();
    printf("@alma_pomodoro state=%s paused=%s remaining=%s done=%d/%d total=%u focus=%d break=%d long=%d\n",
           alma_pomodoro_state_name(state), paused ? "yes" : "no", count,
           done, ALMA_POMODORO_SESSIONS_PER_SET, (unsigned)total,
           cfg.focus_min, cfg.break_min, cfg.long_break_min);
    fflush(stdout);
    return true;
}
#endif /* ALMA_POMODORO_HOST_TEST */
