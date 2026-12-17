# Free Ground: Developer Brief

**For:** whoever is coding *Rifts*. **Updated:** 15 Nov 2026.
**Read this first**, then [DEMO.md](DEMO.md) (what the game plays like today), [BUILD_ORDER.md](BUILD_ORDER.md) (the plan, in priority order), [CAMERA.md](CAMERA.md) (the three views) and [DIRECTION.md](DIRECTION.md) (targets and research). The live project is this repo, `C:\dev\Future Foundries\Android apps\Rifts`, branch `master`. The copies in `C:\dev\Rifts`, `AndroidStudioProjects/Rifts` and OneDrive are old: don't edit them.

The full design lives in three docs. Ask Cameron for access if the links don't open for you:

| Doc | What's in it |
| --- | --- |
| [Story Bible v2: The Collar](https://claude.ai/artifact/EjQickpGdxuQnoKWXKRFLy) | Story, acts, cast, Mary's test, endings, the book crossover |
| [Systems Design](https://claude.ai/artifact/YFQ6qxvaxuPkyM1D3t8ncN) | Combat, magic, economy, politics, order variants, the build map |
| [Multiplayer Design](https://claude.ai/artifact/G8cqf65tVJUTehJfpi5iXE) | Co-op, Bands (guilds), PvP, events, the marketplace, the backend plan |
| [Band Camp](BandCamp.md) | The Band (guild) camp players build together: 14 buildings, levels 1-5, co-op activities, resources, unlocks by act, open questions. Exported from the live Claude Doc |
| [Races of Eden](RacesOfEden.md) | How every people looks in the game and book art: heights, gear, named characters, concept sheets (in `docs/concepts/`). Exported from the live Claude Doc; canon is People & Races of the Nate Wright Series |
| [Map of Eden](Map_of_Eden.html) | The one continent: the Judges' domains and Hearts, 7 cities, 3 towns, 22 villages, rivers, the primordial beasts, with notes on each (open it in a browser and tap a place) |

---

## 1. The game in one paragraph

A levy soldier from one of Earth's free cities is pulled through a rift into Eden with their section, and with a quiet Vigil clerk called Sister Mary. They wake in slave collars, are freed by the Regal Beasts (talking lions, wolves, elephants), and rise through the resistance. The goal is to break the two chains that power every collar in Eden; the chains bind the Leviathan and the Behemoth to Barzuel's Forge Heart. In the end the player leads the resistance into the last battle against Barzuel. The game plays like Diablo (combat, loot, dungeons), World of Warcraft (quest hubs, raids, guilds), Skyrim (open zones, a house, side stories) and The Witcher (contracts and a daily loop). It's planned as a co-op MMO-lite: shared hubs, instanced dungeons and raids, and each player's own story.

## 2. What's in the code now

One C++ engine (`app/src/main/cpp`, GLES 3 through the NDK) with Android Kotlin views for the menus and HUD. [DEMO.md](DEMO.md) is the player's-eye view; this is the code's.

| Area | State | Files |
| --- | --- | --- |
| Rules vs drawing | **Mostly split.** `Simulation` holds movement, moves, enemy AI, strikes, damage, projectiles, spawning, death and story events, with no GL in it; it hands sparks, impacts and sounds to the drawing side as `FxEvent`s and Sfx ids. `Renderer` derives from it and draws. Still in `Renderer`: story pacing (`updateStory`) and the camp, which pose their people as they go | `Simulation.*`, `SimShared.h`, `Renderer.*` |
| Quests and story | **In and playing.** `QuestManager` (givers with `!`/`?`, objective chains, field fights, dungeons, raids with phases, radiant jobs, story flags, dialogue choices, hidden quests). `StoryDirector` runs it: the zone, the talk panel's conversation, scenes that play by themselves, encounters. Content is the prologue and Act 1 (11 story quests, 19 side quests in six kinds) in `StoryData.h`. `tools/story/run_story_test.sh` plays the chain headless | `QuestTracker.h`, `StoryDirector.h`, `StoryData.h`, `CampDialogue.kt` |
| Mary's test | Nine hidden decisions scored at the lesson; Act 1 sets three flags. The character keeps a set of learned orders for the result | `MaryTest.h` |
| World | One procedural heightmap per story zone. The prologue: the Canterbury silo line, with Silo Seven's interior. Act 1: a 200 m steppe with the Horizon Camp (yurts, palisade, cage line, the Pens), the Arms Wagons ring, and the den (a ravine with a stream, animated water, the freed captives' fires). Buildings and props are Meshy models placed as data | `Settlement.h`, `Terrain.*`, `Props.*`, `Camp.h`, `tools/settlements/` |
| Drawing | Lit shaders sharing one light model (sun, sky and bounce, up to `kMaxPoints` point lights, fog), a 1536 sun shadow map one frame behind, GPU skinning (48 joints), a small cloak sim, LODs on the posed Eden figures, a render-scale option. `--ei gfx N` turns pieces off for timing; `PERF:` logs frame time | `Renderer.cpp`, `Lighting.h`, `Shadows.*`, `GpuSkinning.*`, `ClothSim.*` |
| Combat | Whole waves fight at once, each enemy rushing its nearest strike point. Light combo, hold, dodge, roll, parry, hit interrupt, root motion. 13 weapon kinds (`WeaponKind`) and their fighting styles, picked from the pause menu; thrown weapons, shields that block a share, blunt blows through armour, disarms, stuns. Strength and Dexterity add damage, speed and arc | `Simulation.cpp`, `CombatSystem.h`, `GameEnums.h`, `tools/warden/` (clip scripts) |
| Enemies | Enemy cards (race baseline, class multipliers, growth per level) for 14 races, among them Bouda, kobolds, werewolves, the Fallen, the Frost Troll. The Regal Beasts are rigged and keyed (`tools/races/rig_regal.sh`, 26 Nov 2026): idle, walk, run, roar, land and more; the raid's beasts roar now and then | `EnemyCards.*`, `Monster.*`, `assets/enemies.json` |
| Magic | Spell tiers (bullet to ultimate), elements and combos, off-hand and weapon casting. No spells before the collar breaks; breaking it wakes the chosen element. Skill web with 135 skills | `SpellSystem.h`, `SpellFx.*`, `MagicSystem.h`, `SkillWebView.kt` |
| Characters | Full creator (order, origin, look with face and hair presets, kit, attributes, skills) with a live 3D preview; male and female bodies on one rig | `Character.*`, `OrderSystem.h`, `CharacterCreator.kt` |
| Mining and forge | Ore veins, the pick, the Mining skill chain, gather quests. The forge makes every weapon a style is built for, with a strike minigame setting where each stat lands; armour Defence. New characters carry only their kit | `ForgeCraft.h`, `SmithingSystem.*`, `ArmorSystem.h`, `ForgeAnvilView.kt` |
| Economy and ranks | Shop with rank grades and discounts, loot, metals Iron to Adamantium; `MilitaryRank` with salary; guild titles and research; respect, fear and renown | `ShopSystem.h`, `LootSystem.h`, `ManagementSystem.h`, `GuildSystem.h`, `PersonalitySystem.h` |
| Saves | Three slots in `SharedPreferences` ("rifts_save"), autosaved into the character's own slot. Debug runs take `--ez no_save true` | `SaveSlots.kt`, `MainActivity.kt` |
| Online | **None.** Single-player | |
| UI | Every menu and the HUD are Android Kotlin views. An in-engine UI is step 15 of the plan | `app/src/main/java/com/example/rifts/` |

**Test boosts are off** for the Act 1 demo (`Character::kTestXpMult` and `kTestPointMult` are 1). Debug builds' `--ez tough`, `forgekit` and `spend` are test aids only.

---

## 3. Task specs

**The order of the work now lives in [BUILD_ORDER.md](BUILD_ORDER.md)** (Cameron's priority list, 15 Nov 2026). The tasks below are the older numbering, kept for their specs and acceptance criteria. Tasks 1 and 3 are done; Task 2 is mostly done (see section 2).

### Task 0: Hygiene
- [x] Add `#include <algorithm>` to `Character.cpp`.
- [ ] Clean build on device. Stage 1 test still plays.

### Task 1: Story v2 content (prologue and Act 1)

**Status (4 Nov 2026):** the engine and the content are in this repo with no drawing code in them: `QuestTracker.h` (the old engine plus story flags, choices, hidden quests, auto-start scenes and flag-gated lines) and `StoryData.h` (the prologue and Act 1, the bible's opening scenes split into beats; lines marked DRAFT are new). `tools/story/run_story_test.sh` plays the whole chain headless on the phone, both choice paths and a save round trip: it passes.

**In the game (`StoryDirector.h`, no drawing code):** the zone's people stand round the camp fire (the camp is each zone's hub), with a gold glow over anyone with new work and a blue one for a hand-in. Story lines and choices play in the camp's talk panel (`CampDialogue.kt`): talking to someone, or by themselves for scenes, with the world paused while they're read. Choice buttons replace the planned `onStoryChoice(int)`: each choice is a button, and its tone feeds `PersonalityStats`. Scripted fights start where you stand. Dungeon and raid entrances are light beacons at the north and east clearings. Raids call their adds at two-thirds and one-third health. Field packs roam outside the camp. Dying abandons the fight and wakes you at the camp. The collar raid is unarmed: no weapon is drawn and the unarmed moveset is used. Saves carry `story`, `quests` and `flags` fields. Quell the Horde and rank trials keep the endless waves.

**Placeholders:** the Regal Beasts stand in as people, kobolds and werewolves use the beast-man model, and both zones use the same terrain (no silos or cages yet).
Replace the v1 content in `StoryData.h` and `WorldSystem.h` with v2. The engine needs few changes; this is mostly data.

- [ ] **Zone 0, Prologue: Canterbury Silo Line (Earth).** Same zone as now. Cast: Sgt. Mika Rewi (quest giver), Pvt. Corin Hale, Sister Mary (Vigil provisions clerk, an NPC with no quest marker). Dungeon: Silo Seven (boss: Red-Crest Lieutenant). The final quest auto-completes and travels to zone 1 (the rift collapse).
- [ ] **Zone 1, Act 1: The Horizon Steppe.** It opens in the **cages** (collared), not a hub. Sequence: wake → the broker takes Hale → the Regal Beasts raid (a combat beat) → the den hub (quest givers: Haska, Mother Vell, Ennis Marlow) → the collar quest chain:
  1. Ambush the arms-tribute wagons (field kills).
  2. Capture the Hren'dar collar-smith (the dungeon "The Arms Wagons", boss: the Collar-Master).
  3. Break your own collar: a scripted overdraw beat that unlocks the player's affinity choice (fire, water, earth, wind).
  4. Raid "The Pens" (boss: Skarn Grey-Hide).
- [ ] The opening scenes (The Long Paddock, Six Rounds, The Collar, The Raid, The Deliberation) are written in full in Story Bible v2, under "Opening scenes". Split them into `StoryBeat`s.
- [ ] **Story flags.** Add a saved set of named flags (`std::set<std::string>`, serialised with the quests) for choices that pay off later.
- [ ] **Dialogue choices.** Let a beat offer 2 or 3 choices. Reuse the existing Friendly / Aggressive / Apathetic buttons in `dialogue_container`. A choice sets a flag and/or calls `PersonalityStats::addChoice`. Add a JNI call `onStoryChoice(int)`.
- [ ] Mary's test flags for Act 1 (see section 4.3): `templar_t1` (went back for Ennis), `sentinel_t1` (told Ardan "I don't know").

**Done when:** a new game plays from the silo line through the collar into the den, the Act 1 chain completes, and choices persist across a save and reload.

### Task 2: Split the simulation from the renderer
- [ ] Move game state and rules (player, monsters, combat resolution, quests, loot, spawning, timers) out of `Renderer.cpp` into a `Simulation` class with no GL or JNI in it.
- [ ] The renderer reads simulation state and draws. Input becomes commands sent to the simulation (`Move`, `Attack`, `CastSpell`, `Talk`...).
- [ ] Seed the RNG per encounter, so loot can later be rolled on a server.

**Done when:** `Simulation` compiles and runs headless in a desktop unit test. Behaviour on device is unchanged.

### Task 3: Several monsters at once
- [x] Replace `currentMonster_` with a list. Done in the live game: whole waves fight at once (`updateEnemyBrain`). Field packs, dungeon pulls and raid adds come with Task 1.
- [x] Targeting: nearest, with a target button that locks on (docs/CAMERA.md, Lock-on).

**Done when:** 10 or more enemies on screen at 60 fps (the Stage 1 goal).

### Task 4: Combat systems
- [ ] **Weapon charge.** Each weapon gets a charge meter sized by its socketed stones, and each hit spends charge. Refill by cracking a stone (fast, uses it up), by spending your own mana, or at a bench. A stone emptied mid-fight is destroyed. Without charge, hits only stagger Judge-made races and the risen.
- [x] **Element counter cycle.** Done 30 Nov 2026: `MagicSystem::isStrongerThan` (it had the old water-fire-wind-earth chart) and `counterMult` (x1.25 for the counter, x0.8 against it, on every spell through `CombatSystem::calculateDamageToMonster`, ultimates included); the races' own resistances were already in `enemies.json`. Wards follow the same chart. Earth beats wind, wind beats water, water beats fire, fire beats earth. Races resist their own Judge's element: Beast Men are wind, Cael'haran earth, Hren'dar fire. Implement this in `Monster::getResistance`.
- [ ] **Heart distance.** A per-zone value that scales soulless enemies' stats (strong near their Domain Heart, weak far away).
- [ ] **Elite affixes:** Packleader, Heart-fed, Glamoured, Plated, Risen Again.
- [ ] **Status effects:** add root (earth), knockdown (wind), soaked (water) and scorched (fire) to bleed, burn and ward.

### Task 5: Orders, order variants, Mary's test
- [ ] Replace the single `Order` with a **set of learned orders** (a bitmask). The start-screen order goes in first.
- [ ] **Order variants.** The shared skills are Defensive Ward, Charge Weapon, Bolt, Mana Sight, Evade and Rally. Each turns into its order's version at rank 2, with a passive that scales off the order's stat. Templar's Bastion, for example, adds Defence × 0.5 to the ward's absorb at rank 2 and Defence × 1.0 at rank 5. **Specifics aren't locked yet:** build the framework, with placeholder data. See section 4.2.
- [ ] **Mary's test.** Nine decision flags (section 4.3), scored at the "lesson" step: dual order, triple order, a blessing, or nothing.

### Task 6: Rank, house, businesses, economy
- [ ] Re-skin `MilitaryRank` as resistance ranks (section 4.4). Add a **renown** bar; story beats gate the big promotions.
- [ ] **House:** a stash, trophy hall, collar wall and war room.
- [ ] **Businesses** run on the existing mission timers (farm, smithy, tavern, caravans, stone-charging workshop, shipyard share).
- [ ] **Regional prices** per hub with supply and demand; merchants hold limited coin.
- [ ] **Legendary gift-once rule:** an `Item` gets a `giftsRemaining` (1 on drop). Once that hits 0 the item is bound and can only be salvaged into legendary crafting materials.

### Task 7: Online services (Nakama)
Recommended backend: [Nakama](https://heroiclabs.com/docs/nakama/). It's open source and covers accounts, friends, groups, chat, leaderboards, tournaments, a matchmaker, storage and authoritative matches. It has C++ and Unreal clients.
- [ ] Accounts and cloud saves (replacing `SharedPreferences`).
- [ ] **Bands:** move `GuildSystem` server-side (section 4.5).
- [ ] **The marketplace:** player and Band listings, with a fee on each sale (section 4.6).
- [ ] The event calendar, the server Muster, and leaderboards.

### Task 8: Realtime co-op
- [ ] Server-authoritative sessions: hubs of about 50 players, dungeons for 4, raids for 8, Band raids for up to 20, and Scar Delves.

### Task 9: PvP and Band battles
- [ ] Bouts (agreed 1v1), the season tournament, Glory and the Glory shop.
- [ ] Band battles: tower capture and the beast finale (section 4.7).

---

## 4. Specs

### 4.1 Rules that apply everywhere
- **The server decides** loot, trades, quest state, the Muster and PvP results. The client only predicts.
- **Story text and copy:** natural contractions, short lines, no "did not" constructions. Order names never go in front of a person's things ("Sentinel hood" is wrong; use "Watcher's" for Sentinel skill names).

### 4.2 Order variants (framework now, numbers later)
| Shared skill | Templar (Defence) | Warden (Agility) | Sentinel (Intelligence) |
| --- | --- | --- | --- |
| Defensive Ward | Templar's Bastion | The Mesh | Watcher's Veil |
| Charge Weapon | Consecrated Edge | Twin Edge | Seeking Edge |
| Bolt | Javelin | Ricochet | Farsight |
| Mana Sight | Judgement | Tracker's Eye | Foresight |
| Evade | Stand Fast | Shadowstep | Displace |
| Rally | The Wedge | Close the Mesh | Thread Cast |

- Rank 1 is shared; rank 2 turns the skill into its order's version; rank 5 is mastery (scaling doubles, plus a capstone).
- **Dual order:** pick either order's version per skill; one skill is "braided" and carries both passives.
- **Triple order (the Undivided):** every shared skill carries all three passives at 60%; three skills carry them at 100%.
- **PvP:** no normalisation. Power shows (see 4.7 for the power-gap rule).

### 4.3 Mary's test: decision flags
Three trials of three decisions each. Only the two orders the player **doesn't** start with are scored. A trial passes only if all three of its flags are set.

| Flag | Act | Right choice |
| --- | --- | --- |
| `templar_t1` | 1 | Go back for Ennis in the raid |
| `templar_t2` | 2 | Hold the line at the sleepers' tents instead of chasing stolen stores |
| `templar_t3` | 3 | Volunteer yourself for a garrison punishment |
| `warden_t1` | 2 | Keep Mary's letter unopened |
| `warden_t2` | 2 | Keep a freed captive's past secret |
| `warden_t3` | 3 | Give away the credit for a rescue |
| `sentinel_t1` | 1 | Tell Ardan "I don't know" what your collar does |
| `sentinel_t2` | 3 | Answer Mary honestly after vespers |
| `sentinel_t3` | 4 | Report the uncomfortable truth to the council |
| `mary_closed` | any | Set by any Aggressive choice toward Mary. Ends the test |

Results: both trials passed → **triple order**; one → **dual order**; none → a small blessing; `mary_closed` → nothing. Hide it: no quest marker until the garden step (step 3), and steps left undone by the end of their act are lost.

### 4.4 Resistance ranks
| Code rank | Resistance rank | Earned by |
| --- | --- | --- |
| CORPORAL | Unchained | Breaking your own collar |
| SERGEANT | Runner | Freeing your first column |
| LIEUTENANT | Tracker | Contracts and scouting |
| CAPTAIN | Fang | Infiltrating Ashgate |
| MAJOR | Packleader | Breaking the Sea-Chain |
| COLONEL | Banner | Breaking the Hill-Chain |
| GENERAL | Marshal of the Free | The council's vote before the last battle |

### 4.5 Bands (guilds)
| Code title | Band title | Seats | Notes |
| --- | --- | --- | --- |
| LEADER | Banner | 1 | Existing buff, +10% Muster |
| VICE | Second | 2 | Existing buff, raid-night buff |
| **SMITH (new)** | Smith | 1 | **Band forge level = the Smith's smithing skill** |
| RECRUITER | Runner | 3 | Existing buff, new-member XP |
| ADMINISTRATOR | Quartermaster | 2 | Existing buff, sells from the Band's stores |
| WARRIOR | Blade | the rest | Existing buff |

- **Forge level to the best craftable gear** (`EquipmentRank`): 1 Standard, 3 Good, 5 Fine, 7 Epic or Unique, 9 Legendary. Mythical gear come only from raids and events.
- **Pooled stores:** members donate and earn **merit**, a personal currency.
- **Helping newer players:** mentoring XP, Band crafting and gifting, a shared armoury, the "shared lessons" research node, merit for carrying.
- **Inactivity:** a seat passes on after 14 days of inactivity.
- **Leagues:** Bands are ranked in leagues by size and strength.

### 4.6 Marketplace (the Havenmere Exchange)
- Players and Bands (Quartermasters, selling from the Band's stores) list **any resource** and crafted gear for gold. Every sale pays a listing fee.
- Legendary drops can be **gifted once**, then they're bound and can only be salvaged.

### 4.7 PvP and Band battles
- **Bouts:** agreed 1v1 only. You can't fight your own Band. No daily caps: PvP wears gear down faster than PvE, so repairs are the natural cap.
- **Glory:** earned from bouts and the season tournament, spent at the Glory shop.
- **Power-gap rule** (applies to Glory and renown):

| Winner's power vs the loser's | Payout |
| --- | --- |
| Within 10% | 100% |
| 10 to 30% stronger | 50% |
| More than 30% stronger | 10% |
| The weaker player wins | 150% |

- **Band battle:** 2 to 4 Bands, about 15 minutes, 10 to 20 players a side. Held towers score points and ward nearby allies. The centre tower is worth triple.
- **The beast finale:** in the last 3 minutes a beast spawns in the centre tower. The holders are teleported to it; everyone else can reach it on foot.
- **Score** = tower share (0–100) + kill share (0–100) + beast damage share (0–100). Ties go to beast damage, then towers.
- **Individuals** get a personal score from the same three parts, which earns renown.

---

## 5. Don't build yet (waiting on Cameron's decisions)
- The new name for the Hren'dar (keep `HREN_DAR` in code until it's decided).
- Kill or free the Leviathan and the Behemoth (Acts 3 and 4).
- Whether the gap between the prologue and Book 2 is covered by time passing or by a time slip.
- The order variants' exact numbers and capstones.
- The business model (shop or no shop).
- Realtime netcode: it waits until the solo game is fun (plan steps 16 to 18).

## 6. The engine
**Decided (15 Nov 2026): the game stays on this C++ engine.** No Unreal, no Unity: everything built here is the real game. Phones (Android) and PC (Steam) first; iOS and consoles later. The game is full 3D with three camera views ([CAMERA.md](CAMERA.md)). Cutscenes are scripted timelines in the engine, using the game's own models and the player's character. The rendering layer, the desktop layer (SDL3) and an in-engine UI are now on the plan (BUILD_ORDER.md steps 2, 14 and 15).
