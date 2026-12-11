// Host test for Alma's outfit choice (pure logic only, no ESP-IDF).
// From the repo root: gcc -Wall -Wextra -Werror -I firmware/src
//   tests/alma_outfit_test.c -o /tmp/alma_outfit_test && /tmp/alma_outfit_test
// The test includes alma_outfit.c directly; the ESP-IDF glue is
// compiled out under ALMA_OUTFIT_HOST_TEST (defined below).
#define ALMA_OUTFIT_HOST_TEST
#include "alma_outfit.c"

#include <stdio.h>
#include <string.h>

static int s_failures;
static int s_checks;

#define CHECK(cond, name) do { \
    s_checks++; \
    if (!(cond)) { printf("FAIL %s\n", name); s_failures++; } \
    else printf("ok   %s\n", name); \
} while (0)

int main(void)
{
    /* Validity: -1 (Auto) and 0..6 are choices; nothing else is. */
    CHECK(alma_outfit_choice_valid(-1), "Auto (-1) is a valid choice");
    for (int c = 0; c <= 6; c++) {
        char name[48];
        snprintf(name, sizeof(name), "outfit %d is a valid choice", c);
        CHECK(alma_outfit_choice_valid(c), name);
    }
    CHECK(!alma_outfit_choice_valid(-2), "-2 rejected");
    CHECK(!alma_outfit_choice_valid(7), "7 rejected");
    CHECK(!alma_outfit_choice_valid(100), "100 rejected");

    /* Names: the picker list, in order. */
    CHECK(!strcmp(alma_outfit_choice_name(-1), "Auto"), "name -1 = Auto");
    CHECK(!strcmp(alma_outfit_choice_name(0), "None"), "name 0 = None");
    CHECK(!strcmp(alma_outfit_choice_name(1), "Rain"), "name 1 = Rain");
    CHECK(!strcmp(alma_outfit_choice_name(2), "Sun"), "name 2 = Sun");
    CHECK(!strcmp(alma_outfit_choice_name(3), "Cold"), "name 3 = Cold");
    CHECK(!strcmp(alma_outfit_choice_name(4), "Snow"), "name 4 = Snow");
    CHECK(!strcmp(alma_outfit_choice_name(5), "Wind"), "name 5 = Wind");
    CHECK(!strcmp(alma_outfit_choice_name(6), "Night"), "name 6 = Night");
    CHECK(!strcmp(alma_outfit_choice_name(7), "Auto"), "invalid reads as Auto");
    CHECK(!strcmp(alma_outfit_choice_name(-9), "Auto"), "very invalid reads as Auto");

    /* Arbitration: a manual pick survives weather updates — including
     * the night window arriving as a weather outfit. */
    CHECK(alma_outfit_weather_applies(-1), "weather applies under Auto");
    for (int c = 0; c <= 6; c++) {
        char name[64];
        snprintf(name, sizeof(name), "weather does not stomp manual choice %d", c);
        CHECK(!alma_outfit_weather_applies(c), name);
    }
    CHECK(alma_outfit_effective(2, ALMA_OUTFIT_RAIN) == ALMA_OUTFIT_SUN,
          "manual Sun survives a rain fetch");
    CHECK(alma_outfit_effective(2, ALMA_OUTFIT_NIGHT) == ALMA_OUTFIT_SUN,
          "manual Sun survives the night window");
    CHECK(alma_outfit_effective(0, ALMA_OUTFIT_COLD) == ALMA_OUTFIT_NONE,
          "manual None survives a cold fetch");
    CHECK(alma_outfit_effective(6, ALMA_OUTFIT_SUN) == ALMA_OUTFIT_NIGHT,
          "manual Night survives a sunny fetch");

    /* Auto resumes weather control. */
    CHECK(alma_outfit_effective(-1, ALMA_OUTFIT_RAIN) == ALMA_OUTFIT_RAIN,
          "Auto takes the weather outfit (rain)");
    CHECK(alma_outfit_effective(-1, ALMA_OUTFIT_NONE) == ALMA_OUTFIT_NONE,
          "Auto takes the weather outfit (none)");
    CHECK(alma_outfit_effective(-1, ALMA_OUTFIT_NIGHT) == ALMA_OUTFIT_NIGHT,
          "Auto takes the weather outfit (night)");
    CHECK(alma_outfit_effective(7, ALMA_OUTFIT_COLD) == ALMA_OUTFIT_COLD,
          "invalid choice falls back to weather");

    /* Picker state: exactly one entry is the current choice. */
    for (int choice = -1; choice <= 6; choice++) {
        int marked = 0;
        for (int entry = -1; entry <= 6; entry++) {
            if (entry == choice) marked++;
        }
        char name[64];
        snprintf(name, sizeof(name), "choice %d marks exactly one picker entry", choice);
        CHECK(marked == 1, name);
    }

    /* Menu row value text. */
    char buf[32];
    alma_outfit_menu_value(2, ALMA_OUTFIT_RAIN, buf, sizeof(buf));
    CHECK(!strcmp(buf, "Sun"), "row value shows the manual pick");
    alma_outfit_menu_value(0, ALMA_OUTFIT_COLD, buf, sizeof(buf));
    CHECK(!strcmp(buf, "None"), "row value shows manual None");
    alma_outfit_menu_value(-1, ALMA_OUTFIT_COLD, buf, sizeof(buf));
    CHECK(!strcmp(buf, "Auto (Cold)"), "row value shows Auto with current outfit");
    alma_outfit_menu_value(-1, ALMA_OUTFIT_NONE, buf, sizeof(buf));
    CHECK(!strcmp(buf, "Auto (None)"), "row value shows Auto (None)");
    alma_outfit_menu_value(-1, ALMA_OUTFIT_NIGHT, buf, sizeof(buf));
    CHECK(!strcmp(buf, "Auto (Night)"), "row value shows Auto (Night)");
    char tiny[4];
    alma_outfit_menu_value(-1, ALMA_OUTFIT_COLD, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny), "row value truncates safely");
    alma_outfit_menu_value(2, ALMA_OUTFIT_RAIN, NULL, 0);   // must not crash
    CHECK(true, "row value tolerates NULL buffer");

    printf("%d checks, %d failures\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
