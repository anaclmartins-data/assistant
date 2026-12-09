// Host test for Alma OTA manifest validation (alma_manifest.c): version
// compare, manifest parsing, and the full gate (SHA-256 format, size vs
// the 4 MiB OTA slot, board match, URL allow-list, strict newer-version).
// Pure C, no ESP-IDF:
//   gcc -Wall -Wextra -Werror -I firmware/src tests/alma_manifest_test.c -o /tmp/alma_manifest_test && /tmp/alma_manifest_test
#include "alma_manifest.c"

#include <stdio.h>
#include <string.h>

#include "alma_manifest.h"

static int failures, checks;

#define CHECK(cond, ...) do { \
    checks++; \
    if (cond) { printf("ok   " __VA_ARGS__); printf("\n"); } \
    else { printf("FAIL " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static const char *GOOD =
    "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
    "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/alma-waveshare-s3-18-v0.2.7.bin\","
    "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":1234567}";

static void check_valid(const char *name, const char *json, const char *running)
{
    alma_manifest_t m;
    char err[96] = "";
    bool ok = alma_manifest_validate(json, running, "muse-gadget-waveshare-s3-18",
                                     "https://github.com/anaclmartins-data/assistant/releases/download/",
                                     ALMA_OTA_SLOT_SIZE, &m, err, sizeof(err));
    CHECK(ok, "%s accepted (%s)", name, ok ? m.version : err);
}

static void check_invalid(const char *name, const char *json, const char *running)
{
    alma_manifest_t m;
    char err[96] = "";
    bool ok = alma_manifest_validate(json, running, "muse-gadget-waveshare-s3-18",
                                     "https://github.com/anaclmartins-data/assistant/releases/download/",
                                     ALMA_OTA_SLOT_SIZE, &m, err, sizeof(err));
    CHECK(!ok && err[0], "%s refused (%s)", name, err);
}

int main(void)
{
    // Version compare.
    CHECK(alma_manifest_ver_cmp("0.2.7", "0.2.6") > 0, "0.2.7 > 0.2.6");
    CHECK(alma_manifest_ver_cmp("0.2.6", "0.2.6") == 0, "0.2.6 == 0.2.6");
    CHECK(alma_manifest_ver_cmp("0.2.6", "0.2.7") < 0, "0.2.6 < 0.2.7");
    CHECK(alma_manifest_ver_cmp("0.10.0", "0.2.7") > 0, "0.10.0 > 0.2.7 (numeric, not lexical)");
    CHECK(alma_manifest_ver_cmp("1.0.0", "0.9.9") > 0, "1.0.0 > 0.9.9");
    CHECK(alma_manifest_ver_cmp("0.2.7+g1234.dirty", "0.2.6") > 0, "build suffix ignored in compare");
    CHECK(alma_manifest_ver_cmp("garbage", "0.2.6") < 0, "unparseable version is never newer");

    // The good manifest, against the running version.
    check_valid("good manifest v0.2.7 over 0.2.6", GOOD, "0.2.6");
    check_valid("good manifest over 0.1.0", GOOD, "0.1.0");

    // Version gate: never downgrade, never reinstall the same version.
    check_invalid("same version refused", GOOD, "0.2.7");
    check_invalid("older running version refused (downgrade)", GOOD, "0.2.8");
    check_invalid("much older manifest refused",
                  "{\"version\":\"0.1.0\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.1.0/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");

    // Board gate: a manifest for another board is refused.
    check_invalid("wrong board refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18-other\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");
    check_invalid("empty board refused",
                  "{\"version\":\"0.2.7\",\"board\":\"\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");

    // URL gate: only our repo's releases.
    check_invalid("other host refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://example.com/evil.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");
    check_invalid("other repo refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/someone-else/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");
    check_invalid("http (not https) refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"http://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");

    // SHA-256 gate.
    check_invalid("short sha refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"abcd\",\"size\":100}",
                  "0.2.6");
    check_invalid("non-hex sha refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz\",\"size\":100}",
                  "0.2.6");
    check_invalid("missing sha refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"size\":100}",
                  "0.2.6");

    // Size gate: 0, missing, exactly the slot, one byte over.
    check_invalid("size 0 refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":0}",
                  "0.2.6");
    check_invalid("missing size refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}",
                  "0.2.6");
    check_valid("size exactly one slot accepted",
                "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":4194304}",
                "0.2.6");
    check_invalid("size one byte over the slot refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":4194305}",
                  "0.2.6");

    // Malformed manifests.
    check_invalid("garbage refused", "not json at all", "0.2.6");
    check_invalid("empty refused", "", "0.2.6");
    check_invalid("missing version refused",
                  "{\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");
    check_invalid("missing url refused",
                  "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\","
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":100}",
                  "0.2.6");

    // Parse alone (the device uses it to tell "up to date" from "bad").
    alma_manifest_t m;
    char err[96] = "";
    CHECK(alma_manifest_parse(GOOD, &m, err, sizeof(err)) && m.size == 1234567
          && strcmp(m.version, "0.2.7") == 0, "parse good manifest");
    CHECK(!alma_manifest_parse("not json", &m, err, sizeof(err)) && err[0], "parse garbage fails with a reason");

    if (failures) printf("FAILED: %d failure(s) of %d checks\n", failures, checks);
    else printf("ALL PASSED: %d checks, 0 failure(s)\n", checks);
    return failures != 0;
}
