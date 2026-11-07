# Rifts: Build Order

> **Linked canon.** Tracked in the [Canon Register](https://claude.ai/artifact/AY2yoxtAwCtyiyuPbMgQkb). **Depends on:** DEV_BRIEF.md, Systems Design, Multiplayer Design. **Feeds:** the Rifts code. **Open conflicts here:** C9 (StoryData.h is still v1). **After any change, run:** *Canon check: I changed [what] in BUILD_ORDER.md. Check every linked doc in the Canon Register for conflicts with the book and the game, list them, and propose the downstream changes.* (or /canon-sync)
> Coder: if the code has to differ from the design docs, note it here and flag it, so the design docs get updated rather than drifting.

**Updated:** 4 Nov 2026. The full task list, with checkboxes and specs, is in [DEV_BRIEF.md](DEV_BRIEF.md). This file explains the order and the reasons for it.

**Status in the live repo (4 Nov 2026):** step 0 is done in code (the device build check is still to run). Step 3 is largely done already: whole waves fight at once. Step 1 is in progress: the quest engine is being moved here from the old copy, and v2 content goes straight in.

Each step either unblocks the next one or is what makes the game worth playing.

| Step | What | Why it's here |
| --- | --- | --- |
| 0 | **Hygiene.** Add `#include <algorithm>` to `Character.cpp`; confirm a clean build | Five minutes, and it stops anyone chasing a fake bug later |
| 1 | **Story v2 content.** Prologue and Act 1 on the existing quest engine: the silo raid, the collar, the Regal Beasts raid, the deliberation. Add story flags and dialogue choices (Mary's test needs them) | Mostly data, and the engine is ready. Gives a playable vertical slice of the real game, not the old v1 story |
| 2 | **Split the simulation from `Renderer.cpp`.** Combat, quests, loot and spawning move into a `Simulation` with no drawing in it | Every later system builds on it, and multiplayer is impossible without it: a server has to run the rules without drawing them. Far cheaper now than later |
| 3 | **Several monsters on screen** | The game holds one monster at a time today. Packs, dungeon pulls, raid adds and tower battles all need more. It's the Stage 1 goal of 10 or more at 60 fps |
| 4 | **Combat systems.** Weapon charge, element counters, Heart distance, elites, new status effects | Combat is what players touch every second; it has to feel good before anything built on it matters. Weapons and fighting styles follow their own order inside this step: see `WEAPON_BUILD_ORDER.md` |
| 5 | **Orders, order variants, Mary's test** | They sit on top of combat (wards, charge, bolts). Build the variants framework now with placeholder numbers, since the specifics are still open |
| 6 | **Rank, house, businesses, economy.** Renown, resistance ranks, the house and collar wall, businesses on timers, regional prices, the gift-once legendary rule | The loop that keeps players coming back; it needs combat and loot underneath it |
| 7 | **Online services (Nakama).** Accounts, cloud saves, Bands with the Smith-run forge, the marketplace, events, leaderboards | Doesn't depend on the engine, so it's safe to build before the Unreal decision |
| 8 | **Realtime co-op.** Dungeons, raids, Band raids, shared hubs | Waits on the Unreal decision, so the netcode isn't written twice |
| 9 | **PvP and Band battles.** Bouts, tournaments, Glory, tower capture, the beast finale | Needs the strictest server control, and only works once co-op networking is solid |

## The shape of it

- **Steps 0 to 6 are a complete single-player game.** The story, combat and loop can be tested with real players before paying for a single server.
- **Steps 2 and 3 are the foundation.** They aren't visible to players, but skipping them makes everything after slower.
- **Step 7 is the bridge.** It's the first piece that costs server money, and it's useful even before realtime play.
- **Steps 8 and 9 depend on the engine decision**, so making that decision is the gate.

## One allowed swap

For a sooner demo, steps 1 and 3 can trade places: the new story with several monsters on screen makes a better showcase. Step 2 should still come before step 4.
