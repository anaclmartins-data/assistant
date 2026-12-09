// Host test for Alma battery logic (alma_battery.c): level thresholds,
// hysteresis, the sustained-critical rule, USB behaviour, the no-battery
// case (the state of the real board today), and runtime estimates.
// Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_BATTERY_HOST_TEST -I firmware/src firmware/src/alma_battery.c tests/alma_battery_test.c -o /tmp/alma_battery_test && /tmp/alma_battery_test
#define ALMA_BATTERY_HOST_TEST
#include "alma_battery.c"

#include <stdio.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static alma_batt_reading_t rd(int pct, int mv, bool charging, bool usb)
{
    alma_batt_reading_t r = { .pct = pct, .mv = mv, .charging = charging, .usb = usb, .charge_done = false };
    return r;
}

int main(void)
{
    // --- no battery: the state of the real board today (USB power, no cell).
    {
        alma_batt_state_t s = {0};
        alma_batt_reading_t r = rd(-1, 0, false, true);   // USB, no battery
        CHECK(alma_batt_step(&s, &r) == ALMA_BATT_NONE, "USB + no battery -> NONE");
        CHECK(!alma_batt_present(&r), "no battery is not present");
        r = rd(-1, 0, false, false);   // unplugged, no battery (cannot happen: board would be off)
        CHECK(alma_batt_step(&s, &r) == ALMA_BATT_NONE, "no USB + no battery -> NONE, never critical");
        CHECK(alma_batt_runtime_hours(-1, 1200, 150) < 0, "runtime unknown with no battery");
    }

    // --- thresholds on battery.
    {
        alma_batt_state_t s = {0};
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 80, .mv = 4100, .usb = false}) == ALMA_BATT_OK, "80%% -> OK");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 16, .mv = 3800, .usb = false}) == ALMA_BATT_OK, "16%% -> OK");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 15, .mv = 3700, .usb = false}) == ALMA_BATT_WARN, "15%% -> WARN");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 11, .mv = 3600, .usb = false}) == ALMA_BATT_WARN, "11%% -> WARN");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 10, .mv = 3550, .usb = false}) == ALMA_BATT_LOW, "10%% -> LOW");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 6, .mv = 3500, .usb = false}) == ALMA_BATT_LOW, "6%% -> LOW, not critical (above 3300mV)");
    }

    // --- hysteresis: a warned battery stays warned until 2 points above the line.
    {
        alma_batt_state_t s = {0};
        alma_batt_step(&s, &(alma_batt_reading_t){.pct = 15, .mv = 3700, .usb = false});
        CHECK(s.level == ALMA_BATT_WARN, "warned at 15%%");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 16, .mv = 3750, .usb = false}) == ALMA_BATT_WARN,
              "16%% still WARN (hysteresis)");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 18, .mv = 3800, .usb = false}) == ALMA_BATT_OK,
              "18%% back to OK");
    }

    // --- critical needs 5 consecutive readings at/below 3300 mV: one dip is not enough.
    {
        alma_batt_state_t s = {0};
        alma_batt_reading_t low = rd(8, 3250, false, false);
        alma_batt_reading_t ok = rd(8, 3600, false, false);
        for (int i = 0; i < 4; i++)
            CHECK(alma_batt_step(&s, &low) != ALMA_BATT_CRITICAL, "fewer than 5 low readings is not critical");
        CHECK(alma_batt_step(&s, &low) == ALMA_BATT_CRITICAL, "5th consecutive low reading -> CRITICAL");
        // A single good reading resets the count.
        alma_batt_state_t s2 = {0};
        alma_batt_step(&s2, &low);
        alma_batt_step(&s2, &low);
        alma_batt_step(&s2, &ok);
        CHECK(s2.low_readings == 0, "one good reading resets the critical count");
        alma_batt_step(&s2, &low);
        CHECK(s2.level != ALMA_BATT_CRITICAL, "count restarts after a good reading");
    }

    // --- critical at exactly 3300 mV, and not at 3301 mV.
    {
        alma_batt_state_t s = {0};
        alma_batt_reading_t at = rd(5, 3300, false, false);
        for (int i = 0; i < 5; i++) alma_batt_step(&s, &at);
        CHECK(s.level == ALMA_BATT_CRITICAL, "3300mV sustained -> CRITICAL");
        alma_batt_state_t s2 = {0};
        alma_batt_reading_t above = rd(5, 3301, false, false);
        for (int i = 0; i < 5; i++) alma_batt_step(&s2, &above);
        CHECK(s2.level != ALMA_BATT_CRITICAL, "3301mV sustained is not critical");
    }

    // --- pct-only fallback when the voltage cannot be read.
    {
        alma_batt_state_t s = {0};
        alma_batt_reading_t r = rd(4, 0, false, false);
        for (int i = 0; i < 5; i++) alma_batt_step(&s, &r);
        CHECK(s.level == ALMA_BATT_CRITICAL, "pct 4%% with no voltage reading -> CRITICAL after 5 readings");
        alma_batt_state_t s2 = {0};
        alma_batt_reading_t r2 = rd(6, 0, false, false);
        for (int i = 0; i < 5; i++) alma_batt_step(&s2, &r2);
        CHECK(s2.level == ALMA_BATT_LOW, "pct 6%% with no voltage reading -> LOW, not critical");
    }

    // --- on USB power a low cell is never low/critical (it is charging).
    {
        alma_batt_state_t s = {0};
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 5, .mv = 3250, .charging = true, .usb = true}) == ALMA_BATT_OK,
              "5%% at 3250mV on USB -> OK (charging, never critical)");
        CHECK(alma_batt_step(&s, &(alma_batt_reading_t){.pct = 3, .mv = 3200, .charging = true, .usb = true}) == ALMA_BATT_OK,
              "3%% on USB -> OK");
    }

    // --- voltage -> percentage fallback estimate.
    {
        CHECK(alma_batt_pct_from_mv(4200) == 100, "4200mV -> 100%%");
        CHECK(alma_batt_pct_from_mv(3300) == 0, "3300mV -> 0%%");
        CHECK(alma_batt_pct_from_mv(3750) == 50, "3750mV -> 50%%");
        CHECK(alma_batt_pct_from_mv(0) == -1, "0mV -> unknown");
        CHECK(alma_batt_pct_from_mv(-5) == -1, "negative mV -> unknown");
    }

    // --- runtime estimates (80 % usable capacity; planning figures only).
    {
        double h = alma_batt_runtime_hours(100, 1200, 150);
        CHECK(h > 6.3 && h < 6.5, "1200mAh full at 150mA is ~6.4h");
        h = alma_batt_runtime_hours(100, 1200, 200);
        CHECK(h > 4.7 && h < 4.9, "1200mAh full at 200mA is ~4.8h");
        h = alma_batt_runtime_hours(100, 1000, 200);
        CHECK(h > 3.9 && h < 4.1, "1000mAh full at 200mA is ~4.0h");
        h = alma_batt_runtime_hours(50, 1200, 150);
        CHECK(h > 3.1 && h < 3.3, "1200mAh half at 150mA is ~3.2h");
        CHECK(alma_batt_runtime_hours(50, 1200, 0) < 0, "runtime with no draw is unknown");
        CHECK(alma_batt_runtime_hours(50, 0, 150) < 0, "runtime with no capacity is unknown");
    }

    // --- level names.
    CHECK(strcmp(alma_batt_level_name(ALMA_BATT_NONE), "none") == 0, "level name none");
    CHECK(strcmp(alma_batt_level_name(ALMA_BATT_CRITICAL), "critical") == 0, "level name critical");

    if (failures) printf("FAILED: %d failure(s) of %d checks\n", failures, checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", checks);
    return failures != 0;
}
