// Alma sleep mode: light sleep, not deep sleep.
//
// Decision (checked against the pinned SDK, 2026-12-09): Alma sleeps LIGHT.
// The SDK already has the whole mechanism — muse_state_set_asleep() darkens
// the screen (panel_sleep + brightness 0, muse_ui.c), and, only on battery,
// the input task then pauses the display and lets the CPU drop to the
// crystal clock and light-sleep between polls (muse_input.c update_power(),
// CONFIG_PM_ENABLE is on for this board). Wi-Fi naps after 2 min of that
// (WIFI_NAP_MS) and rejoins on wake. Nothing about that needs new code; this
// module is the Alma layer on top of it: one call that puts the pet to sleep
// AND the screen dark, one call that wakes both, and wake-on-pickup.
//
// Deliberately NOT deep sleep (esp_deep_sleep_start): it would lose RAM
// state, drop Wi-Fi and the Muse session, and need a full reboot to come
// back — which would also break the OTA 5-minute "reach Muse to stay valid"
// window. It would also need a hardware wake source, and the one candidate
// (the QMI8658 interrupt pin) is not verified to be wired to an ESP32 GPIO
// on this board: the SDK's QMI8658 driver explicitly disables interrupt
// routing and polls the status register instead ("Disable data-ready
// interrupt routing: this version polls status", qmi8658_motion.c). So
// wake-on-pickup is POLL-based, in the existing 10 Hz handle task: when the
// screen is dark, a sudden change in the gravity vector bigger than the
// sensitivity threshold wakes the screen. The CPU light-sleeps between
// polls, so polling at 10 Hz costs far less than keeping the screen lit.
//
// What wakes her, in summary:
//   - touch / BOOT / PWR button: the SDK already wakes the screen on these
//     (muse_ui.c / muse_input.c); a tap on Alma also wakes the pet
//     (alma_pet_pet() wakes a sleeping pet).
//   - pickup (IMU): this module, via alma_handle.c's poll loop.
//   - a voice reply arriving: the SDK flashes/wakes the screen itself.
//   - remote console alma_pet=wake / alma_sleep=wake, and the portal's
//     "Wake" button.
// What does NOT wake the pet: the screen darkening on its own after the
// SDK's idle timeout (muse_settings_sleep_s, default 120 s) — screen sleep
// is not pet sleep. Pet sleep always darkens the screen; screen sleep never
// puts the pet to sleep.
//
// Needs while asleep: the pet minute-tick keeps running (esp_timer), but
// the sleeping rates already apply (hunger -0.05/min asleep vs -0.20 awake,
// energy +1.0/min), and age_min keeps counting — it is powered-on time, and
// light sleep is still powered on. Nothing decays while unplugged with no
// battery, because the board is off then, not asleep.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_SLEEP_PICKUP_DEFAULT_MG 350   // sudden gravity-vector change that counts as a pickup
#define ALMA_SLEEP_PICKUP_MIN_MG 100
#define ALMA_SLEEP_PICKUP_MAX_MG 1000

// Pure classifier, host-tested: did the gravity vector just jump by more
// than threshold_mg? d* are the per-axis changes in milli-g since the last
// settled sample. Uses squared magnitudes (no sqrt on the hot path).
bool alma_sleep_pickup(int16_t dx, int16_t dy, int16_t dz, int threshold_mg);

#ifndef ALMA_SLEEP_HOST_TEST
// ESP-IDF part.
// Puts the pet to sleep AND the screen dark (SDK light sleep on battery).
// Safe to call when already asleep; reason is only logged.
void alma_sleep_enter(const char *reason);
// Wakes the screen and the pet. Safe to call when already awake.
void alma_sleep_wake(const char *reason);
// Screen dark right now (SDK state), whether or not the pet is asleep.
bool alma_sleep_screen_dark(void);
// Wake-on-pickup check for the handle task: call with the latest accel
// sample (milli-g) and the current time in ms. Returns true when a pickup
// was detected and the wake was performed. The sensitivity comes from
// settings (alma_settings_get().imu_wake_mg); pass the threshold explicitly
// so the pure decision stays testable from the caller side too.
bool alma_sleep_pickup_tick(int16_t x, int16_t y, int16_t z, uint32_t now_ms);
// Serial console: ">alma_sleep?" status, ">alma_sleep=sleep|wake".
bool alma_sleep_console(const char *line);
#endif
