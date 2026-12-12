// Alma product-control extension implementation (SDK product-integration
// hook). Included by the SDK's main/noise_control.cpp after queue_result
// and the JSON builders, so add_command, string_param and queue_result are
// available here, as are copy_wifi_ssid, esp_app_get_description,
// esp_timer_get_time and the heap helpers (already included by that file).
//
// Two commands, both answered on the authenticated Muse session that asked
// (the same session device.health answers on):
//   alma.status   — full diagnostics, no parameters.
//   alma.console  — run one allow-listed console line (see alma_diag.h).
//                     Required parameter: line (string).
// This runs on the session task: nothing here blocks. The console handlers
// only flip state or start a task (weather fetch, update check); the heavy
// work already happens on their own tasks. Never map flash here.
//
// Safety: alma.console accepts ONLY the lines alma_diag_parse()
// allows (exact matches, plus the one parameterised free-text line
// alma_learn=ask:a|b whose labels are validated in full by the
// parser). Anything else is refused with an error, never executed.
// Accepted lines are also rate-limited to one per 2 s. There is no
// shell and no arbitrary code path anywhere in this file.
#include "esp_wifi.h"

extern "C" {
#include "alma_battery.h"
#include "alma_diag.h"
#include "alma_intentions.h"
#include "alma_learn.h"
#include "alma_location.h"
#include "alma_pet.h"
#include "alma_pomodoro.h"
#include "alma_portal.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "alma_sleep.h"
#include "alma_spinner.h"
#include "alma_update.h"
#include "alma_weather.h"
}

namespace {

// Gather everything alma.status reports, straight from the live modules.
void fill_status(cJSON *payload)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    char weather_last[96];
    int64_t weather_age_s = -1;
    alma_weather_last(weather_last, sizeof(weather_last), &weather_age_s);
    char upd_msg[96];
    alma_upd_state_t upd = alma_update_state(upd_msg, sizeof(upd_msg));
    alma_batt_view_t batt;
    alma_battery_get(&batt);
    char portal[64];
    alma_portal_url(portal, sizeof(portal));

    char ssid[33];
    copy_wifi_ssid(ssid, sizeof(ssid));
    int rssi = 0;   // 0 = unknown (Wi-Fi not up, or the query failed)
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) rssi = ap.rssi;

    const esp_app_desc_t *desc = esp_app_get_description();
    cJSON_AddStringToObject(payload, "version", desc ? desc->version : "unknown");
    cJSON_AddNumberToObject(payload, "uptime_s", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddBoolToObject(payload, "wifi_connected", ssid[0] != '\0');   // the network name is not sent out
    cJSON_AddNumberToObject(payload, "wifi_rssi", rssi);
    cJSON_AddNumberToObject(payload, "heap_free", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(payload, "heap_largest", (double)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(payload, "hunger", v.need[ALMA_NEED_HUNGER]);
    cJSON_AddNumberToObject(payload, "happy", v.need[ALMA_NEED_HAPPY]);
    cJSON_AddNumberToObject(payload, "energy", v.need[ALMA_NEED_ENERGY]);
    cJSON_AddNumberToObject(payload, "health", v.need[ALMA_NEED_HEALTH]);
    cJSON_AddStringToObject(payload, "mood", alma_mood_name(v.mood));
    cJSON_AddBoolToObject(payload, "sleeping", v.sleeping);
    cJSON_AddStringToObject(payload, "stage", alma_stage_name(v.stage));
    cJSON_AddNumberToObject(payload, "age_min", (double)v.age_min);
    cJSON_AddStringToObject(payload, "outfit", alma_diag_outfit_name((int)v.outfit));
    cJSON_AddNumberToObject(payload, "outfit_n", (int)v.outfit);
    cJSON_AddStringToObject(payload, "weather_last", weather_last);
    cJSON_AddNumberToObject(payload, "weather_age_s", (double)weather_age_s);
    cJSON_AddNumberToObject(payload, "update_state", (int)upd);
    cJSON_AddStringToObject(payload, "update_msg", upd_msg);
    cJSON_AddNumberToObject(payload, "batt_pct", batt.pct);
    cJSON_AddNumberToObject(payload, "batt_mv", batt.mv);
    cJSON_AddBoolToObject(payload, "batt_charging", batt.charging);
    cJSON_AddBoolToObject(payload, "batt_present", batt.present);
    cJSON_AddStringToObject(payload, "batt_level", alma_batt_level_name(batt.level));
    cJSON_AddStringToObject(payload, "portal_url", portal);
    cJSON_AddStringToObject(payload, "ritual_state", alma_ritual_state_name(alma_ritual_state()));
    cJSON_AddNumberToObject(payload, "spinner_best_rpm", (double)alma_spinner_best_rpm());
    cJSON_AddBoolToObject(payload, "spinner_open", alma_spinner_is_open());
    cJSON_AddStringToObject(payload, "intentions_state", alma_intentions_state_name(alma_intentions_state()));
    cJSON_AddNumberToObject(payload, "intentions_ticks", (double)alma_intentions_ticks());
    cJSON_AddStringToObject(payload, "pomodoro_state", alma_pomodoro_state_name(alma_pomodoro_state()));
    cJSON_AddBoolToObject(payload, "pomodoro_paused", alma_pomodoro_paused());
    cJSON_AddNumberToObject(payload, "pomodoro_remaining_s", (double)alma_pomodoro_remaining_s());
    cJSON_AddNumberToObject(payload, "pomodoro_focus_done", (double)alma_pomodoro_focus_done());
    cJSON_AddStringToObject(payload, "learn_state", alma_learn_state_name(alma_learn_state()));
    cJSON_AddNumberToObject(payload, "learn_mode", (double)alma_learn_mode());
    cJSON_AddNumberToObject(payload, "learn_level", (double)alma_learn_level());
    cJSON_AddStringToObject(payload, "learn_level_name", alma_learn_level_name(alma_learn_level()));
    cJSON_AddNumberToObject(payload, "learn_sessions", (double)alma_learn_sessions());
    // Tap-the-answer outcome: the tutor sends alma_learn=ask:a|b,
    // notes learn_ask_seq, then polls here until learn_answer_seq
    // matches it. learn_answer_index is -1 until she taps.
    cJSON_AddNumberToObject(payload, "learn_ask_seq", (double)alma_learn_ask_seq());
    {
        cJSON *options = cJSON_CreateArray();
        for (int i = 0; i < alma_learn_ask_count(); i++) {
            char label[ALMA_LEARN_LABEL_MAX + 1];
            alma_learn_ask_label(i, label, sizeof(label));
            cJSON_AddItemToArray(options, cJSON_CreateString(label));
        }
        cJSON_AddItemToObject(payload, "learn_ask_options", options);
    }
    cJSON_AddNumberToObject(payload, "learn_answer_index", (double)alma_learn_answer());
    {
        char picked[ALMA_LEARN_LABEL_MAX + 1];
        alma_learn_answer_label(picked, sizeof(picked));
        cJSON_AddStringToObject(payload, "learn_answer_label", picked);
    }
    cJSON_AddNumberToObject(payload, "learn_answer_seq", (double)alma_learn_answer_seq());
    char location[160];
    alma_location_status(location, sizeof(location));
    char location_pub[160];
    alma_diag_redact_location(location, location_pub, sizeof(location_pub));   // town only, no coordinates
    cJSON_AddStringToObject(payload, "location", location_pub);
    {
        alma_settings_t st = alma_settings_get();
        float loc_lat = 0, loc_lon = 0;
        alma_loc_source_t loc_source = alma_location_effective(&st, &loc_lat, &loc_lon);
        cJSON_AddStringToObject(payload, "loc_source", alma_location_source_name(loc_source));
        (void)loc_lat; (void)loc_lon;   // exact coordinates stay on the device
        cJSON_AddStringToObject(payload, "loc_city", st.loc_city);
        cJSON_AddStringToObject(payload, "loc_country", st.loc_country);
        cJSON_AddNumberToObject(payload, "loc_at", (double)st.loc_at);
    }

    // The same facts as one readable text block (for the reply and for
    // anyone who just wants to read it rather than parse JSON).
    alma_diag_status_t s;
    s.version = desc ? desc->version : "unknown";
    s.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    s.wifi_ssid = ssid;
    s.wifi_rssi = rssi;
    s.heap_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    s.heap_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    s.hunger = v.need[ALMA_NEED_HUNGER];
    s.happy = v.need[ALMA_NEED_HAPPY];
    s.energy = v.need[ALMA_NEED_ENERGY];
    s.health = v.need[ALMA_NEED_HEALTH];
    s.mood = alma_mood_name(v.mood);
    s.sleeping = v.sleeping;
    s.stage = alma_stage_name(v.stage);
    s.age_min = v.age_min;
    s.outfit = (int)v.outfit;
    s.weather_last = weather_last;
    s.weather_age_s = weather_age_s;
    s.update_state = (int)upd;
    s.update_msg = upd_msg;
    s.batt_pct = batt.pct;
    s.batt_mv = batt.mv;
    s.batt_charging = batt.charging;
    s.batt_level = alma_batt_level_name(batt.level);
    s.portal_url = portal;
    s.ritual_state = alma_ritual_state_name(alma_ritual_state());
    s.spinner_best_rpm = alma_spinner_best_rpm();
    s.spinner_open = alma_spinner_is_open();
    s.intentions_state = alma_intentions_state_name(alma_intentions_state());
    s.intentions_ticks = alma_intentions_ticks();
    s.pomodoro_state = alma_pomodoro_state_name(alma_pomodoro_state());
    s.pomodoro_paused = alma_pomodoro_paused();
    s.pomodoro_remaining_s = alma_pomodoro_remaining_s();
    s.pomodoro_focus_done = alma_pomodoro_focus_done();
    s.location = location;
    s.learn_state = alma_learn_state_name(alma_learn_state());
    s.learn_level = alma_learn_level_name(alma_learn_level());
    s.learn_sessions = alma_learn_sessions();
    char learn_options[ALMA_LEARN_ASK_MAX_OPTIONS * (ALMA_LEARN_LABEL_MAX + 1)];
    alma_learn_ask_options(learn_options, sizeof(learn_options));
    char learn_picked[ALMA_LEARN_LABEL_MAX + 1];
    alma_learn_answer_label(learn_picked, sizeof(learn_picked));
    s.learn_ask_seq = alma_learn_ask_seq();
    s.learn_ask_options = learn_options;
    s.learn_answer = alma_learn_answer();
    s.learn_answer_seq = alma_learn_answer_seq();
    s.learn_answer_label = learn_picked;
    char text[1024];
    alma_diag_format_status(text, sizeof(text), &s);
    cJSON_AddStringToObject(payload, "text", text);
}

cJSON *ok_result(cJSON *payload)
{
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "ok", true);
    cJSON_AddItemToObject(result, "payload", payload);
    return result;
}

cJSON *error_result(const char *code, const char *message)
{
    cJSON *result = cJSON_CreateObject();
    cJSON_AddBoolToObject(result, "ok", false);
    cJSON *error = cJSON_CreateObject();
    cJSON_AddStringToObject(error, "code", code);
    cJSON_AddStringToObject(error, "message", message);
    cJSON_AddItemToObject(result, "error", error);
    return result;
}

const char *action_name(alma_diag_action_t a)
{
    switch (a) {
    case ALMA_DIAG_PET_STATUS: return "alma_pet?";
    case ALMA_DIAG_PET_FEED: return "alma_pet=feed";
    case ALMA_DIAG_PET_PET: return "alma_pet=pet";
    case ALMA_DIAG_PET_SLEEP: return "alma_pet=sleep";
    case ALMA_DIAG_PET_WAKE: return "alma_pet=wake";
    case ALMA_DIAG_PET_OUTFIT: return "alma_pet=outfit:N|auto";
    case ALMA_DIAG_WEATHER_STATUS: return "alma_weather?";
    case ALMA_DIAG_WEATHER_REFRESH: return "alma_weather=refresh";
    case ALMA_DIAG_UPDATE_STATUS: return "alma_update?";
    case ALMA_DIAG_UPDATE_CHECK: return "alma_update=check";
    case ALMA_DIAG_UPDATE_INSTALL: return "alma_update=install";
    case ALMA_DIAG_BATTERY_STATUS: return "alma_battery?";
    case ALMA_DIAG_SLEEP_STATUS: return "alma_sleep?";
    case ALMA_DIAG_SLEEP_SLEEP: return "alma_sleep=sleep";
    case ALMA_DIAG_SLEEP_WAKE: return "alma_sleep=wake";
    case ALMA_DIAG_SETTINGS_STATUS: return "alma_settings?";
    case ALMA_DIAG_PORTAL_STATUS: return "alma_portal?";
    case ALMA_DIAG_RITUAL_STATUS: return "alma_ritual?";
    case ALMA_DIAG_RITUAL_GOODNIGHT: return "alma_ritual=goodnight";
    case ALMA_DIAG_RITUAL_WAKE: return "alma_ritual=wake";
    case ALMA_DIAG_RITUAL_SKIP: return "alma_ritual=skip";
    case ALMA_DIAG_SPINNER_STATUS: return "alma_spinner?";
    case ALMA_DIAG_SPINNER_OPEN: return "alma_spinner=open";
    case ALMA_DIAG_SPINNER_CLOSE: return "alma_spinner=close";
    case ALMA_DIAG_SPINNER_SPIN: return "alma_spinner=spin:RPM";
    case ALMA_DIAG_SPINNER_RESET: return "alma_spinner=reset-best";
    case ALMA_DIAG_INTENT_STATUS: return "alma_intentions?";
    case ALMA_DIAG_INTENT_OPEN: return "alma_intentions=open";
    case ALMA_DIAG_INTENT_CLOSE: return "alma_intentions=close";
    case ALMA_DIAG_INTENT_BREATHE: return "alma_intentions=breathe";
    case ALMA_DIAG_INTENT_DONE: return "alma_intentions=done";
    case ALMA_DIAG_INTENT_TICK: return "alma_intentions=tick:N";
    case ALMA_DIAG_POMODORO_STATUS: return "alma_pomodoro?";
    case ALMA_DIAG_POMODORO_OPEN: return "alma_pomodoro=open";
    case ALMA_DIAG_POMODORO_CLOSE: return "alma_pomodoro=close";
    case ALMA_DIAG_LOCATION_STATUS: return "alma_location?";
    case ALMA_DIAG_LOCATION_REFRESH: return "alma_location=refresh";
    case ALMA_DIAG_LEARN_STATUS: return "alma_learn?";
    case ALMA_DIAG_LEARN_OPEN: return "alma_learn=open";
    case ALMA_DIAG_LEARN_CLOSE: return "alma_learn=close";
    case ALMA_DIAG_LEARN_DONE: return "alma_learn=done";
    case ALMA_DIAG_LEARN_LEVEL: return "alma_learn=level:N";
    case ALMA_DIAG_LEARN_ASK: return "alma_learn=ask:a|b";
    default: return "none";
    }
}

}  // namespace

static void alma_register_commands(cJSON *commands)
{
    add_command(commands, "alma.status",
                "Alma remote diagnostics: firmware version, uptime, Wi-Fi SSID and "
                "signal, heap, her four needs, mood, sleeping, growth stage and age, "
                "current outfit, the weather module's last fetch result and its age, "
                "her detected/manual location (or that none is known yet), "
                "Learn English state/level/sessions and the tap-the-answer outcome "
                "(learn_ask_seq, learn_ask_options, learn_answer_index/label/seq), "
                "battery percentage/millivolts/charging/level, the settings portal "
                "URL, and the wireless-update state. No parameters. Use this first when "
                "something about Alma looks wrong on the device.",
                nullptr, nullptr);
    cJSON *required = cJSON_CreateObject();
    cJSON_AddItemToObject(required, "line",
                          string_param("One allow-listed console line, e.g. "
                                       "\"alma_weather=refresh\", \"alma_pet=outfit:3\", "
                                       "\"alma_pet=feed\", \"alma_pet?\", \"alma_weather?\", "
                                       "\"alma_update=check\", or for Learn English "
                                       "tap-the-answer \"alma_learn=ask:ship|sheep\" "
                                       "(2-4 short labels). Anything else is refused."));
    add_command(commands, "alma.console",
                "Run one allow-listed Alma console line remotely (the same lines the "
                "USB serial console takes) and return the fresh status afterwards. "
                "One line per call, at most one accepted line every 2 seconds.",
                required, nullptr);
}

static bool alma_invoke(const char *command, cJSON *params,
                        noise_ctrl_session_generation_t generation,
                        const char *request_id)
{
    if (strcmp(command, "alma.status") == 0) {
        cJSON *payload = cJSON_CreateObject();
        if (!payload) return false;  // let normal dispatch answer "unsupported"
        fill_status(payload);
        queue_result(generation, request_id, ok_result(payload));
        return true;
    }
    if (strcmp(command, "alma.console") == 0) {
        cJSON *line_item = params ? cJSON_GetObjectItem(params, "line") : nullptr;
        if (!cJSON_IsString(line_item) || !line_item->valuestring || !line_item->valuestring[0]) {
            queue_result(generation, request_id,
                         error_result("missing_param", "line (string) is required"));
            return true;
        }
        // Rate-limit accepted lines: one per 2 s, so a bad caller cannot
        // hammer the device. Refused lines do not count.
        static int64_t s_last_console_us;
        int64_t now = esp_timer_get_time();
        if (now - s_last_console_us < 2000000) {
            queue_result(generation, request_id,
                         error_result("rate_limited", "at most one console line every 2 seconds"));
            return true;
        }
        int outfit = -1;
        alma_diag_action_t action = alma_diag_parse(line_item->valuestring, &outfit);
        if (action == ALMA_DIAG_NONE) {
            queue_result(generation, request_id,
                         error_result("not_allowed",
                                      "line is not on the remote console allow-list"));
            return true;
        }
        s_last_console_us = now;
        // Reuse the existing serial-console handlers: same logic, same
        // effects, whether the line came over USB or over the tunnel.
        const char *line = line_item->valuestring;
        bool handled = false;
        switch (action) {
        case ALMA_DIAG_PET_STATUS: case ALMA_DIAG_PET_FEED: case ALMA_DIAG_PET_PET:
        case ALMA_DIAG_PET_SLEEP: case ALMA_DIAG_PET_WAKE: case ALMA_DIAG_PET_OUTFIT:
            handled = alma_pet_console(line);
            break;
        case ALMA_DIAG_WEATHER_STATUS: case ALMA_DIAG_WEATHER_REFRESH:
            handled = alma_weather_console(line);
            break;
        case ALMA_DIAG_UPDATE_STATUS: case ALMA_DIAG_UPDATE_CHECK: case ALMA_DIAG_UPDATE_INSTALL:
            handled = alma_update_console(line);
            break;
        case ALMA_DIAG_BATTERY_STATUS:
            handled = alma_battery_console(line);
            break;
        case ALMA_DIAG_SLEEP_STATUS: case ALMA_DIAG_SLEEP_SLEEP: case ALMA_DIAG_SLEEP_WAKE:
            handled = alma_sleep_console(line);
            break;
        case ALMA_DIAG_SETTINGS_STATUS:
            handled = alma_settings_console(line);
            break;
        case ALMA_DIAG_RITUAL_STATUS: case ALMA_DIAG_RITUAL_GOODNIGHT:
        case ALMA_DIAG_RITUAL_WAKE: case ALMA_DIAG_RITUAL_SKIP:
            handled = alma_ritual_console(line);
            break;
        case ALMA_DIAG_SPINNER_STATUS: case ALMA_DIAG_SPINNER_OPEN:
        case ALMA_DIAG_SPINNER_CLOSE: case ALMA_DIAG_SPINNER_SPIN:
        case ALMA_DIAG_SPINNER_RESET:
            handled = alma_spinner_console(line);
            break;
        case ALMA_DIAG_INTENT_STATUS: case ALMA_DIAG_INTENT_OPEN:
        case ALMA_DIAG_INTENT_CLOSE: case ALMA_DIAG_INTENT_BREATHE:
        case ALMA_DIAG_INTENT_DONE: case ALMA_DIAG_INTENT_TICK:
            handled = alma_intentions_console(line);
            break;
        case ALMA_DIAG_POMODORO_STATUS: case ALMA_DIAG_POMODORO_OPEN:
        case ALMA_DIAG_POMODORO_CLOSE:
            handled = alma_pomodoro_console(line);
            break;
        case ALMA_DIAG_LOCATION_STATUS: case ALMA_DIAG_LOCATION_REFRESH:
            handled = alma_location_console(line);
            break;
        case ALMA_DIAG_LEARN_STATUS: case ALMA_DIAG_LEARN_OPEN:
        case ALMA_DIAG_LEARN_CLOSE: case ALMA_DIAG_LEARN_DONE:
        case ALMA_DIAG_LEARN_LEVEL: case ALMA_DIAG_LEARN_ASK:
            // Panel/level/session-done/answer-buttons only: no console
            // line starts a call, so the microphone can never be
            // opened remotely. An ask the device refuses (asleep,
            // another panel owns the face) reports handled=false and
            // leaves learn_ask_seq unchanged in the fresh status.
            handled = alma_learn_console(line);
            break;
        case ALMA_DIAG_PORTAL_STATUS:
            // No console handler: the fresh status below already carries
            // portal_url. (The portal itself is a web page, not a console.)
            handled = true;
            break;
        default:
            break;
        }
        cJSON *payload = cJSON_CreateObject();
        if (!payload) return false;
        cJSON_AddStringToObject(payload, "line", line);
        cJSON_AddStringToObject(payload, "action", action_name(action));
        cJSON_AddBoolToObject(payload, "handled", handled);
        fill_status(payload);  // fresh status, so the caller sees the effect
        queue_result(generation, request_id, ok_result(payload));
        return true;
    }
    return false;  // not ours: normal SDK dispatch continues
}

#define PRODUCT_CONTROL_INVOKE alma_invoke
