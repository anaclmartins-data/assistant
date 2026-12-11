// Host test for Alma's location (pure logic only, no ESP-IDF):
// ipwho.is reply parsing, the manual > detected > default fallback
// chain, weather URL construction, retry policy and the describe line.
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
          && !strcmp(det.city, "A \"quoted\" town"), "escaped quotes decode");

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
    CHECK(alma_location_coords_valid(51.5f, -0.12f), "London valid");
    CHECK(alma_location_coords_valid(-90.0f, 180.0f), "range corners valid");
    CHECK(!alma_location_coords_valid(90.1f, 0.0f), "lat > 90 invalid");
    CHECK(!alma_location_coords_valid(0.0f, -180.1f), "lon < -180 invalid");
    CHECK(!alma_location_coords_valid(0.0f, 0.0f), "0,0 invalid");

    /* Fallback chain: default -> detected -> manual wins. */
    alma_settings_t s;
    alma_settings_defaults(&s);
    float lat = 0, lon = 0;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_DEFAULT
          && near(lat, 51.5f) && near(lon, -0.12f),
          "nothing detected: London default");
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
    /* Corrupt detected coords fall back to default, never fetch them. */
    s.loc_lat = 999.0f; s.loc_city[0] = '\0'; s.loc_at = 1797000000;
    CHECK(alma_location_effective(&s, &lat, &lon) == ALMA_LOC_DEFAULT,
          "corrupt detected coords fall back to default");
    CHECK(alma_location_effective(NULL, &lat, &lon) == ALMA_LOC_DEFAULT
          && near(lat, 51.5f), "NULL settings give the default");

    /* Source names. */
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_MANUAL), "manual"), "source manual");
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_AUTO), "auto"), "source auto");
    CHECK(!strcmp(alma_location_source_name(ALMA_LOC_DEFAULT), "default"), "source default");

    /* Weather URL carries the coords and follows the location's timezone. */
    char url[256];
    alma_location_weather_url(url, sizeof(url), 37.1028f, -8.673f);
    CHECK(strstr(url, "latitude=37.1028") != NULL, "URL has latitude");
    CHECK(strstr(url, "longitude=-8.6730") != NULL, "URL has longitude");
    CHECK(strstr(url, "timezone=auto") != NULL, "URL timezone follows location");
    CHECK(strstr(url, "Europe") == NULL, "URL no longer hardcodes London time");

    /* Retry policy: success/429 back off 6 h, other failures 1 h. */
    CHECK(alma_location_next_delay_s(true, 200) == 6 * 3600, "success: next in 6h");
    CHECK(alma_location_next_delay_s(false, 429) == 6 * 3600, "429: back off 6h");
    CHECK(alma_location_next_delay_s(false, 0) == 3600, "offline: retry in 1h");
    CHECK(alma_location_next_delay_s(false, 500) == 3600, "HTTP 500: retry in 1h");

    /* Describe line: place, source and age. */
    char buf[192];
    alma_settings_defaults(&s);
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(strstr(buf, "default, not detected yet") != NULL, "describe default");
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
    alma_location_describe(&s, 1797000000, buf, sizeof(buf));
    CHECK(strstr(buf, "(manual)") != NULL, "describe manual");

    if (s_failures) printf("FAILED: %d failure(s) of %d checks\n", s_failures, s_checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", s_checks);
    return s_failures != 0;
}
