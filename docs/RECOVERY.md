# Recovery

## What we have
- Full 16 MB flash dump of the Waveshare ESP32-S3-Touch-AMOLED-1.8 taken before any custom flashing
  (2026-12-07): `recovery/waveshare-s3-amoled-1.8_factory_16MB.bin` (copy of `~/esp/backup/factory_16MB.bin`).
- SHA-256: `57aab8e14e6a7d0fa4db8edced7ee3b0f85e2655eddac856a10a476a5b87ce54` (re-verified 2026-12-08).
- Note: the dump was taken from the unit as received, then it ran our own Arduino firmware; the dump itself is
  the original image. It is git-ignored (personal, large). Keep it backed up outside this Mac too.
- `esptool` lives in `~/esp/venv` (`~/esp/venv/bin/esptool`).

## Restore the factory firmware
```
~/esp/venv/bin/esptool --port /dev/cu.usbmodemXXXX write-flash 0 recovery/waveshare-s3-amoled-1.8_factory_16MB.bin
```
Check the checksum first: `shasum -a 256 recovery/*.bin`.

## Board does not appear on USB (or is stuck)
The chip's ROM bootloader is always available (Secure Boot is never enabled by the SDK):
1. Unplug the USB cable.
2. Hold the **BOOT** button, plug the cable in while holding, release after 2 seconds.
3. `ls /dev/cu.usbmodem*` should list a port; then flash as above (or reflash Muse firmware).
Use a USB cable that carries data (not charge-only) and try another port if nothing shows up.

## Other recovery paths
- Reflash the unmodified Muse build with the same commands used to install it.
- `idf.py -p PORT erase-flash` resets pairing/Wi-Fi settings completely (then reflash).
- Our earlier local-only prototype (Arduino, `~/esp/robot_eyes`) can also be flashed again with
  `arduino-cli` (see that folder), but it needs its own Wi-Fi settings file.
