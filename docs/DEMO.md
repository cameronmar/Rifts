# Act 1 demo: The Collar

**Updated:** 22 Nov 2026 (the wolves first; cutscenes, docs/CUTSCENES.md). A new game plays the prologue and Act 1 in order, from the
silo line to the Pens, then shows a "demo complete" screen. Story text is in `app/src/main/cpp/StoryData.h`;
lines marked DRAFT still need approval.

## The stages

| # | Stage | Where | What you do |
| --- | --- | --- | --- |
| 0 | The Boundary Fence | The Petersens' boundary fence | Rewi sends you to the ewes: three waves of wolves (Old Grey last). The first fight (22 Nov) |
| 1 | Harvest Week | The Canterbury silo line, midnight | Rewi sends you down the row to Mary at the Vigil depot, then back. No magic: you've never cast |
| 2 | Six Rounds | The silo row | Follow the beacon to the silos; kobolds and tusked raiders come down from the rift. Hermes appears |
| 3 | Silo Seven | Inside silo seven | Seven's door takes you in: clear the kobolds and the Red-Crest Lieutenant under the grain chute, then you're back out at the door |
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
Out of a fight, health comes back slowly anywhere (full in about a minute) and quickly in the den or at the
hub's fire.

## Saves

Three slots. PLAY asks which slot the new character goes in (a used slot asks before it's replaced); CONTINUE
loads the only save, or asks which one when there are more. The game autosaves into the character's own slot.
The save from before slots is slot 1.

## Side quests

Nineteen, in six kinds. Givers show a gold marker; a beacon leads to each spot or fight. Rewards are XP, gold and
materials for the forge (the den's smith: "Use the forge" needs 3 metal, a mana stone and 100 gold a weapon).

| Quest | Kind | Giver | Unlocks after | Rewards |
| --- | --- | --- | --- | --- |
| The Petersens' Dogs | Investigate | Pvt. Hale | Start | 40 XP, 10 gold, 1 iron |
| Spilled Rounds | Find items | Sgt. Rewi | Six Rounds | 60 XP, 15 gold, 1 common stone |
| Bar the Door | Protect | Sister Mary | Six Rounds | 80 XP, 15 gold, 1 iron |
| Steppe Sage | Find items | Tamsin | The Deliberation | 180 XP, 40 gold, 2 common stones |
| Tamsin's Walk | Escort | Mother Vell | Steppe Sage | 220 XP, 60 gold, 2 iron |
| The Salt Pan | Escort | Ennis Marlow | The Deliberation | 200 XP, 50 gold, 2 common stones |
| Hold the Mouth | Protect | Ardan | The Deliberation | 260 XP, 70 gold, 3 iron |
| The Salvage Cart | Protect | Haska | The Deliberation | 240 XP, 60 gold, 1 steel |
| Snare Lines | Eliminate | Ardan | The Deliberation | 200 XP, 50 gold, 3 iron |
| Old Scar | Eliminate | Haska | The Arms Tribute | 300 XP, 80 gold, 1 steel, 1 uncommon stone |
| Spotted Grin | Eliminate | Ardan | The Arms Tribute | 280 XP, 70 gold, 2 iron, 1 uncommon stone |
| The Burned Wagon | Investigate | Mother Vell | The Deliberation | 220 XP, 50 gold, 1 uncommon stone |
| The Note in the Iron | Investigate | Ennis Marlow | The Deliberation | 200 XP, 40 gold, 2 common stones |
| Hale's Trail | Investigate | Sister Mary | The Deliberation | 220 XP, 50 gold, 1 uncommon stone |
| Den Tokens | Find items | Mother Vell | The Deliberation | 240 XP, 60 gold, 1 uncommon stone |
| Iron for the Smith | Find items | The Collar-Smith | The Collar-Smith | 220 XP, 40 gold, 4 iron, 1 steel |
| Ore for the Forge | Gather | The Collar-Smith | Iron for the Smith | 150 XP, 30 gold, 1 common stone (and the pick) |
| Steel in the Downs | Gather | The Collar-Smith | Ore for the Forge | 260 XP, 60 gold, 1 uncommon stone |
| Thread (hidden) | Find items | Sister Mary | The Deliberation | 50 XP |

- **Escort:** the person walks after you at a walk and waits if you get more than 30 m ahead; die and they go back.
- **Protect:** the fight is held at its spot. Walk more than 30 m away and it's lost; try again from its beacon.
- **Gather:** mine that much ore anywhere; the beacon shows where it's found.

## Mining and the forge

The grind: mine ore, forge the weapons you want, learn their styles.

- **The pick.** The Collar-Smith hands it over with Ore for the Forge. Before that, MINE says you need one.
- **Veins.** Stand by one and tap **MINE** (above TALK). The character swings the pick until the vein is worked
  out (4 swings), then it's a stump for 3 minutes. Moving, a fight coming within 12 m, or another move stops it.
  - The den's ravine wall: 2 iron veins, safe to learn on.
  - The downs north-west, by the wagon road: 4 iron veins.
  - The downs south-west: 3 steel veins (Mining 3).
  - Past the host's north gate: 3 mana crystals (Mining 6). The packs roam there.
- **Mining** is a skill chain (Novice to Grand Master Miner, under Utility in the skill web). Each swing trains it;
  about 3 veins a level at first. A vein gives iron 2 (+1 every 4 levels), steel 1 (+1 every 6), mana crystal 1
  common or uncommon stone. Iron and steel veins sometimes give a mana stone too, more often with the skill.
- **New characters** carry only their kit's weapon and 3 iron. The forge makes every weapon a fighting style is built
  for, in rows: Blades, Hafted, Ranged and fist, Shields, Armour. Debug builds' `--es equip "Name"` still hands
  over any sample weapon.
- Models: `tools/props/pickaxe.py` and `tools/props/ore_veins.py` (Blender); the veins' places are
  `StoryData::veins`.
- Debug: the DEBUG dump's `mining` line shows the skill, iron, steel, stones and each vein (x,z:kind:swings left).

## The settlement (19 Nov 2026, `town-building` branch)

Full write-up: [SETTLEMENT.md](SETTLEMENT.md).

- After **Break Your Collar**, HQ then **SETTLEMENT** takes you to the downs above the den's head. Found the
  settlement there, then walk to each plot and build on it: Hall, Houses, Farm, Mine Works, Blacksmith,
  Trader's Hut, Storehouse, Healer's Tent, War Room, Training Yard, Collar Wall.
- Builds take real time (a minute at level 1, a day at level 5) and carry on while the game is closed.
- The Farm feeds the people; fed people boost the Farm and the mine; spare food sells at the Trader's Hut.
- The Mine Works digs coal and ore (iron, then orichalcum, titanium, adamantium, mithril); the Blacksmith's
  smelter turns ore and coal into bars. Mithril is the final forging metal and needs a master smith.
- The forge's UPGRADE screen is now **RANK UP**: a weapon climbs rank 1 to 10 in steel, then each rarer metal. Strike the steel yourself and how well you hit moves the chance; or rank up on auto.
- Every forge is now entered through the **smithy's shopfront**: the smelter on the left, the shop counter in the middle, the forge on the right. Tap the one you want. At the forge, FORGE BY HAND or AUTO FORGE.
- The settlement is safe ground: no enemy comes within 30 m of the Hall, and a pack that chases you in gives up.
- Bars, coal, ore and mana stones are now saved (they weren't).
- Not done: Bands, the founding NPC, the War Room, Training Yard and Collar Wall effects, the buildings' own models.

## Testing from the middle (debug builds)

**TEST MODES** on the title screen (bottom left) opens a menu of game modes to jump straight into: Town and forge, Found a town from nothing, and Forge and weapon rank-ups. Each makes a throwaway character with what the mode needs. Nothing a test run does is saved. See SETTLEMENT.md, Testing.

Fresh characters only. The title screen's CONTINUE loads the real save, so don't script taps there.

- Jump to a zone at start: `am start -n com.example.rifts/.MainActivity --ei debug_zone 1`, then PLAY and Begin.
- While playing, with `am broadcast -a com.example.rifts.DEBUG`:
  - `--es skip a1_pens` completes every quest before that one, with its flags, encounters and XP.
  - `--es goto x,z` teleports you.
  - `--ez dump true` logs `DEBUG:` lines with your position, quest states, flags, NPC spots and beacons, the
    character's power (attack, health, attributes, One-Handed levels) and the hidden standing in Mary's test.
  - `--ez spend true` spends every point as a fighter would (attributes over Attack, Constitution and
    Dexterity; skill points down One-Handed), for balance runs.
  - `--ez forgekit true` gives forge metals, stones and gold.
  - `--ei forgefate 1` makes every rank-up attempt a critical fail and every auto forging flawed (`0` puts it back).
  - `--ei dungeon D --ei stage N` (optional `--ei tier 1`, `--ez band true`) goes straight into a dungeon stage (0 Silo Seven, 1 the Arms Wagons).
  - `--ez boardday true` turns the daily board over to the next day (each time one more), to test the draw, the chest and the streak.
  - `--ei gfx N` turns graphics off by bit, to time them. The `PERF:` log line shows frame time.
    - 1: shadows
    - 2: fire light
    - 4: fog
    - 8: props' shadows
    - 16: characters' shadows
    - 32: static models' shadows
    - 0: everything back on
- The forge minigame logs `FORGE: spot x y` for each hot spot, so a script can strike it.
- Always launch test runs with `--ez no_save true`: nothing is written, so a test character can't replace a save.

Quest ids, in order: `p_harvest`, `p_six_rounds`, `p_silo_seven`, `p_left`, `a1_wake`, `a1_raid`,
`a1_deliberation`, `a1_tribute`, `a1_smith`, `a1_break`, `a1_pens`.

## Fighting styles: the greatsword

PAUSE then FIGHTING STYLE picks how the character fights with a greatsword. It's saved with the character, and
starts on the montante. Which order teaches which style is still open (docs/WEAPON_STYLES_GREATSWORD.md).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Montante | Forehand, backhand, rising-falling cut | The blade keeps circling (each pass costs stamina; push the stick to step in or back); let go to spin | Block |
| Zweihänder | Overhead, then a wheel cut (both knock back; the overhead can't be interrupted) | Half-sword: thrust, pommel, hook (disarms: half damage for 8 s). Hold again for the long grip | Block |
| Spadone | Pass-cut, feint, thrust (the thrust ends in porta di ferro) | Change guard | Parry and riposte at once |

- Out of a fight the sword goes on the back; it's drawn when one starts (over the arms, so you can keep moving).
- With the greatsword, a big hit (12% of your health or more) cuts a move short, except in an armour window.
- The creator draws it off the back the same way and holds it in the chosen style's guard.
- Debug: `--ei gstyle N` (0 montante, 1 zweihänder, 2 spadone).

## Fighting styles: sword and shield

With a one-handed sword, the shield in the left hand picks the style. Every new character carries all three shields.
Debug builds can put one on with `--es equip "Round Shield"`.

| Shield | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Buckler (I.33) | Cut, thrust under the buckler, shield strike (pins the enemy) | Shield up (50% of a blow from the front) | Bind and strike |
| Scutum (shield wall) | Stab, stab, boss punch (knocks back); the shield stays up through them | Brace (85%); push the stick to advance behind it | Boss punch |
| Round shield | Overhand cut, rim strike, hook and cut | Shield up (70%) | Three-hit combo |

Each blocked blow costs stamina. With the shield wall, an ally within 3 m adds 10% block and 15% damage.

## Fighting styles: bow

PAUSE then FIGHTING STYLE with a bow picks among three. Debug builds: `--ei bstyle N` (0 horse-archer, 1 longbow,
2 kyudo).

| Style | Tap ATK | Hold ATK |
| --- | --- | --- |
| Horse-archer | Quick shot (on the run while running, behind you while moving away) | Three fast arrows |
| Longbow | A volley onto the target and everyone near it | Draw; keep holding to charge (walk while aiming); let go to loose |
| Kyudo | The full eight-stage shot | Raise and draw; a full charge is a critical |

An enemy right on you (inside 1.3 m) gets a bow bash. The quiver holds 24 arrows and refills out of a fight.

## Fighting styles: spear

New characters carry an Ash Spear (equip it from the inventory). PAUSE then FIGHTING STYLE picks qiang, Fiore or
spear and shield. Debug builds: `--ei wkind 4 --ei wstyle N`.

| Style | Tap ATK | Hold ATK |
| --- | --- | --- |
| Qiang | Thrust, circle-and-thrust, low sweep (knocks back) | Spin, clearing the ground round you |
| Fiore | Overhead thrust, cover-and-thrust, butt strike | Change guard (high/low) |
| Spear and shield (with a shield on) | Stab over the shield, hook-and-stab | Shield up |

A tap at a target more than 5 m away throws the spear. ROL vaults.

## Fighting styles: longsword

New characters carry an Arming Longsword. Debug builds: `--ei wkind 3 --ei wstyle N` (0 Liechtenauer, 1 Fiore,
2 armoured half-sword).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Liechtenauer | Zornhau, Zwerchhau, Scheitelhau (each chained hit adds 10%) | The three-hit combo | Krumphau (disarms) |
| Fiore | Fendente, boar's-tooth thrust, pommel strike and throw | Posta di finestra | The cross and disarm |
| Armoured half-sword | Master cuts; on the half-sword: thrusts, the Mordhau | Change grip | (half-sword) a lever throw |

## Fighting styles: twin blades and daggers

Characters carry Twin Blades and a Fighting Knife. Debug builds: `--ei wkind 6 --ei wstyle N` (twin blades:
0 double weave, 1 long and short) and `--ei wkind 7 --ei wstyle N` (daggers: 0 reverse grip, 1 dagger locks,
2 thrown knives).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Double weave | Scissor, scissor, lunge | Keep the weave going; let go to spin | The spinning cut |
| Long and short | Thrust, close stab, trap (disarms) | Trap | Dagger parry, sword strike |
| Reverse grip | Four slashes, hook, downward stab | Backstab (double damage) | Hook |
| Dagger locks | Arm break, catch and disarm, throw | Throw | Catch and disarm |
| Thrown knives | Throw, throw, a fan of three (8 on the belt) | Draw three more | Catch and disarm |

## Fighting styles: fist weapons and staff

Characters carry a Caestus, Focus Gauntlets and an Oak Staff. Debug builds: `--ei wkind 8 --ei wstyle N` (fists:
0 caestus boxing, 1 pankration, 2 focus gauntlets), `--ei wkind 12 --ei wstyle N` (staff: 0 quarterstaff,
1 bojutsu, 2 caster's staff), and `--ez gauntlet true` for endless waves. For testing moves: `--ez tough true`
(enemies have 8x health and you take no damage) and `--ez awaken true` (fire magic, its first spell slotted).
Also `--ez savecheck true` (each save slot loaded read-only into a throwaway character, logging its weapons),
`--ef camzoom 0.3` (the camera drawn in for a close look; 1 is normal) and `--es stick "0,-1"` (the stick held
that way; `"0,0"` lets go).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Caestus boxing | Jab, cross, overhand | Ground slam (shockwave) | Cross |
| Pankration | Punch-punch-kick, clinch, hip throw | Knees | Ground pound |
| Focus gauntlets | Cast, cast, palm strike | Charge a cast | Ward |
| Quarterstaff | Overhead, back end, thrust | Block on the haft | Thrust |
| Bojutsu | Combo, sweep, vault | Keep spinning; let go to sweep | Sweep |
| Caster's staff | Cast, cast, push | Channel a charged cast | Strike the ground (area) |

Casting uses your first equipped spell, or raw force (6 mana) if you have none.

## Fighting styles: axes, maces and hammers

Characters carry a Dane Axe, a Bearded Axe, a Flanged Mace, a Pollaxe and a Great Hammer. The weapon picks the
style (the Bearded Axe: shield or thrown, from the pause menu). Debug builds: `--ei wkind 10 --ei wstyle 2` (thrown).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Dane axe | Diagonals, overhead, spin | Hook and pull | Haft jab |
| Bearded axe and shield | Chop, combo, hook-and-chop | Hook their shield aside | Hook-and-chop |
| Thrown axe | Throw, throw, throw on the run (3) | Throw on the run | Chop |
| Mace and shield | Strike, backhand, stun blow | Stun blow | Backhand |
| Pollaxe | Top thrust, hammer, hook | Block on the haft | Butt jab |
| Great hammer | Swing, slam (shockwave), spin | Slam | Swing |

Blunt weapons crush through armour (at least 70% lands) and stagger.

## Fighting styles: katana and chakram

Characters carry a Katana and a Chakram. Debug builds: `--ei wkind 5 --ei wstyle N` (0 iaijutsu, 1 kenjutsu) and
`--ei wkind 9 --ei wstyle N` (0 Nihang throws, 1 held ring).

| Style | Tap ATK | Hold ATK | Parry |
| --- | --- | --- | --- |
| Iaijutsu (sheathed) | Draw-cut | Wait, charging; let go to draw-cut | Draw-cut |
| Iaijutsu (drawn) | Finishing cut, then the flick and return | Flick and return to the scabbard | Return |
| Kenjutsu | Kesa-giri, kiri-age, thrust | Rise to jodan | The three cuts |
| Nihang throws | Throw, throw, both rings | Spin a ring up and charge it | Both rings |
| Held ring | Slashes, close throw | Catch a blade (parry) | Catch a blade |

A thrown ring strikes up to three enemies in turn and comes back.

## Graphics

- SETTINGS (on the title screen or in the pause menu) opens **Graphics**:
  - **Shadows** turns shadows on or off.
  - **Smooth 60 fps**, when off, holds a steady 30.
  - **Lower resolution** draws the world at three quarters (the HUD stays sharp). It's a small gain: Eden is
    held back by what's drawn more than by the pixel count. Debug: `--ef rscale 0.6`.
- Eden runs below 60 fps: the den at about 45, the open steppe by the camp about 34 (8 Nov). Shadows cost about
  5 ms; the posed figures now use low-detail underclothes.
- Rendered art comes from scripts in `tools/`. Rerun the script after changing a scene.
  - `forge/smithy.py`: the forge minigame's smithy.
  - `creator/hall.py`: the creator's hall.
  - `terrain/ground_detail.py`: the ground's texture.

## Known gaps

- The creator's close-up shows a tone patch where the shirt's collar meets the neck.

- The Regal Beasts don't move: they're four-legged, and Meshy only rigs two-legged characters.
- Mary's test: Act 1 holds its first step (the thread) and two of its nine hidden choices (going back for
  Ennis, "I don't know" to Ardan). Her lesson, where the second or third order is taught, is in Act 3 or 4;
  `MaryTest.h` scores it and the character keeps a set of learned orders for it.
- The DRAFT lines (the wagons, the smith, breaking the collar, the Pens, the mining quests) need your pass.
- Before the collar breaks the HUD's spell slots are empty (a tap says why); breaking it wakes only the chosen
  element's spell.
