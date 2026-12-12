#!/bin/bash
# Run every Alma host test (pure C, no ESP-IDF, no board needed).
# From the repo root: bash tests/run_tests.sh
# Exits non-zero when any test fails. CI runs this before the firmware build.
set -euo pipefail
cd "$(dirname "$0")/.."

run() {
    echo "== $1"
    shift
    "$@"
}

run "weather (mapping + parser regression)" \
    bash -c 'gcc -Wall -Wextra -I firmware/src tests/alma_weather_test.c -o /tmp/alma_weather_test && /tmp/alma_weather_test'

run "diagnostics (console allow-list + status)" \
    bash -c 'gcc -Wall -Wextra -Werror -DALMA_WEATHER_HOST_TEST -DALMA_LEARN_HOST_TEST -I firmware/src firmware/src/alma_diag.c firmware/src/alma_weather.c firmware/src/alma_learn.c tests/alma_diag_test.c -o /tmp/alma_diag_test && /tmp/alma_diag_test'

run "handling (flip to tumble + plug surprise)" \
    bash -c 'gcc -Wall -Werror -DALMA_HANDLE_HOST_TEST -I firmware/src firmware/src/alma_handle.c tests/alma_handle_test.c -o /tmp/alma_handle_test && /tmp/alma_handle_test'

run "OTA manifest (version/board/URL/SHA/size gates)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_manifest_test.c -o /tmp/alma_manifest_test && /tmp/alma_manifest_test'

run "battery (thresholds + sustained-critical + runtime)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_battery_test.c -o /tmp/alma_battery_test && /tmp/alma_battery_test'

run "sleep (wake-on-pickup classifier)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_sleep_test.c -o /tmp/alma_sleep_test && /tmp/alma_sleep_test'

run "settings (defaults + validation + query parsing + JSON + migration)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_settings_test.c -o /tmp/alma_settings_test && /tmp/alma_settings_test'

run "rituals (state machine + lines + lullaby)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_ritual_test.c -o /tmp/alma_ritual_test && /tmp/alma_ritual_test'

run "spinner (physics + drag/fling + reward/best + entry)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_spinner_test.c -o /tmp/alma_spinner_test -lm && /tmp/alma_spinner_test'

run "intentions (morning prompt + ticks + breathing + lines)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_intentions_test.c -o /tmp/alma_intentions_test -lm && /tmp/alma_intentions_test'

run "outfit (choice names + weather arbitration + picker state)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_outfit_test.c -o /tmp/alma_outfit_test && /tmp/alma_outfit_test'

run "pomodoro (timer cycle + long break + pause/cancel + settings v7)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_pomodoro_test.c -o /tmp/alma_pomodoro_test && /tmp/alma_pomodoro_test'

run "learn English (modes + phrases + level + panel/ask state + label parser)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_learn_test.c -o /tmp/alma_learn_test && /tmp/alma_learn_test'

run "location (geo parse + fallback chain + URL + retry)" \
    bash -c 'gcc -Wall -Wextra -Werror -I firmware/src tests/alma_location_test.c -o /tmp/alma_location_test && /tmp/alma_location_test'

run "manifest script (build-time check, good + bad cases)" \
    bash -c 'set -e
        printf "x" > /tmp/alma_fake.bin
        SHA=$(shasum -a 256 /tmp/alma_fake.bin | cut -d" " -f1)
        printf "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\",\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\",\"sha256\":\"$SHA\",\"size\":1}" > /tmp/alma_manifest_good.json
        python3 scripts/check-manifest.py /tmp/alma_manifest_good.json /tmp/alma_fake.bin 0.2.7
        printf "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\",\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\",\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"size\":1}" > /tmp/alma_manifest_bad.json
        if python3 scripts/check-manifest.py /tmp/alma_manifest_bad.json /tmp/alma_fake.bin 0.2.7 2>/dev/null; then echo "FAIL: bad SHA was accepted"; exit 1; fi
        printf "{\"version\":\"0.2.7\",\"board\":\"other-board\",\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\",\"sha256\":\"$SHA\",\"size\":1}" > /tmp/alma_manifest_bad2.json
        if python3 scripts/check-manifest.py /tmp/alma_manifest_bad2.json /tmp/alma_fake.bin 0.2.7 2>/dev/null; then echo "FAIL: wrong board was accepted"; exit 1; fi
        printf "{\"version\":\"0.2.7\",\"board\":\"muse-gadget-waveshare-s3-18\",\"url\":\"https://github.com/anaclmartins-data/assistant/releases/download/v0.2.7/x.bin\",\"sha256\":\"$SHA\",\"size\":4194305}" > /tmp/alma_manifest_bad3.json
        if python3 scripts/check-manifest.py /tmp/alma_manifest_bad3.json /tmp/alma_fake.bin 0.2.7 2>/dev/null; then echo "FAIL: oversized image was accepted"; exit 1; fi
        echo "check-manifest good/bad cases ok"'

echo "ALL HOST TESTS PASSED"
