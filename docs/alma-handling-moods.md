# Handling, moods, sky and celebrations (2026-12-12, unreleased)

Host-tested pure logic: `tests/alma_handle_test.c` (272 checks). Everything below still needs an on-device check.

| Feature | Trigger | What she does | Notes |
|---|---|---|---|
| Hard shake | >= 4 violent accel jumps (>= 900 mg poll-to-poll) in 1 s; 20 s cooldown; ignored 3 s after a tumble | dizzy X eyes + circling stars, wobble, then grumpy half-lidded face, "Hmph! Easy, easy!" for 3 s | No effect on her needs (never a penalty). Thresholds are first guesses, NOT measured on the board: tune `ALMA_SHAKE_*` in `alma_handle.h`. Console: `>alma_handle=shake` |
| Pickup greeting | Vector moves >= 300 mg from a resting vector held 2 s, after >= 20 min un-handled (`alma_pet_alone_secs`) | hop, happy face, hearts, "Hi! You're back!" | Skipped while the screen is dark (the wake ritual greets). Console: `>alma_handle=hello` |
| Lonely mood | 3 h awake, outside quiet hours, with no touch / voice / pickup / shake | gazes off to the side, wistful brows, slow "..." thought, bow droops a little | Runtime only: never saved, never starts after a reboot, clock does not run asleep or in quiet hours. No needs penalty, no streaks, no guilt. Any handling clears it at once with "Oh, hi! I missed you." and a cheer |
| Time-of-day sky | phone-synced clock (`muse_clock_local`) | sun crosses the top 06:00-19:00 (pink and sinking near the horizon), crescent moon + twinkling stars 19:00-06:00 | No clock yet = no sky (no time assumed). Decoration only; drawn behind everything on black (the SDK repaints the avatar background to the UI theme, so tinting it would show a box) |
| Pomodoro ends | focus complete / break over | focus: big cheer + "Focus done! Well done!"; break over: small cheer + "Break's over. You've got this!" | Rewards unchanged (+3 happiness / -1 energy per completed focus) |
| Weather overlays | each weather fetch | sunglasses on clear days (any outfit), clouds when cloudy, wind gusts + lean + bow ribbon at >= 20 km/h (any outfit) | cold is < 15 C; wind is an overlay, no longer an outfit by itself (still pickable by hand) |

Avatar entry points (`firmware/avatar/muse_pixel.c`): `alma_avatar_shake()`, `alma_avatar_cheer(kind)`, `alma_set_sky_time(minute)`,
`alma_set_shades/clouds/wind()`, mood 6 = lonely in `alma_set_look`.
