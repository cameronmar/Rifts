# Free Ground: Build Order

> **Linked canon.** Tracked in the [Canon Register](https://claude.ai/artifact/AY2yoxtAwCtyiyuPbMgQkb). **Depends on:** DEV_BRIEF.md, Systems Design, Multiplayer Design. **Feeds:** the Rifts code. **After any change, run:** *Canon check: I changed [what] in BUILD_ORDER.md. Check every linked doc in the Canon Register for conflicts with the book and the game, list them, and propose the downstream changes.* (or /canon-sync)
> Coder: if the code has to differ from the design docs, note it here and flag it, so the design docs get updated rather than drifting.

**Updated:** 15 Nov 2026, from Cameron's priority list. [DEMO.md](DEMO.md) is what the game is today; [DEV_BRIEF.md](DEV_BRIEF.md) has the specs; [CAMERA.md](CAMERA.md) the views.

## Fixed decisions (15 Nov 2026)

1. **Our own C++ engine.** No Unreal, no Unity. Everything built here is the real game.
2. **Platforms:** phones (Android) and PC (Steam) first. iOS and consoles later.
3. **Full 3D.** The 2.5D sprite direction (`RIFTS_2.5D_ART_DIRECTION.md`) is retired.
4. **Three camera views**, the player's choice: top-down, close third person, first person. Band battles are top-down only; PvP bouts are first or third person only. Graphics presets are separate from the view. See [CAMERA.md](CAMERA.md).
5. **Cutscenes are in-engine timelines** with the game's own models, and the player's character in them. No pre-rendered video.
6. **Canon:** modern charged rounds have mana-steel cores in a ward jacket. Jade is early history only.

## The order

| Step | What | Why it's here |
| --- | --- | --- |
| **Foundation** | | |
| 1 | **Docs and repo hygiene** | Every later step reads these docs; stale ones (Unreal, the old copy) send work the wrong way |
| 2 | **Rendering layer** (bgfx or Diligent): spike, report, then migrate on approval | PC needs Vulkan or D3D12 and iOS needs Metal; doing it before more drawing code is written keeps the move small |
| 3 | **Performance: 60 fps in Eden** | The den runs about 45 and the steppe about 34. Everything after adds drawing, so the headroom comes first. **First pass 14 Dec 2026** ([PERFORMANCE.md](PERFORMANCE.md)): den 35 -> 58 fps, Horde 60, the cage close-up 28 -> 46; auto resolution, no skinned discard, beast shadow stand-ins, scenery culling, 30 fps menus |
| **How it plays and looks** | | |
| 4 | **Camera rig:** top-down and third person, soft lock-on, off-screen threat markers, attack telegraphs on the ground | Combat feel can't be tuned until the views it's played in exist |
| 5 | **Combat feel:** hit-stop (40–80 ms), readable wind-ups, enemy roles per race, elite modifiers | Decides more than any other system (DIRECTION.md). Roles: Ironblood plate asks for blunt weapons, shield walls for hooks, archers for gap closers; Bouda drag captives; werewolves go berserk at low health |
| 6 | **Cutscene timeline player**; first scene: the Act 1 raid | The story's big beats are told in text today. The raid is the scene that sells the game. **Raid done 26 Nov 2026** (CUTSCENES.md, "The raid"): seven shots, the four beasts entering on cues, the wolf's leap onto your cage |
| 7 | **Regal Beast animations:** Meshy's "Quadruped Dog" rig first, then hand-keyed idle, walk, land, turn and roar in Blender | The beasts are the heart of Act 1 and stand still. The raid cutscene needs them moving. **Done 26 Nov 2026** without Meshy: `tools/races/wolf_rig.py` (the prologue wolves' rigger) rigs all four from their meshes (`rig_regal.sh`); clips idle, walk, run, roar, land, taunt, attack, hit; turning is the walk while the engine turns them. Their choreography (the wolf leaping off the cage roof) belongs to the raid cutscene, step 6 |
| 8 | **First-person view** on the same rig | Reuses the full body and its animations, so it comes after the rig and combat feel are settled. **Done 27 Nov 2026** (CAMERA.md, "First person built"): a three-way Camera view setting, the eye in the head with the bob eased out, big moves stepping out to the shoulder view |
| **Content loop** | | |
| 9 | **Slave-camp liberation** as a repeatable open-world activity | The first thing to do again after the Pens; it's the resistance's work, so it's on-story. **Done 27 Nov 2026** ([SLAVER_CAMPS.md](SLAVER_CAMPS.md)): four camps on the steppe, two waves each, the freed going to your town and the territory fighters, retaken stronger after 6 hours |
| 10 | **Legendaries that change moves**, tied to fighting styles | Loot that changes behaviour is what players remember (DIRECTION.md section 2). **Done 27 Nov 2026** ([LEGENDARIES.md](LEGENDARIES.md)): one per weapon kind (Cameron: by weapon kind rather than style), forged at Legendary I or dropped by bosses and camp masters (give once) |
| 11 | **Rift runs:** repeatable rifts with random modifiers, as the endgame | A reason to keep pushing that doesn't need new handmade content each week. **Done 28 Nov 2026** ([RIFT_RUNS.md](RIFT_RUNS.md)): a ladder of rift levels in the dungeon halls, 1-4 random currents per tear, a 5-minute clock to push, the Tear-Lord at the end, salvage fused into mana stones |
| 12 | **Act 2**, plus a simple in-engine placement editor (Dear ImGui) | Zones placed by hand-typed coordinates don't scale past Act 1 |
| 13 | **Balance:** test boosts off, time-to-kill targets from DIRECTION.md, a cheap early respec | Numbers are placeholders; with a loop to play, they can be tuned against real sessions |
| **PC build** | | |
| 14 | **Desktop layer (SDL3):** keyboard, mouse, controller | Steam is the second platform; controller support helps the phone too. **First cut 14 Dec:** `pc/`, a Windows test build (SDL3 + ANGLE), test modes, keyboard/mouse/controller, text HUD and story dialogue; see docs/PC_BUILD.md |
| 15 | **In-engine UI** to replace the Android Kotlin menus | Kotlin views don't exist on PC. One UI for both platforms. **Built for the PC 14 Dec:** `app/src/main/cpp/ui/` (UiKit, Shell, every screen); the phone still uses Kotlin; see docs/PC_BUILD.md |
| **Online** (only after the solo game is fun) | | |
| 16 | **Accounts, cloud saves, Bands, the marketplace** (Nakama) | The first piece that costs server money, and useful before any realtime play |
| 17 | **Co-op dungeons and raids**, with AI companions filling empty slots | Raids have to work at any player count, or they feel dead |
| 18 | **PvP bouts, then Band battles** (top-down) with the beast finale | Needs the strictest server control; it only works once co-op networking is solid |

**Paused:** the 14-building Band camp ([BandCamp.md](BandCamp.md)), seasons, events.

## The shape of it

- **Steps 1 to 3 are invisible to players** and make everything after cheaper.
- **Steps 4 to 13 are a complete single-player game**, playable on phones, to test with real players before paying for a server.
- **Steps 14 and 15 make it a PC game.**
- **Steps 16 to 18 wait until the solo game is fun.**

Weapons and fighting styles keep their own order inside the combat work: see [WEAPON_BUILD_ORDER.md](WEAPON_BUILD_ORDER.md).
