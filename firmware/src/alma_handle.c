// Alma reacts to handling: flip to tumble, surprise on plug-in.
//
// HOW IT WORKS
// - Flip: the board's QMI8658 IMU is read at 10 Hz in this module's own
//   low-priority task (never on the voice/UI path; one short I2C read per
//   poll). The SDK already ships a tested QMI8658 driver
//   (boards/qmi8658_motion.c, checked against Waveshare's SensorLib
//   examples: 0x6b, WHO_AM_I 5, +/-2 g, 21 Hz) — the patch wires it into
//   the s3-18 board as muse_board->motion_enable/motion_read. The SDK's
//   lift-wake / face-down-quiet gesture machinery (CONFIG_MUSE_MOTION_
//   GESTURES, 1.75C-only) stays OFF: this module owns the IMU, nothing
//   else on this board does.
// - Plug-in: muse_state_power().usb, the AXP2101 VBUS flag (REG_STATUS1
//   bit 5), refreshed by the SDK input task every ~2 s. A false->true
//   transition (debounced over 2 polls) fires the surprise. With no
//   battery fitted, plugging in IS power-on, so the surprise also plays
//   once ~3 s after boot, when the face is up.
//
// AXIS NOTE — the classifier below uses the SDK's convention (sensor
// frame: +Y up the display's long axis, +Z out of the face; at rest the
// accelerometer reads ~+1000 mg along "up"). If >alma_handle=probe on the
// real board shows the s3-18's chip mounted rotated (e.g. upright reads
// y ~ -1000), flip the sign in alma_handle_upside_down() — that one
// function is the only place the axis convention lives.
//
// TUMBLE: upside-down (gravity along -Y, dominant axis) sustained 0.5 s,
// with |a| in 0.75–1.25 g so a shake / free-fall / throw never triggers
// it. Fires the avatar's 2.5 s tumble (muse_pixel.c) and +happiness like
// a pet. 10 s cooldown, and it cannot refire until the board is righted.
// PLUG: 2.5 s surprise (star eyes, grin, hops, sparkles). Once per boot
// and once per plug transition; never repeats while USB stays in, never
// blocks boot, and never touches the OTA path (a new image still has its
// 5-minute window to reach Muse's authenticated connection).
#include "alma_handle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alma_pet.h"
#include "alma_sleep.h"

#ifndef ALMA_HANDLE_HOST_TEST
#include "alma_ui.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "muse_board.h"
#include "muse_state.h"
static const char *TAG = "alma.handle";
#endif

/* The avatar provides these once the handling reactions exist; weak so a
 * build without them still links (and the host test links without them). */
extern void alma_avatar_tumble(void) __attribute__((weak));
extern void alma_avatar_plug(void) __attribute__((weak));
extern void alma_avatar_shake(void) __attribute__((weak));
extern void alma_avatar_cheer(int kind) __attribute__((weak));

#define POLL_MS 100
#define UPSIDE_HOLD 4        // 4 filtered polls: ~0.5 s upside-down incl. filter lag
#define RIGHTED_HOLD 5       // 5 polls righted before re-arming
#define COOLDOWN_MS 10000
#define BOOT_PLUG_DELAY_MS 3000
#define TUMBLE_SECS 2.5f
#define PLUG_SECS 2.5f
#define ALMA_PICKUP_GREET_AFTER_S (20 * 60)   // left alone this long before a pickup earns a hello

/* ---------------------------------------------------------------------------
 * Pure logic (host-tested).
 * ------------------------------------------------------------------------- */

// Magnitude in milli-g, squared (avoids a sqrt on the hot path).
static int64_t mag_sq(int16_t x, int16_t y, int16_t z)
{
    return (int64_t)x * x + (int64_t)y * y + (int64_t)z * z;
}

bool alma_handle_upside_down(int16_t x, int16_t y, int16_t z)
{
    int64_t m2 = mag_sq(x, y, z);
    if (m2 < (int64_t)750 * 750 || m2 > (int64_t)1250 * 1250) return false;  // shaking / falling: not a pose
    int16_t ay = y < 0 ? (int16_t)-y : y;
    int16_t ax = x < 0 ? (int16_t)-x : x;
    int16_t az = z < 0 ? (int16_t)-z : z;
    // Gravity along -Y, and Y strictly the dominant axis: the top of the
    // display is at 6 o'clock (flipped over), not merely tilted or face down.
    return y < -700 && ay > ax && ay > az;
}

alma_handle_event_t alma_handle_step(alma_handle_state_t *s, int16_t x, int16_t y, int16_t z,
                                     bool usb, uint32_t now_ms)
{
    // Low-pass the gravity vector, normalised to ~1000 mg (the SDK's
    // motion core does the same: translation alone must not fake a pose).
    int64_t m2 = mag_sq(x, y, z);
    if (m2 >= (int64_t)750 * 750 && m2 <= (int64_t)1250 * 1250) {
        // Integer sqrt of m2 (m2 is gated to 750^2..1250^2, so the root is
        // 750..1250: Newton from 1000 converges in a few iterations).
        int64_t r = 1000;
        for (int i = 0; i < 6; i++) r = (r + m2 / r) / 2;
        int64_t mag = r;
        int16_t nx = (int16_t)(x * 1000 / mag), ny = (int16_t)(y * 1000 / mag),
                nz = (int16_t)(z * 1000 / mag);
        if (!s->filter_valid) {
            s->fx = nx; s->fy = ny; s->fz = nz; s->filter_valid = true;
        } else {
            s->fx = (int16_t)((s->fx + 2 * nx) / 3);
            s->fy = (int16_t)((s->fy + 2 * ny) / 3);
            s->fz = (int16_t)((s->fz + 2 * nz) / 3);
        }
    }
    bool upside = s->filter_valid && alma_handle_upside_down(s->fx, s->fy, s->fz);
    if (upside) {
        s->upside_n++;
        s->upright_n = 0;
    } else {
        s->upright_n++;
        s->upside_n = 0;
    }
    if (s->upright_n >= RIGHTED_HOLD) s->armed = true;

    // Once-per-boot plug surprise: USB is the only power (no battery), so
    // boot == plug-in. Fires ~3 s in, when the face is already up.
    if (!s->boot_plug_done && (uint32_t)(now_ms - s->boot_ms) >= BOOT_PLUG_DELAY_MS) {
        s->boot_plug_done = true;
        s->last_plug_ms = now_ms;
        return ALMA_HANDLE_PLUG;
    }
    // USB plug transition, debounced: a new value must be seen on 2
    // consecutive polls before it counts (power state refreshes every
    // ~2 s, so this is really a 2-reading debounce, not 200 ms).
    if (!s->usb_seen) {
        s->usb_seen = true; s->usb_prev = usb; s->usb_n = 0;
    } else if (usb == s->usb_prev) {
        s->usb_n = 0;
    } else if (++s->usb_n >= 2) {
        s->usb_prev = usb; s->usb_n = 0;
        if (usb && (uint32_t)(now_ms - s->last_plug_ms) >= COOLDOWN_MS) {
            s->last_plug_ms = now_ms;
            return ALMA_HANDLE_PLUG;
        }
    }

    if (upside && s->armed && s->upside_n >= UPSIDE_HOLD &&
        (uint32_t)(now_ms - s->last_tumble_ms) >= COOLDOWN_MS) {
        s->last_tumble_ms = now_ms;
        s->armed = false;
        s->upside_n = 0;
        s->viol = 0;
        s->ref_valid = false;
        return ALMA_HANDLE_TUMBLE;
    }

    // --- shake and pickup: need a real sample (an all-zero vector means no IMU) ---
    if (x == 0 && y == 0 && z == 0) return ALMA_HANDLE_NONE;
    int64_t jerk2 = 0;
    if (s->prev_valid) {
        int64_t dx = x - s->px, dy = y - s->py, dz = z - s->pz;
        jerk2 = dx * dx + dy * dy + dz * dz;
    }
    s->px = x; s->py = y; s->pz = z;
    bool had_prev = s->prev_valid;
    s->prev_valid = true;
    if (!had_prev) return ALMA_HANDLE_NONE;

    // Hard shake: 4 violent jumps within the last 10 polls. Ignored for a
    // few seconds after a tumble (a flip is violent too).
    bool violent = jerk2 >= (int64_t)ALMA_SHAKE_JERK_MG * ALMA_SHAKE_JERK_MG;
    s->viol = (uint16_t)(((s->viol << 1) | (violent ? 1u : 0u)) & 0x3FFu);
    if (__builtin_popcount(s->viol) >= ALMA_SHAKE_COUNT &&
        (s->last_shake_ms == 0 || (uint32_t)(now_ms - s->last_shake_ms) >= ALMA_SHAKE_COOLDOWN_MS) &&
        (uint32_t)(now_ms - s->last_tumble_ms) >= 3000) {
        s->last_shake_ms = now_ms;
        s->viol = 0;
        s->ref_valid = false;
        s->still_n = 0;
        return ALMA_HANDLE_SHAKE;
    }

    // Pickup: she has been sitting still (resting vector trusted after 2 s
    // of calm), then the vector moves 300 mg or more away from it. The
    // reference follows slow drift while she is still, so a slow tilt is
    // not a pickup.
    bool calm = jerk2 < (int64_t)80 * 80;
    if (calm) {
        if (s->still_n < 1000) s->still_n++;
        if (s->still_n >= ALMA_PICKUP_SETTLE_POLLS) {
            s->rx = x; s->ry = y; s->rz = z; s->ref_valid = true;
        }
    } else {
        s->still_n = 0;
    }
    if (s->ref_valid) {
        int64_t dx = x - s->rx, dy = y - s->ry, dz = z - s->rz;
        if (dx * dx + dy * dy + dz * dz >= (int64_t)ALMA_PICKUP_DELTA_MG * ALMA_PICKUP_DELTA_MG &&
            (s->last_pickup_ms == 0 || (uint32_t)(now_ms - s->last_pickup_ms) >= ALMA_PICKUP_COOLDOWN_MS)) {
            s->last_pickup_ms = now_ms;
            s->ref_valid = false;
            s->still_n = 0;
            return ALMA_HANDLE_PICKUP;
        }
    }
    return ALMA_HANDLE_NONE;
}

#ifndef ALMA_HANDLE_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF: 10 Hz poll task. Owns the IMU; nothing else on this board does.
 * ------------------------------------------------------------------------- */

static alma_handle_state_t s_st;
static bool s_imu_ok;
static int16_t s_last_ax, s_last_ay, s_last_az;
static bool s_have_sample;

static void handle_task(void *arg)
{
    (void)arg;
    const muse_board_t *board = muse_board_get();
    if (board && board->motion_enable) {
        s_imu_ok = board->motion_enable(true) == ESP_OK;
        if (!s_imu_ok) ESP_LOGW(TAG, "IMU enable failed; flip-to-tumble unavailable");
    } else {
        ESP_LOGW(TAG, "no motion driver on this board; flip-to-tumble unavailable");
    }
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        int16_t ax = 0, ay = 0, az = 0;
        bool have_accel = false;
        if (s_imu_ok && board && board->motion_read) {
            muse_motion_sample_t a;
            esp_err_t err = board->motion_read(&a);
            if (err == ESP_OK) {
                ax = a.x; ay = a.y; az = a.z;
                have_accel = true;
                s_last_ax = ax; s_last_ay = ay; s_last_az = az; s_have_sample = true;
            }
            // ESP_ERR_NOT_FINISHED (no new sample yet): reuse the last one.
        }
        if (!have_accel && s_have_sample) {
            ax = s_last_ax; ay = s_last_ay; az = s_last_az; have_accel = true;
        }
        // No accel at all (IMU absent): feed zeros so the USB / boot-plug
        // logic below still runs — the classifier ignores a zero vector.
        (void)have_accel;
        // Wake-on-pickup: only on a real accel sample, never on the
        // zero-vector fallback (a jump from (0,0,0) to upright would fake
        // a pickup). While awake it just refreshes its reference vector.
        if (have_accel) alma_sleep_pickup_tick(ax, ay, az, now_ms);
        bool usb = muse_state_power().usb;
        // While the board is asleep the face is off: do not tumble in the dark.
        alma_handle_event_t ev = alma_handle_step(&s_st, ax, ay, az, usb, now_ms);
        if (ev == ALMA_HANDLE_TUMBLE && !muse_state_asleep()) {
            ESP_LOGI(TAG, "flip -> tumble (accel %d,%d,%d mg)", ax, ay, az);
            if (alma_avatar_tumble) alma_avatar_tumble();
            alma_pet_pet();   // +happiness, like being petted
        } else if (ev == ALMA_HANDLE_SHAKE) {
            // Shaken hard: dizzy and grumbly (milder cousin of the tumble). No
            // penalty to her needs; it only counts as being handled.
            alma_pet_note_interaction();
            if (!muse_state_asleep()) {
                ESP_LOGI(TAG, "hard shake -> dizzy grumble");
                if (alma_avatar_shake) alma_avatar_shake();
                alma_ui_show_line("Hmph! Easy, easy!", 3);
            }
        } else if (ev == ALMA_HANDLE_PICKUP) {
            // Picked up. If she had been left alone a while, say hello with a
            // hop. (If she was lonely, note_interaction does the happier
            // "missed you" welcome itself.) While the screen is dark the
            // wake ritual greets her instead.
            float alone = alma_pet_alone_secs();
            bool lonely_greeted = alma_pet_note_interaction();
            if (!muse_state_asleep() && !lonely_greeted && alone >= ALMA_PICKUP_GREET_AFTER_S) {
                ESP_LOGI(TAG, "picked up after %.0f min -> hello", alone / 60.0f);
                if (alma_avatar_cheer) alma_avatar_cheer(0);
                alma_ui_show_line("Hi! You're back!", 3);
            }
        } else if (ev == ALMA_HANDLE_PLUG) {
            ESP_LOGI(TAG, "USB plug-in -> surprise");
            if (alma_avatar_plug) alma_avatar_plug();
            muse_state_make_happy();
        }
    }
}

void alma_handle_init(void)
{
    memset(&s_st, 0, sizeof(s_st));
    s_st.armed = true;
    s_st.boot_ms = (uint32_t)(esp_timer_get_time() / 1000);
    s_st.last_tumble_ms = (uint32_t)-COOLDOWN_MS;   // first tumble needs no wait
    s_st.last_plug_ms = (uint32_t)-COOLDOWN_MS;
    if (xTaskCreate(handle_task, "alma_handle", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "could not start poll task; handling reactions unavailable");
    }
    ESP_LOGI(TAG, "ready: flip to tumble, surprise on plug-in (IMU 10 Hz)");
}

bool alma_handle_console(const char *line)
{
    static const char P[] = "alma_handle";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=tumble")) {
        if (alma_avatar_tumble) alma_avatar_tumble();
        alma_pet_pet();
        printf("@alma_handle tumble (test trigger)\n");
    } else if (!strcmp(a, "=plug")) {
        if (alma_avatar_plug) alma_avatar_plug();
        muse_state_make_happy();
        printf("@alma_handle plug (test trigger)\n");
    } else if (!strcmp(a, "=shake")) {
        if (alma_avatar_shake) alma_avatar_shake();
        alma_ui_show_line("Hmph! Easy, easy!", 3);
        printf("@alma_handle shake (test trigger)\n");
    } else if (!strcmp(a, "=hello")) {
        if (alma_avatar_cheer) alma_avatar_cheer(0);
        alma_ui_show_line("Hi! You're back!", 3);
        printf("@alma_handle hello (test trigger)\n");
    } else if (!strcmp(a, "=probe")) {
        printf("@alma_handle imu_ok=%d last_accel_mg=[%d,%d,%d] usb=%d armed=%d upside_n=%d\n",
               s_imu_ok, s_last_ax, s_last_ay, s_last_az,
               muse_state_power().usb, s_st.armed, s_st.upside_n);
    } else if (strcmp(a, "?") != 0) {
        return false;
    } else {
        printf("@alma_handle imu_ok=%d usb=%d armed=%d upside_n=%d\n",
               s_imu_ok, muse_state_power().usb, s_st.armed, s_st.upside_n);
    }
    fflush(stdout);
    return true;
}
#endif /* ALMA_HANDLE_HOST_TEST */
