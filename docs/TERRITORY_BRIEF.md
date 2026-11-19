# Free Ground: Territory Mode and Live Systems, Build Brief

*For Claude Code, 20 Nov 2026. Approved by Cameron.*
*Design source: "Free Ground: Expansion Plan, Nemesis Arc" and "Free Ground: Coder Brief" (claude.ai docs). This file is the build spec. Where it and those docs disagree, ask Cameron.*

---

## 0. Read this first

### What this is

A solo PvE strategy layer on top of the existing game. Each character runs a campaign against the season villain (season one: **the Broker**) across a world map of 22 territories. You take territories by trading into them, scouting them, finishing quests and winning raid-style battles. The Broker fights back on a timer with five kinds of move.

Around it sit four smaller systems: kill/trial/collar choices with reputation, timed research, economy caps, and a second currency.

### Ground rules

1. **Offline first.** There's no server and there won't be one for a while. Everything here runs on the phone. But every decision a server would own goes through one local authority layer (section 1), so a real server can replace it later without rewriting the systems.
2. **Follow the house style.** The rules headers (`TownSystem.h`, `QuestTracker.h`, `MaryTest.h`) are "data and rules only: no GL, no JNI, no Character". New systems follow that pattern exactly. The owner pays costs and banks results. Kotlin screens only show things and send requests.
3. **Every number lives in one config.** No magic numbers in code. Section 2 has the full list. Values marked **(C)** are Cameron's and are locked. Everything else is a placeholder to tune.
4. **Saves.** Each new system serializes to a string and rides in the existing save, the same way `MapSystem::serialize()` and the `|origin` / `|look` fields do. Older saves must load with empty defaults.
5. **60 fps guard.** As the roadmap says, measure every change with the `PERF:` log on the phone before you keep it. The battle mode is the one most likely to break this.
6. **Canon guard.** No territory, lead or ledger text names anything past reveal layer 3. Never show Sam, Atlantis, Sanctuary or Ashgate itself on the territory map.
7. **Out of scope:** story content for Acts 2–7, Mary's 12-step path, the encyclopedia, seasons 2 and 3, and everything that needs a server (section 10 lists the stubs).

### What already exists (reuse it)

| Need | Existing code | How to use it |
|---|---|---|
| Quests, flags, choices with tone | `QuestTracker.h` (`QuestManager`, flags, `ChoiceTone`), `StoryData.h` | Territory unseating quests are ordinary `Quest`s. Kill/trial/collar is a dialogue choice that sets flags |
| Encounters, dungeons, raids with phases | `StoryDirector.h` (encounters, `Event` queue: REWARD, TRAVEL, ITEM) | Battle mode starts as an encounter. Results come back as events |
| Wave fights | "Quell the Horde", the rank-trial wave mode (`OrderSystem.h` scoring) | The base for battle mode: waves of the Broker's men |
| Player's town | `TownSystem.h` (buildings, `advance()`, `COLLAR_WALL`, `TRADER_HUT`) | Add the research building and trade posts here |
| Research | `GuildSystem.h` (`researchTech`, instant gold purchase) | Change it into timed research with researchers and wages |
| Orders | `OrderSystem.h`, `GameEnums.h` (`Order`) | Order modifiers on kill/trial/collar |
| Crafting | `ForgeCraft.h`, `SmithingSystem.cpp`, `WeaponTempering.h` | The 50-a-day cap hooks in here |
| Shop | `ShopSystem.h`, `Counter.h`, `CounterScreen.kt` | The player's counter is **not** capped |
| Map UI | `MapSystem.h` (fog per zone), `MiniMapView.kt` | Zone fog only. The strategic world map is a **new** screen |

---

## 1. The local authority layer (build first)

One class every system asks before anything is granted. Offline it approves everything that's valid and logs it. Later it becomes a network client.

```cpp
// Authority.h: data and rules only. Offline: decides locally. Later: forwards to the server.
class Authority {
public:
    virtual ~Authority() = default;
    virtual bool grantReward(const RewardRequest&) = 0;      // xp, gold, items, shards
    virtual bool spendCurrency(Currency, int amount, const char* reason) = 0;
    virtual bool recordBattleResult(const BattleResult&) = 0;
    virtual bool requestCraft(int itemCount) = 0;              // enforces the daily craft cap
    virtual bool requestMarketListing() = 0;                   // enforces 4/hour (stubbed: no open market yet)
    virtual int64_t nowSeconds() = 0;                          // ALL real-time timers read this, never the device clock directly
    virtual const GameConfig& config() = 0;
};
class LocalAuthority : public Authority { /* offline implementation + an append-only audit log in the save */ };
```

- Every timer in this brief (shore-up, counterattack warnings, research, wages, villain moves) reads `nowSeconds()`. Offline it's the device clock. Later it's server time. That one seam stops a later rewrite.
- Route the **existing** reward paths through it as well (`StoryDirector` REWARD and ITEM events, shop sales, quest rewards), so nothing grants anything around it.
- **Done when:** a debug line shows the audit log growing as you play, and no code outside `Authority` changes gold, xp, items or shards.

---

## 2. Config

One file: `assets/config/game_config.json`, loaded into `GameConfig` at start. Later the server sends it.

| Key | Value | Meaning |
|---|---|---|
| `roster.cap` | **8 (C)** | Fighters per battle, hired NPCs included |
| `endgame.marshalShare` | **0.80 (C)** | Map share for The Marshal ending |
| `endgame.minFinaleShare` | 0.40 | Map share to unlock the final battle (the Broker escapes) |
| `endgame.cornerShare` | 1.00 | The Broker is cornered |
| `market.listingsPerHour` | **4 (C)** | Open market only. Shop counter uncapped |
| `market.purchaseFlagPerMinute` | **100 (C)** | Flag rate, not a cap |
| `craft.dailyCap` | **50 (C)** | Items crafted or forged per real day |
| `boost.paidArmourSet` | **0.05 (C)** | Season pass armour |
| `boost.bandItemMin` / `Max` | **0.01 / 0.02 (C)** | Per Band hall item |
| `strength.mageWeight` | 3.0 | One mage = three soldiers |
| `strength.soldierWeight` | 1.0 | |
| `territory.shoreUpHours` | 72 | After a win, before the counterattack can land |
| `territory.counterWarningHours` | 12 | Warning before a counterattack battle |
| `territory.intelReportHours` | 6 | How often traders send a report |
| `territory.intelReportsToScout` | 3 | Reports before a trade post can be built |
| `villain.moveIntervalHours` | 48 | How often the Broker moves |
| `villain.moveWeights` | falseLead 25, trueLead 20, bandits 20, sacrifice 10, fork 10, charge 15 | Random pick weights |
| `villain.falseLeadMultiplier` | 1.8 | Real garrison against the reported one |
| `battle.hordePerFighter` | 1.0 | Horde size scales with roster |
| `battle.rewardPerFighter` | 1.0 | Rewards scale with roster |
| `battle.allyLossOnDefeat` | 0.30 | Share of pledged strength lost when you lose a battle |
| `title.againstAllOdds` | 0.05 | Boost while enemy strength is above your threshold |
| `title.fastIntel` | 0.25 | Faster trade-route reports (title name to come; "Ninja" is provisional) |
| `choice.orderSoftening` | 0.5 | Penalty multiplier when the choice fits your order |
| `choice.killBribeResist` / `killPledgePenalty` | 0.10 / 0.10 | |
| `choice.trialGold` / `trialHours` | 500 / 24 | |
| `choice.collarDrainPerCollar` | 0.01 | Strength drain per collar once the player's heart exists |
| `research.slot2BuildingLevel` | 3 | |
| `research.dailyWage` | 200 | Gold per researcher per real day |
| `ngplus.carrySlots` / `goldPerSlot` | 5 / 5000 | |

---

## 3. Territory mode

New files: `TerritorySystem.h` (rules), `TerritoryData.h` (the season-one map), `TerritoryMapScreen.kt` (UI).

### States

```
UNSCOUTED -> INTEL -> SCOUTED -> UNSEATING -> BATTLE_READY -> HELD -> UNDER_COUNTER -> HELD
                                                                         \-> ENEMY (lost)
```

| State | Enter when | The player sees |
|---|---|---|
| `UNSCOUTED` | Start | Name and region only |
| `INTEL` | A trade route reaches it | Trader reports arrive every `intelReportHours`. Before the Tobin reveal flag, some can be false (section 5) |
| `SCOUTED` | A trade post or front company is built there (after `intelReportsToScout` reports) | Full live view: sub-lieutenant, fort location, garrison strength, unseating quests |
| `UNSEATING` | Any unseating quest started | Quest progress |
| `BATTLE_READY` | All unseating quests done | A "Take it" button that schedules the takeover battle |
| `HELD` | Takeover battle won | Shore-up timer (`shoreUpHours`). The player can station hires and spend gold to fortify |
| `UNDER_COUNTER` | The Broker's counterattack is announced | Countdown (`counterWarningHours`), then the battle |
| `ENEMY` | Lost a battle, or strength fell below the threshold | The Broker holds it outright. Re-entering it starts again from `SCOUTED` if your trade post survives, otherwise from `INTEL` |

`contested` is a flag, not a state: both sides have presence. After **any** change to strength, run the threshold check. If the player's effective strength in a contested territory falls below its `threshold`, it flips to `ENEMY`.

### Data per territory

```cpp
struct TerritoryDef {
    std::string id, name, regionId, subLieutenantId;
    Vector3 fortLocation;            // in its story zone, or world-map coords until the zone exists
    float threshold;                 // effective strength needed to hold it
    int baseGarrison;                // "usual garrison" for scouting reports
    std::vector<std::string> unseatQuestIds;
    std::vector<std::string> adjacentIds;
    bool handWritten;                // ★ sub-lieutenant has bespoke content
};
```

Most of these territories sit in zones that aren't built yet (only the Prologue and Act 1 exist). **Don't wait for them.** The world map and every state works from the map screen. Unseating quests can use placeholder quests: kill N, escort, gather, all of which `ObjectiveType` already supports. Real quests replace them as the acts arrive.

### The season-one map (all names provisional)

| # | Region (lieutenant) | Territory | Sub-lieutenant | ★ |
|---|---|---|---|---|
| 1 | Free Cities heartland (Factor Aldous Penhallow) | Havenmere, Exchange Quarter | Clerk-Registrar Osric Dell | ★ |
| 2 | | Havenmere, River Quarter | Alderman Bennet Crale | |
| 3 | | Selvara | Councillor Ysolde Marne | ★ |
| 4 | | Brightwater | Harbour-Reeve Tom Arlow | |
| 5 | | Caldor | Magistrate Linnet Grieve | |
| 6 | Saltreach coast (Captain Isolde Varr) | Saltreach Free Port | Yard-Master Jory Kell | ★ |
| 7 | | The Reef Passage | Mate Corran Pelham | |
| 8 | | Gull's Rest | Quartermaster Nessa Brine | |
| 9 | | The Western Lanes | Captain Harl Teague | |
| 10 | Borderlands (Tithe-Master Corvane Hesk) | The Ferry Crossing | Ferryman Abel Rusk | |
| 11 | | Greyshaft Mine | Pit-Boss Dunmore Vale | ★ |
| 12 | | The Tithe Road | Drover-Captain Ivo Thresh | |
| 13 | | Millbrook Granary | Steward Perrin Coll | |
| 14 | | The Column Camps | Overseer Edda Sayle | |
| 15 | Steppe edge (Red Dagny of the Dust Riders) | The Holding Marches | Wulf Redd | ★ |
| 16 | | The Drover Tracks | Raider Captain Kesh One-Eye | |
| 17 | | The Salt Pan | Tolly Varga | |
| 18 | | The North Downs | Hob Greaves | |
| 19 | Deep's approaches (the Broker, Skarn) | The Anvil Road | Toll-Captain Ralf Mott | |
| 20 | | The Delvers' Tunnels | Tunnel-Boss Grisk | |
| 21 | | The Cinderhithe Quays | Quaymaster Silas Orme | ★ |
| 22 | | The Counting House | Skarn Grey-Hide | final |

Adjacency: chain each region internally in table order, then link regions: heartland–coast (Brightwater–Saltreach), heartland–borderlands (Caldor–Ferry Crossing), borderlands–steppe (Millbrook–Holding Marches), borderlands–Deep (Column Camps–Anvil Road), steppe–Deep (North Downs–Delvers' Tunnels). Cameron will adjust these.

The player starts with intel on the steppe edge (it's next to the den). Everything else starts `UNSCOUTED` and held by the Broker.

### Endgame gates

`heldShare = held territories / 22`, read by the endings later. Expose it with the gates from the config: final battle unlocks at `minFinaleShare`, The Marshal at `marshalShare` **(C)**, and the Broker is cornered at 100%. Endings aren't built yet, so expose the share and the flags only.

### Done when
- The map shows all 22 territories with state, owner and the strength bars.
- On the phone, one territory can go from `UNSCOUTED` to `HELD` and survive a counterattack, using placeholder quests and a debug "skip timer" button.
- Save, quit and reload keeps every state and timer.

---

## 4. Strength counters

Part of `TerritorySystem`.

- Two world counters, always on the map screen: **player** and **Broker**. Each shows raw bodies **and** effective strength.
  - `effective = soldiers * soldierWeight + mages * mageWeight`.
  - The Broker always has more bodies. The player usually wins on effective strength per body.
- Sources of player strength: freed captives and pledges from story flags, hired NPCs, stationed garrisons, and later Band pledges (stubbed).
- Each territory also has a local strength for each side. The threshold check uses the local numbers.
- Battle losses change both counters straight away (from `BattleResult`).
- Collar drain (section 7) cuts player effective strength by `collarDrainPerCollar` per collar once the `player_heart` flag is set.

**Done when:** losing troops in a battle visibly drops the bar, and dropping below a contested territory's threshold flips it to `ENEMY`.

---

## 5. The Broker's moves (villain scheduler)

New file: `VillainDirector.h`. It's data-driven so seasons 2 and 3 can swap the villain and the move set.

Every `moveIntervalHours` (read from `Authority::nowSeconds()`, with catch-up if the game was closed: apply each missed move in order, up to a cap of 3), the Broker picks one move by `moveWeights`. Targets are weighted toward the player's **weakest** (lowest local strength margin) or **most profitable** (most trade income) territories.

| Move | What happens | The player sees | Resolution |
|---|---|---|---|
| **True lead** | Real intel: a fort is lightly held for a window | A lead card with a scouting report | Strike in the window at the reported strength. Winning fast grants the fast-intel title |
| **False lead** | Same card, but the real garrison is `reported × falseLeadMultiplier` | Identical card. The player can't tell | Strike with too little: you lose `allyLossOnDefeat`, counters drop, and the territory can flip. Win anyway: **Against All Odds** title |
| **Paid bandits** | One of the player's trade routes is cut. That territory's intel stops | A bandit quest on that route | Clearing it restores the route and reveals "paid by the Broker" (ledger text, plus a local support drop for him) |
| **The sacrifice** | Solid intel lets the player remove a weak sub-lieutenant. At the same moment the Broker takes a foothold in a far territory (2+ steps from the target) | The quest succeeds, then the map shows the new foothold | Both happen. That's the point |
| **The fork** | Intel: a contingent left territory A for B, which borders one of the player's territories (C) | Choice: **attack A**, **reinforce C**, or **split** (needs enough roster for two battles; with NPC-only rosters that means hires) | Attack A: C is attacked at once. Reinforce C: A's window closes |
| **The charge** | No trick: a straight counterattack on a held territory | `UNDER_COUNTER` with a warning timer | A normal defence battle |

### Scouting report (on every lead)

Two numbers: **usual garrison** (`baseGarrison`) and **reported garrison**. If the player's local effective strength is below the usual garrison, show a skull and crossbones. At the reported number they'd have a chance. The game never says which leads are false.

### Tobin

Until the story flag `tobin_revealed` is set, false leads can arrive as "intel from our man inside". After it's set, false leads still happen but never carry that label. The flag comes from story content later. For now it's a debug toggle.

### Titles

`TitleSystem.h`: titles are account-wide (section 8). Titles in this build: **Against All Odds** (`title.againstAllOdds`) and the fast-intel title (`title.fastIntel`, name to come). Both are also stored for the Band, stubbed for now.

**Done when:** with a debug fast-forward, each of the six moves fires on the phone, shows its card, and resolves as in the table, and a closed-and-reopened game catches up on missed moves.

---

## 6. Battle mode (takeover and counterattack)

Build it from the **Quell the Horde** wave mode, not from scratch. **This is the biggest piece and the highest risk.** Measure performance at every step.

- **Raid-style.** A scheduled battle has a start time. When it starts, the player is taken to a separate battlefield instance (reuse the arena or ground setup that Quell the Horde uses).
- **Roster up to 8 (C), hires included.** Slot 1 is the player. The rest are hired NPCs now, Band mates later (stub: `PledgedFighter` built from a saved character snapshot, used for testing).
- **Allies need new AI.** Today the AI only knows enemy squads that surround the player. Allies need: follow the player, pick the nearest enemy, attack, and take hits. Reuse the ring-slot logic, with the enemy squad as the target.
- **Hordes scale:** `waves × hordePerFighter × rosterSize`. **Rewards scale:** `rewardPerFighter × rosterSize`, granted through `Authority::grantReward`.
- **The result** goes to `Authority::recordBattleResult`, which updates both counters, the territory state and titles.
- **Defeat:** lose `allyLossOnDefeat` of the pledged strength in that territory, then run the threshold check.
- **Band split:** design for two battles at once in the data model (`BattleResult` carries a battle id), but solo players can't start a second battle until the first ends. Real splits wait for Bands.
- **Performance target:** 8 fighters plus the live horde at a locked 60 fps on the test phone. If it can't hold, cap live enemies on screen and spawn in waves. Never drop the roster cap.

**Done when:** a takeover battle with the player and 7 hires plays at 60 fps on the phone, rewards scale with roster size, and a loss drops the counters and can flip the territory.

---

## 7. Kill, trial or collar

After every boss fight and every territory takeover, the player chooses the defeated enemy's fate. It's built on the existing dialogue choice system and stored as per-character state that later feeds the endings.

| Choice | Reputation | Effect |
|---|---|---|
| **Kill** | `feared += 1` | Held territories resist bribes (+`killBribeResist`). Pledges come slower (−`killPledgePenalty`) |
| **Trial** | `just += 1` | Costs `trialGold` and `trialHours` before it resolves. Raises Free Cities trust |
| **Collar** | `likeHim += 1` | The enemy works for you (adds strength or income). Their name goes on the `COLLAR_WALL` building. `collarCount += 1` |

Order rules (the player's starting order plus any taught by Mary, from `MaryTest::taught`):
- **The matching choice is softened** by `orderSoftening`: Templar on kill (smaller pledge penalty), Sentinel on trial (lower cost and time), Warden on the quiet release (smaller chance it comes back on them).
- **A fourth option for each order held:** Templar "Stand guard", Warden "Let them go", Sentinel "Expose them". Effects are placeholders for now: guard = protects local support, release = an `ex_enemy_<id>` flag for later stories, expose = drops the Broker's support in that region.
- **Collar is never softened.**
- **After the `player_heart` flag** (Act 4 story, debug toggle for now), each collar drains player strength by `collarDrainPerCollar`.
- **Store** `feared`, `just`, `likeHim`, `collarCount` and the name list on the collar wall, per character, in the save.

**Done when:** each choice shows up on the counters and the collar wall, and order softening visibly changes the cost.

---

## 8. Research

Turn `GuildSystem`'s instant purchase into timed research. Solo first, in the player's town. The Band version waits for the server.

- **Three trees:** Forge (the Collar-Smith), Casting (Ennis), The network (Tamsin). Node contents are placeholders, except that the network tree should hold faster intel, cheaper trade posts and stronger shore-up.
- **Cost:** gold plus real time. No salvage.
- **New town building `RESEARCH_HALL`** in `TownSystem` (add it to `BuildingType`).
- **Slots:** 1 to start. 2 when `RESEARCH_HALL` reaches `slot2BuildingLevel`. Slot 3 is a permanent unlock (`slot3Unlocked` flag). It's sold later for real money or Creation Shards. For now it's a debug toggle.
- **Wages:** each researcher costs `dailyWage` per real day. Paying is a tap at the hall. If a day is missed, that researcher **pauses**. Progress is never lost. Paying resumes it.

**Done when:** research runs across a closed app, pauses on a missed wage, and resumes when paid.

---

## 9. Economy, currencies, alts

### Caps
- **Crafting and forging: 50 items per real day (C).** Enforce it in `Authority::requestCraft`, called from the forge and smithing paths. Show "The forge is cold until tomorrow" when the cap is hit.
- **Open market: 4 listings an hour (C).** There's no open market offline, so implement the rule in `Authority` with a unit test. The shop counter is never capped.
- **Purchase-rate flag at about 100 a minute (C):** log it only.

### Currencies
- Add `Currency { GOLD, CREATION_SHARDS }`. Shards are a balance on the account with no source yet beyond debug grants. The real-money store waits for the server.

### Characters and New Game Plus (data model now, full flow later)
- Split the save into **account** data (cosmetics, titles, forge level, Band seat stub, shards) and **character** data (everything else).
- Several character slots per account. Only one is active.
- Creating an alt: choose up to `carrySlots` items from an existing character. A full armour set counts as one slot. Gold counts as one slot, capped at `goldPerSlot`. Carried gear scales to the new level and grows back with it (add `scaledToLevel` to `Item`).
- PvE progress (story flags, quests, territories, Mary's flags, research) always starts fresh.

**Done when:** two characters on one install keep separate progress, share titles and forge level, and an alt starts with exactly its five carried slots.

---

## 10. Stubs only (needs a server; don't build yet)

Make an interface and a fake for each, so the systems above compile and can be tested:

- `BandService`: members, pledges, AFK pledged fighters, the Band research hall, splitting into two battles. Fake: three NPC "mates".
- `MarketService`: the open market. Fake: rejects everything.
- `StoreService`: real-money purchases, the season pass. Fake: debug grants.
- `IntegrityService`: anti-bot and Play Integrity. Fake: always clean, but log what it would flag (input timing, repeated routes, long sessions).
- `LeaderboardService`: fake, local only.

---

## 11. Build order and how to check in

Work top to bottom. Commit at the end of each step, with a short line in `ROADMAP.md`. Each step ends with a phone test and a `PERF:` reading.

| Step | Work | Rough size |
|---|---|---|
| 1 | `Authority` + `LocalAuthority` + `GameConfig`, and route existing rewards through it | 0.5–1 day |
| 2 | Account/character save split (section 9). Do it early, because everything after writes to the save | 1–2 days |
| 3 | `TerritorySystem` + `TerritoryData` + strength counters + map screen | 3–5 days |
| 4 | `VillainDirector`: the six moves, scouting reports, titles | 2–3 days |
| 5 | Battle mode on Quell the Horde, with ally AI | 4–7 days |
| 6 | Kill/trial/collar, collar wall, order rules | 1.5–2.5 days |
| 7 | Research hall, slots, wages | 1.5–2 days |
| 8 | Craft cap, currencies, alts and New Game Plus | 2–3 days |
| 9 | Stubs (section 10) | 0.5 day |

**Start today with steps 1 and 2.** Step 3 can start once the save split is in.

### Debug panel (add it in step 1, extend it each step)

Fast-forward time (1 h, 1 day), set flags (`tobin_revealed`, `player_heart`, `slot3Unlocked`), fire a specific villain move, grant gold or shards, flip a territory's state, and dump every system's state to logcat, the same way `MaryTest::debugLine` does.

### Ask Cameron before

- Changing any **(C)** value.
- Showing any story text (lead cards, ledger lines, sub-lieutenant dialogue) beyond placeholders. Story text needs his sign-off.
- Anything that would change the existing Prologue or Act 1 quest flow.
