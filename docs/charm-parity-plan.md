# Orfeu / Alma — revised plan to match Muse Charm

Date: 8 December 2026
Direction change: forget language tutoring for now. Orfeu is Ana's friend and personal assistant first — a Tamagotchi-like companion.
Companion name, chosen 8 Dec 2026: **Alma** — a girl, small translucent light-blue water drop, big black eyes with eyelashes, blush cheeks, tiny pink bow. Alma means soul in Portuguese. Project name Orfeu remains for the build; Alma is the companion.
Personality, chosen 8 Dec 2026: **playful and cheeky**. Warm, curious, short natural talk like a friend, cheers Ana on gently, no nagging or guilt-tripping. Example lines: morning "Rise and shine, I already did the hard part — I woke up."; hungry "Feed me, I'm fading… dramatically."; sleepy "Okay, I'm going to be a puddle now. Goodnight."; happy "See? Told you I'm the best company."

Source for Charm: Meta, "Meet Muse Charm, the First Device Made for Your Muse", 3 Dec 2026.
Charm is $299, US only, ages 18+, limited first run. No UK/EU price or date announced. That is the gap Orfeu fills.

## What Muse Charm does

From Meta's announcement and help pages:

- Same Muse as on phone/computer, with memory. It remembers what matters to you.
- Press the button (with fingerprint sensor), say or show what you want, Muse handles it. No phone, no app to open.
- Book appointments, fill grocery carts, track flight prices, keep up with tasks that need follow-up.
- Take meeting notes, send price-drop alerts, give reminders, manage scheduling, make purchases.
- Draft, review, summarise and search messages in connected apps. Follow a thread and tell you when a specific event happens.
- You choose its name, look and voice. The whole interface is personalised around your Muse.
- Outfits and animations change as you use it — the more you do together, the more its personality comes through.
- It reacts to how you handle it: it tumbles when you flip it over, offers a little surprise when you plug it in to charge.
- Play with it: a fidget spinner, pinball, or a puzzle.
- Hardware: 2-inch OLED screen, fingerprint sensor, 5G + Wi-Fi + Bluetooth (audio to AI Glasses / earpods), up to 24 hours battery, front 5MP and back 9MP cameras, built-in speaker, carry strap. USB-C charging.
- Cameras help Muse see what you're looking at. They only capture an image when you ask Muse to take a photo or tap the screen — e.g. help choose an outfit, or add an item to your buy-list.
- 12 months Verizon 5G included. Paid plan required after that.
- No phone or video calls.

## Orfeu vs Charm — what matches, what needs building, what can't match

### Already have — no new work, just use it
These come from Muse in the cloud, not from Orfeu's firmware. Orfeu is the same Muse Ana already talks to in the app.

- Friend + personal assistant, with memory
- Book appointments, manage calendar, reminders, follow-up tasks
- Grocery carts, flight-price tracking, purchases — via connected apps in the Muse app
- Meeting notes, price-drop alerts
- Draft / summarise / search messages in connected apps
- Quick questions, timers, notes, to-dos, weather, news
- Real-time spoken replies — once live-call mode is confirmed working in the current build

What Ana needs to do for these: connect the apps she wants in the Muse app on her iPhone (calendar, email, messaging, shopping). Orfeu itself does not need a rebuild for each one.

### Build in firmware — Phase 5, Tamagotchi friend
This is the work that makes Orfeu feel like Charm, not just a speaker for Muse.

1. **Custom Orfeu avatar, not Meta's Jolly**
   - Use the SDK avatar tool: `python3 tools/muse/avatar.py` from `esp32/`, USB flash from the Mac Mini.
   - Original character, own name, look and voice. Do not copy Jolly.
   - Design chosen 8 Dec 2026: a small translucent light-blue water drop, big round black eyes, gentle smile, two little feet, pixel-art Tamagotchi style — matching gotinha. Design sheet: `~/workspace/orfeu/media-generation-orfeu-design-sheet-0-1fb6e718-e211-4ea9-8a6d-01e73b0eb354.webp`
   - Faces for: idle, listening, thinking, speaking, happy, hungry, sleepy, sad, sick, excited.

2. **Needs and mood, like a Tamagotchi**
   - Four needs: Hunger, Happiness/Play, Energy/Sleep, Health.
   - Shown as small bars under the face; the face changes with mood.
   - Care actions on the device: pet (tap/stroke), feed (tap food / say "feed Orfeu"), play, clean (swipe), sleep.
   - Talking to it counts as care. No lessons, no quizzes.
   - State saved in flash, survives reboot. Time passes with the RTC. While it has no battery, pause needs when unplugged so it doesn't starve while off.
   - Gentle, no death. Sad/sleepy if neglected, recovers with care. Quiet hours at night, no beeping.

3. **Growth and personality that changes with use**
   - Baby → child → teen → adult over days/weeks, depending on care.
   - Outfits / small appearance changes as you use it together — Charm does this, and it is the clearest "personality comes through" feature to copy.
   - **Orfeu's look reflects the weather where Ana is:** rain → raincoat / umbrella, sun → sunglasses / sun hat, cold → scarf / coat, snow → warm hat, wind → windswept hair. Weather comes from Muse (location from Ana's phone / Muse app), not from a sensor on the board, and the outfit updates when the weather changes.
   - It remembers Ana, what she likes, what they've done together.

4. **Reactions to handling — copy Charm's playful bits**
   - Flip it over (IMU QMI8658) → it tumbles.
   - Plug in USB to charge (AXP2101 power detect) → a little surprise animation.
   - Shake gently → play reaction.
   - These are all possible on this board: IMU, touch, power detection are already there.

5. **Games on the device**
   - Fidget spinner (touch + spin), pinball, or a simple puzzle — touch screen + IMU.
   - Start with one: fidget spinner is simplest and most Charm-like.
   - Playing raises Happiness.

6. **Proactive friend, not just reactive assistant**
   - Morning greeting + brief: weather, what's on today.
   - "I'm hungry" / "I miss you" when a need has been low a while — on screen, and a Muse message to Ana's phone.
   - Evening wind-down: gets sleepy, dims, sums up the day.
   - Reminders and follow-ups from Muse, delivered on the device.

### Cannot match on this hardware — be honest about these
- **Cameras:** Orfeu has no camera. It cannot see what Ana sees, choose an outfit from a photo, or add an item to a buy-list from a photo. Workaround: use the iPhone camera through the Muse app for those moments.
- **5G / phone-free away from Wi-Fi:** Orfeu is Wi-Fi only. No 5G, no SIM. Away from Wi-Fi it needs the iPhone as a hotspot. It cannot work truly phone-free outdoors the way Charm does.
- **Fingerprint unlock:** No fingerprint sensor. Wake with BOOT / touch instead. No biometric lock — anyone holding it can talk to Muse.
- **24-hour battery:** Charm claims up to 24 hours. Orfeu's recommended internal cell is ~150 mAh and the case is tiny. A close-fit internal battery will give a few hours at most, not a day. To get close to Charm: aggressive sleep, screen-off when idle, and/or a larger external battery or power bank, plus a Phase 7 enclosure. Do not promise 24 hours from the internal cell.
- **IP54 / strap / polished enclosure:** Not yet. Phase 7.

## Revised build order

1. **Now — assistant, no firmware needed**
   - Confirm spoken replies work reliably.
   - Connect calendar, email, messaging and shopping in the Muse app.
   - Pick Orfeu's look, name and voice.

2. **Next — custom avatar (Mac Mini, USB flash)**
   - Run the SDK avatar tool. One command, a few minutes.
   - This is the fastest visible Charm-like win.

3. **Then — Tamagotchi MVP (firmware, Mac Mini flash until OTA exists)**
   - Four needs, saved state, mood faces, pet / feed / sleep.
   - Flip and charge reactions.

4. **Then — games + growth + outfits, including weather outfits**
   - Fidget spinner first, then one more game.
   - Growth stages and outfit changes with use.
   - Weather outfits: Orfeu dresses for Ana's current local weather — rain, sun, cold, snow, wind — updated from Muse when the weather changes.

5. **Then — proactive assistant**
   - Morning briefing, gentle need alerts, evening wind-down, reminders on device.

6. **Later — wireless updates, then battery/enclosure**
   - Phase 3 OTA first, so Tamagotchi updates stop needing the Mac Mini.
   - Phase 7: battery and a proper portable enclosure, with realistic battery-life testing.

## What to decide next
- Orfeu's look: a little drop, like gotinha, or something else?
- How needy: check in every few hours, or once or twice a day?
- Which assistant tasks matter most: calendar/reminders, messages, groceries, travel, notes?
- Accept the camera / 5G / fingerprint gaps, or want a workaround explored (e.g. iPhone camera for visual tasks)?
