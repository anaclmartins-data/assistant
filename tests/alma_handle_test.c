// Host test for Alma's handling reactions (flip to tumble, plug surprise).
// Pure logic only: feed fake accelerometer vectors + USB states into
// alma_handle_step() and check the events. No ESP-IDF, no hardware.
// Build: gcc -Wall -Werror -DALMA_HANDLE_HOST_TEST -I firmware/src firmware/src/alma_handle.c tests/alma_handle_test.c -o /tmp/alma_handle_test && /tmp/alma_handle_test
#include <stdio.h>
#include <string.h>

#include "alma_handle.h"

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

static void step_n(alma_handle_state_t *s, int16_t x, int16_t y, int16_t z, bool usb, uint32_t *now, int n, alma_handle_event_t *ev_out)
{
    alma_handle_event_t ev = ALMA_HANDLE_NONE;
    for (int i = 0; i < n; i++) {
        *now += 100;
        ev = alma_handle_step(s, x, y, z, usb, *now);
        if (ev != ALMA_HANDLE_NONE && ev_out) *ev_out = ev;
    }
    if (ev_out && ev == ALMA_HANDLE_NONE) *ev_out = ALMA_HANDLE_NONE;
}

int main(void)
{
    // --- single-sample classifier ---
    CHECK(alma_handle_upside_down(0, -1000, 0), "upside-down (0,-1000,0) is a flip");
    CHECK(alma_handle_upside_down(50, -990, 30), "near upside-down with small x/z is a flip");
    CHECK(!alma_handle_upside_down(0, 1000, 0), "upright (0,1000,0) is not a flip");
    CHECK(!alma_handle_upside_down(0, 0, 1000), "face-up flat (0,0,1000) is not a flip");
    CHECK(!alma_handle_upside_down(0, 0, -1000), "face-down flat is not a flip");
    CHECK(!alma_handle_upside_down(-1000, 0, 0), "sideways (-1000,0,0) is not a flip");
    CHECK(!alma_handle_upside_down(1000, 0, 0), "sideways (1000,0,0) is not a flip");
    CHECK(!alma_handle_upside_down(0, -600, 0), "weak -Y (-600) is not a flip (below -700)");
    CHECK(!alma_handle_upside_down(0, -1000, 900), "upside-down but Z-dominant is not a flip");
    CHECK(!alma_handle_upside_down(0, -2000, 0), "free-fall/shake magnitude (2000) is not a flip");
    CHECK(!alma_handle_upside_down(0, -100, 0), "near-zero magnitude is not a flip");
    CHECK(!alma_handle_upside_down(0, -800, -800), "diagonal -Y/-Z is not a flip (Y not dominant)");

    // --- full state machine: flip triggers a tumble after 0.5 s ---
    {
        alma_handle_state_t s;
        memset(&s, 0, sizeof(s));
        s.armed = true;
        s.boot_ms = 0;
        s.last_tumble_ms = (uint32_t)-10000;
        s.last_plug_ms = (uint32_t)-10000;
        uint32_t now = 10000;  // past the boot-plug window
        s.boot_plug_done = true;
        alma_handle_event_t ev = ALMA_HANDLE_NONE;
        step_n(&s, 0, 1000, 0, true, &now, 10, NULL);           // upright, settle filter
        CHECK(ev == ALMA_HANDLE_NONE, "upright produces no event");
        step_n(&s, 0, -1000, 0, true, &now, 4, &ev);            // upside-down, 0.4 s
        CHECK(ev == ALMA_HANDLE_NONE, "0.4 s upside-down does not tumble yet (needs 0.5 s)");
        step_n(&s, 0, -1000, 0, true, &now, 1, &ev);            // 0.5 s
        CHECK(ev == ALMA_HANDLE_TUMBLE, "0.5 s upside-down tumbles");
        step_n(&s, 0, -1000, 0, true, &now, 20, &ev);           // stay upside-down
        CHECK(ev == ALMA_HANDLE_NONE, "staying upside-down does not retrigger");
        step_n(&s, 0, 1000, 0, true, &now, 10, NULL);           // righted
        now += 11000;                                            // cooldown passes
        step_n(&s, 0, -1000, 0, true, &now, 5, &ev);            // flip again
        CHECK(ev == ALMA_HANDLE_TUMBLE, "flip again after righting + cooldown tumbles");
    }

    // --- shaking never triggers ---
    {
        alma_handle_state_t s;
        memset(&s, 0, sizeof(s));
        s.armed = true; s.boot_ms = 0; s.boot_plug_done = true;
        s.last_tumble_ms = (uint32_t)-10000; s.last_plug_ms = (uint32_t)-10000;
        uint32_t now = 10000;
        alma_handle_event_t ev = ALMA_HANDLE_NONE;
        for (int i = 0; i < 30; i++) {   // 3 s of shaking: alternating big vectors
            now += 100;
            int16_t y = (i % 2) ? -1800 : 300;
            ev = alma_handle_step(&s, 400, y, 200, true, now);
            if (ev != ALMA_HANDLE_NONE) break;
        }
        CHECK(ev == ALMA_HANDLE_NONE, "3 s of shaking does not tumble");
    }

    // --- plug: boot surprise once, then once per plug transition ---
    {
        alma_handle_state_t s;
        memset(&s, 0, sizeof(s));
        s.armed = true; s.boot_ms = 0;
        s.last_tumble_ms = (uint32_t)-10000; s.last_plug_ms = (uint32_t)-10000;
        uint32_t now = 0;
        alma_handle_event_t ev = ALMA_HANDLE_NONE;
        step_n(&s, 0, 1000, 0, true, &now, 29, &ev);            // 2.9 s
        CHECK(ev == ALMA_HANDLE_NONE, "no plug surprise before 3 s");
        step_n(&s, 0, 1000, 0, true, &now, 1, &ev);             // 3.0 s
        CHECK(ev == ALMA_HANDLE_PLUG, "boot plug surprise fires at ~3 s");
        step_n(&s, 0, 1000, 0, true, &now, 100, &ev);           // USB stays in, 10 s
        CHECK(ev == ALMA_HANDLE_NONE, "USB staying in never repeats the surprise");
        step_n(&s, 0, 1000, 0, false, &now, 5, NULL);           // unplug
        step_n(&s, 0, 1000, 0, true, &now, 1, &ev);             // replug, 1st poll
        CHECK(ev == ALMA_HANDLE_NONE, "replug needs a 2nd confirming poll");
        step_n(&s, 0, 1000, 0, true, &now, 1, &ev);             // replug, 2nd poll
        CHECK(ev == ALMA_HANDLE_PLUG, "confirmed replug fires the surprise again");
    }

    printf("alma_handle: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
