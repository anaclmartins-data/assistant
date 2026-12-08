#!/bin/bash
# Build s3-18 with the Orfeu overlay (firmware/sdkconfig.orfeu) into a separate build dir.
# Mirrors tools/muse/board.sh's idf.py call without modifying the pinned SDK.
set -e
. "$(dirname "$0")/env.sh"
. "$IDF_EXPORT" >/dev/null 2>&1
cd "$SDK_ESP32"
B=build-orfeu-s3-18
rm -rf managed_components dependencies.lock
mkdir -p $B
idf.py -B $B -DIDF_TARGET=esp32s3 -DSDKCONFIG=$B/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;devices/sdkconfig.muse;devices/sdkconfig.muse-waveshare-s3-18;$ORFEU_ROOT/firmware/sdkconfig.orfeu" \
  build > $B/build.log 2>&1 || { grep -E "error:|undefined" $B/build.log | head; tail -5 $B/build.log; exit 1; }
rm -rf managed_components dependencies.lock
grep -E "^CONFIG_MUSE_REALTIME_VOICE=" $B/sdkconfig
grep -E "binary size" $B/build.log | tail -2
