// Host test for Alma's fidget spinner (alma_spinner.c): the pure
// physics, state machine, drag/fling, reward/best rules, tick counting
// and the long-press entry classifier. Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_SPINNER_HOST_TEST -I firmware/src firmware/src/alma_spinner.c tests/alma_spinner_test.c -o /tmp/alma_spinner_test -lm && /tmp/alma_spinner_test
// Run the whole suite with: bash tests/run_tests.sh
#define ALMA_SPINNER_HOST_TEST
#include "alma_spinner.c"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Spin the state forward in 50 ms steps (the firmware's timer rate)
// until it stops, or the step budget runs out. Returns steps taken.
static int spin_to_stop(alma_spinner_t *s, alma_spinner_step_t *last)
{
    int n = 0;
    alma_spinner_step_t r;
    memset(&r, 0, sizeof(r));
    while (s->state == ALMA_SPINNER_SPINNING && n < 2000) {
        r = alma_spinner_step(s, 50);
        n++;
    }
    if (last) *last = r;
    return n;
}

int main(void)
{
    alma_spinner_t s;
    alma_spinner_step_t r;

    // --- RPM conversion.
    CHECK(alma_spinner_rpm(0) == 0, "0 rad/s is 0 RPM");
    CHECK(alma_spinner_rpm(2.0 * M_PI) == 60, "2pi rad/s is 60 RPM");
    CHECK(alma_spinner_rpm(180.0) == 1719, "180 rad/s is 1719 RPM (max)");
    CHECK(alma_spinner_rpm(-2.0 * M_PI) == -60, "backwards flick reads negative RPM");

    // --- open / close.
    alma_spinner_init_state(&s, 1200);
    CHECK(s.state == ALMA_SPINNER_CLOSED && s.best_rpm == 1200, "init: closed, best loaded");
    CHECK(!alma_spinner_close(&s), "close when closed is a no-op");
    CHECK(alma_spinner_open(&s) && s.state == ALMA_SPINNER_OPEN, "open works");
    CHECK(!alma_spinner_open(&s), "open when open is a no-op");
    CHECK(alma_spinner_close(&s) && s.state == ALMA_SPINNER_CLOSED, "close works");

    // --- fling: clamping, nudge rejection, peak.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    CHECK(!alma_spinner_fling(&s, 2.0), "2 rad/s is a nudge, not a fling");
    CHECK(s.state == ALMA_SPINNER_OPEN, "nudge leaves the spinner at rest");
    CHECK(!alma_spinner_fling(&s, -2.0), "backwards nudge also rejected");
    CHECK(alma_spinner_fling(&s, 500.0) && s.state == ALMA_SPINNER_SPINNING,
          "500 rad/s fling accepted (clamped)");
    CHECK(s.omega == 180.0, "fling clamps to 180 rad/s");
    CHECK(alma_spinner_peak_rpm(&s) == 1719, "peak RPM is the clamped fling");
    // A fling while closed does nothing.
    alma_spinner_init_state(&s, 0);
    CHECK(!alma_spinner_fling(&s, 100.0), "fling when closed is a no-op");

    // --- friction decay: a hard flick spins for seconds, then stops.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 150.0);
    int steps = spin_to_stop(&s, &r);
    CHECK(s.state == ALMA_SPINNER_OPEN && s.omega == 0, "spin decays to a stop");
    CHECK(steps > 100 && steps < 400, "150 rad/s spin lasts %d steps of 50 ms (5-20 s)", steps);
    CHECK(r.stopped && r.rewarded && r.new_best && r.best_rpm == 1432,
          "hard spin stops with reward + new best (1432 RPM)");
    CHECK(s.spins == 1, "one qualifying spin counted");
    // A slow spin: stops, but no reward and no best.
    alma_spinner_init_state(&s, 1200);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 20.0);   // ~191 RPM: a real spin, under the 300 bar
    spin_to_stop(&s, &r);
    CHECK(r.stopped && !r.rewarded && !r.new_best && r.best_rpm == 1200,
          "191 RPM spin stops with no reward and no best");
    CHECK(s.spins == 0, "slow spin does not count");
    // Exactly at the bar: 300 RPM earns the reward.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 300.0 * 2.0 * M_PI / 60.0);   // 31.4 rad/s
    spin_to_stop(&s, &r);
    CHECK(r.rewarded && r.best_rpm == 300, "300 RPM exactly earns reward + best");
    // Just under the bar: 299 RPM sets the best (it is the best so far)
    // but earns no reward.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 299.0 * 2.0 * M_PI / 60.0);
    spin_to_stop(&s, &r);
    CHECK(!r.rewarded && r.best_rpm == 299, "299 RPM earns no reward but sets best 299");

    // --- best update is a max, never a downgrade.
    CHECK(alma_spinner_best_update(1200, 900) == 1200, "best never goes down");
    CHECK(alma_spinner_best_update(1200, 1200) == 1200, "equal peak keeps the best");
    CHECK(alma_spinner_best_update(1200, 1500) == 1500, "higher peak replaces the best");
    CHECK(alma_spinner_best_update(0, 0) == 0, "no spin, no best");

    // --- closing mid-spin discards it: no reward, no best.
    alma_spinner_init_state(&s, 500);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 150.0);
    alma_spinner_step(&s, 50);
    CHECK(alma_spinner_close(&s) && s.state == ALMA_SPINNER_CLOSED, "close mid-spin works");
    CHECK(s.best_rpm == 500 && s.spins == 0, "discarded spin: no best, no count");

    // --- drag: the spinner follows the finger, velocity is sampled.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_drag(&s, 0.0, 1000);
    CHECK(s.angle == 0.0, "first drag sample sets the angle");
    alma_spinner_drag(&s, 1.0, 1100);   // 1 rad in 100 ms = 10 rad/s
    CHECK(s.dragging && s.omega > 2.0 && s.omega < 4.0,
          "drag samples velocity (smoothed 10 rad/s -> %.1f)", s.omega);
    alma_spinner_drag(&s, 2.0, 1200);
    CHECK(s.angle > 1.9 && s.angle < 2.1, "drag follows the finger angle");
    double fling = alma_spinner_drag_end(&s, 1200);
    CHECK(fling > 5.0 && fling < 11.0, "drag end returns the sampled fling (%.1f rad/s)", fling);
    CHECK(!s.dragging, "drag ends on release");
    CHECK(alma_spinner_drag_end(&s, 1300) == 0, "second drag end returns 0");
    // A slow drag lifts without flinging.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_drag(&s, 0.0, 1000);
    alma_spinner_drag(&s, 0.1, 2000);   // 0.1 rad/s: barely moving
    CHECK(alma_spinner_drag_end(&s, 2000) == 0, "slow drag does not fling");
    // Grabbing a spinning spinner stops it dead.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 100.0);
    alma_spinner_drag(&s, 0.5, 1000);
    CHECK(s.state == ALMA_SPINNER_OPEN && s.omega == 0, "grabbing a spinner stops it");
    // Drag angle wraps: going from +170 degrees to -170 is a +20 step.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_drag(&s, 170.0 * M_PI / 180.0, 1000);
    alma_spinner_drag(&s, -170.0 * M_PI / 180.0, 1100);
    CHECK(s.omega > 0 && s.omega < 20.0, "angle wrap is a small forward step, not a spin backwards");

    // --- ticks: one per 120 degrees of rotation.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 30.0);   // ~4.8 rev/s: ~14 ticks/s, several per 50 ms step
    int ticks = 0;
    int n = 0;
    while (s.state == ALMA_SPINNER_SPINNING && n < 200) {
        r = alma_spinner_step(&s, 50);
        if (r.tick) ticks++;
        n++;
    }
    CHECK(ticks >= 20, "a 30 rad/s spin ticks often (%d ticks)", ticks);
    // A slow spin still ticks, just rarely.
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, 4.0);    // ~0.64 rev/s: one tick every ~0.5 s
    ticks = 0;
    n = 0;
    while (s.state == ALMA_SPINNER_SPINNING && n < 200) {
        r = alma_spinner_step(&s, 50);
        if (r.tick) ticks++;
        n++;
    }
    CHECK(ticks >= 1 && ticks <= 8, "a 4 rad/s spin ticks a few times (%d)", ticks);

    // --- draw angle stays in [0, 360).
    alma_spinner_init_state(&s, 0);
    alma_spinner_open(&s);
    alma_spinner_fling(&s, -50.0);
    alma_spinner_step(&s, 50);
    double deg = alma_spinner_draw_degrees(&s);
    CHECK(deg >= 0 && deg < 360.0, "draw angle in range (%.1f)", deg);

    // --- step with no spin does nothing.
    alma_spinner_init_state(&s, 700);
    alma_spinner_open(&s);
    r = alma_spinner_step(&s, 50);
    CHECK(!r.tick && !r.stopped && r.best_rpm == 700, "step at rest does nothing");
    r = alma_spinner_step(&s, 0);
    CHECK(!r.tick && !r.stopped, "zero dt does nothing");
    r = alma_spinner_step(&s, -50);
    CHECK(!r.tick && !r.stopped, "negative dt does nothing");

    // --- long-press entry classifier.
    CHECK(alma_spinner_long_press(900, 0), "900 ms, still finger: opens");
    CHECK(alma_spinner_long_press(2000, 24), "2 s, 24 px: opens");
    CHECK(!alma_spinner_long_press(899, 0), "899 ms is too short");
    CHECK(!alma_spinner_long_press(900, 25), "25 px moved is a drag, not a hold");
    CHECK(!alma_spinner_long_press(100, 0), "a tap is not a hold");
    CHECK(!alma_spinner_long_press(900, 200), "a swipe is not a hold");

    // --- state names.
    CHECK(strcmp(alma_spinner_state_name(ALMA_SPINNER_CLOSED), "closed") == 0, "state name closed");
    CHECK(strcmp(alma_spinner_state_name(ALMA_SPINNER_SPINNING), "spinning") == 0, "state name spinning");

    printf("CHECKS %d FAILURES %d\n", checks, failures);
    return failures ? 1 : 0;
}
