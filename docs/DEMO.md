# Act 1 demo: The Collar

**Updated:** 5 Nov 2026 (branch `act1-demo`). A new game plays the prologue and Act 1 in order, from the
silo line to the Pens, then shows a "demo complete" screen. Story text is in `app/src/main/cpp/StoryData.h`;
lines marked DRAFT still need approval.

## The stages

| # | Stage | Where | What you do |
| --- | --- | --- | --- |
| 1 | Harvest Week | The Canterbury silo line, midnight | Rewi sends you down the row to Mary at the Vigil depot, then back. No magic: you've never cast |
| 2 | Six Rounds | The silo row | Follow the beacon to the silos; kobolds and tusked raiders come down from the rift. Hermes appears |
| 3 | Silo Seven | Silo seven's door | Clear the kobolds and the Red-Crest Lieutenant |
| 4 | Nobody Gets Left | The depot | Rounds from the depot; the rift pulls everyone through |
| 5 | The Collar | The Horizon Camp, Eden, at dusk | You wake caged and collared; Hale is sold to the Deep. Casting: "the collar drinks it" |
| 6 | The Raid | The cage line, at night | The Regal Beasts break the east wall (Haska on your cage roof, Ardan, the bear, Mother Vell). Fight two Bouda guards bare-handed; go back for Ennis or run |
| 7 | The Deliberation | The den (a ravine, day) | The council's terms: stay, fight, and break the collar |
| 8 | The Arms Tribute | The steppe | From Haska: ambush six of the host's guards (kobolds and werewolves) |
| 9 | The Collar-Smith | The arms wagons, north-west | Clear the wagon hands, guards and the Collar-Master; the Ironblood smith comes back to the den |
| 10 | Break Your Collar | The den | The smith tells you how. Pick your element: its first spell wakes in slot 1 |
| 11 | The Pens (raid) | The Horizon Camp's pens, at night | With your magic: Bouda pen guards, then Skarn Grey-Hide and his pack |
| - | Thread (hidden) | The den | Mary's blue thread, the first step of her test |

The den is safe ground: no roaming packs there, and nothing attacks while story text is on screen.

## Testing from the middle (debug builds)

Fresh characters only. The title screen's CONTINUE loads the real save, so don't script taps there.

- Jump to a zone at start: `am start -n com.example.rifts/.MainActivity --ei debug_zone 1`, then PLAY and Begin.
- While playing, with `am broadcast -a com.example.rifts.DEBUG`:
  - `--es skip a1_pens` completes every quest before that one, with its flags, encounters and XP.
  - `--es goto x,z` teleports you.
  - `--ez dump true` logs `DEBUG:` lines with your position, quest states, flags, NPC spots and beacons.

Quest ids, in order: `p_harvest`, `p_six_rounds`, `p_silo_seven`, `p_left`, `a1_wake`, `a1_raid`,
`a1_deliberation`, `a1_tribute`, `a1_smith`, `a1_break`, `a1_pens`.

## Known gaps

- No sound.
- The Regal Beasts don't move: they're four-legged, and Meshy only rigs two-legged characters.
- The prologue's "inside silo seven" is fought outside its door.
- The DRAFT lines (the wagons, the smith, breaking the collar, the Pens) need your pass.
