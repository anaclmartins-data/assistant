// Alma weather -> outfit. See alma_weather.h for the mapping and the API.
// Fetch runs in its own low-priority task, never on the voice path: a slow
// or failed fetch only means the outfit stays as it was.
#include "alma_weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alma_location.h"
#include "alma_outfit.h"
#include "alma_settings.h"

#ifndef ALMA_WEATHER_HOST_TEST
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

// Location follows Alma (alma_location.c): manual portal override
// (when set) > IP-detected > no location (fetch skipped), and the
// Open-Meteo timezone follows
// the coordinates (timezone=auto). The night outfit window is still
// quiet hours, which follow the phone-set UTC offset — separate from
// the weather timezone, unchanged here.
#define BODY_MAX 2048

#ifndef ALMA_WEATHER_HOST_TEST
static const char *TAG = "alma.weather";
#endif

/* ---------------------------------------------------------------------------
 * Pure logic: mapping + tiny hand parser (no JSON library).
 * ------------------------------------------------------------------------- */

static bool is_snow_code(int code)
{
    return code == 71 || code == 73 || code == 75 || code == 77 || code == 85 || code == 86;
}

static bool is_rain_code(int code)
{
    return code == 51 || code == 53 || code == 55 || code == 61 || code == 63 || code == 65
        || code == 80 || code == 81 || code == 82 || code == 95;
}

alma_outfit_t alma_weather_outfit(float temp_c, int code, float wind_kmh, bool is_night)
{
    if (is_snow_code(code)) return ALMA_OUTFIT_SNOW;
    if (is_rain_code(code)) return ALMA_OUTFIT_RAIN;
    if (temp_c < 15.0f) return ALMA_OUTFIT_COLD;
    if (temp_c >= 25.0f && (code == 0 || code == 1)) return ALMA_OUTFIT_SUN;
    (void)wind_kmh;   /* wind is an overlay now (alma_weather_windy), never an outfit by itself */
    if (is_night) return ALMA_OUTFIT_NIGHT;
    return ALMA_OUTFIT_NONE;
}

/* Sunglasses go on over whatever she wears whenever the sky is clear in the
 * daytime, cold or not (a sunny 12 C day in winter: beanie, scarf AND shades). */
bool alma_weather_shades(int code, bool is_night)
{
    return !is_night && (code == 0 || code == 1);
}

/* Wind overlay: gusts, lean and a streaming bow ribbon over whatever she wears
 * (cold + windy = the cold outfit blown about). 20 km/h is a moderate breeze. */
bool alma_weather_windy(float wind_kmh)
{
    return wind_kmh >= 20.0f;
}

/* Background clouds: 0 none, 1 partly cloudy (code 2), 2 overcast or fog (3, 45, 48). */
int alma_weather_clouds(int code)
{
    if (code == 2) return 1;
    if (code == 3 || code == 45 || code == 48) return 2;
    return 0;
}

/* Find "key":<number> between [begin, end) and read the number, tolerating
 * whitespace around the colon. The key must be followed by a JSON number:
 * a quoted string value (e.g. "°C") is not a match, the search continues
 * past it instead of failing outright. */
static bool find_number_in(const char *begin, const char *end, const char *key, double *out)
{
    if (!begin || !end || !key || !out) return false;
    char pat[32];
    if (snprintf(pat, sizeof(pat), "\"%s\"", key) < 0) return false;
    size_t pat_len = strlen(pat);
    const char *p = begin;
    while (p && p + pat_len <= end) {
        p = strstr(p, pat);
        if (!p || p + pat_len > end) return false;
        const char *q = p + pat_len;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++;
        if (q >= end || *q != ':') { p = p + pat_len; continue; }
        q++;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r')) q++;
        if (q >= end) return false;
        char *num_end = NULL;
        double v = strtod(q, &num_end);
        if (num_end != NULL && num_end > q && num_end <= end) {
            *out = v;
            return true;
        }
        /* Value was not a number (e.g. a units string): keep looking. */
        p = q;
    }
    return false;
}

bool alma_weather_parse(const char *json, float *temp_c, int *code, float *wind_kmh)
{
    if (!json) return false;
    /* BUG (fixed 2026-12-08): the old parser searched the whole body for
     * "temperature_2m": etc. The live Open-Meteo reply puts a
     * "current_units" object BEFORE "current", and it contains the same
     * keys with string values ("temperature_2m":"°C", "weather_code":
     * "wmo code", "wind_speed_10m":"km/h"). strtod on the opening quote
     * of "°C" parsed nothing, so every live fetch reported "parse
     * failed" and the outfit never changed. The host test never caught
     * it because its sample omitted current_units. Now we only look
     * inside the "current" object, whose values are real numbers. */
    const char *cur = strstr(json, "\"current\"");
    if (!cur) return false;
    const char *colon = strchr(cur, ':');
    if (!colon) return false;
    const char *p = colon + 1;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '{') return false;
    const char *obj_end = strchr(p, '}');
    if (!obj_end) return false;
    const char *begin = p + 1;
    double t = 0, w = 0, c = 0;
    if (!find_number_in(begin, obj_end, "temperature_2m", &t)) return false;
    if (!find_number_in(begin, obj_end, "weather_code", &c)) return false;
    if (!find_number_in(begin, obj_end, "wind_speed_10m", &w)) return false;
    if (temp_c) *temp_c = (float)t;
    if (code) *code = (int)c;
    if (wind_kmh) *wind_kmh = (float)w;
    return true;
}

#ifndef ALMA_WEATHER_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF fetch: every 30 min, first run ~60 s after boot.
 * ------------------------------------------------------------------------- */

typedef struct { char buf[BODY_MAX]; size_t len; } body_t;

static bool s_running;
static esp_timer_handle_t s_timer;
static char s_last[96] = "not fetched yet";
static int64_t s_last_us = -1;   // esp_timer time the last fetch attempt finished, -1 = never

// Last fetch result, for remote diagnostics (alma.status) and the on-screen
// diagnostics line. Never blocks: plain copy under no lock (s_last is only
// ever written by the fetch task, one writer).
void alma_weather_last(char *buf, size_t cap, int64_t *age_s)
{
    if (buf && cap) snprintf(buf, cap, "%s", s_last);
    if (age_s) *age_s = s_last_us < 0 ? -1 : (esp_timer_get_time() - s_last_us) / 1000000;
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

static void fetch_task(void *arg)
{
    (void)arg;
    body_t *b = calloc(1, sizeof(*b));
    if (!b) {
        ESP_LOGW(TAG, "out of memory, keeping previous outfit");
        s_running = false;
        vTaskDelete(NULL);
        return;
    }
    alma_settings_t st = alma_settings_get();
    float lat = 0, lon = 0;
    if (alma_location_effective(&st, &lat, &lon) == ALMA_LOC_NONE) {
        /* No location is assumed: until Alma detects where she is (or
         * Ana sets the manual override) there is no weather to fetch
         * and the outfit stays as it was. */
        snprintf(s_last, sizeof(s_last), "no location yet, weather skipped");
        goto out;
    }
    char url[192];
    alma_location_weather_url(url, sizeof(url), lat, lon);
    esp_http_client_config_t cfg = {
        .url = url,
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
    if (err != ESP_OK || status != 200) {
        /* Wi-Fi down, DNS down, API down: keep the previous outfit, try again in 30 min. */
        ESP_LOGW(TAG, "fetch failed (%s, HTTP %d), keeping previous outfit", esp_err_to_name(err), status);
        snprintf(s_last, sizeof(s_last), "fetch failed, HTTP %d", status);
        goto out;
    }
    float temp = 0, wind = 0;
    int code = 0;
    if (!alma_weather_parse(b->buf, &temp, &code, &wind)) {
        ESP_LOGW(TAG, "could not parse weather reply, keeping previous outfit");
        snprintf(s_last, sizeof(s_last), "parse failed");
        goto out;
    }
    alma_pet_set_clouds(alma_weather_clouds(code));
    alma_pet_set_wind(alma_weather_windy(wind));   /* sky is real weather: shown whatever outfit she wears */
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (v.sleeping) {
        /* Sleeping already forces the night outfit in alma_pet.c. */
        snprintf(s_last, sizeof(s_last), "%.1fC code %d wind %.0f (sleeping, night kept)", temp, code, wind);
        goto out;
    }
    if (!alma_outfit_weather_applies(st.outfit_override)) {
        /* A manual outfit pick (menu, portal or console) sticks: the
         * weather never stomps it. See alma_outfit.h. */
        snprintf(s_last, sizeof(s_last), "%.1fC code %d wind %.0f (outfit forced %d)", temp, code, wind, st.outfit_override);
        alma_pet_set_shades(false);
        goto out;
    }
    bool night = alma_pet_quiet_hours();
    alma_outfit_t outfit = alma_weather_outfit(temp, code, wind, night);
    bool shades = alma_weather_shades(code, night);
    snprintf(s_last, sizeof(s_last), "%.1fC code %d wind %.0f -> outfit %d%s%s", temp, code, wind, (int)outfit, shades ? " + shades" : "", alma_weather_clouds(code) ? " + clouds" : "");
    if (alma_weather_windy(wind)) strncat(s_last, " + wind", sizeof(s_last) - strlen(s_last) - 1);
    if (outfit != v.outfit) {
        ESP_LOGI(TAG, "%s", s_last);
        alma_pet_set_outfit(outfit);   /* only on a real change (this clears the shades) */
    }
    alma_pet_set_shades(shades);
out:
    s_last_us = esp_timer_get_time();   // every attempt counts, success or failure
    free(b);
    s_running = false;
    vTaskDelete(NULL);
}

bool alma_weather_refresh(void)
{
    if (s_running) return false;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < 20 * 1024) {
        // Used to fail silently: the timer kept firing, nothing ever fetched,
        // and the only trace was on the USB console. Record it like any other
        // fetch failure so remote diagnostics can see it.
        snprintf(s_last, sizeof(s_last), "fetch skipped: low heap");
        s_last_us = esp_timer_get_time();
        return false;
    }
    s_running = true;
    if (xTaskCreate(fetch_task, "alma_wx", 6144, NULL, 4, NULL) != pdPASS) {
        snprintf(s_last, sizeof(s_last), "fetch skipped: task create failed");
        s_last_us = esp_timer_get_time();
        s_running = false;
        return false;
    }
    return true;
}

static void timer_cb(void *arg)
{
    (void)arg;
    alma_weather_refresh();   /* no-op if one is already running */
}

void alma_weather_init(void)
{
    const esp_timer_create_args_t ta = { .callback = timer_cb, .name = "alma_wx" };
    if (esp_timer_create(&ta, &s_timer) == ESP_OK) {
        esp_timer_start_periodic(s_timer, 30LL * 60 * 1000000);
    }
    /* First fetch shortly after boot, once Wi-Fi has had a chance to come up. */
    esp_timer_handle_t first = NULL;
    const esp_timer_create_args_t fa = { .callback = timer_cb, .name = "alma_wx1" };
    if (esp_timer_create(&fa, &first) == ESP_OK) esp_timer_start_once(first, 60LL * 1000000);
    alma_location_init();   // detect where she is; refreshes weather on success
    alma_settings_t st = alma_settings_get();
    float lat = 0, lon = 0;
    alma_loc_source_t source = alma_location_effective(&st, &lat, &lon);
    if (source == ALMA_LOC_NONE) {
        ESP_LOGI(TAG, "ready: no location yet, weather skipped until detected, every 30 min");
    } else {
        ESP_LOGI(TAG, "ready: Open-Meteo %.4f,%.4f (%s), every 30 min",
                 (double)lat, (double)lon, alma_location_source_name(source));
    }
}

bool alma_weather_console(const char *line)
{
    static const char P[] = "alma_weather";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    bool ok = true;
    if (!strcmp(a, "=refresh")) ok = alma_weather_refresh();
    else if (strcmp(a, "?") != 0) return false;
    alma_pet_view_t v;
    alma_pet_get(&v);
    printf("@alma_weather %s started=%s outfit=%d last=%s\n", ok ? "ok" : "busy",
           ok ? "yes" : "no", (int)v.outfit, s_last);
    fflush(stdout);
    return true;
}
#endif /* ALMA_WEATHER_HOST_TEST */
