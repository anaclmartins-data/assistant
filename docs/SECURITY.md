# Security and privacy review (2026-12-12)

Scope: the whole repo (public on GitHub), the firmware's network-facing code (settings portal, remote console,
OTA, weather/location lookups), CI, scripts. Threat model: other devices on the home Wi-Fi, malicious web pages
opened in a browser on that Wi-Fi, a compromised or hostile third-party API, strangers reading the public repo,
and the Muse cloud (which sees `alma.status`).

## Fixed
| # | Finding | Fix |
|---|---|---|
| 1 | Portal CSRF: with no PIN set, any web page visited from the LAN could POST `/settings`, `/ritual`, `/intentions` to Alma | Every POST must be same-origin (`Origin` / `Sec-Fetch-Site`) |
| 2 | PIN was placed in URLs (`?pin=`), redirects, hidden form fields and the page itself (browser history, referrers, logs) | `POST /login` exchanges the PIN for a random 128-bit session cookie (HttpOnly, SameSite=Strict, RAM only, 8 h, max 4). No PIN anywhere in a URL or page. A PIN change ends all sessions |
| 3 | No brute-force limit on the 4-digit PIN; `strcmp` timing | 5 wrong PINs lock `/login` for 60 s; constant-time compare; the old `?pin=` / `auth_pin` paths are gone (login is the only guess path) |
| 4 | DNS rebinding / clickjacking / caching | `Host` must be Alma's own IP; CSP `default-src 'none'` (no scripts, no framing), `X-Frame-Options: DENY`, `no-store`, `nosniff` |
| 5 | Place name from the IP-lookup API was placed raw in the portal page (stored XSS if that server were hostile) | Sanitised on parse (letters, digits, space `-.,'` and UTF-8 only) and HTML-escaped on render; host-tested with a hostile reply |
| 6 | `alma.status` (read through Muse's cloud) included the Wi-Fi network name and the exact detected coordinates | Status now says `wifi connected`, and the town only (`alma_diag_redact_location`); `wifi_ssid`, `loc_lat`, `loc_lon` removed from the JSON; host-tested |
| 7 | CI: `${{ inputs.version }}` interpolated into shell text (script injection pattern); write permission on every job; actions on floating tags | Inputs/outputs pass through `env:`; workflow default `contents: read`, only the release job has `write`; `checkout`/`cache`/`upload-artifact` pinned to commit SHAs |
| 8 | Personal data in the public repo: delivery postcode and Wi-Fi network name in `CLAUDE.md`, docs, prompts, tests | Removed from the current tree; `.gitignore` now also covers keys/certs/`.alma/`/env files |

## Checked and fine
- No tokens, private keys or credentials in the tree or in the git history (`mgst_*`, PEM blocks, `ghp_`, `github_pat_`, AWS-style keys).
- All outbound HTTPS (OTA manifest/image, weather, location) uses the ESP certificate bundle; nothing disables verification.
- OTA: manifest gate (board, size, HTTPS repo URL, strictly newer) then the SDK's RSA signature check against the running image's key; the SDK's public dev key is rejected; CI refuses an image signed with another key.
- Remote console: exact-match allow-list, one line per 2 s, no handling/portal/IMU commands; `alma_learn=ask:` labels are validated in full; USB console re-validates.
- Logs: nothing logs the PIN, token, Wi-Fi password or signing key; `scripts/console.sh` masks `mgst_` tokens.

## Still open (needs a decision or is inherent)
1. **Git history still contains the postcode and Wi-Fi name** (public repo, already pushed). Removing them means rewriting history and force-pushing `main` (`git filter-repo`), which also changes every commit hash. Not done: destructive and outward-facing. Rotate nothing (they are not credentials), but treat them as published.
2. **The portal is plain HTTP.** On the LAN the PIN and session cookie can be sniffed by someone already on the Wi-Fi. The PIN is a convenience lock, not strong authentication. It is also stored in plain NVS (flash encryption is not enabled), so physical access to the board reveals it.
3. **Default is no PIN.** CSRF and rebinding are blocked either way, but anyone on the Wi-Fi can use the portal until a PIN is set. Set one in the portal.
4. **Third parties by design:** the IP lookup (`ipwho.is`) sees the Wi-Fi's public IP; Open-Meteo sees the coordinates used; Muse's cloud sees conversations and `alma.status`. Manual location mode stops the automatic lookup.
5. **Signing key**: `~/.alma/signing_key.pem` and the `ALMA_SIGNING_KEY` secret are the only copies that matter. Back the file up off this Mac. Recommended on GitHub (cannot be done from here): enable secret scanning + push protection, and branch protection on `main`.
6. **Test fixtures** use a real Lagos IP-lookup reply shape (city-level). Harmless, but replace with a made-up town if the location should stay private.

## On-device verification of the portal changes (not possible on the host)
With the board's IP from `scripts/console.sh '>alma_portal?'`:
- `curl -i http://IP/` -> 200 (no PIN) with CSP headers; `curl -i -H 'Host: evil.example' http://IP/` -> 403.
- `curl -i -X POST -H 'Origin: http://evil.example' -d 'action=wake' http://IP/ritual` -> 403 (CSRF blocked).
- With a PIN set: `curl http://IP/` shows the login form; five wrong `POST /login` -> 429 for 60 s; the right PIN sets an `alma_s` cookie and `/` then loads; no `pin=` appears in any URL or page.
