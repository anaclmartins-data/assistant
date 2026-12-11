// Alma's outfit choice. See alma_outfit.h for the semantics.
#include "alma_outfit.h"

#include <stdio.h>

#ifndef ALMA_OUTFIT_HOST_TEST
#include "alma_settings.h"
#include "alma_weather.h"
#include "esp_log.h"
#endif

/* ---------------------------------------------------------------------------
 * Pure logic: validity, names, arbitration, row text.
 * ------------------------------------------------------------------------- */

bool alma_outfit_choice_valid(int choice)
{
    return choice >= -1 && choice <= ALMA_OUTFIT_NIGHT;
}

const char *alma_outfit_choice_name(int choice)
{
    static const char *const names[] = {
        "None", "Rain", "Sun", "Cold", "Snow", "Wind", "Night",
    };
    if (choice >= 0 && choice <= ALMA_OUTFIT_NIGHT) return names[choice];
    return "Auto";   // -1, and anything invalid reads as weather
}

bool alma_outfit_weather_applies(int choice)
{
    return choice < 0;
}

alma_outfit_t alma_outfit_effective(int choice, alma_outfit_t weather_outfit)
{
    return choice >= 0 && choice <= ALMA_OUTFIT_NIGHT
               ? (alma_outfit_t)choice
               : weather_outfit;
}

void alma_outfit_menu_value(int choice, int current, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (choice >= 0 && choice <= ALMA_OUTFIT_NIGHT) {
        snprintf(buf, cap, "%s", alma_outfit_choice_name(choice));
    } else {
        snprintf(buf, cap, "Auto (%s)", alma_outfit_choice_name(current));
    }
}

#ifndef ALMA_OUTFIT_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF glue: persist in settings, dress her, hand back to weather.
 * ------------------------------------------------------------------------- */

static const char *TAG = "alma.outfit";

int alma_outfit_choice(void)
{
    return alma_settings_get().outfit_override;
}

int alma_outfit_current(void)
{
    alma_pet_view_t v;
    alma_pet_get(&v);
    return (int)v.outfit;
}

bool alma_outfit_choose(int choice)
{
    if (!alma_outfit_choice_valid(choice)) return false;
    alma_settings_t next = alma_settings_get();
    next.outfit_override = choice;
    char err[64] = "";
    if (!alma_settings_set(&next, err, sizeof(err))) {
        ESP_LOGW(TAG, "could not save outfit choice %d: %s", choice, err);
        return false;
    }
    if (choice >= 0) {
        alma_pet_set_outfit((alma_outfit_t)choice);   // dressed at once
        ESP_LOGI(TAG, "outfit picked: %s (sticks until Auto)",
                 alma_outfit_choice_name(choice));
    } else {
        // Back to the weather, now rather than at the next 30-minute
        // fetch — the same refresh the portal triggers. If it fails,
        // the previous outfit stays until a fetch succeeds.
        bool started = alma_weather_refresh();
        ESP_LOGI(TAG, "outfit back to Auto (weather refresh %s)",
                 started ? "started" : "already running");
    }
    return true;
}
#endif /* ALMA_OUTFIT_HOST_TEST */
