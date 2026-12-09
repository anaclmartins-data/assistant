// Alma morning intentions — the mind-coach routine, on Alma herself.
//
// Ana asked (2026-12-09) for Alma as a mind coach for meditation and
// journaling, which she tries to keep up but can't. The morning part is
// a 5-minute-planner style check-in: in the morning of that day, Ana
// plans her day by voice — her top 3 intentions — and it lands on
// Google Calendar.
//
// The split, stated plainly (checked against the pinned SDK, 2026-12-09):
//   - ON ALMA (this module): the prompt, the on-screen list, the
//     2-minute breathing timer. Alma shows the prompt after her wake
//     greeting (inside the gentle-wake window), Ana talks to her
//     through the NORMAL voice path (push-to-talk; the firmware does
//     not transcribe speech and has no speech pipeline of its own),
//     and Alma shows a tick per intention as Muse confirms it.
//   - IN MUSE (the cloud; prompts/alma-daily-routine.md): Muse hears
//     the intentions, repeats them back, creates the Google Calendar
//     focus blocks for that day, and sends alma_intentions=tick:N /
//     =done back to the device over alma.console (the same remote path
//     the Garmin checks already use for wake/pet/sleep). Google
//     Calendar is connected to Muse, NOT to Alma's firmware: Alma
//     cannot read or write the calendar herself, and this module never
//     pretends otherwise. No calendar API, no token, no credential is
//     anywhere in this firmware.
//   - The 06:00 chat cron alma-morning-intentions is the stopgap until
//     this firmware version is installed. It is NOT changed or deleted
//     here.
//
// What the firmware can and cannot do here:
//   - Sound: the breathing tones are short soft sine notes through
//     muse_audio_write, like the lullaby and the spinner tick. There
//     is NO API for firmware to make Alma speak a cloud voice line on
//     its own — spoken replies only come from Muse when Ana talks to
//     her. So the intentions words live ON SCREEN as prompts and ticks,
//     and Muse says them out loud (prompts updated to match).
//   - Voice: the pet's 5 s poll already notices LISTENING/SPEAKING
//     (alma_pet.c poll_cb). That is how the firmware knows Ana is
//     talking: PROMPTING -> LISTENING. It hears THAT she is speaking,
//     never WHAT she says.
//   - Face: no new avatar pose. The breathing visual is a circle on
//     the intentions panel that grows and shrinks with the breath.
//
// Kind about missed days: there are no streaks anywhere in this
// feature. If Ana does not speak, the prompt closes quietly after
// 10 minutes; if she misses a day, tomorrow's prompt comes back
// exactly the same, with no mention of the miss. Growth is untouched
// (powered-on minutes only), needs/mood are untouched, no tutoring.
//
// The pure part (state machine, breathing, lines) is host-tested; the
// ESP part (LVGL panel, tones, NVS day, console, portal buttons) is
// thin glue over it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_INTENT_MAX_SLOTS 3
#define ALMA_INTENT_IDLE_MS 600000        // prompt closes quietly after 10 min with no voice
#define ALMA_INTENT_DONE_SECS 6           // "done" confirmation stays on screen 6 s
#define ALMA_BREATH_TOTAL_MS 120000       // 2-minute breathing: 15 cycles of 8 s
#define ALMA_BREATH_IN_MS 4000            // breathe in 4 s...
#define ALMA_BREATH_OUT_MS 4000           // ...breathe out 4 s
#define ALMA_BREATH_TONE_IN_HZ 440        // soft tone when a breath in starts
#define ALMA_BREATH_TONE_OUT_HZ 330       // soft tone when a breath out starts
#define ALMA_BREATH_TONE_MS 200

typedef enum {
    ALMA_INTENT_IDLE,       // nothing on screen
    ALMA_INTENT_PROMPTING,  // prompt on screen, waiting for Ana to speak
    ALMA_INTENT_LISTENING,  // Ana is speaking (voice activity seen)
    ALMA_INTENT_BREATHING,  // 2-minute breathing running
    ALMA_INTENT_DONE,       // intentions captured + on the calendar
} alma_intentions_state_t;

typedef enum {
    ALMA_INTENT_EV_OPEN,         // wake greeting done / portal / console
    ALMA_INTENT_EV_VOICE,        // voice activity (LISTENING/SPEAKING poll)
    ALMA_INTENT_EV_TICK,         // Muse confirmed one intention (slot in ctx->tick_slot)
    ALMA_INTENT_EV_DONE,         // Muse confirmed all are on the calendar
    ALMA_INTENT_EV_BREATHE,      // start the 2-minute breathing
    ALMA_INTENT_EV_BREATH_DONE,  // breathing finished its 120 s
    ALMA_INTENT_EV_CLOSE,        // explicit close (X / console / portal / sleep)
    ALMA_INTENT_EV_TIMEOUT,      // 10 min with no voice: close quietly
    ALMA_INTENT_EV_SLEEP,        // she fell asleep: close
} alma_intentions_event_t;

// Everything the pure step function needs. Built by the ESP glue from
// settings + clock; the host test builds it by hand.
typedef struct {
    bool intentions_on;   // settings.intentions_on
    bool breathing_on;    // settings.breathing_on
    bool journal_on;      // settings.journal_on (only changes the prompt shown)
    int hour;             // 0..23, or -1 when the clock is unknown
    bool gentle;          // inside the gentle-wake window (06:00-10:00)
    bool prompted_today;  // already prompted today (NVS): once a day only
    bool sleeping;        // pet asleep
    int tick_slot;        // for EV_TICK: 1..3, else ignored
} alma_intentions_ctx_t;

// The pure state, kept by the caller (the ESP glue keeps one static).
typedef struct {
    alma_intentions_state_t state;
    bool tick[ALMA_INTENT_MAX_SLOTS];   // one per intention, as Muse confirms
    int ticks;                           // how many are ticked (0..3)
    bool from_prompt;                    // breathing started from the prompt (not on its own)
} alma_intentions_t;

#define ALMA_INTENT_ACT_NONE        0u
#define ALMA_INTENT_ACT_SHOW_PROMPT (1u << 0)  // open the panel, show the prompt
#define ALMA_INTENT_ACT_SHOW_JOURNAL (1u << 1) // show the journal prompt too
#define ALMA_INTENT_ACT_LISTENING   (1u << 2)  // show "listening…" (voice heard)
#define ALMA_INTENT_ACT_TICK_SLOT   (1u << 3)  // tick one slot (ctx->tick_slot)
#define ALMA_INTENT_ACT_SHOW_DONE   (1u << 4)  // "done — it's on your calendar"
#define ALMA_INTENT_ACT_START_BREATH (1u << 5) // switch the panel to breathing
#define ALMA_INTENT_ACT_STOP_BREATH (1u << 6)  // stop the breathing timer
#define ALMA_INTENT_ACT_CLOSE       (1u << 7)  // close the panel, back to idle

typedef uint32_t alma_intentions_actions_t;

void alma_intentions_init_state(alma_intentions_t *s);
// Pure state machine, host-tested. Updates *s and returns the actions
// the caller must perform. Never touches hardware.
alma_intentions_actions_t alma_intentions_step(alma_intentions_t *s,
                                              alma_intentions_event_t ev,
                                              const alma_intentions_ctx_t *ctx);

// The lines. day_index picks the rotation (tm_yday, or 0 when the clock
// is unknown). Short, warm, playful/cheeky, English — the same words
// Muse says out loud in prompts/alma-daily-routine.md.
void alma_intentions_prompt_line(int day_index, char *buf, size_t cap);
void alma_intentions_journal_line(int day_index, char *buf, size_t cap);
extern const char alma_intentions_done_line[];   // "Done — it's on your calendar. Let's do today."

// The 2-minute breathing. One cycle is 4 s in, 4 s out; 15 cycles.
// Pure: step by dt_ms, read phase/scale/tone/done from the result.
typedef struct {
    int elapsed_ms;   // 0..120000
    int phase;        // 0 = breathe in, 1 = breathe out
} alma_breath_t;

typedef struct {
    bool phase_changed;  // a new breath just started: play its tone
    bool done;           // 120 s are up
    int phase;           // 0 = in, 1 = out
    double scale;        // circle size, 0.55 (empty) .. 1.0 (full breath)
    int secs_left;       // whole seconds remaining, 120..0
    int tone_hz;         // 440 (in) / 330 (out) when phase_changed, else 0
} alma_breath_step_t;

void alma_breath_init(alma_breath_t *b);
alma_breath_step_t alma_breath_step(alma_breath_t *b, int dt_ms);

const char *alma_intentions_state_name(alma_intentions_state_t s);

#ifndef ALMA_INTENTIONS_HOST_TEST
// ESP-IDF part: LVGL panel, breathing tones, NVS day, console, portal.
// Init MUST run after alma_settings_init() and alma_pet_init().
// The panel is built on the LVGL task (lv_async_call, like the spinner);
// open/close/note_voice are safe from any task.
void alma_intentions_init(void);
// Called by the wake ritual after the morning greeting, with gentle =
// inside the gentle-wake window. Opens the prompt once a day, only
// when intentions are on and she is awake. Safe to call any time.
void alma_intentions_on_wake(bool gentle);
// Called by the pet's voice poll when Ana is talking to her
// (LISTENING/SPEAKING). Moves PROMPTING -> LISTENING; harmless otherwise.
void alma_intentions_note_voice(void);
bool alma_intentions_open_ui(void);    // open the prompt panel (portal/console)
void alma_intentions_close_ui(void);   // close it, from anywhere
void alma_intentions_breathe_ui(void); // open the panel straight into breathing
bool alma_intentions_is_open(void);
alma_intentions_state_t alma_intentions_state(void);
int alma_intentions_ticks(void);        // how many intentions Muse has ticked (0..3)
bool alma_intentions_console(const char *line); // >alma_intentions? |=open|=close|=breathe|=done|=tick:1..3
#endif
