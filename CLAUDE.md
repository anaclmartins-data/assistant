# Project Alma

Portable, expressive AI companion inspired by Muse Charm. Companion: Alma — Ana's friend and personal assistant first, a Tamagotchi-like companion with needs, mood and growth. Role for Claude: lead embedded systems and AI engineer.

## Hardware
- Waveshare ESP32-S3-Touch-AMOLED-1.8 (this unit is the **V2**: CO5300 display + CST820 touch; ESP32-S3R8,
  16 MB flash, 8 MB octal PSRAM, ES8311 codec, AXP2101 PMU, QMI8658 IMU, TCA9554 IO expander).
- USB: chip's native USB Serial/JTAG (VID:PID 303a:1001), shows up as `/dev/cu.usbmodemXXXX`.
- Dev machine: Mac mini (M4, 24 GB). Eventual primary dev interface: iPhone.

## Product vision
Alma, a friend and personal assistant. Animated expressions and personality; touch and movement interaction;
portable battery operation; wireless firmware updates. Her look reflects the weather where Ana is.
See `docs/ALMA.md` for Alma's full design, personality, weather outfits, voice and Tamagotchi plan.

First purpose: teach English to native European Portuguese speakers through natural voice conversations —
personalised lessons, grammar and pronunciation feedback, persistent memory and progress. Paused 2026-12-08 in
favour of friend/assistant first, then reopened by Ana 2026-12-12 as the Learn English menu option (below):
tutoring only inside a session Ana starts herself, never Alma's default behaviour.

## Technical principles
- Reuse the official Muse Gadget SDK where possible (pinned submodule `vendor/muse-gadget-sdk`).
- Initially keep Muse's cloud services (minimise recurring cost). Verify service availability, SDK
  restrictions and hardware compatibility BEFORE implementing.
- No paid infrastructure unless the user explicitly approves.
- GitHub for version control and automated firmware builds. Secure wireless (OTA) updates so development can
  continue from an iPhone.
- Modular architecture: the AI backend must be replaceable later.
- Never expose tokens or credentials (SDK token, Wi-Fi password, API keys): never commit, log or paste them.
- Always preserve a working USB recovery path.

## Working method (every phase)
1. Explain the approach. 2. Identify dependencies, risks, limitations. 3. Implement the smallest working
solution. 4. Compile and test. 5. Give clear physical-device test instructions. 6. Document. 7. Commit working
changes. **Do not start the next phase until the current one is validated by the user.**
The user is technical but new to embedded hardware: automate everything possible, explain every physical
action (cables, buttons, apps). Inspect real SDK source and official docs; never assume a capability exists.
Install tools only with the user's approval.

## Constraints learned (Phase 1, 2026-12-08, details in docs/PHASE-1-FINDINGS.md)
- SDK pinned at muse-gadget-sdk `69256cc` (2026-12-07). Needs **ESP-IDF v6.0.3 exactly**.
- Our board is supported: build target `tools/muse/board.sh build s3-18` (profile `waveshare-s3-18`,
  `CONFIG_MUSE_BOARD_WAVESHARE_S3_18`). SDK status is "(unverified)", there is no prebuilt web-flasher image
  for it, and the BSP claims to detect V2 (CO5300/CST820) at runtime.
- Interaction on this board is push-to-talk (BOOT button / touch), not a wake word (opt-in `hey_muse` wake word
  exists, off by default).
- Muse's flash layout (dual 4 MB OTA slots, NVS at 0x11000) replaces the Waveshare factory layout: flashing
  Muse firmware overwrites the factory firmware. Restore with the verified 16 MB image (docs/RECOVERY.md).
- SDK token terms: personal, non-commercial; max 50 devices; may not be sold; "not a supported product", may
  stop working at any time; circumventing restrictions is prohibited. Cost, region (Portugal/EU) and language
  support (pt-PT / English) of the Muse service are NOT stated anywhere public: must be tested with a real
  account. Treat the cloud dependency as fragile and keep the backend replaceable.
- `CONFIG_HOMEHUB_CUSTOM_SERVER_HOSTS` exists but is "development only"; replacing Muse's backend may conflict
  with the token terms. Check before relying on it. A fully local alternative (own Mac server) was already
  prototyped in `~/esp/buddy/server` + `~/esp/robot_eyes` (Whisper + Ollama + macOS voices) and is the fallback.

## Repo layout
- `vendor/muse-gadget-sdk/`  pinned upstream SDK (git submodule, do not edit)
- `docs/`  architecture, findings, recovery, per-phase notes, Alma design
- `prompts/`  Alma prompt and follow-up prompts (avatar, games/growth, proactive, wireless updates)
- `recovery/`  factory flash image (git-ignored, 16 MB) + checksum
- `firmware/` (later) our build config / patches on top of the SDK

## Phase status
- Phase 1 (research, repo, recovery): done, committed.
- Phase 2 (toolchain + unmodified build): done. ESP-IDF v6.0.3 in ~/esp/esp-idf-v6; `scripts/build.sh` builds s3-18 (~2 min, 2.3 MB of 4 MB slot).
- Phase 3 (flash, pair, test): flashed unmodified Muse firmware 2026-12-08; boots, mic self-test OK, BLE advertising for setup. Paired and connected 2026-12-08 09:16, spoken replies working by 09:22. Device went offline 09:44 (lost Wi-Fi, "Set up Wi-Fi" screen), reconnected 10:17 after Wi-Fi re-setup via Bluetooth. Firmware `1.0.0+g69256cc9`, Wi-Fi "Hyperoptic Fibre D903 2.4". Scripts: scripts/{build,flash,set-token,monitor,restore-factory}.sh
- Firmware 0.1.x: signed OTA working (see Wireless updates below).
- Next: Alma — see `prompts/alma-prompt.md` (permanent avatar, weather outfits, Tamagotchi MVP), then `prompts/alma-followup-prompts.md` (games/growth, proactive, wireless updates), one prompt at a time.
- Battery: no exact 402428 MX1.25 cell found in UK searches 2026-12-08. Closest: Pi Hut PKCell 150 mAh, £5.40 + £12.50 DHL to SE18 6FT. Do not purchase without Ana's approval. **Battery/sleep foundations (v0.2.7, unreleased, not pushed yet):** see "Technical foundations" below and `docs/alma-foundations.md`. No battery is fitted; the code degrades gracefully (reports "none") and never assumes a cell. **Sleepy/wake rituals (same unreleased v0.2.7, local branch `alma-rituals`):** goodnight wind-down (sleepy face, line, soft original 3-note lullaby, then light sleep) and morning wake greeting, configurable in the portal; see `docs/alma-rituals.md`. The firmware cannot make Alma speak a line on its own — ritual words are on screen, and Muse says them out loud (prompts updated to match). **Fidget spinner game (same unreleased v0.2.7, local branch `alma-fidget-spinner`):** first game — hold Alma's face ~1 s to open a 3-lobed pixel-art spinner, flick to spin (real physics, RPM readout, best in NVS), a ≥300 RPM spin earns happiness +3 / energy −1, soft tick sound, X / Sleep / 60 s idle / falling asleep to exit; settings v3 adds game + sound toggles in the portal; see `docs/alma-fidget-spinner.md`. **Morning intentions mind coach (same unreleased v0.2.7, local branch `alma-morning-intentions`):** after the wake greeting, in the gentle-wake window 06:00–10:00, Alma prompts "What are your top 3 intentions today?" once a day; Ana speaks them via the normal voice path, Muse (cloud) repeats them back, ticks them on screen (`alma_intentions=tick:N` / `=done` over the console) and turns them into Google Calendar focus blocks for that day — Alma cannot read or write the calendar herself. Journal prompt + 2-minute breathing (circle grows/shrinks, soft tones, skippable); settings v4 adds intentions / breathing / journal toggles in the portal; no streaks, kind about missed days; see `docs/alma-morning-intentions.md` and `prompts/alma-daily-routine.md` §2. The 06:00 chat cron `alma-morning-intentions` is the stopgap until this firmware is installed — do not change or delete it. **Pomodoro timer (on `main`, unreleased, no tag):** a Pomodoro row on the SDK settings home menu opens a focus/break timer panel on the face (tap to pause/resume, X to cancel, 25/5/15 defaults settable in the portal, long break after 4 focus sessions, happiness +3 / energy −1 per completed focus, chirp + happy bounce at break start); the 1 s esp_timer engine keeps counting with the screen dark and the chirp still fires; settings v5 adds the three lengths; see `docs/alma-pomodoro.md`. **Spinner + Outfit menu rows (2026-12-11, on `main`, unreleased, same release as Pomodoro):** Alma's menu rows are grouped Pomodoro / Spinner / Outfit. Spinner row shows best RPM and opens the game (long-press entry unchanged; never opens over the Pomodoro panel). Outfit row shows the current choice and opens a picker list (Auto/None/Rain/Sun/Cold/Snow/Wind/Night, tick on current); a manual pick persists via the existing settings `outfit_override` (same value as the portal select — no settings version bump) and the weather fetch never stomps it; Auto triggers an immediate weather refresh. `alma_pet=outfit:N` is now a persisting manual pick, `alma_pet=outfit:auto` returns to weather (allow-list extended). New `firmware/src/alma_outfit.{h,c}` + `tests/alma_outfit_test.c` (52 checks). On-device checks pending Ana's return: row order/values, spinner tap + Pomodoro-panel guard, outfit pick/tick/persistence across reboot, Auto refresh, portal agreement. **Location-aware weather (2026-12-11, on `main`, unreleased, same release as Pomodoro):** Alma detects her approximate location from the Wi-Fi network's public IP (ipwho.is, free/keyless HTTPS, verified live; boot + every 6 h, 1 h failure retry, 6 h back-off on 429) and the Open-Meteo fetch uses those coordinates with `timezone=auto`. Settings v6 persists detected city/country/coords/time plus a loc_mode; fallback manual portal override (when set) > detected > no location (fetch skipped, status says not detected yet; no place is assumed anywhere); pre-v6 stored lat/lon are discarded on migration (Ana never hand-set coordinates), mode Auto, manual fields unset. Manual mode runs no automatic lookups. Portal shows detected location/source/age; `alma.status` gains a location line + `loc_*` JSON; console/remote `alma_location?|=refresh` (allow-list extended). New `firmware/src/alma_location.{h,c}` + `tests/alma_location_test.c` (52 checks); settings tests now 150. Quiet hours unchanged — they follow the phone-set UTC offset (`muse_clock_local`). On-device checks pending Ana's return: before detection no weather outfit + status says not detected yet; detects Lagos/Faro area when plugged in in Portugal, dresses for local weather, reboot persistence, portal override wins (blank = unset) / Auto resumes, lookup failure keeps last known. **Learn English (2026-12-12, on `main`, unreleased, same release as Pomodoro):** Ana reopened the paused Phase 6 direction as a menu option — a Learn English row on the SDK settings menu (after Outfit, value e.g. "B1, 12 sessions") opening a panel with four modes (Conversation / Pronunciation / Word traps / Listening), a level button (Auto/A1-C2, settings v7 `learn_level` + `learn_sessions`, portal select edits the same value), and X. Tapping a mode shows the exact phrase to say first ("Alma, let's practise pronunciation") and a Start call button. Mechanism checked against the pinned SDK: firmware CAN start a live call (`muse_call_start_from()`, the SDK Live call row's entry point) but CANNOT prime the cloud prompt or pass the mode (BLE command is a boolean; the why-string only reaches log/timeline), so the spoken phrase is the signal and `prompts/alma-english-learning.md` keys on it; tap-the-answer was spoken-answer in v1 (no label channel), then Ana asked why and approved building one the same day (below). Tutor behaviour is cloud-side (CEFR-adaptive, gentle recast correction, Portuguese traps/pronunciation targets, 5-10 min, recurring mistakes revisited, no guilt/streaks); friend-first everywhere outside a session (existing prompts updated to say so). Session end: cloud sends `alma_learn=done` (count++ persisted, happiness +3/energy -1 + happy bounce); cloud may set `alma_learn=level:N`. NO console line starts a call — microphone is tap-only. Settings v7 appends the learn fields after location; v6 migration preserves every value incl. location/manual override. Host tests: learn 69, settings 171, diagnostics 123, all pass. On-device checks in `docs/alma-english-learning.md` (Alma offline in Portugal when this landed). **Labelled answer buttons (2026-12-12, on `main`, unreleased, same release):** one parameterised console line `alma_learn=ask:ship|sheep` carries 2-4 option labels — the only free text the console accepts — validated in full by the allow-list itself (`alma_learn_parse_ask`, pure/host-tested: ≤24 chars/label, whitelist letters/digits/single spaces/`' - . , ? !`, no delimiter injection, accents refused because LVGL Montserrat has no Latin-1 letters; invalid = refused whole, rate limit not consumed). The ask opens an answer panel mid-call (panel is closed then), tap highlights green + locks (first tap wins), outcome read back via `alma.status` `learn_ask_seq`/`learn_ask_options`/`learn_answer_index`/`learn_answer_label`/`learn_answer_seq` (tutor polls status, not rate-limited; console lines 1/2 s). Refused while asleep or another panel owns the face (`handled: false`, seq unchanged) — spoken fallback. USB console handler re-validates (bypasses allow-list). No settings bump (transient state, still v7). Prompt updated: Listening/Pronunciation/Word-traps use buttons, Conversation spoken. Host tests: learn 123, diagnostics 146, all pass. On-device checks in `docs/alma-english-learning.md` items 8-9.

## Wireless updates (OTA), built 2026-12-08
- Reuses the SDK's own `ota_start_or_restart()` (HTTPS only, chip/model/version checks, RSA signature against the key of
  the RUNNING app, 2 x 4 MB slots, rollback). Our code only adds a trigger: `firmware/src/alma_update.[ch]`, applied to
  the pinned SDK by `firmware/patches/0001-alma-update.patch` at build time (the submodule is never left modified).
- Install runs in a boot of its own (`CONFIG_HOMEHUB_OTA_BOOT=y` in `firmware/sdkconfig.alma`, 2026-12-12): tapping
  Install restarts Alma and the download runs before the control session, BLE, tunnel or face take any memory; About
  shows "restarting to install X, keep plugged in". Why: the SDK's OTA task needs a 16 KB stack and ESP-IDF's
  `xTaskCreate` ALWAYS allocates task stacks from internal RAM (`CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM` only allows
  PSRAM stacks passed to `xTaskCreateStatic` — read the Kconfig help, not the name). With everything running the largest
  free internal block was 8 KB (heap free 23839, largest 8192, live `alma.status` 2026-12-12), so on v0.2.7 every install
  failed instantly with "failed: could not start ota task", even after a power cycle; the manifest check itself worked
  once the repo was made public the same day (private repo = unauthenticated 404, so OTA had likely never worked from
  GitHub Releases before). A PSRAM stack via `xTaskCreateWithCaps` is NOT a fix: the OTA task writes flash, which disables
  the cache PSRAM sits behind. Fallback: while the running image is still pending verification (first 5 min after an
  OTA install) the SDK runs the update in-session instead, which may hit the same heap wall — wait for validation, then
  retry. A failed OTA boot is reported by the next install request as "after restart: ..." rather than restarting again.
  Failure messages and `>alma_update?` now include internal heap free/largest. Chicken-and-egg: v0.2.7 (and any build
  without OTA_BOOT) cannot wirelessly install this fix — the first build containing it goes on by USB flash on the Mac
  Mini; wireless updates work from then on. Still to validate on device, in order: (1) USB-flash the first OTA_BOOT
  build, confirm normal boot/face/voice; (2) publish a newer release, About > Check for update > Install, confirm the
  restart-into-OTA-boot, download, reboot into the new version and About FW; (3) repeat for a second consecutive OTA
  update; (4) rollback test with a `--crash` build (or an image that cannot reach Muse) and confirm automatic revert
  to the previous slot. Until (2)-(4) pass, do not claim OTA is proven.
- Trigger: touchscreen Settings > About > "Check for update" / "Install update", or serial `>alma_update=check|install`,
  `>alma_update?`. It reads `releases/latest/download/manifest.json` of `anaclmartins-data/assistant` (board id must
  match, image URL must be under that repo's releases), then installs.
- Signing: our own RSA-3072 key, private half ONLY in `~/.alma/signing_key.pem` (mode 600, back it up off this Mac)
  and, when set, the GitHub secret `ALMA_SIGNING_KEY`. Its public digest is `firmware/trusted-key.digest`; CI refuses to
  release an image signed with another key. The SDK's `dev_signing_key.pem` is public: images signed with it are rejected.
  Losing the key means boards can only be updated by USB.
- Build: `scripts/build-alma.sh X.Y.Z [--crash]` -> `dist/` (bin, manifest.json, SHA256SUMS). `ALMA_PROFILE=...` builds
  another board's image (negative tests only). Flash by USB: see docs/RECOVERY.md.
- Background check: ~2 min after boot, then every 24 h, the board quietly looks for a newer release (skips when memory is
  tight; failures stay silent). If one exists, Settings shows "Update" in place of the version and About offers
  "Install update". It never installs by itself. Verified 2026-12-08: found 0.1.5 at +119 s after a reboot, unprompted.
- Releasing from a phone: GitHub app > Actions > "firmware" > Run workflow (blank version = next patch). It signs, tags and
  publishes, refuses a version not above the latest release, and needs the `ALMA_SIGNING_KEY` secret. Push to main only
  builds (throwaway key). RUN FOR REAL 2026-12-08: v0.1.6 built, signed (trusted key digest verified) and published by
  Actions with no Mac involvement; the board then updated to it over Wi-Fi and validated against Muse.
- Health check: a new image is kept only when it reaches Muse's authenticated control connection within 5 minutes
  (SDK `ota_verify_task`); otherwise, or if it crashes, the bootloader reverts to the previous slot.
- Tested 2026-12-08 on the real board: 0.1.0 -> 0.1.1 -> 0.1.2 over Wi-Fi (Wi-Fi, pairing and the Muse session kept);
  rejected: corrupted image (ESP_ERR_OTA_VALIDATE_FAILED), image signed with the public dev key ("signature bad"),
  image for another board (refused before writing); crash-on-boot image rolled back to 0.1.2 by itself.
- GitHub Actions workflow `.github/workflows/release.yml` is in place but needs the repo secret `ALMA_SIGNING_KEY`
  (set by the repo owner; I was not allowed to upload the key). Until then releases are built and published locally
  with the same script.
- Rename (2026-12-08): all Orfeu identifiers are now Alma (files, `ALMA_*` env vars, `~/.alma`, console command
  `>alma_update`, log tag `alma.update`). Git history still contains the old name.

## Alma firmware features (2026-12-08)
- Avatar: `firmware/avatar/muse_pixel.c`, drawn by Muse through the SDK avatar tool (`--no-flash` always), committed here and
  copied into the SDK tree by `build-alma.sh`. Exports `alma_set_look(outfit, mood)`: outfits 0 none,1 rain,2 sun,3 cold,
  4 snow,5 wind,6 night; moods 0 normal,1 hungry,2 sleepy,3 sad,4 sick,5 excited. See `firmware/avatar/README.md`.
- Pet core `firmware/src/alma_pet.[ch]`: 4 needs (hunger, happiness, energy, health) saved in NVS namespace "alma" every 5 min and on
  every care action. Decay only counts powered-on minutes, so nothing decays while unplugged. Health never below 10 (no death).
  Growth stage from powered minutes: baby <1 day, child <7, teen <21, adult. Quiet hours 22:00-07:00 (phone-synced clock).
- UI `firmware/src/alma_ui.[ch]`: Feed / Sleep buttons (now 96x52, built AFTER the answer layer so they sit on top),
  four need bars, stage + gentle alert line at the bottom of the face; tapping Alma pets her, double-tap feeds her,
  triple-tap toggles sleep (see `alma_ui_tap()`). Hooks live in `firmware/patches/0001-alma-update.patch` (muse_ui.c, muse_glue.c, console, CMake).
- Weather `firmware/src/alma_weather.[ch]`: free Open-Meteo fetch every 30 min (no key) for wherever Alma is (manual override when set, else IP-detected location; skipped until a location is known — no place assumed), hand-parsed, mapped to
  outfits (snow > rain > cold <=10C > sun >=25C clear > wind >=30 km/h > night 22:00-07:00 > none); failures keep the
  previous outfit. Console: `>alma_weather?`, `>alma_weather=refresh`. The last fetch result is now recorded for
  diagnostics (`alma_weather_last()`: string + age in seconds) — including the two paths that used to fail silently
  (low heap, task-create failure), which now write "fetch skipped: ..." instead of leaving "not fetched yet" for ever.
  That silent failure is what kept Alma in her normal outfit in 9 C weather on 0.2.5: the fetch never ran and nothing
  said so except the USB console.
- Handling `firmware/src/alma_handle.[ch]` (Charm parity: reacts to handling): flip to tumble + surprise on plug-in.
  Flip: the QMI8658 IMU at 10 Hz in its own task (the patch wires the SDK's tested `boards/qmi8658_motion.c` into the
  s3-18 board as `muse_board->motion_enable/read`; the SDK's lift-wake/face-down-quiet machinery stays OFF). The patch
  also unguards `muse_motion_core.h` and those two pointers in `muse_board.h` — without that, `muse_motion_sample_t`
  is undefined when the gesture config is off and the build fails (fixed 2026-12-08 after the first flip commit's
  firmware run failed at the Build step for exactly this). Tumble when
  gravity is along -Y (display top at 6 o'clock), dominant axis, |a| 0.75–1.25 g, sustained ~0.5 s — a shake never
  triggers it. 2.5 s tumble animation in `muse_pixel.c` (`alma_avatar_tumble()`: rolling lean, hops, dizzy X eyes, happy
  landing, +happiness like a pet), 10 s cooldown, cannot refire until righted. Plug-in: AXP2101 VBUS via
  `muse_state_power().usb`, debounced over 2 readings; 2.5 s surprise (`alma_avatar_plug()`: star eyes, grin, hops,
  sparkles). No battery fitted, so plug-in IS boot: the surprise also plays once ~3 s after boot. Never repeats while
  USB stays in, never blocks boot or OTA. Console: `>alma_handle?`, `>alma_handle=tumble|plug|probe` (`=probe` prints the
  raw accel — check the axis sign on the real board first; see `docs/alma-handle-test-notes.md`).
- Remote diagnostics + remote console (no Mac Mini needed for debugging): `firmware/control/alma_control/`
  (component) + `firmware/src/alma_diag.[ch]` (pure allow-list + status formatting, host-tested). Uses the SDK's
  supported product-control hook (`esp32/docs/product-integration.md`): `build-alma.sh` selects it with
  `-DPRODUCT_CONTROL_COMPONENT=alma_control` and the matching HEADER/IMPL, and the SDK then advertises two commands
  in link.register (so they appear in device.describe) and dispatches them in noise_control.cpp:
  `alma.status` (no params: version, uptime, Wi-Fi SSID/RSSI, heap free/largest, needs, mood, sleeping, stage/age,
  outfit, weather last-fetch string + age, update state) and `alma.console` (required param `line`: one allow-listed
  console line — `alma_pet?`, `alma_pet=feed|pet|sleep|wake|outfit:0-6`, `alma_weather?|=refresh`,
  `alma_update?|=check|=install` — reusing the existing `alma_*_console()` handlers; anything else is refused,
  one accepted line per 2 s). On-screen fallback: the face now shows a small diagnostics line above the info line
  (`outfit | last weather fetch`, e.g. `cold | 9.1C code 3 wind 7 -> outfit 3`), refreshed every 5 s. Host tests:
  `tests/alma_diag_test.c` (allow-list, names, status text — 39 checks) and the SDK product-hooks harness pattern
  (`check_hooks.py`, not committed — it needs the SDK tree; it proves alma.status/alma.console register exactly
  once and dispatch correctly). What still needs the Mac Mini: USB recovery for a device that will not boot at all
  (bootloader/partition damage); everything else — build, release, OTA, debugging — is now phone/cloud only.
- Console tests: `>alma_pet?`, `>alma_pet=feed|pet|sleep|wake|ff:MIN|set:H,P,E,L|outfit:N`.
- Not done yet: accessories-with-use, evening wind-down dimming. Fidget spinner is built (local branch `alma-fidget-spinner`, unreleased); morning intentions mind coach is built (local branch `alma-morning-intentions`, unreleased); pinball and puzzle are still to come.
  Screen appearance of outfits not yet reviewed by Ana.

## Technical foundations (v0.2.7, unreleased — prepared 2026-12-09, NOT pushed, NOT tagged)
Full detail in `docs/alma-foundations.md`. Host-tested (`bash tests/run_tests.sh`); the
ESP-only parts (portal server, battery/sleep glue) still need a real build + board test.
- **Battery + sleep** (`firmware/src/alma_battery.[ch]`, `alma_sleep.[ch]`): polls the
  SDK's AXP2101 state every 10 s; `alma.status` gains a `battery …` line and the
  remote payload gains `batt_pct/mv/charging/present/level`. Levels: warn ≤15%
  (hint), low ≤10% (sleep to stretch charge), critical ≤3300 mV for 5 consecutive
  readings or ≤5% with no voltage (save state, clean power-off) — on battery only,
  never on USB, never with no cell fitted. **Light sleep, not deep sleep** (deep
  sleep loses RAM/Wi-Fi/session and breaks the OTA 5-minute verify window).
  Pet sleep and screen sleep are synced in `alma_pet_set_sleeping()` only. Wake:
  touch/buttons via the SDK, plus poll-based wake-on-pickup (gravity vector jumps
  >350 mg, default, adjustable 100–1000 mg) — the QMI8658 driver disables interrupt
  routing, so there is no verified IMU interrupt wake source. A slow tilt does not
  wake her; flip-to-tumble is unchanged. s3-18 now sets `battery_shutdown_mv = 3300`
  (was 0 = no automatic shutdown). Runtime figures are planning estimates only
  (150 mA → 1200 mAh ~6.4 h; 200 mA → ~4.8 h); no discharge measurement exists yet.
- **Settings portal** (`firmware/src/alma_settings.[ch]`, `alma_portal.[ch]`): a
  small local web page on Alma's Wi-Fi (`http://<ip>/`, IP from `alma.status` /
  `>alma_portal?`), LAN-only, optional 4-digit PIN (never logged, never in JSON).
  Chosen over BLE because Muse BLE is setup-only in this SDK (no settings
  characteristic); BLE provisioning is untouched. Persisted in NVS namespace
  "alma", key "settings": brightness, volume, screen-sleep timeout, quiet hours,
  weather lat/lon, outfit override, tap gestures on/off, pickup sensitivity, PIN.
  No location is assumed: manual lat/lon default unset, weather location is automatic (detected from the Wi-Fi network) unless Ana sets the manual override, and the weather timezone follows the coordinates. Remote read:
  `>alma_settings?` (never the PIN); settings cannot be changed remotely.
- **OTA safeguards + CI** (`firmware/src/alma_manifest.[ch]`,
  `scripts/check-manifest.py`): a manifest gate before any download — SHA-256
  must be 64 hex chars, size >0 and ≤4 MiB slot, board must match, URL must stay
  under this repo's releases, version strictly newer (no silent downgrade).
  Enforced on the device, in `build-alma.sh`, and in CI. The workflow now has a
  `host-tests` job (`needs: host-tests` gates the firmware build) plus a
  post-build manifest/version check. Release flow: push to main (build only) →
  tag v0.2.7 only when Ana approves → verify the release → install via
  Settings → About → Check for update → verify via `alma.status`.
