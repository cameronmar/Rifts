# Prologue rework: the Canterbury Silo Line (brief for the coder)

Cameron, 22 Nov 2026. Three asks: the prologue map feels too big and mostly barren; the talk button is clunky (one button should attack *and* interact); the world needs things to interact with (rocks to mine, chests to open). And we're on a farm in harvest week, but there's no wheat you can see standing.

## What's there now (from the code)

- `Settlement::forZone(0)` → `kSiloLine`: `playHalfExtent = 60`, so the play area is 120 × 120 m.
- Everything the story uses sits in roughly x −42…48, z −24…48: seven silos (z −21), the Levy Post (−25, 10), the Vigil Depot (−38, 0), the header (40, 32), the wolves at the boundary fence (22, 19), and the cottage light the camera looks at (45, 48).
- Props on the farm: 7 silos, 2 crate stacks, 3 sack piles, the levy post, a firepit, the depot and the header. `Props::scatter()` adds almost nothing on FARM (bush 0.008, boulder 0.003 per cell).
- The wheat is only painted into the ground colour (`Terrain.cpp`, the `isFarm` block): stubble rows, plus a gold patch for "standing" wheat at x > ~23, z > ~17. No geometry, so it reads as flat yellow ground.
- The story mentions things that don't exist in the world: the boundary fence and its wire, the ewes, the paddock gate, the Petersens' place and dogs, the cottage, the grain train, the truckies.
- Interaction: `CampDialogue.kt` polls every 250 ms and shows separate TALK, MINE and town-plot buttons beside the attack button (`btn_main_attack`).

## 1. Shrink the play area to the story

The barren feel is mostly empty space between the beats, and the 120 m square adds a rim nobody needs.

- Add a per-zone play box (min/max x and z) instead of the symmetric half-extent. `westExtra` already shows the pattern. Prologue box: **x −46…56, z −28…54**, about 102 × 82 m. That's ~40% less ground without moving a single beat, so **every cutscene camera in StoryData stays valid**.
- Close the edges with things a real Canterbury farm has, not invisible walls (see the edges list in section 2).
- Outside the box, keep the far view: stubble running to the dark, the cottage light, the Southern Alps as a silhouette on the horizon.

## 2. Fill it: the route and what's on it

The player's path, in quest order:

1. **Levy Post (hub, −25, 10)**: start, Sgt. Rewi.
2. **Paddock gate (~8, 14)**: through the fence onto the Petersens' land.
3. **Boundary fence (22, 19)**: the wolf fight (`p_wolves`), on the line where stubble meets standing wheat.
4. Back to the post, then **the depot (−38, 0)** for Mary (`p_harvest`).
5. **The silo row (z −21)**: the gantry fight (`p_six_rounds`) and silo seven's door (33, −10).
6. Back to the depot (`p_left`), then the rift.

Something should happen or catch the eye every 15–30 seconds of walking. What to add, by area:

**Levy Post**
- Sandbag ring, a levy ute or truck, an ammo locker (interactable, see 3), a field radio on a crate, a flag, a floodlight on a pole.

**Silo line** (it's midnight in harvest week, so it should be lit and busy)
- Floodlights on the silo tops: pools of light along the row with dark between. This one change does the most for mood.
- Two or three grain trucks queued with their parking lights on (the "truckies"), a weighbridge with a hut, augers angled into silo tops, a conveyor, a spill of grain under silo seven's chute, ladders and the gantry rail the kobolds come down.

**Vigil Depot**
- Rail siding and an empty platform (Mary's late grain train), the lamp over the door, a hand cart, crates of ledgers.

**The Petersens' land** (south-east, x 22…56, z 14…54)
- **Standing wheat as real geometry**: instanced wheat clumps or cross-cards, waist high, swaying in the wind, filling the gold patch the terrain already paints. The header sits at the edge of a cut swath, with harvested rows behind it. `town_wheat_field` exists as a stopgap, but a proper instanced field is the goal. It's reusable for Free Ground's farms later.
- **Boundary fence**: a post-and-wire line along x ≈ 22 from z 10 to 54 (new piece, e.g. `FENCE_WIRE`; `PEN_FENCE` is the steppe's hide pens and looks wrong here), with the paddock gate at its north end.
- **Ewes**: a small flock behind the fence, plus the three down ewes for the fight's opening shot. Needs a sheep model (Meshy quadruped).
- **The farmstead** around (48, 44): house with a porch light, barn, dog kennel with the dogs that "go spare", water tank, an old windmill pump. The header's lights stay on until "The header stops."
- **The cottage** past the boundary (~45, 52), on the box's edge: one lit window. Seen and approached, not entered.

**Edges (natural walls)**
- North and west: a **shelterbelt**, a long row of tall pines or macrocarpa. Every Canterbury paddock has one, and it walls the map naturally.
- South: the rail embankment that runs past the depot.
- East: a **centre-pivot irrigator** standing across the far paddock. It's the single most "Canterbury" object you can add, and it reads from far away as a landmark.

**Small life**: moths around the floodlights, grain dust on the wind, a dog barking off-screen, the header's engine under the farm ambience `Sfx.kt` already plays.

## 3. One button: attack becomes interact

Replace TALK, MINE and the plot button with the attack button changing what it does.

**Rule**
- Hostile within ~8 m, or in combat: the button is **Attack**, always. Combat never gets hijacked by a nearby chest.
- Otherwise, if an interactable is within reach (~2.5 m) and roughly in front of the player: the button swaps its icon and label to **Talk / Open / Mine / Harvest / Use / Build**, and a tap does that.
- Nothing in reach: Attack, as now (tap light, hold heavy).

**Choosing a target**: the closest one in a ~60° cone in front of the player. Highlight it in the world (a soft outline or a small icon above it) so the player knows what the tap will hit.

**Implementation sketch**
- C++: one `Interactable` list per zone (kind, position, radius, id, state), with `nearestInteractable()` doing the cone test; NPCs, veins and town plots feed into it alongside the new chests and objects.
- JNI: `interactTarget()` returns kind + id; `onInteract(kind, id)` runs it (opens dialogue, swings the pick, opens a chest, harvests).
- Kotlin: `setupAttackButton` checks the target on touch-down. The 250 ms poll is too slow for the button's icon: update it every frame or every ~100 ms.
- Keep a small **Talk** prompt above an NPC's head in towns, where several people stand close together, so it's obvious who you'll speak to.

## 4. Interactive objects

General system, used everywhere: one `Interactable` kind each, with a loot table from `LootSystem.h`, an open/used state that saves, and a respawn rule.

- **Chests and containers**: open animation, loot, stays open. Respawn daily for common ones, never for story ones.
- **Mineable rocks**: extend `StoryData::veins` from the den and dungeon halls to every Eden zone. Rocks crack and shrink as they're mined, then regrow (`VeinState.regrow` already does this).
- **Harvestable plants**: herbs and crops for alchemy and cooking; the wheat itself in Free Ground's farms.
- **Doors, gates and levers.**
- **Lore objects**: notes, ledgers, carvings. Reading one adds an entry to Mary's ledger (the encyclopedia).

**In the prologue** (Earth, so no ore veins; keep it grounded):
- The levy **ammo locker** at the post (a few ordinary rounds, flavour text about the six charged ones).
- A **toolbox at the header**: an optional side bit where you fix the reel bearing from the opening dialogue ("Petersens' header, Sarge. Reel bearing's on its way out"). Small reward, and a payoff for the joke.
- **Grain sacks and crates** along the silo row to search.
- The **paddock gate** to open, and the **depot door**.
- A **co-op notice board** by the weighbridge: lore about the levy, the intake, the harvest.

Mining rocks and real chests start in Act 1 on the steppe.

## Order of work

1. One-button interact (fixes the clunky feel straight away).
2. Floodlights on the silo line, and the play box shrunk to the story.
3. The boundary fence, gate, ewes and the farmstead.
4. Standing wheat geometry.
5. Shelterbelt, rail embankment, irrigator.
6. The `Interactable` system and the prologue's objects, then chests and rocks across Eden.

## Build notes (GAMEPLAY_UPGRADE_1, 23 Nov 2026)

Where the build differs from this brief, and why:

- **The paddock gate** sits on the boundary fence's north end at (22, 11.4), not at about (8, 14): a gate
  belongs in the fence line it opens. It swings open and shut with the action button (`paddock_gate`).
- **The edges.** North is -z. The shelterbelt runs along the north edge (z -30.5) and the south edge west of
  the fence (z 57); the rail embankment runs along the **west** edge (x -44.8) past the depot, with the empty
  platform beside the depot. The brief puts the rail south and the shelterbelt north and west; the depot is on
  the west side, so a line "past the depot" runs west. The irrigator spans stand across the east paddock (x 59).
- **The ewes** graze a strip east of the fence (x 23-34, z 15-33) where the wheat stops, so the wolf fight is
  still where stubble meets the fence, with standing wheat beyond. The three down ewes for the fight's opening
  shot aren't in: the ewe model stands only (a lying pose needs a second model).
- **The cottage** is a smaller copy of the farmhouse at (44, 53) with one lit window; the farmhouse with its
  porch light is at (49, 44).
- **Floodlights** stand on poles on the yard side of the silo row (z -15.8), not on the silo tops: the light
  pools fall where the player walks. Seven along the row, one at the levy post, the weighbridge hut's lamp.
- **The fence, rail, platform, toolbox and ewes don't block movement** (the wolf fight is at the fence).
- Not yet: moths around the lights, grain dust on the wind, the radio on a crate, the depot's hand cart and
  ledger crates, the conveyor and the gantry rail.
