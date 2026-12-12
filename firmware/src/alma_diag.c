// Alma remote diagnostics: allow-list parser + status formatter.
// Pure C (see alma_diag.h). No ESP-IDF, no heap allocation, no I/O.
#include "alma_diag.h"
#include "alma_learn.h"   // alma_learn_parse_ask: the ask label rules

#include <stdio.h>
#include <string.h>

static bool exact(const char *line, const char *want)
{
    return line && strcmp(line, want) == 0;
}

alma_diag_action_t alma_diag_parse(const char *line, int *outfit)
{
    if (!line || !line[0]) return ALMA_DIAG_NONE;
    if (outfit) *outfit = -1;
    if (exact(line, "alma_pet?")) return ALMA_DIAG_PET_STATUS;
    if (exact(line, "alma_pet=feed")) return ALMA_DIAG_PET_FEED;
    if (exact(line, "alma_pet=pet")) return ALMA_DIAG_PET_PET;
    if (exact(line, "alma_pet=sleep")) return ALMA_DIAG_PET_SLEEP;
    if (exact(line, "alma_pet=wake")) return ALMA_DIAG_PET_WAKE;
    if (exact(line, "alma_weather?")) return ALMA_DIAG_WEATHER_STATUS;
    if (exact(line, "alma_weather=refresh")) return ALMA_DIAG_WEATHER_REFRESH;
    if (exact(line, "alma_update?")) return ALMA_DIAG_UPDATE_STATUS;
    if (exact(line, "alma_update=check")) return ALMA_DIAG_UPDATE_CHECK;
    if (exact(line, "alma_update=install")) return ALMA_DIAG_UPDATE_INSTALL;
    if (exact(line, "alma_battery?")) return ALMA_DIAG_BATTERY_STATUS;
    if (exact(line, "alma_sleep?")) return ALMA_DIAG_SLEEP_STATUS;
    if (exact(line, "alma_sleep=sleep")) return ALMA_DIAG_SLEEP_SLEEP;
    if (exact(line, "alma_sleep=wake")) return ALMA_DIAG_SLEEP_WAKE;
    if (exact(line, "alma_settings?")) return ALMA_DIAG_SETTINGS_STATUS;
    if (exact(line, "alma_portal?")) return ALMA_DIAG_PORTAL_STATUS;
    if (exact(line, "alma_ritual?")) return ALMA_DIAG_RITUAL_STATUS;
    if (exact(line, "alma_ritual=goodnight")) return ALMA_DIAG_RITUAL_GOODNIGHT;
    if (exact(line, "alma_ritual=wake")) return ALMA_DIAG_RITUAL_WAKE;
    if (exact(line, "alma_ritual=skip")) return ALMA_DIAG_RITUAL_SKIP;
    if (exact(line, "alma_spinner?")) return ALMA_DIAG_SPINNER_STATUS;
    if (exact(line, "alma_spinner=open")) return ALMA_DIAG_SPINNER_OPEN;
    if (exact(line, "alma_spinner=close")) return ALMA_DIAG_SPINNER_CLOSE;
    if (exact(line, "alma_spinner=reset-best")) return ALMA_DIAG_SPINNER_RESET;
    if (exact(line, "alma_intentions?")) return ALMA_DIAG_INTENT_STATUS;
    if (exact(line, "alma_intentions=open")) return ALMA_DIAG_INTENT_OPEN;
    if (exact(line, "alma_intentions=close")) return ALMA_DIAG_INTENT_CLOSE;
    if (exact(line, "alma_intentions=breathe")) return ALMA_DIAG_INTENT_BREATHE;
    if (exact(line, "alma_intentions=done")) return ALMA_DIAG_INTENT_DONE;
    if (exact(line, "alma_pomodoro?")) return ALMA_DIAG_POMODORO_STATUS;
    if (exact(line, "alma_pomodoro=open")) return ALMA_DIAG_POMODORO_OPEN;
    if (exact(line, "alma_pomodoro=close")) return ALMA_DIAG_POMODORO_CLOSE;
    if (exact(line, "alma_location?")) return ALMA_DIAG_LOCATION_STATUS;
    if (exact(line, "alma_location=refresh")) return ALMA_DIAG_LOCATION_REFRESH;
    if (exact(line, "alma_learn?")) return ALMA_DIAG_LEARN_STATUS;
    if (exact(line, "alma_learn=open")) return ALMA_DIAG_LEARN_OPEN;
    if (exact(line, "alma_learn=close")) return ALMA_DIAG_LEARN_CLOSE;
    if (exact(line, "alma_learn=done")) return ALMA_DIAG_LEARN_DONE;
    // "alma_learn=level:N" — exactly one digit, 0..6, nothing after it.
    const char lv[] = "alma_learn=level:";
    size_t ln = sizeof(lv) - 1;
    if (strncmp(line, lv, ln) == 0 && line[ln] >= '0' && line[ln] <= '6' && line[ln + 1] == '\0') {
        if (outfit) *outfit = line[ln] - '0';
        return ALMA_DIAG_LEARN_LEVEL;
    }
    // "alma_learn=ask:a|b[|c[|d]]" — the one free-text line. The
    // labels are validated in full here (alma_learn_parse_ask:
    // 2-4 options, <=24 chars each, strict character whitelist, no
    // empty labels, no delimiter injection) so an invalid ask is
    // refused by the allow-list itself, never reaches the screen,
    // and does not consume the console rate limit.
    const char ak[] = "alma_learn=ask:";
    size_t an = sizeof(ak) - 1;
    if (strncmp(line, ak, an) == 0) {
        alma_learn_ask_t ask;
        if (!alma_learn_parse_ask(line + an, &ask)) return ALMA_DIAG_NONE;
        return ALMA_DIAG_LEARN_ASK;
    }
    // "alma_intentions=tick:N" — exactly one digit, 1..3, nothing after it.
    const char ti[] = "alma_intentions=tick:";
    size_t tn = sizeof(ti) - 1;
    if (strncmp(line, ti, tn) == 0 && line[tn] >= '1' && line[tn] <= '3' && line[tn + 1] == '\0') {
        if (outfit) *outfit = line[tn] - '0';
        return ALMA_DIAG_INTENT_TICK;
    }
    // "alma_spinner=spin:RPM" — 1..4 digits, nothing after them, 1..1719.
    const char sp[] = "alma_spinner=spin:";
    size_t sn = sizeof(sp) - 1;
    if (strncmp(line, sp, sn) == 0) {
        size_t digits = 0;
        int value = 0;
        for (const char *p = line + sn; *p; p++) {
            if (*p < '0' || *p > '9' || digits >= 4) return ALMA_DIAG_NONE;
            value = value * 10 + (*p - '0');
            digits++;
        }
        if (digits == 0) return ALMA_DIAG_NONE;
        if (value < 1 || value > ALMA_DIAG_SPINNER_MAX_RPM) return ALMA_DIAG_NONE;
        if (outfit) *outfit = value;
        return ALMA_DIAG_SPINNER_SPIN;
    }
    // "alma_pet=outfit:auto" — hand the outfit back to the weather.
    if (exact(line, "alma_pet=outfit:auto")) {
        if (outfit) *outfit = -1;
        return ALMA_DIAG_PET_OUTFIT;
    }
    // "alma_pet=outfit:N" — exactly one digit, 0..6, nothing after it.
    const char p[] = "alma_pet=outfit:";
    size_t n = sizeof(p) - 1;
    if (strncmp(line, p, n) == 0 && line[n] >= '0' && line[n] <= '6' && line[n + 1] == '\0') {
        if (outfit) *outfit = line[n] - '0';
        return ALMA_DIAG_PET_OUTFIT;
    }
    return ALMA_DIAG_NONE;
}

const char *alma_diag_outfit_name(int outfit)
{
    static const char *const names[] = {"none", "rain", "sun", "cold", "snow", "wind", "night"};
    return (outfit >= 0 && outfit < 7) ? names[outfit] : "none";
}

void alma_diag_format_status(char *buf, size_t cap, const alma_diag_status_t *s)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    if (!s) {
        snprintf(buf, cap, "no status");
        return;
    }
    // Battery line: "none (no battery)" with no cell, otherwise e.g.
    // "72% 4120mV charging no (ok)". The level comes from the caller.
    char battery_line[64];
    if (s->batt_pct < 0 && s->batt_mv <= 0) {
        snprintf(battery_line, sizeof(battery_line), "none (no battery)");
    } else {
        snprintf(battery_line, sizeof(battery_line), "%d%% %dmV charging %s (%s)",
                 s->batt_pct, s->batt_mv, s->batt_charging ? "yes" : "no",
                 s->batt_level ? s->batt_level : "?");
    }
    // Pomodoro line: "pomodoro idle", or e.g.
    // "pomodoro focus 24:31 (2/4 done)" / "pomodoro break 4:12 paused (1/4 done)".
    char pomodoro_line[64];
    if (!s->pomodoro_state || !strcmp(s->pomodoro_state, "idle")) {
        snprintf(pomodoro_line, sizeof(pomodoro_line), "idle");
    } else {
        snprintf(pomodoro_line, sizeof(pomodoro_line), "%s %d:%02d%s (%d/4 done)",
                 s->pomodoro_state, s->pomodoro_remaining_s / 60,
                 s->pomodoro_remaining_s % 60,
                 s->pomodoro_paused ? " paused" : "", s->pomodoro_focus_done);
    }
    // Learn line: "closed level Auto sessions 0", or with a question
    // outstanding/answered, e.g. "ask level B1 sessions 3 ask#4
    // ship|sheep answer -" / "... answer sheep (#4)". The tutor
    // polls this (or the JSON fields) for the tap outcome.
    char learn_line[192];
    if (s->learn_ask_seq > 0) {
        snprintf(learn_line, sizeof(learn_line),
                 "%s level %s sessions %d ask#%u %s answer %s",
                 s->learn_state ? s->learn_state : "closed",
                 s->learn_level ? s->learn_level : "Auto", s->learn_sessions,
                 (unsigned)s->learn_ask_seq,
                 (s->learn_ask_options && s->learn_ask_options[0])
                     ? s->learn_ask_options : "?",
                 (s->learn_answer >= 0 && s->learn_answer_label
                  && s->learn_answer_label[0])
                     ? s->learn_answer_label : "-");
    } else {
        snprintf(learn_line, sizeof(learn_line), "%s level %s sessions %d",
                 s->learn_state ? s->learn_state : "closed",
                 s->learn_level ? s->learn_level : "Auto", s->learn_sessions);
    }
    char loc_line[160];
    alma_diag_redact_location(s->location, loc_line, sizeof(loc_line));
    // One fact per line, in a fixed order, so a human (or Muse) can scan it
    // and so a missing field is obvious rather than silently absent.
    snprintf(buf, cap,
             "version %s\n"
             "uptime %us\n"
             "wifi %s rssi %d\n"   /* connected / not connected: the network name is not sent out */
             "heap free %u largest %u\n"
             "needs hunger %u happy %u energy %u health %u\n"
             "mood %s sleeping %s stage %s age %umin\n"
             "ritual %s\n"
             "spinner best %u rpm %s\n"
             "intentions %s %d/3 ticks\n"
             "pomodoro %s\n"
             "learn %s\n"
             "outfit %s (%d)\n"
             "weather %s (age %llds)\n"
             "location %s\n"
             "battery %s\n"
             "portal %s\n"
             "update state %d %s",
             s->version ? s->version : "?",
             (unsigned)s->uptime_s,
             (s->wifi_ssid && s->wifi_ssid[0]) ? "connected" : "not connected",
             s->wifi_rssi,
             (unsigned)s->heap_free, (unsigned)s->heap_largest,
             (unsigned)s->hunger, (unsigned)s->happy,
             (unsigned)s->energy, (unsigned)s->health,
             s->mood ? s->mood : "?",
             s->sleeping ? "yes" : "no",
             s->stage ? s->stage : "?",
             (unsigned)s->age_min,
             s->ritual_state ? s->ritual_state : "idle",
             (unsigned)s->spinner_best_rpm, s->spinner_open ? "(open)" : "(closed)",
             s->intentions_state ? s->intentions_state : "idle", s->intentions_ticks,
             pomodoro_line,
             learn_line,
             alma_diag_outfit_name(s->outfit), s->outfit,
             (s->weather_last && s->weather_last[0]) ? s->weather_last : "not fetched yet",
             (long long)s->weather_age_s,
             loc_line,
             battery_line,
             (s->portal_url && s->portal_url[0]) ? s->portal_url : "not connected",
             s->update_state,
             (s->update_msg && s->update_msg[0]) ? s->update_msg : "");
}

// Remove a numeric "lat,lon" pair (e.g. " 37.10,-8.67") from a location
// string: the remote status says which town Alma is in, never where exactly.
void alma_diag_redact_location(const char *in, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!in || !in[0]) {
        snprintf(out, cap, "unknown");
        return;
    }
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 1 < cap;) {
        // A coordinate pair: [-]d+.d+,[-]d+.d+
        size_t j = i;
        if (in[j] == '-') j++;
        size_t d1 = j;
        while (in[j] >= '0' && in[j] <= '9') j++;
        bool ok = j > d1 && in[j] == '.';
        if (ok) {
            j++;
            size_t d2 = j;
            while (in[j] >= '0' && in[j] <= '9') j++;
            ok = j > d2 && in[j] == ',';
        }
        if (ok) {
            j++;
            if (in[j] == '-') j++;
            size_t d3 = j;
            while (in[j] >= '0' && in[j] <= '9') j++;
            ok = j > d3 && in[j] == '.';
            if (ok) {
                j++;
                size_t d4 = j;
                while (in[j] >= '0' && in[j] <= '9') j++;
                ok = j > d4;
            }
        }
        if (ok) {
            if (o > 0 && out[o - 1] == ' ' && in[j] == ' ') j++;   // no double space
            i = j;
            continue;
        }
        out[o++] = in[i++];
    }
    out[o] = '\0';
    while (o > 0 && out[o - 1] == ' ') out[--o] = '\0';
}
