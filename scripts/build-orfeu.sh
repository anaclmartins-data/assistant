#!/bin/bash
# Build a signed Orfeu image for the Waveshare ESP32-S3-Touch-AMOLED-1.8 and write the release files.
# Usage: scripts/build-orfeu.sh <version X.Y.Z> [--crash]
#   --crash   test image that aborts at boot (proves bootloader rollback); never release it as latest.
# Signing key: $ORFEU_SIGNING_KEY_FILE (default ~/.orfeu/signing_key.pem; in CI it is written from a secret).
# Output: dist/orfeu-waveshare-s3-18-v<ver>.bin, dist/manifest.json, dist/SHA256SUMS
# The pinned SDK is patched temporarily (firmware/patches + firmware/src) and always restored.
set -euo pipefail
. "$(dirname "$0")/env.sh"
VER="${1:?version, e.g. 0.1.1}"; shift || true
CRASH=""; [ "${1:-}" = "--crash" ] && CRASH="-DORFEU_TEST_CRASH=1"
[[ "$VER" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "version must be X.Y.Z" >&2; exit 2; }
KEY="${ORFEU_SIGNING_KEY_FILE:-$HOME/.orfeu/signing_key.pem}"
[ -s "$KEY" ] || { echo "signing key not found: $KEY" >&2; exit 2; }
REPO="${ORFEU_REPO:-anaclmartins-data/assistant}"
SDK="$ORFEU_ROOT/vendor/muse-gadget-sdk"
B=build-orfeu-s3-18
NAME="orfeu-waveshare-s3-18-v$VER"

restore() { git -C "$SDK" checkout -q -- . 2>/dev/null || true; rm -f "$SDK_ESP32/main/orfeu_update.c" "$SDK_ESP32/main/orfeu_update.h"; }
trap restore EXIT
[ -z "$(git -C "$SDK" status --porcelain)" ] || { echo "SDK checkout is not clean; refusing to patch" >&2; exit 3; }
git -C "$SDK" apply "$ORFEU_ROOT/firmware/patches/0001-orfeu-update.patch"
cp "$ORFEU_ROOT"/firmware/src/orfeu_update.[ch] "$SDK_ESP32/main/"

. "$IDF_EXPORT" >/dev/null 2>&1
cd "$SDK_ESP32"
rm -rf managed_components dependencies.lock "$B/sdkconfig"
mkdir -p "$B"
printf 'CONFIG_SECURE_BOOT_SIGNING_KEY="%s"\n' "$KEY" > "$B/orfeu-key.cfg"
idf.py -B "$B" -DIDF_TARGET=esp32s3 -DSDKCONFIG="$B/sdkconfig" -DPROJECT_VER="$VER" ${CRASH} \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;devices/sdkconfig.muse;devices/sdkconfig.muse-waveshare-s3-18;$ORFEU_ROOT/firmware/sdkconfig.orfeu;$SDK_ESP32/$B/orfeu-key.cfg" \
  build > "$B/build.log" 2>&1 || { grep -E "error:|undefined" "$B/build.log" | head; tail -5 "$B/build.log"; exit 1; }
rm -rf managed_components dependencies.lock

OUT="$ORFEU_ROOT/dist"; mkdir -p "$OUT"
cp "$B/muse-gadget.bin" "$OUT/$NAME.bin"
SHA=$(shasum -a 256 "$OUT/$NAME.bin" | cut -d' ' -f1); SIZE=$(wc -c < "$OUT/$NAME.bin" | tr -d ' ')
MODEL=$(sed -n 's/^CONFIG_MUSE_DEVICE_MODEL_ID="\(.*\)"/\1/p' "$B/sdkconfig")
cat > "$OUT/manifest.json" <<JSON
{"version":"$VER","board":"$MODEL","url":"https://github.com/$REPO/releases/download/v$VER/$NAME.bin","sha256":"$SHA","size":$SIZE}
JSON
( cd "$OUT" && shasum -a 256 "$NAME.bin" > SHA256SUMS )
echo "built $NAME.bin ($SIZE bytes) sha256=$SHA board=$MODEL ${CRASH:+[CRASH TEST IMAGE]}"
grep -E "binary size" "$B/build.log" | tail -1
