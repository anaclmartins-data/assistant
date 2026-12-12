// Alma's Learn English: Portuguese -> English practice from the menu.
//
// Ana reopened this on 2026-12-12 ("a menu option that opens up a
// Portuguese English learning option"). English teaching was Alma's
// original vision, paused 2026-12-08 in favour of friend/assistant
// first; it comes back as an option Ana opens deliberately, never as
// Alma's default behaviour. Outside this panel she is still a friend
// first: no lessons, no quizzes, no correction (prompts updated to
// say exactly that; the tutor behaviour lives in
// prompts/alma-english-learning.md).
//
// The split, stated plainly (checked against the pinned SDK,
// 2026-12-12):
//   - ON ALMA (this module): the menu row, the mode panel, the level
//     selector, the session count, and starting the call. Tapping
//     "Learn English" on the settings menu opens a panel with four
//     modes — Conversation, Pronunciation, Word traps, Listening —
//     plus a level button (Auto / A1..C2, persisted in settings v7)
//     and X to close. Tapping a mode shows the exact phrase to say
//     first, with a Start call button under it.
//   - THE CALL: firmware CAN start a live call — muse_call_start_from()
//     is the same entry point the SDK's own "Live call" menu row uses
//     (CONFIG_MUSE_GADGET_BLE_LIVE_CALL, on by default on this PSRAM
//     board). What firmware CANNOT do is prime the cloud prompt or
//     tell Muse which mode was picked: the BLE live-call command
//     carries a boolean (mg_ble_live_call(bool)) and the "why" string
//     only reaches the device log and the call timeline tag. So the
//     panel shows the phrase ("Alma, let's practise pronunciation")
//     and Ana says it first when the call connects; the cloud prompt
//     keys on that phrase. The firmware hears THAT she is speaking,
//     never WHAT she says — it does not transcribe, quiz, or score.
//     Tap-the-answer exercises are therefore spoken-answer in v1:
//     there is no channel for the cloud to put option labels on this
//     panel (the remote console is an exact-match allow-list, no
//     free text), and faking unlabelled buttons would be worse.
//   - IN MUSE (the cloud; prompts/alma-english-learning.md): the
//     tutor. Level-adaptive (CEFR A1-C2), English as the working
//     language with brief European Portuguese only when she is
//     stuck, gentle recast correction, the Portuguese-specific traps
//     and pronunciation targets, 5-10 minute sessions, recurring
//     mistakes remembered and revisited. At the end of a session
//     Muse sends alma_learn=done over the console: the session
//     count goes up and Alma gets the usual small reward
//     (happiness +3, energy -1, as a good spin / focus session).
//     Muse may also set the level it assessed (alma_learn=level:N).
//     No penalties ever, no streaks, missed days are never mentioned.
//
// Safety: a call is only ever started by a physical tap on the
// panel. The remote/console lines can open/close the panel, set the
// level, and mark a session done — they cannot start a call or open
// the microphone remotely.
//
// The pure part (modes, phrases, level names, menu value, panel
// state machine) is host-tested; the ESP part (LVGL panel, call
// start, settings writes, reward, console) is thin glue over it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_LEARN_REWARD_HAPPY 3     // happiness per finished session (as the spinner)
#define ALMA_LEARN_REWARD_ENERGY -1   // energy cost per finished session (as the spinner)
#define ALMA_LEARN_LEVEL_AUTO 0       // adapt to her; 1..6 = CEFR A1..C2
#define ALMA_LEARN_LEVEL_MAX 6

typedef enum {
    ALMA_LEARN_CONVERSATION = 0,  // free spoken practice, gentle correction
    ALMA_LEARN_PRONUNCIATION,     // sounds Portuguese speakers find hard
    ALMA_LEARN_WORD_TRAPS,        // false friends, prepositions, tenses
    ALMA_LEARN_LISTENING,         // minimal pairs, short sentences
    ALMA_LEARN_MODE_COUNT
} alma_learn_mode_t;

bool alma_learn_mode_valid(int mode);
// "Conversation", "Pronunciation", "Word traps", "Listening";
// "Conversation" for anything invalid (never crash on a bad value).
const char *alma_learn_mode_name(int mode);
// One short line under the mode name on the panel.
const char *alma_learn_mode_hint(int mode);
// The exact phrase the panel shows and Ana says first on the call.
// The cloud prompt (prompts/alma-english-learning.md) keys on these
// words, so they must not drift apart.
const char *alma_learn_mode_phrase(int mode);

// Level: 0 = Auto (adapt), 1..6 = A1..C2. Anything else is invalid.
bool alma_learn_level_valid(int level);
// "Auto", "A1", "A2", "B1", "B2", "C1", "C2"; "Auto" when invalid.
const char *alma_learn_level_name(int level);
// The level button cycles Auto -> A1 -> ... -> C2 -> Auto.
int alma_learn_level_next(int level);
// Menu row value: "" before anything is set, else e.g. "B1, 12
// sessions", "Auto, 3 sessions", "B1", "1 session". Never overflows.
void alma_learn_menu_value(int level, int sessions, char *buf, size_t cap);
// Session count after a finished session (clamped, never negative).
int alma_learn_sessions_after_done(int sessions);

// The panel state machine (pure, host-tested).
typedef enum {
    ALMA_LEARN_CLOSED,  // no panel
    ALMA_LEARN_MODES,   // the four modes + level button
    ALMA_LEARN_SAY,     // the phrase to say + Start call / Back
} alma_learn_state_t;

typedef enum {
    ALMA_LEARN_EV_OPEN,   // menu row / console =open
    ALMA_LEARN_EV_CLOSE,  // X / console =close / sleep button
    ALMA_LEARN_EV_PICK,   // a mode button (ctx->mode)
    ALMA_LEARN_EV_BACK,   // Back from the phrase to the modes
    ALMA_LEARN_EV_START,  // Start call button (physical tap only)
} alma_learn_event_t;

typedef struct {
    bool sleeping;  // pet asleep: the panel does not open
    int mode;       // for EV_PICK: the tapped mode
} alma_learn_ctx_t;

typedef struct {
    alma_learn_state_t state;
    int mode;       // the picked mode (valid in SAY), else -1
} alma_learn_t;

#define ALMA_LEARN_ACT_NONE       0u
#define ALMA_LEARN_ACT_SHOW_MODES (1u << 0)  // build/refresh the modes panel
#define ALMA_LEARN_ACT_SHOW_SAY   (1u << 1)  // build/refresh the phrase panel
#define ALMA_LEARN_ACT_CLOSE      (1u << 2)  // tear the panel down
#define ALMA_LEARN_ACT_START_CALL (1u << 3)  // start the live call (tap only)

typedef uint32_t alma_learn_actions_t;

void alma_learn_init_state(alma_learn_t *s);
// Pure state machine. Updates *s, returns the actions for the caller.
// Opening while asleep does nothing; picking an invalid mode does
// nothing; START only works from the phrase panel.
alma_learn_actions_t alma_learn_step(alma_learn_t *s, alma_learn_event_t ev,
                                     const alma_learn_ctx_t *ctx);

const char *alma_learn_state_name(alma_learn_state_t s);

#ifndef ALMA_LEARN_HOST_TEST
// ESP-IDF part: LVGL panel, call start, settings, reward, console.
// Init MUST run after alma_settings_init() (level + sessions) and
// alma_pet_init() (the reward). The face object is handed over by
// alma_ui_build() so the menu/console can open the panel.
void alma_learn_init(void);
void alma_learn_set_face(void *face);
// Open the modes panel (menu row, console =open). False when there
// is no face yet, she is asleep, or another panel owns the face
// (Pomodoro / spinner / morning intentions).
bool alma_learn_open_ui(void);
// Close the panel from anywhere (X, console =close, Sleep button).
void alma_learn_close_ui(void);
bool alma_learn_is_open(void);
// Menu row value from the persisted level + session count.
void alma_learn_menu_value_now(char *buf, size_t cap);
// Live state for diagnostics/status.
alma_learn_state_t alma_learn_state(void);
int alma_learn_mode(void);      // picked mode, -1 when none
int alma_learn_level(void);     // persisted level, 0 = Auto
int alma_learn_sessions(void);  // persisted finished-session count
// >alma_learn? |=open|=close|=done|=level:0..6. Never starts a call.
bool alma_learn_console(const char *line);
#endif
