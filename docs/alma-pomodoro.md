# Alma Pomodoro timer (unreleased, on `main`, no tag yet)

A Pomodoro timer on the menu Ana already uses: a **Pomodoro** row on
the SDK settings home menu (the touchscreen menu with About in it),
added by `firmware/patches/0001-alma-update.patch` the same way "Check
for update" was added to the About page. Tapping the row opens the
timer panel on Alma's face and, when no session is running, starts the
first focus straight away — one tap to start. The row's value shows
the countdown while a session runs (`24:31`, `break 4:12`,
`long 14:12`, `paused 24:31`), blank when idle.

Nothing in the avatar, needs, growth, weather, rituals, spinner,
intentions or OTA gate changed behaviour. The avatar art is untouched:
there is no "focused" mood in the mood derivation, so the panel and
countdown carry the focus, and Alma's face stays honestly derived
from her needs.

## The cycle

Focus → break → focus → break → focus → break → focus → long break →
round again, until Ana cancels. Defaults 25/5/15 minutes, long break
after 4 focus sessions. Session lengths are set in the settings
portal (focus 5–90, break 1–30, long break 5–60); a length changed
mid-session applies from the next phase that starts, never mid-phase.

**Panel:** transparent, centred on the face (320×340, as the
spinner's), so Alma shows through around the countdown; the top strip
and the bottom care row stay uncovered. Phase label, big countdown,
"N of 4 done", hint pill, X top-right.

- **Tap the panel** — pause / resume. Pausing freezes the remaining
  time; resuming re-arms the deadline from it.
- **X** — cancel the session. No penalty, the set resets.
- **Sleep button / goodnight / falling asleep** — the panel is left
  alone and the timer keeps counting. Alma wakes to the live
  countdown. This is deliberate and differs from the spinner (a game
  closes when she sleeps; a timer Ana set must not).
- Face taps and the spinner long-press are guarded while the panel is
  open, so they cannot pet/feed/sleep her or open the game over it.

## Engine: keeps counting with the screen dark

The countdown is a 1 s `esp_timer` (`alma_pomo`), not an LVGL timer,
so it runs whether or not the panel is open and whether or not the
screen is awake. Phase deadlines are anchored to each other, so if
the chip sleeps through whole phases the machine cascades through
every deadline it crossed — no drift, and every completed focus is
counted. Panel labels refresh via `lv_async_call` (LVGL is not
thread-safe), one queued refresh at a time so a stalled LVGL task
cannot accumulate a backlog.

## Sound and reward

At the end of a focus session: a rising chirp (the SDK's
`muse_audio_chirp`, "go"), Alma's happy bounce
(`muse_state_make_happy()`, as in the wake ritual), and the spinner's
reward — happiness +3, energy −1, via `alma_pet_play_reward()`
(clamped, saved, mood derived, never set). If the chip slept through
several focus sessions, each is rewarded, capped at one set (4) per
tick so a long sleep cannot swing her needs in one jump. At the end
of a break: a falling chirp ("done") as focus resumes. Cancelling
earns nothing and costs nothing.

The chirp is gated on the existing volume setting only (0 = silent),
like the breathing tone; there is no separate Pomodoro sound toggle.
Quiet hours do not silence it — Ana set the timer, so the chirp is
hers to hear, and it fires with the screen dark. Volume is the
control.

## Settings (v5)

`ALMA_SETTINGS_VERSION` 4 → 5. New fields `pomodoro_focus_min`
(5–90, default 25), `pomodoro_break_min` (1–30, default 5) and
`pomodoro_long_break_min` (5–60, default 15), appended after the
morning-intentions fields. `alma_settings_v4_t` +
`alma_settings_migrate_v4()` added; older blobs migrate through the
defaults (Pomodoro defaults included), a v4 blob keeps every value
and gains 25/5/15. Query keys and JSON keys match the field names;
JSON buffers bumped 512 → 640 bytes in `alma_settings.c` and
`alma_portal.c`. The portal form has three number inputs plus a tip
line. Init logs "upgraded settings v4 -> v5 (Pomodoro defaults)".

## Remote console / diagnostics

`alma_pomodoro?` / `=open` / `=close`, added to the
`alma_diag_parse()` allow-list, the `alma_diag_action_t` enum, the
`alma_control_extension.inc` dispatch and `action_name()`, the USB
serial console dispatch in the SDK patch, and `alma_diag_status_t`
(fields `pomodoro_state`, `pomodoro_paused`, `pomodoro_remaining_s`,
`pomodoro_focus_done`). `=open` starts a session if idle and opens
the panel (as the menu row does); `=close` cancels (as X does).
`alma.status` carries a line `pomodoro idle` /
`pomodoro focus 24:31 (2/4 done)` and matching JSON fields. There is
no remote pause — tap the panel to pause.

## Wiring

- `firmware/src/alma_pomodoro.c/.h` — pure state machine at the top
  (host-tested), ESP glue below. Copied into the SDK `esp32/main/` by
  `scripts/build-alma.sh` like every `alma_*` file; added to
  `GADGET_SRCS` by the patch.
- Patch hunks: menu row + handler + countdown value in
  `muse_settings_ui.c`, `alma_pomodoro_init()` in `muse_glue.c`
  (after intentions), console dispatch in `sdk_token_console.c`.
- `alma_ui.c`: face handover in `alma_ui_build()`, tap and
  long-press guards while the panel is open.

## Tests

`tests/alma_pomodoro_test.c` (78 checks): focus/break cycling, long
break after 4 focus sessions and set reset, pause/resume (including
a 10-hour pause), cancel, cascade jumps (60 min and a day), mid-phase
length changes, bad-config clamping, settings defaults/ranges/query
keys/JSON, and v4 → v5 migration preserving every value. Diag
allow-list and status-line checks added to `tests/alma_diag_test.c`.
All host tests pass (`bash tests/run_tests.sh`).

## On-device checks still needed (Alma was offline when this landed)

1. Settings menu shows the Pomodoro row (after Live call, before
   Sound); tapping it starts a 25:00 focus on the face.
2. Countdown ticks each second; menu row value counts down while a
   session runs and clears after cancel.
3. Tap panel pauses/resumes; X cancels with no needs change.
4. Shorten lengths in the portal (e.g. focus 5) and confirm: break
   starts with chirp + bounce, happiness +3 / energy −1 in
   `alma.status`, falling chirp when focus resumes.
5. Let the screen sleep mid-focus: phase-end chirp still fires;
   waking shows the live countdown.
6. Portal lengths save and survive reboot; settings log shows the
   v4 → v5 upgrade once, existing settings intact.
7. `alma.console alma_pomodoro?` / `=open` / `=close` remotely;
   `alma.status` pomodoro line correct in each state.
8. Volume 0 silences the chirp; quiet hours do not.
