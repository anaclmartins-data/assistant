// Host test for Alma's Learn English (pure logic only, no ESP-IDF).
// From the repo root: gcc -Wall -Wextra -Werror -I firmware/src
//   tests/alma_learn_test.c -o /tmp/alma_learn_test && /tmp/alma_learn_test
// The test includes alma_learn.c directly; the ESP-IDF glue is
// compiled out under ALMA_LEARN_HOST_TEST (defined below).
#define ALMA_LEARN_HOST_TEST
#include "alma_learn.c"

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
    /* Modes: four, in panel order, with the exact phrases the cloud
     * prompt keys on (prompts/alma-english-learning.md). */
    for (int m = 0; m < ALMA_LEARN_MODE_COUNT; m++) {
        char name[48];
        snprintf(name, sizeof(name), "mode %d is valid", m);
        CHECK(alma_learn_mode_valid(m), name);
    }
    CHECK(!alma_learn_mode_valid(-1), "mode -1 rejected");
    CHECK(!alma_learn_mode_valid(4), "mode 4 rejected");
    CHECK(!strcmp(alma_learn_mode_name(0), "Conversation"), "mode 0 name");
    CHECK(!strcmp(alma_learn_mode_name(1), "Pronunciation"), "mode 1 name");
    CHECK(!strcmp(alma_learn_mode_name(2), "Word traps"), "mode 2 name");
    CHECK(!strcmp(alma_learn_mode_name(3), "Listening"), "mode 3 name");
    CHECK(!strcmp(alma_learn_mode_name(9), "Conversation"), "invalid mode reads as Conversation");
    CHECK(!strcmp(alma_learn_mode_phrase(0), "Alma, let's practise English conversation"),
          "conversation phrase (cloud keys on this)");
    CHECK(!strcmp(alma_learn_mode_phrase(1), "Alma, let's practise pronunciation"),
          "pronunciation phrase (cloud keys on this)");
    CHECK(!strcmp(alma_learn_mode_phrase(2), "Alma, let's practise word traps"),
          "word traps phrase (cloud keys on this)");
    CHECK(!strcmp(alma_learn_mode_phrase(3), "Alma, let's practise listening"),
          "listening phrase (cloud keys on this)");
    for (int m = 0; m < ALMA_LEARN_MODE_COUNT; m++) {
        char name[48];
        snprintf(name, sizeof(name), "mode %d hint non-empty", m);
        CHECK(alma_learn_mode_hint(m)[0] != '\0', name);
    }

    /* Levels: Auto + CEFR A1..C2, cycling back to Auto. */
    CHECK(alma_learn_level_valid(0), "level Auto valid");
    for (int l = 1; l <= 6; l++) {
        char name[48];
        snprintf(name, sizeof(name), "level %d valid", l);
        CHECK(alma_learn_level_valid(l), name);
    }
    CHECK(!alma_learn_level_valid(-1), "level -1 rejected");
    CHECK(!alma_learn_level_valid(7), "level 7 rejected");
    CHECK(!strcmp(alma_learn_level_name(0), "Auto"), "level 0 = Auto");
    CHECK(!strcmp(alma_learn_level_name(1), "A1"), "level 1 = A1");
    CHECK(!strcmp(alma_learn_level_name(3), "B1"), "level 3 = B1");
    CHECK(!strcmp(alma_learn_level_name(6), "C2"), "level 6 = C2");
    CHECK(!strcmp(alma_learn_level_name(99), "Auto"), "invalid level reads as Auto");
    CHECK(alma_learn_level_next(0) == 1, "Auto cycles to A1");
    CHECK(alma_learn_level_next(3) == 4, "B1 cycles to B2");
    CHECK(alma_learn_level_next(6) == 0, "C2 cycles back to Auto");
    CHECK(alma_learn_level_next(99) == 0, "invalid level cycles to Auto");
    CHECK(alma_learn_level_next(-2) == 0, "negative level cycles to Auto");

    /* Menu row value. */
    char buf[32];
    alma_learn_menu_value(0, 0, buf, sizeof(buf));
    CHECK(!strcmp(buf, ""), "row value empty before anything is set");
    alma_learn_menu_value(3, 12, buf, sizeof(buf));
    CHECK(!strcmp(buf, "B1, 12 sessions"), "row value level + sessions");
    alma_learn_menu_value(0, 3, buf, sizeof(buf));
    CHECK(!strcmp(buf, "3 sessions"), "row value sessions only under Auto");
    alma_learn_menu_value(0, 1, buf, sizeof(buf));
    CHECK(!strcmp(buf, "1 session"), "row value singular session");
    alma_learn_menu_value(5, 0, buf, sizeof(buf));
    CHECK(!strcmp(buf, "C1"), "row value level only");
    alma_learn_menu_value(99, -4, buf, sizeof(buf));
    CHECK(!strcmp(buf, ""), "row value invalid level + negative sessions reads empty");
    char tiny[4];
    alma_learn_menu_value(6, 12345, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny), "row value truncates safely");
    alma_learn_menu_value(3, 12, NULL, 0);   // must not crash
    CHECK(true, "row value tolerates NULL buffer");

    /* Session count. */
    CHECK(alma_learn_sessions_after_done(0) == 1, "first session counts 1");
    CHECK(alma_learn_sessions_after_done(41) == 42, "sessions increment");
    CHECK(alma_learn_sessions_after_done(-5) == 1, "negative count recovers to 1");
    CHECK(alma_learn_sessions_after_done(100000) == 100000, "count capped");
    CHECK(ALMA_LEARN_REWARD_HAPPY == 3 && ALMA_LEARN_REWARD_ENERGY == -1,
          "reward matches spinner/pomodoro (+3 happy, -1 energy)");

    /* Panel state machine. */
    alma_learn_t s;
    alma_learn_init_state(&s);
    alma_learn_ctx_t awake = { .sleeping = false, .mode = -1 };
    alma_learn_ctx_t asleep = { .sleeping = true, .mode = -1 };
    CHECK(s.state == ALMA_LEARN_CLOSED && s.mode == -1, "starts closed");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_OPEN, &asleep) == ALMA_LEARN_ACT_NONE
          && s.state == ALMA_LEARN_CLOSED, "does not open while asleep");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_PICK, &awake) == ALMA_LEARN_ACT_NONE,
          "pick while closed does nothing");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_START, &awake) == ALMA_LEARN_ACT_NONE,
          "start while closed does nothing");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_OPEN, &awake) == ALMA_LEARN_ACT_SHOW_MODES
          && s.state == ALMA_LEARN_MODES, "open shows the modes");
    alma_learn_ctx_t bad_pick = { .sleeping = false, .mode = 7 };
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_PICK, &bad_pick) == ALMA_LEARN_ACT_NONE
          && s.state == ALMA_LEARN_MODES, "invalid mode pick ignored");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_START, &awake) == ALMA_LEARN_ACT_NONE
          && s.state == ALMA_LEARN_MODES, "start from modes does nothing (phrase first)");
    alma_learn_ctx_t pick = { .sleeping = false, .mode = ALMA_LEARN_PRONUNCIATION };
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_PICK, &pick) == ALMA_LEARN_ACT_SHOW_SAY
          && s.state == ALMA_LEARN_SAY && s.mode == ALMA_LEARN_PRONUNCIATION,
          "pick shows the phrase panel");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_BACK, &awake) == ALMA_LEARN_ACT_SHOW_MODES
          && s.state == ALMA_LEARN_MODES && s.mode == -1, "back returns to the modes");
    alma_learn_ctx_t pick2 = { .sleeping = false, .mode = ALMA_LEARN_LISTENING };
    alma_learn_step(&s, ALMA_LEARN_EV_PICK, &pick2);
    alma_learn_actions_t act = alma_learn_step(&s, ALMA_LEARN_EV_START, &awake);
    CHECK(act == (ALMA_LEARN_ACT_SHOW_SESSION | ALMA_LEARN_ACT_START_CALL)
          && s.state == ALMA_LEARN_SESSION, "start opens the session panel and starts the call");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_CLOSE, &awake)
              == (ALMA_LEARN_ACT_CLOSE | ALMA_LEARN_ACT_END_CALL)
          && s.state == ALMA_LEARN_CLOSED, "closing a session ends the call");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_CLOSE, &awake) == ALMA_LEARN_ACT_NONE,
          "close while closed does nothing");
    alma_learn_step(&s, ALMA_LEARN_EV_OPEN, &awake);
    alma_learn_step(&s, ALMA_LEARN_EV_PICK, &pick);
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_CLOSE, &awake) == ALMA_LEARN_ACT_CLOSE
          && s.state == ALMA_LEARN_CLOSED && s.mode == -1, "X closes from the phrase panel");
    alma_learn_step(&s, ALMA_LEARN_EV_OPEN, &awake);
    alma_learn_step(&s, ALMA_LEARN_EV_PICK, &pick);
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_OPEN, &awake) == ALMA_LEARN_ACT_SHOW_MODES
          && s.state == ALMA_LEARN_MODES, "reopening goes back to the mode list");
    CHECK(alma_learn_step(NULL, ALMA_LEARN_EV_OPEN, &awake) == ALMA_LEARN_ACT_NONE,
          "NULL state tolerated");
    CHECK(alma_learn_step(&s, ALMA_LEARN_EV_OPEN, NULL) == ALMA_LEARN_ACT_NONE,
          "NULL ctx tolerated");
    CHECK(!strcmp(alma_learn_state_name(ALMA_LEARN_CLOSED), "closed"), "state name closed");
    CHECK(!strcmp(alma_learn_state_name(ALMA_LEARN_MODES), "modes"), "state name modes");
    CHECK(!strcmp(alma_learn_state_name(ALMA_LEARN_SAY), "say"), "state name say");
    CHECK(!strcmp(alma_learn_state_name(ALMA_LEARN_ASK), "ask"), "state name ask");

    /* Tap-the-answer label parser: the sanitisation rules. */
    alma_learn_ask_t ask;
    memset(&ask, 0, sizeof(ask));
    { char say[ALMA_LEARN_SAY_MAX + 1];
      CHECK(alma_learn_parse_say("Good morning! How are you?", say, sizeof(say))
            && !strcmp(say, "Good morning! How are you?"), "say text accepted");
      CHECK(!alma_learn_parse_say("", say, sizeof(say)), "empty say refused");
      CHECK(!alma_learn_parse_say("ola\xc3\xa9", say, sizeof(say)), "accented say refused");
      CHECK(!alma_learn_parse_say("a|b", say, sizeof(say)), "delimiter in say refused");
      CHECK(!alma_learn_parse_say("trailing ", say, sizeof(say)), "trailing space refused"); }
    CHECK(alma_learn_parse_ask("ship|sheep", &ask) && ask.count == 2
          && !strcmp(ask.label[0], "ship") && !strcmp(ask.label[1], "sheep"),
          "ask parses two options");
    CHECK(alma_learn_parse_ask("depend on|depend of|depend in", &ask)
          && ask.count == 3 && !strcmp(ask.label[0], "depend on"),
          "ask parses three options with internal spaces");
    CHECK(alma_learn_parse_ask("a|b|c|d", &ask) && ask.count == 4,
          "ask parses four options");
    CHECK(alma_learn_parse_ask("don't|do not", &ask), "ask apostrophe ok");
    CHECK(alma_learn_parse_ask("well-known|famous", &ask), "ask hyphen ok");
    CHECK(alma_learn_parse_ask("thirteen|thirty", &ask), "ask number words ok");
    CHECK(alma_learn_parse_ask("15|50", &ask), "ask digit labels ok");
    CHECK(alma_learn_parse_ask("I have done it.|I did it yesterday.", &ask),
          "ask sentence options with full stops ok");
    CHECK(alma_learn_parse_ask("Where is it?|Where it is?", &ask),
          "ask question options ok");
    CHECK(alma_learn_parse_ask("abcdefghijklmnopqrstuvwx|sheep", &ask),
          "ask 24-char label ok");
    CHECK(!alma_learn_parse_ask("ship", &ask), "ask one option refused");
    CHECK(!alma_learn_parse_ask("a|b|c|d|e", &ask), "ask five options refused");
    CHECK(!alma_learn_parse_ask("", &ask), "ask empty refused");
    CHECK(!alma_learn_parse_ask(NULL, &ask), "ask NULL refused");
    CHECK(!alma_learn_parse_ask("ship|sheep", NULL), "ask NULL out refused");
    CHECK(!alma_learn_parse_ask("ship|", &ask), "ask trailing bar refused");
    CHECK(!alma_learn_parse_ask("|sheep", &ask), "ask leading bar refused");
    CHECK(!alma_learn_parse_ask("ship||sheep", &ask), "ask empty label refused");
    CHECK(!alma_learn_parse_ask("abcdefghijklmnopqrstuvwxy|sheep", &ask),
          "ask 25-char label refused");
    CHECK(!alma_learn_parse_ask(" ship|sheep", &ask), "ask leading space refused");
    CHECK(!alma_learn_parse_ask("ship |sheep", &ask), "ask space before bar refused");
    CHECK(!alma_learn_parse_ask("ship|sheep ", &ask), "ask trailing space refused");
    CHECK(!alma_learn_parse_ask("depend  on|depend of", &ask),
          "ask double space refused");
    CHECK(!alma_learn_parse_ask("-ship|sheep", &ask), "ask leading hyphen refused");
    CHECK(!alma_learn_parse_ask("'ship|sheep", &ask), "ask leading apostrophe refused");
    CHECK(!alma_learn_parse_ask("ship-|sheep", &ask), "ask trailing hyphen refused");
    CHECK(!alma_learn_parse_ask("dogs'|cats", &ask), "ask trailing apostrophe refused");
    CHECK(!alma_learn_parse_ask("ship;sheep|sheep", &ask), "ask semicolon refused");
    CHECK(!alma_learn_parse_ask("a=b|c", &ask), "ask equals refused");
    CHECK(!alma_learn_parse_ask("a:b|c", &ask), "ask colon refused");
    CHECK(!alma_learn_parse_ask("<ship>|sheep", &ask), "ask angle brackets refused");
    CHECK(!alma_learn_parse_ask("ship\"|sheep", &ask), "ask quote refused");
    CHECK(!alma_learn_parse_ask("ship\\|sheep", &ask), "ask backslash refused");
    CHECK(!alma_learn_parse_ask("ship/sink|sheep", &ask), "ask slash refused");
    CHECK(!alma_learn_parse_ask("ship|sheep\n", &ask), "ask newline refused");
    CHECK(!alma_learn_parse_ask("ship\t|sheep", &ask), "ask tab refused");
    CHECK(!alma_learn_parse_ask("n\xc3\xa3o|sim", &ask),
          "ask accented label refused (font has no Latin-1 letters)");
    CHECK(!alma_learn_parse_ask("caf\xc3\xa9|tea", &ask),
          "ask e-acute refused");
    /* A refused parse leaves the previous ask untouched. */
    alma_learn_parse_ask("ship|sheep", &ask);
    CHECK(!alma_learn_parse_ask("bad;label|sheep", &ask)
          && ask.count == 2 && !strcmp(ask.label[0], "ship"),
          "refused parse leaves previous ask untouched");

    /* Ask/answer state machine. */
    alma_learn_t q;
    alma_learn_init_state(&q);
    CHECK(q.ask.count == 0 && q.ask_seq == 0 && q.answer == -1
          && q.answer_seq == 0, "ask state starts empty");
    alma_learn_ask_t ship_sheep;
    alma_learn_parse_ask("ship|sheep", &ship_sheep);
    alma_learn_ctx_t ask_ctx = { .sleeping = false, .mode = -1,
                                 .ask = &ship_sheep, .answer = -1 };
    alma_learn_ctx_t ask_asleep = { .sleeping = true, .mode = -1,
                                    .ask = &ship_sheep, .answer = -1 };
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ASK, &ask_asleep) == ALMA_LEARN_ACT_NONE
          && q.state == ALMA_LEARN_CLOSED && q.ask_seq == 0,
          "ask while asleep refused");
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ASK, &awake) == ALMA_LEARN_ACT_NONE
          && q.ask_seq == 0, "ask with no options refused");
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ASK, &ask_ctx) == ALMA_LEARN_ACT_SHOW_ASK
          && q.state == ALMA_LEARN_ASK && q.ask_seq == 1 && q.answer == -1,
          "ask opens the answer panel from closed (mid-call)");
    alma_learn_ctx_t ans_bad = { .sleeping = false, .mode = -1,
                                 .ask = NULL, .answer = 2 };
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ANSWER, &ans_bad) == ALMA_LEARN_ACT_NONE
          && q.answer == -1, "answer index out of range ignored");
    alma_learn_ctx_t ans1 = { .sleeping = false, .mode = -1,
                              .ask = NULL, .answer = 1 };
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ANSWER, &ans1) == ALMA_LEARN_ACT_SHOW_ASK
          && q.answer == 1 && q.answer_seq == 1,
          "tap records the answer and its sequence");
    alma_learn_ctx_t ans0 = { .sleeping = false, .mode = -1,
                              .ask = NULL, .answer = 0 };
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ANSWER, &ans0) == ALMA_LEARN_ACT_NONE
          && q.answer == 1, "second tap ignored (buttons locked)");
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_PICK, &pick) == ALMA_LEARN_ACT_NONE
          && q.state == ALMA_LEARN_ASK, "mode pick over ask panel ignored");
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_START, &awake) == ALMA_LEARN_ACT_NONE
          && q.state == ALMA_LEARN_ASK, "start over ask panel ignored");
    /* A new ask replaces the options and clears the answer. */
    alma_learn_ask_t traps;
    alma_learn_parse_ask("depend on|depend of|depend in", &traps);
    alma_learn_ctx_t ask2_ctx = { .sleeping = false, .mode = -1,
                                  .ask = &traps, .answer = -1 };
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ASK, &ask2_ctx) == ALMA_LEARN_ACT_SHOW_ASK
          && q.ask_seq == 2 && q.answer == -1 && q.answer_seq == 1
          && q.ask.count == 3,
          "new ask clears the old answer, sequence advances");
    /* X closes; the outcome record is retained for status polling. */
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_CLOSE, &awake)
              == (ALMA_LEARN_ACT_CLOSE | ALMA_LEARN_ACT_END_CALL)
          && q.state == ALMA_LEARN_CLOSED && q.ask_seq == 2 && q.ask.count == 3,
          "X closes ask panel, record retained");
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ANSWER, &ans0) == ALMA_LEARN_ACT_NONE,
          "answer tap after close ignored");
    /* Ask over the modes/phrase panels replaces them. */
    alma_learn_step(&q, ALMA_LEARN_EV_OPEN, &awake);
    CHECK(alma_learn_step(&q, ALMA_LEARN_EV_ASK, &ask_ctx) == ALMA_LEARN_ACT_SHOW_ASK
          && q.state == ALMA_LEARN_ASK && q.ask_seq == 3,
          "ask over modes panel replaces it");
    alma_learn_step(&q, ALMA_LEARN_EV_CLOSE, &awake);
    alma_learn_step(&q, ALMA_LEARN_EV_OPEN, &awake);
    alma_learn_step(&q, ALMA_LEARN_EV_PICK, &pick);
    CHECK(q.state == ALMA_LEARN_SAY
          && alma_learn_step(&q, ALMA_LEARN_EV_ASK, &ask_ctx) == ALMA_LEARN_ACT_SHOW_ASK
          && q.state == ALMA_LEARN_ASK,
          "ask over phrase panel replaces it");

    printf("%d checks, %d failures\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
