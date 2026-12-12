# Alma

Date: 8 December 2026. The project and the companion are both called Alma.

## Who she is
Alma is Ana's friend and personal assistant first — a Tamagotchi-like companion with needs, mood and growth, who also helps day-to-day. Not a tutor by default: English learning exists only as the Learn English menu option Ana opens herself (below).

Alma means "soul" in Portuguese. She was chosen over Luna on 8 Dec 2026. Earlier esoteric names (Orfeia, Ondine, Calliope, Aletheia) were rejected as too complex.

## Look
- A girl, a small translucent light-blue water drop
- Big round black eyes with long eyelashes, rosy blush cheeks, gentle smile, two little feet
- Tiny pink bow on top of her teardrop point
- Pixel-art Tamagotchi style. Keep the teardrop point visible in every version — hats and hoods must not hide it completely.
- Design sheet: `docs/assets/alma-design-sheet.webp` — normal, rain, sun, cold, sleepy, hungry versions.
- Small on-screen version, as previewed on the device 8 Dec 2026: `docs/assets/alma-screen-small.jpg` — Alma small, centred, with a bubble underneath. Ana said the first full-screen version was too big, and the background and bubble should be maintained.
- She is not Meta's Jolly / Muse character. Original character only.

## Weather outfits
Her look reflects the weather where Ana is. Weather comes from the free Open-Meteo API (no key), not a sensor on the board, and the location follows Alma herself (below).
- Rain: tiny yellow raincoat and small umbrella, drop point peeking out of the hood
- Sun: sunglasses and a small straw sun hat tilted to one side, drop point still visible
- Cold: red coat and red scarf
- Snow: warm hat
- Wind: windswept hair / bow
- Night / sleepy: blue nightcap, closed eyes

All three of rain, sun and cold were previewed on Alma's screen on 8 Dec 2026 via `display.draw_file` (temporary image, not the permanent avatar) and Ana approved all of them.

Outfit choice (2026-12-11, on `main`, unreleased): the Settings menu has an Outfit row (with Pomodoro and Spinner) showing the current choice — a picked outfit's name, or "Auto (Cold)" naming what the weather has her in. Tapping it opens a list (Auto, None, Rain, Sun, Cold, Snow, Wind, Night) with a tick on the current choice; tapping an entry applies it at once. A manual pick sticks — persisted in settings (`outfit_override`, the same value the web portal's Outfit select edits, so menu and portal always agree) — and the weather fetch never stomps it. Choosing Auto hands her back to the weather with an immediate refresh rather than waiting for the 30-minute fetch; if that fetch fails, the previous outfit stays until one succeeds. Sleeping still shows the night outfit over any choice. The console/remote `alma_pet=outfit:N` is a manual pick too (it persists); `alma_pet=outfit:auto` returns her to the weather. Logic in `firmware/src/alma_outfit.{h,c}`, host-tested (`tests/alma_outfit_test.c`).

Location follows Alma (2026-12-11, on `main`, unreleased): Ana asked Alma to "be wherever I am and dress accordingly", automatic. Alma works out her approximate location from the Wi-Fi network she is plugged into — a keyless HTTPS lookup of the network's public IP at ipwho.is (free, no account; verified 2026-12-11; 1,000 requests/day free limit) — shortly after boot and then every 6 hours (1-hour retry after a failure, 6-hour back-off on HTTP 429). The only thing sent is the device's public IP, inherent to the request; no identifiers and nothing about Ana or Alma. Detected city/country/coordinates/time persist in settings v6 across reboot; the weather fetch uses them with `timezone=auto`, so plugging in somewhere new dresses her for there, and plugging back in at home dresses her for home. No location is assumed anywhere: fallback chain is manual portal override (Weather location = Manual, with latitude/longitude fields; blank = unset) > IP-detected > no location — before any detection succeeds and with no override set, Alma skips the weather fetch, her outfit is unchanged by weather, and the portal/`alma.status` say "location not detected yet" rather than naming a place. A manual override wins until set back to Auto; in Manual mode automatic lookups do not run at all. Any lookup failure (offline, rate-limited, malformed) keeps the last known location and never blocks boot or the weather fetch. The portal shows the detected location, source and age; `alma.status` carries a location line plus `loc_*` fields; console/remote `alma_location?|=refresh`. A pre-v6 settings blob's stored lat/lon are discarded on migration (that era assumed a fixed location and Ana never set coordinates by hand): mode Auto, manual fields unset, nothing detected yet; every other setting is preserved. Quiet hours are separate and unchanged: they follow the phone-set UTC offset (`muse_clock_local`), so they already travel with Ana's phone. Logic in `firmware/src/alma_location.{h,c}`, host-tested (`tests/alma_location_test.c`, 52 checks; settings 150). On-device checks for Ana's return: first boot before detection (Wi-Fi off or lookup blocked) shows no weather outfit change and `alma.status`/portal say "location not detected yet"; plug in in Portugal and confirm she detects the Lagos/Faro area and dresses for local weather (portal + `alma.status` location line); reboot keeps the location; portal Manual override wins (blank fields = unset, Manual without coordinates is rejected on save) and Auto resumes detection; unplug Wi-Fi / block the lookup and confirm the last known location is kept.

## Learn English
Portuguese -> English practice as a menu option (2026-12-12, on `main`, unreleased; Ana reopened the paused Phase 6 direction as an option, not a default). The Settings menu has a Learn English row (with Pomodoro / Spinner / Outfit) showing the level and finished sessions (e.g. "B1, 12 sessions"); tapping it opens a panel with four modes — Conversation, Pronunciation, Word traps, Listening — a level button (Auto / A1-C2, persisted in settings v7, same value as the portal select), and X to close. Tapping a mode shows the exact phrase to say first ("Alma, let's practise pronunciation") with a Start call button: firmware can start a live call (the SDK's own Live call entry point) but cannot prime the cloud prompt or pass the mode, so the phrase is the signal and `prompts/alma-english-learning.md` keys on it. The tutor is cloud-side (level-adaptive, gentle recast correction, Portuguese traps and pronunciation targets, 5-10 minute sessions, recurring mistakes revisited, no guilt or streaks); a finished session is reported back with `alma_learn=done`, which counts it and gives Alma happiness +3 / energy -1. Tap-the-answer buttons (2026-12-12): the tutor sends `alma_learn=ask:ship|sheep` (2-4 short labels, strict character whitelist, accents refused — the panel font has no Latin-1 letters) and Alma shows tappable buttons mid-call; a tap highlights, locks, and is read back from `alma.status` (`learn_ask_seq` / `learn_answer_*`). An ask is refused while she is asleep or another panel owns the face, and spoken answers remain the fallback. No console line can start a call — the microphone is only ever opened by a tap on the panel. Full detail and on-device checks: `docs/alma-english-learning.md`. Logic in `firmware/src/alma_learn.{h,c}`, host-tested (`tests/alma_learn_test.c`, 123 checks; settings 171, diagnostics 146).

## Personality
Playful and cheeky (chosen over warm/gentle and calm/wise).
- Warm, curious, short natural talk like a friend
- Cheers Ana on gently, no nagging or guilt-tripping
- Example lines:
  - Morning: "Rise and shine, I already did the hard part — I woke up."
  - Hungry: "Feed me, I'm fading… dramatically."
  - Sleepy: "Okay, I'm going to be a puddle now. Goodnight."
  - Happy: "See? Told you I'm the best company."
  - Ignored: "Hello? Still here. Still cute. Still waiting."

## Language and voice
- Main language: English. She can also use European Portuguese when Ana switches.
- Voice: Direct Thorn, chosen 8 Dec 2026.

## Tamagotchi — planned (see prompts/)
- Four needs, saved in flash: Hunger, Happiness/Play, Energy/Sleep, Health
- Mood faces, need bars, pet / feed / play / clean / sleep on touch
- Talking to Alma counts as care. Gentle only: no death, no beeping at night, quiet hours. Pause decay when unplugged (no battery yet).
- Growth: baby → child → teen → adult, depending on care. Outfits change with use.
- Games: fidget spinner first, then pinball or a puzzle.
- Proactive: morning briefing, gentle need alerts, evening wind-down.

## What Alma cannot do on this hardware (Muse Charm gaps)
- No camera: cannot see what Ana sees, or pick an outfit from a photo. Use the iPhone camera through the Muse app.
- Wi-Fi only, no 5G: away from Wi-Fi she needs the iPhone as a hotspot.
- No fingerprint sensor: wake with BOOT / touch, no biometric lock.
- No 24-hour battery from the small internal cell: a 150 mAh close-fit cell gives a few hours at most, not a day. Sleep mode and/or a larger external battery are needed for Charm-like battery life.

## Wireless updates
- Alma updates from GitHub Releases of `anaclmartins-data/assistant` (public since 2026-12-12 — the updater fetches
  without logging in, so a private repo answers 404 and no update is ever seen). Settings > About > "Check for update",
  then "Install update" when one is offered; she never installs by herself. Images are signature-checked against Ana's
  key before anything is written, and a new image is kept only if Alma reaches Muse within 5 minutes, otherwise she
  rolls back to the previous version by herself.
- Installing restarts Alma first ("restarting to install X, keep plugged in") and the download runs in that fresh boot
  before anything else takes memory. This is deliberate: the update task needs a 16 KB stack in internal RAM, and with
  the full session running only an 8 KB block was free, so installs on v0.2.7 failed with "could not start ota task"
  (2026-12-12). Keep her plugged in through the restart and download.
- Builds without this fix (v0.2.7 and earlier) cannot install it wirelessly — the first fixed build goes on by USB
  flash on the Mac Mini, and wireless updates work from then on. On-device validation still owed: one USB flash, then
  two consecutive wireless updates, then a rollback test (crash-on-boot image must revert by itself).

## Prompts
- `prompts/alma-prompt.md` — permanent avatar, weather outfits, Tamagotchi MVP. Paste first.
- `prompts/alma-followup-prompts.md` — Prompt A games and growth, Prompt B proactive friend/assistant, Prompt C wireless updates. One at a time, only after the previous one works on the device.
- `prompts/alma-english-learning.md` — the Learn English tutor behaviour (only inside a session Ana starts).
- `docs/charm-parity-plan.md` — full revised plan to match Muse Charm ($299, US only, launched 3 Dec 2026).
