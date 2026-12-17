# Dungeons, raids and the daily board

Status, 20 Nov 2026: dungeon stages (solo) and the daily and weekly board are built. Band dungeons run with a bigger warband but no bandmates yet. Raids are designed here and wait on companions. Real players in any of these wait on online play (BUILD_ORDER step 16).

The sizes follow the Multiplayer Design doc: squads (dungeons) of 4, raids of 8 (two squads under one banner), Band raids up to 20. Wherever players are missing, AI companions fill the seats, so every mode works at any player count (DIRECTION.md: "online without the players").

## The modes

| Mode | Party | What it is | Status |
| --- | --- | --- | --- |
| Dungeon stages, solo | You | Each act's dungeon as a ladder of 10 stages, then Hard | Built |
| Dungeon stages, band | 4 | The same ladder with a bigger warband and more gold | Built without bandmates; companions next |
| Raids (everyone) | 8 | Each act's raid: phases, roles, a weekly loot lockout | Designed, below |
| Band raids | Up to 20 | Band-scale bosses for a whole Band, weekly, ranked | Designed, below |
| Daily and weekly board | You | 3 tasks a day, 3 a week, a chest for each set | Built |

Quell the Horde is gone from the HQ table; Dungeon Stages took its place. Rank trials moved with it. The endless waves stay as a debug tool (`--ez gauntlet true`).

## Dungeon stages (built)

`DungeonStages.h`; the screen is `DungeonScreen.kt`, opened from the pause menu (DUNGEONS) or the HQ table.

- **Ten stages a dungeon.** A stage is 2 to 5 pulls (`2 + (stage-1)/3`); each pull is a group that comes on together. Most stages end with an elite; **stage 5 ends with the dungeon's captain**, and **stage 10 is the boss alone**, who calls adds at two-thirds and one-third health.
- **Clear a stage to open the next.** Clear all ten for **Hard**: the same ladder six levels up, paying 1.6 times as much.
- **Three stars a stage**: cleared; never dropped below half health; beat par (35 s a pull). Stars show on the ladder, 60 a dungeon across both tiers.
- **Pay**: gold `(40 + 30 × stage) × tier × stars`, XP as a share of the next level (4% at stage 1 to 16% at stage 10), a mana stone for the first clear of stages 5 and 10, and a common stone for every boss kill after. Kills pay their usual XP and loot on top.
- **The arena.** A stage takes you to the arena and the story steps aside; after it, the result card offers the next stage, the same again, or leaving. Falling loses only the stage: you come round where you went in. Nothing autosaves inside.
- **Rank trials** run in the hardest dungeon open to you: stages back to back from stage 1 (a breath and 40% health between), scoring as the horde did, until the order's score is reached or you fall. Past stage 10 the chain keeps going a level higher each stage.

| Dungeon | Where | Opens | Levels (Normal) | Foot soldiers | Stage 5 | Stage 10 |
| --- | --- | --- | --- | --- | --- | --- |
| Silo Seven | Prologue, Canterbury Silo Line | Level 1 | 1 to 5 | Kobold grain-thieves, lizardman raiders, tusked raiders; Red-Crest scale-guards | The Second Lieutenant | Red-Crest Lieutenant |
| The Arms Wagons | Act 1, the Horizon Steppe | Level 3 | 4 to 11 | Wagon hands, wagon guards, Bouda chain-guards; wagon guard veterans | Bouda Whip-Master | The Collar-Master |

The bosses and captains are the story's own (DEV_BRIEF.md, Races of Eden). The Second Lieutenant is Races of Eden's "second lieutenant marked alike"; the Whip-Master and the scale-guards are new names for review. Each act adds its dungeon here.

**Band (four strong).** The warband is twice the size plus one, the boss calls twice the adds, and the gold is half again. Until companions exist you hold all four places, which makes band stages a hard mode for now.

## The daily and weekly board (built)

`QuestBoard.h`; the screen is `BoardScreen.kt` (pause menu, DAILY & WEEKLY); the banner is `QuestRewards.kt`.

- **Three tasks a day and three a week**, drawn from 11 kinds: defeat enemies, defeat captains, clear waves or pulls, parry, dodge, land spells, raise wards, clear dungeon stages, defeat a dungeon captain or boss, forge pieces, work ore veins. **A kind joins the draw once you've done it at least once**, so the board never asks for spells before the collar's off or forging before the forge.
- **Days turn at local midnight, weeks on Monday.** The draw is seeded by the day, so it's fixed for the day.
- **Each task pays the moment it's done**, with the banner: a medallion in turning rays, a ribbon, sparks, the rewards coming up one by one. Gold for a daily task, violet for a weekly one; the chests are bigger.
- **All three open the chest.**

| | Gold | XP (share of next level) | Stones | Other |
| --- | --- | --- | --- | --- |
| Daily task | 80 + 15 × level | 12% | | |
| The day's chest | 200 + 30 × level, +10% a streak day (to +50%) | 15% | 1 common (uncommon from level 5); rare every 7th streak day | |
| Weekly task | 400 + 60 × level | 35% | 1 common (uncommon from level 5) | |
| The week's chest | 1,500 + 150 × level | 50% | 1 rare | 5 bars (iron, steel from level 5) |

A full day is about 0.5 of a level; a full week about 1.5 more. **The streak** counts days in a row the chest was opened; missing a day starts it again.

Later, with online play: the board's day comes from the server, not the phone's clock, and the Band gets its own weekly board (Band contracts, the Multiplayer Design doc's weekly rhythm).

## Companions (next)

Everything with "band" in it needs bandmates who fight. Offline they're AI companions; online they're the seats players haven't taken.

- **Who:** recruits from the resistance, drawn from the player's squad (the HQ's Squad station already recruits), never book characters. Each has an order (Templar wall, Warden mesh, Sentinel sight) and a weapon kit, using the player's rig and clips.
- **What they do:** pick the nearest enemy, close, swing their kit's combo, guard with a shield if they have one; Sentinels cast; a healer-companion heals the lowest of the party. Enemies keep rushing the nearest strike point (rifts-battle-design: never surround), which now includes companions, so a Templar companion really does hold the line.
- **What it costs to build:** companions as fighters (their own movement, target choice, strikes and health), enemies choosing between several targets, and drawing up to 7 extra rigged people (20 for Band raids, at lower detail). The 30 fps cap and the instanced draws planned for grass would help.

## Raids (everyone): proposed

Eight strong, two squads under one banner. Matchmade from a raid board once online; offline you and seven companions.

- **One raid an act**, in phases over 15 to 25 minutes. The boss takes 3 to 5 minutes over its phases (DIRECTION.md's target). Act 1's raid is **The Pens** (boss: Skarn Grey-Hide), already the story's raid encounter; the repeatable version runs it at full size.
- **The Pens, as a raid:**
  1. **The palisade.** Waves at the gate; the wall roles hold it while the rest break the gate winch.
  2. **The cages.** Free the captives: stand at a cage to open it while pen guards come on; every cage opened adds a freed fighter to the last phase.
  3. **Skarn Grey-Hide.** At two-thirds he calls the pack over the palisade; at one-third he tears off his mantle and stops calling (faster, harder hits, a telegraphed cleave). Past 5 minutes he enrages.
- **Roles matter:** wall (holds Skarn's attention), healer, damage. The order variants already give each order its job.
- **The weekly lockout:** the raid's chest once a week per tier. Repeat runs pay gold and XP but no chest. Tiers: Normal, Hard, Heroic.
- **Raid-only rewards:** Legendary gear that hits 15% harder than the forge's, rare forge materials, raid trophies for the collar wall.

## Band raids: proposed

Up to 20, the whole Band. Per BandCamp.md: Band raids open at Guild centre level 3, and the barracks squad of 20 at level 5.

- **What they strike** (from the Multiplayer Design doc): the Deep's chain-warden marches, the bronze-giant foundries, Barzuel's outposts. Act 1's proposal: **a tithe column's escort on the steppe**: a moving fight along the column with the boss on the last wagon.
- **Band-scale bosses** with more phases and mechanics for several squads at once: split the Band across two points, then rejoin for the finale.
- **Weekly with a lockout; Bands ranked by clear time and the hardest tier reached.**
- **Drops:** raid Legendary gear, rare forge materials for the Band's Smith, research materials.
- **Raid night** (BandCamp.md): sign up at the guild centre, the mess hall's feast for XP, set out together.

## The order to build it in

1. Dungeon stages, solo, and rank trials in them. **Done.**
2. The daily and weekly board, with the banner. **Done.**
3. Companions: fighters beside you, enemies choosing between targets.
4. Band dungeons with companions (four strong).
5. The Pens as an 8-strong raid: phases, cages, the weekly lockout, raid Legendary drops.
6. Band raids (20) once the Band camp's guild centre exists.
7. Online: real players take companions' seats (Nakama; BUILD_ORDER step 16).
