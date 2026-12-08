# Phase 1 findings: compatibility, build, auth, cloud

Date: 2026-12-08. SDK: facebookincubator/muse-gadget-sdk @ `69256cc` (2026-12-07). Everything below was read
from the SDK source or the official pages; "not stated" means no public page says it.

## Board compatibility: supported, but marked unverified
- `esp32/README.md` boards table: "Waveshare ESP32-S3-Touch-AMOLED-1.8 | UI, touch, push-to-talk, settings,
  images (unverified) | `tools/muse/board.sh build s3-18`".
- Board file `esp32/components/muse/boards/board_waveshare_s3_18.c` describes exactly our hardware: ES8311
  (speaker + mic), AXP2101 PMU, TCA9554 expander, 368x448 AMOLED, "SH8601 and FT3168, or CO5300 and CST820 on
  the V2; the BSP detects which". BOOT (GPIO0) = talk; PWR (on the PMU) = power button.
- Config: `esp32/devices/sdkconfig.muse-waveshare-s3-18` (esp32s3, 16 MB flash, octal PSRAM 80 MHz, model id
  `muse-gadget-waveshare-s3-18`). Uses the `waveshare/esp32_s3_touch_amoled_1_8` BSP component (fetched by
  ESP-IDF's component manager at build time).
- Not in the web flasher's prebuilt list (`web-flasher/boards.json` has 1.75, 1.75C, 2.16, 1.85B/C, ... but not
  1.8), so **we must build from source**.
- Risk: "unverified" means nobody confirmed all features on real hardware. Our V2 unit is the variant the file
  mentions, but expect to debug display/touch/audio.

## Build and flash
- Toolchain: **ESP-IDF v6.0.3 only** ("other versions aren't supported"). Mac prerequisites:
  `brew install cmake ninja dfu-util python3` (python3 is already installed; cmake, ninja, dfu-util are not).
  ESP-IDF itself: `git clone -b v6.0.3 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v6`,
  then `install.sh esp32s3` and `export.sh` in each shell. Several GB; disk has 287 GB free.
- Build: `tools/muse/board.sh build s3-18`, flash: `tools/muse/board.sh flash s3-18 <port>`
  (or `idf.py -p PORT flash monitor`). Output `build/muse-gadget.bin`.
- Partition table: `partitions_muse.csv` (NVS 0x11000, dual 4 MB OTA slots, LittleFS apps/files, BLE queue).
  This is incompatible with the Waveshare factory layout, so the factory firmware is overwritten (backup below).
- Builds are signed with the SDK's development key and never enable Secure Boot, so reflashing is always
  possible. Reflashing keeps pairing and Wi-Fi; `erase-flash` resets everything.
- If flashing cannot connect: hold BOOT, tap RESET, release BOOT.
- OTA is on for full-UI boards, off otherwise (`CONFIG_HOMEHUB_OTA_ENABLED`). How OTA updates are delivered
  (and whether we can serve our own) is not yet understood: investigate in Phase 4+.

## Authentication
- Every gadget needs an **SDK token** from https://gadgets.muse.ai/settings/sdk-tokens (needs a Muse account).
  Set via `idf.py menuconfig` (ESP32 Device SDK > Muse Gadgets SDK token) or over serial: `>sdk_token=mgst_...`
  (stored in NVS). Treat it as an identifier, but never commit or paste it. Revoke on the same page if leaked.
- Pairing: Muse app (iOS/Android) > Settings > Devices > Developer mode ON > Add Device (+) > `MuseGadget-XXXXXX`;
  confirm on the device (on-screen prompt / BOOT press). Hold the button 5 s to reset pairing. Wi-Fi is
  configured through the app during setup (also on-device Settings and per-network proxy support).
- Token is recorded at pairing; changing it later requires pairing again.
- NVS encryption (`CONFIG_HOMEHUB_NVS_ENCRYPTION`) is recommended for stored Wi-Fi credentials.

## Cloud usage restrictions (Gadget SDK Token Terms, gadgets.muse.ai/sdk-terms, no date shown)
- Personal, non-commercial use with your own Muse account.
- Token in at most **50 devices**; may not be in any device you sell or list publicly/marketplace.
- Do not access other people's Muse accounts; disclose data handling for devices you give to others.
- Do not "circumvent or remove any usage restriction or safety measure, or enable functionality that Meta has
  disabled".
- **"Not a supported product and not a developer platform. May change, stop working, or be withdrawn at any
  time"**; Meta may suspend token access.
- Muse Supplemental Terms (muse.ai/terms) also apply (not yet read).
- Not stated: rate limits, billing of voice usage, data sent to Meta (only a privacy-policy link), age or region
  restrictions for the SDK. The Muse Home Link product says "Available to Muse subscribers in the United States";
  muse.ai itself gives no country list. Muse Code (a different coding product) is $5-$200/month: NOT the same
  service, but shows Muse is a paid-tier ecosystem.
- Implication: **whether a Muse account works in Portugal, whether voice needs a subscription, and whether
  European Portuguese works can only be answered by trying the Muse app with the user's account.** The repo
  contains nothing about supported conversation languages (handled server-side).

## Interaction model on this board
Push-to-talk (BOOT button / touch), replies shown as an animated avatar and text, spoken audio if the speaker
path works. Wake word is an opt-in experiment (`MUSE_WAKEWORD=1`, model `hey_muse`), off by default.

## Recovery
See `RECOVERY.md`. Verified 16 MB factory image, SHA-256
`57aab8e14e6a7d0fa4db8edced7ee3b0f85e2655eddac856a10a476a5b87ce54`.

## Open questions for the user (cannot be answered from code)
1. Is the Muse app available for your Apple ID/country, and do you have (or can you create) a Muse account?
2. Does your account/plan allow SDK tokens and voice conversations without a charge? (Check the account page in
   the app before creating a token.)
3. Approval to install: `cmake ninja dfu-util` via Homebrew and ESP-IDF v6.0.3 (~several GB).
