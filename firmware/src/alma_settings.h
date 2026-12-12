// Alma settings: the tweaks that used to need a reflash, now in NVS and
// editable from the local web portal (alma_portal.c) instead.
//
// Why a web portal and not BLE: Muse BLE on this SDK is setup-only —
// Wi-Fi credentials and pairing, via the phone app. There is no supported
// BLE characteristic for app settings, and adding one would mean forking
// the SDK's BLE setup flow (muse_ble.c) and the phone app's expectations.
// The portal reuses what already exists: Wi-Fi (already connected), the
// ESP-IDF HTTP server (a standard IDF component, no SDK changes), and NVS.
// It is reachable only on the Wi-Fi Alma is plugged into (LAN-only, no port forwarding,
// no cloud), with an optional 4-digit PIN. BLE provisioning is untouched.
//
// What is stored here (NVS namespace "alma", key "settings", versioned
// blob — the pet blob lives in the same namespace under key "pet"):
//   brightness 10..100, volume 0..100, screen-sleep timeout 0..3600 s
//     — applied through the SDK's own muse_settings_set_*(), which already
//     persist in the SDK's NVS, so these three are mirrors, not a second
//     source of truth. On first boot with no Alma settings yet, they are
//     seeded from the SDK's current values, so nothing Ana already set in
//     Settings is clobbered.
//   quiet_start / quiet_end (hours 0..23, defaults 22 / 7) — the pet's
//     quiet hours, previously hardcoded in alma_pet.c.
//   lat / lon (default unset: 0,0) — the manual weather-location
//     override. No location is assumed anywhere: until Alma detects
//     one (alma_location.c) or Ana sets these, there is no weather
//     location at all and the weather fetch is skipped.
//   outfit_override -1 = automatic (weather), 0..6 = forced outfit.
//   tap_gestures on/off (default on) — the 1-tap pet / 2-tap feed /
//     3-tap sleep gestures on Alma's face. Off leaves the Feed/Sleep
//     buttons working.
//   imu_wake_mg (100..1000, default 350) — pickup sensitivity for sleep
//     wake (alma_sleep.c).
//   pin "" (no PIN, LAN trust only) or exactly 4 digits — the portal PIN.
//     The PIN value is never printed, logged, or included in JSON/status.
//   rituals_on / lullaby_on (defaults on) and wake_start / wake_end
//     (defaults 06:00-10:00) — the sleepy/wake rituals (alma_ritual.c).
//     Version 2 added these four fields, appended after pin so a v1 blob
//     is a prefix of a v2 blob; alma_settings_migrate_v1() upgrades it
//     (v1 blobs predate any release, but the migration is cheap insurance
//     against a settings reset if the foundations ship first).
//   spinner_on / spinner_sound (defaults on) — the fidget spinner game
//     (alma_spinner.c). Version 3 appended these two fields after the
//     ritual fields, so a v2 blob is a prefix of a v3 blob;
//     alma_settings_migrate_v2() upgrades it the same way.
//   intentions_on / breathing_on / journal_on (defaults on) — the
//     morning intentions mind-coach routine (alma_intentions.c).
//     Version 4 appended these three fields after the spinner fields,
//     so a v3 blob is a prefix of a v4 blob;
//     alma_settings_migrate_v3() upgrades it the same way. The
//     gentle-wake window (wake_start/wake_end) is reused as the
//     morning prompt window — no new window fields were needed.
//   pomodoro_focus_min / pomodoro_break_min / pomodoro_long_break_min
//     (defaults 25 / 5 / 15) — the Pomodoro timer session lengths
//     (alma_pomodoro.c). Version 5 appended these three fields after
//     the morning-intentions fields, so a v4 blob is a prefix of a v5
//     blob; alma_settings_migrate_v4() upgrades it the same way.
//   loc_mode / loc_lat / loc_lon / loc_at / loc_city / loc_country —
//     weather location (alma_location.c). Version 6 appended these
//     after the Pomodoro fields, so a v5 blob is a prefix of a v6
//     blob; alma_settings_migrate_v5() upgrades it the same way.
//     loc_mode Auto (default): Alma detects her approximate location
//     from the Wi-Fi network's public IP and the weather follows her;
//     the detected coordinates/city/country/time persist here across
//     reboot. Manual: the lat/lon fields above are the override and
//     win until the mode is set back to Auto. A pre-v6 blob's stored
//     lat/lon are discarded on migration (that era assumed a fixed
//     location; Ana never set coordinates by hand): mode Auto,
//     manual fields unset, nothing detected yet.
//   learn_level / learn_sessions — Learn English (alma_learn.c).
//     Version 7 appended these after the location fields, so a v6
//     blob is a prefix of a v7 blob; alma_settings_migrate_v6()
//     upgrades it the same way, preserving the location fields and
//     any manual override exactly. learn_level 0 = Auto (Alma adapts
//     to Ana), 1..6 = CEFR A1..C2; learn_sessions counts finished
//     practice sessions (Muse reports each one, alma_learn=done).
//
// The pure part (defaults, validation, query-string parsing, JSON, v1..v6
// migration) is host-tested; the NVS load/save/apply part is ESP-only.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_SETTINGS_MAGIC 0xA17E7701u
#define ALMA_SETTINGS_VERSION 7

// The v1 layout (foundations): every field up to and including pin, in
// the same order. A stored v1 blob is magic + version 1 + this struct.
typedef struct {
    int brightness;
    int volume;
    int sleep_timeout_s;
    int quiet_start;
    int quiet_end;
    float lat;
    float lon;
    int outfit_override;
    bool tap_gestures;
    int imu_wake_mg;
    char pin[5];
} alma_settings_v1_t;

typedef struct {
    int brightness;
    int volume;
    int sleep_timeout_s;
    int quiet_start;
    int quiet_end;
    float lat;
    float lon;
    int outfit_override;
    bool tap_gestures;
    int imu_wake_mg;
    char pin[5];
    bool rituals_on;
    bool lullaby_on;
    int wake_start;
    int wake_end;
} alma_settings_v2_t;

typedef struct {
    int brightness;
    int volume;
    int sleep_timeout_s;
    int quiet_start;
    int quiet_end;
    float lat;
    float lon;
    int outfit_override;
    bool tap_gestures;
    int imu_wake_mg;
    char pin[5];
    bool rituals_on;
    bool lullaby_on;
    int wake_start;
    int wake_end;
    bool spinner_on;
    bool spinner_sound;
} alma_settings_v3_t;

typedef struct {
    int brightness;       // 10..100
    int volume;           // 0..100
    int sleep_timeout_s;  // 0 = never, else 1..3600 (SDK screen sleep)
    int quiet_start;      // 0..23, default 22
    int quiet_end;        // 0..23, default 7
    float lat;            // -90..90 manual override, 0 with lon = unset
    float lon;            // -180..180 manual override, 0 with lat = unset
    int outfit_override;  // -1 = automatic, 0..6 = forced outfit
    bool tap_gestures;    // default true
    int imu_wake_mg;      // 100..1000, default 350
    char pin[5];          // "" or exactly 4 digits, never logged
    bool rituals_on;      // default true: goodnight/wake rituals run
    bool lullaby_on;      // default true: lullaby before sleep (quiet)
    int wake_start;       // 0..23, default 6 (gentle-wake window start)
    int wake_end;         // 0..23, default 10 (gentle-wake window end)
    bool spinner_on;      // default true: fidget spinner game available
    bool spinner_sound;   // default true: tick sound while spinning
    bool intentions_on;   // default true: morning intentions prompt after wake
    bool breathing_on;    // default true: 2-minute breathing available
    bool journal_on;      // default true: journal prompt shown with intentions
} alma_settings_v4_t;

typedef struct {
    int brightness;       // 10..100
    int volume;           // 0..100
    int sleep_timeout_s;  // 0 = never, else 1..3600 (SDK screen sleep)
    int quiet_start;      // 0..23, default 22
    int quiet_end;        // 0..23, default 7
    float lat;            // -90..90 manual override, 0 with lon = unset
    float lon;            // -180..180 manual override, 0 with lat = unset
    int outfit_override;  // -1 = automatic, 0..6 = forced outfit
    bool tap_gestures;    // default true
    int imu_wake_mg;      // 100..1000, default 350
    char pin[5];          // "" or exactly 4 digits, never logged
    bool rituals_on;      // default true: goodnight/wake rituals run
    bool lullaby_on;      // default true: lullaby before sleep (quiet)
    int wake_start;       // 0..23, default 6 (gentle-wake window start)
    int wake_end;        // 0..23, default 10 (gentle-wake window end)
    bool spinner_on;      // default true: fidget spinner game available
    bool spinner_sound;   // default true: tick sound while spinning
    bool intentions_on;   // default true: morning intentions prompt after wake
    bool breathing_on;    // default true: 2-minute breathing available
    bool journal_on;      // default true: journal prompt shown with intentions
    int pomodoro_focus_min;       // 5..90, default 25 (focus session)
    int pomodoro_break_min;       // 1..30, default 5 (short break)
    int pomodoro_long_break_min;  // 5..60, default 15 (after 4 focus sessions)
} alma_settings_v5_t;

// Weather location mode (loc_mode below).
#define ALMA_LOC_MODE_AUTO 0    // detect from the Wi-Fi network's public IP
#define ALMA_LOC_MODE_MANUAL 1  // portal lat/lon override wins

typedef struct {
    int brightness;       // 10..100
    int volume;           // 0..100
    int sleep_timeout_s;  // 0 = never, else 1..3600 (SDK screen sleep)
    int quiet_start;      // 0..23, default 22
    int quiet_end;        // 0..23, default 7
    float lat;            // -90..90 manual override, 0 with lon = unset
    float lon;            // -180..180 manual override, 0 with lat = unset
    int outfit_override;  // -1 = automatic, 0..6 = forced outfit
    bool tap_gestures;    // default true
    int imu_wake_mg;      // 100..1000, default 350
    char pin[5];          // "" or exactly 4 digits, never logged
    bool rituals_on;      // default true: goodnight/wake rituals run
    bool lullaby_on;      // default true: lullaby before sleep (quiet)
    int wake_start;       // 0..23, default 6 (gentle-wake window start)
    int wake_end;         // 0..23, default 10 (gentle-wake window end)
    bool spinner_on;      // default true: fidget spinner game available
    bool spinner_sound;   // default true: tick sound while spinning
    bool intentions_on;   // default true: morning intentions prompt after wake
    bool breathing_on;    // default true: 2-minute breathing available
    bool journal_on;      // default true: journal prompt shown with intentions
    int pomodoro_focus_min;       // 5..90, default 25 (focus session)
    int pomodoro_break_min;       // 1..30, default 5 (short break)
    int pomodoro_long_break_min;  // 5..60, default 15 (after 4 focus sessions)
    int loc_mode;         // ALMA_LOC_MODE_*, default Auto
    float loc_lat;        // detected latitude (valid when loc_at/city set)
    float loc_lon;        // detected longitude
    int64_t loc_at;       // epoch seconds of the detection, 0 = never/clock unset
    char loc_city[32];    // detected city, "" = none yet
    char loc_country[32]; // detected country, "" = none yet
} alma_settings_v6_t;

typedef struct {
    int brightness;       // 10..100
    int volume;           // 0..100
    int sleep_timeout_s;  // 0 = never, else 1..3600 (SDK screen sleep)
    int quiet_start;      // 0..23, default 22
    int quiet_end;        // 0..23, default 7
    float lat;            // -90..90 manual override, 0 with lon = unset
    float lon;            // -180..180 manual override, 0 with lat = unset
    int outfit_override;  // -1 = automatic, 0..6 = forced outfit
    bool tap_gestures;    // default true
    int imu_wake_mg;      // 100..1000, default 350
    char pin[5];          // "" or exactly 4 digits, never logged
    bool rituals_on;      // default true: goodnight/wake rituals run
    bool lullaby_on;      // default true: lullaby before sleep (quiet)
    int wake_start;       // 0..23, default 6 (gentle-wake window start)
    int wake_end;         // 0..23, default 10 (gentle-wake window end)
    bool spinner_on;      // default true: fidget spinner game available
    bool spinner_sound;   // default true: tick sound while spinning
    bool intentions_on;    // default true: morning intentions prompt after wake
    bool breathing_on;    // default true: 2-minute breathing available
    bool journal_on;      // default true: journal prompt shown with intentions
    int pomodoro_focus_min;       // 5..90, default 25 (focus session)
    int pomodoro_break_min;       // 1..30, default 5 (short break)
    int pomodoro_long_break_min;  // 5..60, default 15 (after 4 focus sessions)
    int loc_mode;         // ALMA_LOC_MODE_*, default Auto
    float loc_lat;        // detected latitude (valid when loc_at/city set)
    float loc_lon;        // detected longitude
    int64_t loc_at;       // epoch seconds of the detection, 0 = never/clock unset
    char loc_city[32];    // detected city, "" = none yet
    char loc_country[32]; // detected country, "" = none yet
    int learn_level;      // 0 = Auto (adapt), 1..6 = CEFR A1..C2, default Auto
    int learn_sessions;   // finished Learn English sessions, default 0
} alma_settings_t;

// Upgrade a stored v1 blob to v2: v1 fields are kept as-is, the four
// ritual fields take their defaults. Returns false when old is NULL.
bool alma_settings_migrate_v1(const alma_settings_v1_t *old, alma_settings_t *out);
// Upgrade a stored v2 blob to v3: v2 fields are kept as-is, the two
// spinner fields take their defaults. Returns false when old is NULL.
bool alma_settings_migrate_v2(const alma_settings_v2_t *old, alma_settings_t *out);
// Upgrade a stored v3 blob to v4: v3 fields are kept as-is, the three
// morning-intentions fields take their defaults. Returns false when old
// is NULL.
bool alma_settings_migrate_v3(const alma_settings_v3_t *old, alma_settings_t *out);
// Upgrade a stored v4 blob to v5: v4 fields are kept as-is, the three
// Pomodoro lengths take their defaults. Returns false when old is NULL.
bool alma_settings_migrate_v4(const alma_settings_v4_t *old, alma_settings_t *out);
// Upgrade a stored v5 blob to v6: v5 fields are kept as-is, the
// location fields take their defaults (Auto, nothing detected) and
// the stored lat/lon are discarded (pre-v6 firmware assumed a fixed
// location; no place is assumed now). The same rule applies in the
// v1..v4 migrations. Every other value is preserved. False when old
// is NULL.
bool alma_settings_migrate_v5(const alma_settings_v5_t *old, alma_settings_t *out);
// Upgrade a stored v6 blob to v7: every v6 field is kept exactly as
// stored (location fields and any manual override included), the two
// Learn English fields take their defaults (Auto, 0 sessions).
// Returns false when old is NULL.
bool alma_settings_migrate_v6(const alma_settings_v6_t *old, alma_settings_t *out);

void alma_settings_defaults(alma_settings_t *s);
// Strict check for portal/console input: false + a reason in err when any
// field is out of range (quiet_start == quiet_end is rejected: it would
// mean either "always quiet" or "never quiet" depending on who reads it).
bool alma_settings_validate(const alma_settings_t *s, char *err, size_t err_cap);
// Clamp every field into range (for loading a stored blob that predates a
// rule, or was written by an older firmware). Never fails.
void alma_settings_sanitise(alma_settings_t *s);
// Is hour (0..23) inside these settings' quiet hours? start == end means
// "no quiet hours" (the sanitiser never produces that from a validated
// setting, but a hand-edited blob might).
bool alma_settings_quiet_hours(const alma_settings_t *s, int hour);
// Parse a URL query string ("brightness=80&volume=60&...") into *out, which
// must already hold the current settings: only the keys present are
// changed, the rest are kept. Unknown keys are ignored; a present key with
// an out-of-range or unparseable value fails with the field named in err
// and leaves *out untouched. Values are URL-decoded (+ and %XX) before
// parsing. The pin key accepts "" (clear the PIN) or exactly 4 digits.
bool alma_settings_parse_query(const char *query, alma_settings_t *out, char *err, size_t err_cap);
// JSON for GET /api/settings. Never includes the PIN value, only "pin_set".
void alma_settings_to_json(const alma_settings_t *s, char *buf, size_t cap);

#ifndef ALMA_SETTINGS_HOST_TEST
// ESP-IDF part: NVS load/save + applying brightness/volume/sleep timeout
// to the SDK settings. Init MUST run before alma_pet_init() (quiet hours)
// and alma_weather_init() (location).
void alma_settings_init(void);
// Current settings (a copy). Safe before init: returns the defaults.
alma_settings_t alma_settings_get(void);
// Validate, save to NVS and apply. Returns false + reason when invalid;
// on failure the stored settings are unchanged.
bool alma_settings_set(const alma_settings_t *s, char *err, size_t err_cap);
// Serial console: ">alma_settings?" prints the settings (no PIN value).
bool alma_settings_console(const char *line);
#endif
