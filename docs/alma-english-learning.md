# Alma Learn English (unreleased, on `main`, no tag yet)

Portuguese -> English practice as a menu option Ana opens herself:
a **Learn English** row on the SDK settings home menu, grouped with
Pomodoro / Spinner / Outfit, added by
`firmware/patches/0001-alma-update.patch` the same way those rows
were. Ana reopened this on 2026-12-12 ("a menu option that opens up
a Portuguese English learning option"). English teaching was Alma's
original vision, paused 2026-12-08 in favour of friend/assistant
first; it is back only as an option, never as her default behaviour.
Outside a session she is still a friend first — no lessons, no
quizzes, no correction (the prompts say so).

The row's value shows the level and finished sessions (`B1, 12
sessions`, `3 sessions`, `C1`), blank before anything is set.

## The panel

Tapping the row opens a panel on Alma's face (320×340, as the
Pomodoro's; the top strip and the bottom care row stay uncovered):

- **Four modes**, each a tappable button with a hint line:
  Conversation (free talk, gentle fixes), Pronunciation
  (ship/sheep, think/this), Word traps (actually, depend on,
  tenses), Listening (hear it, say what you heard).
- **Level button** — cycles Auto -> A1 -> A2 -> B1 -> B2 -> C1 ->
  C2 -> Auto and persists at once (settings v7). The portal's Learn
  English level select edits the same value, so panel and portal
  always agree.
- **X** — close, no penalty. The Sleep button closes it too.
- Tapping a mode shows the **phrase panel**: the exact phrase to say
  first ("Alma, let's practise pronunciation"), a **Start call**
  button, and **Back** to the mode list.

Face taps and the spinner long-press are guarded while the panel is
open, and the panel refuses to open over the Pomodoro / spinner /
morning-intentions panels (and vice versa) — one panel owns the
face at a time. It does not open while she is asleep.

## How the session actually starts (mechanism and limits)

Checked against the pinned SDK (2026-12-12):

- Firmware **can** start a live call: `muse_call_start_from()` is
  the same entry point the SDK's own "Live call" menu row uses
  (`CONFIG_MUSE_GADGET_BLE_LIVE_CALL`, on by default on this PSRAM
  board). Start call uses it, then shows the face so the calling
  screen / live pill is visible. A call already up is joined, not
  restarted.
- Firmware **cannot** prime the cloud prompt or pass the picked
  mode: the BLE live-call command carries a boolean
  (`mg_ble_live_call(bool)`), and the start "why" string only
  reaches the device log and the call timeline tag. That is why the
  panel shows the phrase and Ana says it first when the call
  connects — `prompts/alma-english-learning.md` keys on those exact
  words. The phrases live in `alma_learn.c` (`MODE_PHRASES`) and in
  the prompt; change them in both places or not at all.
- The firmware hears **that** Ana is speaking, never **what** — it
  does not transcribe, quiz or score. Tap-the-answer exercises are
  therefore spoken-answer in v1 ("ship or sheep?" — she says which
  she heard): there is no channel for the cloud to put option
  labels on the panel, because the remote console is an exact-match
  allow-list with no free text. Unlabelled buttons would be faking
  it.
- If live call is not compiled in / not supported on the board,
  the phrase panel says "Hold the talk button and say:" and the
  button reads "Got it" — push-to-talk with the same phrase works
  the same way in the cloud.

The tutor itself is cloud-side: `prompts/alma-english-learning.md`
(level-adaptive CEFR A1-C2, English working language with brief
European Portuguese only when stuck, gentle recast correction, the
Portuguese traps and pronunciation targets, 5-10 minute sessions,
recurring mistakes remembered and revisited, no guilt/streaks).

## Settings (v7)

`learn_level` (0 = Auto, 1..6 = A1..C2, default Auto) and
`learn_sessions` (finished-session count, default 0), appended
after the location fields so a v6 blob is a prefix of a v7 blob.
`alma_settings_migrate_v6()` preserves every v6 value exactly —
location fields and any manual override included — and gives the
learn fields their defaults. Older migrations (v1-v5) land on the
same defaults. Validation, sanitise, query parsing (`learn_level`)
and JSON (`learn_level`, `learn_sessions`) follow the house
patterns; the portal gains a level select and a sessions line.

## Reward and session counting

At the end of a session Muse sends `alma_learn=done`: the count
goes up and persists, and Alma gets happiness +3 / energy -1 (the
spinner/Pomodoro reward) with the happy bounce. Mood is derived
from the needs as always. Nothing is counted or rewarded for
opening the panel or starting a call, and there are no penalties,
streaks or missed-day mentions anywhere.

## Remote console / diagnostics

Allow-list extended (`alma_diag.c`, host-tested):
`alma_learn?|=open|=close|=done|=level:0..6`, dispatched in the
control extension to `alma_learn_console()`; the USB console takes
the same lines via the patch. **There is no start line**: a call
(and the microphone) is only ever started by a physical tap on the
panel, so it can never be opened remotely. `alma.status` gains
`learn_state` / `learn_mode` / `learn_level` / `learn_level_name` /
`learn_sessions` JSON plus a `learn …` text line.

## Wiring

- `firmware/src/alma_learn.{h,c}` — pure modes/phrases/level/panel
  state machine + ESP panel/call/settings/reward/console glue.
- Patch: menu row + tick value (`muse_settings_ui.c`),
  `alma_learn.c` in main CMake, `alma_learn_init()` in
  `muse_glue.c`, console dispatch in `sdk_token_console.c`.
  Regenerated from a scratch SDK clone at the pinned commit;
  applies cleanly to a pristine checkout, same 8 files as before.
- `alma_ui.c`: face hand-over, tap/long-press guards, Sleep closes
  the panel. Spinner and Pomodoro refuse to open over it.

## Tests

`tests/alma_learn_test.c` (69 checks): modes/phrases/hints, level
names/cycling, menu value, session counting, panel state machine
(open asleep refused, pick/back/start/close, invalid picks).
Settings tests now 171 (v7 defaults, v6 migration preserving
location + manual override, validation/sanitise/query/JSON);
diagnostics tests now 123 (learn allow-list incl. `alma_learn=start`
refused, status line); Pomodoro test settings-version assert
bumped to 7. All host tests pass. Full firmware compile+link
verified locally (see the commit report).

## On-device checks still needed (Alma was in Portugal, offline)

1. Settings menu shows Learn English after Outfit, value blank at
   first; tapping it opens the mode panel on the face.
2. Each mode button shows its phrase panel; Back returns; X closes
   from both panels; Sleep button closes it.
3. Level button cycles Auto/A1..C2 and survives reboot; portal
   select shows the same level and changing it there shows on the
   panel/menu row.
4. Start call starts a live call (calling screen, then face with
   the live pill); saying the phrase starts that mode with Muse.
5. Ending a session: Muse sends `alma_learn=done`, the menu row
   count goes up, Alma bounces; `alma.status` learn fields agree.
6. Panel guards: face taps do not pet/feed/sleep while it is open;
   long-press does not open the spinner over it; Pomodoro/Spinner
   rows do not open over it; it does not open while she sleeps.
7. Settings upgrade log shows v6 -> v7 once, with Pomodoro
   lengths, location and everything else intact.
