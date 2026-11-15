# Rifts: Direction

Why games like Rifts succeed or fail, which systems work best and worst, and the yardsticks every system is judged by. Updated 2026-11-15.

**The plan itself lives elsewhere:**
- [DEV_BRIEF.md](DEV_BRIEF.md): the task list, specs and what's in the code.
- [BUILD_ORDER.md](BUILD_ORDER.md): the order of the work and why.
- [CAMERA.md](CAMERA.md): the three camera views and the graphics presets.
- The design docs (Claude Docs): [Story Bible v2: The Collar](https://claude.ai/artifact/EjQickpGdxuQnoKWXKRFLy), [Systems Design](https://claude.ai/artifact/YFQ6qxvaxuPkyM1D3t8ncN), [Multiplayer Design](https://claude.ai/artifact/G8cqf65tVJUTehJfpi5iXE).

This file is the research behind those choices, and the targets they're measured against.

---

## 1. Where Rifts stands

**Strong already**
- **Systems:** three orders, a classless skill web, forging up to Adamantium with a strike minigame, mining, renown, enemy cards, 13 weapon kinds with their fighting styles.
- **Technical base:** GPU skinning, modular gear, a sun shadow map, rules split from drawing (`Simulation`). The prologue holds 60 fps; Eden doesn't yet (the den about 45, the steppe by the camp about 34).
- **Combat idea:** enemies rush the nearest strike point, so the swing arc and positioning are the skill.
- **Story:** Story Bible v2 gives the game a spine (the collar, the two chains, the Muster), a cast, five acts and four endings, all tied to the novel.

**Thin or missing**
- **Core loop:** the prologue and Act 1 play as a quest chain with 19 side quests, mining and the forge. There's no repeatable activity after the Pens yet (slave-camp liberation and rift runs are on the plan).
- **Combat feel:** no hit-stop, no enemy roles, thin telegraphs (plan step 5).
- **Balance:** placeholder numbers. The test boosts are off for the demo.
- **Outside eyes:** nobody but you has played it.

---

## 2. Why games like this succeed

| Reason | Who proves it | What it means for Rifts |
|---|---|---|
| **Combat that feels good.** Hit-stop, crisp impacts, readable wind-ups, input that never feels late | Grimvalor (4.8★, premium), Shadow Fight 3, Diablo Immortal's combat | Decides more than any other system. Thin content is forgiven in a game that feels great, never the reverse |
| **Build expression.** Two level-30 players play differently | Path of Exile, Grim Dawn, Diablo II | The classless web, order variants and Mary's dual and triple orders are exactly this |
| **Loot that changes behaviour.** A legendary that makes your dodge leave fire is remembered | Diablo III legendaries, PoE uniques, Hades boons | Forged legendaries and gift-once drops need *effects*, not just numbers |
| **Always a next goal in sight** | Diablo, Monster Hunter | The Systems Design's three threads (power, place, people) do this. Keep the next one visible on the HUD |
| **Sessions that fit a phone** | Archero, Vampire Survivors, Eternium | The daily loop's 15–20 minute lap and 10–15 minute contracts fit |
| **Fairness.** No pay-to-win, energy timers or paywalls | Grimvalor (no IAP), Eternium ("never pay to win") | Wins a small team goodwill and reviews |
| **A world with a voice** | Hollow Knight, The Witcher | The novel and v2's cast are an asset most indie ARPGs don't have |
| **Runs on ordinary phones** | Every well-rated premium port | Keep 60 fps, and test on a cheaper phone too |

## 3. Why they fail

| Failure | Example | Risk for Rifts |
|---|---|---|
| **Pay-to-win and paywalls.** Over a third of Korean RPG players who quit name pushy purchases ([report](https://gameindustrylibrary.com/documents/and-great-games-report-unknown-time-unknown-time-2025)); churn spikes at monetization walls ([Playio](https://blog.playio.co/game-churn-trends-2026)) | Diablo Immortal, Undecember | Low, if the business model (still open) avoids paid power. The marketplace fee is a sink, not a wall |
| **A content treadmill the team can't feed.** Events, seasons, a calendar that needs new content | Countless shutdowns within a year | **High once Tasks 7–9 land.** The build order guards it: Tasks 0–6 are a complete single-player game first. Keep events built from existing content (contracts, raids on hard settings) |
| **Repetition** | Most wave-only mobile ARPGs | High today, falling as the quest loop arrives |
| **Number inflation** | Late Diablo III, idle RPGs | Medium. Enemy cards help; set the time-to-kill spine in section 5 before numbers drift |
| **Choice overload.** Many currencies, menus and systems at once | MMORPG ports | **High.** The design adds charge, stones, salvage, grain, merit, Glory, businesses, a house and a card game. Unlock them act by act, as the Systems Design's pacing table does |
| **Trap builds** | Early PoE | Medium. Classless needs a cheap early respec |
| **Bad touch controls** | Many console ports | Medium. Only tested by you so far |
| **Online without the players.** Empty hubs and unfilled raids feel dead | Many small MMOs | **High for Tasks 8–9.** Raids need companion parties as a fallback so the game works at any population |
| **Scope creep.** It never ships | Most solo RPGs | **The biggest risk.** The design now spans an MMO-lite. Ship the prologue and Act 1 well first |
| **No identity** | Most of the Play Store | Low because of the book. The name is a separate concern (section 6) |

## 4. Best and worst systems, by area

| Area | Best | Worst | Rifts aim |
|---|---|---|---|
| **Combat** | Telegraph, commit, impact; hit-stop 40–80 ms; dodge and parry rewarded | Face-tanking; particle soup | Crowd plus arc, plus charge and the element cycle (Task 4). Add hit-stop and enemy roles |
| **Enemies** | Each type asks a different question | Same rush with bigger health | The Systems Design's families do this: Caelharan ranged lines and glamour, Hren'dar plating, the risen getting up |
| **Progression** | Classless with soft identity; cheap early respec | Locked classes, no respec | Classless web plus order variants; add a respec |
| **Loot** | Fewer, better drops with effects; a forge for targets | Grey junk showers | Forge exists; gift-once legendaries (Task 6) |
| **Crafting** | Turns bad luck into a goal | Fifteen materials and a timer | Keep materials few |
| **Endgame** | Scaling runs with modifiers and a reason to push | A raid that needs friends online | Contracts and raids on hard settings, the Holding grown to Free Ground |
| **Story** | Short, well-written beats; lore found, not read | Walls of text | v2's scene rules already say this |
| **Session** | A lap that ends with a payout; stop anywhere | Hour-long dungeons without a save | The daily loop |
| **Money** | Premium, or a demo plus one unlock; cosmetics on top | Energy, gacha, VIP, paid power | Open (brief section 5) |
| **Onboarding** | Fighting within 60 seconds; systems unlock one at a time | Every menu open at level 1 | The prologue is the tutorial; the creator needs a quick start |

## 5. Targets

First guesses, to tune by playtest.

**Feel and performance**
- 60 fps on your phone **and** on a mid-range phone about three years old; no throttling in a 20-minute session.
- Input to visible reaction under 100 ms; hit-stop of 40–80 ms on every connected blow.
- 10 or more enemies on screen at 60 fps (Task 3's bar; the live game fights whole waves at once, but a 10-enemy wave hasn't been measured yet).

**Time to kill (at the player's own level)**
- Foot soldier: 2–3 hits of a light combo. Elite: 8–12 hits. Dungeon boss: 60–90 seconds. Raid boss: 3–5 minutes over its phases.
- Player death from a foot soldier: about 8–10 unanswered hits. From a boss: 3–4 big, telegraphed hits.
- A greatsword kills about 1.5–2× faster per second of swinging than a sword, and pays for it in speed and openings.

**Pacing (test boosts off; levels from the Story Bible)**
- First fight within 60 seconds of opening the app (the silo gantry).
- Prologue (levels 1–3): about 30–45 minutes. Act 1 (3–10): about 4–6 hours.
- Each later act: about 6–10 hours. Level 40 and the last battle: about 40–50 hours.

**Session and retention**
- One lap of the daily loop: 15–20 minutes. A contract: 10–15 minutes.
- Benchmarks for a good game in this genre: about 40% back the next day, 15% after a week, 5% or more after a month.

## 6. Platforms, the engine and the name

**Platforms (Cameron, 2026-11-15).** Phones (Android) and PC (Steam) first; Steam Deck comes with the PC build. iOS and consoles later.

**The engine (Cameron, 2026-11-15): no Unreal, no Unity.** The game stays on its own C++ engine, so everything built here is the real game, not a template. The three items that were parked while Unreal was the plan are now on [BUILD_ORDER.md](BUILD_ORDER.md):
1. **A rendering layer** (bgfx or Diligent) between the game and its GLES3 calls: step 2. It brings Vulkan and D3D12 on PC, and Metal later for iOS.
2. **A desktop platform layer** (SDL3) for windows, keyboard, mouse, controller, files and audio: step 14.
3. **An in-engine UI** to replace the Android Kotlin menus and HUD: step 15.

The game is full 3D (the 2.5D sprite direction is retired), with three camera views the player picks ([CAMERA.md](CAMERA.md)). Cutscenes are scripted timelines in the engine, using the game's own models and the player's own character, not video.

**The name.** "Rifts" is a long-running tabletop RPG from Palladium Books, with its own video games, and Greater Rifts are a well-known Diablo III system. "Free Ground" (the design docs' title) may be the safer store name. Check before building store pages.

Sources: [Newzoo-derived report via Game Industry Library](https://gameindustrylibrary.com/documents/and-great-games-report-unknown-time-unknown-time-2025), [Playio churn trends 2026](https://blog.playio.co/game-churn-trends-2026), [ZBD developer retention survey 2026](https://zbdpay.com/blog/mobile-game-retention-in-2026-4-key-insights-from-developers), [Grimvalor on the App Store](https://apps.apple.com/app/id1369179088), [Stately Play on Grimvalor](https://statelyplay.com/2018/09/27/gorgeous-action-rpg-grimvalor-set-to-debut-on-ios-october-10th), [Eternium estimates (Marlvel)](https://marlvel.ai/apps/eternium). The retention benchmarks are industry rules of thumb, not figures from these sources.
