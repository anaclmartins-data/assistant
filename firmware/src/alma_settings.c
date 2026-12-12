// Alma settings. Pure logic at the top (host-tested), ESP-IDF NVS below.
#include "alma_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void alma_settings_defaults(alma_settings_t *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->brightness = 100;
    s->volume = 50;
    s->sleep_timeout_s = 120;
    s->quiet_start = 22;
    s->quiet_end = 7;
    s->lat = 0.0f;   // manual override unset: no location assumed
    s->lon = 0.0f;
    s->outfit_override = -1;
    s->tap_gestures = true;
    s->imu_wake_mg = 350;
    s->pin[0] = '\0';
    s->rituals_on = true;
    s->lullaby_on = true;
    s->wake_start = 6;
    s->wake_end = 10;
    s->spinner_on = true;
    s->spinner_sound = true;
    s->intentions_on = true;
    s->breathing_on = true;
    s->journal_on = true;
    s->pomodoro_focus_min = 25;
    s->pomodoro_break_min = 5;
    s->pomodoro_long_break_min = 15;
    s->loc_mode = ALMA_LOC_MODE_AUTO;
    s->loc_lat = 0.0f;
    s->loc_lon = 0.0f;
    s->loc_at = 0;
    s->loc_city[0] = '\0';
    s->loc_country[0] = '\0';
    s->learn_level = 0;      // Auto: Alma adapts to Ana
    s->learn_sessions = 0;
}

/* No location is assumed anywhere: unset manual coordinates are
 * 0,0, and until Alma detects a location (or Ana sets the override)
 * the weather fetch is skipped. Pre-v6 blobs stored a fixed default
 * location in lat/lon; migration discards those values outright
 * rather than carrying a place Alma has no reason to believe she
 * is. Ana never set coordinates by hand, so nothing of hers is
 * lost; every other setting is preserved exactly. */
static void migrate_manual_location(alma_settings_t *out)
{
    out->lat = 0.0f;
    out->lon = 0.0f;
    out->loc_mode = ALMA_LOC_MODE_AUTO;
}

bool alma_settings_migrate_v1(const alma_settings_v1_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    migrate_manual_location(out);
    alma_settings_sanitise(out);   // a v1 blob predates the ritual rules
    return true;
}

bool alma_settings_migrate_v2(const alma_settings_v2_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    out->rituals_on = old->rituals_on;
    out->lullaby_on = old->lullaby_on;
    out->wake_start = old->wake_start;
    out->wake_end = old->wake_end;
    migrate_manual_location(out);
    alma_settings_sanitise(out);   // a v2 blob predates the spinner rules
    return true;
}

bool alma_settings_migrate_v3(const alma_settings_v3_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    out->rituals_on = old->rituals_on;
    out->lullaby_on = old->lullaby_on;
    out->wake_start = old->wake_start;
    out->wake_end = old->wake_end;
    out->spinner_on = old->spinner_on;
    out->spinner_sound = old->spinner_sound;
    migrate_manual_location(out);
    alma_settings_sanitise(out);   // a v3 blob predates the intentions rules
    return true;
}

bool alma_settings_migrate_v4(const alma_settings_v4_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    out->rituals_on = old->rituals_on;
    out->lullaby_on = old->lullaby_on;
    out->wake_start = old->wake_start;
    out->wake_end = old->wake_end;
    out->spinner_on = old->spinner_on;
    out->spinner_sound = old->spinner_sound;
    out->intentions_on = old->intentions_on;
    out->breathing_on = old->breathing_on;
    out->journal_on = old->journal_on;
    migrate_manual_location(out);
    alma_settings_sanitise(out);   // a v4 blob predates the Pomodoro rules
    return true;
}

bool alma_settings_migrate_v5(const alma_settings_v5_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    out->rituals_on = old->rituals_on;
    out->lullaby_on = old->lullaby_on;
    out->wake_start = old->wake_start;
    out->wake_end = old->wake_end;
    out->spinner_on = old->spinner_on;
    out->spinner_sound = old->spinner_sound;
    out->intentions_on = old->intentions_on;
    out->breathing_on = old->breathing_on;
    out->journal_on = old->journal_on;
    out->pomodoro_focus_min = old->pomodoro_focus_min;
    out->pomodoro_break_min = old->pomodoro_break_min;
    out->pomodoro_long_break_min = old->pomodoro_long_break_min;
    migrate_manual_location(out);
    alma_settings_sanitise(out);   // a v5 blob predates the location rules
    return true;
}

bool alma_settings_migrate_v6(const alma_settings_v6_t *old, alma_settings_t *out)
{
    if (!old || !out) return false;
    alma_settings_defaults(out);
    out->brightness = old->brightness;
    out->volume = old->volume;
    out->sleep_timeout_s = old->sleep_timeout_s;
    out->quiet_start = old->quiet_start;
    out->quiet_end = old->quiet_end;
    out->lat = old->lat;
    out->lon = old->lon;
    out->outfit_override = old->outfit_override;
    out->tap_gestures = old->tap_gestures;
    out->imu_wake_mg = old->imu_wake_mg;
    memcpy(out->pin, old->pin, sizeof(out->pin));
    out->rituals_on = old->rituals_on;
    out->lullaby_on = old->lullaby_on;
    out->wake_start = old->wake_start;
    out->wake_end = old->wake_end;
    out->spinner_on = old->spinner_on;
    out->spinner_sound = old->spinner_sound;
    out->intentions_on = old->intentions_on;
    out->breathing_on = old->breathing_on;
    out->journal_on = old->journal_on;
    out->pomodoro_focus_min = old->pomodoro_focus_min;
    out->pomodoro_break_min = old->pomodoro_break_min;
    out->pomodoro_long_break_min = old->pomodoro_long_break_min;
    // Location fields and any manual override carry over exactly:
    // v6 already discarded the pre-v6 assumed location, so nothing
    // here needs migrate_manual_location().
    out->loc_mode = old->loc_mode;
    out->loc_lat = old->loc_lat;
    out->loc_lon = old->loc_lon;
    out->loc_at = old->loc_at;
    memcpy(out->loc_city, old->loc_city, sizeof(out->loc_city));
    memcpy(out->loc_country, old->loc_country, sizeof(out->loc_country));
    alma_settings_sanitise(out);   // a v6 blob predates the learn rules
    return true;
}

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
}

bool alma_settings_validate(const alma_settings_t *s, char *err, size_t err_cap)
{
    if (!s) {
        set_err(err, err_cap, "no settings");
        return false;
    }
    if (s->brightness < 10 || s->brightness > 100) { set_err(err, err_cap, "brightness must be 10..100"); return false; }
    if (s->volume < 0 || s->volume > 100) { set_err(err, err_cap, "volume must be 0..100"); return false; }
    if (s->sleep_timeout_s < 0 || s->sleep_timeout_s > 3600) { set_err(err, err_cap, "sleep_timeout_s must be 0..3600"); return false; }
    if (s->quiet_start < 0 || s->quiet_start > 23) { set_err(err, err_cap, "quiet_start must be 0..23"); return false; }
    if (s->quiet_end < 0 || s->quiet_end > 23) { set_err(err, err_cap, "quiet_end must be 0..23"); return false; }
    if (s->quiet_start == s->quiet_end) { set_err(err, err_cap, "quiet_start and quiet_end must differ"); return false; }
    if (!(s->lat >= -90.0f && s->lat <= 90.0f)) { set_err(err, err_cap, "lat must be -90..90"); return false; }
    if (!(s->lon >= -180.0f && s->lon <= 180.0f)) { set_err(err, err_cap, "lon must be -180..180"); return false; }
    if (s->outfit_override < -1 || s->outfit_override > 6) { set_err(err, err_cap, "outfit must be -1..6"); return false; }
    if (s->imu_wake_mg < 100 || s->imu_wake_mg > 1000) { set_err(err, err_cap, "imu_wake_mg must be 100..1000"); return false; }
    if (s->wake_start < 0 || s->wake_start > 23) { set_err(err, err_cap, "wake_start must be 0..23"); return false; }
    if (s->wake_end < 0 || s->wake_end > 23) { set_err(err, err_cap, "wake_end must be 0..23"); return false; }
    if (s->wake_start == s->wake_end) { set_err(err, err_cap, "wake_start and wake_end must differ"); return false; }
    if (s->pomodoro_focus_min < 5 || s->pomodoro_focus_min > 90) { set_err(err, err_cap, "pomodoro_focus_min must be 5..90"); return false; }
    if (s->pomodoro_break_min < 1 || s->pomodoro_break_min > 30) { set_err(err, err_cap, "pomodoro_break_min must be 1..30"); return false; }
    if (s->pomodoro_long_break_min < 5 || s->pomodoro_long_break_min > 60) { set_err(err, err_cap, "pomodoro_long_break_min must be 5..60"); return false; }
    if (s->loc_mode != ALMA_LOC_MODE_AUTO && s->loc_mode != ALMA_LOC_MODE_MANUAL) { set_err(err, err_cap, "loc_mode must be auto or manual"); return false; }
    if (s->loc_mode == ALMA_LOC_MODE_MANUAL && s->lat == 0.0f && s->lon == 0.0f) {
        set_err(err, err_cap, "set latitude/longitude for manual location (or choose auto)");
        return false;
    }
    if (!(s->loc_lat >= -90.0f && s->loc_lat <= 90.0f)) { set_err(err, err_cap, "loc_lat must be -90..90"); return false; }
    if (!(s->loc_lon >= -180.0f && s->loc_lon <= 180.0f)) { set_err(err, err_cap, "loc_lon must be -180..180"); return false; }
    if (s->loc_at < 0) { set_err(err, err_cap, "loc_at must not be negative"); return false; }
    if (s->learn_level < 0 || s->learn_level > 6) { set_err(err, err_cap, "learn_level must be 0..6"); return false; }
    if (s->learn_sessions < 0 || s->learn_sessions > 100000) { set_err(err, err_cap, "learn_sessions must be 0..100000"); return false; }
    size_t pin_len = strlen(s->pin);
    if (pin_len != 0 && pin_len != 4) { set_err(err, err_cap, "pin must be empty or exactly 4 digits"); return false; }
    for (size_t i = 0; i < pin_len; i++) {
        if (s->pin[i] < '0' || s->pin[i] > '9') { set_err(err, err_cap, "pin must be digits only"); return false; }
    }
    return true;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void alma_settings_sanitise(alma_settings_t *s)
{
    if (!s) return;
    s->brightness = clampi(s->brightness, 10, 100);
    s->volume = clampi(s->volume, 0, 100);
    s->sleep_timeout_s = clampi(s->sleep_timeout_s, 0, 3600);
    s->quiet_start = clampi(s->quiet_start, 0, 23);
    s->quiet_end = clampi(s->quiet_end, 0, 23);
    if (s->quiet_start == s->quiet_end) { s->quiet_start = 22; s->quiet_end = 7; }
    // Manual coordinates are a pair: either both valid or unset
    // (0,0). An invalid pair sanitises to unset, never to a place.
    if (!(s->lat >= -90.0f && s->lat <= 90.0f)
        || !(s->lon >= -180.0f && s->lon <= 180.0f)) {
        s->lat = 0.0f;
        s->lon = 0.0f;
    }
    s->outfit_override = clampi(s->outfit_override, -1, 6);
    s->imu_wake_mg = clampi(s->imu_wake_mg, 100, 1000);
    s->wake_start = clampi(s->wake_start, 0, 23);
    s->wake_end = clampi(s->wake_end, 0, 23);
    if (s->wake_start == s->wake_end) { s->wake_start = 6; s->wake_end = 10; }
    s->pomodoro_focus_min = clampi(s->pomodoro_focus_min, 5, 90);
    s->pomodoro_break_min = clampi(s->pomodoro_break_min, 1, 30);
    s->pomodoro_long_break_min = clampi(s->pomodoro_long_break_min, 5, 60);
    if (s->loc_mode != ALMA_LOC_MODE_MANUAL) s->loc_mode = ALMA_LOC_MODE_AUTO;
    // Manual with no coordinates set is not a location: fall back to
    // Auto (detection) rather than fetch weather for nowhere.
    if (s->loc_mode == ALMA_LOC_MODE_MANUAL && s->lat == 0.0f && s->lon == 0.0f)
        s->loc_mode = ALMA_LOC_MODE_AUTO;
    // A detected location outside the valid ranges (or exactly 0,0) is
    // no detection at all: clear it rather than fetch weather for it.
    if (!(s->loc_lat >= -90.0f && s->loc_lat <= 90.0f)
        || !(s->loc_lon >= -180.0f && s->loc_lon <= 180.0f)
        || (s->loc_lat == 0.0f && s->loc_lon == 0.0f)) {
        s->loc_lat = 0.0f;
        s->loc_lon = 0.0f;
        s->loc_at = 0;
        s->loc_city[0] = '\0';
        s->loc_country[0] = '\0';
    }
    if (s->loc_at < 0) s->loc_at = 0;
    s->learn_level = clampi(s->learn_level, 0, 6);
    s->learn_sessions = clampi(s->learn_sessions, 0, 100000);
    s->loc_city[sizeof(s->loc_city) - 1] = '\0';
    s->loc_country[sizeof(s->loc_country) - 1] = '\0';
    size_t pin_len = strnlen(s->pin, sizeof(s->pin));
    if (pin_len != 0 && pin_len != 4) s->pin[0] = '\0';
    for (size_t i = 0; i < pin_len && s->pin[0]; i++) {
        if (s->pin[i] < '0' || s->pin[i] > '9') { s->pin[0] = '\0'; break; }
    }
    s->pin[sizeof(s->pin) - 1] = '\0';
}

bool alma_settings_quiet_hours(const alma_settings_t *s, int hour)
{
    if (!s || hour < 0 || hour > 23) return false;
    if (s->quiet_start == s->quiet_end) return false;
    if (s->quiet_start < s->quiet_end) return hour >= s->quiet_start && hour < s->quiet_end;
    return hour >= s->quiet_start || hour < s->quiet_end;
}

// URL-decode one value in place (dst may alias src). "+" -> space, %XX -> byte.
static void url_decode(char *dst, const char *src, size_t cap)
{
    size_t n = 0;
    for (size_t i = 0; src[i] && n + 1 < cap; i++) {
        if (src[i] == '+') {
            dst[n++] = ' ';
        } else if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            int hi = src[i + 1], lo = src[i + 2];
            hi = hi >= 'a' ? hi - 'a' + 10 : hi >= 'A' ? hi - 'A' + 10 : hi - '0';
            lo = lo >= 'a' ? lo - 'a' + 10 : lo >= 'A' ? lo - 'A' + 10 : lo - '0';
            if (hi < 0 || hi > 15 || lo < 0 || lo > 15) { dst[n++] = src[i]; continue; }
            dst[n++] = (char)(hi * 16 + lo);
            i += 2;
        } else {
            dst[n++] = src[i];
        }
    }
    dst[n] = '\0';
}

static bool parse_int(const char *v, int *out)
{
    if (!v || !*v) return false;
    char *end = NULL;
    long x = strtol(v, &end, 10);
    if (!end || *end != '\0') return false;
    *out = (int)x;
    return true;
}

static bool parse_float(const char *v, float *out)
{
    if (!v || !*v) return false;
    char *end = NULL;
    double x = strtod(v, &end);
    if (!end || *end != '\0') return false;
    *out = (float)x;
    return true;
}

static bool parse_bool(const char *v, bool *out)
{
    if (!strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "on")) { *out = true; return true; }
    if (!strcmp(v, "0") || !strcmp(v, "false") || !strcmp(v, "off")) { *out = false; return true; }
    return false;
}

bool alma_settings_parse_query(const char *query, alma_settings_t *out, char *err, size_t err_cap)
{
    if (!out) {
        set_err(err, err_cap, "no settings");
        return false;
    }
    alma_settings_t next = *out;
    if (!query || !*query) return true;   // empty query: nothing changes
    // Work on a copy; only commit to *out once the whole query validates.
    // (Bounded: a longer query is rejected rather than truncated.)
    if (strlen(query) >= 512) {
        set_err(err, err_cap, "settings query too long");
        return false;
    }
    char buf[512];
    memcpy(buf, query, strlen(query) + 1);
    char *save = NULL;
    for (char *pair = strtok_r(buf, "&", &save); pair; pair = strtok_r(NULL, "&", &save)) {
        char *eq = strchr(pair, '=');
        if (!eq) {
            set_err(err, err_cap, "bad setting (want key=value)");
            return false;
        }
        *eq = '\0';
        char key[32], val[64];
        url_decode(key, pair, sizeof(key));
        url_decode(val, eq + 1, sizeof(val));
        int iv;
        float fv;
        bool bv;
        if (!strcmp(key, "brightness")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "brightness must be a number"); return false; }
            next.brightness = iv;
        } else if (!strcmp(key, "volume")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "volume must be a number"); return false; }
            next.volume = iv;
        } else if (!strcmp(key, "sleep_timeout_s")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "sleep_timeout_s must be a number"); return false; }
            next.sleep_timeout_s = iv;
        } else if (!strcmp(key, "quiet_start")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "quiet_start must be a number"); return false; }
            next.quiet_start = iv;
        } else if (!strcmp(key, "quiet_end")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "quiet_end must be a number"); return false; }
            next.quiet_end = iv;
        } else if (!strcmp(key, "lat")) {
            if (!val[0]) next.lat = 0.0f;   // blank = unset
            else if (!parse_float(val, &fv)) { set_err(err, err_cap, "lat must be a number"); return false; }
            else next.lat = fv;
        } else if (!strcmp(key, "lon")) {
            if (!val[0]) next.lon = 0.0f;   // blank = unset
            else if (!parse_float(val, &fv)) { set_err(err, err_cap, "lon must be a number"); return false; }
            else next.lon = fv;
        } else if (!strcmp(key, "outfit")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "outfit must be a number"); return false; }
            next.outfit_override = iv;
        } else if (!strcmp(key, "tap_gestures")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "tap_gestures must be on/off"); return false; }
            next.tap_gestures = bv;
        } else if (!strcmp(key, "imu_wake_mg")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "imu_wake_mg must be a number"); return false; }
            next.imu_wake_mg = iv;
        } else if (!strcmp(key, "rituals")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "rituals must be on/off"); return false; }
            next.rituals_on = bv;
        } else if (!strcmp(key, "lullaby")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "lullaby must be on/off"); return false; }
            next.lullaby_on = bv;
        } else if (!strcmp(key, "wake_start")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "wake_start must be a number"); return false; }
            next.wake_start = iv;
        } else if (!strcmp(key, "wake_end")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "wake_end must be a number"); return false; }
            next.wake_end = iv;
        } else if (!strcmp(key, "spinner")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "spinner must be on/off"); return false; }
            next.spinner_on = bv;
        } else if (!strcmp(key, "spinner_sound")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "spinner_sound must be on/off"); return false; }
            next.spinner_sound = bv;
        } else if (!strcmp(key, "intentions")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "intentions must be on/off"); return false; }
            next.intentions_on = bv;
        } else if (!strcmp(key, "breathing")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "breathing must be on/off"); return false; }
            next.breathing_on = bv;
        } else if (!strcmp(key, "journal")) {
            if (!parse_bool(val, &bv)) { set_err(err, err_cap, "journal must be on/off"); return false; }
            next.journal_on = bv;
        } else if (!strcmp(key, "pomodoro_focus_min")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "pomodoro_focus_min must be a number"); return false; }
            next.pomodoro_focus_min = iv;
        } else if (!strcmp(key, "pomodoro_break_min")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "pomodoro_break_min must be a number"); return false; }
            next.pomodoro_break_min = iv;
        } else if (!strcmp(key, "pomodoro_long_break_min")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "pomodoro_long_break_min must be a number"); return false; }
            next.pomodoro_long_break_min = iv;
        } else if (!strcmp(key, "loc_mode")) {
            if (!strcmp(val, "auto") || !strcmp(val, "0")) next.loc_mode = ALMA_LOC_MODE_AUTO;
            else if (!strcmp(val, "manual") || !strcmp(val, "1")) next.loc_mode = ALMA_LOC_MODE_MANUAL;
            else { set_err(err, err_cap, "loc_mode must be auto or manual"); return false; }
        } else if (!strcmp(key, "learn_level")) {
            if (!parse_int(val, &iv)) { set_err(err, err_cap, "learn_level must be a number"); return false; }
            next.learn_level = iv;
        } else if (!strcmp(key, "pin")) {
            if (strlen(val) >= sizeof(next.pin)) { set_err(err, err_cap, "pin must be empty or exactly 4 digits"); return false; }
            memcpy(next.pin, val, strlen(val) + 1);
        } else {
            // Unknown keys are ignored (a newer/older portal than firmware).
            continue;
        }
    }
    if (!alma_settings_validate(&next, err, err_cap)) return false;
    *out = next;
    return true;
}

// Escape a string for JSON (the detected city/country come from a
// network reply, so quotes, backslashes and control bytes must not
// break the document). Truncates to fit, always NUL-terminates.
static void json_escape(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    if (cap == 0) return;
    for (size_t i = 0; in && in[i]; i++) {
        unsigned char c = (unsigned char)in[i];
        const char *esc = NULL;
        char one[2] = { (char)c, '\0' };
        char uni[8];
        if (c == '"') esc = "\\\"";
        else if (c == '\\') esc = "\\\\";
        else if (c < 0x20) {
            snprintf(uni, sizeof(uni), "\\u%04x", c);
            esc = uni;
        } else esc = one;
        size_t len = strlen(esc);
        if (n + len + 1 > cap) break;
        memcpy(out + n, esc, len);
        n += len;
    }
    out[n] = '\0';
}

void alma_settings_to_json(const alma_settings_t *s, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    alma_settings_t d;
    alma_settings_defaults(&d);
    if (!s) s = &d;
    char city[sizeof(s->loc_city) * 2];
    char country[sizeof(s->loc_country) * 2];
    json_escape(s->loc_city, city, sizeof(city));
    json_escape(s->loc_country, country, sizeof(country));
    snprintf(buf, cap,
             "{\"brightness\":%d,\"volume\":%d,\"sleep_timeout_s\":%d,"
             "\"quiet_start\":%d,\"quiet_end\":%d,\"lat\":%.4f,\"lon\":%.4f,"
             "\"outfit\":%d,\"tap_gestures\":%s,\"imu_wake_mg\":%d,\"pin_set\":%s,"
             "\"rituals\":%s,\"lullaby\":%s,\"wake_start\":%d,\"wake_end\":%d,"
             "\"spinner\":%s,\"spinner_sound\":%s,"
             "\"intentions\":%s,\"breathing\":%s,\"journal\":%s,"
             "\"pomodoro_focus_min\":%d,\"pomodoro_break_min\":%d,"
             "\"pomodoro_long_break_min\":%d,"
             "\"loc_mode\":\"%s\",\"loc_lat\":%.4f,\"loc_lon\":%.4f,"
             "\"loc_city\":\"%s\",\"loc_country\":\"%s\",\"loc_at\":%lld,"
             "\"learn_level\":%d,\"learn_sessions\":%d}",
             s->brightness, s->volume, s->sleep_timeout_s,
             s->quiet_start, s->quiet_end, (double)s->lat, (double)s->lon,
             s->outfit_override, s->tap_gestures ? "true" : "false",
             s->imu_wake_mg, s->pin[0] ? "true" : "false",
             s->rituals_on ? "true" : "false", s->lullaby_on ? "true" : "false",
             s->wake_start, s->wake_end,
             s->spinner_on ? "true" : "false", s->spinner_sound ? "true" : "false",
             s->intentions_on ? "true" : "false", s->breathing_on ? "true" : "false",
             s->journal_on ? "true" : "false",
             s->pomodoro_focus_min, s->pomodoro_break_min, s->pomodoro_long_break_min,
             s->loc_mode == ALMA_LOC_MODE_MANUAL ? "manual" : "auto",
             (double)s->loc_lat, (double)s->loc_lon, city, country,
             (long long)s->loc_at, s->learn_level, s->learn_sessions);
}

#ifndef ALMA_SETTINGS_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF: NVS load/save + apply. Namespace "alma" (shared with the pet
 * blob, key "pet"), key "settings". Stored blob: magic + version + struct.
 * ------------------------------------------------------------------------- */
#include "esp_log.h"
#include "muse_settings.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "alma.settings";
static alma_settings_t s_settings;
static bool s_loaded;

typedef struct {
    uint32_t magic;
    uint32_t version;
    alma_settings_t settings;
} stored_t;

static void apply(const alma_settings_t *s)
{
    // The SDK already persists brightness/volume/sleep timeout in its own
    // NVS and notifies listeners (the UI follows the saved level). Alma
    // only mirrors the values there; the rest is read live by consumers.
    muse_settings_set_brightness(s->brightness);
    muse_settings_set_volume(s->volume);
    muse_settings_set_sleep_s(s->sleep_timeout_s);
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READWRITE, &h) != ESP_OK) return;
    stored_t st = { .magic = ALMA_SETTINGS_MAGIC, .version = ALMA_SETTINGS_VERSION, .settings = s_settings };
    if (nvs_set_blob(h, "settings", &st, sizeof(st)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

void alma_settings_init(void)
{
    alma_settings_defaults(&s_settings);
    // Seed brightness/volume/sleep timeout from the SDK's current values so
    // a first boot never clobbers what Ana already set in Settings.
    s_settings.brightness = muse_settings_brightness();
    s_settings.volume = muse_settings_volume();
    s_settings.sleep_timeout_s = muse_settings_sleep_s();
    nvs_flash_init();   // idempotent; the pet module does the same
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READONLY, &h) == ESP_OK) {
        // The stored blob may be v1 (foundations), v2 (rituals), v3
        // (spinner), v4 (intentions), v5 (Pomodoro), v6 (location)
        // or v7 (Learn English). An older blob
        // is upgraded in place: its fields are kept, the newer fields
        // take their defaults, and the upgraded blob is saved so the
        // migration only ever runs once.
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v1_t settings; } stored_v1_t;
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v2_t settings; } stored_v2_t;
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v3_t settings; } stored_v3_t;
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v4_t settings; } stored_v4_t;
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v5_t settings; } stored_v5_t;
        typedef struct { uint32_t magic; uint32_t version; alma_settings_v6_t settings; } stored_v6_t;
        uint8_t raw[sizeof(stored_t)];
        size_t n = sizeof(raw);
        bool migrated = false;
        if (nvs_get_blob(h, "settings", raw, &n) == ESP_OK) {
            uint32_t magic = 0, version = 0;
            if (n >= 8) { memcpy(&magic, raw, 4); memcpy(&version, raw + 4, 4); }
            if (magic == ALMA_SETTINGS_MAGIC && version == ALMA_SETTINGS_VERSION
                && n == sizeof(stored_t)) {
                stored_t st;
                memcpy(&st, raw, sizeof(st));
                s_settings = st.settings;
                alma_settings_sanitise(&s_settings);
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 6
                       && n == sizeof(stored_v6_t)) {
                stored_v6_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v6(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v6 -> v7 (Learn English defaults)");
                    migrated = true;
                }
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 5
                       && n == sizeof(stored_v5_t)) {
                stored_v5_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v5(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v5 -> v7 (location + Learn English defaults)");
                    migrated = true;
                }
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 4
                       && n == sizeof(stored_v4_t)) {
                stored_v4_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v4(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v4 -> v7 (Pomodoro + location + Learn English defaults)");
                    migrated = true;
                }
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 3
                       && n == sizeof(stored_v3_t)) {
                stored_v3_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v3(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v3 -> v7 (intentions + Pomodoro + location + Learn English defaults)");
                    migrated = true;
                }
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 2
                       && n == sizeof(stored_v2_t)) {
                stored_v2_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v2(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v2 -> v7 (spinner + intentions + Pomodoro + location + Learn English defaults)");
                    migrated = true;
                }
            } else if (magic == ALMA_SETTINGS_MAGIC && version == 1
                       && n == sizeof(stored_v1_t)) {
                stored_v1_t old;
                memcpy(&old, raw, sizeof(old));
                if (alma_settings_migrate_v1(&old.settings, &s_settings)) {
                    ESP_LOGI(TAG, "upgraded settings v1 -> v7 (ritual + spinner + intentions + Pomodoro + location + Learn English defaults)");
                    migrated = true;
                }
            }
        }
        nvs_close(h);
        if (migrated) save();   // persist the upgraded blob
    }
    s_loaded = true;
    apply(&s_settings);
    ESP_LOGI(TAG, "ready: brightness %d volume %d quiet %02d-%02d lat %.2f lon %.2f outfit %d taps %s pin %s rituals %s lullaby %s wake %02d-%02d spinner %s sound %s intentions %s breathing %s journal %s pomodoro %d/%d/%d learn level %d sessions %d",
             s_settings.brightness, s_settings.volume, s_settings.quiet_start, s_settings.quiet_end,
             (double)s_settings.lat, (double)s_settings.lon, s_settings.outfit_override,
             s_settings.tap_gestures ? "on" : "off", s_settings.pin[0] ? "set" : "not set",
             s_settings.rituals_on ? "on" : "off", s_settings.lullaby_on ? "on" : "off",
             s_settings.wake_start, s_settings.wake_end,
             s_settings.spinner_on ? "on" : "off", s_settings.spinner_sound ? "on" : "off",
             s_settings.intentions_on ? "on" : "off", s_settings.breathing_on ? "on" : "off",
             s_settings.journal_on ? "on" : "off",
             s_settings.pomodoro_focus_min, s_settings.pomodoro_break_min,
             s_settings.pomodoro_long_break_min,
             s_settings.learn_level, s_settings.learn_sessions);
}

alma_settings_t alma_settings_get(void)
{
    if (!s_loaded) {
        alma_settings_t d;
        alma_settings_defaults(&d);
        return d;
    }
    return s_settings;
}

bool alma_settings_set(const alma_settings_t *s, char *err, size_t err_cap)
{
    if (!s) {
        if (err && err_cap) snprintf(err, err_cap, "no settings");
        return false;
    }
    char msg[96];
    if (!alma_settings_validate(s, msg, sizeof(msg))) {
        if (err && err_cap) snprintf(err, err_cap, "%s", msg);
        return false;
    }
    s_settings = *s;
    save();
    apply(&s_settings);
    return true;
}

bool alma_settings_console(const char *line)
{
    static const char P[] = "alma_settings";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (strcmp(a, "?") != 0) return false;
    alma_settings_t s = alma_settings_get();
    char json[1024];
    alma_settings_to_json(&s, json, sizeof(json));
    printf("@alma_settings %s\n", json);
    fflush(stdout);
    return true;
}
#endif /* ALMA_SETTINGS_HOST_TEST */
