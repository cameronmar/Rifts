# Rift runs

BUILD_ORDER step 11: "repeatable rifts with random modifiers, as the endgame. A reason to keep pushing that
doesn't need new handmade content each week." Built 28 Nov 2026.

Canon basis (Systems Design): rift runs sit beside contracts, bounties, dungeons and freeing camps as things to
do; only mana kills what comes through a rift; rifts give the rare materials the best gear needs (rift salvage
gems). Nothing in canon fixes the run's rules, so everything below is a first design. Numbers are placeholders
for step 13 (balance).

Code: `RiftRuns.h` (rules, host-tested in `tools/tests/live_rules_test.cpp`), `Simulation::finishRift`, the rift
parts of `beginDungeonStage`, `updateDungeon`, `spawnGroup` and `handlePlayerDeath`, `Renderer::getDungeonRows`
("R|" and "L|" rows), and the Rift Runs card in `DungeonScreen.kt`. Save token `rft`.

## The run

- **Where:** Dungeon Stages, the Rift Runs card at the top of the list.
- **When:** after the Pens (Act 1), or from character level 10 for a character outside the story (test modes).
- **The tear:** opens underground in one of the two dungeon halls (the seed picks which). The torches burn violet.
- **The rooms:** four rooms, each with a pull that waits until you come in, then the Tear-Lord alone in the arena.
  - Foot soldiers come from every dungeon's roster: kobolds, lizardmen, orcs, werewolves and Bouda, mixed.
  - Each room has 3 foot soldiers at level 1, one more every 6 levels, and never more than 6 in all.
  - From level 3 the last room has an elite; from level 10 every room does. Elites keep their own modifiers.
  - The Tear-Lord uses a captain's body below level 5 and a commander's from level 5, so it has the commander's 25%
    legendary chance (`Simulation::dropLegendary`). It calls adds through the rift at half health, or at two-thirds
    and one-third from level 5.
- **Enemy level:** the rift level plus 2. The ladder tops out at level 60.
- **The clock:** 5 minutes. When it runs out, the run goes on, but closing the rift then pays half and opens nothing.
- **Falling or leaving:** the tear closes behind you. Nothing is lost but the run.

## Currents

Each tear rolls its currents (modifiers) before you go through, and the Rift Runs panel shows them for every open
level. You get 1 current at levels 1-4, 2 at 5-8, 3 at 9-12 and 4 from 13. A new tear (a new seed) opens after
every run, so the currents change each time.

| Current | What it does |
|---|---|
| Swift Tide | Every enemy is Swift |
| Iron Tide | Every enemy is Ironhide, so blunt weapons hit full |
| Red Moon | Every enemy goes berserk when hurt (Frenzied) |
| Blood Tithe | Every enemy heals from the blows it lands (Vampiric) |
| Unbending | No enemy flinches, though a parry still staggers (Unstoppable) |
| Thick Hides | Enemies have 40% more health |
| Sharp Teeth | Enemies hit 25% harder |
| Elite Surge | One more elite in every room, with two modifiers |
| Crowded | Two more foot soldiers in every room (up to 6) |

The first five put the step-5 elite modifiers (docs/ENEMY_ROLES.md) on every enemy.

## Pushing and pay

| Closed | Opens | Pay |
|---|---|---|
| Within half the time (2:30) | the next two levels | full |
| Within the time (5:00) | the next level | full |
| Over the time | nothing | half the gold and XP, a little salvage |

- **Gold:** 60 + 25 per level, plus 15% for each current.
- **XP:** 8% of the next level, plus 1% per rift level, capped at 35%.
- **Salvage:** 1 + half the level, plus 1 for every two currents.
- **Mana stone:** the first timed close of every fifth level gives one: Uncommon at 5 and 10, Rare at 15-25,
  Legendary from 30.
- **Fusing:** the panel fuses salvage into mana stones, 10 for an Uncommon and 25 for a Rare.
- **Score:** the dungeon formula with par set at half the limit, plus 10% per rift level. The ten best for each
  level are kept on this phone.
- Each run also counts towards the board's stage and boss tasks.

## Debug

- `--es live rift` prints the ladder, salvage, seed, and the top open level's currents and lord (log `RIFT:`).
- `--es live "rift open N"` opens up to level N and opens rifts for any character.
- `--es live "rift salvage N"` adds N salvage, and `--es live "rift seed N"` sets the seed.
- `--ei rift N` starts a run at level N (open the level first).
- Log lines: `--- RIFT: level ...` at the start and at the close, plus `RIFT:` for out of time, falling and leaving.

## Open questions

- The **Tear-Lord** name and the current names are DRAFT. Cameron can rename them.
- **Salvage's real use.** Canon says rift salvage gems plus a charge make the carbine's warded rounds. The carbine
  and its ammo aren't built yet, so for now salvage fuses into mana stones.
- **The Lodge** holds the leads to the rifts (Systems Design). A Lodge quest that opens rifts could replace the
  "after the Pens" gate once the guild exists.
- **Rift-only enemies.** Rift runs use the dungeon rosters for now. Races from later acts, with their own rifts,
  would add variety.
- **Band rifts.** Rift runs are solo. With companions or online play (steps 16-17), a band of four could run them.
- **Test modes.** "Dungeons and the daily board" says Act 1 is done but doesn't mark the Pens, and its character is
  level 7, so rifts show as shut there. Use `rift open N`, or decide whether that mode should open them.

## Phone test, 28 Nov

All runs used a test character with saving off. The save files were unchanged afterwards, and the leaderboard
file was restored.
- **The panel:** the Rift Runs card sits at the top of Dungeon Stages. It shows the level stepper, each level's
  currents, the Tear-Lord and the hall. Fusing 25 salvage gave a Rare mana stone.
- **Rift 1** (Unbending), level-7 Warden: the clock ran out in the arena ("out of time"), the Bouda Tear-Lord called
  an add, and the character fell. The card read "Fallen in rift 1", and a new tear was rolled.
- **Rift 1 again** (Crowded, five to a room): closed in 3:58 of 5:00. It paid +97 gold, +166 XP and +1 salvage, scored
  3,475 ("new best") and showed two stars. The card's push line was wrong ("under half the time"); it is fixed to
  use the levels the run really opened, but the fix hasn't been seen on the phone.
- **Rift 7** (Iron Tide, Unbending; enemies level 9): the target card read "Ironhide Unstoppable Wagon Hand". A
  level-7 sword user fell in room 2.
- The HUD reads "Rift N - room x/5 - m:ss left", and the hall's torches light it violet.
- **Not seen:** a two-level push, a mana-stone milestone, a Tear-Lord legendary drop, and leaving mid-run.
