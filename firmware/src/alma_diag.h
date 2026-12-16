// Alma remote diagnostics + remote console: pure logic, no ESP-IDF, so it
// can be host-tested (compile with gcc, no -D needed).
//
// Why this exists: the weather fetch (and every other Alma behaviour) used to
// be debuggable only over the Mac Mini's USB serial console. The Muse cloud
// tunnel cannot reach that console, so a silent on-device failure (like the
// weather fetch failing and Alma staying in her normal outfit in 9 C weather)
// was invisible from here. The remote commands live in
// firmware/control/alma_control/ (the SDK's supported product-control hook);
// this file is the allow-list and the status formatting they use.
//
// Safety: alma.console only accepts the exact lines listed in
// alma_diag_parse(). There is no shell, no arbitrary code, no free-form
// command: anything not on the list is refused. The remote side also
// rate-limits accepted console lines (2 s apart). The list is: alma_pet?,
// alma_pet=feed|pet|sleep|wake|outfit:0-6|outfit:auto, alma_weather?|=refresh,
// alma_update?|=check|=install, alma_battery?, alma_sleep?|=sleep|=wake,
// alma_settings?, alma_portal?, alma_ritual?|=goodnight|=wake|=skip,
// alma_spinner?|=open|=close|=spin:RPM|=reset-best,
// alma_intentions?|=open|=close|=breathe|=done|=tick:1..3,
// alma_pomodoro?|=open|=close, alma_location?|=refresh,
// alma_learn?|=open|=close|=done|=level:0..6|=ask:a|b[|c[|d]].
// The ask line is the one place free text crosses: 2-4 answer-option
// labels for the Learn English panel, validated character by
// character in alma_learn_parse_ask() (short, strict whitelist, no
// delimiter injection) before the line is accepted at all. There is
// deliberately no alma_learn start line: a live call (and the
// microphone) is only ever started by a physical tap on the panel.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "alma_pet.h"

// One remote console line, parsed. ALMA_DIAG_NONE means "not on the
// allow-list: refuse it".
typedef enum {
    ALMA_DIAG_NONE,
    ALMA_DIAG_PET_STATUS,      // "alma_pet?"
    ALMA_DIAG_PET_FEED,        // "alma_pet=feed"
    ALMA_DIAG_PET_PET,         // "alma_pet=pet"
    ALMA_DIAG_PET_SLEEP,       // "alma_pet=sleep"
    ALMA_DIAG_PET_WAKE,        // "alma_pet=wake"
    ALMA_DIAG_PET_OUTFIT,      // "alma_pet=outfit:N" (N 0..6) or "=outfit:auto" (-1), in *outfit
    ALMA_DIAG_WEATHER_STATUS,  // "alma_weather?"
    ALMA_DIAG_WEATHER_REFRESH, // "alma_weather=refresh"
    ALMA_DIAG_UPDATE_STATUS,   // "alma_update?"
    ALMA_DIAG_UPDATE_CHECK,    // "alma_update=check"
    ALMA_DIAG_UPDATE_INSTALL,  // "alma_update=install"
    ALMA_DIAG_BATTERY_STATUS,  // "alma_battery?"
    ALMA_DIAG_SLEEP_STATUS,    // "alma_sleep?"
    ALMA_DIAG_SLEEP_SLEEP,     // "alma_sleep=sleep"
    ALMA_DIAG_SLEEP_WAKE,      // "alma_sleep=wake"
    ALMA_DIAG_SETTINGS_STATUS, // "alma_settings?"
    ALMA_DIAG_PORTAL_STATUS,   // "alma_portal?"
    ALMA_DIAG_RITUAL_STATUS,   // "alma_ritual?"
    ALMA_DIAG_RITUAL_GOODNIGHT, // "alma_ritual=goodnight"
    ALMA_DIAG_RITUAL_WAKE,     // "alma_ritual=wake"
    ALMA_DIAG_RITUAL_SKIP,     // "alma_ritual=skip"
    ALMA_DIAG_SPINNER_STATUS,  // "alma_spinner?"
    ALMA_DIAG_SPINNER_OPEN,    // "alma_spinner=open"
    ALMA_DIAG_SPINNER_CLOSE,   // "alma_spinner=close"
    ALMA_DIAG_SPINNER_SPIN,    // "alma_spinner=spin:RPM"
    ALMA_DIAG_SPINNER_RESET,   // "alma_spinner=reset-best"
    ALMA_DIAG_INTENT_STATUS,   // "alma_intentions?"
    ALMA_DIAG_INTENT_OPEN,     // "alma_intentions=open"
    ALMA_DIAG_INTENT_CLOSE,    // "alma_intentions=close"
    ALMA_DIAG_INTENT_BREATHE,  // "alma_intentions=breathe"
    ALMA_DIAG_INTENT_DONE,     // "alma_intentions=done"
    ALMA_DIAG_INTENT_TICK,     // "alma_intentions=tick:1..3"
    ALMA_DIAG_POMODORO_STATUS, // "alma_pomodoro?"
    ALMA_DIAG_POMODORO_OPEN,   // "alma_pomodoro=open"
    ALMA_DIAG_POMODORO_CLOSE,  // "alma_pomodoro=close"
    ALMA_DIAG_LOCATION_STATUS, // "alma_location?"
    ALMA_DIAG_LOCATION_REFRESH,// "alma_location=refresh"
    ALMA_DIAG_LEARN_STATUS,    // "alma_learn?"
    ALMA_DIAG_LEARN_OPEN,      // "alma_learn=open" (panel only, never a call)
    ALMA_DIAG_LEARN_CLOSE,     // "alma_learn=close"
    ALMA_DIAG_LEARN_DONE,      // "alma_learn=done" (a session finished)
    ALMA_DIAG_LEARN_LEVEL,     // "alma_learn=level:N" (N 0..6), in *outfit
    ALMA_DIAG_LEARN_ASK,       // "alma_learn=ask:a|b[|c[|d]]" (labels validated)
    ALMA_DIAG_LEARN_SAY,       // "alma_learn=say:<text>" (text validated)
} alma_diag_action_t;

// The spinner's fastest fling: 180 rad/s, about 1719 RPM. Remote
// "alma_spinner=spin:RPM" accepts 1..1719 and nothing else.
#define ALMA_DIAG_SPINNER_MAX_RPM 1719

// Parse one remote console line. Returns the action, or ALMA_DIAG_NONE.
// *outfit is set only for ALMA_DIAG_PET_OUTFIT (the outfit number),
// ALMA_DIAG_SPINNER_SPIN (the RPM), ALMA_DIAG_INTENT_TICK (the slot)
// and ALMA_DIAG_LEARN_LEVEL (the level). Exact match only: trailing spaces,
// extra words or a different number format are refused.
alma_diag_action_t alma_diag_parse(const char *line, int *outfit);

// Outfit number -> short name ("none", "rain", "sun", "cold", "snow",
// "wind", "night"); out of range -> "none".
const char *alma_diag_outfit_name(int outfit);

// Everything the remote status reply carries, gathered by the caller.
typedef struct {
    const char *version;       // firmware version, e.g. "0.2.5"
    uint32_t uptime_s;
    const char *wifi_ssid;     // "" if unknown
    int wifi_rssi;             // dBm, or 0 if unknown
    uint32_t heap_free;        // bytes, internal heap
    uint32_t heap_largest;     // largest free internal block, bytes
    uint8_t hunger, happy, energy, health;  // 0..100
    const char *mood;          // e.g. "normal"
    bool sleeping;
    const char *stage;         // "Baby" / "Child" / "Teen" / "Adult"
    uint32_t age_min;          // powered-on minutes
    int outfit;                // 0..6
    const char *weather_last;  // last weather fetch result, e.g. "9.1C code 3 wind 7 -> outfit 3"
    int64_t weather_age_s;     // seconds since the last fetch attempt, -1 if never
    int update_state;          // alma_upd_state_t as an int (0 idle .. 5 failed)
    const char *update_msg;    // short update message, e.g. "0.2.5 available"
    int batt_pct;              // -1 = no battery / unknown
    int batt_mv;               // 0 = not measured
    bool batt_charging;
    const char *batt_level;    // "none" / "ok" / "warn" / "low" / "critical"
    const char *portal_url;    // "http://192.168.1.23/" or "" when Wi-Fi is down
    const char *ritual_state;  // "idle" / "winding down" / "sleeping" / "waking", or NULL = idle
    uint32_t spinner_best_rpm; // best fidget spin peak, RPM (0 = none yet)
    bool spinner_open;         // the spinner game is on screen now
    const char *intentions_state; // "idle" / "prompting" / "listening" / "breathing" / "done", or NULL = idle
    int intentions_ticks;      // intentions Muse has ticked (0..3)
    const char *pomodoro_state; // "idle" / "focus" / "break" / "long break", or NULL = idle
    bool pomodoro_paused;      // the Pomodoro phase is paused
    int pomodoro_remaining_s;  // seconds left in the Pomodoro phase (0 = idle)
    int pomodoro_focus_done;   // focus sessions done in this set (0..4)
    const char *location;      // e.g. "Lagos, Portugal 37.10,-8.67 (auto, detected 2h ago)", or NULL
    const char *learn_state;   // "closed" / "modes" / "say" / "ask", or NULL = closed
    const char *learn_level;   // "Auto" / "A1".."C2", or NULL = Auto
    int learn_sessions;        // finished Learn English sessions
    uint32_t learn_ask_seq;    // tap-the-answer: last ask number, 0 = none yet
    const char *learn_ask_options; // "ship|sheep", or NULL/"" = no ask yet
    int learn_answer;          // tapped option index, -1 = none yet
    uint32_t learn_answer_seq; // the ask_seq that was answered, 0 = none
    const char *learn_answer_label; // the tapped label, or NULL/"" = none
} alma_diag_status_t;

// Format the status as compact human-readable text, one fact per line.
// Always NUL-terminates; truncates rather than overflows.
void alma_diag_format_status(char *buf, size_t cap, const alma_diag_status_t *s);

// Copy a location status string dropping any token containing a digit
// (coordinates, ages), keeping town/country words only.
void alma_diag_redact_location(const char *in, char *out, size_t cap);
