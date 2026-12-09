// Alma settings portal: a small local web page on Alma's Wi-Fi address,
// so Ana stops reflashing for tweaks.
//
//   http://<Alma's IP>/            the settings form
//   http://<Alma's IP>/api/settings   the same settings as JSON
// The IP is on Alma's Settings screen and in alma.status ("portal ...").
//
// Security model (documented, deliberately modest): LAN-only. The server
// binds to the Wi-Fi station address only in effect — it is reachable from
// Ana's home network and nowhere else; there is no port forwarding, no
// cloud, no account. An optional 4-digit PIN (settings "pin") gates it:
// when set, every request must carry it (?pin=1234 for GET, the auth_pin
// form field for POST) or it is refused with 403. The PIN is never logged
// and never appears in JSON or status output. This is a household
// convenience lock, not a security boundary against a hostile LAN — say so
// in the docs, and do not pretend otherwise.
//
// BLE is untouched: Muse BLE stays setup-only (Wi-Fi credentials and
// pairing via the phone app). This portal uses the standard ESP-IDF HTTP
// server (esp_http_server), Wi-Fi (already connected) and NVS — no SDK
// changes beyond adding esp_http_server to the build requirements.
//
// The page is one static form with the current values filled in. Changing
// the outfit override applies at once (a forced outfit is set immediately;
// back to "automatic" triggers a weather refresh). Everything else applies
// through alma_settings_set() (brightness/volume/screen sleep go to the
// SDK's own settings; quiet hours, location, taps and pickup sensitivity
// are read live by their consumers).
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifndef ALMA_PORTAL_HOST_TEST
// Start the portal (retries every 30 s until Wi-Fi is up and the server
// starts). Safe to call once at boot; logs the URL when it is reachable.
void alma_portal_init(void);
// "http://192.168.1.23/" when Wi-Fi is connected, "" otherwise. For
// alma.status and the on-screen diagnostics line.
void alma_portal_url(char *buf, size_t cap);
#endif
