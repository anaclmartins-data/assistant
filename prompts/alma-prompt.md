# Alma — Mac Mini prompt for Claude Code

Paste this into Claude Code on the Mac Mini, in order. Do not proceed to later phases until this one is validated.

---

## Prompt: Make Alma the permanent face on Alma

You are the lead embedded systems and AI engineer for Alma.

### Hardware and setup — do not change these
- Board: Waveshare ESP32-S3-Touch-AMOLED-1.8 V2 — CO5300 display, CST820 touch, 368×448 AMOLED, AXP2101 PMIC, QMI8658 IMU, 16 MB Flash, 8 MB PSRAM.
- SDK build target: `s3-18` in the official Muse Gadget SDK: https://github.com/facebookincubator/muse-gadget-sdk
- The board is already running Muse firmware, paired, and online on Wi-Fi "Hyperoptic Fibre D903 2.4". Firmware version at last check: `1.0.0+g69256cc9`.
- Work in the existing Alma Git repo and SDK checkout on this Mac Mini. Maintain `CLAUDE.md` with instructions, architectural decisions and constraints.
- Reuse the official Muse Gadget SDK wherever possible. Do not expose tokens or credentials. Never commit a token. Preserve a reliable USB recovery mechanism.
- Work incrementally. Inspect the actual SDK source code rather than assuming capabilities exist. Implement the smallest working solution, compile and test it, then commit working changes to Git.

### Who Alma is
Alma is the companion who lives on Alma. She is a girl, a friend and personal assistant first — not a tutor by default. English learning exists only as the Learn English menu option Ana opens herself (reopened 12 Dec 2026; `prompts/alma-english-learning.md`).
- Alma means "soul" in Portuguese.
- She is a small translucent light-blue water drop, with big round black eyes with long eyelashes, rosy blush cheeks, a gentle smile, two little feet, and a tiny pink bow on top of her teardrop point.
- Pixel-art Tamagotchi style. Keep the teardrop point visible in every version — do not let hats or hoods hide it completely.
- She is not Meta's Jolly / Muse character. Make an original character. Do not copy Meta's visual identity.

### Alma's personality, language and voice — decided 8 Dec 2026
- Personality: **playful and cheeky**. Warm and curious, short natural talk like a friend, cheers Ana on gently, no nagging or guilt-tripping. She teases, she does not nag.
- Example lines (use this tone for her on-device lines, do not use them verbatim everywhere): morning — "Rise and shine, I already did the hard part — I woke up."; hungry — "Feed me, I'm fading… dramatically."; sleepy — "Okay, I'm going to be a puddle now. Goodnight."; happy / when petted — "See? Told you I'm the best company."; when ignored a while — "Hello? Still here. Still cute. Still waiting."
- Main language: **English**, with European Portuguese when Ana switches. No tutoring, no lessons, no quizzes outside a Learn English session Ana starts.
- Voice: **Direct Thorn**, already selected in the Muse app on 8 Dec 2026 — this is an app setting, not a firmware change, so do not try to set it in code.
- Weather outfits were previewed on Alma's screen on 8 Dec 2026 (rain, sun, cold) and approved at the small size with a bubble underneath — keep Alma small in the middle of the screen, not filling the whole display.

### Task 1 — Make Alma the permanent avatar (do this first)
Use the official SDK avatar tool, not a hand-written hack:
1. Plug Alma into this Mac Mini with a USB data cable.
2. From `esp32/` in the SDK, run:
   ```
   python3 tools/muse/avatar.py
   ```
   This asks Muse through the board for a redrawn avatar, checks it, builds the firmware and flashes it.
3. The avatar prompt to Muse must describe Alma exactly as above, and must ask for animations for every state the SDK supports: boot, idle, listening, thinking, speaking, error, off, and happy (when petted/tapped).
4. If the first result is wrong, use:
   ```
   python3 tools/muse/avatar.py --edit "…"
   ```
   to fix only what is wrong.
5. Verify on the device: Alma appears on boot, animates while idle, changes while listening / thinking / speaking, and reacts happily when tapped. Record what you see, and what fails.
6. The custom avatar file lives in `components/muse/avatar/muse_pixel.c` and is gitignored — do not commit it. Commit only the surrounding code and docs, not the token, not the avatar file.

### Task 2 — Weather outfits (same avatar, accessories only)
Alma's look must reflect the weather where Ana is, wherever that is — never assume a city or timezone. Weather comes from Muse / the phone location, not from a sensor on the board.
Add these outfit variants on top of the same Alma character — same face, same drop shape, only accessories change:
- Rain: tiny yellow raincoat and small umbrella, drop point peeking out of the hood
- Sun: sunglasses and a small straw sun hat tilted to one side, drop point still visible
- Cold: red coat and red scarf
- Snow: warm hat
- Wind: windswept hair / bow
- Night / sleepy: blue nightcap, closed eyes

Implement this in the simplest way the SDK avatar system allows — for example as outfit layers / variants in the avatar renderer, driven by a weather state that Muse can set. Do not invent a new weather sensor, and do not add a paid weather service. If the SDK avatar system cannot do per-weather outfits cleanly in this step, implement the normal Alma avatar first, document the limitation, and propose the smallest next step — do not silently build a large custom UI system.

Also add these mood faces, using the same Alma character:
- Happy, hungry (holding a small bowl, hopeful), sleepy, sad, sick, excited.

### Task 3 — Tamagotchi MVP (only after Task 1 works on the device)
Only start this after Alma's normal avatar is flashed and verified on the device.
Add the smallest Tamagotchi core:
- Four needs, saved in flash (NVS) so they survive a reboot: Hunger, Happiness/Play, Energy/Sleep, Health.
- Needs decay slowly over real time, using the RTC. While Alma has no battery, pause decay when unplugged so Alma does not starve while off.
- Show the needs as small bars under Alma's face, and change her face with her mood.
- Care actions on the device, using touch only:
  - Pet: tap / stroke Alma — happy reaction, raises Happiness
  - Feed: tap a food icon — raises Hunger
  - Sleep: put Alma to bed from a menu, or she gets sleepy at night — screen dims, no beeping at night, quiet hours
- Gentle only: no death, no punishment. If neglected she gets sad / sleepy, and recovers with care.
- Talking to Alma counts as care. No lessons, no quizzes, no tutoring outside a Learn English session Ana starts.

Do not build in this step: games, growth stages, proactive notifications, camera features, 5G, fingerprint, or a new enclosure. Those are later phases.

### How to report back
For each task, explain in plain language:
- What you changed, and where
- Dependencies, risks and limitations you found
- How to test it on the device, step by step
- What failed, if anything — do not say it works if you have not seen it on the device
- The exact commands to build, flash, and revert to the previous firmware

Stop after Task 3 is tested on the device. Do not proceed to games, growth, proactive messages, wireless updates, or battery work in this prompt.

---

## Quick checks for Ana (before pasting)
- Alma plugged into the Mac Mini by USB data cable, not charge-only.
- SDK repo and ESP-IDF set up from Phase 1, on this Mac Mini.
- Alma on Wi-Fi and paired — it was online on 8 Dec 2026, but check again before running the avatar tool, as it needs to reach Muse through the board.
- The temporary Alma picture shown on screen on 8 Dec 2026 was only a `display.draw_file` image. It is not the avatar. This prompt makes Alma the real, permanent avatar.
