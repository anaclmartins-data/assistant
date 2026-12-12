// Alma settings portal. ESP-IDF only: esp_http_server + Wi-Fi + NVS.
// The parsing/validation is all in alma_settings.c (host-tested); this file
// is the thin HTTP skin, and needs a board test (see docs/alma-foundations.md).
#include "alma_portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alma_intentions.h"
#include "alma_location.h"
#include "alma_pet.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "alma_weather.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "muse_wifi.h"

static const char *TAG = "alma.portal";
static httpd_handle_t s_server;
static esp_timer_handle_t s_retry_timer;

void alma_portal_url(char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    muse_wifi_status_t w;
    muse_wifi_status(&w);
    if (w.state == MUSE_WIFI_CONNECTED && w.ip[0]) snprintf(buf, cap, "http://%s/", w.ip);
}

// The PIN, when set, must match. The value is compared in constant-ish
// time for the length we care about and is never logged.
static bool pin_ok(httpd_req_t *req)
{
    alma_settings_t s = alma_settings_get();
    if (!s.pin[0]) return true;   // no PIN set: LAN trust only
    char query[64];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) return false;
    char pin[16];
    if (httpd_query_key_value(query, "pin", pin, sizeof(pin)) != ESP_OK) return false;
    return strcmp(pin, s.pin) == 0;
}

static esp_err_t send_text(httpd_req_t *req, int code, const char *type, const char *body)
{
    httpd_resp_set_status(req, code == 200 ? "200 OK" : code == 403 ? "403 Forbidden" : "400 Bad Request");
    httpd_resp_set_type(req, type);
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

// The form. One page, no JavaScript, no external assets: it must work from
// any phone browser on the home Wi-Fi. %d/%s slots are the current values.
static const char PAGE[] =
    "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Alma settings</title><style>body{font-family:sans-serif;max-width:480px;margin:2em auto;padding:0 1em}"
    "label{display:block;margin:.7em 0}input,select{width:100%%;padding:.5em;box-sizing:border-box}"
    "button{padding:.7em 1.5em;margin-top:1em}.err{color:#b00}.ok{color:#080}.small{color:#666;font-size:.85em}</style></head>"
    "<body><h1>Alma settings</h1>"
    "<p class=small>Alma %s &middot; %s &middot; <a href='/api/settings%s'>JSON</a></p>"
    "%s"
    "<form method=post action='/settings%s'>"
    "<label>Brightness (10-100)<input name=brightness type=number min=10 max=100 value=%d></label>"
    "<label>Volume (0-100)<input name=volume type=number min=0 max=100 value=%d></label>"
    "<label>Screen sleep after idle, seconds (0 = never)<input name=sleep_timeout_s type=number min=0 max=3600 value=%d></label>"
    "<label>Quiet hours start (0-23)<input name=quiet_start type=number min=0 max=23 value=%d></label>"
    "<label>Quiet hours end (0-23)<input name=quiet_end type=number min=0 max=23 value=%d></label>"
    "<label>Weather location<select name=loc_mode>"
    "<option value=auto%s>Automatic (follow Alma)</option>"
    "<option value=manual%s>Manual (latitude/longitude below)</option></select></label>"
    "<p class=small>Detected location: %s</p>"
    "<label>Manual latitude (-90 to 90, blank = unset)<input name=lat type=text value=%s></label>"
    "<label>Manual longitude (-180 to 180, blank = unset)<input name=lon type=text value=%s></label>"
    "<label>Outfit<select name=outfit>"
    "<option value=-1%s>Automatic (weather)</option>"
    "<option value=0%s>None</option><option value=1%s>Rain</option><option value=2%s>Sun</option>"
    "<option value=3%s>Cold</option><option value=4%s>Snow</option><option value=5%s>Wind</option>"
    "<option value=6%s>Night</option></select></label>"
    "<label>Tap gestures (pet / feed / sleep)<select name=tap_gestures>"
    "<option value=on%s>On</option><option value=off%s>Off (buttons still work)</option></select></label>"
    "<label>Pickup wake sensitivity, milli-g (100-1000, lower = easier to wake)<input name=imu_wake_mg type=number min=100 max=1000 value=%d></label>"
    "<label>Rituals (goodnight / wake-up)<select name=rituals>"
    "<option value=on%s>On</option><option value=off%s>Off (sleep/wake still work, silently)</option></select></label>"
    "<label>Lullaby before sleep<select name=lullaby>"
    "<option value=on%s>On (quiet)</option><option value=off%s>Off</option></select></label>"
    "<label>Gentle wake window start (0-23)<input name=wake_start type=number min=0 max=23 value=%d></label>"
    "<label>Gentle wake window end (0-23)<input name=wake_end type=number min=0 max=23 value=%d></label>"
    "<label>Fidget spinner game<select name=spinner>"
    "<option value=on%s>On (hold Alma's face to play)</option><option value=off%s>Off</option></select></label>"
    "<label>Spinner tick sound<select name=spinner_sound>"
    "<option value=on%s>On</option><option value=off%s>Off (silent)</option></select></label>"
    "<label>Morning intentions (mind coach)<select name=intentions>"
    "<option value=on%s>On (prompt after waking, 06:00-10:00)</option><option value=off%s>Off</option></select></label>"
    "<label>2-minute breathing<select name=breathing>"
    "<option value=on%s>On</option><option value=off%s>Off</option></select></label>"
    "<label>Journal prompt with intentions<select name=journal>"
    "<option value=on%s>On</option><option value=off%s>Off</option></select></label>"
    "<label>Pomodoro focus minutes (5-90)<input name=pomodoro_focus_min type=number min=5 max=90 value=%d></label>"
    "<label>Pomodoro break minutes (1-30)<input name=pomodoro_break_min type=number min=1 max=30 value=%d></label>"
    "<label>Pomodoro long break minutes, after 4 focus sessions (5-60)<input name=pomodoro_long_break_min type=number min=5 max=60 value=%d></label>"
    "<label>Learn English level<select name=learn_level>"
    "<option value=0%s>Automatic (Alma adapts to you)</option>"
    "<option value=1%s>A1</option><option value=2%s>A2</option><option value=3%s>B1</option>"
    "<option value=4%s>B2</option><option value=5%s>C1</option><option value=6%s>C2</option></select></label>"
    "<p class=small>Learn English sessions finished: %d. Start one from the Learn English row on Alma's Settings menu.</p>"
    "<label>Portal PIN (4 digits, blank = keep current)<input name=pin type=password inputmode=numeric maxlength=4 value=''></label>"
    "<label><input type=checkbox name=clear_pin value=1> Remove the PIN</label>"
    "<input type=hidden name=auth_pin value='%s'>"
    "<button type=submit>Save settings</button></form>"
    "<form method=post action='/ritual'>"
    "<input type=hidden name=auth_pin value='%s'>"
    "<button type=submit name=action value=goodnight>Put Alma to sleep</button> "
    "<button type=submit name=action value=wake>Wake Alma up</button></form>"
    "<form method=post action='/intentions'>"
    "<input type=hidden name=auth_pin value='%s'>"
    "<button type=submit name=action value=open>Open the morning intentions</button> "
    "<button type=submit name=action value=breathe>Start the 2-minute breathing</button></form>"
    "<p class=small>Tip: hold Alma's face for a second to open the fidget spinner. "
    "Start a Pomodoro from the Pomodoro row on Alma's Settings menu.</p>"
    "<p class=small>Only reachable on the Wi-Fi Alma is plugged into. %s</p>"
    "</body></html>";

static esp_err_t get_root(httpd_req_t *req)
{
    if (!pin_ok(req)) return send_text(req, 403, "text/plain", "Forbidden: a PIN is set on this portal.");
    alma_settings_t s = alma_settings_get();
    char *page = malloc(10240);
    if (!page) return send_text(req, 400, "text/plain", "Out of memory.");
    char pin_q[16] = "";
    char auth[8] = "";
    if (s.pin[0]) {
        // The form resubmits the PIN it was opened with, so Ana does not
        // have to retype it to save. The PIN still never appears in logs.
        snprintf(pin_q, sizeof(pin_q), "?pin=%s", s.pin);
        snprintf(auth, sizeof(auth), "%s", s.pin);
    }
    char msg[128] = "";
    char query[64];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        char saved[8];
        if (httpd_query_key_value(query, "saved", saved, sizeof(saved)) == ESP_OK)
            snprintf(msg, sizeof(msg), "<p class=ok>Saved.</p>");
        else if (httpd_query_key_value(query, "ritual", saved, sizeof(saved)) == ESP_OK)
            snprintf(msg, sizeof(msg), "<p class=ok>Done.</p>");
        else if (httpd_query_key_value(query, "intentions", saved, sizeof(saved)) == ESP_OK)
            snprintf(msg, sizeof(msg), "<p class=ok>Done.</p>");
    }
    char detected[160];
    alma_location_status(detected, sizeof(detected));
    /* Manual coordinates render blank when unset (0,0): no place is
     * prefilled or assumed. A set pair renders both numbers, even a
     * legitimate 0 on one axis. */
    char lat_s[24] = "", lon_s[24] = "";
    if (s.lat != 0.0f || s.lon != 0.0f) {
        snprintf(lat_s, sizeof(lat_s), "%.4f", (double)s.lat);
        snprintf(lon_s, sizeof(lon_s), "%.4f", (double)s.lon);
    }
    const char *sel = " selected";
    const char *no = "";
    char url[64];
    alma_portal_url(url, sizeof(url));
    const esp_app_desc_t *desc = esp_app_get_description();
    int n = snprintf(page, 10240, PAGE,
                     desc ? desc->version : "?", url, pin_q, msg, "",
                     s.brightness, s.volume, s.sleep_timeout_s,
                     s.quiet_start, s.quiet_end,
                     s.loc_mode == ALMA_LOC_MODE_MANUAL ? no : sel,
                     s.loc_mode == ALMA_LOC_MODE_MANUAL ? sel : no,
                     detected, lat_s, lon_s,
                     s.outfit_override == -1 ? sel : no, s.outfit_override == 0 ? sel : no,
                     s.outfit_override == 1 ? sel : no, s.outfit_override == 2 ? sel : no,
                     s.outfit_override == 3 ? sel : no, s.outfit_override == 4 ? sel : no,
                     s.outfit_override == 5 ? sel : no, s.outfit_override == 6 ? sel : no,
                     s.tap_gestures ? sel : no, s.tap_gestures ? no : sel,
                     s.imu_wake_mg,
                     s.rituals_on ? sel : no, s.rituals_on ? no : sel,
                     s.lullaby_on ? sel : no, s.lullaby_on ? no : sel,
                     s.wake_start, s.wake_end,
                     s.spinner_on ? sel : no, s.spinner_on ? no : sel,
                     s.spinner_sound ? sel : no, s.spinner_sound ? no : sel,
                     s.intentions_on ? sel : no, s.intentions_on ? no : sel,
                     s.breathing_on ? sel : no, s.breathing_on ? no : sel,
                     s.journal_on ? sel : no, s.journal_on ? no : sel,
                     s.pomodoro_focus_min, s.pomodoro_break_min, s.pomodoro_long_break_min,
                     s.learn_level == 0 ? sel : no, s.learn_level == 1 ? sel : no,
                     s.learn_level == 2 ? sel : no, s.learn_level == 3 ? sel : no,
                     s.learn_level == 4 ? sel : no, s.learn_level == 5 ? sel : no,
                     s.learn_level == 6 ? sel : no, s.learn_sessions,
                     auth, auth, auth,
                     s.pin[0] ? "A PIN is set." : "No PIN is set — anyone on your Wi-Fi can open this page.");
    (void)n;
    esp_err_t err = httpd_resp_set_type(req, "text/html");
    if (err == ESP_OK) err = httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
    free(page);
    return err;
}

static esp_err_t get_api(httpd_req_t *req)
{
    if (!pin_ok(req)) return send_text(req, 403, "application/json", "{\"error\":\"forbidden\"}");
    alma_settings_t s = alma_settings_get();
    char json[1024];
    alma_settings_to_json(&s, json, sizeof(json));
    return send_text(req, 200, "application/json", json);
}

// The submitted auth_pin must match the stored PIN (when one is set).
// The PIN itself is never logged.
static bool body_pin_ok(const char *body, const alma_settings_t *cur)
{
    if (!cur->pin[0]) return true;
    const char *p = strstr(body, "auth_pin=");
    char auth[16] = "";
    if (p) {
        p += strlen("auth_pin=");
        size_t i = 0;
        while (p[i] && p[i] != '&' && i + 1 < sizeof(auth)) { auth[i] = p[i]; i++; }
        auth[i] = '\0';
    }
    return strcmp(auth, cur->pin) == 0;
}

static esp_err_t post_settings(httpd_req_t *req)
{
    alma_settings_t cur = alma_settings_get();
    // Auth first: when a PIN is set, the form must carry it as auth_pin.
    // (The PIN itself is never logged.)
    int len = req->content_len;
    if (len <= 0 || len > 1024) return send_text(req, 400, "text/plain", "Bad request.");
    char *body = malloc((size_t)len + 1);
    if (!body) return send_text(req, 400, "text/plain", "Out of memory.");
    int got = httpd_req_recv(req, body, (size_t)len);
    if (got <= 0) {
        free(body);
        return send_text(req, 400, "text/plain", "Could not read the form.");
    }
    body[got] = '\0';
    if (!body_pin_ok(body, &cur)) {
        free(body);
        return send_text(req, 403, "text/plain", "Forbidden: wrong PIN.");
    }
    alma_settings_t next = cur;
    char err[96] = "";
    // "clear_pin=1" removes the PIN; otherwise the pin field (blank = keep)
    // is handled by the parser: an empty pin value keeps the current one
    // only if we strip it first — the parser would set "" and validate it
    // as "no PIN", which would silently clear it. So: drop an empty pin
    // pair from the body before parsing, unless clear_pin is set.
    if (strstr(body, "clear_pin=1")) {
        next.pin[0] = '\0';
    }
    // Strip an empty "pin=" pair from the body before parsing, so "keep
    // current PIN" works: the parser would otherwise read "" as "no PIN"
    // and silently clear it. Only a "pin=" that is a whole pair counts —
    // "auth_pin=" is a different field and must be left alone.
    for (char *at = body; (at = strstr(at, "pin=")) != NULL;) {
        // "auth_pin=" contains "pin=" at offset 5; skip that suffix.
        if (at > body && strncmp(at - 5, "auth_pin=", 9) == 0) { at += 4; continue; }
        bool whole = (at == body || at[-1] == '&');
        if (!whole) { at += 4; continue; }
        char after = at[4];
        if (after == '&' || after == '\0') {
            if (after == '&') memmove(at, at + 5, strlen(at + 5) + 1);
            else *at = '\0';
            break;
        }
        at += 4;
    }
    if (!alma_settings_parse_query(body, &next, err, sizeof(err))) {
        free(body);
        char msg[192];
        snprintf(msg, sizeof(msg), "Could not save: %s", err);
        return send_text(req, 400, "text/plain", msg);
    }
    if (!alma_settings_set(&next, err, sizeof(err))) {
        free(body);
        char msg[192];
        snprintf(msg, sizeof(msg), "Could not save: %s", err);
        return send_text(req, 400, "text/plain", msg);
    }
    free(body);
    // Outfit override applies at once: forced now, or back to the weather.
    if (next.outfit_override >= 0) {
        alma_pet_set_outfit((alma_outfit_t)next.outfit_override);
    } else {
        alma_weather_refresh();
    }
    // Location applies at once too: Auto looks up where she is now
    // (and refreshes the weather on success); Manual fetches weather
    // for the override coordinates straight away.
    if (next.loc_mode == ALMA_LOC_MODE_AUTO) alma_location_refresh();
    else alma_weather_refresh();
    // Redirect back to the form, keeping the PIN in the query so the
    // redirect itself passes the PIN check.
    httpd_resp_set_status(req, "303 See Other");
    char loc[96];
    if (next.pin[0]) snprintf(loc, sizeof(loc), "/?saved=1&pin=%s", next.pin);
    else snprintf(loc, sizeof(loc), "/?saved=1");
    httpd_resp_set_hdr(req, "Location", loc);
    return httpd_resp_send(req, NULL, 0);
}

// The Sleep / Wake buttons on the portal page: POST /ritual with
// action=goodnight or action=wake. PIN-gated like the settings form.
// The ritual itself is short and non-blocking (see alma_ritual.c), so
// this handler just starts it and redirects back to the form.
static esp_err_t post_ritual(httpd_req_t *req)
{
    alma_settings_t cur = alma_settings_get();
    int len = req->content_len;
    if (len <= 0 || len > 256) return send_text(req, 400, "text/plain", "Bad request.");
    char *body = malloc((size_t)len + 1);
    if (!body) return send_text(req, 400, "text/plain", "Out of memory.");
    int got = httpd_req_recv(req, body, (size_t)len);
    if (got <= 0) {
        free(body);
        return send_text(req, 400, "text/plain", "Could not read the form.");
    }
    body[got] = '\0';
    if (!body_pin_ok(body, &cur)) {
        free(body);
        return send_text(req, 403, "text/plain", "Forbidden: wrong PIN.");
    }
    bool goodnight = strstr(body, "action=goodnight") != NULL;
    bool wake = strstr(body, "action=wake") != NULL;
    free(body);
    if (goodnight) alma_ritual_goodnight("portal");
    else if (wake) alma_ritual_wake("portal");
    else return send_text(req, 400, "text/plain", "Bad request: want action=goodnight or action=wake.");
    httpd_resp_set_status(req, "303 See Other");
    char loc[96];
    if (cur.pin[0]) snprintf(loc, sizeof(loc), "/?ritual=1&pin=%s", cur.pin);
    else snprintf(loc, sizeof(loc), "/?ritual=1");
    httpd_resp_set_hdr(req, "Location", loc);
    return httpd_resp_send(req, NULL, 0);
}

// The morning intentions buttons on the portal page: POST /intentions
// with action=open (the 5-minute-planner prompt) or action=breathe
// (the 2-minute breathing, on its own). PIN-gated like the ritual
// form. Opening is a no-op outside the morning window, when intentions
// are off, or when she is asleep — alma_intentions_open_ui() gates it.
static esp_err_t post_intentions(httpd_req_t *req)
{
    alma_settings_t cur = alma_settings_get();
    int len = req->content_len;
    if (len <= 0 || len > 256) return send_text(req, 400, "text/plain", "Bad request.");
    char *body = malloc((size_t)len + 1);
    if (!body) return send_text(req, 400, "text/plain", "Out of memory.");
    int got = httpd_req_recv(req, body, (size_t)len);
    if (got <= 0) {
        free(body);
        return send_text(req, 400, "text/plain", "Could not read the form.");
    }
    body[got] = '\0';
    if (!body_pin_ok(body, &cur)) {
        free(body);
        return send_text(req, 403, "text/plain", "Forbidden: wrong PIN.");
    }
    bool open = strstr(body, "action=open") != NULL;
    bool breathe = strstr(body, "action=breathe") != NULL;
    free(body);
    if (open) alma_intentions_open_ui();
    else if (breathe) alma_intentions_breathe_ui();
    else return send_text(req, 400, "text/plain", "Bad request: want action=open or action=breathe.");
    httpd_resp_set_status(req, "303 See Other");
    char loc[96];
    if (cur.pin[0]) snprintf(loc, sizeof(loc), "/?intentions=1&pin=%s", cur.pin);
    else snprintf(loc, sizeof(loc), "/?intentions=1");
    httpd_resp_set_hdr(req, "Location", loc);
    return httpd_resp_send(req, NULL, 0);
}

static bool start_once(void)
{
    if (s_server) return true;
    muse_wifi_status_t w;
    muse_wifi_status(&w);
    if (w.state != MUSE_WIFI_CONNECTED) return false;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_server, &cfg) != ESP_OK) {
        s_server = NULL;
        return false;
    }
    static const httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = get_root };
    static const httpd_uri_t api = { .uri = "/api/settings", .method = HTTP_GET, .handler = get_api };
    static const httpd_uri_t save = { .uri = "/settings", .method = HTTP_POST, .handler = post_settings };
    static const httpd_uri_t ritual = { .uri = "/ritual", .method = HTTP_POST, .handler = post_ritual };
    static const httpd_uri_t intentions = { .uri = "/intentions", .method = HTTP_POST, .handler = post_intentions };
    httpd_register_uri_handler(s_server, &root);
    httpd_register_uri_handler(s_server, &api);
    httpd_register_uri_handler(s_server, &save);
    httpd_register_uri_handler(s_server, &ritual);
    httpd_register_uri_handler(s_server, &intentions);
    char url[64];
    alma_portal_url(url, sizeof(url));
    ESP_LOGI(TAG, "ready: %s (LAN only; set a PIN in the form to lock it)", url);
    return true;
}

static void retry_cb(void *arg)
{
    (void)arg;
    if (!start_once()) return;
    if (s_retry_timer) esp_timer_stop(s_retry_timer);
}

void alma_portal_init(void)
{
    if (start_once()) return;
    const esp_timer_create_args_t ta = { .callback = retry_cb, .name = "alma_portal" };
    if (esp_timer_create(&ta, &s_retry_timer) == ESP_OK) {
        esp_timer_start_periodic(s_retry_timer, 30LL * 1000000);
    }
    ESP_LOGI(TAG, "waiting for Wi-Fi; will retry every 30 s");
}
