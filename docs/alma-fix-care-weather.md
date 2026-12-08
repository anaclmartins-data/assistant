# Fix notes: care buttons + weather outfits (8 Dec 2026)

## 1. Why the Feed / Sleep buttons could not be touched

`alma_ui_build(face)` was called in `build_screen()` in
`firmware/patches/0001-alma-update.patch` **before** `build_answer(face)`.
LVGL draws later-created objects on top, so the answer/bubble layer was
created over the care row and swallowed the taps. The buttons themselves
were also small (66x38) for a 368x448 touch screen.

Fix, in `firmware/src/alma_ui.c` and the patch:
- The patch now calls `alma_ui_build(face)` **after** `build_answer(face)`.
- Buttons are 96x52, and are moved to the foreground in `mini_button()`
  and again at the end of `alma_ui_build()`, so they stay on top even if
  the build order changes again.
- The care logic (`alma_pet_feed()`, `alma_pet_set_sleeping()`) was
  already correct; only the touch layer was broken.

## 2. Tap gestures on Alma herself (no buttons needed)

`alma_ui_tap()` in `firmware/src/alma_ui.c`, called from the existing
`on_canvas_clicked` handler in the patch. A burst is taps under 600 ms
apart; a longer gap starts a new burst. The first tap pets immediately,
so a single tap never feels dead.

- 1 tap  -> pet Alma (+happiness)
- 2 taps -> pet + feed Alma (hunger +35)
- 3 taps -> pet + feed + sleep/wake toggle

Long-press was not used: the canvas handler only receives CLICKED
events, so there is no press-duration signal there. Triple-tap is the
sleep fallback instead. Petting is harmless, so the extra pet on a
double/triple tap costs nothing (and `alma_pet_pet()` throttles counted
pets to one per 3 s anyway).

## 3. Weather -> outfit

New `firmware/src/alma_weather.c/.h`. Free Open-Meteo API, no key, no
account, no paid service:

`https://api.open-meteo.com/v1/forecast?latitude=51.5&longitude=-0.12&current=temperature_2m,weather_code,wind_speed_10m&timezone=Europe%2FLondon`

- First fetch ~60 s after boot, then every 30 minutes, in its own task.
- Tiny hand parser (no new JSON library) reads `temperature_2m`,
  `weather_code`, `wind_speed_10m` from the `current` object.
- Mapping, first match wins: snow codes 71/73/75/77/85/86 -> snow;
  rain codes 51/53/55/61/63/65/80/81/82/95 -> rain; temp <= 10 C -> cold;
  temp >= 25 C and code 0/1 -> sun; wind >= 30 km/h -> wind; quiet
  hours 22:00-07:00 -> night; otherwise none.
- `alma_pet_set_outfit()` is called only when the outfit actually
  changes. Sleeping already forces the night outfit in `alma_pet.c`, so
  the weather task does not change the outfit while she sleeps.
- On any fetch/parse failure the previous outfit is kept, the failure is
  logged, and the next fetch is in 30 minutes. Nothing here runs on the
  voice path or blocks a conversation.
- London right now (~9.4 C, overcast, code 3) maps to **cold**.
- `alma_weather.c` is picked up by `build-alma.sh` automatically
  (it copies `firmware/src/alma_*.[ch]`); the patch only adds it to the
  SDK CMakeLists. No change to the OTA updater, release workflow or
  secrets.

Host test: `gcc -Wall -Wextra -I firmware/src tests/alma_weather_test.c`
from the repo root — 18 checks, 0 failures (rain, snow, cold incl. the
9.4 C London case, sun, wind, night, none, parser success/failure).

## 4. How to test on the device (after OTA to this build)

- Tap the **Feed** button (bottom left) — hunger bar should rise, Alma
  should look happy. Tap **Sleep** (bottom right) — she should put her
  nightcap on; tap again (now "Wake") to wake her.
- Tap Alma once (pet), twice quickly (feed), three times quickly
  (sleep/wake). Each should work even if a button does not.
- Weather: after ~1 minute from boot she should be wearing her cold
  outfit (red coat + scarf) in London right now. Console (USB):
  `>alma_weather?` shows the last fetch; `>alma_weather=refresh`
  forces one. `>alma_pet?` shows the current outfit number
  (0 none, 1 rain, 2 sun, 3 cold, 4 snow, 5 wind, 6 night).
  `>alma_pet=outfit:N` still forces an outfit by hand, as before.
- If the weather fetch fails (no Wi-Fi), she simply keeps her current
  outfit — check `>alma_weather?` for the last-fetch message.

## 5. What still needs doing (not in this fix)

- ESP-IDF build + flash + device test of the new code (the device picks
  it up over Wi-Fi via OTA once it is pushed to main; no Mac Mini needed
  for the push itself).
- Games (fidget spinner etc.) — still not built.
- Confirm on the device that the buttons are now actually tappable and
  that the cold outfit appears; if a button still does not respond, the
  tap gestures are the working route and the button layer needs a
  second look on the real screen.
