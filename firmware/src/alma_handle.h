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
typedef enum { ALMA_HANDLE_NONE, ALMA_HANDLE_TUMBLE, ALMA_HANDLE_PLUG } alma_handle_event_t;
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
} alma_handle_state_t;

// One raw accelerometer sample (milli-g, sensor frame: +Z out of the face,
// +Y up the display's long axis — the SDK's convention; see the note in
// alma_handle.c if on-device probing shows the s3-18 chip mounted rotated).
bool alma_handle_upside_down(int16_t x, int16_t y, int16_t z);
// Feed one poll (accel + USB present) and get at most one event back.
alma_handle_event_t alma_handle_step(alma_handle_state_t *s, int16_t x, int16_t y, int16_t z,
                                     bool usb, uint32_t now_ms);
