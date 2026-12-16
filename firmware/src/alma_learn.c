// Alma's Learn English. Pure logic at the top (host-tested), ESP-IDF
// panel/call glue below. See alma_learn.h for the design and limits.
#include "alma_learn.h"

#include <stdio.h>
#include <string.h>

static const char *const MODE_NAMES[ALMA_LEARN_MODE_COUNT] = {
    "Conversation", "Pronunciation", "Word traps", "Listening",
};
static const char *const MODE_HINTS[ALMA_LEARN_MODE_COUNT] = {
    "free talk, gentle fixes",
    "ship/sheep, think/this",
    "actually, depend on, tenses",
    "hear it, tap what you heard",
};
// The exact phrases. prompts/alma-english-learning.md keys on these
// words; change them in both places or not at all.
static const char *const MODE_PHRASES[ALMA_LEARN_MODE_COUNT] = {
    "Alma, let's practise English conversation",
    "Alma, let's practise pronunciation",
    "Alma, let's practise word traps",
    "Alma, let's practise listening",
};
static const char *const LEVEL_NAMES[ALMA_LEARN_LEVEL_MAX + 1] = {
    "Auto", "A1", "A2", "B1", "B2", "C1", "C2",
};

bool alma_learn_mode_valid(int mode)
{
    return mode >= 0 && mode < ALMA_LEARN_MODE_COUNT;
}

const char *alma_learn_mode_name(int mode)
{
    return alma_learn_mode_valid(mode) ? MODE_NAMES[mode] : MODE_NAMES[0];
}

const char *alma_learn_mode_hint(int mode)
{
    return alma_learn_mode_valid(mode) ? MODE_HINTS[mode] : MODE_HINTS[0];
}

const char *alma_learn_mode_phrase(int mode)
{
    return alma_learn_mode_valid(mode) ? MODE_PHRASES[mode] : MODE_PHRASES[0];
}

bool alma_learn_level_valid(int level)
{
    return level >= 0 && level <= ALMA_LEARN_LEVEL_MAX;
}

const char *alma_learn_level_name(int level)
{
    return alma_learn_level_valid(level) ? LEVEL_NAMES[level] : LEVEL_NAMES[0];
}

int alma_learn_level_next(int level)
{
    if (!alma_learn_level_valid(level)) return ALMA_LEARN_LEVEL_AUTO;
    return level >= ALMA_LEARN_LEVEL_MAX ? ALMA_LEARN_LEVEL_AUTO : level + 1;
}

void alma_learn_menu_value(int level, int sessions, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    if (sessions < 0) sessions = 0;
    bool have_level = alma_learn_level_valid(level) && level != ALMA_LEARN_LEVEL_AUTO;
    if (have_level && sessions > 0) {
        snprintf(buf, cap, "%s, %d session%s", alma_learn_level_name(level),
                 sessions, sessions == 1 ? "" : "s");
    } else if (have_level) {
        snprintf(buf, cap, "%s", alma_learn_level_name(level));
    } else if (sessions > 0) {
        snprintf(buf, cap, "%d session%s", sessions, sessions == 1 ? "" : "s");
    }
    // Auto with no sessions yet: "" — nothing to report, like the
    // Spinner row before the first spin.
}

int alma_learn_sessions_after_done(int sessions)
{
    if (sessions < 0) sessions = 0;
    if (sessions >= 100000) return 100000;   // settings validation cap
    return sessions + 1;
}

// One label character from the whitelist. Deliberately narrower
// than printable ASCII: no | (the delimiter), no = or : (command
// syntax), no quotes, brackets, slashes or other punctuation the
// tutor never needs in an answer option, and nothing at or above
// 0x80 (the panel font has no Latin-1 letters; see alma_learn.h).
static bool label_char_ok(char c)
{
    if (c >= 'a' && c <= 'z') return true;
    if (c >= 'A' && c <= 'Z') return true;
    if (c >= '0' && c <= '9') return true;
    return c == ' ' || c == '\'' || c == '-' || c == '.' || c == ','
        || c == '?' || c == '!';
}

static bool label_alnum(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
        || (c >= '0' && c <= '9');
}

// Validate one label of length len (not NUL-terminated). See the
// rules in alma_learn.h.
static bool label_valid(const char *p, size_t len)
{
    if (len == 0 || len > ALMA_LEARN_LABEL_MAX) return false;
    if (!label_alnum(p[0])) return false;
    char last = p[len - 1];
    if (!label_alnum(last) && last != '.' && last != '?' && last != '!') {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        if (!label_char_ok(p[i])) return false;
        if (p[i] == ' ' && p[i + 1] == ' ') return false;   // no double spaces
    }
    return true;
}

bool alma_learn_parse_ask(const char *args, alma_learn_ask_t *out)
{
    if (!args || !out) return false;
    // Parse into a scratch copy first: a refused line must leave
    // *out (and therefore the shown ask) exactly as it was.
    alma_learn_ask_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    const char *p = args;
    for (;;) {
        if (tmp.count >= ALMA_LEARN_ASK_MAX_OPTIONS) return false;
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (!label_valid(p, len)) return false;
        memcpy(tmp.label[tmp.count], p, len);
        tmp.label[tmp.count][len] = '\0';
        tmp.count++;
        if (!bar) break;
        p = bar + 1;
    }
    if (tmp.count < ALMA_LEARN_ASK_MIN_OPTIONS) return false;
    *out = tmp;
    return true;
}

bool alma_learn_parse_say(const char *args, char *out, size_t cap)
{
    if (!args || !out || cap == 0) return false;
    size_t len = strlen(args);
    if (len == 0 || len > ALMA_LEARN_SAY_MAX || len >= cap) return false;
    if (!label_alnum(args[0])) return false;
    for (size_t i = 0; i < len; i++) {
        if (!label_char_ok(args[i])) return false;
        if (args[i] == ' ' && args[i + 1] == ' ') return false;
    }
    if (args[len - 1] == ' ') return false;
    memcpy(out, args, len + 1);
    return true;
}

void alma_learn_init_state(alma_learn_t *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->state = ALMA_LEARN_CLOSED;
    s->mode = -1;
    s->answer = -1;
}

alma_learn_actions_t alma_learn_step(alma_learn_t *s, alma_learn_event_t ev,
                                     const alma_learn_ctx_t *ctx)
{
    if (!s || !ctx) return ALMA_LEARN_ACT_NONE;
    switch (ev) {
    case ALMA_LEARN_EV_OPEN:
        if (ctx->sleeping) return ALMA_LEARN_ACT_NONE;   // she is asleep: no lessons
        if (s->state == ALMA_LEARN_CLOSED) {
            s->state = ALMA_LEARN_MODES;
            s->mode = -1;
        } else {
            s->state = ALMA_LEARN_MODES;   // reopening goes back to the list
            s->mode = -1;
        }
        return ALMA_LEARN_ACT_SHOW_MODES;
    case ALMA_LEARN_EV_PICK:
        if (s->state != ALMA_LEARN_MODES) return ALMA_LEARN_ACT_NONE;
        if (!alma_learn_mode_valid(ctx->mode)) return ALMA_LEARN_ACT_NONE;
        s->mode = ctx->mode;
        s->state = ALMA_LEARN_SAY;
        return ALMA_LEARN_ACT_SHOW_SAY;
    case ALMA_LEARN_EV_BACK:
        if (s->state != ALMA_LEARN_SAY) return ALMA_LEARN_ACT_NONE;
        s->state = ALMA_LEARN_MODES;
        s->mode = -1;
        return ALMA_LEARN_ACT_SHOW_MODES;
    case ALMA_LEARN_EV_START:
        // Only from the phrase panel, and only ever from a physical
        // tap on it (the console has no start line at all).
        if (s->state != ALMA_LEARN_SAY) return ALMA_LEARN_ACT_NONE;
        // Stay in Learn English for the whole session (Ana, 16 Dec
        // 2026): the full-screen conversation panel replaces the
        // face + care row until the session is closed.
        s->state = ALMA_LEARN_SESSION;
        return ALMA_LEARN_ACT_SHOW_SESSION | ALMA_LEARN_ACT_START_CALL;
    case ALMA_LEARN_EV_CLOSE:
        if (s->state == ALMA_LEARN_CLOSED) return ALMA_LEARN_ACT_NONE;
        bool was_session = s->state == ALMA_LEARN_SESSION
            || s->state == ALMA_LEARN_ASK;
        s->state = ALMA_LEARN_CLOSED;
        s->mode = -1;
        if (was_session) return ALMA_LEARN_ACT_CLOSE | ALMA_LEARN_ACT_END_CALL;
        // The ask/answer record is retained: the tutor may still be
        // polling for the outcome of the last question.
        return ALMA_LEARN_ACT_CLOSE;
    case ALMA_LEARN_EV_ASK:
        // The tutor's question. Mid-call the panel is closed (Start
        // call closed it), so the ask opens the answer panel itself;
        // from modes/phrase/a previous ask it replaces what is shown.
        // Never while asleep: no lessons, no buttons, she is resting.
        if (ctx->sleeping) return ALMA_LEARN_ACT_NONE;
        if (!ctx->ask || ctx->ask->count < ALMA_LEARN_ASK_MIN_OPTIONS
            || ctx->ask->count > ALMA_LEARN_ASK_MAX_OPTIONS) {
            return ALMA_LEARN_ACT_NONE;   // parser already refused these
        }
        s->ask = *ctx->ask;
        s->ask_seq = (s->ask_seq == UINT32_MAX) ? 1 : s->ask_seq + 1;
        s->answer = -1;   // a new question clears the old answer
        s->state = ALMA_LEARN_ASK;
        return ALMA_LEARN_ACT_SHOW_ASK;
    case ALMA_LEARN_EV_ANSWER:
        // First tap wins and locks the buttons until the next ask.
        if (s->state != ALMA_LEARN_ASK) return ALMA_LEARN_ACT_NONE;
        if (s->answer >= 0) return ALMA_LEARN_ACT_NONE;
        if (ctx->answer < 0 || ctx->answer >= s->ask.count) {
            return ALMA_LEARN_ACT_NONE;
        }
        s->answer = ctx->answer;
        s->answer_seq = s->ask_seq;
        return ALMA_LEARN_ACT_SHOW_ASK;   // rebuild highlighted + locked
    }
    return ALMA_LEARN_ACT_NONE;
}

const char *alma_learn_state_name(alma_learn_state_t s)
{
    switch (s) {
    case ALMA_LEARN_MODES: return "modes";
    case ALMA_LEARN_SAY: return "say";
    case ALMA_LEARN_ASK: return "ask";
    case ALMA_LEARN_SESSION: return "session";
    default: return "closed";
    }
}

#ifndef ALMA_LEARN_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue: LVGL panel, live-call start, settings, reward, console.
 * ------------------------------------------------------------------------- */
#include "alma_intentions.h"
#include "alma_pet.h"
#include "alma_pomodoro.h"
#include "alma_settings.h"
#include "alma_spinner.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "lvgl.h"
#include "muse_state.h"
#include "sdkconfig.h"
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
#include "muse_call.h"
#include "muse_ui.h"
#endif
#include <stdlib.h>

static const char *TAG = "alma.learn";

// Panel geometry (Ana, 16 Dec 2026): Learn English owns the whole
// screen. The panel is full-size and fully opaque, covering Alma's
// face and the Feed / need bars / Sleep row, with large type
// throughout — the conversation is the only thing on screen.
#define PANEL_W 368
#define PANEL_H 448

static alma_learn_t s_learn;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static lv_obj_t *s_face;
static lv_obj_t *s_panel;

// LVGL is not thread-safe: panel work is queued with lv_async_call
// (the spinner/Pomodoro mechanism), and the pure state is guarded by
// s_lock wherever it is touched. The panel is rebuilt from the live
// state on every transition, so the object tree always matches it.

static bool call_supported(void)
{
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
    return muse_call_supported();
#else
    return false;
#endif
}

// Start the live call exactly as the SDK's Live call row does. The
// firmware cannot prime the cloud prompt or pass the picked mode
// (mg_ble_live_call carries a boolean), which is why the panel shows
// the phrase to say first. Physical tap only: nothing remote calls
// this. A call already up is joined, not restarted.
static void start_call(void)
{
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
    if (!muse_call_active()) {
        muse_call_start_from("touch: Learn English");
    }
    ESP_LOGI(TAG, "live call started from the Learn English panel");
#else
    ESP_LOGW(TAG, "live call not compiled in; phrase + push-to-talk only");
#endif
}

static void end_call(void)
{
#if CONFIG_MUSE_GADGET_BLE_LIVE_CALL
    if (muse_call_active()) muse_call_end_from("touch: Learn English close");
#endif
}

static void apply_actions(alma_learn_actions_t act);   // below

static alma_learn_actions_t step(alma_learn_event_t ev, int mode)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_learn_ctx_t ctx = { .sleeping = v.sleeping, .mode = mode,
                             .ask = NULL, .answer = -1 };
    taskENTER_CRITICAL(&s_lock);
    alma_learn_actions_t act = alma_learn_step(&s_learn, ev, &ctx);
    taskEXIT_CRITICAL(&s_lock);
    return act;
}

// The tutor's ask: same state machine, carrying the parsed options.
static alma_learn_actions_t step_ask(const alma_learn_ask_t *ask)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_learn_ctx_t ctx = { .sleeping = v.sleeping, .mode = -1,
                             .ask = ask, .answer = -1 };
    taskENTER_CRITICAL(&s_lock);
    alma_learn_actions_t act = alma_learn_step(&s_learn, ALMA_LEARN_EV_ASK, &ctx);
    taskEXIT_CRITICAL(&s_lock);
    return act;
}

static void on_close(lv_event_t *e)
{
    (void)e;
    apply_actions(step(ALMA_LEARN_EV_CLOSE, -1));
}

static void on_pick(lv_event_t *e)
{
    int mode = (int)(intptr_t)lv_event_get_user_data(e);
    apply_actions(step(ALMA_LEARN_EV_PICK, mode));
}

static void on_back(lv_event_t *e)
{
    (void)e;
    apply_actions(step(ALMA_LEARN_EV_BACK, -1));
}

static void on_start(lv_event_t *e)
{
    (void)e;
    apply_actions(step(ALMA_LEARN_EV_START, -1));
}

static void on_answer(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_learn_ctx_t ctx = { .sleeping = v.sleeping, .mode = -1,
                             .ask = NULL, .answer = index };
    taskENTER_CRITICAL(&s_lock);
    alma_learn_actions_t act = alma_learn_step(&s_learn, ALMA_LEARN_EV_ANSWER, &ctx);
    uint32_t seq = s_learn.ask_seq;
    taskEXIT_CRITICAL(&s_lock);
    if (act != ALMA_LEARN_ACT_NONE) {
        ESP_LOGI(TAG, "answer %d tapped for ask #%u", index, (unsigned)seq);
    }
    apply_actions(act);
}

// The level button cycles Auto -> A1 -> ... -> C2 -> Auto and
// persists at once (settings v7), like an outfit pick. The portal
// select edits the same value, so the two always agree.
static void on_level(lv_event_t *e)
{
    (void)e;
    alma_settings_t s = alma_settings_get();
    s.learn_level = alma_learn_level_next(s.learn_level);
    char err[64];
    if (alma_settings_set(&s, err, sizeof(err))) {
        ESP_LOGI(TAG, "level set to %s", alma_learn_level_name(s.learn_level));
    } else {
        ESP_LOGW(TAG, "level not saved: %s", err);
    }
    apply_actions(ALMA_LEARN_ACT_SHOW_MODES);   // refresh the button label
}

static lv_obj_t *panel_label(lv_obj_t *parent, const char *text,
                             const lv_font_t *font, uint32_t color, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static lv_obj_t *panel_button(lv_obj_t *parent, const char *text, int y, int h,
                              lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 320, h);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    return b;
}

// Runs on the LVGL task: (re)build the panel for the current state.
static void build_async_cb(void *arg)
{
    (void)arg;
    taskENTER_CRITICAL(&s_lock);
    alma_learn_state_t state = s_learn.state;
    int mode = s_learn.mode;
    alma_learn_ask_t ask = s_learn.ask;
    int answer = s_learn.answer;
    char say[ALMA_LEARN_SAY_MAX + 1];
    memcpy(say, s_learn.say, sizeof(say));
    taskEXIT_CRITICAL(&s_lock);
    if (s_panel) {
        lv_obj_del(s_panel);
        s_panel = NULL;
    }
    if (!s_face || state == ALMA_LEARN_CLOSED) return;
    s_panel = lv_obj_create(s_face);
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, PANEL_W, PANEL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_move_foreground(s_panel);   /* cover face + care row */
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0x10182A), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_panel, 0, 0);
    // X to close, top-right of the panel (as the spinner's X).
    lv_obj_t *x = lv_button_create(s_panel);
    lv_obj_set_size(x, 44, 44);
    lv_obj_align(x, LV_ALIGN_TOP_RIGHT, -4, 4);
    lv_obj_set_style_bg_color(x, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(x, 12, 0);
    lv_obj_t *xl = lv_label_create(x);
    lv_label_set_text(xl, "X");
    lv_obj_set_style_text_font(xl, &lv_font_montserrat_14, 0);
    lv_obj_center(xl);
    lv_obj_add_event_cb(x, on_close, LV_EVENT_CLICKED, NULL);

    if (state == ALMA_LEARN_MODES) {
        panel_label(s_panel, "Learn English", &lv_font_montserrat_28, 0xD8E4FF, 18);
        for (int i = 0; i < ALMA_LEARN_MODE_COUNT; i++) {
            char text[64];
            snprintf(text, sizeof(text), "%s\n%s", alma_learn_mode_name(i),
                     alma_learn_mode_hint(i));
            panel_button(s_panel, text, 72 + i * 72, 64, on_pick,
                         (void *)(intptr_t)i);
        }
        alma_settings_t s = alma_settings_get();
        char level_text[48];
        snprintf(level_text, sizeof(level_text), "Level: %s (tap to change)",
                 alma_learn_level_name(s.learn_level));
        panel_button(s_panel, level_text, 72 + ALMA_LEARN_MODE_COUNT * 72, 56,
                     on_level, NULL);
    } else if (state == ALMA_LEARN_SAY) {
        panel_label(s_panel, alma_learn_mode_name(mode),
                    &lv_font_montserrat_28, 0xD8E4FF, 24);
        panel_label(s_panel, call_supported() ? "Say this first when she answers:"
                                              : "Hold the talk button and say:",
                    &lv_font_montserrat_20, 0xA8B4D0, 84);
        lv_obj_t *phrase = panel_label(s_panel, alma_learn_mode_phrase(mode),
                                       &lv_font_montserrat_28, 0xFFFFFF, 140);
        lv_obj_set_width(phrase, 320);
        lv_label_set_long_mode(phrase, LV_LABEL_LONG_WRAP);
        panel_label(s_panel, "then just talk - Alma leads",
                    &lv_font_montserrat_20, 0xA8B4D0, 272);
        panel_button(s_panel, call_supported() ? "Start call" : "Got it",
                     316, 64, on_start, NULL);
        panel_button(s_panel, "Back", 392, 48, on_back, NULL);
    } else if (state == ALMA_LEARN_SESSION) {
        // The conversation itself: mode and phrase in large type,
        // nothing else. Alma's face and the care row stay covered
        // until X ends the session (and the call).
        panel_label(s_panel, mode >= 0 ? alma_learn_mode_name(mode)
                                       : "Learn English",
                    &lv_font_montserrat_28, 0xD8E4FF, 36);
        // The lesson text itself, large: what the tutor last sent
        // with alma_learn=say:, or the phrase to say first.
        lv_obj_t *phrase = panel_label(s_panel,
                                       say[0] ? say
                                              : alma_learn_mode_phrase(mode),
                                       &lv_font_montserrat_28, 0xFFFFFF, 110);
        lv_obj_set_width(phrase, 320);
        lv_label_set_long_mode(phrase, LV_LABEL_LONG_WRAP);
        panel_label(s_panel, say[0] ? "Read it, then say it"
                                    : "Say this first, then just talk",
                    &lv_font_montserrat_20, 0xA8B4D0, 292);
        panel_button(s_panel, "End session", 348, 64, on_close, NULL);
    } else if (state == ALMA_LEARN_ASK) {
        // Tap-the-answer: the tutor's options as big buttons. After
        // a tap the picked button is highlighted, the rest dimmed,
        // and all of them lock (the state machine ignores further
        // taps; removing CLICKABLE makes the lock visible too).
        panel_label(s_panel, answer >= 0 ? "Got it" : "Tap your answer",
                    &lv_font_montserrat_28, 0xD8E4FF, 20);
        for (int i = 0; i < ask.count; i++) {
            lv_obj_t *b = panel_button(s_panel, ask.label[i],
                                       84 + i * 88, 80, on_answer,
                                       (void *)(intptr_t)i);
            if (answer >= 0) {
                lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
                if (i == answer) {
                    lv_obj_set_style_bg_color(b, lv_color_hex(0x2E7D4F), 0);
                } else {
                    lv_obj_set_style_bg_color(b, lv_color_hex(0x1A2236), 0);
                    lv_obj_t *l = lv_obj_get_child(b, 0);
                    if (l) {
                        lv_obj_set_style_text_color(l, lv_color_hex(0x6B7690), 0);
                    }
                }
            }
        }
    }
    ESP_LOGI(TAG, "panel: %s", alma_learn_state_name(state));
}

static void apply_actions(alma_learn_actions_t act)
{
    if (act & (ALMA_LEARN_ACT_SHOW_MODES | ALMA_LEARN_ACT_SHOW_SAY
               | ALMA_LEARN_ACT_SHOW_ASK | ALMA_LEARN_ACT_SHOW_SESSION
               | ALMA_LEARN_ACT_CLOSE)) {
        lv_async_call(build_async_cb, NULL);   // panel work on the LVGL task
    }
    if (act & ALMA_LEARN_ACT_START_CALL) {
        start_call();
    }
    if (act & ALMA_LEARN_ACT_END_CALL) {
        end_call();
    }
}

bool alma_learn_open_ui(void)
{
    if (!s_face) return false;
    // One panel owns the face at a time (the spinner/Pomodoro rule).
    if (alma_pomodoro_is_open() || alma_spinner_is_open()
        || alma_intentions_is_open()) {
        return false;
    }
    alma_learn_actions_t act = step(ALMA_LEARN_EV_OPEN, -1);
    if (act == ALMA_LEARN_ACT_NONE) return false;   // asleep
    apply_actions(act);
    return true;
}

void alma_learn_close_ui(void)
{
    apply_actions(step(ALMA_LEARN_EV_CLOSE, -1));
}

bool alma_learn_is_open(void)
{
    taskENTER_CRITICAL(&s_lock);
    bool open = s_learn.state != ALMA_LEARN_CLOSED;
    taskEXIT_CRITICAL(&s_lock);
    return open;
}

void alma_learn_menu_value_now(char *buf, size_t cap)
{
    alma_settings_t s = alma_settings_get();
    alma_learn_menu_value(s.learn_level, s.learn_sessions, buf, cap);
}

alma_learn_state_t alma_learn_state(void)
{
    taskENTER_CRITICAL(&s_lock);
    alma_learn_state_t state = s_learn.state;
    taskEXIT_CRITICAL(&s_lock);
    return state;
}

int alma_learn_mode(void)
{
    taskENTER_CRITICAL(&s_lock);
    int mode = s_learn.mode;
    taskEXIT_CRITICAL(&s_lock);
    return mode;
}

int alma_learn_level(void)
{
    return alma_settings_get().learn_level;
}

int alma_learn_sessions(void)
{
    return alma_settings_get().learn_sessions;
}

uint32_t alma_learn_ask_seq(void)
{
    taskENTER_CRITICAL(&s_lock);
    uint32_t seq = s_learn.ask_seq;
    taskEXIT_CRITICAL(&s_lock);
    return seq;
}

int alma_learn_answer(void)
{
    taskENTER_CRITICAL(&s_lock);
    int answer = s_learn.answer;
    taskEXIT_CRITICAL(&s_lock);
    return answer;
}

uint32_t alma_learn_answer_seq(void)
{
    taskENTER_CRITICAL(&s_lock);
    uint32_t seq = s_learn.answer_seq;
    taskEXIT_CRITICAL(&s_lock);
    return seq;
}

int alma_learn_ask_count(void)
{
    taskENTER_CRITICAL(&s_lock);
    int count = s_learn.ask.count;
    taskEXIT_CRITICAL(&s_lock);
    return count;
}

void alma_learn_ask_options(char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    taskENTER_CRITICAL(&s_lock);
    alma_learn_ask_t ask = s_learn.ask;
    taskEXIT_CRITICAL(&s_lock);
    size_t used = 0;
    for (int i = 0; i < ask.count; i++) {
        int n = snprintf(buf + used, cap - used, "%s%s",
                         i ? "|" : "", ask.label[i]);
        if (n < 0 || (size_t)n >= cap - used) break;   // truncated, still terminated
        used += (size_t)n;
    }
}

void alma_learn_answer_label(char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    taskENTER_CRITICAL(&s_lock);
    if (s_learn.answer >= 0 && s_learn.answer < s_learn.ask.count) {
        snprintf(buf, cap, "%s", s_learn.ask.label[s_learn.answer]);
    }
    taskEXIT_CRITICAL(&s_lock);
}

void alma_learn_ask_label(int index, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = '\0';
    taskENTER_CRITICAL(&s_lock);
    if (index >= 0 && index < s_learn.ask.count) {
        snprintf(buf, cap, "%s", s_learn.ask.label[index]);
    }
    taskEXIT_CRITICAL(&s_lock);
}

void alma_learn_set_face(void *face)
{
    s_face = (lv_obj_t *)face;
}

void alma_learn_init(void)
{
    alma_learn_init_state(&s_learn);
    alma_settings_t s = alma_settings_get();
    ESP_LOGI(TAG, "ready: level %s, %d session(s) done",
             alma_learn_level_name(s.learn_level), s.learn_sessions);
}

// A finished session (Muse sends alma_learn=done at the end of one):
// count it, persist, and give Alma the usual small reward. Mood is
// derived from the needs as always, never set directly.
static void session_done(void)
{
    alma_settings_t s = alma_settings_get();
    s.learn_sessions = alma_learn_sessions_after_done(s.learn_sessions);
    char err[64];
    if (!alma_settings_set(&s, err, sizeof(err))) {
        ESP_LOGW(TAG, "session count not saved: %s", err);
        return;
    }
    alma_pet_play_reward(ALMA_LEARN_REWARD_HAPPY, ALMA_LEARN_REWARD_ENERGY);
    muse_state_make_happy();   // the happy bounce, as a finished focus session
    ESP_LOGI(TAG, "session done: %d total", s.learn_sessions);
}

bool alma_learn_console(const char *line)
{
    static const char P[] = "alma_learn";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=open")) {
        alma_learn_open_ui();
    } else if (!strcmp(a, "=close")) {
        alma_learn_close_ui();
    } else if (!strcmp(a, "=done")) {
        session_done();
    } else if (!strncmp(a, "=level:", 7) && a[7] >= '0' && a[7] <= '6'
               && a[8] == '\0') {
        alma_settings_t s = alma_settings_get();
        s.learn_level = a[7] - '0';
        char err[64];
        if (!alma_settings_set(&s, err, sizeof(err))) {
            ESP_LOGW(TAG, "level not saved: %s", err);
        }
        if (alma_learn_is_open()) apply_actions(ALMA_LEARN_ACT_SHOW_MODES);
    } else if (!strncmp(a, "=say:", 5)) {
        // On-screen lesson text. Validated again here (USB console
        // bypasses the remote allow-list). Opens the full-screen
        // session panel if needed, so a voice-started lesson also
        // covers the face and care row.
        char text[ALMA_LEARN_SAY_MAX + 1];
        if (!alma_learn_parse_say(a + 5, text, sizeof(text))) return false;
        alma_pet_view_t v;
        alma_pet_get(&v);
        if (v.sleeping || !s_face || alma_pomodoro_is_open()
            || alma_spinner_is_open() || alma_intentions_is_open()) {
            printf("@alma_learn say refused\n");
            fflush(stdout);
            return false;
        }
        taskENTER_CRITICAL(&s_lock);
        memcpy(s_learn.say, text, strlen(text) + 1);
        if (s_learn.state == ALMA_LEARN_CLOSED
            || s_learn.state == ALMA_LEARN_MODES
            || s_learn.state == ALMA_LEARN_SAY) {
            s_learn.state = ALMA_LEARN_SESSION;
        }
        taskEXIT_CRITICAL(&s_lock);
        apply_actions(ALMA_LEARN_ACT_SHOW_SESSION);
    } else if (!strncmp(a, "=ask:", 5)) {
        // Tap-the-answer. The labels were already validated by the
        // remote allow-list (alma_diag_parse); validate again here
        // because the USB console reaches this handler directly.
        // Invalid labels: not a line we accept, refused whole.
        alma_learn_ask_t ask;
        if (!alma_learn_parse_ask(a + 5, &ask)) return false;
        // One panel owns the face: never stomp the Pomodoro, the
        // spinner or morning intentions with answer buttons. (The
        // learn panel itself may be open or closed — mid-call it is
        // closed and the ask opens it.)
        if (!s_face || alma_pomodoro_is_open() || alma_spinner_is_open()
            || alma_intentions_is_open()) {
            printf("@alma_learn ask refused: another panel owns the face\n");
            fflush(stdout);
            return false;
        }
        alma_learn_actions_t act = step_ask(&ask);
        if (act == ALMA_LEARN_ACT_NONE) {   // asleep: no lessons
            printf("@alma_learn ask refused: asleep\n");
            fflush(stdout);
            return false;
        }
        apply_actions(act);
        ESP_LOGI(TAG, "ask #%u shown (%d options)",
                 (unsigned)alma_learn_ask_seq(), ask.count);
    } else if (strcmp(a, "?") != 0) {
        return false;
    }
    // Note: no =start line exists, on purpose. A call (and the
    // microphone) is only ever started by a tap on the panel.
    char options[ALMA_LEARN_ASK_MAX_OPTIONS * (ALMA_LEARN_LABEL_MAX + 1)];
    alma_learn_ask_options(options, sizeof(options));
    char picked[ALMA_LEARN_LABEL_MAX + 1];
    alma_learn_answer_label(picked, sizeof(picked));
    printf("@alma_learn state=%s mode=%s level=%s sessions=%d "
           "ask_seq=%u options=%s answer=%d answer_seq=%u picked=%s\n",
           alma_learn_state_name(alma_learn_state()),
           alma_learn_mode() >= 0 ? alma_learn_mode_name(alma_learn_mode()) : "none",
           alma_learn_level_name(alma_learn_level()), alma_learn_sessions(),
           (unsigned)alma_learn_ask_seq(), options[0] ? options : "-",
           alma_learn_answer(), (unsigned)alma_learn_answer_seq(),
           picked[0] ? picked : "-");
    fflush(stdout);
    return true;
}
#endif /* ALMA_LEARN_HOST_TEST */
