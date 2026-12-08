#!/bin/bash
# Send your Muse SDK token to the board over USB serial (it is stored in the board's NVS).
# Create the token file WITHOUT typing the token anywhere visible:
#   1. Copy the token in your browser (gadgets.muse.ai/settings/sdk-tokens).
#   2. mkdir -p ~/.orfeu && pbpaste > ~/.orfeu/sdk-token && chmod 600 ~/.orfeu/sdk-token
# Then: scripts/set-token.sh [serial-port]
set -e
. "$(dirname "$0")/env.sh"
[ -s "$TOKEN_FILE" ] || { echo "No token file at $TOKEN_FILE (see the comments in this script)." >&2; exit 1; }
PORT="${1:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
[ -n "$PORT" ] || { echo "No board found on USB." >&2; exit 1; }
TOKEN_FILE="$TOKEN_FILE" PORT="$PORT" "$ESPTOOL_PY" - <<'PY'
import os, re, serial, time
tok = open(os.environ["TOKEN_FILE"]).read().strip()
if not re.fullmatch(r"mgst_[A-Za-z0-9_\-]+", tok):
    raise SystemExit("The token file does not look like an SDK token (should start with mgst_).")
s = serial.Serial(os.environ["PORT"], 115200, timeout=1)
s.write((">sdk_token=" + tok + "\n").encode())
end = time.time() + 15
while time.time() < end:
    line = s.readline().decode(errors="replace").strip()
    if "@sdk_token" in line:
        print(line.replace(tok, "mgst_***"))   # never print the token
        break
else:
    print("No answer from the board (is Muse firmware running?).")
PY
