// Alma's outfit choice: weather-driven (Auto) or picked by Ana.
//
// The settings menu's Outfit row opens a picker list (Auto, None,
// Rain, Sun, Cold, Snow, Wind, Night); tapping an entry applies it
// at once. The choice is the settings outfit_override that already
// existed for the web portal (-1 = Auto/weather, 0..6 = a forced
// outfit, settings v5) — the menu and the portal are two doors to
// the same persisted value, so no new storage was needed and a pick
// made in one shows up in the other.
//
// A manual pick sticks: the weather fetch skips applying its outfit
// while a manual choice is set (alma_weather.c), and sleeping still
// shows the night outfit over whatever is chosen (alma_pet.c).
// Choosing Auto hands control back to the weather and triggers an
// immediate fetch, so she changes within seconds rather than at the
// next 30-minute fetch (the same thing the portal does). If that
// fetch fails — Wi-Fi down — the previous outfit stays until a
// fetch succeeds, exactly like any other weather failure.
//
// The remote/console line alma_pet=outfit:N is a manual pick too:
// it persists like a menu tap. alma_pet=outfit:auto hands her back
// to the weather. (Before this, outfit:N was transient and the next
// weather fetch silently undid it.)
//
// The pure part (choice validity, names, weather arbitration, the
// menu row's value text) is host-tested; the ESP part (settings
// write, applying the outfit, the Auto refresh) is thin glue.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "alma_pet.h"

// A choice is -1 (Auto) or an outfit number 0..6.
bool alma_outfit_choice_valid(int choice);
// "Auto", "None", "Rain", ... for a choice; "Auto" for anything invalid
// (a hand-edited settings blob should read as weather, not crash).
const char *alma_outfit_choice_name(int choice);
// May a weather fetch apply its outfit? Only under Auto. A manual
// pick is never stomped by the weather or the night window.
bool alma_outfit_weather_applies(int choice);
// The outfit a weather fetch should leave her in: the manual pick
// when one is set, else the weather's outfit.
alma_outfit_t alma_outfit_effective(int choice, alma_outfit_t weather_outfit);
// Menu row value: the manual pick's name, or "Auto (Cold)" naming
// what the weather currently has her in. Never empty.
void alma_outfit_menu_value(int choice, int current, char *buf, size_t cap);

#ifndef ALMA_OUTFIT_HOST_TEST
// ESP-IDF part. The current persisted choice (settings outfit_override).
int alma_outfit_choice(void);
// The outfit she is wearing now (the pet's outfit; night while asleep
// is a display override in alma_pet.c, not this value).
int alma_outfit_current(void);
// Apply a choice now and persist it: a manual pick dresses her at
// once; Auto saves -1 and refreshes the weather immediately.
// False when the choice is invalid or the settings write fails
// (nothing changes then).
bool alma_outfit_choose(int choice);
#endif
