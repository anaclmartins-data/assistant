// Alma sleepy and wake rituals. Pure state machine + lines at the top
// (host-tested), ESP-IDF glue below.
#include "alma_ritual.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Pure state machine.
 * ------------------------------------------------------------------------- */

bool alma_ritual_gentle_wake(int hour, int wake_start, int wake_end)
{
    if (hour < 0 || hour > 23) return false;
    if (wake_start == wake_end) return false;   // no gentle window
    if (wake_start < 0 || wake_start > 23 || wake_end < 0 || wake_end > 23) return false;
    if (wake_start < wake_end) return hour >= wake_start && hour < wake_end;
    return hour >= wake_start || hour < wake_end;   // wraps midnight
}

alma_ritual_actions_t alma_ritual_step(alma_ritual_state_t *state,
                                       alma_ritual_event_t ev,
                                       const alma_ritual_ctx_t *ctx)
{
    if (!state || !ctx) return ALMA_RITUAL_ACT_NONE;
    switch (ev) {
    case ALMA_RITUAL_EV_GOODNIGHT:
        if (*state == ALMA_RITUAL_WINDING_DOWN) return ALMA_RITUAL_ACT_NONE;
        if (*state == ALMA_RITUAL_SLEEPING || ctx->pet_sleeping) {
            *state = ALMA_RITUAL_SLEEPING;   // already asleep: just record it
            return ALMA_RITUAL_ACT_NONE;
        }
        if (!ctx->rituals_on) {
            *state = ALMA_RITUAL_SLEEPING;
            return ALMA_RITUAL_ACT_SLEEP;    // plain sleep, no line, no sound
        }
        *state = ALMA_RITUAL_WINDING_DOWN;
        alma_ritual_actions_t a = ALMA_RITUAL_ACT_LOOK_SLEEPY | ALMA_RITUAL_ACT_SHOW_GOODNIGHT;
        if (ctx->lullaby_on && ctx->volume > 0) a |= ALMA_RITUAL_ACT_LULLABY;
        return a;
    case ALMA_RITUAL_EV_WIND_DOWN_DONE:
        if (*state != ALMA_RITUAL_WINDING_DOWN) return ALMA_RITUAL_ACT_NONE;
        *state = ALMA_RITUAL_SLEEPING;
        return ALMA_RITUAL_ACT_SLEEP;
    case ALMA_RITUAL_EV_SKIP:
    case ALMA_RITUAL_EV_INTERRUPT:
        if (*state != ALMA_RITUAL_WINDING_DOWN) return ALMA_RITUAL_ACT_NONE;
        *state = ALMA_RITUAL_IDLE;   // she stays up; nothing else happens
        return ALMA_RITUAL_ACT_NONE;
    case ALMA_RITUAL_EV_WAKE:
        if (*state == ALMA_RITUAL_WINDING_DOWN) {
            // Waking in the middle of a wind-down just cancels it: she is
            // already awake, so there is nothing to wake.
            *state = ALMA_RITUAL_IDLE;
            return ALMA_RITUAL_ACT_NONE;
        }
        if (!ctx->pet_sleeping && *state != ALMA_RITUAL_SLEEPING) return ALMA_RITUAL_ACT_NONE;
        if (ctx->quiet_now) {
            // 3 am pickup: light the screen, pet stays asleep, no greeting.
            // State stays SLEEPING — she is still asleep, just lit.
            *state = ALMA_RITUAL_SLEEPING;
            return ALMA_RITUAL_ACT_SCREEN_ONLY;
        }
        if (!ctx->rituals_on) {
            *state = ALMA_RITUAL_IDLE;
            return ALMA_RITUAL_ACT_WAKE;   // plain wake, silently
        }
        *state = ALMA_RITUAL_WAKING;
        return ALMA_RITUAL_ACT_WAKE | ALMA_RITUAL_ACT_SHOW_WAKE |
               ALMA_RITUAL_ACT_WAKE_CHIRP | ALMA_RITUAL_ACT_BOUNCE;
    case ALMA_RITUAL_EV_WAKE_DONE:
        if (*state != ALMA_RITUAL_WAKING) return ALMA_RITUAL_ACT_NONE;
        *state = ALMA_RITUAL_IDLE;
        return ALMA_RITUAL_ACT_NONE;
    }
    return ALMA_RITUAL_ACT_NONE;
}

const char *alma_ritual_state_name(alma_ritual_state_t s)
{
    switch (s) {
    case ALMA_RITUAL_IDLE: return "idle";
    case ALMA_RITUAL_WINDING_DOWN: return "winding down";
    case ALMA_RITUAL_SLEEPING: return "sleeping";
    case ALMA_RITUAL_WAKING: return "waking";
    }
    return "?";
}

/* ---------------------------------------------------------------------------
 * Lines. Rotation is by day, so the words vary without any stored state.
 * ------------------------------------------------------------------------- */

static const char *const GOODNIGHT_LINES[] = {
    "Night! I'm off to dream about snacks.",
    "Goodnight — save me a spot in your dreams.",
    "Lights out. I'll keep the stars company.",
    "Sleep tight! I'll be right here when you wake up.",
};
#define GOODNIGHT_COUNT (sizeof(GOODNIGHT_LINES) / sizeof(GOODNIGHT_LINES[0]))

void alma_ritual_goodnight_line(int day_index, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (day_index < 0) day_index = 0;
    snprintf(buf, cap, "%s", GOODNIGHT_LINES[(unsigned)day_index % GOODNIGHT_COUNT]);
}

void alma_ritual_weather_bit(alma_outfit_t outfit, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    const char *bit;
    switch (outfit) {
    case ALMA_OUTFIT_RAIN: bit = "it's raining — yellow raincoat and umbrella on"; break;
    case ALMA_OUTFIT_SUN: bit = "the sun's out — sunglasses and straw hat on"; break;
    case ALMA_OUTFIT_COLD: bit = "it's chilly — red coat and scarf on"; break;
    case ALMA_OUTFIT_SNOW: bit = "it's snowing — all wrapped up"; break;
    case ALMA_OUTFIT_WIND: bit = "it's blustery — holding onto my hat"; break;
    case ALMA_OUTFIT_NIGHT: bit = "still dark out — night outfit on"; break;
    case ALMA_OUTFIT_NONE:
    default: bit = "a plain sort of day — no outfit needed"; break;
    }
    snprintf(buf, cap, "%s", bit);
}

static const char *const WAKE_GENTLE_LINES[] = {
    "Morning! %s. Let's do today.",
    "Morning! %s. Ready when you are.",
    "Morning, sleepyhead — %s. Big day?",
};
#define WAKE_GENTLE_COUNT (sizeof(WAKE_GENTLE_LINES) / sizeof(WAKE_GENTLE_LINES[0]))
static const char *const WAKE_PLAIN_LINES[] = {
    "Hey! I'm up. What are we doing?",
    "Oh, hello! Did I miss anything?",
};
#define WAKE_PLAIN_COUNT (sizeof(WAKE_PLAIN_LINES) / sizeof(WAKE_PLAIN_LINES[0]))

void alma_ritual_wake_line(int day_index, alma_outfit_t outfit, bool gentle,
                           char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (day_index < 0) day_index = 0;
    if (!gentle) {
        snprintf(buf, cap, "%s", WAKE_PLAIN_LINES[(unsigned)day_index % WAKE_PLAIN_COUNT]);
        return;
    }
    char bit[96];
    alma_ritual_weather_bit(outfit, bit, sizeof(bit));
    snprintf(buf, cap, WAKE_GENTLE_LINES[(unsigned)day_index % WAKE_GENTLE_COUNT], bit);
}

/* ---------------------------------------------------------------------------
 * Lullaby: A4 (440 Hz) -> F4 (349 Hz) -> D4 (294 Hz). An original
 * descending figure — three soft sine notes, no melody anyone owns.
 * ------------------------------------------------------------------------- */

const alma_ritual_note_t alma_ritual_lullaby[ALMA_RITUAL_LULLABY_NOTES] = {
    {440, 180},
    {349, 180},
    {294, 280},
};

int alma_ritual_lullaby_total_ms(void)
{
    int total = 0;
    for (int i = 0; i < ALMA_RITUAL_LULLABY_NOTES; i++) total += alma_ritual_lullaby[i].ms;
    return total;   // 640 ms
}

// Sine with a soft envelope, computed without libm's sinf in the header
// path: the ESP glue uses the same formula with sinf; the host test uses
// this function, which is the single definition of the sound.
#ifndef ALMA_RITUAL_HOST_TEST
#include <math.h>
#endif

int16_t alma_ritual_lullaby_sample(int note, int sample_idx, int volume_pct)
{
    if (note < 0 || note >= ALMA_RITUAL_LULLABY_NOTES) return 0;
    if (volume_pct <= 0) return 0;
    if (volume_pct > 100) volume_pct = 100;
    int total_samples = alma_ritual_lullaby[note].ms * 16;   // 16 samples per ms at 16 kHz
    if (sample_idx < 0 || sample_idx >= total_samples) return 0;
    double x = (double)sample_idx / total_samples;
    // Attack over the first 50 ms, then decay to silence by the note's end.
    double attack = sample_idx < 800 ? (double)sample_idx / 800.0 : 1.0;
    double env = attack * (1.0 - x) * (1.0 - x);
    double phase = 2.0 * 3.141592653589793 * alma_ritual_lullaby[note].freq_hz *
                   (double)sample_idx / 16000.0;
#ifdef ALMA_RITUAL_HOST_TEST
    // Host test: no libm link needed — a small sine approximation is exact
    // enough to check the envelope and bounds (the ESP build uses sinf).
    double s = phase;
    while (s > 3.141592653589793) s -= 2.0 * 3.141592653589793;
    while (s < -3.141592653589793) s += 2.0 * 3.141592653589793;
    double s2 = s * s;
    double sine = s * (1.0 - s2 / 6.0 + s2 * s2 / 120.0 - s2 * s2 * s2 / 5040.0);
#else
    double sine = sin(phase);
#endif
    // Base amplitude 6000 (~-13 dBFS, like the SDK chirp's 7000), halved
    // for a lullaby, scaled by the volume setting.
    double amp = 6000.0 * 0.5 * ((double)volume_pct / 100.0);
    return (int16_t)(sine * env * amp);
}

#ifndef ALMA_RITUAL_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue. A small task runs the timed sequences; triggers only post
 * a command and return, so they are safe from any context (UI tap, serial
 * console, portal HTTP handler, pet minute-timer). The screen/pet wake
 * itself happens synchronously in alma_ritual_wake — a pickup lights her
 * up at once; only the greeting sound/line runs on the task.
 * ------------------------------------------------------------------------- */
#include "alma_intentions.h"
#include "alma_settings.h"
#include "alma_sleep.h"
#include "alma_ui.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "muse_audio.h"
#include "muse_clock.h"
#include "muse_state.h"

extern void alma_set_look(int outfit, int mood) __attribute__((weak));

static const char *TAG = "alma.ritual";
static alma_ritual_state_t s_state = ALMA_RITUAL_IDLE;
static QueueHandle_t s_cmdq;
static volatile bool s_stop;   // set by skip/interrupt; the task checks it

typedef enum { CMD_WIND_DOWN, CMD_WAKE_GREETING } ritual_cmd_t;

static void build_ctx(alma_ritual_ctx_t *ctx)
{
    alma_settings_t s = alma_settings_get();
    alma_pet_view_t v;
    alma_pet_get(&v);
    struct tm t;
    bool have_clock = muse_clock_local(&t);
    memset(ctx, 0, sizeof(*ctx));
    ctx->rituals_on = s.rituals_on;
    ctx->lullaby_on = s.lullaby_on;
    ctx->volume = s.volume;
    ctx->quiet_now = alma_pet_quiet_hours();
    ctx->hour = have_clock ? t.tm_hour : -1;
    ctx->wake_start = s.wake_start;
    ctx->wake_end = s.wake_end;
    ctx->pet_sleeping = v.sleeping;
}

static int day_index(void)
{
    struct tm t;
    if (!muse_clock_local(&t)) return 0;
    return t.tm_yday >= 0 ? t.tm_yday : 0;
}

static void play_lullaby(void)
{
    // One note at a time, checking the stop flag between notes: a tap
    // mid-lullaby silences the rest of it.
    alma_settings_t s = alma_settings_get();
    for (int n = 0; n < ALMA_RITUAL_LULLABY_NOTES && !s_stop; n++) {
        int frames = alma_ritual_lullaby[n].ms * 16;
        static int16_t buf[16 * 280];   // longest note: 280 ms at 16 kHz
        for (int i = 0; i < frames; i++) buf[i] = alma_ritual_lullaby_sample(n, i, s.volume);
        muse_audio_write(buf, (size_t)frames);
    }
    muse_audio_write_end();
}

static void ritual_task(void *arg)
{
    (void)arg;
    ritual_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_cmdq, &cmd, portMAX_DELAY) != pdTRUE) continue;
        if (cmd == CMD_WIND_DOWN) {
            // Lullaby first (~0.6 s), then wait out the rest of the
            // 3 s wind-down, checking every 100 ms whether Ana changed
            // her mind. Only then does she actually sleep.
            alma_ritual_ctx_t ctx;
            build_ctx(&ctx);
            int waited = 0;
            if (ctx.lullaby_on && ctx.volume > 0) {
                play_lullaby();
                waited = alma_ritual_lullaby_total_ms();
            }
            while (waited < ALMA_RITUAL_WIND_DOWN_MS && !s_stop) {
                vTaskDelay(pdMS_TO_TICKS(100));
                waited += 100;
            }
            if (s_stop) continue;   // cancelled: she stays up, task waits
            alma_ritual_ctx_t c2;
            build_ctx(&c2);
            if (alma_ritual_step(&s_state, ALMA_RITUAL_EV_WIND_DOWN_DONE, &c2)
                & ALMA_RITUAL_ACT_SLEEP) {
                alma_sleep_enter("goodnight ritual");
            }
        } else {   // CMD_WAKE_GREETING
            muse_audio_chirp(1);   // rising chirp: the SDK's short "go" sound
            alma_pet_view_t v;
            alma_pet_get(&v);
            alma_ritual_ctx_t ctx;
            build_ctx(&ctx);
            char line[160];
            bool gentle = alma_ritual_gentle_wake(ctx.hour, ctx.wake_start, ctx.wake_end);
            alma_ritual_wake_line(day_index(), v.outfit, gentle, line, sizeof(line));
            alma_ui_show_line(line, ALMA_RITUAL_WAKE_LINE_SECS);
            muse_state_make_happy();   // the happy bounce: her morning stretch
            alma_ritual_ctx_t c2;
            build_ctx(&c2);
            alma_ritual_step(&s_state, ALMA_RITUAL_EV_WAKE_DONE, &c2);
            // Let her read the greeting first, then — if it is morning
            // (gentle-wake window), intentions are on, and she has not
            // been prompted yet today — open the morning intentions
            // prompt. alma_intentions_open_ui() re-checks all of that,
            // so a 3 am wake or a wake after she already planned stays
            // quiet.
            vTaskDelay(pdMS_TO_TICKS(4000));
            alma_intentions_on_wake(gentle);
        }
    }
}

void alma_ritual_init(void)
{
    s_cmdq = xQueueCreate(4, sizeof(ritual_cmd_t));
    if (!s_cmdq) {
        ESP_LOGE(TAG, "could not create command queue; rituals unavailable");
        return;
    }
    if (xTaskCreate(ritual_task, "alma_ritual", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "could not start task; rituals unavailable");
        return;
    }
    ESP_LOGI(TAG, "ready: goodnight wind-down %d ms, gentle wake %02d-%02d",
             ALMA_RITUAL_WIND_DOWN_MS, alma_settings_get().wake_start,
             alma_settings_get().wake_end);
}

void alma_ritual_goodnight(const char *reason)
{
    alma_ritual_ctx_t ctx;
    build_ctx(&ctx);
    alma_ritual_actions_t a = alma_ritual_step(&s_state, ALMA_RITUAL_EV_GOODNIGHT, &ctx);
    if (a == ALMA_RITUAL_ACT_NONE) return;
    ESP_LOGI(TAG, "goodnight (%s)", reason ? reason : "?");
    if (a & ALMA_RITUAL_ACT_SLEEP) {
        // Rituals off: plain sleep, right now, no line, no sound.
        alma_sleep_enter("goodnight (rituals off)");
        return;
    }
    if (a & ALMA_RITUAL_ACT_LOOK_SLEEPY) {
        // Sleepy face + night outfit for the wind-down. alma_pet's
        // push_look re-applies the same look when she actually sleeps,
        // so this is only the wind-down face, not a second source of truth.
        if (alma_set_look) alma_set_look(ALMA_OUTFIT_NIGHT, ALMA_MOOD_SLEEPY);
    }
    if (a & ALMA_RITUAL_ACT_SHOW_GOODNIGHT) {
        char line[96];
        alma_ritual_goodnight_line(day_index(), line, sizeof(line));
        alma_ui_show_line(line, ALMA_RITUAL_GOODNIGHT_LINE_SECS);
    }
    s_stop = false;
    ritual_cmd_t cmd = CMD_WIND_DOWN;
    if (s_cmdq) xQueueSend(s_cmdq, &cmd, 0);   // task plays the lullaby, then sleeps her
}

void alma_ritual_wake(const char *reason)
{
    alma_ritual_ctx_t ctx;
    build_ctx(&ctx);
    alma_ritual_actions_t a = alma_ritual_step(&s_state, ALMA_RITUAL_EV_WAKE, &ctx);
    if (a == ALMA_RITUAL_ACT_NONE) return;
    ESP_LOGI(TAG, "wake (%s)", reason ? reason : "?");
    if (a & ALMA_RITUAL_ACT_SCREEN_ONLY) {
        muse_state_set_asleep(false);   // screen on, pet stays asleep
        return;
    }
    if (a & ALMA_RITUAL_ACT_WAKE) alma_sleep_wake(reason);
    if (a & ALMA_RITUAL_ACT_SHOW_WAKE) {
        ritual_cmd_t cmd = CMD_WAKE_GREETING;
        if (s_cmdq) xQueueSend(s_cmdq, &cmd, 0);   // task: chirp + line + bounce
    } else {
        // Plain wake (rituals off): no greeting task runs, so the
        // morning prompt is offered here instead. Same gates apply
        // inside alma_intentions_on_wake().
        alma_intentions_on_wake(alma_ritual_gentle_wake(ctx.hour, ctx.wake_start, ctx.wake_end));
    }
}

void alma_ritual_skip(void)
{
    if (s_state != ALMA_RITUAL_WINDING_DOWN) return;
    alma_ritual_ctx_t ctx;
    build_ctx(&ctx);
    alma_ritual_step(&s_state, ALMA_RITUAL_EV_SKIP, &ctx);
    s_stop = true;   // the task checks this before sleeping her
    alma_ui_hide_line();
    ESP_LOGI(TAG, "wind-down cancelled");
}

bool alma_ritual_winding_down(void)
{
    return s_state == ALMA_RITUAL_WINDING_DOWN;
}

alma_ritual_state_t alma_ritual_state(void)
{
    return s_state;
}

bool alma_ritual_console(const char *line)
{
    static const char P[] = "alma_ritual";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=goodnight")) alma_ritual_goodnight("console");
    else if (!strcmp(a, "=wake")) alma_ritual_wake("console");
    else if (!strcmp(a, "=skip")) alma_ritual_skip();
    else if (strcmp(a, "?") != 0) return false;
    alma_settings_t s = alma_settings_get();
    printf("@alma_ritual state=%s rituals=%s lullaby=%s gentle_wake=%02d-%02d\n",
           alma_ritual_state_name(s_state), s.rituals_on ? "on" : "off",
           s.lullaby_on ? "on" : "off", s.wake_start, s.wake_end);
    fflush(stdout);
    return true;
}
#endif /* ALMA_RITUAL_HOST_TEST */
