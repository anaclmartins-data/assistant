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

int main(void)
{
    /* Mapping: first match wins (snow > rain > cold > sun > wind > night > none). */
    check_map("rain, 12C code 61", 12.0f, 61, 10.0f, false, ALMA_OUTFIT_RAIN);
    check_map("rain, drizzle 51", 14.0f, 51, 5.0f, false, ALMA_OUTFIT_RAIN);
    check_map("snow, -1C code 71", -1.0f, 71, 5.0f, false, ALMA_OUTFIT_SNOW);
    check_map("snow beats cold, -2C code 73", -2.0f, 73, 5.0f, false, ALMA_OUTFIT_SNOW);
    check_map("cold, 9.4C overcast code 3 (London now)", 9.4f, 3, 9.4f, false, ALMA_OUTFIT_COLD);
    check_map("cold, exactly 10C", 10.0f, 2, 5.0f, false, ALMA_OUTFIT_COLD);
    check_map("rain beats cold, 5C code 63", 5.0f, 63, 5.0f, false, ALMA_OUTFIT_RAIN);
    check_map("sun, 27C clear code 0", 27.0f, 0, 5.0f, false, ALMA_OUTFIT_SUN);
    check_map("sun needs clear, 27C code 2 is not sun", 27.0f, 2, 5.0f, false, ALMA_OUTFIT_NONE);
    check_map("wind, 15C code 1 wind 35", 15.0f, 1, 35.0f, false, ALMA_OUTFIT_WIND);
    check_map("wind, exactly 30 km/h", 15.0f, 1, 30.0f, false, ALMA_OUTFIT_WIND);
    check_map("night, 15C code 1 wind 5", 15.0f, 1, 5.0f, true, ALMA_OUTFIT_NIGHT);
    check_map("none, 15C code 2 day", 15.0f, 2, 5.0f, false, ALMA_OUTFIT_NONE);
    check_map("none, 18C code 0 day", 18.0f, 0, 5.0f, false, ALMA_OUTFIT_NONE);

    /* Parser: real Open-Meteo "current" shape. */
    s_checks++;
    const char *sample = "{\"latitude\":51.5,\"current\":{\"time\":\"2026-12-08T15:15\","
                         "\"temperature_2m\":9.4,\"weather_code\":3,\"wind_speed_10m\":9.4}}";
    float temp = 0, wind = 0;
    int code = 0;
    if (!alma_weather_parse(sample, &temp, &code, &wind) || temp < 9.3f || temp > 9.5f
        || code != 3 || wind < 9.3f || wind > 9.5f) {
        printf("FAIL parse sample: ok=%d temp=%.1f code=%d wind=%.1f\n",
               alma_weather_parse(sample, &temp, &code, &wind), temp, code, wind);
        s_failures++;
    } else {
        printf("ok   parse sample -> %.1fC code %d wind %.1f\n", temp, code, wind);
        /* And the parsed values map to cold, as London is right now. */
        s_checks++;
        if (alma_weather_outfit(temp, code, wind, false) != ALMA_OUTFIT_COLD) {
            printf("FAIL parsed sample does not map to cold\n");
            s_failures++;
        } else {
            printf("ok   parsed sample maps to cold\n");
        }
    }

    /* Parser failure: garbage / missing keys must not produce an outfit. */
    s_checks++;
    if (alma_weather_parse("not json at all", &temp, &code, &wind)) {
        printf("FAIL parse garbage accepted\n");
        s_failures++;
    } else {
        printf("ok   parse garbage rejected\n");
    }
    s_checks++;
    if (alma_weather_parse("{\"current\":{\"temperature_2m\":9.4}}", &temp, &code, &wind)) {
        printf("FAIL parse incomplete accepted\n");
        s_failures++;
    } else {
        printf("ok   parse incomplete rejected\n");
    }

    printf("%s: %d check(s), %d failure(s)\n", s_failures ? "FAILED" : "ALL PASSED", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
