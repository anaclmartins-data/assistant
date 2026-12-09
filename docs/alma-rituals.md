# Alma sleepy and wake rituals

Added on top of the v0.2.7 foundations (battery/sleep, settings portal, OTA
safeguards — see `docs/alma-foundations.md`), in the same unreleased
version. Nothing here changes growth (still powered-on minutes only),
needs/mood, the avatar, weather outfits, care gestures, or the OTA
manifest gate. Host-tested (`bash tests/run_tests.sh`); the parts that
touch real hardware are listed under [Still needs the board](#still-needs-the-board).

## What it is

A goodnight ritual winds Alma down before light sleep; a wake ritual
greets Ana when she wakes up. Both are short, skippable, and gentle — no
nagging, no guilt, no long audio — and both work on USB power with no
battery fitted, because light sleep and the speaker do not need a cell.

### Goodnight (3 seconds, then she sleeps)

Triggered by the 3-tap sleep gesture, the Sleep button, the portal's
"Put Alma to sleep" button, `>alma_ritual=goodnight` (USB or remote
`alma.console`), the existing `alma_pet=sleep` / `alma_sleep=sleep` lines
— which is what the Garmin wind-down check at 22:00 uses — and the
quiet-hours auto-sleep (10 minutes idle at night).

1. Sleepy face: half-closed eyes (the avatar's existing sleepy mood) and
   the night outfit, via `alma_set_look`.
2. A goodnight line on screen, shown for 4 seconds (one of four, rotating
   by day of year):
   - "Night! I'm off to dream about snacks."
   - "Goodnight — save me a spot in your dreams."
   - "Lights out. I'll keep the stars company."
   - "Sleep tight! I'll be right here when you wake up."
3. A short soft lullaby: an original three-note figure (A4–F4–D4,
   640 ms total), played quietly (half the volume setting) through the
   speaker. It is three sine notes, not a copyrighted melody or a
   recording. It can be turned off in settings.
4. Light sleep, needs paused — the same sleep as before.

Any tap, pickup, or voice during those 3 seconds cancels the wind-down
and she stays up. The lullaby also stops mid-note when cancelled.

### Wake (greeting, then normal mode)

Triggered by touch, pickup, the Wake button, the portal's "Wake Alma up"
button, `>alma_ritual=wake` (USB or remote), the existing
`alma_pet=wake` / `alma_sleep=wake` lines — which is what the Garmin
morning check at 06:00 uses — and the rested auto-wake (energy back to
100 overnight, outside quiet hours).

1. Screen and pet wake together (the old rested auto-wake flipped the
   pet flag but left the screen dark; that is fixed — the wake now goes
   through the ritual, which wakes both).
2. A rising chirp (the SDK's short 90 ms "go" sound).
3. A morning line on screen for 6 seconds. Inside the gentle-wake
   window (default 06:00–10:00) it is a full morning line with the day's
   weather outfit — e.g. "Morning! It's chilly — red coat and scarf on.
   Let's do today." Outside the window it is a short "Hey! I'm up. What
   are we doing?" The weather bit comes from her current outfit only;
   it never invents appointments, messages, or tasks — there is no
   Gmail/calendar data to quote, and the morning briefing itself still
   comes from Muse when Ana talks to her (see
   `prompts/alma-daily-routine.md`).
4. The happy bounce (the SDK's `muse_state_make_happy`) — her morning
   stretch.

### Quiet-hours gating

A pickup at 3 am lights the screen but does NOT wake the pet or play a
greeting — the existing rule, now enforced in one place (the ritual
state machine). The wake greeting only plays outside quiet hours. The
goodnight ritual always runs when asked: Ana asked her to sleep, and
the lullaby is short and quiet.

Low-battery sleep deliberately bypasses the ritual: when the cell is
nearly dead, silence and speed matter more than a lullaby, so
`alma_battery.c` still calls `alma_sleep_enter` directly.

## What the firmware can and cannot do here

Checked against the pinned SDK (2026-12-09):

- **Sound:** the SDK has a short UI chirp (`muse_audio_chirp`, 90 ms)
  and a general PCM write (`muse_audio_write`, 16 kHz mono). There is
  **no API for the firmware to make Alma speak a cloud voice line on
  its own** — spoken replies only come from Muse when Ana talks to her.
  So the ritual's words live on screen, and the same words are listed
  in `prompts/alma-daily-routine.md` so Muse's spoken goodnight/morning
  matches them. The lines on screen are English; when Ana switches to
  European Portuguese, Muse answers in Portuguese out loud — the
  on-screen line stays English for now.
- **Face:** the wind-down face reuses the existing sleepy mood and night
  outfit; no new avatar pose was written. The wake "stretch" reuses the
  SDK's happy bounce.
- **Sleep:** unchanged — light sleep, not deep sleep (see
  `docs/alma-foundations.md` for why deep sleep was rejected).

## Settings (portal / NVS, version 2)

| Setting | Range | Default |
|---|---|---|
| Rituals on/off | on / off | on (off = plain sleep/wake, silently) |
| Lullaby on/off | on / off | on (quiet) |
| Gentle wake window start / end | 0–23, must differ | 06:00 / 10:00 |
| Volume (already existed) | 0–100 | 50 (lullaby plays at half this; 0 = silent) |
| Quiet hours (already existed) | 0–23 | 22:00–07:00 |

Settings are version 2 now (was 1). A stored v1 blob is upgraded in
place on first boot: v1 fields are kept, the four ritual fields take
their defaults, and the upgraded blob is saved — so nothing Ana already
set in the portal is lost if the foundations ship first as v0.2.7 and
the rituals follow as v0.2.8. The upgrade is host-tested
(`alma_settings_migrate_v1`).

The portal also has two new buttons — "Put Alma to sleep" and "Wake
Alma up" (POST `/ritual`, PIN-gated like the settings form) — and the
JSON at `/api/settings` carries the four new fields (never the PIN).

## Remote console and status

- `>alma_ritual?` — state (`idle` / `winding down` / `sleeping` /
  `waking`) and the ritual settings.
- `>alma_ritual=goodnight` / `=wake` / `=skip` — all on the remote
  allow-list too (`alma.console`), so the Garmin wind-down/morning
  checks can use them, and the existing `alma_pet=sleep` / `=wake`
  lines now run the ritual as well.
- `alma.status` carries `ritual_state` (JSON) and a `ritual …` line
  (text).

## Files

- `firmware/src/alma_ritual.{h,c}` — pure state machine, line picking,
  lullaby notes/samples (host-tested) + ESP glue: a small task runs the
  timed sequences, triggers post commands and return immediately.
- `firmware/src/alma_settings.{h,c}` — four new fields, version 2,
  v1 migration, query parsing, JSON.
- `firmware/src/alma_portal.c` — ritual fields, Sleep/Wake buttons,
  POST `/ritual`.
- `firmware/src/alma_ui.{h,c}` — `alma_ui_show_line()` / `hide_line()`
  (one short sentence above the care row, hidden by a one-shot timer);
  Sleep button and 3-tap sleep/wake now go through the ritual; a tap
  during the wind-down cancels it.
- `firmware/src/alma_pet.c` — quiet-hours auto-sleep and the rested
  auto-wake go through the ritual; talking during a wind-down cancels it.
- `firmware/src/alma_sleep.c` — pickup detection now calls the ritual
  wake (screen-only at night, greeting by day); console sleep/wake go
  through the ritual.
- `firmware/src/alma_diag.{h,c}`, `firmware/control/.../alma_control_extension.inc`
  — new allow-listed lines and the `ritual` status line.
- `firmware/patches/0001-alma-update.patch` — `alma_ritual.c` in the
  build, `alma_ritual_init()` after pet/handle, console dispatch.
- `tests/alma_ritual_test.c` (51 checks), extended `alma_settings_test.c`
  (82 checks, was 59) and `alma_diag_test.c` (60 checks, was 54).

## Host tests

`bash tests/run_tests.sh`: 331 checks in total, all passing — weather
30, diagnostics 60, handling 23, OTA manifest 30, battery 39, sleep
16, settings 82, rituals 51 — plus the build-time manifest checker in
good and bad cases. The ritual tests cover: trigger → wind-down →
sleep, wake → greeting, skip/interrupt, quiet-hours gating, rituals
off / lullaby off / volume 0, the gentle-wake window (including a
midnight-wrapping window), line rotation, every weather bit, and the
lullaby notes (descending, 640 ms, soft peak, silence at volume 0).

## Still needs the board

Host tests prove the logic; they cannot prove the hardware. In order,
after the foundations board tests:

1. **Full firmware build + flash** (Mac Mini USB, or Actions build +
   OTA). The ESP-only parts (ritual task, chirp/lullaby playback, the
   LVGL line) do not compile in host tests.
2. **Goodnight on the real device:** 3-tap sleep — sleepy face, line,
   soft lullaby, then dark and asleep. Check the lullaby volume/timing
   on the real speaker: is it too loud, too quiet, or clipped? Tap
   during the 3 seconds and confirm she stays up.
3. **Wake on the real device:** pick her up in the morning — rising
   chirp, morning line with the day's outfit, happy bounce. Pick her
   up at night (quiet hours) and confirm the screen lights with no
   greeting and she stays asleep.
4. **Portal:** toggle rituals/lullaby off and on, change the gentle
   wake window, confirm the changes apply and survive a reboot.
5. **Remote:** `alma_ritual=goodnight` / `=wake` via `alma.console`,
   and the Garmin wind-down at 22:00 — it will now play the goodnight
   ritual (quiet lullaby). If Ana does not want sound at wind-down,
   turn the lullaby off in the portal.
6. **Rested auto-wake:** leave her asleep overnight with energy
   reaching 100 after 07:00 and confirm she wakes with the morning
   greeting (and that the screen wakes with her — the old bug).

## What was deliberately not done

- **No spoken ritual lines from firmware** — there is no SDK API for
  it; the words are on screen, and Muse says them out loud when Ana
  talks to her (prompts updated to match).
- **No new avatar pose** — sleepy mood + night outfit, and the happy
  bounce, already existed.
- **No habit streaks, games, or tutoring** — out of scope for this
  step; growth is still powered-on minutes only.
- **No deep sleep, no BLE changes, no cloud** — as in the foundations.
- **No Gmail/calendar data in the morning line** — it quotes only the
  weather outfit, which is real data on the device.
