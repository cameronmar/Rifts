# Dungeon halls

Cameron (22 Nov 2026): "please ensure the dungeons are actually in a dungeon. There needs to be resources you
can mine, drops from enemies and a dungeon boss to beat. A leaderboard for the highest score, which is
calculated by scoring the clear time with damage taken. You cannot clear the dungeon unless all enemies are
killed."

Before this, a dungeon stage was fought on the open land of whatever zone you were in (in Act 1, among the
camp's tents).

## The hall

Every dungeon stage is fought underground, in the dungeon's own hall:
- **Silo Seven:** concrete and steel under the silo, with grain spilled from the floors above.
- **The Arms Wagons:** a vault of rough-cut stone and flagstones, with timber props and the host's crates.

One layout serves both (`DungeonHall.h`). The models are built by `tools/dungeons/build_hall.py` (Blender,
`-- silo` or `-- vault`) from the same numbers.

The rooms run from south to north:

| Part | Size | What's in it |
|---|---|---|
| R0, the way in | 14 × 14 m | You start at the door. The first pull waits at its far end |
| R1 | 14 × 14 m | The second pull; iron in the east alcove |
| R2 | 14 × 14 m | The third pull; steel in the east alcove |
| R3 | 14 × 14 m | The fourth pull; mana crystal in the west alcove |
| The arena | 22 × 22 m | The boss, alone, on a raised dais |

- The rooms are joined by 4 m corridors.
- Each room has four pillars and two torches. The torches light the room (`Renderer::gatherLights`).
- Walls face inward and are drawn with back faces culled, so the wall between the camera and the player drops
  away. This is the same cut-away the silo interior uses.
- While inside:
  - the ground is the flat floor (`Renderer::groundHeight`), and bodies stay on it (`DungeonHall::collide`);
  - the terrain, props, camp, story people, fog and shadows aren't drawn.

## Stages

- **Pulls:** a stage has 2-4 pulls of foot soldiers, a room each. Each waits in its room until you come near,
  then comes at you.
- **The boss:** the last pull is a boss alone in the arena.

  | Stages | Boss | Calls for help |
  |---|---|---|
  | 1-4 | the dungeon's elite | up to 2 adds at half health |
  | 5-9 | its captain | up to 2 adds at half health |
  | 10 | its boss | its adds at two-thirds and one-third health |
- **Clearing:** a stage clears only when every enemy, adds included, is dead.
- **Par:** 35 s a room plus 45 s for the boss.
- Territory battles still use the old shape, out on the land.

## Ore and drops

- **Ore:** each hall has three veins (iron, steel, mana), whole again at the start of each stage. They mine like
  the steppe's: the same Mining levels and the same pick.
- **Drops:** kills drop their loot on the floor as a small glowing crystal. Walk over it to take it.
  - Anything still lying there when the stage clears is gathered for you.
  - Fall, or leave mid-stage, and it stays behind.

## Score and leaderboard

**Score** = 10,000 × pace ÷ (1 + damage taken ÷ your maximum health), where pace = par ÷ your time, kept
between ×0.25 and ×2.

Fast and unhurt scores high. Clearing on par without a scratch gives 10,000; twice as fast gives 20,000.
Losing half your health costs a third.

The result card shows:
- the score;
- its place, "NEW BEST" or "#3 on this phone";
- the damage taken.

The dungeon screen shows the chosen stage's top three.

The leaderboard keeps the ten best of each dungeon, tier and stage on this phone (SharedPreferences
`rifts_scores`, apart from the save). An online board needs the server (BUILD_ORDER step 16).

## Phone test, 22 Nov

Silo Seven, stage 1, solo:
- two rooms, then the Red-Crest Scale-Guard in the arena, who called two kobolds at half health;
- drops picked up off the floor (two more gathered at the clear);
- cleared in 71 s (par 115) with 24 damage taken: score 15,619, "NEW BEST";
- the iron vein in R1's alcove offered MINE.

Save unchanged.

**Archers:** a lizardman archer pinned against a wall kept shooting from 3 m. Archers now fight hand to hand
within 3 m.

## Not done yet

- The minimap and compass still show the land outside.
- The Arms Wagons' vault hasn't been seen on the phone yet. It uses the same code.

## Nobody could get past the first room (29 Nov 2026)

Cameron: "the dungeon is a bit buggy and is not allowing me to proceed with the rest of the dungeon level 1".
Both dungeons share one hall, so every stage, difficulty, rift run and rank trial had all of these:
1. **The doorways were blocked.** `DungeonHall::collide` kept a body its own width in from every side of every
   room and corridor, doorways included. That left a strip across each doorway that no one could cross, player or
   enemy, short of a jump of more than 0.8 m in one frame. Corridors and alcoves now reach into the rooms they
   open on (`kOpens`).
2. **The land above was still solid:** trees and buildings share the hall's coordinates (`solidsCollide`).
3. **The zone's edge still applied:** the Silo Line ends at z -28, and the boss's arena is z -35 to -57
   (`clampToMapBounds`).
4. **The walls only held during a fight.** They now hold the player all the time.
5. **The camp's ring still pushed enemies out,** wherever the camp's place above fell in the hall (`updateCamp`).
6. **People, plots and ash piles above could take the action button** (TALK, BUILD, LOOT).

`tools/tests/live_rules_test.cpp` (`testHall`, run with `host.sh`) now checks:
- the walk from the door to every room, alcove and the arena and back, at four body sizes, four speeds and four
  frame rates (64 walks);
- that the walls hold;
- 450 stage layouts: both dungeons, stages 1-10, both difficulties, solo and band, rank trials past stage 10, and
  rifts 1-30. Each fits the hall, has no empty room and ends with one boss.

It tests the hall's shape and the stage lists, not faults 2 to 6. Those were found by reading the code.

No stage has been played through on the phone since the fixes.
