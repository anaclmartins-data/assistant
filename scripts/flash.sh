#!/bin/bash
# Flash the Muse build. Refuses to run unless the factory recovery image is present and intact.
# Usage: scripts/flash.sh [serial-port]
set -e
. "$(dirname "$0")/env.sh"
IMG="$ALMA_ROOT/recovery/waveshare-s3-amoled-1.8_factory_16MB.bin"
( cd "$ALMA_ROOT/recovery" && shasum -a 256 -c "$(basename "$IMG").sha256" ) \
  || { echo "Recovery image missing or corrupted: NOT flashing." >&2; exit 1; }
cd "$SDK_ESP32" && tools/muse/board.sh flash "$BOARD_TARGET" ${1:+"$1"}
