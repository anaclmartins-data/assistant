// Host test for Alma settings (alma_settings.c): defaults, validation,
// quiet-hours windows, query-string parsing, and JSON output (which must
// never include the PIN value). Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_SETTINGS_HOST_TEST -I firmware/src firmware/src/alma_settings.c tests/alma_settings_test.c -o /tmp/alma_settings_test && /tmp/alma_settings_test
#define ALMA_SETTINGS_HOST_TEST
#include "alma_settings.c"

#include <stdio.h>
#include <string.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void)
{
    char err[96];

    // --- defaults match the current behaviour (nothing changes on upgrade).
    alma_settings_t d;
    alma_settings_defaults(&d);
    CHECK(d.brightness == 100, "default brightness 100 (SDK default)");
    CHECK(d.volume == 50, "default volume 50");
    CHECK(d.sleep_timeout_s == 120, "default screen sleep 120s (SDK default)");
    CHECK(d.quiet_start == 22 && d.quiet_end == 7, "default quiet hours 22-07");
    CHECK(d.lat == 0.0f && d.lon == 0.0f, "default manual location unset (no place assumed)");
    CHECK(d.outfit_override == -1, "default outfit automatic");
    CHECK(d.tap_gestures, "default tap gestures on");
    CHECK(d.imu_wake_mg == 350, "default pickup sensitivity 350mg");
    CHECK(d.pin[0] == '\0', "default no PIN");
    CHECK(d.rituals_on, "default rituals on");
    CHECK(d.lullaby_on, "default lullaby on");
    CHECK(d.wake_start == 6 && d.wake_end == 10, "default gentle wake 06-10");
    CHECK(d.spinner_on, "default spinner on");
    CHECK(d.spinner_sound, "default spinner sound on");
    CHECK(d.intentions_on, "default morning intentions on");
    CHECK(d.breathing_on, "default breathing on");
    CHECK(d.journal_on, "default journal prompt on");
    CHECK(alma_settings_validate(&d, err, sizeof(err)), "defaults validate");

    // --- v1 migration: v1 fields kept, ritual fields take defaults.
    alma_settings_v1_t old1;
    memset(&old1, 0, sizeof(old1));
    old1.brightness = 80; old1.volume = 60; old1.sleep_timeout_s = 300;
    old1.quiet_start = 23; old1.quiet_end = 6; old1.lat = 52.0f; old1.lon = 0.1f;
    old1.outfit_override = 3; old1.tap_gestures = false; old1.imu_wake_mg = 200;
    snprintf(old1.pin, sizeof(old1.pin), "1234");
    alma_settings_t mig;
    CHECK(alma_settings_migrate_v1(&old1, &mig), "v1 migration succeeds");
    CHECK(mig.brightness == 80 && mig.volume == 60 && mig.sleep_timeout_s == 300,
          "v1 migration keeps brightness/volume/timeout");
    CHECK(mig.quiet_start == 23 && mig.quiet_end == 6, "v1 migration keeps quiet hours");
    CHECK(mig.outfit_override == 3, "v1 migration keeps outfit");
    CHECK(mig.loc_mode == ALMA_LOC_MODE_AUTO && mig.lat == 0.0f && mig.lon == 0.0f,
          "v1 stored lat/lon discarded: auto + unset");
    CHECK(!mig.tap_gestures && mig.imu_wake_mg == 200, "v1 migration keeps taps/sensitivity");
    CHECK(strcmp(mig.pin, "1234") == 0, "v1 migration keeps the PIN");
    CHECK(mig.rituals_on && mig.lullaby_on && mig.wake_start == 6 && mig.wake_end == 10,
          "v1 migration gives ritual fields their defaults");
    CHECK(mig.spinner_on && mig.spinner_sound,
          "v1 migration gives spinner fields their defaults");
    CHECK(mig.intentions_on && mig.breathing_on && mig.journal_on,
          "v1 migration gives intentions fields their defaults");
    CHECK(alma_settings_validate(&mig, err, sizeof(err)), "migrated settings validate");
    CHECK(!alma_settings_migrate_v1(NULL, &mig), "v1 migration rejects NULL");

    // --- v2 migration: v2 fields kept, spinner fields take defaults.
    alma_settings_v2_t old2;
    memset(&old2, 0, sizeof(old2));
    old2.brightness = 90; old2.volume = 40; old2.sleep_timeout_s = 60;
    old2.quiet_start = 21; old2.quiet_end = 8; old2.lat = 51.0f; old2.lon = -0.2f;
    old2.outfit_override = 1; old2.tap_gestures = true; old2.imu_wake_mg = 500;
    snprintf(old2.pin, sizeof(old2.pin), "9876");
    old2.rituals_on = false; old2.lullaby_on = false; old2.wake_start = 7; old2.wake_end = 9;
    alma_settings_t mig2;
    CHECK(alma_settings_migrate_v2(&old2, &mig2), "v2 migration succeeds");
    CHECK(mig2.brightness == 90 && mig2.volume == 40, "v2 migration keeps brightness/volume");
    CHECK(!mig2.rituals_on && !mig2.lullaby_on && mig2.wake_start == 7 && mig2.wake_end == 9,
          "v2 migration keeps ritual fields");
    CHECK(strcmp(mig2.pin, "9876") == 0, "v2 migration keeps the PIN");
    CHECK(mig2.spinner_on && mig2.spinner_sound,
          "v2 migration gives spinner fields their defaults");
    CHECK(mig2.intentions_on && mig2.breathing_on && mig2.journal_on,
          "v2 migration gives intentions fields their defaults");
    CHECK(alma_settings_validate(&mig2, err, sizeof(err)), "v2-migrated settings validate");
    CHECK(!alma_settings_migrate_v2(NULL, &mig2), "v2 migration rejects NULL");

    // --- v3 migration: v3 fields kept, intentions fields take defaults.
    alma_settings_v3_t old3;
    memset(&old3, 0, sizeof(old3));
    old3.brightness = 70; old3.volume = 30; old3.sleep_timeout_s = 120;
    old3.quiet_start = 22; old3.quiet_end = 7; old3.lat = 51.5f; old3.lon = -0.12f;
    old3.outfit_override = 0; old3.tap_gestures = true; old3.imu_wake_mg = 350;
    snprintf(old3.pin, sizeof(old3.pin), "0000");
    old3.rituals_on = true; old3.lullaby_on = true; old3.wake_start = 6; old3.wake_end = 10;
    old3.spinner_on = false; old3.spinner_sound = false;
    alma_settings_t mig3;
    CHECK(alma_settings_migrate_v3(&old3, &mig3), "v3 migration succeeds");
    CHECK(mig3.brightness == 70 && mig3.volume == 30, "v3 migration keeps brightness/volume");
    CHECK(!mig3.spinner_on && !mig3.spinner_sound, "v3 migration keeps spinner fields");
    CHECK(strcmp(mig3.pin, "0000") == 0, "v3 migration keeps the PIN");
    CHECK(mig3.intentions_on && mig3.breathing_on && mig3.journal_on,
          "v3 migration gives intentions fields their defaults");
    CHECK(alma_settings_validate(&mig3, err, sizeof(err)), "v3-migrated settings validate");
    CHECK(!alma_settings_migrate_v3(NULL, &mig3), "v3 migration rejects NULL");

    // --- quiet hours: overnight window wraps midnight; day window does not.
    CHECK(alma_settings_quiet_hours(&d, 22), "22:00 is quiet");
    CHECK(alma_settings_quiet_hours(&d, 23), "23:00 is quiet");
    CHECK(alma_settings_quiet_hours(&d, 0), "00:00 is quiet");
    CHECK(alma_settings_quiet_hours(&d, 6), "06:00 is quiet");
    CHECK(!alma_settings_quiet_hours(&d, 7), "07:00 is not quiet");
    CHECK(!alma_settings_quiet_hours(&d, 12), "12:00 is not quiet");
    CHECK(!alma_settings_quiet_hours(&d, 21), "21:00 is not quiet");
    alma_settings_t day = d;
    day.quiet_start = 9; day.quiet_end = 17;
    CHECK(alma_settings_quiet_hours(&day, 9), "day window 09:00 is quiet");
    CHECK(alma_settings_quiet_hours(&day, 16), "day window 16:00 is quiet");
    CHECK(!alma_settings_quiet_hours(&day, 17), "day window 17:00 is not quiet");
    CHECK(!alma_settings_quiet_hours(&day, 8), "day window 08:00 is not quiet");
    CHECK(!alma_settings_quiet_hours(&day, 22), "day window 22:00 is not quiet");
    day.quiet_start = 7; day.quiet_end = 7;
    CHECK(!alma_settings_quiet_hours(&day, 12), "start == end means no quiet hours");

    // --- validation rejects out-of-range values, naming the field.
    alma_settings_t bad = d;
    bad.brightness = 9;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)) && strstr(err, "brightness"), "brightness 9 rejected");
    bad = d; bad.brightness = 101;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "brightness 101 rejected");
    bad = d; bad.volume = -1;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "volume -1 rejected");
    bad = d; bad.sleep_timeout_s = 3601;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "sleep timeout 3601 rejected");
    bad = d; bad.quiet_start = 24;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "quiet_start 24 rejected");
    bad = d; bad.quiet_start = 7; bad.quiet_end = 7;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "quiet start == end rejected");
    bad = d; bad.lat = 91;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "lat 91 rejected");
    bad = d; bad.lon = -181;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "lon -181 rejected");
    bad = d; bad.outfit_override = 7;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "outfit 7 rejected");
    bad = d; bad.outfit_override = -2;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "outfit -2 rejected");
    bad = d; bad.imu_wake_mg = 99;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "imu_wake_mg 99 rejected");
    bad = d; bad.imu_wake_mg = 1001;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "imu_wake_mg 1001 rejected");
    bad = d; bad.wake_start = 24;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "wake_start 24 rejected");
    bad = d; bad.wake_end = -1;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "wake_end -1 rejected");
    bad = d; bad.wake_start = 8; bad.wake_end = 8;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "wake start == end rejected");
    bad = d; snprintf(bad.pin, sizeof(bad.pin), "123");
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "3-digit PIN rejected");
    bad = d; snprintf(bad.pin, sizeof(bad.pin), "12a4");
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "non-digit PIN rejected");
    bad = d; snprintf(bad.pin, sizeof(bad.pin), "1234");
    CHECK(alma_settings_validate(&bad, err, sizeof(err)), "4-digit PIN accepted");

    // --- sanitise clamps instead of failing (for loading old blobs).
    alma_settings_t s = d;
    s.brightness = 500; s.volume = -20; s.lat = 999; s.imu_wake_mg = 5;
    s.wake_start = 99; s.wake_end = 99;
    snprintf(s.pin, sizeof(s.pin), "12");
    alma_settings_sanitise(&s);
    CHECK(s.brightness == 100 && s.volume == 0, "sanitise clamps brightness/volume");
    CHECK(s.lat == 0.0f && s.lon == 0.0f, "sanitise resets bad lat/lon pair to unset");
    CHECK(s.imu_wake_mg == 100, "sanitise clamps sensitivity to 100");
    CHECK(s.wake_start == 6 && s.wake_end == 10, "sanitise resets bad wake window to 06-10");
    CHECK(s.pin[0] == '\0', "sanitise clears a bad PIN");

    // --- query parsing: only present keys change; bad values fail atomically.
    alma_settings_t q = d;
    CHECK(alma_settings_parse_query("brightness=80&volume=60", &q, err, sizeof(err))
          && q.brightness == 80 && q.volume == 60, "query sets brightness and volume");
    CHECK(q.quiet_start == 22, "query leaves untouched keys alone");
    q = d;
    CHECK(alma_settings_parse_query("lat=51.5074&lon=-0.1278&outfit=3", &q, err, sizeof(err))
          && q.lat > 51.5f && q.lat < 51.51f && q.outfit_override == 3, "query sets lat/lon/outfit");
    q = d;
    CHECK(alma_settings_parse_query("tap_gestures=off&imu_wake_mg=200&quiet_start=23&quiet_end=6", &q, err, sizeof(err))
          && !q.tap_gestures && q.imu_wake_mg == 200 && q.quiet_start == 23 && q.quiet_end == 6,
          "query sets taps/sensitivity/quiet hours");
    q = d;
    CHECK(alma_settings_parse_query("rituals=off&lullaby=off&wake_start=7&wake_end=9", &q, err, sizeof(err))
          && !q.rituals_on && !q.lullaby_on && q.wake_start == 7 && q.wake_end == 9,
          "query sets rituals/lullaby/wake window");
    q = d;
    CHECK(alma_settings_parse_query("spinner=off&spinner_sound=off", &q, err, sizeof(err))
          && !q.spinner_on && !q.spinner_sound,
          "query sets spinner/spinner_sound off");
    q = d;
    CHECK(alma_settings_parse_query("spinner=on&spinner_sound=on", &q, err, sizeof(err))
          && q.spinner_on && q.spinner_sound,
          "query sets spinner/spinner_sound on");
    q = d;
    CHECK(alma_settings_parse_query("intentions=off&breathing=off&journal=off", &q, err, sizeof(err))
          && !q.intentions_on && !q.breathing_on && !q.journal_on,
          "query sets intentions/breathing/journal off");
    q = d;
    CHECK(alma_settings_parse_query("intentions=on&breathing=on&journal=on", &q, err, sizeof(err))
          && q.intentions_on && q.breathing_on && q.journal_on,
          "query sets intentions/breathing/journal on");
    q = d;
    CHECK(!alma_settings_parse_query("intentions=maybe", &q, err, sizeof(err)) && q.intentions_on,
          "bad intentions value rejected, settings unchanged");
    q = d;
    CHECK(!alma_settings_parse_query("spinner=maybe", &q, err, sizeof(err)) && q.spinner_on,
          "bad spinner value rejected, settings unchanged");
    q = d;
    CHECK(!alma_settings_parse_query("rituals=maybe", &q, err, sizeof(err)) && q.rituals_on,
          "bad rituals value rejected, settings unchanged");
    q = d;
    CHECK(!alma_settings_parse_query("wake_start=8&wake_end=8", &q, err, sizeof(err))
          && q.wake_start == 6 && q.wake_end == 10,
          "equal wake window rejected, settings unchanged");
    q = d;
    CHECK(alma_settings_parse_query("pin=1234", &q, err, sizeof(err)) && strcmp(q.pin, "1234") == 0,
          "query sets a PIN");
    q = d;
    CHECK(alma_settings_parse_query("pin=", &q, err, sizeof(err)) && q.pin[0] == '\0',
          "empty pin value clears the PIN");
    q = d;
    CHECK(alma_settings_parse_query("brightness=80&volume=999", &q, err, sizeof(err)) == false
          && q.brightness == 100 && q.volume == 50,
          "one bad value rejects the whole query and changes nothing");
    q = d;
    CHECK(!alma_settings_parse_query("brightness=abc", &q, err, sizeof(err)) && q.brightness == 100,
          "non-numeric brightness rejected");
    q = d;
    CHECK(!alma_settings_parse_query("brightness", &q, err, sizeof(err)), "key without '=' rejected");
    q = d;
    CHECK(alma_settings_parse_query("future_key=1&brightness=70", &q, err, sizeof(err)) && q.brightness == 70,
          "unknown keys are ignored");
    q = d;
    CHECK(alma_settings_parse_query("", &q, err, sizeof(err)) && q.brightness == 100,
          "empty query changes nothing");
    q = d;
    CHECK(alma_settings_parse_query("lat=51%2E5", &q, err, sizeof(err)) && q.lat > 51.4f && q.lat < 51.6f,
          "URL-decoded values parse (%%2E)");

    // --- location (v6): defaults, migration, validation, query.
    CHECK(d.loc_mode == ALMA_LOC_MODE_AUTO, "default location mode auto");
    CHECK(d.loc_at == 0 && d.loc_city[0] == '\0', "default nothing detected yet");
    alma_settings_v5_t old5;
    memset(&old5, 0, sizeof(old5));
    old5.brightness = 80; old5.volume = 40; old5.sleep_timeout_s = 60;
    old5.quiet_start = 22; old5.quiet_end = 7;
    old5.lat = 51.5f; old5.lon = -0.12f;   // pre-v6 fixed defaults, never hand-set
    old5.outfit_override = -1; old5.tap_gestures = true; old5.imu_wake_mg = 350;
    old5.rituals_on = true; old5.lullaby_on = true;
    old5.wake_start = 6; old5.wake_end = 10;
    old5.spinner_on = true; old5.spinner_sound = true;
    old5.intentions_on = true; old5.breathing_on = true; old5.journal_on = true;
    old5.pomodoro_focus_min = 50; old5.pomodoro_break_min = 10;
    old5.pomodoro_long_break_min = 20;
    alma_settings_t m5;
    CHECK(alma_settings_migrate_v5(&old5, &m5), "v5 migration succeeds");
    CHECK(m5.brightness == 80 && m5.volume == 40, "v5 migration keeps brightness/volume");
    CHECK(m5.pomodoro_focus_min == 50 && m5.pomodoro_break_min == 10
          && m5.pomodoro_long_break_min == 20, "v5 migration keeps Pomodoro lengths");
    CHECK(m5.loc_mode == ALMA_LOC_MODE_AUTO, "v5 untouched defaults migrate to auto");
    CHECK(m5.lat == 0.0f && m5.lon == 0.0f, "v5 untouched manual fields migrate unset");
    CHECK(m5.loc_at == 0 && m5.loc_city[0] == '\0', "v5 migration detects nothing yet");
    old5.lat = 37.1028f; old5.lon = -8.673f;   // arbitrary stored coords in the old blob
    CHECK(alma_settings_migrate_v5(&old5, &m5), "v5 stored-coords migration succeeds");
    CHECK(m5.loc_mode == ALMA_LOC_MODE_AUTO, "v5 stored lat/lon discarded: mode auto");
    CHECK(m5.lat == 0.0f && m5.lon == 0.0f, "v5 stored lat/lon do not carry over");
    CHECK(!alma_settings_migrate_v5(NULL, &m5), "v5 migration rejects NULL");
    bad = d; bad.loc_mode = 2;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)) && strstr(err, "loc_mode"),
          "loc_mode 2 rejected");
    bad = d; bad.loc_lat = 91;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "loc_lat 91 rejected");
    bad = d; bad.loc_at = -1;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "negative loc_at rejected");
    q = d;
    CHECK(alma_settings_parse_query("loc_mode=manual&lat=37.1028&lon=-8.673", &q, err, sizeof(err))
          && q.loc_mode == ALMA_LOC_MODE_MANUAL && q.lat > 37.1f,
          "query loc_mode=manual with coords parses");
    q = d;
    CHECK(alma_settings_parse_query("loc_mode=auto", &q, err, sizeof(err))
          && q.loc_mode == ALMA_LOC_MODE_AUTO, "query loc_mode=auto parses");
    q = d;
    CHECK(!alma_settings_parse_query("loc_mode=banana", &q, err, sizeof(err)),
          "query loc_mode=banana rejected");
    alma_settings_t corrupt = d;
    corrupt.loc_lat = 999.0f; corrupt.loc_lon = -8.673f; corrupt.loc_at = 1797000000;
    snprintf(corrupt.loc_city, sizeof(corrupt.loc_city), "Nowhere");
    alma_settings_sanitise(&corrupt);
    CHECK(corrupt.loc_at == 0 && corrupt.loc_city[0] == '\0',
          "sanitise clears corrupt detected location");
    // No assumed location: manual mode needs coordinates, blank
    // portal fields are unset, and stored leftovers sanitise away.
    bad = d; bad.loc_mode = ALMA_LOC_MODE_MANUAL;   // lat/lon unset
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)) && strstr(err, "manual"),
          "manual mode without coordinates rejected");
    q = d;
    CHECK(alma_settings_parse_query("lat=&lon=", &q, err, sizeof(err))
          && q.lat == 0.0f && q.lon == 0.0f, "blank lat/lon query means unset");
    q = d; q.lat = 37.1028f; q.lon = -8.673f;
    CHECK(alma_settings_parse_query("lat=&lon=", &q, err, sizeof(err))
          && q.lat == 0.0f && q.lon == 0.0f, "blank lat/lon query clears the override");
    alma_settings_t leftover = d;
    leftover.loc_mode = ALMA_LOC_MODE_MANUAL;
    leftover.lat = 37.1028f; leftover.lon = -8.673f;   // deliberately chosen in manual
    alma_settings_sanitise(&leftover);
    CHECK(leftover.loc_mode == ALMA_LOC_MODE_MANUAL && leftover.lat > 37.1f,
          "sanitise keeps a deliberately chosen manual location");
    leftover = d;
    leftover.loc_mode = ALMA_LOC_MODE_MANUAL;      // coords unset
    alma_settings_sanitise(&leftover);
    CHECK(leftover.loc_mode == ALMA_LOC_MODE_AUTO,
          "sanitise manual-without-coords falls back to auto");
    // Older migrations apply the same rule: stored coordinates are
    // discarded, mode Auto, manual fields unset. (The device
    // upgrading from v0.2.7 takes the v4 path.)
    alma_settings_v4_t old4;
    memset(&old4, 0, sizeof(old4));
    old4.brightness = 80; old4.volume = 40; old4.sleep_timeout_s = 120;
    old4.quiet_start = 22; old4.quiet_end = 7;
    old4.lat = 51.5f; old4.lon = -0.12f;   // untouched pre-v6 defaults
    old4.outfit_override = -1; old4.tap_gestures = true; old4.imu_wake_mg = 350;
    old4.rituals_on = true; old4.lullaby_on = true;
    old4.wake_start = 6; old4.wake_end = 10;
    old4.spinner_on = true; old4.spinner_sound = true;
    old4.intentions_on = true; old4.breathing_on = true; old4.journal_on = true;
    alma_settings_t m4;
    CHECK(alma_settings_migrate_v4(&old4, &m4), "v4 migration succeeds");
    CHECK(m4.loc_mode == ALMA_LOC_MODE_AUTO && m4.lat == 0.0f && m4.lon == 0.0f,
          "v4 untouched defaults migrate auto + unset");
    old4.lat = 37.1028f; old4.lon = -8.673f;   // arbitrary stored coords in the old blob
    CHECK(alma_settings_migrate_v4(&old4, &m4), "v4 stored-coords migration succeeds");
    CHECK(m4.loc_mode == ALMA_LOC_MODE_AUTO && m4.lat == 0.0f && m4.lon == 0.0f,
          "v4 stored lat/lon discarded: auto + unset");
    CHECK(alma_settings_validate(&m4, err, sizeof(err)), "v4-migrated settings validate");

    // --- Learn English (v7): defaults, v6 migration, validation, query.
    CHECK(d.learn_level == 0, "default learn level Auto");
    CHECK(d.learn_sessions == 0, "default learn sessions 0");
    CHECK(m5.learn_level == 0 && m5.learn_sessions == 0,
          "v5 migration gives learn fields their defaults");
    CHECK(m4.learn_level == 0 && m4.learn_sessions == 0,
          "v4 migration gives learn fields their defaults");
    alma_settings_v6_t old6;
    memset(&old6, 0, sizeof(old6));
    old6.brightness = 70; old6.volume = 35; old6.sleep_timeout_s = 90;
    old6.quiet_start = 22; old6.quiet_end = 7;
    old6.lat = 37.1028f; old6.lon = -8.673f;   // manual override set in v6
    old6.outfit_override = 2; old6.tap_gestures = true; old6.imu_wake_mg = 300;
    snprintf(old6.pin, sizeof(old6.pin), "4321");
    old6.rituals_on = true; old6.lullaby_on = false;
    old6.wake_start = 6; old6.wake_end = 10;
    old6.spinner_on = true; old6.spinner_sound = true;
    old6.intentions_on = true; old6.breathing_on = true; old6.journal_on = false;
    old6.pomodoro_focus_min = 40; old6.pomodoro_break_min = 8;
    old6.pomodoro_long_break_min = 20;
    old6.loc_mode = ALMA_LOC_MODE_MANUAL;
    old6.loc_lat = 37.1028f; old6.loc_lon = -8.673f; old6.loc_at = 1797000000;
    snprintf(old6.loc_city, sizeof(old6.loc_city), "Lagos");
    snprintf(old6.loc_country, sizeof(old6.loc_country), "Portugal");
    alma_settings_t m6;
    CHECK(alma_settings_migrate_v6(&old6, &m6), "v6 migration succeeds");
    CHECK(m6.brightness == 70 && m6.volume == 35 && m6.outfit_override == 2
          && !strcmp(m6.pin, "4321"), "v6 migration keeps the older values");
    CHECK(m6.pomodoro_focus_min == 40 && m6.pomodoro_break_min == 8
          && m6.pomodoro_long_break_min == 20, "v6 migration keeps Pomodoro lengths");
    CHECK(m6.loc_mode == ALMA_LOC_MODE_MANUAL && m6.lat > 37.1f && m6.lon < -8.6f,
          "v6 migration keeps the manual location override");
    CHECK(m6.loc_at == 1797000000 && !strcmp(m6.loc_city, "Lagos")
          && !strcmp(m6.loc_country, "Portugal"),
          "v6 migration keeps the detected location");
    CHECK(m6.learn_level == 0 && m6.learn_sessions == 0,
          "v6 migration gives learn fields their defaults");
    CHECK(alma_settings_validate(&m6, err, sizeof(err)), "v6-migrated settings validate");
    CHECK(!alma_settings_migrate_v6(NULL, &m6), "v6 migration rejects NULL");
    bad = d; bad.learn_level = 7;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)) && strstr(err, "learn_level"),
          "learn_level 7 rejected");
    bad = d; bad.learn_level = -1;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)), "learn_level -1 rejected");
    bad = d; bad.learn_sessions = -1;
    CHECK(!alma_settings_validate(&bad, err, sizeof(err)) && strstr(err, "learn_sessions"),
          "negative learn_sessions rejected");
    bad = d; bad.learn_level = 99; bad.learn_sessions = 999999;
    alma_settings_sanitise(&bad);
    CHECK(bad.learn_level == 6 && bad.learn_sessions == 100000,
          "sanitise clamps learn fields");
    q = d;
    CHECK(alma_settings_parse_query("learn_level=3", &q, err, sizeof(err))
          && q.learn_level == 3, "query learn_level=3 (B1) parses");
    q = d;
    CHECK(!alma_settings_parse_query("learn_level=7", &q, err, sizeof(err))
          && q.learn_level == 0, "query learn_level=7 rejected, untouched");
    q = d;
    CHECK(!alma_settings_parse_query("learn_level=banana", &q, err, sizeof(err)),
          "query learn_level=banana rejected");

    // --- JSON never includes the PIN value.
    char json[1024];
    alma_settings_t p = d;
    snprintf(p.pin, sizeof(p.pin), "1234");
    alma_settings_to_json(&p, json, sizeof(json));
    CHECK(strstr(json, "1234") == NULL, "JSON never contains the PIN");
    CHECK(strstr(json, "\"pin_set\":true") != NULL, "JSON says pin_set true");
    CHECK(strstr(json, "\"brightness\":100") != NULL, "JSON has brightness");
    CHECK(strstr(json, "\"outfit\":-1") != NULL, "JSON has outfit -1");
    CHECK(strstr(json, "\"rituals\":true") != NULL, "JSON has rituals true");
    CHECK(strstr(json, "\"lullaby\":true") != NULL, "JSON has lullaby true");
    CHECK(strstr(json, "\"wake_start\":6") != NULL, "JSON has wake_start 6");
    CHECK(strstr(json, "\"wake_end\":10") != NULL, "JSON has wake_end 10");
    CHECK(strstr(json, "\"spinner\":true") != NULL, "JSON has spinner true");
    CHECK(strstr(json, "\"spinner_sound\":true") != NULL, "JSON has spinner_sound true");
    CHECK(strstr(json, "\"intentions\":true") != NULL, "JSON has intentions true");
    CHECK(strstr(json, "\"breathing\":true") != NULL, "JSON has breathing true");
    CHECK(strstr(json, "\"journal\":true") != NULL, "JSON has journal true");
    CHECK(strstr(json, "\"loc_mode\":\"auto\"") != NULL, "JSON has loc_mode auto");
    CHECK(strstr(json, "\"learn_level\":0") != NULL, "JSON has learn_level 0");
    CHECK(strstr(json, "\"learn_sessions\":0") != NULL, "JSON has learn_sessions 0");
    p.loc_lat = 37.1028f; p.loc_lon = -8.673f; p.loc_at = 1797000000;
    snprintf(p.loc_city, sizeof(p.loc_city), "Lagos");
    snprintf(p.loc_country, sizeof(p.loc_country), "Portugal");
    alma_settings_to_json(&p, json, sizeof(json));
    CHECK(strstr(json, "\"loc_city\":\"Lagos\"") != NULL, "JSON has detected city");
    CHECK(strstr(json, "\"loc_country\":\"Portugal\"") != NULL, "JSON has detected country");
    CHECK(strstr(json, "\"loc_at\":1797000000") != NULL, "JSON has loc_at");
    snprintf(p.loc_city, sizeof(p.loc_city), "A \"quoted\" town");
    alma_settings_to_json(&p, json, sizeof(json));
    CHECK(strstr(json, "\\\"quoted\\\"") != NULL, "JSON escapes quotes in city");
    alma_settings_to_json(&d, json, sizeof(json));
    CHECK(strstr(json, "\"pin_set\":false") != NULL, "JSON says pin_set false without a PIN");

    if (failures) printf("FAILED: %d failure(s) of %d checks\n", failures, checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", checks);
    return failures != 0;
}
