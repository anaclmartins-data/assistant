# Alma remote diagnostics + remote console

No Mac Mini needed for day-to-day debugging any more. This is the piece of
Phase 4 that was still missing: until now the only way to find out why Alma
was misbehaving was the USB serial console on the Mac Mini.

## The bug that motivated it

On 0.2.5 Alma stayed in her normal outfit in 9 °C overcast London weather
(cold outfit expected). The device was fine — online, on 0.2.5, Wi-Fi up —
and the weather mapping code was correct. The fetch itself was failing
silently on the device, and the reason lived only in the USB console. From
Muse's side there was no way to see it: the cloud tunnel only exposes the
advertised gadget commands, and none of them was a diagnostics command.

## How it works (supported SDK route, not a hack)

The Muse Gadget SDK documents product-control commands in
`esp32/docs/product-integration.md`: an enclosing project names a component
and a header + implementation file, and the SDK then

- adds the component's commands to `link.register`'s `commands_v2` (so they
  show up in `device.describe`, and Muse can invoke them), and
- dispatches them in `main/noise_control.cpp` before its own commands, over
  the same authenticated Muse session that `device.health` answers on.

Alma's extension is `firmware/control/alma_control/`:

- `CMakeLists.txt` — command-only component (`INCLUDE_DIRS "integration"`).
- `integration/alma_control_extension.h` — declares the register function
  and defines `PRODUCT_CONTROL_REGISTER_COMMANDS`.
- `integration/alma_control_extension.inc` — the register + invoke
  functions, compiled once as part of the SDK's shared control session.

`scripts/build-alma.sh` copies the component into the SDK tree (like it
already does for `firmware/src/alma_*.[ch]`) and selects it with
`-DPRODUCT_CONTROL_COMPONENT=alma_control` and the matching
`-DPRODUCT_CONTROL_EXTENSION_HEADER` / `_IMPL`. Without those flags the
build is unchanged and the commands are simply not advertised.

## The two commands

### `alma.status` (no parameters)

Full diagnostics in one call. Payload fields:

| field | meaning |
|---|---|
| `version`, `uptime_s` | firmware version, seconds since boot |
| `wifi_ssid`, `wifi_rssi` | connected network and signal (dBm; 0 = unknown) |
| `heap_free`, `heap_largest` | internal heap, bytes — a small `heap_largest` is the classic silent-failure cause |
| `hunger`, `happy`, `energy`, `health` | the four needs, 0–100 |
| `mood`, `sleeping`, `stage`, `age_min` | mood name, asleep?, growth stage and powered-on minutes |
| `outfit`, `outfit_n` | current outfit name and number |
| `weather_last`, `weather_age_s` | last weather fetch result and seconds since that attempt (`-1` = never) |
| `update_state`, `update_msg` | wireless-update state (0 idle … 5 failed) and message |
| `text` | the same facts as one readable multi-line block |

### `alma.console` (required parameter `line`, string)

Run one allow-listed console line remotely — the same lines the USB serial
console takes — and get the fresh status back afterwards. The allow-list
(`firmware/src/alma_diag.[ch]`, pure C, host-tested) is exactly:

- `alma_pet?`, `alma_pet=feed`, `alma_pet=pet`, `alma_pet=sleep`,
  `alma_pet=wake`, `alma_pet=outfit:0` … `alma_pet=outfit:6`
- `alma_weather?`, `alma_weather=refresh`
- `alma_update?`, `alma_update=check`, `alma_update=install`

Anything else is refused (`not_allowed`) — including `alma_pet=set:...`,
`alma_pet=ff:...`, `alma_update=url:...`, and anything shell-like. There is
no shell and no arbitrary code path. Accepted lines are rate-limited to one
per 2 seconds. The handlers themselves are the existing
`alma_*_console()` functions, so a line does exactly the same thing whether
it came over USB or over the tunnel.

## Worked example: the cold-outfit bug

Muse calls `alma.status` and gets back, in the `text` field:

```
version 0.2.5
uptime 2340s
wifi Hyperoptic Fibre D903 2.4 rssi -55
heap free 41839 largest 12000
needs hunger 80 happy 90 energy 70 health 100
mood normal sleeping no stage Baby age 500min
outfit none (0)
weather fetch failed, HTTP 0 (age 120s)
update state 2 up to date
```

That says: she is on the right firmware, Wi-Fi is fine, but the weather
fetch failed two minutes ago — so the outfit never changed. Muse can then
call `alma.console` with `{"line": "alma_weather=refresh"}` and call
`alma.status` again to see whether it worked, or set the outfit by hand
with `{"line": "alma_pet=outfit:3"}` (cold) while the fetch is fixed.

Two fetch paths that used to fail silently now record themselves in
`weather_last` as well: a fetch skipped for low heap
(`"fetch skipped: low heap"`) and a fetch task that could not be created
(`"fetch skipped: task create failed"`).

## On-screen fallback

The face also shows a small diagnostics line above the info line, refreshed
every 5 seconds:

```
cold | 9.1C code 3 wind 7 -> outfit 3
```

Outfit name, then the last weather fetch result. Ana can read it on the
device itself, with no console and no phone in hand.

## Testing

- Host test `tests/alma_diag_test.c`: allow-list (every valid line, plus
  refusals for out-of-range outfits, trailing junk, `set:`/`ff:`/URLs/shell
  input), outfit names, status formatting including the failed-fetch case
  above. 39 checks, 0 failures:
  `gcc -Wall -Wextra -Werror -DALMA_WEATHER_HOST_TEST -I firmware/src firmware/src/alma_diag.c firmware/src/alma_weather.c tests/alma_diag_test.c`
- SDK product-hooks harness (`check_hooks.py`, kept in the agent's working
  files, not committed — it needs the SDK tree): the SDK's own harness
  pattern, with Alma's real header/.inc. Proves `alma.status` and
  `alma.console` each register exactly once in `commands_v2`, `alma.status`
  returns the full payload, `alma.console` runs allow-listed lines and
  refuses others, unknown commands stay unsupported, and `device.health`
  still answers.
- The real proof is the GitHub Actions firmware build for the commit that
  carries this (it compiles `noise_control.cpp` with the extension), then an
  OTA release and `alma.status` on the real device.

## What still needs the Mac Mini

Only USB recovery for a device that will not boot at all (bootloader or
partition damage). Build, release, OTA install and debugging are all
phone/cloud now. The USB serial console still works exactly as before for
anything typed there directly.
