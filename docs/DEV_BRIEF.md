# Free Ground: Developer Brief

**For:** whoever is coding *Rifts*. **Updated:** 4 Nov 2026.
**Read this first**, then [BUILD_ORDER.md](BUILD_ORDER.md) (why the tasks run in this order) and [DIRECTION.md](DIRECTION.md) (targets and research). The live project is this repo (`OneDrive/Desktop/Future Foundries/Android apps/Rifts`, branch `master`). An older copy in `AndroidStudioProjects/Rifts` holds the first quest engine, uncommitted; it's being moved here (Task 1).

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

| Area | State | Files |
| --- | --- | --- |
| Quest engine | **In the old copy only.** `QuestTracker.h` there has hubs, field, dungeons, raids, `!`/`?` givers, objectives, radiant quests and saves. This repo still has the old stub `QuestManager`. Moving it is the first part of Task 1 | `QuestTracker.h`, `StoryData.h` |
| Story content | **None here yet.** The old copy's `StoryData.h` holds v1. Task 1 writes v2 straight into this repo | `StoryData.h` (new) |
| World | Each story zone has its own ground (`Settlement::forZone`). The prologue uses the wilds: forest, tundra and swamp, five fight clearings and props per biome. Act 1 is a 200 m steppe with the **Horizon Camp** (the Heart's wagon, the werewolf ring, rings of yurts and hide tents, four lanes, a palisade with a north gate and an east wall that falls in the raid, the cage line, the broker's corner and the Pens), the Arms Wagons ring on the road north-west, and **the den**: a ravine cut into the steppe to the south-west with a stream along it (animated water, reeds on the banks), the freed captives round four fires on the dry floor, and the story's people on named stands (Mother Vell at the head, Ennis by the water). The camp sanctuary (quartermaster, smith, healer, order emissaries) stands at each zone's hub. Pieces are Meshy models built by `tools/settlements/`; `plan.sh` draws a zone's layout from above | `Settlement.h`, `Terrain.*`, `Props.*`, `Camp.h` |
| Combat | Light combo, heavy (hold), dodge, roll, parry window, hit interrupt, root motion. **Whole waves fight at once**, each enemy rushing its nearest strike point. Four movesets (one-handed, greatsword, unarmed, bow). Strength and Dexterity add damage, swing speed and arc | `Renderer.cpp` (`updateEnemyBrain`), `CombatSystem.h`, `Monster.*` |
| Enemies | Enemy cards: per-race baselines, class multipliers and growth per level. Orc foot soldier and captain, lizardman, Frost Troll, Bog Lizardman, the Fallen and Sythael | `EnemyCards.*`, `assets/enemies.json` |
| Magic | Spell tiers (bullet to ultimate) with distinct effects, elements including the combos, off-hand casting and cast combos, a skill web with 135 skills | `SpellSystem.h`, `SpellFx.*`, `MagicSystem.h`, `SkillWebView.kt` |
| Orders | One `Order` per character, chosen in the full character creator (order, origin, look, kit, stats, skills). Order promotion rules and a rank trial | `Character.*`, `OrderSystem.h`, `CharacterCreator.kt` |
| Economy | Shop with rank grades and discounts, loot, forge (create, improve, reroll, socket), metals Iron to Adamantium, armour types | `ShopSystem.h`, `LootSystem.h`, `SmithingSystem.*`, `ArmorSystem.h` |
| Ranks | `MilitaryRank` Corporal to General, with salary and shop discount; mines and timed missions | `ManagementSystem.h` |
| Guilds | Titles with stat buffs, guild level, research nodes | `GuildSystem.h` |
| Reputation | Respect and fear, renown tiers, recognition by the other orders (Stranger to Honoured) | `PersonalitySystem.h`, `Camp.h` |
| Online | **None.** Single-player; saves go to `SharedPreferences` on the phone | `MainActivity.kt` |

**Architecture debt that blocks multiplayer:** game rules (combat, quests, loot, spawning) live inside `Renderer.cpp`, mixed with GL drawing. See task 2.

---

## 3. Build order

Do these in order. Each task lists its acceptance criteria. Don't start a later phase's netcode early: realtime networking waits for the engine decision (see section 6).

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
- [x] Targeting: nearest, with a switch-target button.

**Done when:** 10 or more enemies on screen at 60 fps (the Stage 1 goal).

### Task 4: Combat systems
- [ ] **Weapon charge.** Each weapon gets a charge meter sized by its socketed stones, and each hit spends charge. Refill by cracking a stone (fast, uses it up), by spending your own mana, or at a bench. A stone emptied mid-fight is destroyed. Without charge, hits only stagger Judge-made races and the risen.
- [ ] **Element counter cycle.** Earth beats wind, wind beats water, water beats fire, fire beats earth. Races resist their own Judge's element: Beast Men are wind, Cael'haran earth, Hren'dar fire. Implement this in `Monster::getResistance`.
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

### Task 8: Realtime co-op (after the engine decision)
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

- **Forge level to the best craftable gear** (`EquipmentRank`): 1 Standard, 3 Special Low, 5 Special High, 7 Unique, 9 Legendary I. Legendary II and Godly gear come only from raids and events.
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
- Realtime netcode: it waits on the decision about moving to Unreal.

## 6. The engine decision
The plan is to prototype on Android now and possibly move to Unreal later. Unreal has its own networking, so **don't write realtime netcode in the current engine** until that's decided. Everything up to Task 7 carries over either way.
