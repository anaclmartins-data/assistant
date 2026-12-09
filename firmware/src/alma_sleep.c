// Alma sleep mode. Pure classifier at the top (host-tested), ESP glue below.
#include "alma_sleep.h"

#include <stdio.h>
#include <string.h>

bool alma_sleep_pickup(int16_t dx, int16_t dy, int16_t dz, int threshold_mg)
{
    if (threshold_mg <= 0) return false;
    int32_t t = threshold_mg;
    int64_t m2 = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
    return m2 > (int64_t)t * t;
}

#ifndef ALMA_SLEEP_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue. Pet sleep and screen sleep are kept in sync here, and only
 * here: alma_pet_set_sleeping() is the single place that flips the pet
 * flag, and it also flips the SDK screen flag to match. Screen sleep on
 * its own (the SDK idle timeout) never touches the pet flag.
 * ------------------------------------------------------------------------- */
#include "alma_pet.h"
#include "alma_ritual.h"
#include "alma_settings.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "muse_state.h"

static const char *TAG = "alma.sleep";
// Last settled gravity vector, for pickup detection. Updated only while the
// screen is dark; while awake the handle task's flip classifier owns the IMU.
static int16_t s_last_x, s_last_y, s_last_z;
static bool s_have_last;
static uint32_t s_last_pickup_ms;

void alma_sleep_enter(const char *reason)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (!v.sleeping) alma_pet_set_sleeping(true);
    if (!muse_state_asleep()) muse_state_set_asleep(true);
    ESP_LOGI(TAG, "sleep (%s)", reason ? reason : "?");
}

void alma_sleep_wake(const char *reason)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    if (v.sleeping) alma_pet_set_sleeping(false);
    if (muse_state_asleep()) muse_state_set_asleep(false);
    ESP_LOGI(TAG, "wake (%s)", reason ? reason : "?");
}

bool alma_sleep_screen_dark(void)
{
    return muse_state_asleep();
}

bool alma_sleep_pickup_tick(int16_t x, int16_t y, int16_t z, uint32_t now_ms)
{
    if (!muse_state_asleep()) {
        // Awake: keep the reference fresh so the first dark sample is not
        // mistaken for a jump.
        s_last_x = x; s_last_y = y; s_last_z = z; s_have_last = true;
        return false;
    }
    if (!s_have_last) {
        s_last_x = x; s_last_y = y; s_last_z = z; s_have_last = true;
        return false;
    }
    alma_settings_t st = alma_settings_get();
    int threshold = st.imu_wake_mg;
    int16_t dx = (int16_t)(x - s_last_x), dy = (int16_t)(y - s_last_y), dz = (int16_t)(z - s_last_z);
    // Settle the reference on every poll: a slow tilt is not a pickup, a
    // sudden lift is. Only a jump counts, and only once per second.
    s_last_x = x; s_last_y = y; s_last_z = z;
    if ((uint32_t)(now_ms - s_last_pickup_ms) < 1000) return false;
    if (!alma_sleep_pickup(dx, dy, dz, threshold)) return false;
    s_last_pickup_ms = now_ms;
    ESP_LOGI(TAG, "pickup (delta %d,%d,%d mg, threshold %d mg)", dx, dy, dz, threshold);
    // The ritual decides what a pickup means: outside quiet hours it
    // wakes her with a greeting; at night it only lights the screen
    // (the pet stays asleep) — the same rule as before, now in one place.
    // A pickup during the goodnight wind-down cancels it instead.
    if (alma_ritual_winding_down()) {
        alma_ritual_skip();
        return true;
    }
    alma_ritual_wake("pickup");
    return true;
}

bool alma_sleep_console(const char *line)
{
    static const char P[] = "alma_sleep";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    // Sleep/wake go through the ritual (goodnight wind-down / morning
    // greeting), exactly like the tap and button paths. Low-battery sleep
    // still bypasses it — see alma_battery.c.
    if (!strcmp(a, "=sleep")) alma_ritual_goodnight("console");
    else if (!strcmp(a, "=wake")) alma_ritual_wake("console");
    else if (strcmp(a, "?") != 0) return false;
    alma_pet_view_t v;
    alma_pet_get(&v);
    printf("@alma_sleep pet_sleeping=%d screen_dark=%d quiet=%d pickup_threshold_mg=%d\n",
           v.sleeping, muse_state_asleep(), alma_pet_quiet_hours(),
           alma_settings_get().imu_wake_mg);
    fflush(stdout);
    return true;
}
#endif /* ALMA_SLEEP_HOST_TEST */
