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
    "hear it, say what you heard",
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

void alma_learn_init_state(alma_learn_t *s)
{
    if (!s) return;
    s->state = ALMA_LEARN_CLOSED;
    s->mode = -1;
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
        s->state = ALMA_LEARN_CLOSED;
        s->mode = -1;
        return ALMA_LEARN_ACT_CLOSE | ALMA_LEARN_ACT_START_CALL;
    case ALMA_LEARN_EV_CLOSE:
        if (s->state == ALMA_LEARN_CLOSED) return ALMA_LEARN_ACT_NONE;
        s->state = ALMA_LEARN_CLOSED;
        s->mode = -1;
        return ALMA_LEARN_ACT_CLOSE;
    }
    return ALMA_LEARN_ACT_NONE;
}

const char *alma_learn_state_name(alma_learn_state_t s)
{
    switch (s) {
    case ALMA_LEARN_MODES: return "modes";
    case ALMA_LEARN_SAY: return "say";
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

// Panel geometry, as the Pomodoro's: a centred card that leaves the
// top strip (status/mic) and the bottom care row (Feed / need bars /
// Sleep) uncovered. Unlike the timer it is opaque enough to read:
// mode buttons need a background to tap against.
#define PANEL_W 320
#define PANEL_H 340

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
    muse_ui_show_face();   // the calling screen / face shows the call
    ESP_LOGI(TAG, "live call started from the Learn English panel");
#else
    ESP_LOGW(TAG, "live call not compiled in; phrase + push-to-talk only");
#endif
}

static void apply_actions(alma_learn_actions_t act);   // below

static alma_learn_actions_t step(alma_learn_event_t ev, int mode)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    alma_learn_ctx_t ctx = { .sleeping = v.sleeping, .mode = mode };
    taskENTER_CRITICAL(&s_lock);
    alma_learn_actions_t act = alma_learn_step(&s_learn, ev, &ctx);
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
    lv_obj_set_size(b, 280, h);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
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
    taskEXIT_CRITICAL(&s_lock);
    if (s_panel) {
        lv_obj_del(s_panel);
        s_panel = NULL;
    }
    if (!s_face || state == ALMA_LEARN_CLOSED) return;
    s_panel = lv_obj_create(s_face);
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, PANEL_W, PANEL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, -10);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0x10182A), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_90, 0);
    lv_obj_set_style_radius(s_panel, 16, 0);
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
        panel_label(s_panel, "Learn English", &lv_font_montserrat_20, 0xD8E4FF, 10);
        for (int i = 0; i < ALMA_LEARN_MODE_COUNT; i++) {
            char text[64];
            snprintf(text, sizeof(text), "%s\n%s", alma_learn_mode_name(i),
                     alma_learn_mode_hint(i));
            panel_button(s_panel, text, 46 + i * 52, 46, on_pick,
                         (void *)(intptr_t)i);
        }
        alma_settings_t s = alma_settings_get();
        char level_text[48];
        snprintf(level_text, sizeof(level_text), "Level: %s (tap to change)",
                 alma_learn_level_name(s.learn_level));
        panel_button(s_panel, level_text, 46 + ALMA_LEARN_MODE_COUNT * 52, 40,
                     on_level, NULL);
    } else {   // ALMA_LEARN_SAY
        panel_label(s_panel, alma_learn_mode_name(mode),
                    &lv_font_montserrat_20, 0xD8E4FF, 10);
        panel_label(s_panel, call_supported() ? "Say this first when she answers:"
                                              : "Hold the talk button and say:",
                    &lv_font_montserrat_14, 0xA8B4D0, 52);
        lv_obj_t *phrase = panel_label(s_panel, alma_learn_mode_phrase(mode),
                                       &lv_font_montserrat_20, 0xFFFFFF, 92);
        lv_obj_set_width(phrase, 280);
        lv_label_set_long_mode(phrase, LV_LABEL_LONG_WRAP);
        panel_label(s_panel, "then just talk - Alma leads, 5-10 minutes",
                    &lv_font_montserrat_14, 0xA8B4D0, 196);
        panel_button(s_panel, call_supported() ? "Start call" : "Got it",
                     232, 48, on_start, NULL);
        panel_button(s_panel, "Back", 288, 40, on_back, NULL);
    }
    ESP_LOGI(TAG, "panel: %s", alma_learn_state_name(state));
}

static void apply_actions(alma_learn_actions_t act)
{
    if (act & (ALMA_LEARN_ACT_SHOW_MODES | ALMA_LEARN_ACT_SHOW_SAY
               | ALMA_LEARN_ACT_CLOSE)) {
        lv_async_call(build_async_cb, NULL);   // panel work on the LVGL task
    }
    if (act & ALMA_LEARN_ACT_START_CALL) {
        start_call();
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
    } else if (strcmp(a, "?") != 0) {
        return false;
    }
    // Note: no =start line exists, on purpose. A call (and the
    // microphone) is only ever started by a tap on the panel.
    printf("@alma_learn state=%s mode=%s level=%s sessions=%d\n",
           alma_learn_state_name(alma_learn_state()),
           alma_learn_mode() >= 0 ? alma_learn_mode_name(alma_learn_mode()) : "none",
           alma_learn_level_name(alma_learn_level()), alma_learn_sessions());
    fflush(stdout);
    return true;
}
#endif /* ALMA_LEARN_HOST_TEST */
