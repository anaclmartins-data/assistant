// Alma location -> weather. See alma_location.h for the design.
// The lookup runs in its own low-priority task, never on the voice
// path: a slow or failed lookup only means the weather keeps using
// the last known coordinates.
#include "alma_location.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ALMA_LOCATION_HOST_TEST
#include <time.h>

#include "alma_weather.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define LOCATION_URL "https://ipwho.is/"
#define BODY_MAX 4096
#define SUCCESS_DELAY_S (6 * 60 * 60)   // a few lookups a day, well under the free limit
#define FAILURE_DELAY_S (60 * 60)       // offline/DNS trouble: try again in an hour

/* ---------------------------------------------------------------------------
 * Pure logic: reply parser, arbitration, URL, retry policy (no JSON library,
 * same hand-parser style as alma_weather.c).
 * ------------------------------------------------------------------------- */

bool alma_location_coords_valid(float lat, float lon)
{
    if (lat < -90.0f || lat > 90.0f || lon < -180.0f || lon > 180.0f) return false;
    if (lat == 0.0f && lon == 0.0f) return false;   // no real network reports 0,0
    return true;
}

/* Find "key":<number> and read the number, tolerating whitespace around
 * the colon. A quoted string value is not a match; the search continues
 * past it (same rule as the weather parser). */
static bool find_number(const char *json, const char *key, double *out)
{
    char pat[32];
    if (snprintf(pat, sizeof(pat), "\"%s\"", key) < 0) return false;
    size_t pat_len = strlen(pat);
    const char *p = json;
    while (p) {
        p = strstr(p, pat);
        if (!p) return false;
        const char *q = p + pat_len;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (*q != ':') { p = p + pat_len; continue; }
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        char *end = NULL;
        double v = strtod(q, &end);
        if (end && end > q) {
            *out = v;
            return true;
        }
        p = q;   /* value was not a number: keep looking */
    }
    return false;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Append one Unicode code point as UTF-8, truncating to fit. */
static void append_utf8(char *buf, size_t cap, size_t *n, unsigned cp)
{
    char tmp[4];
    int len;
    if (cp < 0x80) {
        tmp[0] = (char)cp; len = 1;
    } else if (cp < 0x800) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        len = 2;
    } else {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        len = 3;
    }
    for (int i = 0; i < len && *n + 1 < cap; i++) buf[(*n)++] = tmp[i];
}

/* Find "key":"<string>" and copy the string out, decoding JSON escapes
 * (including \uXXXX; surrogate halves become '?'). Returns false when
 * the key is absent or its value is not a string. */
static bool find_string(const char *json, const char *key, char *out, size_t cap)
{
    if (cap == 0) return false;
    out[0] = '\0';
    char pat[32];
    if (snprintf(pat, sizeof(pat), "\"%s\"", key) < 0) return false;
    size_t pat_len = strlen(pat);
    const char *p = json;
    while (p) {
        p = strstr(p, pat);
        if (!p) return false;
        const char *q = p + pat_len;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (*q != ':') { p = p + pat_len; continue; }
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (*q != '"') return false;   /* present but not a string */
        q++;
        size_t n = 0;
        while (*q && *q != '"') {
            if (*q == '\\' && q[1]) {
                q++;
                switch (*q) {
                case 'n': case 'r': case 't': case 'b': case 'f':
                    if (n + 1 < cap) out[n++] = ' ';
                    q++;
                    break;
                case 'u': {
                    int v = 0;
                    bool ok = true;
                    for (int i = 1; i <= 4; i++) {
                        int h = hex_digit(q[i]);
                        if (h < 0) { ok = false; break; }
                        v = v * 16 + h;
                    }
                    if (!ok) { q++; break; }
                    q += 5;
                    if (v >= 0xD800 && v <= 0xDFFF) v = '?';   /* surrogate half */
                    if (v == 0) v = ' ';
                    append_utf8(out, cap, &n, (unsigned)v);
                    break;
                }
                default:   /* \" \\ \/ and anything else: the char itself */
                    if (n + 1 < cap) out[n++] = *q;
                    q++;
                    break;
                }
            } else {
                if (n + 1 < cap) out[n++] = *q;
                q++;
            }
        }
        out[n] = '\0';
        return *q == '"';   /* unterminated string is not a match */
    }
    return false;
}

bool alma_location_parse(const char *json, alma_loc_detected_t *out)
{
    if (!json || !out) return false;
    memset(out, 0, sizeof(*out));
    /* Error body: {"success":false,"message":"Rate limit exceeded",...}.
     * Tolerate whitespace: look for the key, then a false value. */
    const char *succ = strstr(json, "\"success\"");
    if (succ) {
        const char *q = succ + strlen("\"success\"");
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r' || *q == ':') q++;
        if (strncmp(q, "false", 5) == 0) return false;
    }
    double lat = 0, lon = 0;
    if (!find_number(json, "latitude", &lat)) return false;
    if (!find_number(json, "longitude", &lon)) return false;
    if (!alma_location_coords_valid((float)lat, (float)lon)) return false;
    out->lat = (float)lat;
    out->lon = (float)lon;
    find_string(json, "city", out->city, sizeof(out->city));
    find_string(json, "country", out->country, sizeof(out->country));
    /* The names come from a third-party server: keep letters, digits, spaces,
     * - . , ' and UTF-8 bytes only (no markup or control characters), so they
     * are safe wherever they are shown (portal page, status text, logs). */
    char *names[2] = { out->city, out->country };
    for (int k = 0; k < 2; k++) {
        char *w = names[k];
        for (const char *r = names[k]; *r; r++) {
            unsigned char c = (unsigned char)*r;
            if (isalnum(c) || c == ' ' || c == '-' || c == '.' || c == ',' || c == '\'' || c >= 0x80) *w++ = *r;
        }
        *w = '\0';
    }
    return true;
}

alma_loc_source_t alma_location_effective(const alma_settings_t *s, float *lat, float *lon)
{
    alma_settings_t d;
    alma_settings_defaults(&d);
    if (!s) s = &d;
    alma_loc_source_t source;
    float la = 0.0f, lo = 0.0f;
    if (s->loc_mode == ALMA_LOC_MODE_MANUAL) {
        /* Manual mode is Ana's explicit choice: only her coordinates
         * count, and unset/invalid ones mean no location at all —
         * never a guessed place, and never the detected cache she
         * switched away from. */
        if (alma_location_coords_valid(s->lat, s->lon)) {
            source = ALMA_LOC_MANUAL;
            la = s->lat;
            lo = s->lon;
        } else {
            source = ALMA_LOC_NONE;
        }
    } else if (alma_location_coords_valid(s->loc_lat, s->loc_lon)
               && (s->loc_at > 0 || s->loc_city[0] != '\0')) {
        /* A detected location is on file. loc_at can be 0 when the
         * clock was unset at detection time; the city still proves a
         * real lookup happened. */
        source = ALMA_LOC_AUTO;
        la = s->loc_lat;
        lo = s->loc_lon;
    } else {
        /* Nothing detected yet and no override: no location. The
         * weather fetch is skipped rather than dressed for a place
         * Alma has no reason to believe she is. */
        source = ALMA_LOC_NONE;
    }
    if (lat) *lat = la;
    if (lon) *lon = lo;
    return source;
}

const char *alma_location_source_name(alma_loc_source_t source)
{
    switch (source) {
    case ALMA_LOC_MANUAL: return "manual";
    case ALMA_LOC_AUTO: return "auto";
    default: return "none";
    }
}

void alma_location_weather_url(char *buf, size_t cap, float lat, float lon)
{
    if (!buf || cap == 0) return;
    snprintf(buf, cap,
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,weather_code,wind_speed_10m&timezone=auto",
             (double)lat, (double)lon);
}

int alma_location_next_delay_s(bool success, int http_status)
{
    if (success) return SUCCESS_DELAY_S;
    if (http_status == 429) return SUCCESS_DELAY_S;   /* rate-limited: back right off */
    return FAILURE_DELAY_S;
}

void alma_location_describe(const alma_settings_t *s, int64_t now_epoch,
                            char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    alma_settings_t d;
    alma_settings_defaults(&d);
    if (!s) s = &d;
    float lat = 0, lon = 0;
    alma_loc_source_t source = alma_location_effective(s, &lat, &lon);
    if (source == ALMA_LOC_MANUAL) {
        snprintf(buf, cap, "%.2f,%.2f (manual)", (double)lat, (double)lon);
        return;
    }
    if (source == ALMA_LOC_NONE) {
        snprintf(buf, cap, "%s",
                 s->loc_mode == ALMA_LOC_MODE_MANUAL
                     ? "manual location not set"
                     : "location not detected yet");
        return;
    }
    /* Auto: name the place when the lookup gave one, plus the age when
     * both clocks are sane enough to compute it. */
    char place[72] = "";
    if (s->loc_city[0] && s->loc_country[0])
        snprintf(place, sizeof(place), "%s, %s ", s->loc_city, s->loc_country);
    else if (s->loc_city[0])
        snprintf(place, sizeof(place), "%s ", s->loc_city);
    else if (s->loc_country[0])
        snprintf(place, sizeof(place), "%s ", s->loc_country);
    char age[40] = "";
    if (now_epoch > 0 && s->loc_at > 0 && now_epoch >= s->loc_at) {
        int64_t ago = now_epoch - s->loc_at;
        if (ago < 120) snprintf(age, sizeof(age), ", detected just now");
        else if (ago < 3600) snprintf(age, sizeof(age), ", detected %lldm ago",
                                      (long long)(ago / 60));
        else if (ago < 48 * 3600) snprintf(age, sizeof(age), ", detected %lldh ago",
                                           (long long)(ago / 3600));
        else snprintf(age, sizeof(age), ", detected %lldd ago",
                      (long long)(ago / 86400));
    }
    snprintf(buf, cap, "%s%.2f,%.2f (auto%s)", place,
             (double)lat, (double)lon, age);
}

#ifndef ALMA_LOCATION_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF lookup: boot + every 6 h, in its own task.
 * ------------------------------------------------------------------------- */

static const char *TAG = "alma.location";

typedef struct { char buf[BODY_MAX]; size_t len; } body_t;

static bool s_running;
static esp_timer_handle_t s_timer;
static char s_last[128] = "not looked up yet";
static int64_t s_last_us = -1;   // esp_timer time the last attempt finished, -1 = never

void alma_location_last(char *buf, size_t cap, int64_t *age_s)
{
    if (buf && cap) snprintf(buf, cap, "%s", s_last);
    if (age_s) *age_s = s_last_us < 0 ? -1 : (esp_timer_get_time() - s_last_us) / 1000000;
}

void alma_location_status(char *buf, size_t cap)
{
    alma_settings_t s = alma_settings_get();
    int64_t now = (int64_t)time(NULL);
    /* Before the phone sets the clock, time() is near the epoch; pass 0
     * so the age is omitted instead of invented. */
    if (now < 1700000000) now = 0;
    alma_location_describe(&s, now, buf, cap);
}

static esp_err_t on_http(esp_http_client_event_t *e)
{
    if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data_len > 0) {
        body_t *b = e->user_data;
        size_t n = (size_t)e->data_len;
        if (b->len + n < sizeof(b->buf)) { memcpy(b->buf + b->len, e->data, n); b->len += n; b->buf[b->len] = 0; }
    }
    return ESP_OK;
}

static void schedule_next(int delay_s)
{
    if (!s_timer) return;
    esp_timer_stop(s_timer);
    esp_timer_start_once(s_timer, (int64_t)delay_s * 1000000);
}

static void lookup_task(void *arg)
{
    (void)arg;
    body_t *b = calloc(1, sizeof(*b));
    if (!b) {
        ESP_LOGW(TAG, "out of memory, keeping last known location");
        snprintf(s_last, sizeof(s_last), "lookup skipped: out of memory (keeping last known)");
        s_last_us = esp_timer_get_time();
        schedule_next(FAILURE_DELAY_S);
        s_running = false;
        vTaskDelete(NULL);
        return;
    }
    esp_http_client_config_t cfg = {
        .url = LOCATION_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_http,
        .user_data = b,
        .timeout_ms = 15000,
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_err_t err = c ? esp_http_client_perform(c) : ESP_FAIL;
    int status = c ? esp_http_client_get_status_code(c) : 0;
    if (c) esp_http_client_cleanup(c);

    alma_loc_detected_t det;
    bool ok = err == ESP_OK && status == 200 && alma_location_parse(b->buf, &det);
    if (!ok) {
        /* Offline, rate-limited, malformed: keep the last known
         * location. Nothing blocks on this; the weather fetch carries
         * on with the previous coordinates. */
        ESP_LOGW(TAG, "lookup failed (%s, HTTP %d), keeping last known location",
                 esp_err_to_name(err), status);
        snprintf(s_last, sizeof(s_last), "lookup failed, HTTP %d (keeping last known)", status);
        schedule_next(alma_location_next_delay_s(false, status));
        goto out;
    }
    {
        alma_settings_t next = alma_settings_get();
        next.loc_lat = det.lat;
        next.loc_lon = det.lon;
        snprintf(next.loc_city, sizeof(next.loc_city), "%s", det.city);
        snprintf(next.loc_country, sizeof(next.loc_country), "%s", det.country);
        int64_t now = (int64_t)time(NULL);
        next.loc_at = now >= 1700000000 ? now : 0;   // 0 = clock was unset
        char serr[64] = "";
        if (!alma_settings_set(&next, serr, sizeof(serr))) {
            ESP_LOGW(TAG, "could not save detected location: %s", serr);
            snprintf(s_last, sizeof(s_last), "lookup ok but save failed: %s", serr);
            schedule_next(FAILURE_DELAY_S);
            goto out;
        }
        char desc[128];
        alma_location_status(desc, sizeof(desc));
        snprintf(s_last, sizeof(s_last), "%s", desc);
        ESP_LOGI(TAG, "location: %s", desc);
        schedule_next(alma_location_next_delay_s(true, status));
        /* Dress for the new place now, not at the next 30-minute fetch.
         * In Manual mode the fetch still uses the manual coordinates,
         * so this is harmless there too. */
        alma_weather_refresh();
    }
out:
    s_last_us = esp_timer_get_time();
    free(b);
    s_running = false;
    vTaskDelete(NULL);
}

bool alma_location_refresh(void)
{
    if (s_running) return false;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < 20 * 1024) {
        snprintf(s_last, sizeof(s_last), "lookup skipped: low heap (keeping last known)");
        s_last_us = esp_timer_get_time();
        return false;
    }
    s_running = true;
    if (xTaskCreate(lookup_task, "alma_loc", 6144, NULL, 4, NULL) != pdPASS) {
        snprintf(s_last, sizeof(s_last), "lookup skipped: task create failed (keeping last known)");
        s_last_us = esp_timer_get_time();
        s_running = false;
        return false;
    }
    return true;
}

static void timer_cb(void *arg)
{
    (void)arg;
    /* Automatic lookups only in Auto mode: in Manual mode Alma does not
     * ask the location service anything. The timer keeps ticking so
     * switching back to Auto resumes within one cycle (the portal also
     * triggers an immediate lookup on save). */
    if (alma_settings_get().loc_mode == ALMA_LOC_MODE_MANUAL) {
        schedule_next(SUCCESS_DELAY_S);
        return;
    }
    if (!alma_location_refresh()) schedule_next(FAILURE_DELAY_S);
}

void alma_location_init(void)
{
    const esp_timer_create_args_t ta = { .callback = timer_cb, .name = "alma_loc" };
    if (esp_timer_create(&ta, &s_timer) == ESP_OK) {
        /* First lookup shortly after boot, once Wi-Fi has had a chance
         * to come up — plugging in somewhere new is noticed then, even
         * when the persisted location is only an hour old. */
        esp_timer_start_once(s_timer, 45LL * 1000000);
    }
    char desc[128];
    alma_location_status(desc, sizeof(desc));
    ESP_LOGI(TAG, "ready: %s", desc);
}

bool alma_location_console(const char *line)
{
    static const char P[] = "alma_location";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    bool ok = true;
    if (!strcmp(a, "=refresh")) ok = alma_location_refresh();
    else if (strcmp(a, "?") != 0) return false;
    char desc[128];
    alma_location_status(desc, sizeof(desc));
    printf("@alma_location %s started=%s %s last=%s\n", ok ? "ok" : "busy",
           ok ? "yes" : "no", desc, s_last);
    fflush(stdout);
    return true;
}
#endif /* ALMA_LOCATION_HOST_TEST */
