// Alma reacts to handling: flip to tumble, surprise on plug-in (Muse Charm parity).
//
// Flip: the QMI8658 IMU (same chip as the 1.75C, same SDK driver — see the
// patch, which wires the SDK's boards/qmi8658_motion.c into the s3-18 board;
// the SDK's lift-wake/face-down-quiet gesture machinery stays OFF, this
// module reads the accelerometer itself at 10 Hz in its own task).
// Plug-in: the AXP2101's VBUS flag via muse_state_power().usb, refreshed by
// the SDK input task every ~2 s. With no battery fitted, plug-in IS boot, so
// the surprise also plays once shortly after boot (see alma_handle.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

void alma_handle_init(void);   // start the 10 Hz poll task; no-op if the IMU is absent
bool alma_handle_console(const char *line); // >alma_handle? | =tumble | =plug | =probe

// Pure logic, host-testable (tests/alma_handle_test.c). All times in ms.
typedef enum { ALMA_HANDLE_NONE, ALMA_HANDLE_TUMBLE, ALMA_HANDLE_PLUG, ALMA_HANDLE_SHAKE, ALMA_HANDLE_PICKUP } alma_handle_event_t;
typedef struct {
    int16_t fx, fy, fz;      // low-pass-filtered gravity, milli-g, normalised to ~1000
    bool filter_valid;
    int upside_n;            // consecutive upside-down classifications
    int upright_n;           // consecutive not-upside-down classifications
    bool armed;              // true once the board has been righted after a tumble
    uint32_t last_tumble_ms;
    uint32_t last_plug_ms;
    bool usb_seen;           // a stable USB state has been observed once
    bool usb_prev;           // last stable USB state
    int usb_n;               // consecutive polls agreeing with the current usb value
    bool boot_plug_done;     // the once-per-boot plug surprise has fired
    uint32_t boot_ms;        // when alma_handle_init ran (ms since boot)
    // Shake: a hard shake = several violent poll-to-poll jumps inside one second.
    int16_t px, py, pz;      // previous raw sample (for the jump size)
    bool prev_valid;
    uint16_t viol;           // last 10 polls, bit set = a violent jump
    uint32_t last_shake_ms;  // 0 = never
    // Pickup: a big move away from the settled resting vector.
    int16_t rx, ry, rz;      // resting reference, updated while she sits still
    bool ref_valid;
    int still_n;             // consecutive calm polls
    uint32_t last_pickup_ms; // 0 = never
} alma_handle_state_t;

// One raw accelerometer sample (milli-g, sensor frame: +Z out of the face,
// +Y up the display's long axis — the SDK's convention; see the note in
// alma_handle.c if on-device probing shows the s3-18 chip mounted rotated).
bool alma_handle_upside_down(int16_t x, int16_t y, int16_t z);
// Tunables (milli-g / ms). First-guess values: they have NOT been measured on the
// real board yet (see docs/alma-handling-moods.md); adjust here, nowhere else.
#define ALMA_SHAKE_JERK_MG 900        // one poll-to-poll change this big counts as violent
#define ALMA_SHAKE_COUNT 4            // ...this many in the last 10 polls (1 s) is a hard shake
#define ALMA_SHAKE_COOLDOWN_MS 20000
#define ALMA_PICKUP_DELTA_MG 300      // jump from the resting vector that counts as a pickup
#define ALMA_PICKUP_SETTLE_POLLS 20   // 2 s of calm before a resting vector is trusted
#define ALMA_PICKUP_COOLDOWN_MS 5000
// Feed one poll (accel + USB present) and get at most one event back.
alma_handle_event_t alma_handle_step(alma_handle_state_t *s, int16_t x, int16_t y, int16_t z,
                                     bool usb, uint32_t now_ms);
