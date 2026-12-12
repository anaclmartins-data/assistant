# Alma — follow-up prompts for Claude Code

Only paste these after the Alma prompt (`alma-prompt.md`) is done and tested on the device. Paste one at a time, in order. Do not proceed to the next prompt until the current one is validated on the device.

Hardware and rules are the same as in the Alma prompt: Waveshare ESP32-S3-Touch-AMOLED-1.8 V2, SDK target `s3-18`, official Muse Gadget SDK, reuse the SDK wherever possible, never expose or commit tokens, preserve USB recovery, work incrementally, implement the smallest working solution, test on the device, commit working changes to Git, maintain `CLAUDE.md`.

Alma: girl water drop, translucent light-blue, big black eyes with eyelashes, blush cheeks, gentle smile, tiny pink bow, teardrop point always visible. Friend and personal assistant first. No tutoring, no lessons outside the Learn English menu option Ana opens herself (`prompts/alma-english-learning.md`).

---

## Prompt A — Games and growth

Only start this after Alma's permanent avatar and the Tamagotchi MVP (four needs, pet / feed / sleep) work on the device.

### Games — start with one
Add one game first, then stop and test it:
1. **Fidget spinner** — Alma spins when you flick her with touch. Spinning raises Happiness a little. This is the simplest game and the most Charm-like.
2. Only after the spinner works, add a second game: **pinball or a simple puzzle** — pick the simpler of the two to implement on a 368×448 touch screen, and say why you picked it.

Games must not break the avatar, the needs, or voice conversations. Alma must still listen, think and speak normally after a game.

### Growth — Alma grows up
Add growth stages, based on care over days:
- Baby → child → teen → adult
- Growth depends on how well Alma has been cared for — regular feeding, playing and talking, not neglect.
- Each stage changes Alma slightly: a little bigger, a slightly different face / bow / outfit detail. Keep her recognisably the same drop.
- Growth state is saved in flash, survives reboot, and does not reset if the device is unplugged.

### Outfits that change with use
- In addition to the weather outfits from the Alma prompt, add small outfit / accessory changes as you use Alma together — for example a new bow, a hat, or a little accessory after a week of good care, or after a milestone.
- Keep outfits as accessories on the same Alma character. Do not create a new character per outfit.

Report back: what you added, how to test each game and each growth stage on the device, what failed, and the exact commands to build, flash and revert.

Stop after Prompt A is tested. Do not start proactive messages or wireless updates in this prompt.

---

## Prompt B — Proactive friend and assistant

Only start this after Prompt A works on the device.

Make Alma proactive, not just reactive. She should come to Ana, gently, instead of only answering when asked.

### Morning briefing
- When Alma wakes up in the morning, she greets Ana and gives a short briefing: today's weather where Ana is, what's on Ana's calendar today, and anything Ana needs to remember.
- Weather and calendar come from Muse / Ana's connected apps, not from a new sensor or a paid service.

### Gentle need alerts
- If a need (Hunger, Happiness, Energy, Health) has been low for a while, Alma wakes her screen, shows the matching face, and — via Muse — sends Ana a short message on her phone, e.g. "I'm hungry".
- No constant beeping. No alerts at night. Respect quiet hours.

### Evening wind-down
- In the evening Alma gets sleepy, dims her screen, and sums up the day in one short message.

### Assistant tasks on the device
- Make sure these work by voice on Alma, using Muse in the cloud: reminders, timers, notes and to-dos, quick questions, weather and news.
- Do not rebuild calendar, email or shopping in firmware. Those live in Muse and in Ana's connected apps. The firmware work here is only to trigger them and show the result on Alma's screen, in Alma's voice.

Report back: what you added, how to test the morning briefing, a need alert, and the evening wind-down, what failed, and the exact commands to build, flash and revert.

Stop after Prompt B is tested. Do not start wireless updates in this prompt.

---

## Prompt C — Wireless updates (Phase 3)

Only start this after Prompts A and B work on the device. This is the biggest and riskiest piece, so do it carefully and separately.

Goal: update Alma's firmware over Wi-Fi, so day-to-day development can be done from Ana's iPhone, with the Mac Mini only as an emergency recovery tool for corrupted firmware.

### Requirements
- Secure wireless firmware updates using GitHub Actions and versioned releases.
- Signed firmware, board-compatibility validation (must refuse a build for the wrong board), and rollback to the previous working firmware if an update fails or the new firmware does not boot.
- Credential preservation: a wireless update must not wipe Wi-Fi credentials, pairing, Alma's saved needs / growth state, or the SDK token.
- A touchscreen update interface on Alma: show that an update is available, start it, show progress, and show success / failure.
- Two consecutive successful wireless updates, tested on the device, before calling this done.
- Recovery testing: prove that a failed / corrupted update can be recovered — first by rollback, and as a last resort by USB flash from the Mac Mini.

### How to work
- Explain the proposed approach first: dependencies, risks and limitations, and what the official SDK already provides for OTA vs what must be built.
- Implement the smallest working solution, compile and test it, then commit working changes to Git.
- Do not use paid infrastructure unless Ana explicitly approves it. Use GitHub for version control and automated builds.
- Never expose tokens or credentials.

Report back: the approach, what you built, how to trigger an update from the iPhone, how rollback works, the results of the two consecutive successful updates, the recovery test results, what failed, and the exact commands to build, flash by USB, and revert.

Stop after Prompt C is tested. Do not start battery / enclosure work in this prompt.

---

## Order, in short
1. Alma prompt — permanent avatar, weather outfits, Tamagotchi MVP
2. Prompt A — games and growth
3. Prompt B — proactive friend and assistant
4. Prompt C — wireless updates
5. Later — battery and physical enclosure (Phase 7, separate prompt)
