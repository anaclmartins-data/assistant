# Alma's avatar

`muse_pixel.c` is Alma, drawn by Ana's Muse through the SDK avatar tool (2026-12-08) from `alma_brief.md`.
The build script copies it into the SDK tree before building (the SDK normally keeps it git-ignored).
One manual fix to Muse's file: `bob` initialised to 0 (marked `ALMA-FIX`), the tool's compiler check caught it.

Regenerate or edit (needs the board on USB, online and paired; `--no-flash` always, so the SDK's dev-key build never reaches the board):

    # new drawing: rebuild the request (see git history of this README for the script), send with tools/muse/chat.py --file,
    # then:  python3 tools/muse/avatar.py --reply FILE --board s3-18 --no-flash
    # small change to the avatar we have:
    #   copy muse_pixel.c to vendor/.../esp32/components/muse/avatar/ and run  avatar.py --edit "..." --no-flash

After any change copy the resulting `components/muse/avatar/muse_pixel.c` back here, commit, and release with the
"firmware" GitHub workflow. Preview GIFs are in `~/.alma/avatar-gifs/` on the Mac; `alma_contact_sheet.png` is a snapshot.

## Outfits redesigned (2026-12-12)
Outfits are now hand-edited after Muse's original drawing (so a future `avatar.py --edit` regeneration would overwrite them:
re-apply from git history). They are fitted to the real silhouette (`s_mask`) and nothing sits above the bow, so hops, stretches,
tumble and plug-in can no longer push an outfit off the 64x64 grid. Hats/clothes are drawn before the bow (`draw_alma_clothes`),
so the bow always stays on top. Rain: sou'wester + slicker + falling rain. Sun: straw hat + sunglasses. Cold: yellow beanie +
striped red scarf. Snow: navy beanie + white scarf + snowfall. Wind: gust streaks + leaf. Night: purple nightcap with pom-pom
(tinted by the mode accent) + z's (never drawn above the screen).
Check without hardware: compile the file with the SDK's `tools/muse/preview.c`-style harness and count out-of-grid `px()` writes
per outfit/mode/tumble/plug (0 required).

## Sky overlays (2026-12-12)
`alma_set_shades(on)`: sunglasses over any outfit (not night) when the weather is clear by day; `alma_set_clouds(0|1|2)`: drifting pixel clouds behind her
(partly cloudy = 2 clouds, overcast/fog = 4). Both are runtime-only, set by the weather fetch through `alma_pet_set_shades/clouds`; a manual outfit pick clears the shades.
