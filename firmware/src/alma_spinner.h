// Alma's first game: a fidget spinner.
//
// A three-lobed spinner in Alma's pixel-art colours (light blue lobes,
// dark hub, a pink bow nod), floating in front of her on a transparent
// panel so she stays visible around it. Flick it with a finger and it
// spins with real decay; the faster the flick, the longer it spins.
// A good spin makes her a little happier; the best spin is remembered.
//
// Entry — hold Alma's face (see alma_ui_canvas_event in alma_ui.c):
//   a press held >= 900 ms without moving more than 24 px opens the
//   game. That is a different gesture from the care taps, so it cannot
//   clash with them: LVGL only sends CLICKED for a short press, and
//   alma_ui_tap() runs on CLICKED — a long press never pets, feeds or
//   sleeps her. A drag is a volume swipe (the SDK claims it) or a flick
//   inside the game, and moving more than 24 px vetoes the entry.
//   The game can also be opened from the Spinner row on the settings
//   menu (its value shows the best RPM) and from the console/remote
//   (alma_spinner=open), and closed the same way. It never opens over
//   the Pomodoro panel, and opening it while it is already open is a
//   no-op.
// Exit — the X button on the panel, the Sleep button (which also starts
//   the goodnight ritual), a console/remote =close, 60 s without a
//   flick, or falling asleep (the goodnight ritual closes it, and the
//   game's own timer closes it if she falls asleep any other way, e.g.
//   low-battery sleep). On exit Alma's face is untouched underneath —
//   the panel is deleted and she is right there.
//
// Physics (pure, host-tested): angular velocity in rad/s. A flick sets
// omega (clamped to +/-180 rad/s, ~1719 RPM); while spinning it decays
// exponentially with a 2 s time constant, and stops below 0.5 rad/s.
// While a finger drags, the spinner follows the finger and omega is
// sampled from the finger's angular movement. A tick sounds every 120
// degrees of rotation (one per lobe passing the top).
//
// Reward: a spin that ends with a peak of at least 300 RPM earns
// happiness +3 and costs energy 1, once per spin. Below 300 RPM is a
// nudge, not a spin: no reward, no best. The best spin (peak RPM) is
// kept in NVS and survives reboots. Growth is untouched — still
// powered-on minutes only — and mood is never set directly; it is
// derived from the needs as always, so the reward can only nudge her
// towards excited, never force it.
//
// Sound: a short soft tick (15 ms, 1400 Hz) when a lobe passes, at
// most one per 80 ms, at the volume setting (0 = silent), and only
// when the game sound is on in settings. No spoken lines: as with the
// rituals, firmware cannot make Alma speak on her own.
//
// The pure part (physics, state machine, long-press classifier, best
// update) is host-tested; the ESP part (LVGL panel, tick sound, NVS
// best, reward) is thin glue over it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_SPINNER_MAX_RAD_S 180.0      // ~1719 RPM: the hardest flick we credit
#define ALMA_SPINNER_MIN_FLICK_RAD_S 3.0  // ~29 RPM: below this is a nudge, not a fling
#define ALMA_SPINNER_STOP_RAD_S 0.5       // below this the spinner has stopped
#define ALMA_SPINNER_FRICTION_TAU_S 2.0   // exponential decay time constant
#define ALMA_SPINNER_REWARD_MIN_RPM 300   // a spin must peak at this to earn happiness
#define ALMA_SPINNER_REWARD_HAPPY 3       // happiness gained per qualifying spin
#define ALMA_SPINNER_REWARD_ENERGY -1     // energy cost per qualifying spin
#define ALMA_SPINNER_IDLE_EXIT_MS 60000   // close the game after 60 s without a flick
#define ALMA_SPINNER_LONG_PRESS_MS 900    // hold this long to open the game
#define ALMA_SPINNER_LONG_PRESS_MOVE_PX 24 // ...without moving more than this
#define ALMA_SPINNER_TICK_DEGREES 120.0   // one tick per lobe passing the top
#define ALMA_SPINNER_TICK_MIN_MS 80       // at most one tick sound per 80 ms

typedef enum {
    ALMA_SPINNER_CLOSED,   // no game on screen
    ALMA_SPINNER_OPEN,     // game open, spinner at rest (or being dragged)
    ALMA_SPINNER_SPINNING, // game open, spinner coasting after a fling
} alma_spinner_state_t;

typedef struct {
    alma_spinner_state_t state;
    double angle;           // current angle, radians, [0, 2*pi)
    double omega;           // current angular velocity, rad/s (signed)
    double total_angle;     // signed rotation accumulated this spin, radians
    double peak_omega;      // peak |omega| this spin, rad/s
    double last_tick_total; // total_angle at the last tick
    bool rewarded;          // reward already applied for this spin
    bool dragging;          // a finger is dragging the spinner now
    double drag_angle;      // last finger angle, radians
    int64_t drag_ms;        // timestamp of the last drag sample, ms
    uint32_t best_rpm;      // best peak RPM ever (loaded from NVS)
    uint32_t spins;         // qualifying spins completed since boot
} alma_spinner_t;

// What one step (one timer tick) did. The caller applies the reward /
// best update the ESP glue performs.
typedef struct {
    bool tick;         // a lobe just passed the top: play the tick sound
    bool stopped;      // a spin just ended (omega fell below STOP)
    bool rewarded;     // this spin earned the happiness reward
    bool new_best;     // this spin beat the stored best
    uint32_t best_rpm; // best after this step
} alma_spinner_step_t;

void alma_spinner_init_state(alma_spinner_t *s, uint32_t best_rpm);
// Open / close. Close while spinning discards the spin: no reward, no
// best — only a spin that runs to a stop counts.
bool alma_spinner_open(alma_spinner_t *s);
bool alma_spinner_close(alma_spinner_t *s);
// Start a fling with this angular velocity (rad/s, signed). Clamped to
// +/-MAX. Returns false when closed, or when |omega| is below MIN_FLICK
// (a nudge, not a fling).
bool alma_spinner_fling(alma_spinner_t *s, double omega);
// A finger is down on the spinner at this angle (radians, around the
// hub) at this time (ms). Call on press and on every move while down.
void alma_spinner_drag(alma_spinner_t *s, double angle, int64_t now_ms);
// The finger lifted. Returns the fling velocity to use (0 when the drag
// was too slow to fling); the caller passes it to alma_spinner_fling(),
// or leaves the spinner where the finger left it.
double alma_spinner_drag_end(alma_spinner_t *s, int64_t now_ms);
// Advance the physics by dt_ms. Pure: no hardware, no sound, no NVS.
alma_spinner_step_t alma_spinner_step(alma_spinner_t *s, int dt_ms);
// Peak RPM of this spin so far; RPM of an angular velocity; best update.
int alma_spinner_peak_rpm(const alma_spinner_t *s);
int alma_spinner_rpm(double omega);
uint32_t alma_spinner_best_update(uint32_t best_rpm, uint32_t peak_rpm);
// Angle to draw the spinner at, in degrees [0, 360).
double alma_spinner_draw_degrees(const alma_spinner_t *s);
// Long-press classifier for the entry gesture: held this long, moved
// this far. True only when it really is a hold, not a tap or a drag.
bool alma_spinner_long_press(int64_t held_ms, int moved_px);

const char *alma_spinner_state_name(alma_spinner_state_t s);

#ifndef ALMA_SPINNER_HOST_TEST
// ESP-IDF part: LVGL panel, tick sound, NVS best, reward, console.
// Init MUST run after alma_settings_init() (game on/off + sound) and
// alma_pet_init() (the reward). The face object is handed over by
// alma_ui_build() so the console/remote can open the game too.
void alma_spinner_init(void);
void alma_spinner_set_face(void *face);
bool alma_spinner_open_ui(void);   // open on the stored face (entry/console)
void alma_spinner_close_ui(void);  // close, from anywhere (ritual, sleep, UI)
bool alma_spinner_is_open(void);
uint32_t alma_spinner_best_rpm(void);
bool alma_spinner_console(const char *line); // >alma_spinner? |=open|=close|=spin:RPM|=reset-best
#endif
