#!/bin/bash
# Dev/test: install one named asset from a release tag, show the outcome, then the board's state.
# Usage: scripts/ota-test.sh <tag> <asset> [seconds-to-watch]
. "$(dirname "$0")/env.sh"
TAG="${1:?tag}"; ASSET="${2:?asset}"; SECS="${3:-90}"
URL="https://github.com/${ALMA_REPO:-anaclmartins-data/assistant}/releases/download/$TAG/$ASSET"
PORT=$(ls /dev/cu.usbmodem* | head -1)
"$ESPTOOL_PY" - "$PORT" "$URL" "$SECS" <<'PY'
import sys, serial, time, re
port, url, secs = sys.argv[1], sys.argv[2], float(sys.argv[3])
s = serial.Serial(port, 115200, timeout=0.5)
s.write((">alma_update=url:" + url + "\n").encode())
end = time.time() + secs
pat = r"@alma|alma\.update: (state|ready)|incoming version|link\.ota: (applied|image|.*(fail|refus|skip))|esp_image: .*(rror|invalid|mismatch)|Signature|signature|rollback|Rollback|aborting|abort\(\)|Rebooting|boot: (Loaded|Partition|.*ota)|validated|invalid"
while time.time() < end:
    try: l = s.readline().decode(errors="replace").rstrip()
    except Exception:
        time.sleep(1)
        try: s = serial.Serial(port, 115200, timeout=0.5)
        except Exception: pass
        continue
    if l and "hb t=" not in l and re.search(pat, l): print(l[:170])
PY
