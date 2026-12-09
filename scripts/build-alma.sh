#!/bin/bash
# Build a signed Alma image for the Waveshare ESP32-S3-Touch-AMOLED-1.8 and write the release files.
# Usage: scripts/build-alma.sh <version X.Y.Z> [--crash]
#   --crash   test image that aborts at boot (proves bootloader rollback); never release it as latest.
# Signing key: $ALMA_SIGNING_KEY_FILE (default ~/.alma/signing_key.pem; in CI it is written from a secret).
# Output: dist/alma-waveshare-s3-18-v<ver>.bin, dist/manifest.json, dist/SHA256SUMS
# The pinned SDK is patched temporarily (firmware/patches + firmware/src) and always restored.
set -euo pipefail
. "$(dirname "$0")/env.sh"
VER="${1:?version, e.g. 0.1.1}"; shift || true
CRASH=""; [ "${1:-}" = "--crash" ] && CRASH="-DALMA_TEST_CRASH=1"
[[ "$VER" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "version must be X.Y.Z" >&2; exit 2; }
KEY="${ALMA_SIGNING_KEY_FILE:-$HOME/.alma/signing_key.pem}"
[ -s "$KEY" ] || { echo "signing key not found: $KEY" >&2; exit 2; }
REPO="${ALMA_REPO:-anaclmartins-data/assistant}"
SDK="$ALMA_ROOT/vendor/muse-gadget-sdk"
PROFILE="${ALMA_PROFILE:-waveshare-s3-18}"   # other values are for negative tests only (wrong-board image)
B=build-alma-${PROFILE#waveshare-}
NAME="alma-$PROFILE-v$VER"

restore() { git -C "$SDK" checkout -q -- . 2>/dev/null || true; rm -f "$SDK_ESP32"/main/alma_*.[ch]; rm -rf "$SDK_ESP32/components/muse/avatar" "$SDK_ESP32/components/alma_control"; }
trap restore EXIT
[ -z "$(git -C "$SDK" status --porcelain)" ] || { echo "SDK checkout is not clean; refusing to patch" >&2; exit 3; }
git -C "$SDK" apply "$ALMA_ROOT/firmware/patches/0001-alma-update.patch"
cp "$ALMA_ROOT"/firmware/src/alma_*.[ch] "$SDK_ESP32/main/"
# Alma remote diagnostics/console: the SDK's supported product-control hook
# (esp32/docs/product-integration.md). The component is copied into the
# SDK tree like the main/ sources above; the three -D flags below select it
# (all three together, or all absent). Without them the build is unchanged
# and alma.status / alma.console are simply not advertised.
cp -r "$ALMA_ROOT/firmware/control/alma_control" "$SDK_ESP32/components/"
# Alma's avatar (drawn by Muse via the SDK avatar tool; the SDK build uses this file in place of the default).
mkdir -p "$SDK_ESP32/components/muse/avatar" && cp "$ALMA_ROOT/firmware/avatar/muse_pixel.c" "$SDK_ESP32/components/muse/avatar/muse_pixel.c"

. "$IDF_EXPORT" >/dev/null 2>&1
cd "$SDK_ESP32"
rm -rf managed_components dependencies.lock "$B/sdkconfig"
mkdir -p "$B"
printf 'CONFIG_SECURE_BOOT_SIGNING_KEY="%s"\n' "$KEY" > "$B/alma-key.cfg"
idf.py -B "$B" -DIDF_TARGET=esp32s3 -DSDKCONFIG="$B/sdkconfig" -DPROJECT_VER="$VER" ${CRASH} \
  -DPRODUCT_CONTROL_COMPONENT=alma_control \
  -DPRODUCT_CONTROL_EXTENSION_HEADER=alma_control_extension.h \
  -DPRODUCT_CONTROL_EXTENSION_IMPL=alma_control_extension.inc \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;devices/sdkconfig.muse;devices/sdkconfig.muse-$PROFILE;$ALMA_ROOT/firmware/sdkconfig.alma;$SDK_ESP32/$B/alma-key.cfg" \
  build > "$B/build.log" 2>&1 || { grep -E "error:|undefined" "$B/build.log" | head; tail -5 "$B/build.log"; exit 1; }
rm -rf managed_components dependencies.lock

OUT="$ALMA_ROOT/dist"; mkdir -p "$OUT"
cp "$B/muse-gadget.bin" "$OUT/$NAME.bin"
SHA=$(shasum -a 256 "$OUT/$NAME.bin" | cut -d' ' -f1); SIZE=$(wc -c < "$OUT/$NAME.bin" | tr -d ' ')
MODEL=$(sed -n 's/^CONFIG_MUSE_DEVICE_MODEL_ID="\(.*\)"/\1/p' "$B/sdkconfig")
cat > "$OUT/manifest.json" <<JSON
{"version":"$VER","board":"$MODEL","url":"https://github.com/$REPO/releases/download/v$VER/$NAME.bin","sha256":"$SHA","size":$SIZE}
JSON
( cd "$OUT" && shasum -a 256 "$NAME.bin" > SHA256SUMS )
# OTA safeguard: the manifest must describe this exact image (SHA-256 and
# size recomputed from the file), and the image must fit the 4 MiB OTA slot.
# scripts/check-manifest.py enforces the same rules the device's manifest
# gate (alma_manifest.c) and CI enforce, so a bad release fails the build
# here instead of failing on Alma after a reboot.
python3 "$ALMA_ROOT/scripts/check-manifest.py" "$OUT/manifest.json" "$OUT/$NAME.bin" "$VER" || exit 1
echo "built $NAME.bin ($SIZE bytes) sha256=$SHA board=$MODEL ${CRASH:+[CRASH TEST IMAGE]}"
grep -E "binary size" "$B/build.log" | tail -1
