# Project Orfeu

Portable, expressive AI companion inspired by Muse Charm. First purpose: teach English to native European
Portuguese speakers through natural voice conversations. Role for Claude: lead embedded systems and AI engineer.

## Hardware
- Waveshare ESP32-S3-Touch-AMOLED-1.8 (this unit is the **V2**: CO5300 display + CST820 touch; ESP32-S3R8,
  16 MB flash, 8 MB octal PSRAM, ES8311 codec, AXP2101 PMU, QMI8658 IMU, TCA9554 IO expander).
- USB: chip's native USB Serial/JTAG (VID:PID 303a:1001), shows up as `/dev/cu.usbmodemXXXX`.
- Dev machine: Mac mini (M4, 24 GB). Eventual primary dev interface: iPhone.

## Product vision (eventual)
Natural bilingual voice conversations; personalised English lessons; grammar and pronunciation feedback;
persistent memory and progress; animated expressions and personality; touch and movement interaction;
portable battery operation; wireless firmware updates.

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
- `docs/`  architecture, findings, recovery, per-phase notes
- `recovery/`  factory flash image (git-ignored, 16 MB) + checksum
- `firmware/` (later) our build config / patches on top of the SDK

## Phase status
- Phase 1 (research, repo, recovery): done, committed.
- Phase 2 (toolchain + unmodified build): done. ESP-IDF v6.0.3 in ~/esp/esp-idf-v6; `scripts/build.sh` builds s3-18 (~2 min, 2.3 MB of 4 MB slot).
- Phase 3 (flash, pair, test): flashed unmodified Muse firmware 2026-12-08; boots, mic self-test OK, BLE advertising for setup. Next: user pairs via Muse app, then tests display/touch/speaker/voice, pt-PT vs English, cost. Scripts: scripts/{build,flash,set-token,monitor,restore-factory}.sh
