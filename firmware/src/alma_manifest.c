// Alma OTA manifest validation. Pure C: no ESP-IDF, no heap allocation.
#include "alma_manifest.h"

#include <stdio.h>
#include <string.h>

int alma_manifest_ver_cmp(const char *a, const char *b)
{
    long x[3] = {0}, y[3] = {0};
    if (a) sscanf(a, "%ld.%ld.%ld", &x[0], &x[1], &x[2]);
    if (b) sscanf(b, "%ld.%ld.%ld", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; i++) {
        if (x[i] != y[i]) return x[i] > y[i] ? 1 : -1;
    }
    return 0;
}

// Find "key":"value" in json and copy the string value (no escapes expected
// in our manifest: versions, board ids and URLs contain none).
static bool find_string(const char *json, const char *key, char *out, size_t cap)
{
    char pat[40];
    if (snprintf(pat, sizeof(pat), "\"%s\"", key) < 0 || cap == 0) return false;
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '"') return false;
    p++;
    size_t n = 0;
    while (p[n] && p[n] != '"' && n + 1 < cap) {
        out[n] = p[n];
        n++;
    }
    if (p[n] != '"') return false;   // value did not fit, or was unterminated
    out[n] = '\0';
    return true;
}

// Find "key":<number> in json. The value must be a plain JSON number.
static bool find_number(const char *json, const char *key, uint32_t *out)
{
    char pat[40];
    if (snprintf(pat, sizeof(pat), "\"%s\"", key) < 0) return false;
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p < '0' || *p > '9') return false;
    unsigned long v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (unsigned long)(*p - '0');
        if (v > 0xFFFFFFFFUL) return false;
        p++;
    }
    *out = (uint32_t)v;
    return true;
}

static bool is_hex64(const char *s)
{
    if (!s || strlen(s) != ALMA_MANIFEST_SHA_LEN) return false;
    for (int i = 0; i < ALMA_MANIFEST_SHA_LEN; i++) {
        char c = s[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
}

bool alma_manifest_parse(const char *json, alma_manifest_t *out, char *err, size_t err_cap)
{
    if (!json || !out) {
        set_err(err, err_cap, "no manifest");
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!find_string(json, "version", out->version, sizeof(out->version))) {
        set_err(err, err_cap, "manifest has no version");
        return false;
    }
    if (!find_string(json, "board", out->board, sizeof(out->board))) {
        set_err(err, err_cap, "manifest has no board");
        return false;
    }
    if (!find_string(json, "url", out->url, sizeof(out->url))) {
        set_err(err, err_cap, "manifest has no url");
        return false;
    }
    out->has_sha256 = find_string(json, "sha256", out->sha256, sizeof(out->sha256));
    out->has_size = find_number(json, "size", &out->size);
    return true;
}

bool alma_manifest_validate(const char *json, const char *running_version,
                            const char *board_id, const char *url_prefix,
                            uint32_t slot_size, alma_manifest_t *out,
                            char *err, size_t err_cap)
{
    alma_manifest_t m;
    alma_manifest_t *dst = out ? out : &m;
    if (!alma_manifest_parse(json, dst, err, err_cap)) return false;
    if (!dst->has_sha256) {
        set_err(err, err_cap, "manifest has no sha256");
        return false;
    }
    if (!is_hex64(dst->sha256)) {
        set_err(err, err_cap, "manifest sha256 is not 64 hex chars");
        return false;
    }
    if (!dst->has_size) {
        set_err(err, err_cap, "manifest has no size");
        return false;
    }
    if (dst->size == 0) {
        set_err(err, err_cap, "manifest size is 0");
        return false;
    }
    if (dst->size > slot_size) {
        set_err(err, err_cap, "firmware is bigger than the OTA slot");
        return false;
    }
    if (board_id && strcmp(dst->board, board_id) != 0) {
        set_err(err, err_cap, "release is for another board");
        return false;
    }
    if (url_prefix && strncmp(dst->url, url_prefix, strlen(url_prefix)) != 0) {
        set_err(err, err_cap, "release URL not allowed");
        return false;
    }
    if (running_version && alma_manifest_ver_cmp(dst->version, running_version) <= 0) {
        set_err(err, err_cap, "release is not newer than the running version");
        return false;
    }
    return true;
}
