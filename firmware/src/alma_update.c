// Alma signed OTA: reuses the SDK's ota_start_or_restart() for the download, version gate, chip/model
// checks, RSA signature (against the key of the RUNNING app) and rollback. With
// CONFIG_HOMEHUB_OTA_BOOT (firmware/sdkconfig.alma) an install restarts Alma and runs the
// download first thing in the next boot, before anything else takes memory: the SDK's OTA
// task needs a 16 KB stack, xTaskCreate always allocates task stacks from internal RAM
// (CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM only allows PSRAM stacks passed to
// xTaskCreateStatic), and with the full session running the largest free internal block
// was 8 KB, so every install failed with "could not start ota task" (v0.2.7, 2026-12-12).
// This file only adds: where to look
// (GitHub Releases of ALMA_REPO), a manifest naming the board, and a URL allow-list — plus the
// manifest gate (alma_manifest.c): SHA-256 format, image size vs the 4 MiB OTA slot, board match
// and strict version-newer checks, all BEFORE any download starts. The SDK's own checks still
// run as well; this gate is an extra layer, not a replacement.
#include "alma_update.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alma_manifest.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "ota.h"
#include "sdkconfig.h"

#ifndef ALMA_REPO
#define ALMA_REPO "anaclmartins-data/assistant"
#endif
#define RELEASES   "https://github.com/" ALMA_REPO "/releases/"
#define MANIFEST   RELEASES "latest/download/manifest.json"
#define ASSET_PFX  RELEASES "download/"   // every image URL must start with this
#define BOARD_ID   CONFIG_MUSE_DEVICE_MODEL_ID
#define BODY_MAX   2048

static const char *TAG = "alma.update";

static alma_upd_state_t s_state = ALMA_UPD_IDLE;
static char s_msg[96] = "";
static char s_url[256] = "";       // image URL from the last check
static char s_version[32] = "";
static char s_sha256[ALMA_MANIFEST_SHA_LEN + 1] = "";  // manifest SHA-256 of the offered image
static uint32_t s_size;           // manifest size of the offered image, 0 = unknown
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_running;                 // a check task exists (manual or background)
static esp_timer_handle_t s_bg_timer;  // background check: ~2 min after boot, then daily
#define BG_FIRST_US  (120LL * 1000000)
#define BG_PERIOD_US (24LL * 3600 * 1000000)
#define BG_RETRY_US  (10LL * 60 * 1000000)   // when memory is too tight or a call/update is busy
#define BG_MIN_INTERNAL_BLOCK (20 * 1024)

static void set_state(alma_upd_state_t st, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void set_state(alma_upd_state_t st, const char *fmt, ...) {
    char m[sizeof(s_msg)];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof(m), fmt, ap);
    va_end(ap);
    taskENTER_CRITICAL(&s_lock);
    s_state = st;
    memcpy(s_msg, m, sizeof(s_msg));
    taskEXIT_CRITICAL(&s_lock);
    ESP_LOGI(TAG, "state %d: %s", (int)st, m);
}

// Internal heap figures for failure messages: task stacks come from internal RAM
// only, so "largest" is the number that decides whether a task can start at all.
static unsigned heap_free(void) { return (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL); }
static unsigned heap_largest(void) { return (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL); }

alma_upd_state_t alma_update_state(char *msg, size_t cap) {
    taskENTER_CRITICAL(&s_lock);
    alma_upd_state_t st = s_state;
    if (msg && cap) snprintf(msg, cap, "%s", s_msg);
    taskEXIT_CRITICAL(&s_lock);
    return st;
}

static bool busy(void) {
    alma_upd_state_t st = alma_update_state(NULL, 0);
    return st == ALMA_UPD_CHECKING || st == ALMA_UPD_INSTALLING;
}

// The manifest gate (alma_manifest.c, host-tested): version/board/URL/
// SHA-256/size are all validated BEFORE anything is downloaded. The SDK's
// own updater then still does its checks (chip/model/version/RSA signature
// against the running app's key, and the 5-minute rollback window) — this
// gate is an extra layer in front of it, not a replacement. In particular
// the size check refuses an image bigger than the 4 MiB OTA slot, and the
// version check refuses a downgrade or a reinstall of the same version,
// so a bad or stale manifest can never start a download.
static bool manifest_gate(const char *body, const char *running, alma_manifest_t *out, char *err, size_t err_cap)
{
    return alma_manifest_validate(body, running, BOARD_ID, ASSET_PFX,
                                  ALMA_OTA_SLOT_SIZE, out, err, err_cap);
}

typedef struct { char buf[BODY_MAX]; size_t len; } body_t;

static esp_err_t on_http(esp_http_client_event_t *e) {
    if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data_len > 0) {
        body_t *b = e->user_data;
        size_t n = (size_t)e->data_len;
        if (b->len + n < sizeof(b->buf)) { memcpy(b->buf + b->len, e->data, n); b->len += n; b->buf[b->len] = 0; }
    }
    return ESP_OK;
}

static void check_task(void *arg) {
    const bool bg = (uintptr_t)arg != 0;   // background: quiet, never shows an error
    const char *running = esp_app_get_description()->version;
    body_t *b = calloc(1, sizeof(*b));
    if (!b) {
        if (bg) set_state(ALMA_UPD_IDLE, "%s", ""); else set_state(ALMA_UPD_FAILED, "out of memory");
        taskENTER_CRITICAL(&s_lock); s_running = false; taskEXIT_CRITICAL(&s_lock);
        vTaskDelete(NULL);
        return;
    }
    esp_http_client_config_t cfg = {
        .url = MANIFEST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_http,
        .user_data = b,
        .timeout_ms = 15000,
        .buffer_size_tx = 4096,   // the redirected request URL is GitHub's long signed one (default 512: "Out of buffer")
        .max_redirection_count = 5,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_err_t err = c ? esp_http_client_perform(c) : ESP_FAIL;
    int status = c ? esp_http_client_get_status_code(c) : 0;
    if (c) esp_http_client_cleanup(c);
    if (err != ESP_OK || status != 200) {
        if (bg) set_state(ALMA_UPD_IDLE, "%s", "");   // no news is not an error; try again tomorrow
        else set_state(ALMA_UPD_FAILED, "no release info (%s, HTTP %d)", esp_err_to_name(err), status);
        goto out;
    }
    // The manifest gate runs before anything is downloaded. A manifest
    // that is not newer than the running version is not an error — it just
    // means "up to date" — so that case is checked first, and every other
    // failure (wrong board, bad URL, bad SHA-256, oversized image) is a
    // FAILED state with the reason in the message.
    alma_manifest_t m;
    char merr[96];
    if (!alma_manifest_parse(b->buf, &m, merr, sizeof(merr))) {
        set_state(ALMA_UPD_FAILED, "bad release info (%s)", merr);
    } else if (alma_manifest_ver_cmp(m.version, running) <= 0) {
        set_state(ALMA_UPD_UP_TO_DATE, "up to date (%s)", running);
    } else if (!manifest_gate(b->buf, running, &m, merr, sizeof(merr))) {
        set_state(ALMA_UPD_FAILED, "%s", merr);
    } else if (strlen(m.url) >= sizeof(s_url) || strlen(m.version) >= sizeof(s_version)) {
        set_state(ALMA_UPD_FAILED, "release info too long");
    } else {
        taskENTER_CRITICAL(&s_lock);
        snprintf(s_url, sizeof(s_url), "%s", m.url);
        snprintf(s_version, sizeof(s_version), "%s", m.version);
        snprintf(s_sha256, sizeof(s_sha256), "%s", m.sha256);
        s_size = m.size;
        taskEXIT_CRITICAL(&s_lock);
        set_state(ALMA_UPD_AVAILABLE, "%s available (%u bytes)", m.version, (unsigned)m.size);
    }
out:
    free(b);
    taskENTER_CRITICAL(&s_lock); s_running = false; taskEXIT_CRITICAL(&s_lock);
    vTaskDelete(NULL);
}

// Starts the check task unless one is running. bg: no "checking..." state, failures stay silent.
static bool start_check(bool bg) {
    taskENTER_CRITICAL(&s_lock);
    bool go = !s_running;
    if (go) s_running = true;
    taskEXIT_CRITICAL(&s_lock);
    if (!go) return false;
    if (!bg) set_state(ALMA_UPD_CHECKING, "checking...");
    // 6144 stack: TLS handshake against GitHub; do not shrink without measuring
    // the high-water mark on device. The check task has exited (and freed its
    // stack) before any install starts, so it is not what starves the OTA task.
    if (xTaskCreate(check_task, "alma_chk", 6144, (void *)(uintptr_t)bg, 4, NULL) != pdPASS) {
        taskENTER_CRITICAL(&s_lock); s_running = false; taskEXIT_CRITICAL(&s_lock);
        if (!bg) set_state(ALMA_UPD_FAILED, "could not start (heap %u, largest %u)", heap_free(), heap_largest());
        return false;
    }
    return true;
}

// Timer callback (runs in the esp_timer task: must not block). Re-arms itself.
static void bg_timer_cb(void *arg) {
    (void)arg;
    alma_upd_state_t st = alma_update_state(NULL, 0);
    bool skip = busy() || st == ALMA_UPD_AVAILABLE   // already known / working
             || heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < BG_MIN_INTERNAL_BLOCK;
    int64_t next = BG_PERIOD_US;
    if (skip) {
        next = st == ALMA_UPD_AVAILABLE ? BG_PERIOD_US : BG_RETRY_US;
    } else if (!start_check(true)) {
        next = BG_RETRY_US;
    }
    esp_timer_start_once(s_bg_timer, next);
}

bool alma_update_check(void) {
    if (busy()) return false;
    return start_check(false);
}

static void on_ota(const ota_event_t *ev, void *user) {
    (void)user;
    switch (ev->result) {
    case OTA_RESULT_APPLIED: set_state(ALMA_UPD_INSTALLING, "installed %s, restarting", ev->new_version ? ev->new_version : "?"); break;
    case OTA_RESULT_RESTARTING: {
        // CONFIG_HOMEHUB_OTA_BOOT: the request is kept in retained RAM and the
        // download runs first thing in the next boot; this boot ends in ~1.5 s.
        char ver[sizeof(s_version)];
        taskENTER_CRITICAL(&s_lock); snprintf(ver, sizeof(ver), "%s", s_version); taskEXIT_CRITICAL(&s_lock);
        set_state(ALMA_UPD_INSTALLING, "restarting to install %s, keep plugged in", ver[0] ? ver : "update");
        break;
    }
    case OTA_RESULT_SKIPPED: set_state(ALMA_UPD_FAILED, "skipped: %s (heap %u, largest %u)", ev->detail ? ev->detail : "", heap_free(), heap_largest()); break;
    case OTA_RESULT_REFUSED: set_state(ALMA_UPD_FAILED, "refused: %s (heap %u, largest %u)", ev->detail ? ev->detail : "", heap_free(), heap_largest()); break;
    default:                 set_state(ALMA_UPD_FAILED, "failed: %s (heap %u, largest %u)", ev->detail ? ev->detail : "", heap_free(), heap_largest()); break;
    }
}

static bool install_url(const char *url) {
    if (strncmp(url, ASSET_PFX, strlen(ASSET_PFX)) != 0) {
        set_state(ALMA_UPD_FAILED, "URL not allowed");
        return false;
    }
    set_state(ALMA_UPD_INSTALLING, "installing, do not power off");
    // The SDK's updater: https only, model/chip/version/signature checks. With
    // CONFIG_HOMEHUB_OTA_BOOT this restarts and downloads in a boot of its own
    // (the in-session OTA task's 16 KB internal-RAM stack does not fit alongside
    // the running session); it falls back to in-session only while the running
    // image is still pending verification, when a restart could roll it back.
    // If that boot does not install, the next install request reports its
    // outcome ("after restart: ...") instead of restarting again.
    ota_start_or_restart(url, false, on_ota, NULL);
    return true;
}

bool alma_update_install(void) {
    char url[sizeof(s_url)];
    taskENTER_CRITICAL(&s_lock);
    bool ok = s_state == ALMA_UPD_AVAILABLE && s_url[0];
    snprintf(url, sizeof(url), "%s", s_url);
    taskEXIT_CRITICAL(&s_lock);
    return ok && install_url(url);
}

bool alma_update_console(const char *line) {
    static const char P[] = "alma_update";
    if (strncmp(line, P, sizeof(P) - 1) != 0) return false;
    const char *a = line + sizeof(P) - 1;
    bool ok = true;
    if (!strcmp(a, "=check")) ok = alma_update_check();
    else if (!strcmp(a, "=install")) ok = alma_update_install();
    else if (!strncmp(a, "=url:", 5)) ok = !busy() && install_url(a + 5);   // dev/test: any asset under ASSET_PFX
    else if (strcmp(a, "?") != 0) return false;
    char m[sizeof(s_msg)];
    alma_upd_state_t st = alma_update_state(m, sizeof(m));
    char sha[sizeof(s_sha256)];
    uint32_t size;
    taskENTER_CRITICAL(&s_lock);
    snprintf(sha, sizeof(sha), "%s", s_sha256);
    size = s_size;
    taskEXIT_CRITICAL(&s_lock);
    printf("@alma_update %s state=%d running=%s heap_free=%u heap_largest=%u msg=%s\n",
           ok ? "ok" : "busy", (int)st, esp_app_get_description()->version, heap_free(), heap_largest(), m);
    if (st == ALMA_UPD_AVAILABLE) printf("@alma_update offered sha256=%.12s... size=%u\n", sha, (unsigned)size);
    fflush(stdout);
    return true;
}

void alma_update_init(void) {
#ifdef ALMA_TEST_CRASH
    // Rollback test image: dies before it can be marked valid, so the bootloader must revert it.
    ESP_LOGE(TAG, "ALMA_TEST_CRASH build: aborting on purpose");
    abort();
#endif
    const esp_timer_create_args_t ta = { .callback = bg_timer_cb, .name = "alma_bg_chk" };
    if (esp_timer_create(&ta, &s_bg_timer) == ESP_OK) esp_timer_start_once(s_bg_timer, BG_FIRST_US);
    ESP_LOGI(TAG, "ready: version %s, board %s, releases %s", esp_app_get_description()->version, BOARD_ID, RELEASES);
}
