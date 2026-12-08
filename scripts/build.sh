#!/bin/bash
# Build the unmodified Muse firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.8.
set -e
. "$(dirname "$0")/env.sh"
cd "$SDK_ESP32" && tools/muse/board.sh build "$BOARD_TARGET"
