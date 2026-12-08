#!/bin/bash
# Put the original Waveshare factory firmware back (overwrites everything on the 16 MB flash).
# Usage: scripts/restore-factory.sh /dev/cu.usbmodemXXXX
set -e
. "$(dirname "$0")/env.sh"
PORT="${1:?give the serial port, e.g. /dev/cu.usbmodem21201 (ls /dev/cu.usbmodem*)}"
IMG="$ORFEU_ROOT/recovery/waveshare-s3-amoled-1.8_factory_16MB.bin"
( cd "$ORFEU_ROOT/recovery" && shasum -a 256 -c "$(basename "$IMG").sha256" )
"$ESPTOOL_PY" -m esptool --chip esp32s3 -p "$PORT" -b 460800 write-flash 0 "$IMG"
