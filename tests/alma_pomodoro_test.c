// Host test for Alma's Pomodoro timer (alma_pomodoro.c): the pure state
// machine (focus/break cycling, long break after 4 focus sessions,
// pause/resume, cancel, sleeping through phases) and the settings side
// (25/5/15 defaults, ranges, portal query keys, JSON, v4 -> v5
// migration). Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -I firmware/src tests/alma_pomodoro_test.c -o /tmp/alma_pomodoro_test && /tmp/alma_pomodoro_test
// Run the whole suite with: bash tests/run_tests.sh
#define ALMA_POMODORO_HOST_TEST
#include "alma_pomodoro.c"
#define ALMA_SETTINGS_HOST_TEST
#include "alma_settings.c"

#include <stdio.h>
#include <string.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

// Minutes to milliseconds, for readable timelines.
#define M(x) ((int64_t)(x) * 60 * 1000)

int main(void)
{
    alma_pomodoro_t p;
    alma_pomodoro_events_t ev;
    const alma_pomodoro_cfg_t cfg = { 25, 5, 15 };   // the defaults

    // --- reward mirrors the fidget spinner's.
    CHECK(ALMA_POMODORO_REWARD_HAPPY == 3, "reward +3 happiness (as the spinner)");
    CHECK(ALMA_POMODORO_REWARD_ENERGY == -1, "reward -1 energy (as the spinner)");
    CHECK(ALMA_POMODORO_SESSIONS_PER_SET == 4, "long break after 4 focus sessions");

    // --- idle: nothing moves, nothing to pause/cancel.
    alma_pomodoro_init_state(&p);
    CHECK(p.state == ALMA_POMODORO_IDLE && !p.paused, "init: idle");
    ev = alma_pomodoro_step(&p, M(60), cfg);
    CHECK(ev.focus_completed == 0 && p.state == ALMA_POMODORO_IDLE, "idle step does nothing");
    CHECK(alma_pomodoro_remaining_ms(&p, M(60)) == 0, "idle remaining is 0");
    CHECK(!alma_pomodoro_pause(&p, 0) && !alma_pomodoro_resume(&p, 0), "pause/resume when idle refused");
    CHECK(!alma_pomodoro_cancel(&p), "cancel when idle refused");

    // --- start: focus with the configured length; second start refused.
    CHECK(alma_pomodoro_start(&p, 0, cfg), "start begins a focus session");
    CHECK(p.state == ALMA_POMODORO_FOCUS && p.focus_done == 0, "state focus, set fresh");
    CHECK(alma_pomodoro_remaining_ms(&p, 0) == M(25), "25:00 on the clock");
    CHECK(alma_pomodoro_remaining_ms(&p, M(10)) == M(15), "countdown runs");
    CHECK(!alma_pomodoro_start(&p, M(1), cfg), "start while running refused");
    ev = alma_pomodoro_step(&p, M(24), cfg);
    CHECK(ev.focus_completed == 0 && !ev.entered_break && p.state == ALMA_POMODORO_FOCUS,
          "no transition before the deadline");

    // --- focus -> break -> focus cycling.
    ev = alma_pomodoro_step(&p, M(25), cfg);
    CHECK(ev.focus_completed == 1 && ev.entered_break && !ev.entered_long_break,
          "focus ends: 1 completed, short break starts");
    CHECK(p.state == ALMA_POMODORO_BREAK && p.focus_done == 1 && p.total_focus == 1,
          "in break, 1 of 4 done");
    CHECK(alma_pomodoro_remaining_ms(&p, M(25)) == M(5), "5:00 break on the clock");
    ev = alma_pomodoro_step(&p, M(30), cfg);
    CHECK(ev.focus_completed == 0 && ev.entered_focus && p.state == ALMA_POMODORO_FOCUS,
          "break ends: focus resumes, no reward event");
    CHECK(alma_pomodoro_remaining_ms(&p, M(30)) == M(25), "fresh 25:00 focus");

    // --- pause freezes the clock; resume re-arms it.
    CHECK(alma_pomodoro_pause(&p, M(40)), "pause during focus");
    CHECK(p.paused && alma_pomodoro_remaining_ms(&p, M(40)) == M(15), "15:00 frozen");
    CHECK(!alma_pomodoro_pause(&p, M(41)), "double pause refused");
    ev = alma_pomodoro_step(&p, M(600), cfg);
    CHECK(ev.focus_completed == 0 && p.state == ALMA_POMODORO_FOCUS,
          "paused timer never transitions, however long");
    CHECK(alma_pomodoro_remaining_ms(&p, M(600)) == M(15), "still 15:00 after 10 paused hours");
    CHECK(alma_pomodoro_resume(&p, M(600)), "resume");
    CHECK(!alma_pomodoro_resume(&p, M(600)), "double resume refused");
    ev = alma_pomodoro_step(&p, M(614), cfg);
    CHECK(ev.focus_completed == 0 && p.state == ALMA_POMODORO_FOCUS, "resumed clock runs from 15:00");
    ev = alma_pomodoro_step(&p, M(615), cfg);
    CHECK(ev.focus_completed == 1 && p.state == ALMA_POMODORO_BREAK && p.focus_done == 2,
          "second focus completes on the re-armed deadline");

    // --- cancel: idle, set resets, totals kept, no penalty state.
    CHECK(alma_pomodoro_cancel(&p), "cancel during break");
    CHECK(p.state == ALMA_POMODORO_IDLE && p.focus_done == 0 && !p.paused,
          "cancel resets the set");
    CHECK(p.total_focus == 2, "cancel keeps the since-boot total");

    // --- the full set: long break after the 4th focus, then a fresh set.
    alma_pomodoro_init_state(&p);
    alma_pomodoro_start(&p, 0, cfg);
    int64_t t = 0;
    for (int i = 1; i <= 3; i++) {
        t += M(25);
        ev = alma_pomodoro_step(&p, t, cfg);
        CHECK(ev.focus_completed == 1 && ev.entered_break && p.focus_done == i,
              "focus %d of 4 ends in a short break", i);
        t += M(5);
        ev = alma_pomodoro_step(&p, t, cfg);
        CHECK(ev.entered_focus && p.state == ALMA_POMODORO_FOCUS, "break %d ends, focus resumes", i);
    }
    t += M(25);
    ev = alma_pomodoro_step(&p, t, cfg);
    CHECK(ev.focus_completed == 1 && ev.entered_long_break && p.state == ALMA_POMODORO_LONG_BREAK,
          "4th focus ends in the long break");
    CHECK(p.focus_done == 4, "4 of 4 done during the long break");
    CHECK(alma_pomodoro_remaining_ms(&p, t) == M(15), "15:00 long break on the clock");
    t += M(15);
    ev = alma_pomodoro_step(&p, t, cfg);
    CHECK(ev.entered_focus && p.state == ALMA_POMODORO_FOCUS && p.focus_done == 0,
          "long break ends: fresh set, focus resumes");
    CHECK(p.total_focus == 4, "4 focus sessions since boot");

    // --- sleeping through whole phases: cascade, no drift, all rewarded.
    alma_pomodoro_init_state(&p);
    alma_pomodoro_start(&p, 0, cfg);
    // 25 focus + 5 break + 25 focus + 5 break = 60: land exactly on the
    // third focus starting, with 2 completions to reward.
    ev = alma_pomodoro_step(&p, M(60), cfg);
    CHECK(ev.focus_completed == 2 && ev.entered_focus && p.state == ALMA_POMODORO_FOCUS,
          "jump 60 min: cascades focus/break/focus/break, 2 completions");
    CHECK(p.focus_done == 2 && alma_pomodoro_remaining_ms(&p, M(60)) == M(25),
          "schedule anchored to deadlines, no drift");
    // A whole day away: still lands in a sane phase, never loops forever.
    ev = alma_pomodoro_step(&p, M(60) + M(24 * 60), cfg);
    CHECK(p.state != ALMA_POMODORO_IDLE && ev.focus_completed > 0,
          "jump a day: cascades to a live phase (%s)", alma_pomodoro_state_name(p.state));

    // --- a length changed mid-phase applies from the next phase.
    alma_pomodoro_init_state(&p);
    alma_pomodoro_start(&p, 0, cfg);
    const alma_pomodoro_cfg_t cfg2 = { 50, 10, 30 };
    ev = alma_pomodoro_step(&p, M(25), cfg2);
    CHECK(ev.entered_break && alma_pomodoro_remaining_ms(&p, M(25)) == M(10),
          "new break length applies to the break that just started");
    ev = alma_pomodoro_step(&p, M(35), cfg2);
    CHECK(ev.entered_focus && alma_pomodoro_remaining_ms(&p, M(35)) == M(50),
          "new focus length applies to the next focus");

    // --- a zero/negative config can never spin the cascade.
    alma_pomodoro_cfg_t bad = { 0, -5, 0 };
    alma_pomodoro_cfg_t clean = alma_pomodoro_cfg_sanitise(bad);
    CHECK(clean.focus_min == 1 && clean.break_min == 1 && clean.long_break_min == 1,
          "cfg sanitise clamps to >= 1 minute");
    alma_pomodoro_init_state(&p);
    CHECK(alma_pomodoro_start(&p, 0, bad) && alma_pomodoro_remaining_ms(&p, 0) == M(1),
          "start with a bad cfg uses 1 minute");
    ev = alma_pomodoro_step(&p, M(3), bad);
    CHECK(ev.focus_completed == 2 && p.state == ALMA_POMODORO_BREAK && p.focus_done == 2,
          "bad cfg cascades safely (1-min phases)");

    // --- state names (status/console wording).
    CHECK(!strcmp(alma_pomodoro_state_name(ALMA_POMODORO_IDLE), "idle"), "name idle");
    CHECK(!strcmp(alma_pomodoro_state_name(ALMA_POMODORO_FOCUS), "focus"), "name focus");
    CHECK(!strcmp(alma_pomodoro_state_name(ALMA_POMODORO_BREAK), "break"), "name break");
    CHECK(!strcmp(alma_pomodoro_state_name(ALMA_POMODORO_LONG_BREAK), "long break"), "name long break");

    // --- settings: defaults, ranges, sanitise.
    char err[96];
    alma_settings_t d;
    alma_settings_defaults(&d);
    CHECK(d.pomodoro_focus_min == 25 && d.pomodoro_break_min == 5 && d.pomodoro_long_break_min == 15,
          "settings defaults 25/5/15");
    CHECK(alma_settings_validate(&d, err, sizeof(err)), "defaults validate");
    alma_settings_t v = d;
    v.pomodoro_focus_min = 4;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "focus 4 refused (min 5)");
    v = d; v.pomodoro_focus_min = 91;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "focus 91 refused (max 90)");
    v = d; v.pomodoro_break_min = 0;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "break 0 refused (min 1)");
    v = d; v.pomodoro_break_min = 31;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "break 31 refused (max 30)");
    v = d; v.pomodoro_long_break_min = 4;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "long break 4 refused (min 5)");
    v = d; v.pomodoro_long_break_min = 61;
    CHECK(!alma_settings_validate(&v, err, sizeof(err)), "long break 61 refused (max 60)");
    v = d; v.pomodoro_focus_min = 90; v.pomodoro_break_min = 30; v.pomodoro_long_break_min = 60;
    CHECK(alma_settings_validate(&v, err, sizeof(err)), "range maxima validate");
    v = d; v.pomodoro_focus_min = 500; v.pomodoro_break_min = -3; v.pomodoro_long_break_min = 0;
    alma_settings_sanitise(&v);
    CHECK(v.pomodoro_focus_min == 90 && v.pomodoro_break_min == 1 && v.pomodoro_long_break_min == 5,
          "sanitise clamps Pomodoro lengths into range");

    // --- settings: portal query keys.
    alma_settings_t q = d;
    CHECK(alma_settings_parse_query("pomodoro_focus_min=50&pomodoro_break_min=10&pomodoro_long_break_min=30",
                                    &q, err, sizeof(err))
          && q.pomodoro_focus_min == 50 && q.pomodoro_break_min == 10 && q.pomodoro_long_break_min == 30,
          "query parses the three Pomodoro lengths");
    CHECK(!alma_settings_parse_query("pomodoro_focus_min=2", &q, err, sizeof(err))
          && q.pomodoro_focus_min == 50,
          "out-of-range query refused, settings untouched");
    CHECK(!alma_settings_parse_query("pomodoro_break_min=abc", &q, err, sizeof(err)),
          "non-numeric Pomodoro length refused");

    // --- settings: JSON carries the lengths.
    char json[640];
    alma_settings_to_json(&d, json, sizeof(json));
    CHECK(strstr(json, "\"pomodoro_focus_min\":25") != NULL, "JSON has focus minutes");
    CHECK(strstr(json, "\"pomodoro_break_min\":5") != NULL, "JSON has break minutes");
    CHECK(strstr(json, "\"pomodoro_long_break_min\":15") != NULL, "JSON has long-break minutes");
    CHECK(strlen(json) < 640, "JSON fits its buffer (%zu chars)", strlen(json));

    // --- v4 -> v5 migration: every v4 value kept, lengths defaulted.
    alma_settings_v4_t old4;
    memset(&old4, 0, sizeof(old4));
    old4.brightness = 70;
    old4.volume = 33;
    old4.sleep_timeout_s = 300;
    old4.quiet_start = 23;
    old4.quiet_end = 6;
    old4.lat = 38.72f;
    old4.lon = -9.14f;
    old4.outfit_override = 3;
    old4.tap_gestures = false;
    old4.imu_wake_mg = 500;
    memcpy(old4.pin, "1234", 5);
    old4.rituals_on = false;
    old4.lullaby_on = true;
    old4.wake_start = 7;
    old4.wake_end = 9;
    old4.spinner_on = true;
    old4.spinner_sound = false;
    old4.intentions_on = true;
    old4.breathing_on = false;
    old4.journal_on = true;
    alma_settings_t mig;
    CHECK(alma_settings_migrate_v4(&old4, &mig), "v4 migration succeeds");
    CHECK(mig.brightness == 70 && mig.volume == 33 && mig.sleep_timeout_s == 300
          && mig.quiet_start == 23 && mig.quiet_end == 6
          && mig.outfit_override == 3 && !mig.tap_gestures && mig.imu_wake_mg == 500
          && !strcmp(mig.pin, "1234"),
          "v4 migration keeps the v1-era values");
    CHECK(!mig.rituals_on && mig.lullaby_on && mig.wake_start == 7 && mig.wake_end == 9
          && mig.spinner_on && !mig.spinner_sound
          && mig.intentions_on && !mig.breathing_on && mig.journal_on,
          "v4 migration keeps the ritual/spinner/intentions values");
    CHECK(mig.pomodoro_focus_min == 25 && mig.pomodoro_break_min == 5
          && mig.pomodoro_long_break_min == 15,
          "v4 migration gives Pomodoro lengths their defaults");
    CHECK(alma_settings_validate(&mig, err, sizeof(err)), "v4-migrated settings validate");
    CHECK(!alma_settings_migrate_v4(NULL, &mig), "v4 migration rejects NULL");
    CHECK(ALMA_SETTINGS_VERSION == 6, "settings version is 6");

    printf("CHECKS %d FAILURES %d\n", checks, failures);
    return failures ? 1 : 0;
}
