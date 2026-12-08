#!/bin/bash
# Send one console line (e.g. ">orfeu_update?") and print the board's "@..." replies and update logs.
# Usage: scripts/console.sh '>orfeu_update=check' [seconds] [port]
. "$(dirname "$0")/env.sh"
LINE="${1:?line}"; SECS="${2:-8}"; PORT="${3:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
[ -n "$PORT" ] || { echo "No board on USB." >&2; exit 1; }
PORT="$PORT" LINE="$LINE" SECS="$SECS" "$ESPTOOL_PY" - <<'PY'
import os, re, serial, time
s = serial.Serial(os.environ["PORT"], 115200, timeout=0.5)
s.write((os.environ["LINE"] + "\n").encode())
end = time.time() + float(os.environ["SECS"])
while time.time() < end:
    l = s.readline().decode(errors="replace").rstrip()
    if l and re.search(r"^@|orfeu|link\.ota|ota", l): print(re.sub(r"mgst_[A-Za-z0-9_\-]+", "mgst_***", l))
PY
