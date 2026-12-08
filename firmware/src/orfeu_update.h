// Orfeu: signed wireless updates from GitHub Releases, on top of the Muse SDK's own OTA (ota.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    ORFEU_UPD_IDLE,        // nothing done yet
    ORFEU_UPD_CHECKING,    // fetching the release manifest
    ORFEU_UPD_UP_TO_DATE,  // running version is the newest
    ORFEU_UPD_AVAILABLE,   // a newer version for this board is on offer
    ORFEU_UPD_INSTALLING,  // ota_start() is downloading/verifying; reboots when done
    ORFEU_UPD_FAILED,      // see message
} orfeu_upd_state_t;

void orfeu_update_init(void);
// Asynchronous. false if a check/install is already running.
bool orfeu_update_check(void);
// Installs the version found by the last check. false if none is available / busy.
bool orfeu_update_install(void);
// Copies a short human message (e.g. "0.1.2 available", "not for this board"); returns the state.
orfeu_upd_state_t orfeu_update_state(char *msg, size_t cap);
// Serial console words (">orfeu_update=check|install|url:<asset>", ">orfeu_update?"); true if handled.
bool orfeu_update_console(const char *line);
