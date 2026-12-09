# Alma morning intentions — mind coach (unreleased v0.2.7, local branch `alma-morning-intentions`)

Ana asked (2026-12-09) for Alma as a mind coach for meditation and
journaling, which she tries to keep up but can't. The morning part is a
5-minute-planner style check-in: in the morning of that day, Ana plans
her day by voice — her top 3 intentions — and it lands on Google
Calendar. It is built on the foundations (settings portal, OTA manifest
gate), the sleepy/wake rituals and the fidget spinner. One new source
pair, one settings version bump, and wiring into the existing wake,
voice-poll, touch, console and portal paths. Nothing in the avatar,
needs, growth, weather, rituals, spinner, remote console or OTA gate
changed behaviour.

## The split, stated plainly

- **On Alma (this feature):** the prompt, the on-screen list, the
  2-minute breathing timer. Alma shows the prompt after her wake
  greeting (inside the gentle-wake window 06:00–10:00), Ana talks to her
  through the NORMAL voice path (push-to-talk; the firmware does not
  transcribe speech and has no speech pipeline of its own), and Alma
  shows a tick per intention as Muse confirms it.
- **In Muse (the cloud; `prompts/alma-daily-routine.md` §2):** Muse
  hears the intentions, repeats them back, creates the Google Calendar
  focus blocks for that day, and sends `alma_intentions=tick:N` /
  `=done` back to the device over `alma.console` (the same remote path
  the Garmin checks already use for wake/pet/sleep). Google Calendar is
  connected to Muse, NOT to Alma's firmware: Alma cannot read or write
  the calendar herself, and this firmware never pretends otherwise. No
  calendar API, no token, no credential is anywhere in this firmware.
- The 06:00 chat cron `alma-morning-intentions` is the stopgap until
  this firmware version is installed. It is NOT changed or deleted here.

## What the firmware can and cannot do here

- **Sound:** the breathing tones are short soft sine notes through
  `muse_audio_write`, like the lullaby and the spinner tick. There is
  NO API for firmware to make Alma speak a cloud voice line on its own
  — spoken replies only come from Muse when Ana talks to her. So the
  intentions words live ON SCREEN as prompts and ticks, and Muse says
  them out loud (prompts updated to match).
- **Voice:** the pet's 5 s poll already notices LISTENING/SPEAKING
  (`alma_pet.c` poll_cb). That is how the firmware knows Ana is
  talking: PROMPTING -> LISTENING. It hears THAT she is speaking,
  never WHAT she says.
- **Face:** no new avatar pose. The breathing visual is a circle on
  the intentions panel that grows and shrinks with the breath.

## Trigger and exit

**Trigger: the wake ritual, after the morning greeting.** The ritual
task waits 4 s after the greeting line (so Ana reads it), then calls
`alma_intentions_on_wake(gentle)`, with `gentle` = inside the
gentle-wake window. When rituals are off there is no greeting task, so
`alma_ritual_wake()` calls the same hook with the window computed
directly. The prompt opens only when all of these hold: intentions on
in settings, inside the window, she is awake, and she has not been
prompted yet today (one NVS day key, `intent_day`). A 3 am pickup
(screen-only wake) never prompts: the ritual returns early before the
hook. It can also be opened directly — portal button, or console
`alma_intentions=open` — which bypasses the window (a direct ask is a
direct ask) but still respects intentions-on, awake, and once-a-day.

**Exit:** the X button on the panel, the Sleep button (which closes
the panel first, then the goodnight ritual), console
`alma_intentions=close`, 10 minutes with no voice (the prompt closes
quietly), or falling asleep — the panel's 100 ms timer closes it if the
pet is sleeping, which covers the goodnight ritual, low-battery sleep
and quiet-hours auto-sleep. On exit the panel is deleted and Alma's
face is right there underneath, untouched.

## The prompt

A 320x340 panel, centred with a −10 y offset, transparent, so Alma
shows through around it and the top strip and bottom care row stay
uncovered — the Sleep button still works from inside the prompt. It
shows:

- The prompt line (rotating by day): "Top 3 today? Tell me — I'll put
  them on your calendar." / "Morning! What are your 3 intentions
  today?" / "What matters most today? Just three."
- The journal line underneath, when journaling is on (rotating by
  day): "What's one thing you're carrying into today?" / "What would
  make today feel good?" / "What's one small thing you could let go of
  today?"
- Three intention slots, each "○" until Muse ticks it ("✓ 1." …). The
  firmware does not know the words — it only knows a slot is confirmed.
- A "Breathe" button (when breathing is on) and the X.

While the prompt is open, taps on the face belong to the panel:
`alma_ui_tap()` returns early while it is open, so a tap never pets,
feeds or sleeps her mid-morning. The care buttons still work (Sleep
closes the panel first). Voice activity switches the prompt line to
"I'm listening…".

**Done:** when Muse sends `alma_intentions=done` (or the third tick
lands), the panel shows "Done — it's on your calendar. Let's do
today." for 6 s, then closes by itself. Fewer than three intentions is
fine — Muse ticks the ones given and sends `=done`.

## Kind about missed days

There are no streaks anywhere in this feature. If Ana does not speak,
the prompt closes quietly after 10 minutes; if she misses a day,
tomorrow's prompt comes back exactly the same, with no mention of the
miss. The state machine holds nothing across days except the
once-a-day NVS key, and the prompt (`prompts/alma-daily-routine.md`
§2) tells Muse the same: never "you missed yesterday", never catching
up, never guilt. The journal line is remembered in the conversation
only — Muse picks it up the next morning ("Yesterday you were worried
about X, how did it go?") as a friend asking, never as a check.

## Breathing (pure, host-tested — `firmware/src/alma_intentions.c`)

2 minutes, 4 s in / 4 s out, 15 cycles. A circle on the panel grows
0.55x → 1.0x as she breathes in and shrinks back as she breathes out;
a soft tone marks each phase change (440 Hz in, 330 Hz out, 200 ms,
at the existing volume setting — silent when volume is 0). A countdown
shows the time left. It is skippable: X, or Sleep, ends it at once.

- Started from the prompt ("Breathe" button) or on its own (portal
  button, console `alma_intentions=breathe`). From the prompt, finishing
  returns to the prompt — the morning is still going. On its own,
  finishing closes quietly.
- The timer is driven by the panel's 100 ms tick, like the spinner's
  50 ms tick; the pure step function takes dt_ms and returns
  phase/scale/tone/done, so the timing is host-tested without a board.

## State machine (pure, host-tested)

`alma_intentions_step()` in `firmware/src/alma_intentions.c`, states
IDLE → PROMPTING → LISTENING → (BREATHING) → DONE → IDLE. The gates:

- OPEN needs intentions on, awake, not prompted today, and inside the
  window (or a direct open). Second open same day, open at night, open
  while asleep, open with intentions off: all no-ops.
- VOICE only moves PROMPTING → LISTENING.
- TICK takes the slot from the context (1..3); a repeat tick is
  ignored; the third distinct tick moves straight to DONE.
- DONE shows the confirmation; the glue closes it after 6 s.
- CLOSE / TIMEOUT / SLEEP from any open state return to IDLE, quietly.
- BREATHE needs breathing on and awake; BREATH_DONE returns to the
  prompt when breathing started there, else closes.

## Settings v4

`alma_settings.h` / `alma_settings.c`, version 4 (was 3). Three new
fields, all default on: `intentions_on` (the morning prompt),
`breathing_on` (the 2-minute breathing), `journal_on` (the journal
prompt). The gentle-wake window (`wake_start`/`wake_end`, 06:00–10:00)
is reused as the morning prompt window — no new window fields. A v3
blob is a prefix of a v4 blob; `alma_settings_migrate_v3()` keeps the
v3 fields and gives the three new ones their defaults, and the ESP
init upgrades a stored v3 blob in place (like v1→v2 and v2→v3 before
it). Portal fields `intentions` / `breathing` / `journal` (on/off),
JSON keys of the same names, and two portal buttons: "Open the morning
intentions" and "Start the 2-minute breathing" (POST `/intentions`,
PIN-gated like the ritual form).

## Remote console

Allow-listed lines, same as the spinner's (`alma_diag.c`): 
`alma_intentions?` (status), `=open`, `=close`, `=breathe`, `=done`,
`=tick:1..3`. Ticks outside 1..3, and any other verb, are refused.
`alma.status` gained one line: `intentions <state> <n>/3 ticks`
(state idle / prompting / listening / breathing / done). The control
extension reports `intentions_state` and `intentions_ticks` in the
`alma.status` JSON payload too.

## Files changed (branch `alma-morning-intentions`, from `c7f919f`)

- `firmware/src/alma_intentions.{h,c}` — new: pure state machine,
  breathing timer, lines, and the ESP glue (LVGL panel, tones, NVS
  day, console, portal triggers).
- `firmware/src/alma_settings.{h,c}` — v4: three new fields, migration,
  query keys, JSON.
- `firmware/src/alma_diag.{h,c}` — six new allow-listed console lines,
  status line.
- `firmware/src/alma_portal.c` — three new form fields, POST
  `/intentions` (open / breathe), JSON buffer 512.
- `firmware/src/alma_ritual.c` — wake hook: after the greeting (4 s
  delay), or on a plain wake when rituals are off.
- `firmware/src/alma_pet.c` — voice poll calls
  `alma_intentions_note_voice()`.
- `firmware/src/alma_ui.c` — taps swallowed while the prompt is open;
  Sleep button closes the panel first.
- `firmware/patches/0001-alma-update.patch` — `alma_intentions.c` in
  GADGET_SRCS, `alma_intentions_init()` in `muse_glue_start()`.
- `firmware/control/alma_control/integration/alma_control_extension.inc`
  — `intentions_state` / `intentions_ticks` in status JSON + text.
- `prompts/alma-daily-routine.md` — new §2, morning intentions: repeat
  back, tick, calendar focus blocks, clashes said plainly, next-day
  journal follow-up, kind about missed days.
- `tests/alma_intentions_test.c` — 49 checks (state machine, breathing,
  lines). `tests/alma_settings_test.c` — v3 migration, new defaults,
  query keys, JSON. `tests/alma_diag_test.c` — intentions console lines
  and status line. `tests/run_tests.sh` — new suite entry.

## Host tests

`bash tests/run_tests.sh` — all suites pass (exit 0, "ALL HOST TESTS
PASSED"): weather 30, diagnostics, handling, OTA manifest 30, battery
39, sleep 16, settings 115, rituals 51, spinner 53, intentions 49,
manifest script. Total 474 `ok` lines, 0 failures.

## Still needs the board / Mac Mini

- **Voice capture flow:** the prompt opens after the wake greeting;
  Ana speaks; the panel switches to "I'm listening…"; Muse repeats the
  intentions back and ticks them (`alma_intentions=tick:N` / `=done`
  over `alma.console`); the calendar blocks land on Google Calendar.
  The on-device half (prompt, listening, ticks, done) and the cloud
  half (Muse hearing, repeating, calendar) have to be seen working
  together — the host tests cover neither the voice path nor the
  calendar.
- **Screen layout on the real display:** the 320x340 panel, the three
  slots, the journal line wrapping, the breathing circle, and whether
  the top strip / care row stay usable.
- **Breathing feel and timing:** the circle growth, the soft tones at
  the existing volume, the 2-minute length, skipping with X.
- **Portal toggles:** intentions / breathing / journal on/off, the two
  new buttons, and the once-a-day gate (prompt once, then not again
  until tomorrow).
- **Wake hook timing:** the 4 s delay after the greeting, the plain-wake
  path with rituals off, no prompt at a 3 am pickup, no prompt outside
  06:00–10:00.
- **Settings migration on the real NVS:** a device on v3 settings
  upgrades to v4 in place, keeping its values.
