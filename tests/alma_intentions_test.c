// Host test for Alma morning intentions (alma_intentions.c): the pure
// state machine (trigger -> prompt -> capture -> confirm), the breathing
// timer, and the prompt/journal lines. Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -I firmware/src tests/alma_intentions_test.c -o /tmp/alma_intentions_test -lm && /tmp/alma_intentions_test
// Run the whole suite with: bash tests/run_tests.sh
#define ALMA_INTENTIONS_HOST_TEST
#include "alma_intentions.c"

#include <stdio.h>
#include <string.h>

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

// gentle=true means inside the gentle-wake window (06:00-10:00) for the
// automatic wake prompt, or a direct open (portal/console) — the glue
// passes true for those. tick_slot is only read for EV_TICK.
static alma_intentions_ctx_t ctx(bool on, bool breathing, bool journal,
                                 bool sleeping, bool gentle, bool prompted,
                                 int tick_slot)
{
    alma_intentions_ctx_t c;
    memset(&c, 0, sizeof(c));
    c.intentions_on = on; c.breathing_on = breathing; c.journal_on = journal;
    c.sleeping = sleeping; c.hour = 7; c.gentle = gentle;
    c.prompted_today = prompted; c.tick_slot = tick_slot;
    return c;
}

static alma_intentions_actions_t tick(alma_intentions_t *st, int slot)
{
    alma_intentions_ctx_t c = ctx(true, true, true, false, true, false, slot);
    return alma_intentions_step(st, ALMA_INTENT_EV_TICK, &c);
}

int main(void)
{
    alma_intentions_ctx_t morning = ctx(true, true, true, false, true, false, 0);
    alma_intentions_t st;
    alma_intentions_actions_t a;

    // --- trigger: the morning window, once a day, awake, intentions on.
    alma_intentions_init_state(&st);
    CHECK(st.state == ALMA_INTENT_IDLE, "starts idle");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    CHECK(st.state == ALMA_INTENT_PROMPTING && (a & ALMA_INTENT_ACT_SHOW_PROMPT),
          "open in the morning window shows the prompt");
    CHECK(a & ALMA_INTENT_ACT_SHOW_JOURNAL, "open shows the journal prompt too (journal on)");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    CHECK(a == ALMA_INTENT_ACT_NONE, "second open while prompting is a no-op");
    // Journal off: the prompt opens, the journal line does not.
    alma_intentions_ctx_t no_journal = ctx(true, true, false, false, true, false, 0);
    alma_intentions_init_state(&st);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &no_journal);
    CHECK(st.state == ALMA_INTENT_PROMPTING && !(a & ALMA_INTENT_ACT_SHOW_JOURNAL),
          "open with journal off shows the prompt without the journal line");

    // --- every gate that must keep her quiet.
    alma_intentions_ctx_t night = ctx(true, true, true, false, false, false, 0);
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &night) == ALMA_INTENT_ACT_NONE
          && st.state == ALMA_INTENT_IDLE, "no prompt outside the morning window");
    alma_intentions_ctx_t off = ctx(false, true, true, false, true, false, 0);
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &off) == ALMA_INTENT_ACT_NONE,
          "no prompt when intentions are off");
    alma_intentions_ctx_t asleep = ctx(true, true, true, true, true, false, 0);
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &asleep) == ALMA_INTENT_ACT_NONE,
          "no prompt while she is asleep");
    alma_intentions_ctx_t done_today = ctx(true, true, true, false, true, true, 0);
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &done_today) == ALMA_INTENT_ACT_NONE,
          "no second prompt on the same day");
    // A new day resets it: prompted_today is false again (the glue reads
    // the day from NVS), so the prompt comes back.
    alma_intentions_ctx_t next_day = ctx(true, true, true, false, true, false, 0);
    alma_intentions_init_state(&st);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &next_day);
    CHECK(st.state == ALMA_INTENT_PROMPTING, "prompt returns on a new day");
    // A missed day is simply a day with no prompt: nothing in the state
    // machine records it, mentions it, or counts it. No streaks.
    alma_intentions_init_state(&st);
    CHECK(st.ticks == 0 && st.state == ALMA_INTENT_IDLE,
          "a missed day leaves no state behind (no streak, no guilt)");

    // --- capture: voice switches the prompt to listening.
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_VOICE, &morning);
    CHECK(st.state == ALMA_INTENT_LISTENING && (a & ALMA_INTENT_ACT_LISTENING),
          "voice during the prompt switches to listening");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_VOICE, &morning);
    CHECK(a == ALMA_INTENT_ACT_NONE, "voice while already listening is a no-op");
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_VOICE, &morning) == ALMA_INTENT_ACT_NONE,
          "voice with no prompt open does nothing");

    // --- ticks: Muse confirms each intention, one at a time, in order.
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = tick(&st, 1);
    CHECK(st.tick[0] && st.ticks == 1 && (a & ALMA_INTENT_ACT_TICK_SLOT)
          && st.state == ALMA_INTENT_LISTENING,
          "tick 1 marks the first intention and switches to listening");
    a = tick(&st, 1);
    CHECK(a == ALMA_INTENT_ACT_NONE && st.ticks == 1,
          "ticking the same slot twice does not double-count");
    a = tick(&st, 3);
    CHECK(st.tick[2] && st.ticks == 2 && st.state == ALMA_INTENT_LISTENING,
          "tick 3 marks the third slot (order is free)");
    a = tick(&st, 2);
    CHECK(st.ticks == 3 && st.tick[0] && st.tick[1] && st.tick[2]
          && st.state == ALMA_INTENT_DONE && (a & ALMA_INTENT_ACT_SHOW_DONE),
          "the third tick completes the day and shows the confirmation");
    // Ticks only land while the prompt is open; bad slots are ignored.
    alma_intentions_init_state(&st);
    CHECK(tick(&st, 1) == ALMA_INTENT_ACT_NONE && st.ticks == 0,
          "tick with no prompt open does nothing");
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    CHECK(tick(&st, 0) == ALMA_INTENT_ACT_NONE && tick(&st, 4) == ALMA_INTENT_ACT_NONE
          && st.ticks == 0, "tick slots 0 and 4 are ignored");

    // --- confirm: done shows the confirmation; the glue closes it after 6 s.
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_DONE, &morning);
    CHECK(st.state == ALMA_INTENT_DONE && (a & ALMA_INTENT_ACT_SHOW_DONE),
          "done shows the confirmation");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_DONE, &morning);
    CHECK(a == ALMA_INTENT_ACT_NONE, "done twice is a no-op");
    // Close, timeout and sleep are all quiet: no mention, no score.
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_CLOSE, &morning);
    CHECK(st.state == ALMA_INTENT_IDLE && (a & ALMA_INTENT_ACT_CLOSE),
          "close from the prompt returns to idle");
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_TIMEOUT, &morning);
    CHECK(st.state == ALMA_INTENT_IDLE && (a & ALMA_INTENT_ACT_CLOSE),
          "10-minute timeout closes quietly");
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_SLEEP, &morning);
    CHECK(st.state == ALMA_INTENT_IDLE && (a & ALMA_INTENT_ACT_CLOSE),
          "falling asleep closes the prompt");
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_CLOSE, &morning) == ALMA_INTENT_ACT_NONE,
          "close while idle is a no-op");

    // --- breathing: from the prompt, and back to the prompt after.
    alma_intentions_init_state(&st);
    alma_intentions_step(&st, ALMA_INTENT_EV_OPEN, &morning);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_BREATHE, &morning);
    CHECK(st.state == ALMA_INTENT_BREATHING && (a & ALMA_INTENT_ACT_START_BREATH),
          "breathe from the prompt starts breathing");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_BREATH_DONE, &morning);
    CHECK(st.state == ALMA_INTENT_PROMPTING
          && (a & ALMA_INTENT_ACT_STOP_BREATH) && (a & ALMA_INTENT_ACT_SHOW_PROMPT),
          "breathing done from the prompt returns to the prompt");
    // Breathing on its own (portal/console): done closes quietly.
    alma_intentions_init_state(&st);
    a = alma_intentions_step(&st, ALMA_INTENT_EV_BREATHE, &morning);
    CHECK(st.state == ALMA_INTENT_BREATHING, "breathe from idle starts breathing");
    a = alma_intentions_step(&st, ALMA_INTENT_EV_BREATH_DONE, &morning);
    CHECK(st.state == ALMA_INTENT_IDLE && (a & ALMA_INTENT_ACT_CLOSE),
          "breathing done on its own closes quietly");
    // Breathing off, or asleep: no breathing at all.
    alma_intentions_ctx_t no_breath = ctx(true, false, true, false, true, false, 0);
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_BREATHE, &no_breath) == ALMA_INTENT_ACT_NONE,
          "no breathing when breathing is off");
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_BREATHE, &asleep) == ALMA_INTENT_ACT_NONE,
          "no breathing while asleep");
    alma_intentions_init_state(&st);
    CHECK(alma_intentions_step(&st, ALMA_INTENT_EV_BREATH_DONE, &morning) == ALMA_INTENT_ACT_NONE,
          "breath done with no breathing running is a no-op");
    CHECK(strcmp(alma_intentions_state_name(ALMA_INTENT_PROMPTING), "prompting") == 0
          && strcmp(alma_intentions_state_name(ALMA_INTENT_BREATHING), "breathing") == 0,
          "state names match the status line");

    // --- the breathing timer: 2 minutes, 4 s in / 4 s out, gentle scale.
    alma_breath_t b;
    alma_breath_init(&b);
    CHECK(b.elapsed_ms == 0 && ALMA_BREATH_TOTAL_MS == 120000, "breathing lasts 2 minutes");
    alma_breath_step_t r = alma_breath_step(&b, 100);
    CHECK(r.phase == 0 && !r.done && r.secs_left == 120, "starts breathing in, 2:00 left");
    int tone_changes = 0;
    int phase_changes = 0;
    double min_scale = 1.0, max_scale = 0.0;
    bool finished = false;
    for (int i = 0; i < 1200; i++) {
        r = alma_breath_step(&b, 100);
        if (r.phase_changed) { phase_changes++; if (r.tone_hz) tone_changes++; }
        if (r.scale < min_scale) min_scale = r.scale;
        if (r.scale > max_scale) max_scale = r.scale;
        if (r.done) { finished = true; break; }
    }
    CHECK(finished, "breathing finishes after 2 minutes");
    CHECK(phase_changes == 29, "29 phase changes in 2 minutes (30 phases, first is free)");
    CHECK(tone_changes == phase_changes, "a soft tone marks every phase change");
    CHECK(r.tone_hz == 440 || r.tone_hz == 330 || r.tone_hz == 0,
          "tones are only the two soft notes (or none)");
    CHECK(min_scale >= 0.54 && min_scale <= 0.56, "breath circle shrinks to about 0.55x");
    CHECK(max_scale >= 0.99 && max_scale <= 1.0, "breath circle grows to 1.0x");
    CHECK(r.secs_left == 0, "timer shows 0:00 at the end");
    r = alma_breath_step(&b, 100);
    CHECK(r.done, "stepping past the end stays done");

    // --- prompt lines: rotate by day, never repeat twice running.
    char line[128];
    alma_intentions_prompt_line(0, line, sizeof(line));
    CHECK(line[0] && strstr(line, "3") != NULL, "day 0 prompt asks for 3 intentions");
    char prev[128];
    strcpy(prev, line);
    bool rotated = false, repeats = false;
    for (int d = 1; d < 14; d++) {
        alma_intentions_prompt_line(d, line, sizeof(line));
        if (strcmp(line, prev) != 0) rotated = true;
        if (strcmp(line, prev) == 0) repeats = true;
        strcpy(prev, line);
    }
    CHECK(rotated, "prompt line rotates across days");
    CHECK(!repeats, "prompt line never repeats on consecutive days");
    char journal[160];
    alma_intentions_journal_line(3, journal, sizeof(journal));
    CHECK(journal[0] && strstr(journal, "carrying") != NULL,
          "journal prompt asks what she is carrying into today");
    CHECK(strcmp(alma_intentions_done_line,
                 "Done — it's on your calendar. Let's do today.") == 0,
          "done line is a kind confirmation");

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
