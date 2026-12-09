// Alma sleepy and wake rituals.
//
// A goodnight ritual winds her down before light sleep; a wake ritual
// greets Ana when she wakes up. Both are small, skippable, and gentle —
// no nagging, no guilt, no long audio — and both degrade gracefully:
// with no battery fitted (the state today) everything still works on USB
// power, because light sleep and the speaker do not need a cell.
//
// What the firmware can and cannot do here (checked against the pinned
// SDK, 2026-12-09):
//   - Sound: the SDK has a short UI chirp (muse_audio_chirp, 90 ms) and a
//     general PCM write (muse_audio_write, 16 kHz mono). There is NO
//     API for the firmware to make Alma speak a cloud voice line on its
//     own — spoken replies only come from Muse when Ana talks to her.
//     So the ritual's words live ON SCREEN (a short line in the bubble
//     area, via alma_ui_show_line), and the same words are listed in
//     prompts/alma-daily-routine.md so Muse's spoken goodnight/morning
//     matches them. The lullaby is a short ORIGINAL three-note figure
//     (A4-F4-D4, ~0.6 s, quiet), written as PCM through muse_audio_write
//     — not a copyrighted melody, not a recording, just three soft notes.
//   - Face: the wind-down face is the existing sleepy mood + night
//     outfit, via alma_set_look (the avatar already draws half-closed
//     eyes for sleepy). The wake "stretch" is the SDK's happy bounce
//     (muse_state_make_happy) — no new avatar pose was needed.
//   - Sleep itself is unchanged: light sleep (alma_sleep.c), needs
//     paused while asleep, wake on touch/buttons/pickup/remote.
//
// Triggers:
//   goodnight — 3-tap sleep gesture, Sleep button, portal "Put Alma to
//     sleep", console/remote alma_ritual=goodnight (and the existing
//     alma_pet=sleep / alma_sleep=sleep lines, e.g. the Garmin wind-down
//     at 22:00), and the quiet-hours auto-sleep (10 min idle at night).
//     Low-battery sleep deliberately BYPASSES the ritual (alma_sleep_enter
//     directly): when the cell is nearly dead, silence and speed matter
//     more than a lullaby.
//   wake — touch, pickup, Wake button, portal, console/remote
//     alma_ritual=wake (and alma_pet=wake / alma_sleep=wake, e.g. the
//     Garmin morning check at 06:00), and the rested auto-wake (energy
//     back to 100 overnight).
//   skip / interrupt — any tap, pickup or voice during the wind-down
//     cancels it and she stays up. A tap during the wake greeting just
//     lets it finish; she is already awake.
//
// Quiet-hours gating: a pickup at 3 am lights the screen but does NOT
// wake the pet or play a greeting (the existing alma_sleep behaviour) —
// the wake ritual only greets outside quiet hours. The goodnight ritual
// always runs when asked (Ana asked her to sleep); the lullaby is quiet
// and short, and can be turned off in settings.
//
// Gentle wake window (settings wake_start/wake_end, default 06:00-10:00):
// a wake inside the window gets the full morning line with the day's
// weather outfit; a wake outside it gets a short "hey, I'm up" line.
// The window is a time of day, not a date: it wraps midnight like quiet
// hours do, and start == end means "no gentle window".
//
// The pure part (state machine, line picking, lullaby notes) is
// host-tested; the ESP part (task, sound, screen line, sleep/wake calls)
// is thin glue over it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "alma_pet.h"

#define ALMA_RITUAL_WIND_DOWN_MS 3000   // wind-down lasts 3 s, then she sleeps
#define ALMA_RITUAL_WAKE_LINE_SECS 6    // morning line stays on screen 6 s
#define ALMA_RITUAL_GOODNIGHT_LINE_SECS 4

typedef enum {
    ALMA_RITUAL_IDLE,          // awake, no ritual running
    ALMA_RITUAL_WINDING_DOWN,  // goodnight in progress (line + lullaby)
    ALMA_RITUAL_SLEEPING,      // ritual done, pet asleep
    ALMA_RITUAL_WAKING,        // wake greeting in progress
} alma_ritual_state_t;

typedef enum {
    ALMA_RITUAL_EV_GOODNIGHT,
    ALMA_RITUAL_EV_WAKE,
    ALMA_RITUAL_EV_SKIP,        // explicit skip (console / portal)
    ALMA_RITUAL_EV_INTERRUPT,   // tap / pickup / voice during wind-down
    ALMA_RITUAL_EV_WIND_DOWN_DONE,
    ALMA_RITUAL_EV_WAKE_DONE,
} alma_ritual_event_t;

// Everything the pure step function needs to decide. Built by the ESP
// glue from settings + pet + clock; the host test builds it by hand.
typedef struct {
    bool rituals_on;    // settings.rituals_on
    bool lullaby_on;    // settings.lullaby_on
    int volume;         // settings.volume 0..100 (lullaby plays at half this)
    bool quiet_now;     // alma_pet_quiet_hours()
    int hour;           // 0..23, or -1 when the clock is unknown
    int wake_start;     // settings.wake_start
    int wake_end;       // settings.wake_end
    bool pet_sleeping;  // alma_pet_get().sleeping
} alma_ritual_ctx_t;

#define ALMA_RITUAL_ACT_NONE          0u
#define ALMA_RITUAL_ACT_LOOK_SLEEPY   (1u << 0)  // sleepy face + night outfit
#define ALMA_RITUAL_ACT_SHOW_GOODNIGHT (1u << 1) // goodnight line on screen
#define ALMA_RITUAL_ACT_LULLABY       (1u << 2)  // play the lullaby (task)
#define ALMA_RITUAL_ACT_SLEEP         (1u << 3)  // enter light sleep now
#define ALMA_RITUAL_ACT_WAKE          (1u << 4)  // wake screen + pet
#define ALMA_RITUAL_ACT_SHOW_WAKE     (1u << 5)  // morning line on screen
#define ALMA_RITUAL_ACT_WAKE_CHIRP    (1u << 6)  // rising chirp
#define ALMA_RITUAL_ACT_BOUNCE        (1u << 7)  // happy bounce (the "stretch")
#define ALMA_RITUAL_ACT_SCREEN_ONLY   (1u << 8)  // light the screen, pet stays asleep

typedef uint32_t alma_ritual_actions_t;

// Pure state machine, host-tested. Updates *state and returns the actions
// the caller must perform. Never touches hardware.
alma_ritual_actions_t alma_ritual_step(alma_ritual_state_t *state,
                                       alma_ritual_event_t ev,
                                       const alma_ritual_ctx_t *ctx);

// Is this hour inside the gentle-wake window? Wraps midnight; start ==
// end means "no gentle window". Hour -1 (clock unknown) is never gentle.
bool alma_ritual_gentle_wake(int hour, int wake_start, int wake_end);

// The lines. day_index picks the rotation (tm_yday, or 0 when the clock
// is unknown); outfit is the pet's current outfit for the weather bit.
// All are short, warm, playful/cheeky, English — the same words Muse
// says out loud in prompts/alma-daily-routine.md.
void alma_ritual_goodnight_line(int day_index, char *buf, size_t cap);
void alma_ritual_wake_line(int day_index, alma_outfit_t outfit, bool gentle,
                           char *buf, size_t cap);
// The weather half of a morning line, by outfit ("it's chilly — red coat
// and scarf on"). Never invents appointments, messages or tasks.
void alma_ritual_weather_bit(alma_outfit_t outfit, char *buf, size_t cap);

// The lullaby: an original three-note descending figure (A4-F4-D4).
// No copyrighted melody, no recording — three soft sine notes.
typedef struct { int freq_hz; int ms; } alma_ritual_note_t;
#define ALMA_RITUAL_LULLABY_NOTES 3
extern const alma_ritual_note_t alma_ritual_lullaby[ALMA_RITUAL_LULLABY_NOTES];
int alma_ritual_lullaby_total_ms(void);   // 640 ms
// One PCM sample of note `note` at `sample_idx` (16 kHz), amplitude scaled
// by volume_pct (0..100) and halved — the lullaby is always quiet. The
// envelope attacks over 50 ms and decays to silence by the note's end.
int16_t alma_ritual_lullaby_sample(int note, int sample_idx, int volume_pct);

const char *alma_ritual_state_name(alma_ritual_state_t s);

#ifndef ALMA_RITUAL_HOST_TEST
// ESP-IDF part: a small task runs the timed sequences (lullaby, then
// sleep; chirp, then greeting). Triggers are non-blocking and safe from
// any context (UI, console, portal, timer): they post a command and
// return. The screen/pet wake itself happens synchronously in
// alma_ritual_wake, so a pickup lights her up at once; only the greeting
// sound/line runs on the task.
void alma_ritual_init(void);
void alma_ritual_goodnight(const char *reason);  // start the goodnight ritual (or plain sleep if rituals off)
void alma_ritual_wake(const char *reason);       // wake, with greeting outside quiet hours
void alma_ritual_skip(void);                     // cancel a wind-down in progress
bool alma_ritual_winding_down(void);             // true only during the 3 s wind-down
alma_ritual_state_t alma_ritual_state(void);
bool alma_ritual_console(const char *line);      // >alma_ritual? | =goodnight|=wake|=skip
#endif
