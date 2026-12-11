// Alma location -> weather. Ana asked Alma to "be wherever I am and
// dress accordingly" (2026-12-11), automatic: Alma works out her
// approximate location from the Wi-Fi network she is plugged into, via
// the public IP address of that network, and the weather fetch
// (alma_weather.c) uses those coordinates. No location is assumed
// anywhere: before a detection succeeds and with no manual override
// set, Alma has no location and the weather fetch is skipped.
//
// Service: https://ipwho.is/ — free, HTTPS, no API key, no account
// (verified 2026-12-11; free endpoint allows 1,000 requests/day per
// client IP, HTTP 429 past that). The only thing sent is the device's
// public IP, inherent to making the request; no identifiers, no Ana
// data, nothing about Alma. City-level accuracy is plenty for weather.
//
// Cadence: one lookup shortly after boot (so plugging in somewhere new
// is noticed), then every 6 hours after a success; a failure retries
// after 1 hour, a 429 after 6 hours. Never a lookup loop, never blocks
// boot or the weather fetch: any failure keeps the last known location.
// In Manual mode (portal) automatic lookups do not run at all.
//
// Fallback chain for the weather coordinates:
//   Manual override (portal lat/lon, when set) > IP-detected
//   (persisted in settings v6, survives reboot) > no location
//   (weather fetch skipped, outfit unchanged by weather).
// The Open-Meteo timezone follows the coordinates (timezone=auto).
// Quiet hours are separate: they already follow the phone-set UTC
// offset (muse_clock_local), unchanged by this module.
//
// The parser, arbitration, URL building and retry policy are pure C
// (no ESP-IDF) so they can be host-tested: compile with
// -DALMA_LOCATION_HOST_TEST.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "alma_settings.h"

// Where the effective weather coordinates came from.
typedef enum {
    ALMA_LOC_MANUAL,   // portal override (settings lat/lon, mode Manual)
    ALMA_LOC_AUTO,     // IP-detected (settings loc_*, persisted)
    ALMA_LOC_NONE,     // no location: nothing detected, no override set
} alma_loc_source_t;

// One parsed geolocation reply.
typedef struct {
    float lat;
    float lon;
    char city[32];     // "" when the reply had none
    char country[32];  // "" when the reply had none
} alma_loc_detected_t;

// Parse an ipwho.is reply. Requires valid latitude/longitude in range
// (and not exactly 0,0, which no real network reports); a
// "success":false error body, missing fields and malformed JSON all
// fail. City/country are optional and truncated to fit.
bool alma_location_parse(const char *json, alma_loc_detected_t *out);

// Coordinates worth fetching weather for: in range, not exactly 0,0.
bool alma_location_coords_valid(float lat, float lon);

// The fallback chain above. Writes the effective coordinates (when the
// pointers are non-NULL) and returns their source.
alma_loc_source_t alma_location_effective(const alma_settings_t *s, float *lat, float *lon);

// "manual" / "auto" / "none".
const char *alma_location_source_name(alma_loc_source_t source);

// Open-Meteo forecast URL for these coordinates, timezone following the
// location. Always NUL-terminates; truncates rather than overflows.
void alma_location_weather_url(char *buf, size_t cap, float lat, float lon);

// Seconds to wait before the next automatic lookup: 6 h after a
// success or a 429 (rate-limited), 1 h after any other failure.
int alma_location_next_delay_s(bool success, int http_status);

// One human-readable line for the portal, alma.status and the console,
// e.g. "Lagos, Portugal 37.10,-8.67 (auto, detected 2h ago)",
// "37.10,-8.67 (manual)", "location not detected yet".
// now_epoch is seconds since the epoch, or 0 when the clock is unset
// (the age is then omitted rather than guessed).
void alma_location_describe(const alma_settings_t *s, int64_t now_epoch,
                            char *buf, size_t cap);

#ifndef ALMA_LOCATION_HOST_TEST
// ESP-IDF part: the lookup task + timer. Init is called from
// alma_weather_init(); the first lookup runs ~45 s after boot, once
// Wi-Fi has had a chance to come up.
void alma_location_init(void);
// Look up now (console/portal). False if one is already running.
// Explicit refresh runs even in Manual mode (it only updates the
// detected cache; the manual coordinates still win).
bool alma_location_refresh(void);
// Serial/remote console: ">alma_location?" | "=refresh".
bool alma_location_console(const char *line);
// Last lookup result for diagnostics, like alma_weather_last():
// "Lagos, Portugal 37.10,-8.67", "lookup failed, HTTP 429 (keeping
// last known)", "not looked up yet", ... *age_s is seconds since the
// last attempt finished, or -1 if none has.
void alma_location_last(char *buf, size_t cap, int64_t *age_s);
// alma_location_describe() with the device clock, for status/portal.
void alma_location_status(char *buf, size_t cap);
#endif
