# Sourced by the other scripts. Paths for the Orfeu project on this Mac.
export ORFEU_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export SDK_ESP32="$ORFEU_ROOT/vendor/muse-gadget-sdk/esp32"
export IDF_EXPORT="${IDF_EXPORT:-$HOME/esp/esp-idf-v6/export.sh}"
export BOARD_TARGET="s3-18"    # Waveshare ESP32-S3-Touch-AMOLED-1.8
export ESPTOOL_PY="$HOME/esp/venv/bin/python"   # venv with esptool + pyserial
export TOKEN_FILE="$HOME/.orfeu/sdk-token"      # outside the repo, chmod 600, never printed
