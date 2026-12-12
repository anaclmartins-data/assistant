// Alma weather -> outfit. Free Open-Meteo API, no key, no account, no paid
// service. Location follows Alma (alma_location.c): manual portal
// override (when set) > IP-detected from the Wi-Fi network > no
// location (fetch skipped, outfit unchanged by weather), with the
// Open-Meteo timezone following the coordinates (timezone=auto).
// The fetch URL is built from the effective coordinates at fetch time.
// Fetched every 30 minutes when Wi-Fi is up. Any failure keeps the previous
// outfit; nothing here ever blocks voice. Mapping (first match wins):
//   snow codes 71,73,75,77,85,86            -> snow
//   rain codes 51,53,55,61,63,65,80,81,82,95 -> rain
//   temperature < 15 C                       -> cold
//   temperature >= 25 C and code 0/1         -> sun
//   quiet hours 22:00-07:00                  -> night
//   otherwise                                -> none
//   plus overlays: background clouds when cloudy (alma_weather_clouds), wind >= 20 km/h (alma_weather_windy), and sunglasses over any of these when the sky is clear by day (alma_weather_shades)
// Sleeping already forces the night outfit in alma_pet.c, so the weather
// task does not change the outfit while she sleeps.
// The mapping + parser are pure C (no ESP-IDF) so they can be host-tested:
// compile with -DALMA_WEATHER_HOST_TEST.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "alma_pet.h"

alma_outfit_t alma_weather_outfit(float temp_c, int code, float wind_kmh, bool is_night);
// Sunglasses overlay: clear sky (code 0/1) in the daytime, on top of any outfit
// (e.g. cold + sunny = beanie, scarf and shades). Cleared by manual outfit picks.
bool alma_weather_shades(int code, bool is_night);
// Background clouds from the weather code: 0 none, 1 partly cloudy, 2 overcast/fog.
int alma_weather_clouds(int code);
// Wind overlay: >= 20 km/h, on top of any outfit (never an outfit by itself).
bool alma_weather_windy(float wind_kmh);
bool alma_weather_parse(const char *json, float *temp_c, int *code, float *wind_kmh);
void alma_weather_init(void);        // first fetch ~60 s after boot, then every 30 min
bool alma_weather_refresh(void);     // manual fetch; false if one is already running
bool alma_weather_console(const char *line);  // >alma_weather? | =refresh
// Last fetch result for remote diagnostics (alma_diag / alma.status):
// copies the s_last string ("9.1C code 3 wind 7 -> outfit 3",
// "fetch failed, HTTP 0", "not fetched yet", ...). *age_s is seconds since
// the last fetch attempt finished, or -1 if none has finished yet.
// ESP-IDF only (needs the running fetch task); not in host-test builds.
#ifndef ALMA_WEATHER_HOST_TEST
void alma_weather_last(char *buf, size_t cap, int64_t *age_s);
#endif
