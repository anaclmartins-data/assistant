# Alma fidget spinner — first game (unreleased v0.2.7, local branch `alma-fidget-spinner`)

Alma's first game, built on the foundations (battery/light sleep, settings
portal, OTA manifest gate) and the sleepy/wake rituals. It is a small,
self-contained game: one new source pair, one settings version bump, and
wiring into the existing touch, console and portal paths. Nothing in the
avatar, needs, growth, weather, rituals, remote console or OTA gate
changed behaviour.

## Entry and exit

**Entry: hold Alma's face for about a second (long-press).** The face
canvas gets an `LV_EVENT_ALL` handler (`alma_ui_canvas_event`, registered
in the SDK patch next to the existing `on_canvas_clicked`). It watches
PRESS / RELEASE: a press held ≥900 ms without moving more than 24 px is a
long press and opens the spinner; anything else is left alone.

Why it does not clash with the care gestures:

- 1 tap pet / 2 taps feed / 3 taps sleep-wake all run on LVGL's
  `LV_EVENT_CLICKED`, which only fires for a short press. A long press
  never produces a tap, so holding her face never pets, feeds or sleeps
  her.
- A drag is a volume swipe (SDK) or a flick inside the game; moving
  >24 px vetoes entry, so a swipe never opens the spinner by accident.
- A hold while she is asleep does nothing — sleep still wins.
- A suppression flag swallows the CLICKED event if LVGL happens to send
  one after a long press, and `alma_ui_tap()` returns early while the
  game is open, so taps inside the game never feed or pet her.
- The game can also be opened remotely: `alma_spinner=open` on the
  console (`alma.console`), and the portal footer carries the tip:
  "hold Alma's face for a second to open the fidget spinner".
- **Settings menu row (2026-12-11, on `main`, unreleased):** a
  "Spinner" row sits with Alma's other rows (Pomodoro, Spinner,
  Outfit) on the SDK settings home menu; its value shows the best
  spin ("best 412 RPM", blank before any qualifying spin). Tapping
  it opens the game on the face. The long-press entry is unchanged.
  Opening is a no-op while the game is already open, while she is
  asleep, while the game is off in the portal, or while the Pomodoro
  panel owns the face (`alma_spinner_open_ui()` guards all four, so
  the menu, console and long-press entries behave the same).

**Exit:** the X button on the panel, the Sleep button (which closes the
game first, then the goodnight ritual), console `alma_spinner=close`,
60 s without a flick, or falling asleep — the game's 50 ms timer closes
it if the pet is sleeping, which covers the goodnight ritual,
low-battery sleep and quiet-hours auto-sleep. On exit the panel is
deleted and Alma's face is right there underneath, untouched.

## The spinner

A 3-lobed spinner in Alma's pixel-art colours: light-blue lobes
(0x5CC8F0 / 0x7FD4F5 / 0x4AB8E0), dark hub (0x2A3550), and her pink bow
(0xF0A8C8) as a small nod on top. The panel is 320x340, centred with a
−10 y offset, transparent, so Alma shows through around the spinner and
the top strip (status/mic) and bottom care row stay uncovered — the Sleep
button still works from inside the game. The lobes are LVGL circle
objects repositioned by cos/sin each 50 ms tick (20 fps), not image
rotation, because the avatar is drawn by the SDK and there is no spinner
image asset to rotate.

**Flick / drag** (CST820 touch, panel `LV_EVENT_ALL`): PRESSING gives
points via `lv_indev_get_point`, converted to panel-local coordinates;
the angle around the hub comes from `atan2`. While dragging, the spinner
follows the finger and angular velocity is sampled from the movement,
smoothed 0.7 old / 0.3 new. Grabbing a spinning spinner stops it dead. A
quick tap on the spinner gives a gentle nudge spin of 10 rad/s.

## Physics (pure, host-tested — `firmware/src/alma_spinner.c`)

- Angular velocity in rad/s. A fling is clamped to ±180 rad/s
  (≈1719 RPM). A flick under 3 rad/s (≈29 RPM) is a nudge, not a fling.
- Friction: exponential decay, time constant τ = 2.0 s
  (ω(t) = ω₀·e^(−t/2)). The spinner stops below 0.5 rad/s.
- A hard flick (180 rad/s) spins ≈11 s; 30 rad/s (≈286 RPM) ≈8 s.
- A tick sounds each 120° of rotation (one lobe passing the top).
- RPM readout = |ω|·60/2π, rounded. Best-spin record is the peak RPM of
  a finished spin, persisted in NVS (`alma` namespace, key `spin_best`,
  u32 RPM) — it survives reboots and is never reset except by
  `alma_spinner=reset-best`.

## Sound

A short soft tick (15 ms, 1400 Hz sine, decaying, amplitude 3000 × 0.5 ×
volume/100) when a lobe passes, at most one per 80 ms, only while
2 < ω < 160 rad/s. It reuses the existing volume setting (0 = silent)
and the new `spinner_sound` portal toggle. Quiet, by design — a game
tick should never be louder than her voice.

## Reward (bounded, never touches mood or growth)

A spin that ends with a peak ≥300 RPM earns happiness +3 and costs
energy 1, once per spin, via `alma_pet_play_reward()` in `alma_pet.c`
(clamps 0..100, saves, mood is derived, never set directly). Below
300 RPM is a nudge: no reward, no best. Closing mid-spin discards the
spin (no reward, no best), so happiness cannot be farmed by
open-flick-close. Growth is untouched — still powered-on minutes only.
Playing costs a little energy, so she does get tired if Ana plays a lot;
it never bypasses hunger or sleep.

## Settings (v3)

`ALMA_SETTINGS_VERSION` 2 → 3. New fields `spinner_on` and
`spinner_sound`, both default on, appended after the ritual fields.
`alma_settings_v2_t` + `alma_settings_migrate_v2()` added; v1 → v3 goes
through the defaults (spinner defaults included), v2 → v3 keeps the
ritual fields. Query keys `spinner` / `spinner_sound`, JSON keys
`"spinner"` / `"spinner_sound"`, JSON buffers bumped 384 → 448 bytes in
`alma_settings.c` and `alma_portal.c`. The portal form has two new
selects (Game on/off, Spinner sound on/off) plus the tip line. Turning
the game off disables long-press entry; the console still reports the
best. Init logs "upgraded settings v2 -> v3 (spinner defaults)" /
"v1 -> v3 (ritual + spinner defaults)".

## Remote console / diagnostics

`alma_spinner?` / `=open` / `=close` / `=spin:RPM` (1–4 digits, 1–1719)
 / `=reset-best`, added to the `alma_diag_parse()` allow-list, the
`alma_diag_action_t` enum, the `alma_control_extension.inc` dispatch and
`action_name()`, and `alma_diag_status_t` (fields `spinner_best_rpm`,
`spinner_open`). `alma.status` carries a line
`spinner best %u rpm (open|closed)` and JSON
(`spinner_best_rpm`, `spinner_open`).
`alma_spinner=spin:RPM` opens the game if closed, then flings it at that
RPM — a remote test without touching the screen. A pending fling is
applied once the panel exists (the panel is created on the LVGL task via
`lv_async_call`, the same mechanism the rituals use; state flips
immediately, objects are created/deleted only on the LVGL task).

## Thread safety

LVGL panel creation/deletion only on the LVGL task via `lv_async_call`.
`alma_spinner_open_ui()` / `close_ui()` flip pure state immediately and
schedule the object work. Console `=spin:` uses a pending-fling RPM
applied once the panel exists.

## What still needs the real board (cannot be host-tested)

- Touch responsiveness and flick feel (is 900 ms / 24 px the right
  long-press feel? does LVGL suppress CLICKED after a long press in
  practice?).
- Spin sound volume on the real speaker.
- Frame rate on the real display (20 fps tick, three circles repositioned
  per tick).
- Whether the panel's transparent area correctly leaves the mic/status
  area and the care row usable.
- The 60 s idle exit and the sleep-closes-game path on the device.
- The Settings menu Spinner row: present between Pomodoro and
  Outfit, best-RPM value correct, tap opens the game; with a
  Pomodoro panel open, the row does not open the spinner over it.

## Files

- New: `firmware/src/alma_spinner.{h,c}`, `tests/alma_spinner_test.c`,
  `docs/alma-fidget-spinner.md` (this file).
- Changed: `firmware/src/alma_ui.{c,h}` (canvas event, suppression flag,
  tap guard), `alma_pet.{c,h}` (`alma_pet_play_reward`), `alma_settings.{c,h}`
  (v3, spinner fields), `alma_portal.c` (form + tip + JSON buffer),
  `alma_diag.{c,h}` (console + status), `firmware/control/alma_control/
  integration/alma_control_extension.inc` (dispatch, action name,
  status JSON), `firmware/patches/0001-alma-update.patch` (GADGET_SRCS,
  `alma_spinner_init()` in `muse_glue.c`, `alma_spinner_console()` in
  `sdk_token_console.c`, canvas event registration in `muse_ui.c`),
  `tests/run_tests.sh`, `tests/alma_settings_test.c`,
  `tests/alma_diag_test.c`, `CLAUDE.md`.

## Tests

Host suite: `bash tests/run_tests.sh` — all green, 392 `ok` lines,
including 53 new spinner checks (physics, drag/fling, reward/best,
entry classifier) plus settings v3 migration/query/JSON checks and diag
parse/status checks for the new console lines. ESP-IDF v6.0.3 build of
v0.2.7 (foundations + rituals + spinner) succeeded; the test image was
signed with a throwaway key only, and the image and key were deleted —
it must never be installed or released.
