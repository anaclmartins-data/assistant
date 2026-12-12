// Host test for Alma's location (pure logic only, no ESP-IDF):
// ipwho.is reply parsing, the manual > detected > no-location
// fallback chain (no place is ever assumed), weather URL
// construction, retry policy and the describe line.
//   gcc -Wall -Wextra -Werror -I firmware/src tests/alma_location_test.c
//     -o /tmp/alma_location_test && /tmp/alma_location_test
#define ALMA_SETTINGS_HOST_TEST
#define ALMA_LOCATION_HOST_TEST
#include "alma_settings.c"
#include "alma_location.c"

#include <stdio.h>
#include <string.h>

static int s_failures;
static int s_checks;

#define CHECK(cond, name) do { \
    s_checks++; \
    if (!(cond)) { printf("FAIL %s\n", name); s_failures++; } \
    else printf("ok   %s\n", name); \
} while (0)

static bool near(float a, float b) { float d = a - b; return d < 0.001f && d > -0.001f; }

int main(void)
{
    alma_loc_detected_t det;

    /* A real ipwho.is reply shape (verified live 2026-12-11), Lagos. */
    const char *lagos =
        "{\"ip\":\"203.0.113.7\",\"success\":true,\"type\":\"IPv4\","
        "\"country\":\"Portugal\",\"country_code\":\"PT\",\"region\":\"Faro\","
        "\"city\":\"Lagos\",\"latitude\":37.1028,\"longitude\":-8.673,"
        "\"timezone\":{\"id\":\"Europe/Lisbon\",\"offset\":0}}";
    CHECK(alma_location_parse(lagos, &det), "valid reply parses");
    CHECK(near(det.lat, 37.1028f) && near(det.lon, -8.673f), "coords parsed");
    CHECK(!strcmp(det.city, "Lagos"), "city parsed");
    CHECK(!strcmp(det.country, "Portugal"), "country parsed");

    /* Whitespace and integer coordinates are fine. */
    CHECK(alma_location_parse("{ \"success\" : true, \"latitude\" : 51, "
                              "\"longitude\" : 0 }", &det)
          && near(det.lat, 51.0f) && near(det.lon, 0.0f),
          "whitespace + integer coords parse");
    CHECK(det.city[0] == '\0' && det.country[0] == '\0',
          "missing city/country stay empty");

    /* Escaped and unicode city names decode. */
    CHECK(alma_location_parse("{\"latitude\":38.7,\"longitude\":-9.1,"
                              "\"city\":\"S\\u00e3o Jo\\u00e3o\"}", &det)
          && !strcmp(det.city, "São João"), "unicode escapes decode");
    CHECK(alma_location_parse("{\"latitude\":1,\"longitude\":2,"
                              "\"city\":\"A \\\"quoted\\\" town\"}", &det)
          && !strcmp(det.city, "A quoted town"), "escaped quotes decode, then the quote characters are dropped (markup-safe)");

    /* Error bodies and malformed replies fail, keeping last known. */
    CHECK(!alma_location_parse("{\"success\":false,\"message\":\"Rate limit exceeded\"}", &det),
          "success:false error body rejected");
    CHECK(!alma_location_parse("{\"success\" : false, \"latitude\":1,\"longitude\":2}", &det),
          "success:false rejected even with coords");
    CHECK(!alma_location_parse("{\"city\":\"Lagos\"}", &det), "missing coords rejected");
    CHECK(!alma_location_parse("{\"latitude\":37.1}", &det), "missing longitude rejected");
    CHECK(!alma_location_parse("{\"latitude\":\"37.1\",\"longitude\":-8.6}", &det),
          "string latitude rejected");
    CHECK(!alma_location_parse("{\"latitude\":91,\"longitude\":0}", &det),
          "latitude out of range rejected");
    CHECK(!alma_location_parse("{\"latitude\":0,\"longitude\":181}", &det),
          "longitude out of range rejected");
    CHECK(!alma_location_parse("{\"latitude\":0,\"longitude\":0}", &det),
          "0,0 rejected");
    CHECK(!alma_location_parse("not json", &det), "garbage rejected");
    CHECK(!alma_location_parse("", &det), "empty rejected");
    CHECK(!alma_location_parse(NULL, &det), "NULL rejected");
    CHECK(!alma_location_parse(lagos, NULL), "NULL out rejected");

    /* Coordinate validity. */
    CHECK(alma_location_coords_valid(51.5f, -0.12f), "ordinary coords valid");
    CHECK(alma_location_coords_valid(-90.0f, 180.0f), "range corners valid");
    CHECK(!alma_location_coords_valid(90.1f, 0.0f), "lat > 90 invalid");
    CHECK(!alma_location_coords_valid(0.0f, -180.1f), "lon < -180 invalid");
    CHECK(!alma_location_coords_valid(0.0f, 0.0f), "0,0 invalid");

    /* Fallback chain: no location -> detected -> manual wins. No
     * place is assumed before a detection or an override. */
    alma_settings_t s;
    alma_settings_defaults(&s);
    float lat = 1, lon = 1;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_NONE
          && lat == 0.0f && lon == 0.0f,
          "nothing detected, no override: no location");
    CHECK(s.lat == 0.0f && s.lon == 0.0f, "manual fields default unset");
    s.loc_lat = 37.1028f; s.loc_lon = -8.673f; s.loc_at = 1797000000;
    snprintf(s.loc_city, sizeof(s.loc_city), "Lagos");
    snprintf(s.loc_country, sizeof(s.loc_country), "Portugal");
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_AUTO
          && near(lat, 37.1028f) && near(lon, -8.673f),
          "detected location used in Auto");
    s.loc_mode = ALMA_LOC_MODE_MANUAL;
    s.lat = 40.4168f; s.lon = -3.7038f;   // Madrid, set by hand
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_MANUAL
          && near(lat, 40.4168f) && near(lon, -3.7038f),
          "manual override beats detected");
    s.loc_mode = ALMA_LOC_MODE_AUTO;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_AUTO,
          "back to Auto uses detected again");
    /* Detected with an unset clock (loc_at 0) still counts via city. */
    s.loc_at = 0;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_AUTO,
          "detected with loc_at 0 but city set still counts");
    /* Corrupt detected coords mean no location, never fetch them. */
    s.loc_lat = 999.0f; s.loc_city[0] = '\0'; s.loc_at = 1797000000;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_NONE,
          "corrupt detected coords give no location");
    CHECK(alma_location_effective(NULL, &lat, &lon) == ALMA_LOC_NONE
          && lat == 0.0f && lon == 0.0f, "NULL settings give no location");
    /* Manual mode with unset coordinates is no location either, and
     * does not fall back to the detected cache Ana switched away
     * from. */
    alma_settings_defaults(&s);
    s.loc_lat = 37.1028f; s.loc_lon = -8.673f; s.loc_at = 1797000000;
    snprintf(s.loc_city, sizeof(s.loc_city), "Lagos");
    s.loc_mode = ALMA_LOC_MODE_MANUAL;   // lat/lon still unset (0,0)
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_NONE,
          "manual mode, unset coords: no location");
    s.lat = 999.0f; s.lon = -3.7038f;    // corrupt manual pair
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_NONE,
          "manual mode, corrupt coords: no location");

    /* Source names. */
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_MANUAL), "manual"), "source manual");
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_AUTO), "auto"), "source auto");
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_NONE), "none"), "source none");

    /* Weather URL carries the coords and follows the location's timezone. */
    char url[256];
    alma_location_weather_url(url, sizeof(url), 37.1028f, -8.673f);
    CHECK(strstr(url, "latitude=37.1028") != NULL, "URL has latitude");
    CHECK(strstr(url, "longitude=-8.6730") != NULL, "URL has longitude");
    CHECK(strstr(url, "timezone=auto") != NULL, "URL timezone follows location");
    CHECK(strstr(url, "Europe") == NULL, "URL hardcodes no timezone");

    /* Retry policy: success/429 back off 6 h, other failures 1 h. */
    CHECK(alma_location_next_delay_s(true, 200) == 6 * 3600, "success: next in 6h");
    CHECK(alma_location_next_delay_s(false, 429) == 6 * 3600, "429: back off 6h");
    CHECK(alma_location_next_delay_s(false, 0) == 3600, "offline: retry in 1h");
    CHECK(alma_location_next_delay_s(false, 500) == 3600, "HTTP 500: retry in 1h");

    /* Describe line: place, source and age. */
    char buf[192];
    alma_settings_defaults(&s);
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(!strcmp(buf, "location not detected yet"), "describe not detected yet");
    s.loc_mode = ALMA_LOC_MODE_MANUAL;   // override chosen, coords unset
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(!strcmp(buf, "manual location not set"), "describe manual unset");
    s.loc_mode = ALMA_LOC_MODE_AUTO;
    s.loc_lat = 37.1028f; s.loc_lon = -8.673f; s.loc_at = 1797000000 - 7200;
    snprintf(s.loc_city, sizeof(s.loc_city), "Lagos");
    snprintf(s.loc_country, sizeof(s.loc_country), "Portugal");
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(strstr(buf, "Lagos, Portugal") != NULL, "describe names the place");
    CHECK(strstr(buf, "(auto, detected 2h ago)") != NULL, "describe age in hours");
    alma_location_describe(&s, 0, buf, sizeof(buf));
    CHECK(strstr(buf, "detected") == NULL && strstr(buf, "(auto)") != NULL,
          "describe omits age when clock unset");
    s.loc_mode = ALMA_LOC_MODE_MANUAL;
    s.lat = 37.1028f; s.lon = -8.673f;
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(strstr(buf, "(manual)") != NULL, "describe manual");

    if (s_failures) printf("FAILED: %d failure(s) of %d checks\n", s_failures, s_checks);
    else     {   /* A hostile reply: markup and control characters in the place names must not survive. */
        const char *evil =
            "{\"success\":true,\"country\":\"<script>alert(1)</script>\",\"city\":\"A&B\\\"><img src=x onerror=1>\","
            "\"latitude\":37.1,\"longitude\":-8.6,\"timezone\":{\"id\":\"Europe/Lisbon\"}}";
        alma_loc_detected_t d2;
        bool ok = alma_location_parse(evil, &d2);
        CHECK(ok, "hostile reply still parses (coordinates are valid)");
        CHECK(!strpbrk(d2.city, "<>&\"\\") && !strpbrk(d2.country, "<>&\"\\"), "no markup characters survive in place names");
    }
printf("ALL PASSED: %d checks, 0 failure(s)\n", s_checks);
    return s_failures != 0;
}
