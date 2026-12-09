// Host test for Alma sleep wake-on-pickup (alma_sleep.c): the pure
// classifier only — the ESP glue (pet/screen sync, the handle-task hook)
// needs the board. Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_SLEEP_HOST_TEST -I firmware/src firmware/src/alma_sleep.c tests/alma_sleep_test.c -o /tmp/alma_sleep_test && /tmp/alma_sleep_test
#define ALMA_SLEEP_HOST_TEST
#include "alma_sleep.c"

#include <stdio.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void)
{
    const int T = ALMA_SLEEP_PICKUP_DEFAULT_MG;   // 350 mg
    // A real pickup: the gravity vector jumps by more than the threshold.
    CHECK(alma_sleep_pickup(0, 500, 0, T), "lift straight up 500mg wakes");
    CHECK(alma_sleep_pickup(400, 0, 0, T), "400mg sideways wakes");
    CHECK(!alma_sleep_pickup(200, 200, 200, T), "200+200+200mg (346mg total) is just under — no wake");
    CHECK(alma_sleep_pickup(250, 250, 0, T), "250+250mg (354mg total) wakes");
    CHECK(alma_sleep_pickup(0, -1000, 0, T), "flip upside-down wakes (a pickup, not a tumble test)");
    // Small movements do not wake her.
    CHECK(!alma_sleep_pickup(0, 0, 0, T), "no movement does not wake");
    CHECK(!alma_sleep_pickup(100, 100, 0, T), "small nudge 141mg does not wake");
    CHECK(!alma_sleep_pickup(0, 349, 0, T), "349mg (just under threshold) does not wake");
    CHECK(alma_sleep_pickup(0, 351, 0, T), "351mg (just over threshold) wakes");
    // A slow tilt is many small steps, not one jump: each step is under the
    // threshold, so none of them wakes her (the ESP glue re-references the
    // vector every poll for exactly this reason).
    CHECK(!alma_sleep_pickup(0, 50, 0, T), "one slow-tilt step does not wake");
    // Sensitivity bounds: a lower threshold wakes more easily, a higher one less.
    CHECK(alma_sleep_pickup(0, 200, 0, 100), "200mg wakes at 100mg sensitivity");
    CHECK(!alma_sleep_pickup(0, 200, 0, 1000), "200mg does not wake at 1000mg sensitivity");
    CHECK(alma_sleep_pickup(0, 1000, 0, 1000) == false, "exactly at threshold does not wake (must exceed it)");
    // Degenerate thresholds never wake.
    CHECK(!alma_sleep_pickup(0, 2000, 0, 0), "threshold 0 never wakes");
    CHECK(!alma_sleep_pickup(0, 2000, 0, -5), "negative threshold never wakes");
    // Defaults are in the documented range.
    CHECK(ALMA_SLEEP_PICKUP_DEFAULT_MG >= ALMA_SLEEP_PICKUP_MIN_MG
          && ALMA_SLEEP_PICKUP_DEFAULT_MG <= ALMA_SLEEP_PICKUP_MAX_MG,
          "default sensitivity is inside 100..1000mg");

    if (failures) printf("FAILED: %d failure(s) of %d checks\n", failures, checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", checks);
    return failures != 0;
}
