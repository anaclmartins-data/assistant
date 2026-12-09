// Alma OTA manifest validation — pure C, no ESP-IDF, no JSON library, so it
// can be host-tested (tests/alma_manifest_test.c) and reused by the CI
// manifest check (scripts/check-manifest.py mirrors the same rules).
//
// Why this exists: alma_update.c used to accept any manifest with a version,
// board and URL. A manifest with a bad SHA-256, a size bigger than the OTA
// slot, or a version that is not newer than the running one would only fail
// later — during the download, or after a reboot. These checks run BEFORE
// any download starts, and the same rules run in CI on every build, so a bad
// release can never be published.
//
// The manifest the build writes (scripts/build-alma.sh) is:
//   {"version":"0.2.7","board":"muse-gadget-waveshare-s3-18",
//    "url":"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/alma-waveshare-s3-18-v0.2.7.bin",
//    "sha256":"<64 hex>","size":1234567}
// Slot size: the s3-18 partition table (SDK partitions_muse.csv) gives each
// OTA slot 4 MiB (0x400000). A bigger image cannot fit, whatever the SDK's
// downloader would do with it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALMA_OTA_SLOT_SIZE (4u * 1024u * 1024u)   // 4 MiB per OTA slot (partitions_muse.csv)
#define ALMA_MANIFEST_SHA_LEN 64

typedef struct {
    char version[32];
    char board[64];
    char url[256];
    char sha256[ALMA_MANIFEST_SHA_LEN + 1];
    uint32_t size;      // 0 = field absent
    bool has_sha256;
    bool has_size;
} alma_manifest_t;

// Numeric X.Y.Z compare; anything after the third number ("+g1234.dirty")
// is ignored. Returns >0 if a is newer than b, <0 if older, 0 if equal.
// Unparseable input compares as 0.0.0 (never newer).
int alma_manifest_ver_cmp(const char *a, const char *b);

// Parse the manifest JSON into *out. Returns false (and writes a short
// reason to err, if given) when a required string field is missing, the
// size is not a number, or the JSON is malformed. The SHA-256 is NOT
// validated here — that is alma_manifest_validate()'s job, so a caller can
// tell "could not read it" apart from "read it, and it is wrong".
bool alma_manifest_parse(const char *json, alma_manifest_t *out, char *err, size_t err_cap);

// Full gate: parse + every safeguard. Fails (with a reason in err) when:
//   - version / board / url / sha256 / size is missing or malformed
//   - sha256 is not exactly 64 lowercase/uppercase hex characters
//   - size is 0 or larger than slot_size (the OTA slot; pass
//     ALMA_OTA_SLOT_SIZE on the device)
//   - board does not match board_id (wrong-board image)
//   - url does not start with url_prefix (must stay under our releases)
//   - version is not strictly newer than running_version (never downgrade,
//     never "update" to the same version)
bool alma_manifest_validate(const char *json, const char *running_version,
                            const char *board_id, const char *url_prefix,
                            uint32_t slot_size, alma_manifest_t *out,
                            char *err, size_t err_cap);
