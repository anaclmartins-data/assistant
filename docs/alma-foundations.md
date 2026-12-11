# Alma technical foundations — battery & sleep, settings portal, OTA safeguards

Added in the v0.2.7 foundations work (unreleased at time of writing; see
[Release flow](#release-flow)). Nothing here changes Alma's avatar, needs,
mood/growth, voice, weather outfits, care gestures, or the remote console —
it adds battery/sleep behaviour, a settings web page, and stronger update
checks. All three parts are host-tested (`tests/run_tests.sh`); the parts
that touch real hardware are listed under [Still needs the board](#still-needs-the-board).

## 1. Battery and sleep

### Reading the battery

The AXP2101 PMIC is already read by the SDK (its input task polls the PMU
every ~2 s and publishes `muse_state_power()`). Alma polls that state every
10 s (`firmware/src/alma_battery.c`) and exposes:

- `alma.status` / `alma.console` — `battery 72% 4120mV charging no (ok)`,
  or `battery none (no battery)` when no cell is fitted (percentage −1,
  voltage 0). The remote-control payload also carries `batt_pct`,
  `batt_mv`, `batt_charging`, `batt_present`, `batt_level`.
- On screen — the diagnostics line on the status screen shows the battery
  percentage when a cell is present.

**No battery fitted is the normal case today.** With no cell, everything
reports "none" and nothing changes: no warning, no sleep, no power-off.
The code never assumes a cell is connected.

### Low-battery behaviour

Thresholds follow the SDK's own battery policy (`muse_battery_policy.h`:
warn 15%, toast 10%, shutdown after 5 consecutive readings at/below the
shutdown voltage, 2% hysteresis). Alma's levels (`alma_batt_step()`):

| Level | Condition (on battery only) | What happens |
|---|---|---|
| OK | >15% | nothing |
| Warn | ≤15% | a "battery low" hint on screen (once per drop into warn) |
| Low | ≤10% | Alma goes to sleep (pet sleep + screen sleep) to stretch the charge; a tap or pickup wakes her, and plugging in USB wakes her immediately |
| Critical | ≤3300 mV for 5 consecutive readings (~50 s), or ≤5% with no voltage reading | state is saved, then a clean power-off through the SDK (`muse_input_request_power_off()`), only on battery, never on USB |

Hysteresis: once warned, the level only clears at 17% (warn + 2%); once low,
only at 12%. This stops the warn/low messages flickering when the voltage
wobbles near a threshold. The 5-reading rule for critical stops one bad
reading (a voltage dip while the speaker is on) from shutting her down.
The board's AXP2101 protection cut-out (~3 V) is the last resort; Alma's
3300 mV critical threshold is deliberately above it, and the s3-18 board
now sets `battery_shutdown_mv = 3300` in the SDK patch — previously it was
0, meaning no automatic shutdown at all.

**Why sleep, not a deeper power cut, for "low":** sleeping keeps the Muse
session and Wi-Fi alive, so Alma can still be woken and updated; the
critical power-off is the only full shutdown, and it is also how she
behaves when the battery is genuinely about to die.

### Sleep mode — light sleep, not deep sleep

Deep sleep was considered and rejected: it loses RAM state, drops Wi-Fi
and the Muse session, needs a full reboot to come back, and would break
the OTA 5-minute verify window (an update is only kept if authenticated
Muse control is reached within five minutes of booting it). The wake pin
for deep sleep on this board is also unverified.

What Alma does instead is the SDK's **light sleep** (`muse_state_set_asleep()`):
the display is put to sleep and brightness goes to 0; on battery, the
input task pauses the display and lets the CPU drop to the crystal clock
and light-sleep between polls (`CONFIG_PM_ENABLE` is on for this board);
Wi-Fi naps after 2 minutes and rejoins on wake. Pet sleep and screen
sleep are now kept in sync in one place — `alma_pet_set_sleeping()` in
`firmware/src/alma_sleep.c` flips both flags together, so the pet can
never be asleep while the screen is on, or awake while the screen is dark.
The SDK's idle screen timeout never touches the pet flag.

Needs are paused while she sleeps (the existing pet behaviour), and
waking restores them where they were.

**Waking:** touch and the BOOT/PWR buttons already wake the screen via
the SDK. **Wake-on-pickup** is new and poll-based, because the QMI8658
driver in the SDK explicitly disables interrupt routing and polls the
status register — there is no verified IMU interrupt wake source on this
board. Every handle poll that carries a real accelerometer sample compares
the gravity vector with the previous sample; if it jumps by more than the
sensitivity (default 350 mg, adjustable in settings, 100–1000 mg) Alma
wakes. The comparison is on the squared magnitude (no square root), and
the reference vector is re-set every poll, so a slow tilt — many small
steps, each under the threshold — does not wake her; only a real pickup
does. A slow tilt is also how flip-to-tumble works, and it is unchanged:
tumble detection runs on the same samples and is not gated by sleep
(it can still happen while she is awake; while asleep, a pickup wakes her
first and the tumble is then detected as usual).

Console: `>alma_sleep?` reports the state, `>alma_sleep=sleep` and
`>alma_sleep=wake` work the same as the existing `alma_pet=sleep` /
`alma_pet=wake` remote commands, which are unchanged. `alma_pet=feed`
wakes her if she was asleep (feeding a sleeping Alma used to leave the
screen dark; fixed).

### Currents and runtime — planning figures, not measurements

From the 8 Dec 2026 research (no discharge measurement on real hardware
exists yet — see [Still needs the board](#still-needs-the-board)):

| State | Draw | 1200 mAh cell (≈80% usable ≈ 960 mAh) |
|---|---|---|
| Idle, dark screen | ~75–85 mA | ~11–13 h |
| Mostly idle | ~100 mA | ~9.5 h |
| Active companion | ~150 mA | ~6.4 h |
| Talking / bright UI | ~200 mA | ~4.8 h |

So a 1200 mAh cell clears the >3 h requirement even at the highest draw
(4.8 h at 200 mA); a 1000 mAh cell is the smallest that does (4.0 h at
200 mA); a 500 mAh cell does not guarantee it. These are estimates for
choosing a cell, not promises — the real draw in light sleep, and the
real runtime, have to be measured on the board with a cell fitted.
`alma_batt_hours_left()` in the firmware uses the same 150 mA planning
figure and says so in its comment; it is not a measurement.

## 2. Settings portal — a small web page, not BLE

### Why a web portal

Muse BLE on this SDK is setup-only (Wi-Fi credentials and pairing). There
is no supported BLE characteristic for app settings, and inventing one
would mean custom GATT work on both the firmware and the phone, plus a
risk to the provisioning flow Ana already uses. A web page served by Alma
on the home Wi-Fi needs no phone app, no pairing, and no SDK changes
beyond the standard ESP-IDF HTTP server component (`esp_http_server`,
already in ESP-IDF). BLE provisioning is untouched.

### Reaching it

1. Find Alma's IP: on the status screen, or remotely with
   `>alma_portal?` (returns the URL), or in `alma.status`
   (`portal_url`, empty when Wi-Fi is not connected).
2. Open `http://<ip>/` in any browser on the same Wi-Fi network.
   Example: `http://192.168.1.23/`.

It is **LAN-only**: the portal binds to Alma's Wi-Fi address, nothing is
port-forwarded, nothing goes through the cloud, and there is no account.
The only access control is an optional 4-digit PIN, set on the page
itself. With no PIN set (the default), anyone on the home Wi-Fi can open
the page — that is the documented trade-off of a LAN page with no login,
and it matches how a home router's admin page works. With a PIN set, the
page and every settings change need `?pin=1234` (GET) or the PIN field
(POST); a wrong PIN gets a plain "wrong PIN" page and nothing changes.
The PIN is stored in NVS, never logged, never included in any JSON or
status output (the API only says `pin_set: true/false`), and can be
cleared from the page (`clear_pin=1`).

The portal retries starting every 30 s until Wi-Fi is up, so it appears
shortly after Alma connects; if Wi-Fi is down, `alma_portal?` says so
and there is nothing to open.

### What it covers

Every tweak that previously needed a reflash, all persisted in NVS
(namespace `alma`, key `settings`, versioned blob; the pet's needs are
key `pet` in the same namespace, untouched):

| Setting | Range | Default (matches current behaviour) |
|---|---|---|
| Brightness | 10–100 | 100 (SDK default) |
| Volume | 0–100 | 50 |
| Screen sleep timeout | 10–3600 s | 120 s (SDK default) |
| Quiet hours start / end | 0–23, start ≠ end | 22 / 7 |
| Weather location | Automatic (detected from the Wi-Fi network) or Manual latitude / longitude −90…90 / −180…180 | Automatic; manual fields unset (blank) — no location is assumed |
| Outfit override | auto, or 0–6 | auto |
| Tap gestures (1 pet / 2 feed / 3 sleep) | on / off | on |
| Pickup (IMU wake) sensitivity | 100–1000 mg | 350 mg |
| PIN | empty, or exactly 4 digits | empty |

Brightness, volume and screen-sleep timeout are mirrors of the SDK's own
settings: changing them calls the SDK's setters, and on first boot Alma
seeds them from the SDK's current values, so existing Settings are not
clobbered by the upgrade. Quiet hours now come from settings (the pet
previously hard-coded 22/7). The weather fetch URL is built from the
effective latitude/longitude at fetch time (manual override when set,
else the location Alma detects from the Wi-Fi network's public IP —
see `docs/ALMA.md`; before any detection and with no override there is
no location and the fetch is skipped), and the Open-Meteo timezone
follows those coordinates (`timezone=auto`). Quiet hours are separate:
they follow the phone-set UTC offset.

An outfit override applies at once: picking an outfit sets it
immediately, and switching back to auto triggers a weather refresh.
Turning tap gestures off only disables the taps — the Feed/Sleep buttons
still work. A settings change is applied only if the whole form validates;
one bad value rejects the whole submission and changes nothing (and the
page says which field was bad). Settings are also readable remotely:
`>alma_settings?` prints the current values (never the PIN).

### Files

- `firmware/src/alma_settings.{h,c}` — defaults, validation, query
  parsing, JSON, NVS load/save/apply. The pure parts are host-tested.
- `firmware/src/alma_portal.{h,c}` — the HTTP server (port 80, GET `/`,
  GET `/api/settings`, POST `/settings`).
- `firmware/src/alma_sleep.{h,c}`, `firmware/src/alma_battery.{h,c}` —
  sleep and battery, as above.
- Wiring in `firmware/patches/0001-alma-update.patch`: the five new
  sources in `main/CMakeLists.txt`, `esp_http_server` in
  `GADGET_REQUIRES`, init order in `muse_glue.c` (settings first, then
  pet, weather, handle, battery, portal, update), console dispatch in
  `sdk_token_console.c`, and `battery_shutdown_mv = 3300` for s3-18.

## 3. OTA safeguards and tests in CI

What already existed: dual 4 MiB OTA slots, the SDK's own checks (chip,
model, version, RSA signature), and rollback if authenticated Muse
control is not reached within five minutes of booting a new image. What
is new is a **manifest gate before any download**, enforced in three
places with the same rules, so a bad release fails before Alma ever
reboots into it:

- On the device: `firmware/src/alma_manifest.{h,c}` —
  `alma_manifest_validate()` runs before the SDK download starts.
- In the build: `scripts/check-manifest.py` runs at the end of
  `scripts/build-alma.sh` and fails the build on a bad manifest.
- In CI: the `host-tests` job runs the same checks, and the build job
  re-verifies the manifest and the version after building.

The gate rejects a release when any of these is true:

- the SHA-256 is missing or is not exactly 64 hex characters;
- the size is 0, missing, or larger than the 4 MiB OTA slot
  (`ALMA_OTA_SLOT_SIZE`, 4 × 1024 × 1024);
- the board does not match `muse-gadget-waveshare-s3-18`;
- the URL is not `https://github.com/anaclmartins-data/assistant/releases/download/...`
  (no other host, no other repo, no plain http);
- the version is not strictly newer than the running version
  (same version and downgrades are both refused — never a silent
  downgrade; versions compare numerically, so 0.10.0 > 0.2.7).

The device's console `?` output now prints the offered SHA prefix and
size when an update is available, so a bad offer is visible before
installing. CI also refuses to publish a version that is not newer than
the latest release (both in the version-decision step and in the
post-build manifest step), and refuses to sign with the wrong key
(the existing key-digest check).

### Host tests

`bash tests/run_tests.sh` runs everything with plain gcc — no ESP-IDF,
no board. At the time of writing: weather 30 checks, diagnostics 54
(allow-list + status lines, including the new battery/portal lines),
handling 23, OTA manifest 30, battery 39, sleep 16, settings 59 — 251
checks in total, all passing — plus the build-time manifest checker in
good and bad cases (wrong SHA, wrong board, oversized image). The weather
parser regression (the 8 Dec cold-outfit fix: the parser must search only
inside the exact `current` object) is covered by the existing weather test.

CI runs `tests/run_tests.sh` in a `host-tests` job on every push and tag,
and the firmware `build` job has `needs: host-tests` — a failing host
test stops the firmware build. A bad manifest, an oversized image, or a
version regression fails the run.

### Release flow

1. **Ana approves** the changes in chat (pushing to `main` is her
   standing preference, but only after she approves — nothing here is
   pushed yet).
2. Push to `main`. CI runs host tests, then builds with a throwaway key
   (nothing published).
3. When the build is green, **tag v0.2.7 only when Ana approves the tag**.
   Either push the tag (`git tag v0.2.7 && git push origin v0.2.7`) or
   use "Run workflow" in the Actions tab with version `0.2.7` — both
   build, sign with the real key (repository secret `ALMA_SIGNING_KEY`)
   and publish the release.
4. **Verify publication** before touching Alma: the GitHub release
   `v0.2.7` exists and contains `alma-waveshare-s3-18-v0.2.7.bin`,
   `manifest.json` and `SHA256SUMS`; the Actions run is green; the
   manifest's `version` is `0.2.7`, `board` is
   `muse-gadget-waveshare-s3-18`, and its `sha256`/`size` match the
   `.bin` (the build already checks this, and CI checks it again).
5. **Install on Alma:** Settings → About → Check for update, then
   install. Alma downloads the release, verifies the manifest (SHA,
   size, board, version) before installing, and keeps the new image
   only if authenticated Muse control is reached within five minutes —
   otherwise she rolls back to the previous slot automatically.
6. **Verify on the device:** `alma.status` should show version 0.2.7,
   a `battery …` line, and a `portal …` line with her IP; `>alma_portal?`
   returns the URL; opening it in a browser shows the settings page.
   Two consecutive wireless updates and a rollback test are still
   unvalidated as a pair — see below.

## Still needs the board

Host tests prove the logic; they cannot prove the hardware. These need
the Mac Mini and the real board, in order:

1. **Full firmware build + flash** (Mac Mini USB, or GitHub Actions
   build + OTA). The build must compile with the real ESP-IDF — the
   host tests do not compile the ESP-only parts (`alma_portal.c`,
   the ESP glue in `alma_battery.c` / `alma_sleep.c`).
2. **OTA install of v0.2.7** and `alma.status` verification (version,
   battery line, portal URL).
3. **Portal on the real device:** open the URL from `alma_portal?`,
   change brightness and the outfit override, confirm they apply and
   survive a reboot (NVS persistence).
4. **Battery, with a cell fitted:** percentage/voltage/charging in
   `alma.status`; the warn hint at ≤15%; sleep at ≤10%; that plugging
   in USB wakes her. The critical power-off at ≤3300 mV must **not**
   be tested by draining a real cell to the cut-out — it is verified by
   the sustained-reading logic in host tests, and the AXP2101
   protection is the last resort.
5. **Pickup wake on the real IMU:** pick her up while asleep and
   confirm she wakes; confirm a slow tilt does not; adjust the
   sensitivity in the portal if 350 mg is too eager or too deaf.
6. **Light-sleep current draw and real runtime:** no discharge
   measurement exists yet. Measure the draw in light sleep and the
   runtime on the fitted cell, and replace the planning figures above
   with measured ones.
7. **Two consecutive wireless updates / a rollback test** as a pair —
   still unvalidated.

## What was deliberately not done

- **No deep sleep** (loses RAM/Wi-Fi/session, breaks the OTA verify
  window; wake pin unverified).
- **No BLE settings** (BLE is setup-only in this SDK; no supported
  settings characteristic; a web portal needs no phone app).
- **No automatic deep discharge** — the critical threshold (3300 mV)
  is above the AXP2101 cut-out (~3 V), and the shutdown is clean and
  on-battery only.
- **No tutoring features** — that direction is paused; nothing here
  adds lessons or quizzes.
- **No cloud, no port forwarding, no account** for the portal.
- **No purchases, no tokens or credentials** in code or logs.
