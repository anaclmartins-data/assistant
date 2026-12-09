// Alma morning intentions. Pure state machine + breathing + lines at
// the top (host-tested), ESP-IDF glue below.
#include "alma_intentions.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Pure state machine.
 * ------------------------------------------------------------------------- */

void alma_intentions_init_state(alma_intentions_t *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->state = ALMA_INTENT_IDLE;
}

alma_intentions_actions_t alma_intentions_step(alma_intentions_t *s,
                                              alma_intentions_event_t ev,
                                              const alma_intentions_ctx_t *ctx)
{
    if (!s || !ctx) return ALMA_INTENT_ACT_NONE;
    switch (ev) {
    case ALMA_INTENT_EV_OPEN:
        if (s->state != ALMA_INTENT_IDLE) return ALMA_INTENT_ACT_NONE;
        if (!ctx->intentions_on) return ALMA_INTENT_ACT_NONE;
        if (ctx->sleeping) return ALMA_INTENT_ACT_NONE;
        if (ctx->prompted_today) return ALMA_INTENT_ACT_NONE;
        // The morning prompt is a gentle-wake-window thing: outside the
        // window (or with no clock) it only opens when asked directly —
        // the glue passes gentle=true for a direct open (portal/console)
        // and the real window for the automatic wake prompt.
        if (!ctx->gentle) return ALMA_INTENT_ACT_NONE;
        s->state = ALMA_INTENT_PROMPTING;
        s->ticks = 0;
        memset(s->tick, 0, sizeof(s->tick));
        alma_intentions_actions_t a = ALMA_INTENT_ACT_SHOW_PROMPT;
        if (ctx->journal_on) a |= ALMA_INTENT_ACT_SHOW_JOURNAL;
        return a;
    case ALMA_INTENT_EV_VOICE:
        if (s->state != ALMA_INTENT_PROMPTING) return ALMA_INTENT_ACT_NONE;
        s->state = ALMA_INTENT_LISTENING;
        return ALMA_INTENT_ACT_LISTENING;
    case ALMA_INTENT_EV_TICK: {
        if (s->state != ALMA_INTENT_PROMPTING && s->state != ALMA_INTENT_LISTENING)
            return ALMA_INTENT_ACT_NONE;
        int slot = ctx->tick_slot;
        if (slot < 1 || slot > ALMA_INTENT_MAX_SLOTS) return ALMA_INTENT_ACT_NONE;
        if (s->tick[slot - 1]) return ALMA_INTENT_ACT_NONE;   // already ticked
        s->tick[slot - 1] = true;
        s->ticks++;
        if (s->state == ALMA_INTENT_PROMPTING) s->state = ALMA_INTENT_LISTENING;
        if (s->ticks >= ALMA_INTENT_MAX_SLOTS) {
            s->state = ALMA_INTENT_DONE;
            return ALMA_INTENT_ACT_TICK_SLOT | ALMA_INTENT_ACT_SHOW_DONE;
        }
        return ALMA_INTENT_ACT_TICK_SLOT;
    }
    case ALMA_INTENT_EV_DONE:
        if (s->state != ALMA_INTENT_PROMPTING && s->state != ALMA_INTENT_LISTENING)
            return ALMA_INTENT_ACT_NONE;
        s->state = ALMA_INTENT_DONE;
        return ALMA_INTENT_ACT_SHOW_DONE;
    case ALMA_INTENT_EV_BREATHE:
        if (s->state != ALMA_INTENT_PROMPTING && s->state != ALMA_INTENT_LISTENING
            && s->state != ALMA_INTENT_IDLE)
            return ALMA_INTENT_ACT_NONE;
        if (!ctx->breathing_on) return ALMA_INTENT_ACT_NONE;
        if (ctx->sleeping) return ALMA_INTENT_ACT_NONE;
        s->from_prompt = (s->state == ALMA_INTENT_PROMPTING || s->state == ALMA_INTENT_LISTENING);
        s->state = ALMA_INTENT_BREATHING;
        return ALMA_INTENT_ACT_START_BREATH;
    case ALMA_INTENT_EV_BREATH_DONE:
        if (s->state != ALMA_INTENT_BREATHING) return ALMA_INTENT_ACT_NONE;
        // Back to the prompt when breathing started from it (the
        // morning is still going); close quietly when breathing was
        // opened on its own.
        if (s->from_prompt) {
            s->state = ALMA_INTENT_PROMPTING;
            return ALMA_INTENT_ACT_STOP_BREATH | ALMA_INTENT_ACT_SHOW_PROMPT;
        }
        s->state = ALMA_INTENT_IDLE;
        return ALMA_INTENT_ACT_STOP_BREATH | ALMA_INTENT_ACT_CLOSE;
    case ALMA_INTENT_EV_CLOSE:
    case ALMA_INTENT_EV_TIMEOUT:
    case ALMA_INTENT_EV_SLEEP:
        if (s->state == ALMA_INTENT_IDLE) return ALMA_INTENT_ACT_NONE;
        // Closing is always quiet: a missed morning is never mentioned,
        // never scored, never carried into tomorrow. No streaks, no guilt.
        s->state = ALMA_INTENT_IDLE;
        return ALMA_INTENT_ACT_STOP_BREATH | ALMA_INTENT_ACT_CLOSE;
    }
    return ALMA_INTENT_ACT_NONE;
}

const char *alma_intentions_state_name(alma_intentions_state_t s)
{
    switch (s) {
    case ALMA_INTENT_IDLE: return "idle";
    case ALMA_INTENT_PROMPTING: return "prompting";
    case ALMA_INTENT_LISTENING: return "listening";
    case ALMA_INTENT_BREATHING: return "breathing";
    case ALMA_INTENT_DONE: return "done";
    }
    return "?";
}

/* ---------------------------------------------------------------------------
 * Lines. Rotation is by day, so the words vary without any stored state.
 * ------------------------------------------------------------------------- */

static const char *const PROMPT_LINES[] = {
    "Top 3 today? Tell me — I'll put them on your calendar.",
    "Morning! What are your 3 intentions today?",
    "What matters most today? Just three.",
};
#define PROMPT_COUNT (sizeof(PROMPT_LINES) / sizeof(PROMPT_LINES[0]))

void alma_intentions_prompt_line(int day_index, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (day_index < 0) day_index = 0;
    snprintf(buf, cap, "%s", PROMPT_LINES[(unsigned)day_index % PROMPT_COUNT]);
}

static const char *const JOURNAL_LINES[] = {
    "What's one thing you're carrying into today?",
    "What would make today feel good?",
    "What's one small thing you could let go of today?",
};
#define JOURNAL_COUNT (sizeof(JOURNAL_LINES) / sizeof(JOURNAL_LINES[0]))

void alma_intentions_journal_line(int day_index, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (day_index < 0) day_index = 0;
    snprintf(buf, cap, "%s", JOURNAL_LINES[(unsigned)day_index % JOURNAL_COUNT]);
}

const char alma_intentions_done_line[] = "Done — it's on your calendar. Let's do today.";

/* ---------------------------------------------------------------------------
 * Breathing: 4 s in, 4 s out, 15 cycles, 120 s total. The circle grows
 * as she breathes in and shrinks as she breathes out.
 * ------------------------------------------------------------------------- */

void alma_breath_init(alma_breath_t *b)
{
    if (!b) return;
    b->elapsed_ms = 0;
    b->phase = 0;
}

alma_breath_step_t alma_breath_step(alma_breath_t *b, int dt_ms)
{
    alma_breath_step_t r;
    memset(&r, 0, sizeof(r));
    if (!b) return r;
    if (dt_ms < 0) dt_ms = 0;
    int prev_phase = b->phase;
    b->elapsed_ms += dt_ms;
    if (b->elapsed_ms >= ALMA_BREATH_TOTAL_MS) {
        b->elapsed_ms = ALMA_BREATH_TOTAL_MS;
        r.done = true;
        r.phase = b->phase;
        r.scale = 0.55;
        r.secs_left = 0;
        return r;
    }
    int in_cycle = b->elapsed_ms % (ALMA_BREATH_IN_MS + ALMA_BREATH_OUT_MS);
    b->phase = in_cycle < ALMA_BREATH_IN_MS ? 0 : 1;
    r.phase = b->phase;
    r.phase_changed = (b->phase != prev_phase);
    r.tone_hz = r.phase_changed ? (b->phase == 0 ? ALMA_BREATH_TONE_IN_HZ : ALMA_BREATH_TONE_OUT_HZ) : 0;
    int in_phase = b->phase == 0 ? in_cycle : in_cycle - ALMA_BREATH_IN_MS;
    double frac = (double)in_phase / (double)ALMA_BREATH_IN_MS;
    // In: 0.55 -> 1.0. Out: 1.0 -> 0.55. Empty lungs are never a dot.
    r.scale = b->phase == 0 ? 0.55 + 0.45 * frac : 1.0 - 0.45 * frac;
    r.secs_left = (ALMA_BREATH_TOTAL_MS - b->elapsed_ms + 999) / 1000;
    return r;
}

#ifndef ALMA_INTENTIONS_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue. The panel is built/deleted on the LVGL task only
 * (lv_async_call, like the spinner); open/close/note_voice are safe
 * from any task. The 100 ms LVGL timer drives the breathing animation
 * and the 10-minute quiet close.
 * ------------------------------------------------------------------------- */
#include "alma_pet.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "alma_ui.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "muse_audio.h"
#include "muse_clock.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "alma.intentions";
static alma_intentions_t s_st;
static alma_breath_t s_breath;
static bool s_ready;
static int s_prompted_day = -1;   // tm_yday already prompted, -1 = none (NVS)
static lv_obj_t *s_face;
static lv_obj_t *s_panel;
static lv_obj_t *s_prompt_lbl, *s_slot_lbl[ALMA_INTENT_MAX_SLOTS];
static lv_obj_t *s_journal_lbl, *s_hint_lbl;
static lv_obj_t *s_breath_circle, *s_breath_lbl, *s_time_lbl;
static lv_timer_t *s_timer;
static int64_t s_opened_ms;
static int64_t s_last_voice_ms;
static int64_t s_done_ms;   // when DONE was shown (-1 = not done)

static void build_ctx(alma_intentions_ctx_t *ctx, bool direct)
{
    alma_settings_t s = alma_settings_get();
    struct tm t;
    bool have_clock = muse_clock_local(&t);
    memset(ctx, 0, sizeof(*ctx));
    ctx->intentions_on = s.intentions_on;
    ctx->breathing_on = s.breathing_on;
    ctx->journal_on = s.journal_on;
    ctx->hour = have_clock ? t.tm_hour : -1;
    // Direct opens (portal/console) are always "in the window": Ana
    // asked for it now. The automatic wake prompt passes the real window.
    ctx->gentle = direct ? true
        : alma_ritual_gentle_wake(ctx->hour, s.wake_start, s.wake_end);
    ctx->prompted_today = have_clock && s_prompted_day == t.tm_yday;
    alma_pet_view_t v;
    alma_pet_get(&v);
    ctx->sleeping = v.sleeping;
    ctx->tick_slot = 0;
}

static int day_index(void)
{
    struct tm t;
    if (!muse_clock_local(&t)) return 0;
    return t.tm_yday >= 0 ? t.tm_yday : 0;
}

static void mark_prompted(void)
{
    struct tm t;
    if (!muse_clock_local(&t)) return;
    s_prompted_day = t.tm_yday;
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READWRITE, &h) != ESP_OK) return;
    (void)nvs_set_i32(h, "intent_day", (int32_t)s_prompted_day);
    (void)nvs_commit(h);
    nvs_close(h);
}

// One soft tone (200 ms) when a breath starts. Quiet, like the lullaby.
static void play_breath_tone(int hz)
{
    alma_settings_t s = alma_settings_get();
    if (s.volume <= 0) return;
    static int16_t buf[16 * 200];   // 200 ms at 16 kHz
    double amp = 6000.0 * 0.5 * ((double)s.volume / 100.0);
    for (int i = 0; i < 16 * 200; i++) {
        double x = (double)i / (16.0 * 200.0);
        double env = (1.0 - x) * (1.0 - x);
        double phase = 2.0 * 3.141592653589793 * (double)hz * (double)i / 16000.0;
        buf[i] = (int16_t)(sin(phase) * env * amp);
    }
    muse_audio_write(buf, 16 * 200);
    muse_audio_write_end();
}

static void show_slots(void)
{
    for (int i = 0; i < ALMA_INTENT_MAX_SLOTS; i++) {
        if (!s_slot_lbl[i]) continue;
        char buf[16];
        snprintf(buf, sizeof(buf), "%d %s", i + 1, s_st.tick[i] ? "✓" : "·");
        lv_label_set_text(s_slot_lbl[i], buf);
    }
}

static void show_breathing_view(bool on)
{
    // Breathing hides the slots/journal and shows the circle instead.
    for (int i = 0; i < ALMA_INTENT_MAX_SLOTS; i++)
        if (s_slot_lbl[i]) { if (on) lv_obj_add_flag(s_slot_lbl[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(s_slot_lbl[i], LV_OBJ_FLAG_HIDDEN); }
    if (s_journal_lbl) { if (on) lv_obj_add_flag(s_journal_lbl, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(s_journal_lbl, LV_OBJ_FLAG_HIDDEN); }
    if (s_breath_circle) { if (on) lv_obj_clear_flag(s_breath_circle, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(s_breath_circle, LV_OBJ_FLAG_HIDDEN); }
    if (s_breath_lbl) { if (on) lv_obj_clear_flag(s_breath_lbl, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(s_breath_lbl, LV_OBJ_FLAG_HIDDEN); }
    if (s_time_lbl) { if (on) lv_obj_clear_flag(s_time_lbl, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(s_time_lbl, LV_OBJ_FLAG_HIDDEN); }
    if (s_hint_lbl) lv_label_set_text(s_hint_lbl, on ? "tap X to stop — no rush" : "tell me your top 3, or breathe first");
}

// LVGL is not thread-safe: the console/portal/ritual tasks never touch
// LVGL objects directly. They stash the request and ask the LVGL task to
// apply it (lv_async_call, the same mechanism the SDK itself uses).
static void show_slots_async_cb(void *arg)
{
    (void)arg;
    show_slots();
}

static void show_done_async_cb(void *arg)
{
    (void)arg;
    if (s_hint_lbl) lv_label_set_text(s_hint_lbl, alma_intentions_done_line);
    s_done_ms = esp_timer_get_time() / 1000;
}

static void show_breathing_async_cb(void *arg)
{
    show_breathing_view((bool)(intptr_t)arg);
}

static void listening_async_cb(void *arg)
{
    (void)arg;
    if (s_prompt_lbl) lv_label_set_text(s_prompt_lbl, "I'm listening…");
}

// The 100 ms timer: breathing animation + quiet close + done close.
static void tick_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_panel) return;
    int64_t now = esp_timer_get_time() / 1000;
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (v.sleeping) {   // she fell asleep: close, quietly
        alma_intentions_close_ui();
        return;
    }
    if (s_st.state == ALMA_INTENT_BREATHING) {
        alma_breath_step_t r = alma_breath_step(&s_breath, 100);
        if (s_breath_circle) {
            int d = (int)(120.0 * r.scale);   // circle 66..120 px
            lv_obj_set_size(s_breath_circle, d, d);
            lv_obj_align(s_breath_circle, LV_ALIGN_CENTER, 0, -20);
        }
        if (s_breath_lbl) lv_label_set_text(s_breath_lbl, r.phase == 0 ? "breathe in…" : "breathe out…");
        if (s_time_lbl) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d:%02d", r.secs_left / 60, r.secs_left % 60);
            lv_label_set_text(s_time_lbl, buf);
        }
        if (r.phase_changed && r.tone_hz) play_breath_tone(r.tone_hz);
        if (r.done) {
            alma_intentions_ctx_t ctx;
            build_ctx(&ctx, false);
            alma_intentions_actions_t a = alma_intentions_step(&s_st, ALMA_INTENT_EV_BREATH_DONE, &ctx);
            if (a & ALMA_INTENT_ACT_SHOW_PROMPT) {
                // Breathing done, morning still going: back to the prompt.
                show_breathing_view(false);
                if (s_prompt_lbl) {
                    char prompt[128];
                    alma_intentions_prompt_line(day_index(), prompt, sizeof(prompt));
                    lv_label_set_text(s_prompt_lbl, prompt);
                }
            } else if (a & ALMA_INTENT_ACT_CLOSE) {
                alma_intentions_close_ui();
            }
        }
        return;
    }
    if (s_st.state == ALMA_INTENT_DONE) {
        // "Done" stays on screen 6 s, then the panel closes by itself.
        if (s_done_ms >= 0 && now - s_done_ms >= ALMA_INTENT_DONE_SECS) alma_intentions_close_ui();
        return;
    }
    // No voice for 10 minutes: close quietly. No guilt, no mention.
    if (now - s_last_voice_ms >= ALMA_INTENT_IDLE_MS) alma_intentions_close_ui();
}

static void on_close(lv_event_t *e)
{
    (void)e;
    alma_intentions_close_ui();
}

static void on_breathe(lv_event_t *e)
{
    (void)e;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    if (alma_intentions_step(&s_st, ALMA_INTENT_EV_BREATHE, &ctx) & ALMA_INTENT_ACT_START_BREATH) {
        alma_breath_init(&s_breath);
        show_breathing_view(true);
        if (s_prompt_lbl) lv_label_set_text(s_prompt_lbl, "Breathe with me — 2 minutes.");
    }
}

static lv_obj_t *pill_label(lv_obj_t *parent, const char *text, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xD8E4FF), 0);
    lv_obj_set_style_bg_color(l, lv_color_hex(0x10182A), 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_80, 0);
    lv_obj_set_style_radius(l, 8, 0);
    lv_obj_set_style_pad_hor(l, 10, 0);
    lv_obj_set_style_pad_ver(l, 4, 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

static void open_async_cb(void *arg)
{
    (void)arg;
    if (!s_face || s_panel) return;
    if (s_st.state != ALMA_INTENT_PROMPTING && s_st.state != ALMA_INTENT_LISTENING
        && s_st.state != ALMA_INTENT_BREATHING) return;
    s_panel = lv_obj_create(s_face);
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, 320, 340);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, -10);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_TRANSP, 0);
    lv_obj_t *title = pill_label(s_panel, "Morning intentions", 8);
    (void)title;
    char prompt[128];
    alma_intentions_prompt_line(day_index(), prompt, sizeof(prompt));
    s_prompt_lbl = pill_label(s_panel, prompt, 48);
    lv_label_set_long_mode(s_prompt_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_prompt_lbl, 300);
    for (int i = 0; i < ALMA_INTENT_MAX_SLOTS; i++) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d ·", i + 1);
        s_slot_lbl[i] = pill_label(s_panel, buf, 110 + i * 32);
    }
    show_slots();
    char journal[128];
    alma_intentions_journal_line(day_index(), journal, sizeof(journal));
    s_journal_lbl = pill_label(s_panel, journal, 214);
    lv_label_set_long_mode(s_journal_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_journal_lbl, 300);
    // Breathe button: 2 minutes, in for 4, out for 4.
    lv_obj_t *bb = lv_button_create(s_panel);
    lv_obj_set_size(bb, 150, 44);
    lv_obj_align(bb, LV_ALIGN_TOP_MID, 0, 258);
    lv_obj_set_style_bg_color(bb, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_radius(bb, 12, 0);
    lv_obj_t *bl = lv_label_create(bb);
    lv_label_set_text(bl, "Breathe · 2 min");
    lv_obj_set_style_text_font(bl, &lv_font_montserrat_14, 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(bb, on_breathe, LV_EVENT_CLICKED, NULL);
    // X to leave, top-right.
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
    // Breathing view, hidden until Breathe is tapped.
    s_breath_circle = lv_obj_create(s_panel);
    lv_obj_set_size(s_breath_circle, 66, 66);
    lv_obj_set_style_radius(s_breath_circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_breath_circle, lv_color_hex(0x5CC8F0), 0);
    lv_obj_set_style_bg_opa(s_breath_circle, LV_OPA_COVER, 0);
    lv_obj_align(s_breath_circle, LV_ALIGN_CENTER, 0, -20);
    lv_obj_add_flag(s_breath_circle, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_breath_circle, LV_OBJ_FLAG_CLICKABLE);
    s_breath_lbl = pill_label(s_panel, "breathe in…", 170);
    lv_obj_add_flag(s_breath_lbl, LV_OBJ_FLAG_HIDDEN);
    s_time_lbl = pill_label(s_panel, "2:00", 204);
    lv_obj_add_flag(s_time_lbl, LV_OBJ_FLAG_HIDDEN);
    s_hint_lbl = pill_label(s_panel, "tell me your top 3, or breathe first", 308);
    s_opened_ms = esp_timer_get_time() / 1000;
    s_last_voice_ms = s_opened_ms;
    s_done_ms = -1;
    s_timer = lv_timer_create(tick_cb, 100, NULL);
    ESP_LOGI(TAG, "intentions open");
}

static void close_async_cb(void *arg)
{
    (void)arg;
    if (s_timer) {
        lv_timer_del(s_timer);
        s_timer = NULL;
    }
    if (s_panel) {
        lv_obj_del(s_panel);
        s_panel = NULL;
        s_prompt_lbl = NULL;
        for (int i = 0; i < ALMA_INTENT_MAX_SLOTS; i++) s_slot_lbl[i] = NULL;
        s_journal_lbl = NULL;
        s_hint_lbl = NULL;
        s_breath_circle = NULL;
        s_breath_lbl = NULL;
        s_time_lbl = NULL;
    }
    ESP_LOGI(TAG, "intentions closed");
}

static void apply_actions(alma_intentions_actions_t a)
{
    if (a & ALMA_INTENT_ACT_TICK_SLOT) {
        // Ticks are applied on the LVGL task: the panel labels live there.
        lv_async_call(show_slots_async_cb, NULL);
    }
    if (a & ALMA_INTENT_ACT_SHOW_DONE) {
        // Confirmation on screen, then the timer closes it after 6 s.
        lv_async_call(show_done_async_cb, NULL);
    }
}

bool alma_intentions_open_ui(void)
{
    if (!s_ready || !s_face) return false;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    alma_intentions_actions_t a = alma_intentions_step(&s_st, ALMA_INTENT_EV_OPEN, &ctx);
    if (!(a & ALMA_INTENT_ACT_SHOW_PROMPT)) return false;
    mark_prompted();
    lv_async_call(open_async_cb, NULL);
    return true;
}

void alma_intentions_close_ui(void)
{
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    alma_intentions_step(&s_st, ALMA_INTENT_EV_CLOSE, &ctx);
    lv_async_call(close_async_cb, NULL);
}

void alma_intentions_breathe_ui(void)
{
    if (!s_ready || !s_face) return;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    // Open the panel first if it is not open, then start breathing.
    if (s_st.state == ALMA_INTENT_IDLE) {
        // Breathing on its own does not count as the morning prompt:
        // open it as a prompt, then breathe (the prompt stays for after).
        if (alma_intentions_step(&s_st, ALMA_INTENT_EV_OPEN, &ctx) & ALMA_INTENT_ACT_SHOW_PROMPT) {
            mark_prompted();
            lv_async_call(open_async_cb, NULL);
        } else {
            return;
        }
    }
    if (alma_intentions_step(&s_st, ALMA_INTENT_EV_BREATHE, &ctx) & ALMA_INTENT_ACT_START_BREATH) {
        alma_breath_init(&s_breath);
        lv_async_call(show_breathing_async_cb, (void *)(intptr_t)1);
    }
}

bool alma_intentions_is_open(void)
{
    return s_st.state != ALMA_INTENT_IDLE;
}

alma_intentions_state_t alma_intentions_state(void)
{
    return s_st.state;
}

int alma_intentions_ticks(void)
{
    return s_st.ticks;
}

void alma_intentions_on_wake(bool gentle)
{
    if (!s_ready) return;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, false);
    ctx.gentle = gentle;
    if (alma_intentions_step(&s_st, ALMA_INTENT_EV_OPEN, &ctx) & ALMA_INTENT_ACT_SHOW_PROMPT) {
        mark_prompted();
        lv_async_call(open_async_cb, NULL);
        ESP_LOGI(TAG, "morning prompt after wake");
    }
}

void alma_intentions_note_voice(void)
{
    if (!s_ready) return;
    if (s_st.state == ALMA_INTENT_LISTENING) {
        // Still talking: keep the 10-minute quiet close from firing
        // mid-conversation.
        s_last_voice_ms = esp_timer_get_time() / 1000;
        return;
    }
    if (s_st.state != ALMA_INTENT_PROMPTING) return;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    if (alma_intentions_step(&s_st, ALMA_INTENT_EV_VOICE, &ctx) & ALMA_INTENT_ACT_LISTENING) {
        s_last_voice_ms = esp_timer_get_time() / 1000;
        lv_async_call(listening_async_cb, NULL);
        ESP_LOGI(TAG, "voice heard during intentions");
    }
}

void alma_intentions_init(void)
{
    nvs_flash_init();
    alma_intentions_init_state(&s_st);
    alma_breath_init(&s_breath);
    int32_t day = -1;
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_i32(h, "intent_day", &day);
        nvs_close(h);
    }
    s_prompted_day = (int)day;
    s_ready = true;
    ESP_LOGI(TAG, "ready: prompted day %d", s_prompted_day);
}

bool alma_intentions_console(const char *line)
{
    static const char P[] = "alma_intentions";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    alma_intentions_ctx_t ctx;
    build_ctx(&ctx, true);
    if (!strcmp(a, "=open")) {
        alma_intentions_open_ui();
    } else if (!strcmp(a, "=close")) {
        alma_intentions_close_ui();
    } else if (!strcmp(a, "=breathe")) {
        alma_intentions_breathe_ui();
    } else if (!strcmp(a, "=done")) {
        alma_intentions_actions_t acts = alma_intentions_step(&s_st, ALMA_INTENT_EV_DONE, &ctx);
        apply_actions(acts);
    } else if (!strncmp(a, "=tick:", 6)) {
        // =tick:1..3 — Muse confirms one intention (sent by the cloud
        // assistant over alma.console after capturing it; the device
        // never sees the intention's words, only the tick).
        if (a[6] >= '1' && a[6] <= '3' && a[7] == '\0') {
            ctx.tick_slot = a[6] - '0';
            alma_intentions_actions_t acts = alma_intentions_step(&s_st, ALMA_INTENT_EV_TICK, &ctx);
            apply_actions(acts);
        } else {
            return false;
        }
    } else if (strcmp(a, "?") != 0) {
        return false;
    }
    printf("@alma_intentions state=%s ticks=%d/3 prompted_day=%d intentions=%s breathing=%s journal=%s\n",
           alma_intentions_state_name(s_st.state), s_st.ticks, s_prompted_day,
           alma_settings_get().intentions_on ? "on" : "off",
           alma_settings_get().breathing_on ? "on" : "off",
           alma_settings_get().journal_on ? "on" : "off");
    fflush(stdout);
    return true;
}
#endif /* ALMA_INTENTIONS_HOST_TEST */
