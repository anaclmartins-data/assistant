// Alma: signed wireless updates from GitHub Releases, on top of the Muse SDK's own OTA (ota.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    ALMA_UPD_IDLE,        // nothing done yet
    ALMA_UPD_CHECKING,    // fetching the release manifest
    ALMA_UPD_UP_TO_DATE,  // running version is the newest
    ALMA_UPD_AVAILABLE,   // a newer version for this board is on offer
    ALMA_UPD_INSTALLING,  // ota_start() is downloading/verifying; reboots when done
    ALMA_UPD_FAILED,      // see message
} alma_upd_state_t;

void alma_update_init(void);
// Asynchronous. false if a check/install is already running.
bool alma_update_check(void);
// Installs the version found by the last check. false if none is available / busy.
bool alma_update_install(void);
// Copies a short human message (e.g. "0.1.2 available", "not for this board"); returns the state.
alma_upd_state_t alma_update_state(char *msg, size_t cap);
// Serial console words (">alma_update=check|install|url:<asset>", ">alma_update?"); true if handled.
bool alma_update_console(const char *line);
