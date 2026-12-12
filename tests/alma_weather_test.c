// Host test for Alma weather -> outfit (pure logic only, no ESP-IDF).
// From the repo root: gcc -Wall -Wextra -I firmware/src
//   tests/alma_weather_test.c -o /tmp/alma_weather_test && /tmp/alma_weather_test
// The test includes alma_weather.c directly; the ESP-IDF fetch code is
// compiled out under ALMA_WEATHER_HOST_TEST (defined below).
#define ALMA_WEATHER_HOST_TEST
#include "alma_weather.c"

#include <stdio.h>

static int s_failures;
static int s_checks;

static void check_map(const char *name, float temp, int code, float wind, bool night, alma_outfit_t want)
{
    s_checks++;
    alma_outfit_t got = alma_weather_outfit(temp, code, wind, night);
    if (got != want) {
        printf("FAIL %s: got %d, want %d\n", name, (int)got, (int)want);
        s_failures++;
    } else {
        printf("ok   %s -> %d\n", name, (int)got);
    }
}

static void check_parse(const char *name, const char *json, bool want_ok,
                        float want_temp, int want_code, float want_wind)
{
    s_checks++;
    float temp = -999, wind = -999;
    int code = -999;
    bool ok = alma_weather_parse(json, &temp, &code, &wind);
    if (ok != want_ok) {
        printf("FAIL %s: ok=%d want ok=%d (temp=%.1f code=%d wind=%.1f)\n",
               name, (int)ok, (int)want_ok, temp, code, wind);
        s_failures++;
        return;
    }
    if (!want_ok) { printf("ok   %s rejected\n", name); return; }
    if (temp < want_temp - 0.05f || temp > want_temp + 0.05f
        || code != want_code || wind < want_wind - 0.05f || wind > want_wind + 0.05f) {
        printf("FAIL %s: got %.1fC code %d wind %.1f, want %.1fC code %d wind %.1f\n",
               name, temp, code, wind, want_temp, want_code, want_wind);
        s_failures++;
    } else {
        printf("ok   %s -> %.1fC code %d wind %.1f\n", name, temp, code, wind);
    }
}

static void check_parse_maps(const char *name, const char *json, alma_outfit_t want)
{
    s_checks++;
    float temp = 0, wind = 0;
    int code = 0;
    if (!alma_weather_parse(json, &temp, &code, &wind)
        || alma_weather_outfit(temp, code, wind, false) != want) {
        printf("FAIL %s: parse/map wrong (temp=%.1f code=%d wind=%.1f)\n",
               name, temp, code, wind);
        s_failures++;
    } else {
        printf("ok   %s -> outfit %d\n", name, (int)want);
    }
}

static void check_sky(void)
{
    struct { int code; bool night; bool shades; int clouds; } T[] = {
        { 0, false, true, 0 }, { 1, false, true, 0 }, { 0, true, false, 0 }, { 2, false, false, 1 },
        { 3, false, false, 2 }, { 45, false, false, 2 }, { 48, true, false, 2 }, { 61, false, false, 0 },
        { 71, false, false, 0 }, { 95, false, false, 0 },
    };
    for (unsigned i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
        s_checks += 2;
        if (alma_weather_shades(T[i].code, T[i].night) != T[i].shades) {
            printf("FAIL shades code %d night %d\n", T[i].code, T[i].night);
            s_failures++;
        }
        if (alma_weather_clouds(T[i].code) != T[i].clouds) {
            printf("FAIL clouds code %d\n", T[i].code);
            s_failures++;
        }
    }
    /* Cold and sunny: the cold outfit stays, the shades go on top. */
    s_checks++;
    if (alma_weather_outfit(9.0f, 0, 5.0f, false) != ALMA_OUTFIT_COLD || !alma_weather_shades(0, false)) {
        printf("FAIL cold+sunny\n");
        s_failures++;
    }
}

int main(void)
{
    check_sky();
    /* Mapping: first match wins (snow > rain > cold > sun > wind > night > none). */
    check_map("rain, 12C code 61", 12.0f, 61, 10.0f, false, ALMA_OUTFIT_RAIN);
    check_map("rain, drizzle 51", 14.0f, 51, 5.0f, false, ALMA_OUTFIT_RAIN);
    check_map("snow, -1C code 71", -1.0f, 71, 5.0f, false, ALMA_OUTFIT_SNOW);
    check_map("snow beats cold, -2C code 73", -2.0f, 73, 5.0f, false, ALMA_OUTFIT_SNOW);
    check_map("cold, 9.4C overcast code 3 (London now)", 9.4f, 3, 9.4f, false, ALMA_OUTFIT_COLD);
    check_map("cold, 14.9C", 14.9f, 2, 5.0f, false, ALMA_OUTFIT_COLD);
    check_map("cold, 12C clear (sunny Lagos winter day)", 12.0f, 0, 5.0f, false, ALMA_OUTFIT_COLD);
    check_map("not cold at exactly 15C", 15.0f, 2, 5.0f, false, ALMA_OUTFIT_NONE);
    check_map("rain beats cold, 5C code 63", 5.0f, 63, 5.0f, false, ALMA_OUTFIT_RAIN);
    check_map("sun, 27C clear code 0", 27.0f, 0, 5.0f, false, ALMA_OUTFIT_SUN);
    check_map("sun needs clear, 27C code 2 is not sun", 27.0f, 2, 5.0f, false, ALMA_OUTFIT_NONE);
    check_map("wind is an overlay, not an outfit: 15C wind 35", 15.0f, 1, 35.0f, false, ALMA_OUTFIT_NONE);
    check_map("cold stays cold when windy", 9.0f, 3, 40.0f, false, ALMA_OUTFIT_COLD);
    if (!alma_weather_windy(20.0f) || alma_weather_windy(19.9f)) { printf("FAIL windy threshold\n"); s_failures++; }
    s_checks++;
    check_map("night, 15C code 1 wind 5", 15.0f, 1, 5.0f, true, ALMA_OUTFIT_NIGHT);
    check_map("none, 15C code 2 day", 15.0f, 2, 5.0f, false, ALMA_OUTFIT_NONE);
    check_map("none, 18C code 0 day", 18.0f, 0, 5.0f, false, ALMA_OUTFIT_NONE);

    /* Parser: the old sample (no current_units) still works. */
    check_parse("parse old sample (no units)",
        "{\"latitude\":51.5,\"current\":{\"time\":\"2026-12-08T15:15\","
        "\"temperature_2m\":9.4,\"weather_code\":3,\"wind_speed_10m\":9.4}}",
        true, 9.4f, 3, 9.4f);

    /* Parser: the REAL live Open-Meteo reply, verbatim (fetched 2026-12-08
     * ~21:14 GMT). This is the regression case: the old parser failed it
     * because "current_units" lists the same keys with string values
     * ("temperature_2m":"°C") before the real "current" object. */
    check_parse("parse LIVE response 21:00 (current_units first)",
        "{\"latitude\":51.49349,\"longitude\":-0.13172913,"
        "\"generationtime_ms\":0.13256072998046875,\"utc_offset_seconds\":0,"
        "\"timezone\":\"Europe/London\",\"timezone_abbreviation\":\"GMT\",\"elevation\":1.0,"
        "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\","
        "\"temperature_2m\":\"\xC2\xB0""C\",\"weather_code\":\"wmo code\","
        "\"wind_speed_10m\":\"km/h\"},"
        "\"current\":{\"time\":\"2026-12-08T21:00\",\"interval\":900,"
        "\"temperature_2m\":9.4,\"weather_code\":3,\"wind_speed_10m\":10.4}}",
        true, 9.4f, 3, 10.4f);
    check_parse_maps("live response maps to cold",
        "{\"latitude\":51.49349,\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\","
        "\"weather_code\":\"wmo code\",\"wind_speed_10m\":\"km/h\"},"
        "\"current\":{\"time\":\"2026-12-08T21:00\",\"temperature_2m\":9.4,"
        "\"weather_code\":3,\"wind_speed_10m\":10.4}}",
        ALMA_OUTFIT_COLD);

    /* Parser: other weather shapes through the real response format. */
    check_parse_maps("live shape, rain 12C code 61",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\"},\"current\":"
        "{\"temperature_2m\":12.0,\"weather_code\":61,\"wind_speed_10m\":10.0}}",
        ALMA_OUTFIT_RAIN);
    check_parse_maps("live shape, snow -1C code 71",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\"},\"current\":"
        "{\"temperature_2m\":-1.0,\"weather_code\":71,\"wind_speed_10m\":5.0}}",
        ALMA_OUTFIT_SNOW);
    check_parse_maps("live shape, sun 27C code 0",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\"},\"current\":"
        "{\"temperature_2m\":27.0,\"weather_code\":0,\"wind_speed_10m\":5.0}}",
        ALMA_OUTFIT_SUN);
    check_parse_maps("live shape, 15C wind 35 (wind is an overlay: no outfit)",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\"},\"current\":"
        "{\"temperature_2m\":15.0,\"weather_code\":1,\"wind_speed_10m\":35.0}}",
        ALMA_OUTFIT_NONE);

    /* Parser: numeric edge cases. */
    check_parse("integer values (no decimals)",
        "{\"current\":{\"temperature_2m\":9,\"weather_code\":3,\"wind_speed_10m\":10}}",
        true, 9.0f, 3, 10.0f);
    check_parse("negative temp, keys in different order",
        "{\"current\":{\"wind_speed_10m\":4.5,\"weather_code\":71,\"temperature_2m\":-3.2}}",
        true, -3.2f, 71, 4.5f);
    check_parse("whitespace around colons",
        "{\"current\": { \"temperature_2m\" : 9.4 , \"weather_code\" : 3 , "
        "\"wind_speed_10m\" : 10.4 }}",
        true, 9.4f, 3, 10.4f);

    /* Parser failure: garbage / missing keys / units only must not produce an outfit. */
    check_parse("parse garbage rejected", "not json at all", false, 0, 0, 0);
    check_parse("parse incomplete rejected",
        "{\"current\":{\"temperature_2m\":9.4}}", false, 0, 0, 0);
    check_parse("parse units-only rejected (no current object)",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\",\"weather_code\":\"wmo code\","
        "\"wind_speed_10m\":\"km/h\"}}",
        false, 0, 0, 0);
    check_parse("parse truncated response rejected",
        "{\"current_units\":{\"temperature_2m\":\"\xC2\xB0""C\"},\"current\":"
        "{\"temperature_2m\":9.4,\"weather_code\":",
        false, 0, 0, 0);
    check_parse("parse empty rejected", "", false, 0, 0, 0);
    check_parse("parse null rejected", NULL, false, 0, 0, 0);

    printf("%s: %d check(s), %d failure(s)\n", s_failures ? "FAILED" : "ALL PASSED", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
