# Orfeu architecture (living document)

## Target
```
 iPhone (Muse app: pairing, Wi-Fi, account)          GitHub (source, Actions firmware builds, releases)
        |                                                         |
        v                                                         v (signed OTA, later)
   Muse cloud  <--- Wi-Fi/TLS tunnel --->  Orfeu device (ESP32-S3, Muse Gadget SDK firmware)
   (conversation AI)                          display, touch, mic, speaker, IMU, battery
```
Phase 1-3 use the stock Muse backend unchanged: the device is a thin client (push-to-talk audio up, text/audio and
avatar state down). We only add our own code after the unmodified firmware works on this exact board.

## Modularity: replaceable AI backend
All conversation logic stays behind one interface in our own layer so Muse can later be swapped out:
`Backend { start_turn(audio) -> stream(text, audio, expression) }`. Candidates, in order of preference once Muse is
validated or fails: (1) Muse cloud (current), (2) our own Mac/PC server (already prototyped:
`~/esp/buddy/server` = Whisper + Ollama + macOS voices, free and local, bilingual pt-PT/English with corrections),
(3) another hosted model if the user approves any cost. Constraint: the Muse token terms forbid circumventing
restrictions, so a custom backend must not reuse the token to talk to non-Muse services (check before building).

## Layers
1. **Platform**: ESP-IDF v6.0.3 + Muse Gadget SDK (pinned submodule, unmodified).
2. **Board**: `waveshare-s3-18` profile (SDK-provided). Our fixes go in patches, not edits to the submodule.
3. **Orfeu layer** (later): personality/expressions, lesson modes, memory/progress, touch/motion interactions.
4. **Updates**: GitHub Actions builds signed images; device fetches OTA over Wi-Fi so the user can develop from
   an iPhone. USB (ROM bootloader) always remains the recovery path.

## Security
No tokens, Wi-Fi passwords or keys in git. SDK token via serial/NVS or a local untracked file. NVS encryption
recommended for stored credentials. Pairing is on a trusted network only (SDK has no manufacturer verification).

## Decisions log
- 2026-12-08: build from source (no prebuilt image for this board); pin SDK at 69256cc as a submodule.
- 2026-12-08: factory image verified and copied to `recovery/` (git-ignored) before any flashing.
