// Alma battery: AXP2101 readings, low-battery behaviour, runtime estimates.
//
// What the hardware actually gives us (verified against the pinned SDK,
// vendor/muse-gadget-sdk/esp32/components/muse/muse_pmu.c + muse_state.h):
// the SDK's input task already reads the AXP2101 every ~2 s and publishes
// muse_state_power(): battery_pct (-1 = no battery connected), battery_mv
// (0 = cannot measure), charging, charge_done, usb. This module only reads
// that published state — it never touches the PMU registers itself, so it
// cannot fight the SDK's own battery meter.
//
// Thresholds follow the SDK's own battery policy
// (muse_battery_policy.h): warn at 15 %, a "Battery low" toast at 10 %,
// clean shutdown at the board's shutdown voltage. The s3-18 board did NOT
// set battery_shutdown_mv (0 = no automatic shutdown), so the patch also
// sets it to 3300 mV — the same value as the other Waveshare AMOLED boards
// (C6 1.8", 1.75C). 3300 mV is well above the AXP2101/cell protection
// cut-out (~3.0 V), so the board powers itself off cleanly instead of
// browning out mid-write.
//
// Behaviour (only ever on battery — never on USB power):
//   pct <= 15%  WARN:    battery icon/warning in alma.status + on-screen hint.
//   pct <= 10%  LOW:     warn, then put Alma to sleep (pet sleep + screen
//                        dark, i.e. the SDK's light sleep) to stretch the
//                        remaining charge. She can still be woken by touch.
//   mV <= 3300  CRITICAL: sustained for 5 consecutive readings (a speaker or
//                        radio burst dips the cell for a moment; the SDK
//                        uses the same 5-reading rule), then save state and
//                        power off cleanly through the SDK. A pct-only
//                        fallback (pct <= 5 % with no voltage reading) also
//                        counts, sustained the same way.
//   No battery (pct -1, mv 0 — the state today, and the state on USB power):
//   every reading reports "none" and nothing happens. The code must never
//   assume a cell is connected.
//
// Runtime numbers are estimates, not measurements: no discharge measurement
// on the real board exists yet. Usable capacity is taken as 80 % of rated
// (the usual LiPo reserve). Currents are the 2026-12-08 research figures:
// idle dark ~75-85 mA, mostly idle ~100 mA, active companion ~150 mA,
// talking / bright UI ~200 mA. At 150 mA a 1200 mAh cell is ~6.4 h, a
// 1000 mAh cell ~5.3 h; at 200 mA they are ~4.8 h and ~4.0 h. The real
// numbers need a USB power-meter / PPK2 measurement on the board (see
// docs/alma-foundations.md); until then these are planning figures only.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_BATT_WARN_PCT 15     // SDK MUSE_BATTERY_WARN_PCT
#define ALMA_BATT_LOW_PCT 10      // SDK MUSE_BATTERY_TOAST_PCT
#define ALMA_BATT_CRIT_PCT 5      // pct-only fallback, only when mv is unreadable
#define ALMA_BATT_CRIT_MV 3300    // board shutdown voltage (s3-18, patched in)
#define ALMA_BATT_CRIT_READINGS 5 // consecutive readings, as the SDK does
#define ALMA_BATT_HYSTERESIS_PCT 2
#define ALMA_BATT_USABLE_FRACTION 0.8f

typedef enum {
    ALMA_BATT_NONE,       // no battery connected (or not measurable)
    ALMA_BATT_OK,
    ALMA_BATT_WARN,       // <= 15 %
    ALMA_BATT_LOW,        // <= 10 %: sleep to stretch the charge
    ALMA_BATT_CRITICAL,   // at/below shutdown voltage, sustained: power off
} alma_batt_level_t;

typedef struct {
    int pct;          // -1 = no battery / unknown
    int mv;           // 0 = not measured
    bool charging;
    bool usb;
    bool charge_done;
} alma_batt_reading_t;

typedef struct {
    alma_batt_level_t level;
    int low_readings;   // consecutive readings at/below the critical voltage
    bool toasted;       // the 10 % warning was shown since the last charge
} alma_batt_state_t;

// Everything alma.status / the face shows about the battery.
typedef struct {
    bool present;
    int pct;            // -1 if unknown
    int mv;             // 0 if unknown
    bool charging;
    bool usb;
    bool charge_done;
    alma_batt_level_t level;
} alma_batt_view_t;

const char *alma_batt_level_name(alma_batt_level_t level);
bool alma_batt_present(const alma_batt_reading_t *r);
// Rough percentage from voltage alone (3300 mV -> 0 %, 4200 mV -> 100 %),
// for when the AXP2101 fuel gauge gives no percentage but the voltage
// reads. A rough fallback only: the gauge percentage is preferred whenever
// it exists. Returns -1 when mv <= 0.
int alma_batt_pct_from_mv(int mv);
// One reading. Returns the level now. Callers act on a CHANGE of level
// (warn once, sleep once, power off once). Never powers anything off by
// itself: the ESP part of this module turns a CRITICAL transition into a
// clean power-off, and only when the reading says "on battery".
alma_batt_level_t alma_batt_step(alma_batt_state_t *s, const alma_batt_reading_t *r);
// Estimated hours left at a steady current draw, from the remaining usable
// capacity. capacity_mah is the cell's rated capacity (e.g. 1200), current_ma
// the draw (e.g. 150). Returns -1 when the inputs cannot give an answer
// (no battery, unknown percentage, current <= 0).
double alma_batt_runtime_hours(int pct, int capacity_mah, int current_ma);

#ifndef ALMA_BATTERY_HOST_TEST
// ESP-IDF part: polls muse_state_power() and acts on level changes.
// Init starts a 10 s timer; safe to call with no battery fitted.
void alma_battery_init(void);
// Latest reading, for alma.status / the face. Always fills *v.
void alma_battery_get(alma_batt_view_t *v);
// Serial console: ">alma_battery?" prints the reading; true if handled.
bool alma_battery_console(const char *line);
#endif
