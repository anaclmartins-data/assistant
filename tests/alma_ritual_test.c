// Host test for Alma rituals (alma_ritual.c): the pure state machine,
// gentle-wake window, line rotation, weather bits, and the lullaby
// notes/samples. Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -DALMA_RITUAL_HOST_TEST -I firmware/src firmware/src/alma_ritual.c tests/alma_ritual_test.c -o /tmp/alma_ritual_test && /tmp/alma_ritual_test
// Run the whole suite with: bash tests/run_tests.sh
#define ALMA_RITUAL_HOST_TEST
#include "alma_ritual.c"

#include <stdio.h>
#include <string.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static alma_ritual_ctx_t ctx(bool rituals, bool lullaby, int vol, bool quiet, int hour,
                             int ws, int we, bool sleeping)
{
    alma_ritual_ctx_t c;
    memset(&c, 0, sizeof(c));
    c.rituals_on = rituals; c.lullaby_on = lullaby; c.volume = vol;
    c.quiet_now = quiet; c.hour = hour; c.wake_start = ws; c.wake_end = we;
    c.pet_sleeping = sleeping;
    return c;
}

int main(void)
{
    alma_ritual_ctx_t day = ctx(true, true, 50, false, 20, 6, 10, false);
    alma_ritual_ctx_t night = ctx(true, true, 50, true, 23, 6, 10, true);
    alma_ritual_state_t st;
    alma_ritual_actions_t a;

    // --- goodnight: wind-down, then sleep after the timer.
    st = ALMA_RITUAL_IDLE;
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &day);
    CHECK(st == ALMA_RITUAL_WINDING_DOWN, "goodnight starts wind-down");
    CHECK((a & ALMA_RITUAL_ACT_LOOK_SLEEPY) && (a & ALMA_RITUAL_ACT_SHOW_GOODNIGHT)
          && (a & ALMA_RITUAL_ACT_LULLABY) && !(a & ALMA_RITUAL_ACT_SLEEP),
          "wind-down: sleepy look + line + lullaby, no sleep yet");
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_WIND_DOWN_DONE, &day) == ALMA_RITUAL_ACT_SLEEP
          && st == ALMA_RITUAL_SLEEPING, "wind-down done -> sleep");
    // A second goodnight while asleep does nothing.
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &night) == ALMA_RITUAL_ACT_NONE
          && st == ALMA_RITUAL_SLEEPING, "goodnight while asleep is a no-op");
    // Wind-down done when not winding down does nothing.
    st = ALMA_RITUAL_IDLE;
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_WIND_DOWN_DONE, &day) == ALMA_RITUAL_ACT_NONE,
          "wind-down done outside wind-down is a no-op");

    // --- skip / interrupt cancels the wind-down; she stays up.
    st = ALMA_RITUAL_IDLE;
    alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &day);
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_SKIP, &day) == ALMA_RITUAL_ACT_NONE
          && st == ALMA_RITUAL_IDLE, "skip cancels wind-down, she stays up");
    st = ALMA_RITUAL_IDLE;
    alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &day);
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_INTERRUPT, &day) == ALMA_RITUAL_ACT_NONE
          && st == ALMA_RITUAL_IDLE, "tap/pickup/voice interrupts wind-down");
    // Skip when idle does nothing.
    st = ALMA_RITUAL_IDLE;
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_SKIP, &day) == ALMA_RITUAL_ACT_NONE,
          "skip when idle is a no-op");

    // --- rituals off: plain sleep, plain wake, no line, no sound.
    alma_ritual_ctx_t off = ctx(false, false, 50, false, 20, 6, 10, false);
    st = ALMA_RITUAL_IDLE;
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &off);
    CHECK(a == ALMA_RITUAL_ACT_SLEEP && st == ALMA_RITUAL_SLEEPING,
          "rituals off: goodnight sleeps at once, silently");
    st = ALMA_RITUAL_SLEEPING;
    alma_ritual_ctx_t off_asleep = ctx(false, false, 50, false, 8, 6, 10, true);
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE, &off_asleep);
    CHECK(a == ALMA_RITUAL_ACT_WAKE && st == ALMA_RITUAL_IDLE,
          "rituals off: wake is plain, no greeting");
    // Lullaby off (rituals on): wind-down without sound.
    alma_ritual_ctx_t nolull = ctx(true, false, 50, false, 20, 6, 10, false);
    st = ALMA_RITUAL_IDLE;
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &nolull);
    CHECK((a & ALMA_RITUAL_ACT_SHOW_GOODNIGHT) && !(a & ALMA_RITUAL_ACT_LULLABY),
          "lullaby off: line shows, no lullaby");
    // Volume 0: no lullaby either (nothing to hear).
    alma_ritual_ctx_t mute = ctx(true, true, 0, false, 20, 6, 10, false);
    st = ALMA_RITUAL_IDLE;
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &mute);
    CHECK(!(a & ALMA_RITUAL_ACT_LULLABY), "volume 0: no lullaby");

    // --- wake: full greeting outside quiet hours, screen-only at night.
    st = ALMA_RITUAL_SLEEPING;
    alma_ritual_ctx_t morning = ctx(true, true, 50, false, 8, 6, 10, true);
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE, &morning);
    CHECK(st == ALMA_RITUAL_WAKING && (a & ALMA_RITUAL_ACT_WAKE)
          && (a & ALMA_RITUAL_ACT_SHOW_WAKE) && (a & ALMA_RITUAL_ACT_WAKE_CHIRP)
          && (a & ALMA_RITUAL_ACT_BOUNCE),
          "morning wake: wake + line + chirp + bounce");
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE_DONE, &morning) == ALMA_RITUAL_ACT_NONE
          && st == ALMA_RITUAL_IDLE, "wake done -> idle");
    st = ALMA_RITUAL_SLEEPING;
    a = alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE, &night);
    CHECK(a == ALMA_RITUAL_ACT_SCREEN_ONLY && st == ALMA_RITUAL_SLEEPING,
          "3 am wake: screen only, pet stays asleep, no greeting");
    // Wake when already awake does nothing.
    st = ALMA_RITUAL_IDLE;
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE, &day) == ALMA_RITUAL_ACT_NONE,
          "wake when awake is a no-op");
    // Wake during a wind-down cancels it (she is already awake).
    st = ALMA_RITUAL_IDLE;
    alma_ritual_step(&st, ALMA_RITUAL_EV_GOODNIGHT, &day);
    CHECK(alma_ritual_step(&st, ALMA_RITUAL_EV_WAKE, &day) == ALMA_RITUAL_ACT_NONE
          && st == ALMA_RITUAL_IDLE, "wake during wind-down cancels it");

    // --- gentle-wake window: 06:00-10:00 by default, wraps midnight.
    CHECK(alma_ritual_gentle_wake(6, 6, 10), "06:00 is gentle");
    CHECK(alma_ritual_gentle_wake(9, 6, 10), "09:00 is gentle");
    CHECK(!alma_ritual_gentle_wake(10, 6, 10), "10:00 is not gentle");
    CHECK(!alma_ritual_gentle_wake(5, 6, 10), "05:00 is not gentle");
    CHECK(!alma_ritual_gentle_wake(20, 6, 10), "20:00 is not gentle");
    CHECK(alma_ritual_gentle_wake(23, 22, 2), "23:00 is gentle in a 22-02 window");
    CHECK(alma_ritual_gentle_wake(1, 22, 2), "01:00 is gentle in a 22-02 window");
    CHECK(!alma_ritual_gentle_wake(12, 22, 2), "12:00 is not gentle in a 22-02 window");
    CHECK(!alma_ritual_gentle_wake(8, 7, 7), "start == end means no gentle window");
    CHECK(!alma_ritual_gentle_wake(-1, 6, 10), "unknown hour is never gentle");
    CHECK(!alma_ritual_gentle_wake(8, 24, 10), "bad window start is never gentle");

    // --- lines: rotation by day, gentle vs plain, weather bits.
    char buf[192];
    alma_ritual_goodnight_line(0, buf, sizeof(buf));
    CHECK(strlen(buf) > 10 && strstr(buf, "Night") != NULL, "goodnight line day 0");
    char line0[192], line1[192];
    alma_ritual_goodnight_line(0, line0, sizeof(line0));
    alma_ritual_goodnight_line(1, line1, sizeof(line1));
    CHECK(strcmp(line0, line1) != 0, "goodnight lines rotate by day");
    alma_ritual_goodnight_line(-5, buf, sizeof(buf));
    CHECK(buf[0] != '\0', "negative day index still gives a line");
    alma_ritual_wake_line(0, ALMA_OUTFIT_COLD, true, buf, sizeof(buf));
    CHECK(strstr(buf, "Morning") != NULL && strstr(buf, "red coat") != NULL,
          "gentle wake line has morning + cold outfit");
    alma_ritual_wake_line(0, ALMA_OUTFIT_RAIN, true, buf, sizeof(buf));
    CHECK(strstr(buf, "raincoat") != NULL, "gentle wake line knows rain");
    alma_ritual_wake_line(0, ALMA_OUTFIT_SUN, true, buf, sizeof(buf));
    CHECK(strstr(buf, "sunglasses") != NULL, "gentle wake line knows sun");
    alma_ritual_wake_line(0, ALMA_OUTFIT_COLD, false, buf, sizeof(buf));
    CHECK(strstr(buf, "Morning") == NULL && strstr(buf, "red coat") == NULL,
          "plain wake line is short, no weather bit");
    alma_ritual_weather_bit(ALMA_OUTFIT_SNOW, buf, sizeof(buf));
    CHECK(strstr(buf, "snowing") != NULL, "weather bit knows snow");
    alma_ritual_weather_bit(ALMA_OUTFIT_WIND, buf, sizeof(buf));
    CHECK(strstr(buf, "blustery") != NULL, "weather bit knows wind");
    alma_ritual_weather_bit(ALMA_OUTFIT_NONE, buf, sizeof(buf));
    CHECK(strstr(buf, "plain") != NULL, "weather bit knows none");
    alma_ritual_weather_bit((alma_outfit_t)99, buf, sizeof(buf));
    CHECK(buf[0] != '\0', "out-of-range outfit falls back to a line");

    // --- lullaby: three descending notes, 640 ms total, quiet samples.
    CHECK(ALMA_RITUAL_LULLABY_NOTES == 3, "lullaby has 3 notes");
    CHECK(alma_ritual_lullaby[0].freq_hz > alma_ritual_lullaby[1].freq_hz
          && alma_ritual_lullaby[1].freq_hz > alma_ritual_lullaby[2].freq_hz,
          "lullaby notes descend");
    CHECK(alma_ritual_lullaby_total_ms() == 640, "lullaby lasts 640 ms");
    CHECK(alma_ritual_lullaby_total_ms() <= 1000, "lullaby is under a second");
    int16_t s0 = alma_ritual_lullaby_sample(0, 0, 50);
    CHECK(s0 == 0, "lullaby starts at silence (envelope attack)");
    int16_t peak = 0;
    for (int i = 0; i < 180 * 16; i++) {
        int16_t v = alma_ritual_lullaby_sample(0, i, 50);
        if (v < 0) v = (int16_t)-v;
        if (v > peak) peak = v;
    }
    CHECK(peak > 500 && peak <= 3000, "lullaby peak is soft (volume 50, halved)");
    CHECK(alma_ritual_lullaby_sample(0, 100, 0) == 0, "volume 0 is silence");
    CHECK(alma_ritual_lullaby_sample(0, 100, 100) != 0, "volume 100 still sounds");
    CHECK(alma_ritual_lullaby_sample(3, 0, 50) == 0, "note out of range is silence");
    CHECK(alma_ritual_lullaby_sample(0, 180 * 16, 50) == 0, "past the note's end is silence");
    CHECK(strcmp(alma_ritual_state_name(ALMA_RITUAL_WINDING_DOWN), "winding down") == 0,
          "state name winding down");
    CHECK(strcmp(alma_ritual_state_name(ALMA_RITUAL_SLEEPING), "sleeping") == 0,
          "state name sleeping");

    if (failures) printf("FAILED: %d failure(s) of %d checks\n", failures, checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", checks);
    return failures != 0;
}
