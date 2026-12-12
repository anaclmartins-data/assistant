// Alma's Tamagotchi core: four needs, mood, saved in flash. Gentle: no death, no punishment.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { ALMA_NEED_HUNGER, ALMA_NEED_HAPPY, ALMA_NEED_ENERGY, ALMA_NEED_HEALTH, ALMA_NEED_COUNT } alma_need_t;
// Order matches alma_set_look() in the avatar (firmware/avatar/muse_pixel.c).
typedef enum { ALMA_MOOD_NORMAL, ALMA_MOOD_HUNGRY, ALMA_MOOD_SLEEPY, ALMA_MOOD_SAD, ALMA_MOOD_SICK, ALMA_MOOD_EXCITED, ALMA_MOOD_LONELY } alma_mood_t;
typedef enum { ALMA_OUTFIT_NONE, ALMA_OUTFIT_RAIN, ALMA_OUTFIT_SUN, ALMA_OUTFIT_COLD, ALMA_OUTFIT_SNOW, ALMA_OUTFIT_WIND, ALMA_OUTFIT_NIGHT } alma_outfit_t;

typedef struct {
    uint8_t need[ALMA_NEED_COUNT];   // 0..100, 100 = great
    alma_mood_t mood;
    alma_outfit_t outfit;
    bool sleeping;
    uint32_t age_min;
    int stage;   // 0 baby, 1 child, 2 teen, 3 adult (by powered-on time: 1 day, 7 days, 21 days)
} alma_pet_view_t;

void alma_pet_init(void);
void alma_pet_get(alma_pet_view_t *v);
void alma_pet_feed(void);
void alma_pet_pet(void);                 // a tap on Alma
void alma_pet_play_reward(int happy_delta, int energy_delta);  // game reward: bounded, clamped, saved
void alma_pet_set_sleeping(bool sleeping);
void alma_pet_set_outfit(alma_outfit_t o);   // weather (Prompt/Task 2); also clears the shades
void alma_pet_set_clouds(int amount);        // weather: background clouds 0 none, 1 partly, 2 overcast (runtime only)
void alma_pet_set_wind(bool on);             // weather: wind overlay, any outfit (runtime only)
// Presence: any touch, voice, pickup or shake. Returns true if she was lonely
// (then she brightens with a welcome). Never penalises: loneliness is only a
// look, it costs her needs nothing, there are no streaks and it clears at once.
bool alma_pet_note_interaction(void);
float alma_pet_alone_secs(void);         // seconds since she was last handled (runtime clock)
void alma_pet_set_shades(bool on);           // weather: sunglasses over the outfit (runtime only, not saved)
bool alma_pet_quiet_hours(void);         // 22:00-07:00 by the phone-synced clock (false if the clock is unknown)
const char *alma_stage_name(int stage);
const char *alma_mood_name(alma_mood_t m);
const char *alma_need_name(alma_need_t n);
bool alma_pet_console(const char *line); // >alma_pet? | =feed|pet|sleep|wake|set:H,P,E,L|ff:MIN|outfit:N|outfit:auto
