#!/bin/bash
# Read the board's serial log for N seconds (default 30), masking any SDK token.
# Usage: scripts/monitor.sh [seconds] [serial-port]
. "$(dirname "$0")/env.sh"
SECS="${1:-30}"; PORT="${2:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
[ -n "$PORT" ] || { echo "No board found on USB." >&2; exit 1; }
PORT="$PORT" SECS="$SECS" "$ESPTOOL_PY" - <<'PY'
import os, re, serial, time
s = serial.Serial(os.environ["PORT"], 115200, timeout=1)
end = time.time() + float(os.environ["SECS"])
while time.time() < end:
    l = s.readline().decode(errors="replace").rstrip()
    if l: print(re.sub(r"mgst_[A-Za-z0-9_\-]+", "mgst_***", l))
PY
