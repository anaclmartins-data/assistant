// Alma's fidget spinner. Pure physics + state machine at the top
// (host-tested), ESP-IDF glue below.
#include "alma_spinner.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---------------------------------------------------------------------------
 * Pure physics.
 * ------------------------------------------------------------------------- */

int alma_spinner_rpm(double omega)
{
    // RPM = rev/s * 60; rev/s = omega / 2*pi. Rounded, sign kept so a
    // backwards flick reads negative (the display uses the magnitude).
    return (int)(omega * 60.0 / (2.0 * M_PI) + (omega >= 0 ? 0.5 : -0.5));
}

int alma_spinner_peak_rpm(const alma_spinner_t *s)
{
    if (!s) return 0;
    return alma_spinner_rpm(s->peak_omega);
}

uint32_t alma_spinner_best_update(uint32_t best_rpm, uint32_t peak_rpm)
{
    return peak_rpm > best_rpm ? peak_rpm : best_rpm;
}

double alma_spinner_draw_degrees(const alma_spinner_t *s)
{
    if (!s) return 0;
    double d = s->angle * 180.0 / M_PI;
    while (d < 0) d += 360.0;
    while (d >= 360.0) d -= 360.0;
    return d;
}

const char *alma_spinner_state_name(alma_spinner_state_t s)
{
    switch (s) {
    case ALMA_SPINNER_CLOSED: return "closed";
    case ALMA_SPINNER_OPEN: return "open";
    case ALMA_SPINNER_SPINNING: return "spinning";
    }
    return "?";
}

void alma_spinner_init_state(alma_spinner_t *s, uint32_t best_rpm)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->state = ALMA_SPINNER_CLOSED;
    s->best_rpm = best_rpm;
    s->drag_ms = -1;
}

bool alma_spinner_open(alma_spinner_t *s)
{
    if (!s || s->state != ALMA_SPINNER_CLOSED) return false;
    s->state = ALMA_SPINNER_OPEN;
    s->angle = 0;
    s->omega = 0;
    s->total_angle = 0;
    s->peak_omega = 0;
    s->last_tick_total = 0;
    s->rewarded = false;
    s->dragging = false;
    s->drag_ms = -1;
    return true;
}

bool alma_spinner_close(alma_spinner_t *s)
{
    if (!s || s->state == ALMA_SPINNER_CLOSED) return false;
    // Closing mid-spin discards the spin: no reward, no best. Only a
    // spin that runs to a stop counts — otherwise Ana could farm
    // happiness by opening, flicking and closing.
    s->state = ALMA_SPINNER_CLOSED;
    s->omega = 0;
    s->dragging = false;
    return true;
}

bool alma_spinner_fling(alma_spinner_t *s, double omega)
{
    if (!s || s->state == ALMA_SPINNER_CLOSED) return false;
    if (omega > ALMA_SPINNER_MAX_RAD_S) omega = ALMA_SPINNER_MAX_RAD_S;
    if (omega < -ALMA_SPINNER_MAX_RAD_S) omega = -ALMA_SPINNER_MAX_RAD_S;
    if (omega > -ALMA_SPINNER_MIN_FLICK_RAD_S && omega < ALMA_SPINNER_MIN_FLICK_RAD_S)
        return false;   // a nudge, not a fling: leave the spinner where it is
    s->state = ALMA_SPINNER_SPINNING;
    s->omega = omega;
    s->total_angle = 0;
    s->last_tick_total = 0;
    s->peak_omega = omega < 0 ? -omega : omega;
    s->rewarded = false;
    s->dragging = false;
    return true;
}

// Wrap a delta angle into (-pi, pi]: the finger cannot jump further
// than half a turn between two samples.
static double wrap_delta(double d)
{
    while (d > M_PI) d -= 2.0 * M_PI;
    while (d <= -M_PI) d += 2.0 * M_PI;
    return d;
}

void alma_spinner_drag(alma_spinner_t *s, double angle, int64_t now_ms)
{
    if (!s || s->state == ALMA_SPINNER_CLOSED) return;
    if (s->state == ALMA_SPINNER_SPINNING) {
        // Grabbing a spinning spinner stops it dead: the finger owns it
        // now. (A real spinner does the same.)
        s->state = ALMA_SPINNER_OPEN;
        s->omega = 0;
    }
    if (s->dragging && s->drag_ms >= 0 && now_ms > s->drag_ms) {
        double d = wrap_delta(angle - s->drag_angle);
        double dt = (double)(now_ms - s->drag_ms) / 1000.0;
        double sample = d / dt;
        if (sample > ALMA_SPINNER_MAX_RAD_S) sample = ALMA_SPINNER_MAX_RAD_S;
        if (sample < -ALMA_SPINNER_MAX_RAD_S) sample = -ALMA_SPINNER_MAX_RAD_S;
        // Smooth the sample: a finger's raw samples are jittery.
        s->omega = 0.7 * s->omega + 0.3 * sample;
        s->angle += d;
        s->total_angle += d;
    } else {
        s->angle = angle;
    }
    // Keep the draw angle in [0, 2*pi); total_angle stays unwrapped so
    // the tick counter can count whole turns.
    while (s->angle >= 2.0 * M_PI) s->angle -= 2.0 * M_PI;
    while (s->angle < 0) s->angle += 2.0 * M_PI;
    s->dragging = true;
    s->drag_angle = angle;
    s->drag_ms = now_ms;
}

double alma_spinner_drag_end(alma_spinner_t *s, int64_t now_ms)
{
    (void)now_ms;
    if (!s || !s->dragging) return 0;
    s->dragging = false;
    s->drag_ms = -1;
    // The sampled velocity is the fling. Too slow, and the spinner just
    // stays where the finger left it.
    if (s->omega > -ALMA_SPINNER_MIN_FLICK_RAD_S && s->omega < ALMA_SPINNER_MIN_FLICK_RAD_S)
        return 0;
    return s->omega;
}

alma_spinner_step_t alma_spinner_step(alma_spinner_t *s, int dt_ms)
{
    alma_spinner_step_t r;
    memset(&r, 0, sizeof(r));
    r.best_rpm = s ? s->best_rpm : 0;
    if (!s || dt_ms <= 0) return r;
    if (s->state != ALMA_SPINNER_SPINNING) return r;
    double dt = (double)dt_ms / 1000.0;
    // Exponential friction: omega *= e^(-dt/tau). At 180 rad/s with
    // tau 2 s the spin lasts ~11 s; at 30 rad/s (~286 RPM) ~8 s.
    double decay = exp(-dt / ALMA_SPINNER_FRICTION_TAU_S);
    s->omega *= decay;
    double d = s->omega * dt;
    s->angle += d;
    s->total_angle += d;
    while (s->angle >= 2.0 * M_PI) s->angle -= 2.0 * M_PI;
    while (s->angle < 0) s->angle += 2.0 * M_PI;
    double peak = s->omega < 0 ? -s->omega : s->omega;
    if (peak > s->peak_omega) s->peak_omega = peak;
    // One tick per 120 degrees of rotation (one lobe passing the top).
    double tick_step = 2.0 * M_PI / 3.0;
    if (floor(s->total_angle / tick_step) != floor(s->last_tick_total / tick_step)) {
        r.tick = true;
        s->last_tick_total = s->total_angle;
    }
    if (peak < ALMA_SPINNER_STOP_RAD_S) {
        // The spin has run to a stop. Settle it, then pay out once.
        s->omega = 0;
        s->state = ALMA_SPINNER_OPEN;
        r.stopped = true;
        int peak_rpm = alma_spinner_peak_rpm(s);
        if (!s->rewarded && peak_rpm >= ALMA_SPINNER_REWARD_MIN_RPM) {
            s->rewarded = true;
            r.rewarded = true;
            s->spins++;
        }
        uint32_t nb = alma_spinner_best_update(s->best_rpm, (uint32_t)peak_rpm);
        if (nb != s->best_rpm) {
            s->best_rpm = nb;
            r.new_best = true;
        }
        r.best_rpm = s->best_rpm;
    }
    return r;
}

bool alma_spinner_long_press(int64_t held_ms, int moved_px)
{
    // Held long enough, and the finger stayed put: a hold, not a tap
    // (too short) and not a drag (moved too far).
    return held_ms >= ALMA_SPINNER_LONG_PRESS_MS &&
           moved_px <= ALMA_SPINNER_LONG_PRESS_MOVE_PX;
}

#ifndef ALMA_SPINNER_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue: LVGL panel, tick sound, NVS best, reward, console.
 * ------------------------------------------------------------------------- */
#include "alma_pet.h"
#include "alma_learn.h"
#include "alma_pomodoro.h"
#include "alma_settings.h"
#include "alma_spinner.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "muse_audio.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdlib.h>

static const char *TAG = "alma.spinner";

// Panel geometry (face is 368x448). The panel is a centred card that
// leaves the top strip (status/mic) and the bottom care row (Feed /
// need bars / Sleep) uncovered, so the Sleep button still works from
// the game and Alma's face shows through the transparent panel around
// the spinner. Hub at panel-local (160, 150); lobes orbit at 76 px.
#define PANEL_W 320
#define PANEL_H 340
#define HUB_X 160
#define HUB_Y 150
#define ORBIT_R 76
#define LOBE_D 60
#define HUB_D 46
#define STEP_MS 50

static alma_spinner_t s_sp;
static lv_obj_t *s_face;
static lv_obj_t *s_panel, *s_lobe[3], *s_hub, *s_bow;
static lv_obj_t *s_rpm_lbl, *s_best_lbl, *s_hint_lbl;
static lv_timer_t *s_timer;
static int64_t s_last_activity_ms;  // last press/drag/fling, for the 60 s exit
static int64_t s_last_tick_ms;      // last tick sound, throttled to 80 ms
static int64_t s_press_ms;          // press start, for the drag (panel only)
static bool s_press_down;
static int s_pending_fling_rpm;    // >= 0: fling this hard once the panel exists (console =spin:)

// LVGL is not thread-safe: the panel must only be created/deleted on
// the LVGL task, but open/close can be asked for from any task (canvas
// tap, console, portal, timer). So open_ui/close_ui only flip the pure
// state and ask the LVGL task to do the object work (lv_async_call —
// the same mechanism the SDK itself uses, and the rituals use for their
// on-screen line). The state flips at once, so is_open() and the tap
// guard see the new state immediately; the panel follows within a frame.

static void save_best(void)
{
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u32(h, "spin_best", s_sp.best_rpm) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

// One lobe's position for the current draw angle. Lobe i sits at
// angle + i*120 degrees, at ORBIT_R from the hub.
static void place_lobes(void)
{
    if (!s_panel) return;
    double a = s_sp.angle;
    for (int i = 0; i < 3; i++) {
        double th = a + (double)i * 2.0 * M_PI / 3.0;
        int x = HUB_X + (int)(ORBIT_R * cos(th)) - LOBE_D / 2;
        int y = HUB_Y + (int)(ORBIT_R * sin(th)) - LOBE_D / 2;
        lv_obj_set_pos(s_lobe[i], x, y);
    }
}

static void show_rpm(void)
{
    if (!s_rpm_lbl) return;
    int rpm = alma_spinner_rpm(s_sp.omega);
    if (rpm < 0) rpm = -rpm;
    char buf[32];
    if (s_sp.state == ALMA_SPINNER_SPINNING)
        snprintf(buf, sizeof(buf), "%d RPM", rpm);
    else if (s_sp.dragging)
        snprintf(buf, sizeof(buf), "spin me!");
    else
        snprintf(buf, sizeof(buf), "flick to spin");
    lv_label_set_text(s_rpm_lbl, buf);
}

static void show_best(void)
{
    if (!s_best_lbl) return;
    char buf[40];
    snprintf(buf, sizeof(buf), "best %u RPM", (unsigned)s_sp.best_rpm);
    lv_label_set_text(s_best_lbl, buf);
}

// A short soft tick: 15 ms, 1400 Hz sine, decaying, at the volume
// setting (halved, like the lullaby — a tick should never shout).
static void play_tick(void)
{
    alma_settings_t s = alma_settings_get();
    if (!s.spinner_sound || s.volume <= 0) return;
    int64_t now = esp_timer_get_time() / 1000;
    if (now - s_last_tick_ms < ALMA_SPINNER_TICK_MIN_MS) return;
    s_last_tick_ms = now;
    static int16_t buf[240];   // 15 ms at 16 kHz
    double amp = 3000.0 * 0.5 * ((double)s.volume / 100.0);
    for (int i = 0; i < 240; i++) {
        double x = (double)i / 240.0;
        double env = (1.0 - x) * (1.0 - x);
        double phase = 2.0 * M_PI * 1400.0 * (double)i / 16000.0;
        buf[i] = (int16_t)(sin(phase) * env * amp);
    }
    muse_audio_write(buf, 240);
    muse_audio_write_end();
}

static void step_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_panel || s_sp.state == ALMA_SPINNER_CLOSED) return;
    int64_t now = esp_timer_get_time() / 1000;
    // She fell asleep while playing (goodnight ritual, low-battery
    // sleep, quiet-hours auto-sleep): close the game. The screen is
    // dark anyway, and she should wake up to her face, not a spinner.
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (v.sleeping) {
        alma_spinner_close_ui();
        return;
    }
    // 60 s without a flick: she gets bored and puts the toy away.
    if (now - s_last_activity_ms >= ALMA_SPINNER_IDLE_EXIT_MS) {
        alma_spinner_close_ui();
        return;
    }
    alma_spinner_step_t r = alma_spinner_step(&s_sp, STEP_MS);
    place_lobes();
    show_rpm();
    if (r.tick && s_sp.state == ALMA_SPINNER_SPINNING) play_tick();
    if (r.stopped) {
        if (r.rewarded) {
            // One qualifying spin: a little happiness, a little energy.
            // The pet module clamps both; mood is derived, never set.
            alma_pet_play_reward(ALMA_SPINNER_REWARD_HAPPY, ALMA_SPINNER_REWARD_ENERGY);
            if (s_hint_lbl) lv_label_set_text(s_hint_lbl, "nice spin! +3 happy");
        } else if (alma_spinner_peak_rpm(&s_sp) > 0) {
            if (s_hint_lbl) lv_label_set_text(s_hint_lbl, "flick harder for a reward!");
        }
        if (r.new_best) {
            save_best();
            show_best();
            if (s_hint_lbl) lv_label_set_text(s_hint_lbl, "new best spin!");
        }
    }
}

static void on_close(lv_event_t *e)
{
    (void)e;
    alma_spinner_close_ui();
}

// Touch on the panel. Bubbled events from the X button are ignored:
// the button has its own handler.
static void on_panel_touch(lv_event_t *e)
{
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) return;
    if (!s_panel || s_sp.state == ALMA_SPINNER_CLOSED) return;   // closing: ignore
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    lv_area_t a;
    lv_obj_get_coords(s_panel, &a);
    int lx = pt.x - (int)a.x1, ly = pt.y - (int)a.y1;
    // Angle of this point around the hub, in radians.
    double ang = atan2((double)(ly - HUB_Y), (double)(lx - HUB_X));
    int64_t now = esp_timer_get_time() / 1000;
    if (code == LV_EVENT_PRESSED) {
        s_press_down = true;
        s_press_ms = now;
        s_last_activity_ms = now;
        alma_spinner_drag(&s_sp, ang, now);
        place_lobes();
        show_rpm();
    } else if (code == LV_EVENT_PRESSING) {
        if (!s_press_down) return;
        s_last_activity_ms = now;
        alma_spinner_drag(&s_sp, ang, now);
        place_lobes();
        show_rpm();
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!s_press_down) return;
        s_press_down = false;
        s_last_activity_ms = now;
        double fling = alma_spinner_drag_end(&s_sp, now);
        if (fling != 0) {
            // A real flick: spin. A slow lift just leaves it where it is.
            alma_spinner_fling(&s_sp, fling);
        } else if (now - s_press_ms < 150) {
            // A quick tap on the spinner: a gentle nudge spin, for fun.
            alma_spinner_fling(&s_sp, 10.0);
        }
        place_lobes();
        show_rpm();
    }
}

static lv_obj_t *lobe(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_size(o, LOBE_D, LOBE_D);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 3, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(0xD8E4FF), 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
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

// Runs on the LVGL task: build the panel. (Called via lv_async_call
// from open_ui, so open_ui is safe from any task.)
static void open_async_cb(void *arg)
{
    (void)arg;
    if (!s_face || s_panel || s_sp.state != ALMA_SPINNER_OPEN) return;
    s_panel = lv_obj_create(s_face);
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, PANEL_W, PANEL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, -10);  // top clear of status/mic, bottom clear of the care row
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_TRANSP, 0);  // Alma shows through around the spinner
    lv_obj_add_event_cb(s_panel, on_panel_touch, LV_EVENT_ALL, NULL);
    // Three lobes, light blue like Alma, with a pale rim.
    s_lobe[0] = lobe(s_panel, 0x5CC8F0);
    s_lobe[1] = lobe(s_panel, 0x7FD4F5);
    s_lobe[2] = lobe(s_panel, 0x4AB8E0);
    // Hub: dark, with a pink bow nod — her bow, on the toy.
    s_hub = lv_obj_create(s_panel);
    lv_obj_set_size(s_hub, HUB_D, HUB_D);
    lv_obj_set_style_radius(s_hub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_hub, lv_color_hex(0x2A3550), 0);
    lv_obj_set_style_bg_opa(s_hub, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_hub, 3, 0);
    lv_obj_set_style_border_color(s_hub, lv_color_hex(0xD8E4FF), 0);
    lv_obj_align(s_hub, LV_ALIGN_TOP_LEFT, HUB_X - HUB_D / 2, HUB_Y - HUB_D / 2);
    lv_obj_remove_flag(s_hub, LV_OBJ_FLAG_CLICKABLE);
    s_bow = lv_obj_create(s_panel);
    lv_obj_set_size(s_bow, 16, 12);
    lv_obj_set_style_radius(s_bow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_bow, lv_color_hex(0xF0A8C8), 0);
    lv_obj_set_style_bg_opa(s_bow, LV_OPA_COVER, 0);
    lv_obj_align(s_bow, LV_ALIGN_TOP_LEFT, HUB_X - 8, HUB_Y - HUB_D / 2 - 8);
    lv_obj_remove_flag(s_bow, LV_OBJ_FLAG_CLICKABLE);
    // X to leave, top-right of the panel.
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
    s_rpm_lbl = pill_label(s_panel, "flick to spin", 248);
    s_best_lbl = pill_label(s_panel, "", 278);
    s_hint_lbl = pill_label(s_panel, "hold Alma's face to play again later", 308);
    show_best();
    place_lobes();
    s_last_activity_ms = esp_timer_get_time() / 1000;
    s_last_tick_ms = 0;
    s_timer = lv_timer_create(step_cb, STEP_MS, NULL);
    ESP_LOGI(TAG, "game open, best %u RPM", (unsigned)s_sp.best_rpm);
    // A console =spin: asked for a fling before the panel existed.
    if (s_pending_fling_rpm >= 0) {
        int rpm = s_pending_fling_rpm;
        s_pending_fling_rpm = -1;
        alma_spinner_fling(&s_sp, (double)rpm * 2.0 * M_PI / 60.0);
    }
}

// Runs on the LVGL task: tear the panel down. (Called via lv_async_call
// from close_ui, so close_ui is safe from any task.)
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
        s_lobe[0] = s_lobe[1] = s_lobe[2] = NULL;
        s_hub = NULL;
        s_bow = NULL;
        s_rpm_lbl = s_best_lbl = s_hint_lbl = NULL;
    }
    s_press_down = false;
    ESP_LOGI(TAG, "game closed");
}

bool alma_spinner_open_ui(void)
{
    if (!s_face) return false;
    alma_settings_t s = alma_settings_get();
    if (!s.spinner_on) return false;   // game turned off in the portal
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (v.sleeping) return false;      // she is asleep: no games
    if (alma_pomodoro_is_open()) return false;  // the timer panel owns the face
    if (alma_learn_is_open()) return false;     // the Learn English panel owns the face
    if (!alma_spinner_open(&s_sp)) return false;
    lv_async_call(open_async_cb, NULL);   // panel built on the LVGL task
    return true;
}

void alma_spinner_close_ui(void)
{
    if (!alma_spinner_close(&s_sp)) return;   // state flips at once
    lv_async_call(close_async_cb, NULL);      // panel deleted on the LVGL task
}

bool alma_spinner_is_open(void)
{
    return s_sp.state != ALMA_SPINNER_CLOSED;
}

uint32_t alma_spinner_best_rpm(void)
{
    return s_sp.best_rpm;
}

void alma_spinner_set_face(void *face)
{
    s_face = (lv_obj_t *)face;
}

void alma_spinner_init(void)
{
    nvs_flash_init();   // idempotent; settings/pet do the same
    uint32_t best = 0;
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READONLY, &h) == ESP_OK) {
        (void)nvs_get_u32(h, "spin_best", &best);
        nvs_close(h);
    }
    alma_spinner_init_state(&s_sp, best);
    s_pending_fling_rpm = -1;
    ESP_LOGI(TAG, "ready: best %u RPM", (unsigned)best);
}

bool alma_spinner_console(const char *line)
{
    static const char P[] = "alma_spinner";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=open")) {
        alma_spinner_open_ui();
    } else if (!strcmp(a, "=close")) {
        alma_spinner_close_ui();
    } else if (!strncmp(a, "=spin:", 6)) {
        // Test: fling at this RPM (0..1719). Opens the game if closed;
        // the fling is applied once the panel exists (open is async).
        int rpm = atoi(a + 6);
        if (rpm < 0) rpm = 0;
        if (rpm > alma_spinner_rpm(ALMA_SPINNER_MAX_RAD_S)) rpm = alma_spinner_rpm(ALMA_SPINNER_MAX_RAD_S);
        if (s_sp.state == ALMA_SPINNER_CLOSED) {
            s_pending_fling_rpm = rpm;
            alma_spinner_open_ui();
        } else {
            alma_spinner_fling(&s_sp, (double)rpm * 2.0 * M_PI / 60.0);
        }
    } else if (!strcmp(a, "=reset-best")) {
        s_sp.best_rpm = 0;
        save_best();
    } else if (strcmp(a, "?") != 0) {
        return false;
    }
    printf("@alma_spinner state=%s rpm=%d best=%u spins=%u sound=%s game=%s\n",
           alma_spinner_state_name(s_sp.state), alma_spinner_rpm(s_sp.omega),
           (unsigned)s_sp.best_rpm, (unsigned)s_sp.spins,
           alma_settings_get().spinner_sound ? "on" : "off",
           alma_settings_get().spinner_on ? "on" : "off");
    fflush(stdout);
    return true;
}
#endif /* ALMA_SPINNER_HOST_TEST */
