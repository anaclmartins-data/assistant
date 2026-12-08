# Alma handling reactions — test notes (flip to tumble, surprise on plug-in)

## What was built (2026-12-08)

- `firmware/src/alma_handle.[ch]` — 10 Hz IMU + USB poll task, pure
  logic host-tested (`tests/alma_handle_test.c`: 23 checks, 0 failures).
- `firmware/avatar/muse_pixel.c` — `alma_avatar_tumble()` / `alma_avatar_plug()`,
  2.5 s animations each (tumble: rolling lean, hops, dizzy X eyes, happy
  landing; plug: star eyes, grin, hops, extra sparkles). Same drop, bow
  and point throughout.
- `firmware/patches/0001-alma-update.patch` — wires the SDK's tested
  QMI8658 driver (`boards/qmi8658_motion.c`) into the s3-18 board and
  unguards `muse_board_t.motion_enable/read` for this board only. The
  SDK's lift-wake / face-down-quiet machinery stays OFF.
- Console: `>alma_handle?`, `>alma_handle=tumble|plug|probe`.

## The no-battery caveat (read first)

Ana's board has **no battery fitted**: USB power is its only power, so
plugging in IS switching on. The plug-in surprise therefore plays once
~3 s after every boot. That is the intended behaviour until a battery is
fitted; it is not a bug. A genuine mid-session plug surprise (unplug the
USB while it is running — the board will die, there is no battery — then
plug back in) is really just another boot. The VBUS-transition path is
still implemented and tested in the host test, and will matter once a
battery exists.

## How to test on the device (after the OTA update)

1. **Boot surprise**: plug the USB in (or reboot). About 3 s after the
   face appears, Alma should do star eyes, a big grin and little hops
   with sparkles for ~2.5 s, then settle back to idle. It must happen
   exactly once per boot.
2. **Flip to tumble**: hold the board upright, then turn it upside-down
   (top edge down, screen facing you) and hold it there. After ~0.5 s
   she should tumble — rolling side to side, dizzy X eyes, then a happy
   landing — and her Happiness should bump up like a pet. Keep holding
   it upside-down: it must NOT retrigger. Right the board, wait a few
   seconds, flip again: it should tumble again.
3. **Shake must not tumble**: shake the board vigorously for a few
   seconds while upright. Nothing should happen (the |a| 0.75–1.25 g
   gate rejects it).
4. **Console (Mac Mini USB)**: `>alma_handle=probe` prints the raw
   accel in mg and the USB state. Hold the board upright: expect about
   `[0, 1000, 0]`. Flip it: expect about `[0, -1000, 0]`. If upright
   reads `[0, -1000, 0]` instead, the s3-18's IMU is mounted rotated
   vs the SDK's convention — flip the sign in `alma_handle_upside_down()`
   (that one function is the only place the axis convention lives) and
   rebuild. `>alma_handle=tumble` and `=plug` fire the animations
   on demand without moving the board.
5. **What must NOT break**: voice (talk still works during/after a
   tumble), the care buttons, the weather outfit, and the OTA check
   (Settings > About > "Check for update"). A new image still has its
   5-minute window to reach Muse's authenticated connection.

## If the flip does nothing

- Check `>alma_handle?` — `imu_ok=1` means the QMI8658 answered (WHO_AM_I 5).
  `imu_ok=0` means the IMU did not answer: the plug surprise still works,
  flip does not. Check the log for `alma.handle: IMU enable failed`.
- Check the axis sign with `=probe` (step 4 above) before anything else.
