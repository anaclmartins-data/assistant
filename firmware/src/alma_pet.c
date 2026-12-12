// Alma's Tamagotchi core. State lives in RAM, is saved to NVS (namespace "alma") on care actions and every 5 min.
// Time only passes while the board runs, so with no battery nothing decays while it is unplugged.
#include "alma_pet.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "alma_settings.h"
#include "alma_intentions.h"
#include "alma_outfit.h"
#include "alma_ritual.h"
#include "alma_ui.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "muse_clock.h"
#include "muse_state.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "alma.pet";

// The avatar (Muse's drawing) provides this once it has outfits and moods; absent before that.
extern void alma_set_look(int outfit, int mood) __attribute__((weak));
extern void alma_set_shades(int on) __attribute__((weak));
extern void alma_set_clouds(int amount) __attribute__((weak));
extern void alma_set_wind(int on) __attribute__((weak));
extern void alma_set_sky_time(int minute_of_day) __attribute__((weak));
extern void alma_avatar_cheer(int kind) __attribute__((weak));
// Loneliness is runtime-only (never saved, so a reboot never starts lonely):
// minutes she has been awake, out of quiet hours and un-handled. 3 h = a bit lonely.
#define LONELY_AFTER_MIN 180
static volatile int s_alone_min;
static volatile bool s_lonely;
static volatile int64_t s_last_inter_us;
static volatile uint8_t s_clouds, s_wind;
static volatile uint8_t s_shades;   // runtime only: the weather sets it again after every fetch

#define MAGIC 0xA1AA0001u
#define SAVE_EVERY_MIN 5
// Quiet hours now live in settings (alma_settings_t.quiet_start/end,
// defaults 22:00-07:00); see alma_pet_quiet_hours().

typedef struct {
    uint32_t magic;
    float need[ALMA_NEED_COUNT];
    uint8_t sleeping;
    uint8_t outfit;
    uint16_t reserved16;
    uint32_t age_min;         // powered minutes (growth, Prompt A)
    uint32_t reserved[6];
} blob_t;

static blob_t s_b;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_dirty;
static int s_since_save;
static int64_t s_last_pet_us;
static float s_talk_s;
static esp_timer_handle_t s_min_timer, s_poll_timer;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static void save(void) {
    nvs_handle_t h;
    blob_t copy;
    taskENTER_CRITICAL(&s_lock);
    copy = s_b;
    s_dirty = false;
    s_since_save = 0;
    taskEXIT_CRITICAL(&s_lock);
    if (nvs_open("alma", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "pet", &copy, sizeof(copy)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

static void load(void) {
    memset(&s_b, 0, sizeof(s_b));
    s_b.magic = MAGIC;
    for (int i = 0; i < ALMA_NEED_COUNT; i++) s_b.need[i] = 80;
    nvs_handle_t h;
    if (nvs_open("alma", NVS_READONLY, &h) != ESP_OK) return;
    blob_t b;
    size_t n = sizeof(b);
    if (nvs_get_blob(h, "pet", &b, &n) == ESP_OK && n == sizeof(b) && b.magic == MAGIC) s_b = b;
    nvs_close(h);
}

bool alma_pet_quiet_hours(void)
{
    struct tm t;
    if (!muse_clock_local(&t)) return false;
    // Quiet hours come from settings (defaults 22:00-07:00); they used to
    // be hardcoded here. alma_settings_get() returns the defaults before
    // alma_settings_init() has run, so this is safe at any time.
    alma_settings_t s = alma_settings_get();
    return alma_settings_quiet_hours(&s, t.tm_hour);
}

static alma_mood_t mood_of(const blob_t *b) {
    if (b->sleeping) return ALMA_MOOD_SLEEPY;
    if (b->need[ALMA_NEED_HEALTH] < 25) return ALMA_MOOD_SICK;
    if (b->need[ALMA_NEED_HUNGER] < 25) return ALMA_MOOD_HUNGRY;
    if (b->need[ALMA_NEED_ENERGY] < 20) return ALMA_MOOD_SLEEPY;
    if (b->need[ALMA_NEED_HAPPY] < 25) return ALMA_MOOD_SAD;
    if (s_lonely) return ALMA_MOOD_LONELY;
    bool all_high = true;
    for (int i = 0; i < ALMA_NEED_COUNT; i++) all_high = all_high && b->need[i] >= 85;
    return all_high ? ALMA_MOOD_EXCITED : ALMA_MOOD_NORMAL;
}

static void push_look(void) {
    if (!alma_set_look) return;
    blob_t b;
    taskENTER_CRITICAL(&s_lock);
    b = s_b;
    taskEXIT_CRITICAL(&s_lock);
    int outfit = b.sleeping ? ALMA_OUTFIT_NIGHT : b.outfit;
    if (alma_set_sky_time) {   // time-of-day sky: sun / moon / stars follow the phone-synced clock
        struct tm lt;
        alma_set_sky_time(muse_clock_local(&lt) ? lt.tm_hour * 60 + lt.tm_min : -1);   // -1: clock unknown, no sky
    }
    if (alma_set_shades) alma_set_shades(s_shades && !b.sleeping);
    if (alma_set_clouds) alma_set_clouds(b.sleeping ? 0 : s_clouds);
    if (alma_set_wind) alma_set_wind(s_wind && !b.sleeping);
    alma_set_look(outfit, (int)mood_of(&b));
}

void alma_pet_get(alma_pet_view_t *v) {
    blob_t b;
    taskENTER_CRITICAL(&s_lock);
    b = s_b;
    taskEXIT_CRITICAL(&s_lock);
    for (int i = 0; i < ALMA_NEED_COUNT; i++) v->need[i] = (uint8_t)(b.need[i] + 0.5f);
    v->mood = mood_of(&b);
    v->outfit = (alma_outfit_t)b.outfit;
    v->sleeping = b.sleeping;
    v->age_min = b.age_min;
    v->stage = b.age_min < 1440 ? 0 : b.age_min < 7 * 1440 ? 1 : b.age_min < 21 * 1440 ? 2 : 3;
}

const char *alma_stage_name(int stage) {
    static const char *const n[] = {"Baby", "Child", "Teen", "Adult"};
    return (unsigned)stage < 4 ? n[stage] : "?";
}

static void touch_state(void) {
    taskENTER_CRITICAL(&s_lock);
    s_dirty = true;
    taskEXIT_CRITICAL(&s_lock);
}

bool alma_pet_note_interaction(void) {
    bool was_lonely = s_lonely;
    s_last_inter_us = esp_timer_get_time();
    s_alone_min = 0;
    if (was_lonely) {
        s_lonely = false;
        push_look();
        // She brightens: a little cheer, no guilt, no questions.
        if (alma_avatar_cheer) alma_avatar_cheer(0);
        alma_ui_show_line("Oh, hi! I missed you.", 3);
    }
    return was_lonely;
}

float alma_pet_alone_secs(void) {
    float idle = muse_state_idle_secs();
    int64_t last = s_last_inter_us;
    if (last > 0) {
        float since = (float)((esp_timer_get_time() - last) / 1000000);
        if (since < idle) idle = since;
    }
    return idle;
}

// One minute of life. Gentle numbers: from full, hunger lasts ~8 h awake.
static void tick_minutes(int minutes) {
    bool rested_wake = false;   // energy back to 100 overnight: she wakes up rested
    for (int m = 0; m < minutes; m++) {
        taskENTER_CRITICAL(&s_lock);
        blob_t *b = &s_b;
        bool sl = b->sleeping;
        b->age_min++;
        b->need[ALMA_NEED_HUNGER] = clampf(b->need[ALMA_NEED_HUNGER] - (sl ? 0.05f : 0.20f), 0, 100);
        b->need[ALMA_NEED_HAPPY]  = clampf(b->need[ALMA_NEED_HAPPY]  - (sl ? 0.02f : 0.15f), 0, 100);
        b->need[ALMA_NEED_ENERGY] = clampf(b->need[ALMA_NEED_ENERGY] + (sl ? 1.0f : -0.10f), 0, 100);
        float lowest = b->need[ALMA_NEED_HUNGER];
        for (int i = 1; i < ALMA_NEED_HEALTH; i++) if (b->need[i] < lowest) lowest = b->need[i];
        // Health slips when neglected, recovers with care. Never below 10: no death, ever.
        b->need[ALMA_NEED_HEALTH] = clampf(b->need[ALMA_NEED_HEALTH] + (lowest < 15 ? -0.25f : 0.20f), 10, 100);
        // Rested and not night: she wakes up. The flag is NOT flipped
        // here (that would leave the pet awake with a dark screen — the
        // old behaviour); the wake goes through the ritual below, which
        // wakes the screen and the pet together, with a greeting when
        // it is morning.
        if (sl && b->need[ALMA_NEED_ENERGY] >= 100 && !alma_pet_quiet_hours()) rested_wake = true;
        s_dirty = true;
        s_since_save++;
        taskEXIT_CRITICAL(&s_lock);
    }
    if (rested_wake) alma_ritual_wake("rested");
    // Loneliness clock: runs only while she is awake outside quiet hours, so
    // a night's sleep or a reboot never leaves her lonely. Any handling in the
    // last minute resets it.
    {
        bool asleep_now;
        taskENTER_CRITICAL(&s_lock);
        asleep_now = s_b.sleeping;
        taskEXIT_CRITICAL(&s_lock);
        if (asleep_now || alma_pet_quiet_hours()) {
            s_alone_min = 0;
            s_lonely = false;
        } else if (alma_pet_alone_secs() < 90.0f) {
            s_alone_min = 0;
            s_lonely = false;
        } else if (++s_alone_min >= LONELY_AFTER_MIN) {
            s_lonely = true;
        }
    }
    // Night and quiet for 10 minutes: she nods off (any touch or voice wakes her).
    bool sl;
    taskENTER_CRITICAL(&s_lock);
    sl = s_b.sleeping;
    taskEXIT_CRITICAL(&s_lock);
    if (!sl && alma_pet_quiet_hours() && muse_state_idle_secs() >= 600.0f) alma_ritual_goodnight("quiet hours");
    push_look();
    bool due;
    taskENTER_CRITICAL(&s_lock);
    due = s_dirty && s_since_save >= SAVE_EVERY_MIN;
    taskEXIT_CRITICAL(&s_lock);
    if (due) save();
}

static void minute_cb(void *arg) { (void)arg; tick_minutes(1); }

// Every 5 s: talking to Alma is care; talking or touching wakes her.
static void poll_cb(void *arg) {
    (void)arg;
    float secs;
    muse_mode_t mode = muse_state_mode(&secs);
    // Any touch, button or voice in the last few seconds means she has company.
    if (muse_state_idle_secs() < 6.0f) alma_pet_note_interaction();
    if (mode == MUSE_MODE_LISTENING || mode == MUSE_MODE_SPEAKING) {
        // Talking during the goodnight wind-down cancels it: Ana is
        // talking to her, not putting her to sleep.
        if (alma_ritual_winding_down()) alma_ritual_skip();
        // Talking while the morning intentions prompt is open: she is
        // telling Alma her intentions, so the prompt switches to
        // listening and stays open. The words themselves travel in the
        // normal Muse conversation; this only changes the screen.
        alma_intentions_note_voice();
        s_talk_s += 5;
        taskENTER_CRITICAL(&s_lock);
        bool wake = s_b.sleeping;
        if (s_talk_s >= 30) {   // every 30 s of conversation: a little happiness
            s_talk_s = 0;
            s_b.need[ALMA_NEED_HAPPY] = clampf(s_b.need[ALMA_NEED_HAPPY] + 3, 0, 100);
            s_dirty = true;
        }
        taskEXIT_CRITICAL(&s_lock);
        if (wake) alma_pet_set_sleeping(false);
    }
}

void alma_pet_feed(void) {
    alma_pet_note_interaction();
    bool was_sleeping;
    taskENTER_CRITICAL(&s_lock);
    bool hungry = s_b.need[ALMA_NEED_HUNGER] < 90;
    s_b.need[ALMA_NEED_HUNGER] = clampf(s_b.need[ALMA_NEED_HUNGER] + 35, 0, 100);
    if (hungry) s_b.need[ALMA_NEED_HAPPY] = clampf(s_b.need[ALMA_NEED_HAPPY] + 4, 0, 100);
    was_sleeping = s_b.sleeping;
    taskEXIT_CRITICAL(&s_lock);
    // Feeding wakes her — including the screen, via set_sleeping's sync.
    // (Only when she was asleep; otherwise the flag is already clear.)
    if (was_sleeping) alma_pet_set_sleeping(false);
    touch_state();
    muse_state_make_happy();
    push_look();
    save();
}

void alma_pet_play_reward(int happy_delta, int energy_delta) {
    // A game reward, e.g. one good fidget spin: a little happiness for
    // playing, a little energy spent. Both are clamped to their ranges
    // (health never below 10, everything 0..100) and saved, exactly
    // like a feed or a pet. Mood is NOT set here: it is derived from
    // the needs by mood_of(), so a reward can only nudge her towards
    // excited, never force it. Growth is untouched (powered-on minutes).
    taskENTER_CRITICAL(&s_lock);
    s_b.need[ALMA_NEED_HAPPY] = clampf(s_b.need[ALMA_NEED_HAPPY] + (float)happy_delta, 0, 100);
    s_b.need[ALMA_NEED_ENERGY] = clampf(s_b.need[ALMA_NEED_ENERGY] + (float)energy_delta, 0, 100);
    taskEXIT_CRITICAL(&s_lock);
    touch_state();
    push_look();
    save();
}

void alma_pet_pet(void) {
    alma_pet_note_interaction();
    int64_t now = esp_timer_get_time();
    if (now - s_last_pet_us < 3000000) return;   // one pet per 3 s counts
    s_last_pet_us = now;
    taskENTER_CRITICAL(&s_lock);
    s_b.need[ALMA_NEED_HAPPY] = clampf(s_b.need[ALMA_NEED_HAPPY] + 8, 0, 100);
    bool wake = s_b.sleeping;
    taskEXIT_CRITICAL(&s_lock);
    touch_state();
    if (wake) alma_pet_set_sleeping(false);
    push_look();
}

void alma_pet_set_sleeping(bool sleeping) {
    bool changed;
    taskENTER_CRITICAL(&s_lock);
    changed = (bool)s_b.sleeping != sleeping;
    s_b.sleeping = sleeping ? 1 : 0;
    taskEXIT_CRITICAL(&s_lock);
    if (!changed) return;
    // Pet sleep and screen sleep stay in sync, here and only here: putting
    // the pet to sleep darkens the screen (the SDK's light sleep on
    // battery), waking her lights it. Screen sleep on its own (the SDK's
    // idle timeout) never touches the pet flag.
    muse_state_set_asleep(sleeping);
    touch_state();
    push_look();
    save();
}

void alma_pet_set_outfit(alma_outfit_t o) {
    taskENTER_CRITICAL(&s_lock);
    s_b.outfit = (uint8_t)o;
    taskEXIT_CRITICAL(&s_lock);
    s_shades = 0;   // a new outfit pick; the weather puts the shades back if the sky is clear
    touch_state();
    push_look();
}

void alma_pet_set_clouds(int amount) {
    uint8_t a = (amount < 0 || amount > 2) ? 0 : (uint8_t)amount;
    if (s_clouds == a) return;
    s_clouds = a;
    push_look();
}

void alma_pet_set_wind(bool on) {
    if (s_wind == (on ? 1 : 0)) return;
    s_wind = on ? 1 : 0;
    push_look();
}

void alma_pet_set_shades(bool on) {
    if (s_shades == (on ? 1 : 0)) return;
    s_shades = on ? 1 : 0;
    push_look();
}

const char *alma_mood_name(alma_mood_t m) {
    static const char *const n[] = {"normal", "hungry", "sleepy", "sad", "sick", "excited", "lonely"};
    return (unsigned)m < sizeof(n) / sizeof(n[0]) ? n[m] : "?";
}
const char *alma_need_name(alma_need_t n) {
    static const char *const s[] = {"Hunger", "Happiness", "Energy", "Health"};
    return (unsigned)n < ALMA_NEED_COUNT ? s[n] : "?";
}

bool alma_pet_console(const char *line) {
    static const char P[] = "alma_pet";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    if (!strcmp(a, "=feed")) alma_pet_feed();
    else if (!strcmp(a, "=pet")) { s_last_pet_us = 0; alma_pet_pet(); }
    // Sleep/wake go through the ritual (goodnight wind-down / morning
    // greeting). This is the remote path the Garmin wind-down (22:00)
    // and morning (06:00) checks use.
    else if (!strcmp(a, "=sleep")) alma_ritual_goodnight("console");
    else if (!strcmp(a, "=wake")) alma_ritual_wake("console");
    else if (!strncmp(a, "=ff:", 4)) tick_minutes(atoi(a + 4) > 2000 ? 2000 : atoi(a + 4));   // test: fast-forward minutes
    // Outfit: =outfit:N is a manual pick, persisted like a menu tap
    // (it sticks until Auto); =outfit:auto hands her back to the
    // weather. See alma_outfit.h.
    else if (!strcmp(a, "=outfit:auto")) alma_outfit_choose(-1);
    else if (!strncmp(a, "=outfit:", 8)) alma_outfit_choose(atoi(a + 8));
    else if (!strncmp(a, "=set:", 5)) {   // test: set needs H,P,E,L
        int h, p, e, l;
        if (sscanf(a + 5, "%d,%d,%d,%d", &h, &p, &e, &l) != 4) return false;
        taskENTER_CRITICAL(&s_lock);
        s_b.need[0] = clampf(h, 0, 100); s_b.need[1] = clampf(p, 0, 100);
        s_b.need[2] = clampf(e, 0, 100); s_b.need[3] = clampf(l, 10, 100);
        taskEXIT_CRITICAL(&s_lock);
        touch_state();
        push_look();
        save();
    } else if (strcmp(a, "?") != 0) return false;
    alma_pet_view_t v;
    alma_pet_get(&v);
    printf("@alma_pet hunger=%d happy=%d energy=%d health=%d mood=%s sleeping=%d outfit=%d quiet=%d age=%u\n",
           v.need[0], v.need[1], v.need[2], v.need[3], alma_mood_name(v.mood), v.sleeping, v.outfit,
           alma_pet_quiet_hours(), (unsigned)s_b.age_min);
    fflush(stdout);
    return true;
}

void alma_pet_init(void) {
    nvs_flash_init();   // idempotent; we may run before the SDK's own init
    load();
    const esp_timer_create_args_t m = {.callback = minute_cb, .name = "alma_min"};
    const esp_timer_create_args_t p = {.callback = poll_cb, .name = "alma_poll"};
    if (esp_timer_create(&m, &s_min_timer) == ESP_OK) esp_timer_start_periodic(s_min_timer, 60LL * 1000000);
    if (esp_timer_create(&p, &s_poll_timer) == ESP_OK) esp_timer_start_periodic(s_poll_timer, 5LL * 1000000);
    push_look();
    ESP_LOGI(TAG, "loaded: hunger %.0f happy %.0f energy %.0f health %.0f, sleeping %d, age %u min",
             s_b.need[0], s_b.need[1], s_b.need[2], s_b.need[3], s_b.sleeping, (unsigned)s_b.age_min);
}
