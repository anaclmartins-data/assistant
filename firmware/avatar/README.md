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
