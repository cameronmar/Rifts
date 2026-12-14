# Releasable demo: the list

Started 29 Nov 2026 (Cameron: "lets start working the list to a releasable demo"). The demo is the prologue and Act 1,
from character creation to the Pens. Tick an item only after it has been checked on a phone, unless it says PC.

## 1. Needs Cameron

- [ ] **App ID.** `com.example.rifts` can't go on Google Play. A new ID is a different app: saves from the current one
      don't carry over. Choose it before anyone outside tests.
- [ ] **Signing key.** There isn't one. It should be created and kept by Cameron, with a backup, and never go in the repo.
- [ ] **Story pass.** 59 lines of `StoryData.h` are marked DRAFT, including tonight's opening and its two changed
      lines in the cage. Decide whether the Story Bible should say magic first wakes on Earth.
- [ ] **Where it's released:** Play internal testing, closed testing, or a direct download. That sets how urgent the
      size work is, and what the store page and privacy policy need.
- [ ] **Balance feel:** the quick spell, the new sword and how fast the ultimate charges.

## 2. Built, waiting for the phone

- [ ] The 51 rebuilt animations (CINEMATIC.md section M)
- [ ] The dungeon fix: play both dungeons all the way through
- [ ] The wheel fix: moving and turning the camera with two thumbs (the last test couldn't tell)
- [ ] The opening: played through in a test run on 29 Nov, with its bugs fixed. Still to do: a real new game, and
      the later unlocks (TUTORIAL.md)
- [ ] The ultimates: the four elements played on 29 Nov. Still to do: weapons, balance, frame rate (ULTIMATES.md)
- [ ] Loot: see LOOT.md for what's been tried
- [ ] The Settings screen: opened on 29 Nov from the title screen. Still to do: change each setting, scroll to
      Sound, and open it from the pause menu
- [ ] The app icon on the home screen
- [ ] **CONTINUE on a prologue save straight after launch:** the farm should be there (its fix is in TUTORIAL.md)
- [ ] A new game played from character creation to the end dialog, with nothing skipped, on both bodies
- [ ] Loading each kind of save, including one made before tonight

## 3. Still to build

- [ ] **Download size.** The assets are about 318 MB. Check Play's current limits, then move the big ones into an
      install-time asset pack, and drop unused files (`android_robot.png` isn't mentioned in the code).
- [ ] **Release build.** Never tried as far as these docs show. It includes every CPU type, so limit it to the ones
      that matter. Check that TEST MODES, the debug menu and debug broadcasts are gone from it.
- [ ] **Android version.** The minimum is Android 13 (`minSdk 33`). Find out why, and whether it can be lower.
- [ ] **"(soon)" building effects.** Storehouse (stash), War Room and Training Yard show an effect that doesn't exist
      yet. Build them or hide them in the demo. (The Collar Wall is now the Hall's Collar Room, built 1 Dec: SETTLEMENT.md.)
- [ ] **Crash reports.** There's no way to see a tester's crash. Play's own reports may be enough. Anything that
      collects data needs a privacy policy.
- [ ] **Load time.** Measure it from a cold start to the title screen and into the game.
- [ ] **Slower phones.** Try a mid-range phone, and pick the first-run quality to suit the device.
- [ ] **Licences.** Check every third-party model, texture, sound and font allows release, and is in the credits.
- [ ] **Accessibility.** Text size, contrast, button sizes and screen-reader names. Not checked as a whole.
- [ ] **Skip the lessons** for players who already know the game.
- [ ] **Flat menus and HUD (pass done 3 Dec, not yet seen on the phone).** New steel-and-gold art from 5 Meshy
      sheets (`tools/ui/kit_sheets.py`, sources in `tools/ui/src/`), wired in:
      - HUD: the stick's knob, the compass (dial and needle), every map mark and your arrow, empty spell slots
        (no more S1-S4 or initials), the TOWN VIEW button, and a textured toast in place of the system one.
      - Pop-ups (save slots, fighting styles, the fate choice): gold and steel buttons, rows in textured boxes, a
        gem in place of the radio circles. Camp talk: the steel padlock, Iron and Mercy buttons without a flat tint.
      - Creator name box and dice button; the skill web and the title tree (gold wire, sockets, no letters);
        shop rows; the inventory doll's empty slots, rank bars and figure; journal marks; the reward banner's
        medallion, ribbon and star; dungeon stars, crowns and padlocks; rank-up pips; the forge's strips and
        blow marks; research bars; the Collar Room wall; the territory map; the steppers on most screens.
      - The last five flat bits (13 Dec, compiled, not yet seen on the phone): the forge's after-blow marks are
        steel and gold pins with the blow's colour inlaid; Luck's overflow is a lit pocket behind a gold divider;
        the build bar's ember glows with a spark; the rift level steps with the kit's gold − and +; the skill web's
        slot numbers are struck into their studs, and the ultimate buttons read U1 and U2 on steel (they showed
        "5" and "6").
      - Phone pass, 14 Dec (test modes, saves unchanged): rift steppers work; the rift panel's salvage row was crushed
        to a sliver (now its own line, best score folded into it); forge Luck pocket and slot studs look right; the
        forge's heart pin was too dark (now inlaid white-hot, not re-seen); the HQ panel's text scrolled with no sign
        (fade + gold scroll bar); the skill web's heading sat under the header bar; its Magic/Utility/Weapons labels
        were in the system font; empty ultimate buttons said "ULT" until the first slot update; "gold" split from its
        number in the forge header. Not seen yet: the build bar's ember, U1/U2 on the web.
      - Open question: the toast at the top covers a menu's panel heading (HQ, dungeons) while it shows.

## 4. Done on the PC (29 Nov 2026)

- [x] XP and point test multipliers are 1.
- [x] TEST MODES and the debug receiver only appear in debug builds (read in the code, not checked in a release build).
- [x] The default Android icon is replaced by the lion (`tools/ui/make_app_icon.py`). The 512 px picture for the store
      is `tools/ui/src/app_icon_512.png`.
- [x] Settings is one screen in the game's style.
- [x] Dodge, roll, target, journal and auto-run have painted icons instead of letters.
