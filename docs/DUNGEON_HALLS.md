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
