// Alma's Pomodoro timer: focus / break cycles from the settings menu.
//
// Ana asked for a Pomodoro timer as an option on the menu she already
// uses (the SDK settings home menu, the one with About in it). The
// menu row is added by firmware/patches/0001-alma-update.patch, the
// same way "Check for update" was added to the About page; tapping it
// opens the timer panel on Alma's face and, when no session is
// running, starts the first focus straight away — one tap to start.
//
// The cycle is the classic one: focus, break, focus, break, focus,
// break, focus, long break, then round again until Ana cancels.
// Session lengths come from the settings portal (focus / break /
// long-break minutes, defaults 25/5/15); a length changed in the
// portal applies from the next phase that starts, never mid-phase.
//
// Entry — the Pomodoro row on the settings home menu (the row's value
// shows the countdown while a session runs), or the console/remote
// (alma_pomodoro=open). Exit — the X button on the panel cancels the
// session (no penalty, the set resets), as does console =close.
// Tapping the panel pauses / resumes. The Sleep button, the goodnight
// ritual or falling asleep any other way only closes the panel: the
// timer keeps counting in the background, the menu row keeps showing
// the countdown, and the phase-end chirp still fires with the screen
// dark — that is the point of a timer. Reopening the row brings the
// panel back with the live countdown.
//
// Reward: each completed focus session earns happiness +3 and costs
// energy 1, exactly like a good fidget spin. Cancelling earns nothing
// and costs nothing. Mood is never set directly; it is derived from
// the needs as always, so the reward can only nudge her towards
// excited. The happy bounce at the start of a break is the SDK's
// muse_state_make_happy(), the same one the wake ritual uses.
//
// Sound: the SDK's short UI chirp — rising ("go") when a break starts,
// falling ("done") when a break ends and focus resumes. Gated on the
// volume setting only (0 = silent), like the breathing tone; there is
// no separate Pomodoro sound toggle. Quiet hours do not silence it:
// Ana set the timer, so the chirp is hers to hear; volume is the
// control.
//
// The pure part (state machine, deadline maths, pause/resume, the
// long-break cycle) is host-tested with injected time; the ESP part
// (1 s esp_timer engine, LVGL panel, chirp, reward, console) is thin
// glue over it. The engine is an esp_timer, not an LVGL timer, so the
// countdown and the chirp survive the screen dimming or sleeping.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_POMODORO_SESSIONS_PER_SET 4   // focus sessions before the long break
#define ALMA_POMODORO_REWARD_HAPPY 3       // happiness per completed focus (as the spinner)
#define ALMA_POMODORO_REWARD_ENERGY -1     // energy cost per completed focus (as the spinner)

typedef enum {
    ALMA_POMODORO_IDLE,        // no session running
    ALMA_POMODORO_FOCUS,       // a focus phase (running or paused)
    ALMA_POMODORO_BREAK,       // a short break
    ALMA_POMODORO_LONG_BREAK,  // the long break after a full set
} alma_pomodoro_state_t;

// Session lengths in minutes, from the settings portal. The settings
// layer enforces the real ranges (focus 5..90, break 1..30, long
// break 5..60); the machine only clamps to >= 1 so a bad config can
// never spin the cascade loop forever.
typedef struct {
    int focus_min;
    int break_min;
    int long_break_min;
} alma_pomodoro_cfg_t;

typedef struct {
    alma_pomodoro_state_t state;
    bool paused;
    int64_t deadline_ms;   // when the current phase ends (running only)
    int64_t remaining_ms;  // time left in the phase (paused; else derived)
    int focus_done;        // focus sessions completed in this set, 0..4
    uint32_t total_focus;  // focus sessions completed since boot
} alma_pomodoro_t;

// What one step (one engine tick) did. The caller applies the reward /
// chirp / bounce the ESP glue performs. focus_completed can exceed 1
// when a step jumps far forward (the chip slept through whole phases):
// the machine cascades through every deadline it crossed, so the
// schedule never drifts and no completed focus goes unrewarded.
typedef struct {
    int focus_completed;    // focus phases that ended in this step
    bool entered_break;     // a short break began and is the current phase
    bool entered_long_break; // the long break began and is the current phase
    bool entered_focus;     // a focus phase began and is the current phase
} alma_pomodoro_events_t;

void alma_pomodoro_init_state(alma_pomodoro_t *p);
// Start a session: IDLE -> FOCUS with the configured focus length.
// Returns false when a session is already running (or paused).
bool alma_pomodoro_start(alma_pomodoro_t *p, int64_t now_ms, alma_pomodoro_cfg_t cfg);
// Pause / resume the current phase. Pause freezes the remaining time;
// resume re-arms the deadline from it. False when idle or already in
// the requested state.
bool alma_pomodoro_pause(alma_pomodoro_t *p, int64_t now_ms);
bool alma_pomodoro_resume(alma_pomodoro_t *p, int64_t now_ms);
// Cancel the session: back to IDLE, the set resets, no reward and no
// penalty. False when already idle.
bool alma_pomodoro_cancel(alma_pomodoro_t *p);
// Advance to now_ms, crossing as many phase deadlines as have passed.
// Pure: no hardware, no sound, no reward — the events say what the
// caller should do. A paused or idle timer never transitions.
alma_pomodoro_events_t alma_pomodoro_step(alma_pomodoro_t *p, int64_t now_ms,
                                          alma_pomodoro_cfg_t cfg);
// Milliseconds left in the current phase (0 when idle). Never negative.
int64_t alma_pomodoro_remaining_ms(const alma_pomodoro_t *p, int64_t now_ms);
// Clamp a config to sane minimums (>= 1 minute each).
alma_pomodoro_cfg_t alma_pomodoro_cfg_sanitise(alma_pomodoro_cfg_t cfg);

const char *alma_pomodoro_state_name(alma_pomodoro_state_t s);

#ifndef ALMA_POMODORO_HOST_TEST
// ESP-IDF part: esp_timer engine, LVGL panel, chirp, reward, console.
// Init MUST run after alma_settings_init() (lengths + volume) and
// alma_pet_init() (the reward). The face object is handed over by
// alma_ui_build() so the menu/console can open the panel.
void alma_pomodoro_init(void);
void alma_pomodoro_set_face(void *face);
// Open the timer panel on the face; starts a focus session first when
// idle (the menu row and console =open). False when there is no face yet.
bool alma_pomodoro_open_ui(void);
// Cancel the session and close the panel (the X button, console =close).
void alma_pomodoro_close_ui(void);
// Close only the panel; the timer keeps counting (Sleep button, she
// fell asleep). The menu row still shows the countdown.
void alma_pomodoro_close_panel_ui(void);
bool alma_pomodoro_is_open(void);     // the panel is on screen
bool alma_pomodoro_is_running(void);  // a session is active (not idle)
// Menu row value: "" when idle, else the countdown ("24:31" focus,
// "break 4:12", "long 14:12", "paused 24:31").
void alma_pomodoro_menu_value(char *buf, size_t cap);
// Live state for diagnostics/status.
alma_pomodoro_state_t alma_pomodoro_state(void);
bool alma_pomodoro_paused(void);
int alma_pomodoro_remaining_s(void);  // seconds left in the phase, 0 when idle
int alma_pomodoro_focus_done(void);   // focus sessions done in this set, 0..4
bool alma_pomodoro_console(const char *line); // >alma_pomodoro? |=open|=close
#endif
