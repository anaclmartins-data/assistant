// Host test for Alma remote diagnostics (alma_diag.c): the console
// allow-list parser, outfit names and status formatting. Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_WEATHER_HOST_TEST -DALMA_LEARN_HOST_TEST -I firmware/src firmware/src/alma_diag.c firmware/src/alma_weather.c firmware/src/alma_learn.c tests/alma_diag_test.c -o /tmp/alma_diag_test && /tmp/alma_diag_test
// (alma_weather.c and alma_learn.c are compiled too: the weather getter
// must still build in host-test mode, and the ask allow-list delegates
// label validation to alma_learn_parse_ask.)
// Run the whole suite with: bash tests/run_tests.sh
#include <stdio.h>
#include <string.h>
#include "alma_diag.h"

static int failures;
#define CHECK(cond, ...) do { \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void)
{
    int o = -99;
    // Every allow-listed line parses to its action.
    CHECK(alma_diag_parse("alma_pet?", &o) == ALMA_DIAG_PET_STATUS, "pet status");
    CHECK(alma_diag_parse("alma_pet=feed", &o) == ALMA_DIAG_PET_FEED, "pet feed");
    CHECK(alma_diag_parse("alma_pet=pet", &o) == ALMA_DIAG_PET_PET, "pet pet");
    CHECK(alma_diag_parse("alma_pet=sleep", &o) == ALMA_DIAG_PET_SLEEP, "pet sleep");
    CHECK(alma_diag_parse("alma_pet=wake", &o) == ALMA_DIAG_PET_WAKE, "pet wake");
    CHECK(alma_diag_parse("alma_weather?", &o) == ALMA_DIAG_WEATHER_STATUS, "weather status");
    CHECK(alma_diag_parse("alma_weather=refresh", &o) == ALMA_DIAG_WEATHER_REFRESH, "weather refresh");
    CHECK(alma_diag_parse("alma_update?", &o) == ALMA_DIAG_UPDATE_STATUS, "update status");
    CHECK(alma_diag_parse("alma_update=check", &o) == ALMA_DIAG_UPDATE_CHECK, "update check");
    CHECK(alma_diag_parse("alma_update=install", &o) == ALMA_DIAG_UPDATE_INSTALL, "update install");
    CHECK(alma_diag_parse("alma_battery?", &o) == ALMA_DIAG_BATTERY_STATUS, "battery status");
    CHECK(alma_diag_parse("alma_sleep?", &o) == ALMA_DIAG_SLEEP_STATUS, "sleep status");
    CHECK(alma_diag_parse("alma_sleep=sleep", &o) == ALMA_DIAG_SLEEP_SLEEP, "sleep sleep");
    CHECK(alma_diag_parse("alma_sleep=wake", &o) == ALMA_DIAG_SLEEP_WAKE, "sleep wake");
    CHECK(alma_diag_parse("alma_settings?", &o) == ALMA_DIAG_SETTINGS_STATUS, "settings status");
    CHECK(alma_diag_parse("alma_portal?", &o) == ALMA_DIAG_PORTAL_STATUS, "portal status");
    CHECK(alma_diag_parse("alma_ritual?", &o) == ALMA_DIAG_RITUAL_STATUS, "ritual status");
    CHECK(alma_diag_parse("alma_ritual=goodnight", &o) == ALMA_DIAG_RITUAL_GOODNIGHT, "ritual goodnight");
    CHECK(alma_diag_parse("alma_ritual=wake", &o) == ALMA_DIAG_RITUAL_WAKE, "ritual wake");
    CHECK(alma_diag_parse("alma_ritual=skip", &o) == ALMA_DIAG_RITUAL_SKIP, "ritual skip");
    CHECK(alma_diag_parse("alma_spinner?", &o) == ALMA_DIAG_SPINNER_STATUS, "spinner status");
    CHECK(alma_diag_parse("alma_spinner=open", &o) == ALMA_DIAG_SPINNER_OPEN, "spinner open");
    CHECK(alma_diag_parse("alma_spinner=close", &o) == ALMA_DIAG_SPINNER_CLOSE, "spinner close");
    CHECK(alma_diag_parse("alma_spinner=spin:300", &o) == ALMA_DIAG_SPINNER_SPIN && o == 300, "spinner spin 300");
    CHECK(alma_diag_parse("alma_spinner=spin:1719", &o) == ALMA_DIAG_SPINNER_SPIN && o == 1719, "spinner spin max");
    CHECK(alma_diag_parse("alma_spinner=reset-best", &o) == ALMA_DIAG_SPINNER_RESET, "spinner reset-best");
    // Outfit: only one digit, 0..6, nothing after it.
    CHECK(alma_diag_parse("alma_pet=outfit:3", &o) == ALMA_DIAG_PET_OUTFIT && o == 3, "outfit 3 -> cold");
    CHECK(alma_diag_parse("alma_pet=outfit:0", &o) == ALMA_DIAG_PET_OUTFIT && o == 0, "outfit 0");
    CHECK(alma_diag_parse("alma_pet=outfit:6", &o) == ALMA_DIAG_PET_OUTFIT && o == 6, "outfit 6");
    // Everything else is refused: out of range, non-digits, trailing junk,
    // unknown commands, shell-ish input, empty input.
    CHECK(alma_diag_parse("alma_pet=outfit:auto", &o) == ALMA_DIAG_PET_OUTFIT && o == -1, "outfit auto -> -1");
    CHECK(alma_diag_parse("alma_pet=outfit:7", &o) == ALMA_DIAG_NONE, "outfit 7 refused");
    CHECK(alma_diag_parse("alma_pet=outfit:Auto", &o) == ALMA_DIAG_NONE, "outfit Auto refused");
    CHECK(alma_diag_parse("alma_pet=outfit:auto ", &o) == ALMA_DIAG_NONE, "outfit auto trailing space refused");
    CHECK(alma_diag_parse("alma_pet=outfit:10", &o) == ALMA_DIAG_NONE, "outfit 10 refused");
    CHECK(alma_diag_parse("alma_pet=outfit:x", &o) == ALMA_DIAG_NONE, "outfit x refused");
    CHECK(alma_diag_parse("alma_pet=outfit:3 ", &o) == ALMA_DIAG_NONE, "trailing space refused");
    CHECK(alma_diag_parse("alma_pet=feed extra", &o) == ALMA_DIAG_NONE, "trailing words refused");
    CHECK(alma_diag_parse("alma_pet=set:1,2,3,4", &o) == ALMA_DIAG_NONE, "set: refused remotely");
    CHECK(alma_diag_parse("alma_pet=ff:60", &o) == ALMA_DIAG_NONE, "fast-forward refused remotely");
    CHECK(alma_diag_parse("alma_update=url:https://example.com/x.bin", &o) == ALMA_DIAG_NONE, "update url refused");
    CHECK(alma_diag_parse("alma_handle=tumble", &o) == ALMA_DIAG_NONE, "handle refused remotely");
    CHECK(alma_diag_parse("alma_sleep=deep", &o) == ALMA_DIAG_NONE, "sleep deep refused (no deep sleep)");
    CHECK(alma_diag_parse("alma_settings=brightness=80", &o) == ALMA_DIAG_NONE, "settings write refused remotely (portal only)");
    CHECK(alma_diag_parse("alma_ritual=sleep", &o) == ALMA_DIAG_NONE, "ritual sleep refused (goodnight is the word)");
    CHECK(alma_diag_parse("alma_spinner=spin:0", &o) == ALMA_DIAG_NONE, "spinner spin 0 refused");
    CHECK(alma_diag_parse("alma_spinner=spin:1720", &o) == ALMA_DIAG_NONE, "spinner spin over max refused");
    CHECK(alma_diag_parse("alma_spinner=spin:99999", &o) == ALMA_DIAG_NONE, "spinner spin 5 digits refused");
    CHECK(alma_diag_parse("alma_spinner=spin:abc", &o) == ALMA_DIAG_NONE, "spinner spin non-numeric refused");
    CHECK(alma_diag_parse("alma_spinner=spin:", &o) == ALMA_DIAG_NONE, "spinner spin empty refused");
    CHECK(alma_diag_parse("alma_spinner=spin:300 ", &o) == ALMA_DIAG_NONE, "spinner spin trailing space refused");
    CHECK(alma_diag_parse("alma_spinner=delete", &o) == ALMA_DIAG_NONE, "spinner unknown verb refused");
    CHECK(alma_diag_parse("alma_spinner=reset", &o) == ALMA_DIAG_NONE, "spinner reset refused (reset-best is the word)");
    // Morning intentions: the six allow-listed lines, ticks 1..3 only.
    CHECK(alma_diag_parse("alma_intentions?", &o) == ALMA_DIAG_INTENT_STATUS, "intentions status");
    CHECK(alma_diag_parse("alma_intentions=open", &o) == ALMA_DIAG_INTENT_OPEN, "intentions open");
    CHECK(alma_diag_parse("alma_intentions=close", &o) == ALMA_DIAG_INTENT_CLOSE, "intentions close");
    CHECK(alma_diag_parse("alma_intentions=breathe", &o) == ALMA_DIAG_INTENT_BREATHE, "intentions breathe");
    CHECK(alma_diag_parse("alma_intentions=done", &o) == ALMA_DIAG_INTENT_DONE, "intentions done");
    CHECK(alma_diag_parse("alma_intentions=tick:1", &o) == ALMA_DIAG_INTENT_TICK && o == 1, "intentions tick 1");
    CHECK(alma_diag_parse("alma_intentions=tick:3", &o) == ALMA_DIAG_INTENT_TICK && o == 3, "intentions tick 3");
    CHECK(alma_diag_parse("alma_intentions=tick:0", &o) == ALMA_DIAG_NONE, "intentions tick 0 refused");
    CHECK(alma_diag_parse("alma_intentions=tick:4", &o) == ALMA_DIAG_NONE, "intentions tick 4 refused");
    CHECK(alma_diag_parse("alma_intentions=tick:12", &o) == ALMA_DIAG_NONE, "intentions tick 12 refused");
    CHECK(alma_diag_parse("alma_intentions=tick:x", &o) == ALMA_DIAG_NONE, "intentions tick x refused");
    CHECK(alma_diag_parse("alma_intentions=tick:", &o) == ALMA_DIAG_NONE, "intentions tick empty refused");
    CHECK(alma_diag_parse("alma_intentions=delete", &o) == ALMA_DIAG_NONE, "intentions unknown verb refused");
    // Pomodoro: the three allow-listed lines only.
    CHECK(alma_diag_parse("alma_pomodoro?", &o) == ALMA_DIAG_POMODORO_STATUS, "pomodoro status");
    CHECK(alma_diag_parse("alma_pomodoro=open", &o) == ALMA_DIAG_POMODORO_OPEN, "pomodoro open");
    CHECK(alma_diag_parse("alma_pomodoro=close", &o) == ALMA_DIAG_POMODORO_CLOSE, "pomodoro close");
    CHECK(alma_diag_parse("alma_location?", &o) == ALMA_DIAG_LOCATION_STATUS, "location status");
    CHECK(alma_diag_parse("alma_location=refresh", &o) == ALMA_DIAG_LOCATION_REFRESH, "location refresh");
    CHECK(alma_diag_parse("alma_location=manual", &o) == ALMA_DIAG_NONE, "location mode write refused");
    CHECK(alma_diag_parse("alma_learn?", &o) == ALMA_DIAG_LEARN_STATUS, "learn status");
    CHECK(alma_diag_parse("alma_learn=open", &o) == ALMA_DIAG_LEARN_OPEN, "learn open (panel only)");
    CHECK(alma_diag_parse("alma_learn=close", &o) == ALMA_DIAG_LEARN_CLOSE, "learn close");
    CHECK(alma_diag_parse("alma_learn=done", &o) == ALMA_DIAG_LEARN_DONE, "learn done");
    CHECK(alma_diag_parse("alma_learn=level:0", &o) == ALMA_DIAG_LEARN_LEVEL && o == 0, "learn level Auto");
    CHECK(alma_diag_parse("alma_learn=level:3", &o) == ALMA_DIAG_LEARN_LEVEL && o == 3, "learn level B1");
    CHECK(alma_diag_parse("alma_learn=level:6", &o) == ALMA_DIAG_LEARN_LEVEL && o == 6, "learn level C2");
    CHECK(alma_diag_parse("alma_learn=level:7", &o) == ALMA_DIAG_NONE, "learn level 7 refused");
    CHECK(alma_diag_parse("alma_learn=level:", &o) == ALMA_DIAG_NONE, "learn level empty refused");
    CHECK(alma_diag_parse("alma_learn=level:33", &o) == ALMA_DIAG_NONE, "learn level two digits refused");
    CHECK(alma_diag_parse("alma_learn=start", &o) == ALMA_DIAG_NONE, "learn start refused (call is tap-only)");
    CHECK(alma_diag_parse("alma_learn=call", &o) == ALMA_DIAG_NONE, "learn call refused");
    CHECK(alma_diag_parse("alma_learn=open ", &o) == ALMA_DIAG_NONE, "learn trailing space refused");
    // Tap-the-answer: the one free-text line, labels validated in full.
    CHECK(alma_diag_parse("alma_learn=ask:ship|sheep", &o) == ALMA_DIAG_LEARN_ASK, "learn ask two options");
    CHECK(alma_diag_parse("alma_learn=ask:depend on|depend of|depend in", &o) == ALMA_DIAG_LEARN_ASK, "learn ask three options with spaces");
    CHECK(alma_diag_parse("alma_learn=ask:a|b|c|d", &o) == ALMA_DIAG_LEARN_ASK, "learn ask four options");
    CHECK(alma_diag_parse("alma_learn=ask:don't|do not", &o) == ALMA_DIAG_LEARN_ASK, "learn ask apostrophe label");
    CHECK(alma_diag_parse("alma_learn=ask:ship", &o) == ALMA_DIAG_NONE, "learn ask one option refused");
    CHECK(alma_diag_parse("alma_learn=ask:a|b|c|d|e", &o) == ALMA_DIAG_NONE, "learn ask five options refused");
    CHECK(alma_diag_parse("alma_learn=ask:", &o) == ALMA_DIAG_NONE, "learn ask empty refused");
    CHECK(alma_diag_parse("alma_learn=ask:ship|", &o) == ALMA_DIAG_NONE, "learn ask trailing bar refused");
    CHECK(alma_diag_parse("alma_learn=ask:|sheep", &o) == ALMA_DIAG_NONE, "learn ask leading bar refused");
    CHECK(alma_diag_parse("alma_learn=ask:ship||sheep", &o) == ALMA_DIAG_NONE, "learn ask empty label refused");
    CHECK(alma_diag_parse("alma_learn=ask:ship|sheep ", &o) == ALMA_DIAG_NONE, "learn ask trailing space refused");
    CHECK(alma_diag_parse("alma_learn=ask:ship |sheep", &o) == ALMA_DIAG_NONE, "learn ask space before bar refused");
    CHECK(alma_diag_parse("alma_learn=ask:actually|currently;rm", &o) == ALMA_DIAG_NONE, "learn ask semicolon refused");
    CHECK(alma_diag_parse("alma_learn=ask:a=b|c", &o) == ALMA_DIAG_NONE, "learn ask equals refused");
    CHECK(alma_diag_parse("alma_learn=ask:<b>|sheep", &o) == ALMA_DIAG_NONE, "learn ask angle brackets refused");
    CHECK(alma_diag_parse("alma_learn=ask:atualmente|currently", &o) == ALMA_DIAG_LEARN_ASK, "learn ask unaccented Portuguese ok");
    CHECK(alma_diag_parse("alma_learn=ask:nao|sim", &o) == ALMA_DIAG_LEARN_ASK, "learn ask plain labels ok");
    CHECK(alma_diag_parse("alma_learn=ask:n\xc3\xa3o|sim", &o) == ALMA_DIAG_NONE, "learn ask accented label refused (font has no Latin-1)");
    CHECK(alma_diag_parse("alma_learn=ask:abcdefghijklmnopqrstuvwxy|sheep", &o) == ALMA_DIAG_NONE, "learn ask 25-char label refused");
    CHECK(alma_diag_parse("alma_learn=ask:abcdefghijklmnopqrstuvwx|sheep", &o) == ALMA_DIAG_LEARN_ASK, "learn ask 24-char label ok");
    CHECK(alma_diag_parse("alma_learn=ask:ship|sheep\n", &o) == ALMA_DIAG_NONE, "learn ask newline refused");
    CHECK(alma_diag_parse("alma_pomodoro=pause", &o) == ALMA_DIAG_NONE, "pomodoro pause refused (tap pauses)");
    CHECK(alma_diag_parse("alma_pomodoro=25", &o) == ALMA_DIAG_NONE, "pomodoro length write refused");
    CHECK(alma_diag_parse("alma_pomodoro=open ", &o) == ALMA_DIAG_NONE, "pomodoro trailing space refused");
    CHECK(alma_diag_parse("alma_battery=100", &o) == ALMA_DIAG_NONE, "battery write refused");
    CHECK(alma_diag_parse("rm -rf /", &o) == ALMA_DIAG_NONE, "shell refused");
    CHECK(alma_diag_parse("", &o) == ALMA_DIAG_NONE, "empty refused");
    CHECK(alma_diag_parse(NULL, &o) == ALMA_DIAG_NONE, "NULL refused");
    CHECK(alma_diag_parse("alma_weather=refresh\n", &o) == ALMA_DIAG_NONE, "newline refused");
    // Outfit names.
    CHECK(strcmp(alma_diag_outfit_name(3), "cold") == 0, "outfit 3 is cold");
    CHECK(strcmp(alma_diag_outfit_name(0), "none") == 0, "outfit 0 is none");
    CHECK(strcmp(alma_diag_outfit_name(6), "night") == 0, "outfit 6 is night");
    CHECK(strcmp(alma_diag_outfit_name(9), "none") == 0, "outfit 9 falls back to none");
    // Status formatting: the current weather bug, as the remote reply would
    // show it — 9 C overcast, fetch failing, outfit still none.
    alma_diag_status_t s = {
        .version = "0.2.5", .uptime_s = 2340,
        .wifi_ssid = "ExampleNet", .wifi_rssi = -55,
        .heap_free = 41839, .heap_largest = 12000,
        .hunger = 80, .happy = 90, .energy = 70, .health = 100,
        .mood = "normal", .sleeping = false, .stage = "Baby", .age_min = 500,
        .outfit = 0, .weather_last = "fetch failed, HTTP 0", .weather_age_s = 120,
        .update_state = 2, .update_msg = "up to date",
        .batt_pct = -1, .batt_mv = 0, .batt_charging = false, .batt_level = "none",
        .portal_url = "http://192.168.1.23/",
    };
    char buf[1024];
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "version 0.2.5") != NULL, "status has version");
    CHECK(strstr(buf, "wifi connected rssi -55") != NULL, "status has wifi state and signal");
    CHECK(strstr(buf, "ExampleNet") == NULL, "status never names the Wi-Fi network");
    CHECK(strstr(buf, "heap free 41839 largest 12000") != NULL, "status has heap");
    CHECK(strstr(buf, "hunger 80 happy 90 energy 70 health 100") != NULL, "status has needs");
    CHECK(strstr(buf, "outfit none (0)") != NULL, "status has outfit none");
    CHECK(strstr(buf, "weather fetch failed, HTTP 0 (age 120s)") != NULL, "status has failed fetch");
    CHECK(strstr(buf, "update state 2 up to date") != NULL, "status has update state");
    CHECK(strstr(buf, "battery none (no battery)") != NULL, "status has no-battery line");
    CHECK(strstr(buf, "portal http://192.168.1.23/") != NULL, "status has portal URL");
    CHECK(strstr(buf, "ritual idle") != NULL, "status has ritual line (NULL -> idle)");
    CHECK(strstr(buf, "spinner best 0 rpm (closed)") != NULL, "status has spinner line (0, closed)");
    CHECK(strstr(buf, "intentions idle 0/3 ticks") != NULL, "status has intentions line (NULL -> idle, 0 ticks)");
    CHECK(strstr(buf, "pomodoro idle") != NULL, "status has pomodoro line (NULL -> idle)");
    CHECK(strstr(buf, "location unknown") != NULL, "status has location line (NULL -> unknown)");
    CHECK(strstr(buf, "learn closed level Auto sessions 0") != NULL, "status has learn line (NULL -> closed/Auto/0)");
    s.learn_state = "modes"; s.learn_level = "B1"; s.learn_sessions = 12;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "learn modes level B1 sessions 12") != NULL, "status has learn modes/B1/12 line");
    s.learn_state = "ask"; s.learn_ask_seq = 4; s.learn_ask_options = "ship|sheep";
    s.learn_answer = -1; s.learn_answer_seq = 3; s.learn_answer_label = "";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "learn ask level B1 sessions 12 ask#4 ship|sheep answer -") != NULL, "status has learn ask outstanding line");
    s.learn_answer = 1; s.learn_answer_seq = 4; s.learn_answer_label = "sheep";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "learn ask level B1 sessions 12 ask#4 ship|sheep answer sheep") != NULL, "status has learn ask answered line");
    s.location = "Lagos, Portugal 37.10,-8.67 (auto, detected 2h ago)";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "location Lagos, Portugal (auto, detected 2h ago)") != NULL, "status has the town without coordinates");
    CHECK(strstr(buf, "37.10") == NULL && strstr(buf, "8.67") == NULL, "status never carries coordinates");
    s.pomodoro_state = "focus"; s.pomodoro_remaining_s = 1471; s.pomodoro_focus_done = 2;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "pomodoro focus 24:31 (2/4 done)") != NULL, "status has pomodoro focus line");
    s.pomodoro_state = "break"; s.pomodoro_remaining_s = 252; s.pomodoro_paused = true; s.pomodoro_focus_done = 1;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "pomodoro break 4:12 paused (1/4 done)") != NULL, "status has pomodoro paused break line");
    s.intentions_state = "prompting"; s.intentions_ticks = 2;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "intentions prompting 2/3 ticks") != NULL, "status has intentions prompting line");
    s.spinner_best_rpm = 512; s.spinner_open = true;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "spinner best 512 rpm (open)") != NULL, "status has spinner open line");
    // Battery fitted: percentage, voltage, charging, level.
    s.batt_pct = 72; s.batt_mv = 4120; s.batt_charging = false; s.batt_level = "ok";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "battery 72% 4120mV charging no (ok)") != NULL, "status has battery line");
    s.batt_pct = 9; s.batt_mv = 3550; s.batt_charging = false; s.batt_level = "low";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "battery 9% 3550mV charging no (low)") != NULL, "status has low-battery line");
    s.batt_pct = 85; s.batt_mv = 4150; s.batt_charging = true; s.batt_level = "ok"; s.portal_url = "";
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "battery 85% 4150mV charging yes (ok)") != NULL, "status has charging line");
    CHECK(strstr(buf, "portal not connected") != NULL, "status has no-portal line");
    // Never-fetched case.
    s.weather_last = "not fetched yet"; s.weather_age_s = -1; s.outfit = 3;
    alma_diag_format_status(buf, sizeof(buf), &s);
    CHECK(strstr(buf, "outfit cold (3)") != NULL, "status has outfit cold");
    CHECK(strstr(buf, "weather not fetched yet (age -1s)") != NULL, "status has never-fetched");
        {   // location redaction
        char o[160];
        alma_diag_redact_location("Lagos, Portugal 37.10,-8.67 (auto, detected 2h ago)", o, sizeof(o));
        CHECK(!strcmp(o, "Lagos, Portugal (auto, detected 2h ago)"), "coords stripped from a detected location: %s", o);
        alma_diag_redact_location("Faro, Portugal -37.1028,8.673", o, sizeof(o));
        CHECK(!strcmp(o, "Faro, Portugal"), "trailing negative coords stripped: %s", o);
        alma_diag_redact_location("manual 51.5,-0.12 (manual)", o, sizeof(o));
        CHECK(!strcmp(o, "manual (manual)"), "manual coords stripped: %s", o);
        alma_diag_redact_location("not detected yet", o, sizeof(o));
        CHECK(!strcmp(o, "not detected yet"), "plain text untouched");
        alma_diag_redact_location("version 1.0.0, build 2.5", o, sizeof(o));
        CHECK(!strcmp(o, "version 1.0.0, build 2.5"), "a lone number with a dot is not a coordinate pair: %s", o);
        alma_diag_redact_location(NULL, o, sizeof(o));
        CHECK(!strcmp(o, "unknown"), "NULL gives unknown");
        alma_diag_redact_location("Lagos 37.10,-8.67", o, 6);
        CHECK(strlen(o) < 6, "truncates safely into a tiny buffer");
    }
printf(failures ? "FAILED: %d failure(s)\n" : "ALL PASSED: 0 failure(s)\n", failures);
    return failures != 0;
}
