// Alma battery. Pure logic at the top (host-tested), ESP-IDF glue below.
#include "alma_battery.h"

#include <stdio.h>
#include <string.h>

const char *alma_batt_level_name(alma_batt_level_t level)
{
    switch (level) {
    case ALMA_BATT_NONE: return "none";
    case ALMA_BATT_OK: return "ok";
    case ALMA_BATT_WARN: return "warn";
    case ALMA_BATT_LOW: return "low";
    case ALMA_BATT_CRITICAL: return "critical";
    default: return "?";
    }
}

bool alma_batt_present(const alma_batt_reading_t *r)
{
    // The AXP2101 reports pct -1 and mv 0 when no cell is connected; the
    // SDK's muse_pmu_read_power() only fills them when STATUS1 bit 3 says a
    // battery is present. Either field alone saying "present" counts.
    return r && (r->pct >= 0 || r->mv > 0);
}

int alma_batt_pct_from_mv(int mv)
{
    if (mv <= 0) return -1;
    if (mv <= ALMA_BATT_CRIT_MV) return 0;
    if (mv >= 4200) return 100;
    return (mv - ALMA_BATT_CRIT_MV) * 100 / (4200 - ALMA_BATT_CRIT_MV);
}

alma_batt_level_t alma_batt_step(alma_batt_state_t *s, const alma_batt_reading_t *r)
{
    if (!s || !r) return ALMA_BATT_NONE;
    if (!alma_batt_present(r)) {
        s->level = ALMA_BATT_NONE;
        s->low_readings = 0;
        s->toasted = false;
        return ALMA_BATT_NONE;
    }
    // On USB power the SDK never treats the battery as low, and neither do
    // we: a low cell on charge is charging, not dying. A charge also clears
    // the "toasted" latch once the percentage is back above the low line.
    if (r->usb) {
        s->low_readings = 0;
        if (r->pct < 0 || r->pct > ALMA_BATT_LOW_PCT + ALMA_BATT_HYSTERESIS_PCT) s->toasted = false;
        s->level = ALMA_BATT_OK;
        return ALMA_BATT_OK;
    }
    int pct = r->pct >= 0 ? r->pct : alma_batt_pct_from_mv(r->mv);
    // Critical: at/below the shutdown voltage, sustained — or, if the
    // voltage cannot be read at all, a very low gauge percentage, sustained.
    bool critical_now = (r->mv > 0 && r->mv <= ALMA_BATT_CRIT_MV)
                     || (r->mv == 0 && pct >= 0 && pct <= ALMA_BATT_CRIT_PCT);
    if (critical_now) {
        s->low_readings++;
    } else {
        s->low_readings = 0;
    }
    if (s->low_readings >= ALMA_BATT_CRIT_READINGS) {
        s->level = ALMA_BATT_CRITICAL;
        return ALMA_BATT_CRITICAL;
    }
    // Hysteresis: once warned, stay warned until 2 points above the line,
    // so a gauge wobbling by a percent under load does not flicker the state.
    int warn_at = ALMA_BATT_WARN_PCT + (s->level == ALMA_BATT_WARN || s->level == ALMA_BATT_LOW ? ALMA_BATT_HYSTERESIS_PCT : 0);
    int low_at = ALMA_BATT_LOW_PCT + (s->level == ALMA_BATT_LOW ? ALMA_BATT_HYSTERESIS_PCT : 0);
    if (pct < 0) {
        s->level = ALMA_BATT_OK;   // present but unmeasurable: say so, do not guess low
        return ALMA_BATT_OK;
    }
    if (pct <= low_at) {
        s->level = ALMA_BATT_LOW;
        s->toasted = true;
    } else if (pct <= warn_at) {
        s->level = ALMA_BATT_WARN;
    } else {
        s->level = ALMA_BATT_OK;
    }
    return s->level;
}

double alma_batt_runtime_hours(int pct, int capacity_mah, int current_ma)
{
    if (pct < 0 || pct > 100 || capacity_mah <= 0 || current_ma <= 0) return -1;
    return (double)pct / 100.0 * (double)capacity_mah * (double)ALMA_BATT_USABLE_FRACTION / (double)current_ma;
}

#ifndef ALMA_BATTERY_HOST_TEST
/* ---------------------------------------------------------------------------
 * ESP-IDF: poll muse_state_power() (refreshed by the SDK input task every
 * ~2 s from the AXP2101) and act on level changes. Owns no PMU registers.
 * ------------------------------------------------------------------------- */
#include "alma_pet.h"
#include "alma_sleep.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "muse_input.h"
#include "muse_state.h"

static const char *TAG = "alma.battery";
static alma_batt_state_t s_st;
static alma_batt_view_t s_view;
static esp_timer_handle_t s_timer;

static void apply_level(alma_batt_level_t level, const alma_batt_reading_t *r)
{
    switch (level) {
    case ALMA_BATT_WARN:
        ESP_LOGW(TAG, "battery low: %d%% %dmV", r->pct, r->mv);
        muse_state_set_hint("Battery low");
        break;
    case ALMA_BATT_LOW:
        // Sleep to stretch the charge: pet sleep + screen dark (the SDK's
        // light sleep). Touch still wakes her; the low-battery sleep is a
        // normal sleep, not a power-off, so nothing is lost.
        // Deliberately NOT the goodnight ritual (alma_ritual_goodnight):
        // when the cell is nearly dead, silence and speed matter more
        // than a lullaby — this goes straight to sleep.
        ESP_LOGW(TAG, "battery very low: %d%% %dmV, sleeping to save charge", r->pct, r->mv);
        muse_state_set_hint("Battery very low — sleeping");
        alma_sleep_enter("low battery");
        break;
    case ALMA_BATT_CRITICAL: {
        // Save state first (alma_pet_set_sleeping saves to NVS), then a
        // clean power-off through the SDK. This only ever runs on battery:
        // alma_batt_step() returns OK while USB is present.
        ESP_LOGE(TAG, "battery critical: %d%% %dmV, powering off cleanly", r->pct, r->mv);
        alma_pet_view_t v;
        alma_pet_get(&v);
        if (!v.sleeping) alma_pet_set_sleeping(true);
        muse_input_request_power_off();
        break;
    }
    default:
        break;
    }
}

static void tick_cb(void *arg)
{
    (void)arg;
    muse_power_t p = muse_state_power();
    alma_batt_reading_t r = {
        .pct = p.battery_pct, .mv = p.battery_mv,
        .charging = p.charging, .usb = p.usb, .charge_done = p.charge_done,
    };
    alma_batt_level_t before = s_st.level;
    alma_batt_level_t level = alma_batt_step(&s_st, &r);
    s_view.present = alma_batt_present(&r);
    s_view.pct = r.pct;
    s_view.mv = r.mv;
    s_view.charging = r.charging;
    s_view.usb = r.usb;
    s_view.charge_done = r.charge_done;
    s_view.level = level;
    if (level != before && level != ALMA_BATT_NONE && level != ALMA_BATT_OK) apply_level(level, &r);
}

void alma_battery_init(void)
{
    memset(&s_view, 0, sizeof(s_view));
    s_view.pct = -1;
    s_view.level = ALMA_BATT_NONE;
    const esp_timer_create_args_t ta = { .callback = tick_cb, .name = "alma_batt" };
    if (esp_timer_create(&ta, &s_timer) == ESP_OK) {
        esp_timer_start_periodic(s_timer, 10LL * 1000000);   // readings refresh every ~2 s; 10 s is plenty
    }
    ESP_LOGI(TAG, "ready: AXP2101 via muse_state_power(), warn <=%d%% low <=%d%% critical <=%dmV x%d",
             ALMA_BATT_WARN_PCT, ALMA_BATT_LOW_PCT, ALMA_BATT_CRIT_MV, ALMA_BATT_CRIT_READINGS);
}

void alma_battery_get(alma_batt_view_t *v)
{
    if (v) *v = s_view;
}

bool alma_battery_console(const char *line)
{
    static const char P[] = "alma_battery";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (strcmp(a, "?") != 0) return false;
    alma_batt_view_t v;
    alma_battery_get(&v);
    double h150 = alma_batt_runtime_hours(v.pct, 1200, 150);
    printf("@alma_battery present=%d pct=%d mv=%d charging=%d usb=%d done=%d level=%s%s\n",
           v.present, v.pct, v.mv, v.charging, v.usb, v.charge_done,
           alma_batt_level_name(v.level),
           h150 >= 0 ? "" : " (runtime n/a: no battery / unknown pct)");
    if (h150 >= 0) printf("@alma_battery runtime at 150mA (1200mAh cell): %.1fh\n", h150);
    fflush(stdout);
    return true;
}
#endif /* ALMA_BATTERY_HOST_TEST */
