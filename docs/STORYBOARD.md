# Free Ground: Storyboard, Cast and Dialogue

*Version 2, 21 Nov 2026. Version 1 was 20 Nov. Built from:*
- *the newest book canon: Canon Changes 14, 15 and 16 Nov 2026 (the Arc 3 work), the Arc 3 chat, the Lore Bible Earth (§10g, the free cities) and Magic System Canon V2;*
- *the game docs: the Expansion Plan (20 Nov), Story Bible v2 (rev 82), Systems Design ("Living in Eden"), the Races of Eden sheet, the Canon Register, TERRITORY_BRIEF.md;*
- *the story docs written on 20 Nov, now in `docs/story/`;*
- *the live `StoryData.h` (20 Nov 2026).*

*Where the game's Story Bible is older than the book canon, the book canon wins. Where the story docs disagree with each other, section 3 says which version stands.*

This is the master script for the game. Open it first in any session that writes scenes, barks or quest text. It covers:

1. How to use this doc (tags, voice rules)
2. The cast list, with voices
3. The storyboard, act by act, with every scene's dialogue
4. Free-play dialogue (guilds, the counter, villages, PvP notices)
5. Fixes the code needs and open questions

### The story docs (`docs/story/`)

This file is the spine. The detail lives in these, and each one says where it hooks in here.

| File | What's in it |
|---|---|
| `EXPANSION_PLAN.md` | The seven-act structure, level cap 60, the Broker and Skarn by act, territory mode, seasons, kill/trial/collar, Mary's twelve-step path, the player's heart, the rebuilt endings |
| `BROKER_AND_SKARN.md` | The fifteen nemesis scenes, with dialogue. Approved 20 Nov |
| `COMPANIONS.md` | Quest lines for Haska, Tarrow, Ennis, Grell, Rewi (and the missing section), Harrow, Marra and Hale |
| `ROMANCES.md` | Nine optional romances, open to any player |
| `SIDE_QUESTS_ACTS_2_TO_5.md` | About forty side quests (the old Acts 2 to 5) |
| `CAMP_BANTER.md` | Companion exchanges at the fire, choice reactions, idle barks |
| `NPC_CHATTER.md` | Overheard NPC talk and the everyday lines NPCs say to the player |
| `../TERRITORY_BRIEF.md` | The coder's build brief for territory mode and the live systems |

### What changed in version 2

- **Seven acts, not five.** Two new acts slot in before the end: Act 5, the Lowmarch, and Act 6, the Steppe. The old Act 5 (the Anvil) is now **Act 7**. Level cap 60.
- **The Broker is the nemesis,** with Skarn as his fist and Tobin as his leak. His scenes are woven into every act below.
- **Names settled:** the collar-smith is **Harrow**, the bear is **Ommun**, the missing section members are **Sione Latu** and **Jess Moran**. **Tarrow** (Haska's nephew) is new.
- **Mary's test** is now a twelve-step path that opens in the prologue and ends in a dungeon (A-Mary below).
- **Kill, trial or collar** after every boss and signature quest.
- **The player's heart:** a counter-heart built in Act 4, and a two-part last choice.
- **Hermes stays on Earth.** He never appears in Eden.
- **Regal Beasts can choose to carry someone.** Never by force.

---

## 1. How to use this doc

### Tags on every line or scene

| Tag | Meaning |
|---|---|
| **[IN GAME]** | Already in `StoryData.h`, taken from the Story Bible. Locked: change only with Cameron's sign-off. |
| **[IN GAME · DRAFT]** | In `StoryData.h`, marked `// DRAFT` by the coder. Can be rewritten. |
| **[NEW]** | Written for this doc. Not in the game yet. Needs Cameron's approval. |
| **[OPEN]** | Depends on an open canon question (see section 5). |

Scene IDs match quest IDs in `StoryData.h` where a quest exists (`a1_raid`). New scenes get new IDs in the same style (`a2_rewi`).

### The rules for every line

These come from Cameron's prose rules and the project instructions. Check every new line against them.

- **Plain English.** Let the scene carry the weight. No speeches that sound like a trailer.
- **Contractions.** "Don't", "can't", "it's". Never "do not" in speech unless the character is formal on purpose (Ironblood stewards, the Cael'haran).
- **Say it once.** No echo fragments ("Food. Real food."), no stacked "and … and … and", no repeating a word for effect.
- **No foreboding or hindsight.** Nobody narrates what will matter later.
- **Humour where it fits:** right before tension, right after a survival release, or in quiet moments. Never during a death, a reveal or a sacred moment unless it's grief speaking.
- **Gear:** describe it precisely once in narration, then characters call it plainly ("thanks for the gear").
- **Canon guards:**
  - Only mana kills rift creatures. Ordinary rounds spark off. Charged rounds are mana-steel cores in a ward jacket. Never jade.
  - The Ironblood wear **armbands**, not collars. Collars are for humans.
  - The player never learns more than reveal layer 3: never who Nate is, never who Hephaestus is. Mary never names the man who sent her.
  - The books own their viewpoints. Rook and Gabriel can talk to the player. Nate, Selena, Adam, Richard and Ileth are seen but barely speak to the player.
  - **Sam:** everyone believes he's dead. He's actually alive in Atlantis, by the Riven Lake, and the reveal comes late in the book series. The game must never show him or hint that he lives. He's present only in Rook's grief.
  - No game event changes a book outcome. It can only explain one.
  - **Earth politics:** adults in the free city call the neighbouring power "the collective", never "the bloc" (Arc 4 canon). The intake vans belong to the Meridian Trust; its seal is a ring of gold leaves inside a blue circle.
  - **The cohort** is the unit called **Bastion**. By the time it reaches Eden it has broken away from Vigil (over keeping Ileth) and works on its own. Ileth is with them: the Caelis heiress who earned a soul and defected.
  - **Hermes stays on Earth.** He appears only in the prologue.
  - **Regal Beasts are never ridden by force.** A beast may choose to carry someone it trusts (Tarrow, COMPANIONS.md). There's no "mount up" button for him.
- **Game rules that shape scenes:**
  - **The Broker never fights.** His scenes are talk, notes and escapes. Skarn does his fighting.
  - **Skarn scales to the player.** Every fight with him should feel close.
  - **Kill, trial or collar** is offered after every boss and signature quest. Companions react (CAMP_BANTER.md). Mary counts every collar.
  - **Reversals:** some wins were the Broker's plan. The quest log marks the win first; the cost lands one scene later.

### Cutscene format

Cutscenes run in engine on the timeline player. Each storyboard scene lists:
- **Where:** the location.
- **Camera:** the key shots, in order. Short.
- **Play:** what the player does, if anything.
- **Lines:** the dialogue, as `Speaker: line`. Narration lines (on-screen text in second person) are marked `>`.

---

## 2. The cast

### The section (Earth)

| Character | Who | Voice | First seen | Where they end up |
|---|---|---|---|---|
| **The player ("Farmer")** | Levy private from a grain farm. Male or female, custom face. | Chosen through dialogue tone (Friendly, Aggressive, Apathetic). Short answers. Practical. | Prologue | Marshal of the Free, or home (endings) |
| **Sgt. Mika Rewi** | Section sergeant. | Clipped, dry, protective. Turns orders into compliments ("See? Useful."). His line: "Nobody gets left over there." | Prologue | Lost in the collapse. Found in Act 2 in a tribute-city mine |
| **Pvt. Corin Hale** | The joker. Grew up above a laundromat. | Jokes when he's scared. Keeps the player going. Never gives up on a bit. | Prologue | Sold to the Deep in Act 1. At an anvil in Act 2. Rises in Act 4 |
| **Sister Mary Magdalene** | Vigil provisions clerk at the grain depot. Once guardian of the Saint Bartholomew's children. Trained before the three orders had names. Plain habit, sleeves rolled; a little younger than fifty (art baseline). | Quiet, kind, very few words. Says goodnight. Never explains. Her odd details are shown, never pointed out. **She counts things twice** (the book: she counted the birthday candles twice so nobody got two). | Prologue | Stays in Eden. "There are still collars." |
| **Pvt. Sione Latu** | The section's quiet rugby forward. | Few words, all of them kind. Feeds people. | Prologue (background) | Collared on the Saltreach docks under a false name. Found in Acts 2–3 (Rewi's line) |
| **L/Cpl. Jess Moran** | Radio operator who never shuts up. | Fast, chatty, practical. | Prologue (background) | Taken by Varr's smugglers to build signals. Found in Acts 3–4 (Rewi's line) |
| **Hermes** | A Warden. Book character: Rook's teacher at Prime. In the free cities the Wardens answer rifts from the shadows (Earth bible, proposed). | Humour from age, competence and precision. Dry without being silly. Never clowns through grief. "Please don't salute." | Prologue | **Stays on Earth.** Never appears in Eden. His promise to find them goes unkept, and nobody in Eden mentions him |

### Act 1: the steppe

| Character | Who | Voice | Model notes |
|---|---|---|---|
| **Haska** | Regal dire wolf. Grey, darker saddle, notched left ear. Vouches for the player. Companion from Act 1. | Warm, blunt, teasing. Gallows humour. "The pay is terrible." | Four-legged rig. Concept: `Regal_haska4.jpg` |
| **Ardan** | Regal lion. Near-black ash-streaked mane, claw scars across the nose. The council's sceptic. | Suspicious, terse, fair. Praise comes as one grudging word: "Hm. Good." | Four-legged. `Regal_ardan4.jpg` |
| **Mother Vell** | Regal elephant, eldest of the Council. One tusk broken short and capped in silver, faded blue shawl knotted with tokens. | Slow, final. Calls the player "child". Remembers everything word for word. | Four-legged. `Regal_vell4.jpg` |
| **Ommun** (the bear) | Dark brown, pale spear scar on the chest. Doesn't give his name until the night before the last battle (side quest "The Bear's Name"); until then the UI calls him "the bear". | Says almost nothing. Pulls doors off cages. | Four-legged. `Regal_bear4.jpg` |
| **Tarrow** | Young dire wolf, Haska's sister's son. Wild, proud, rude and curious. The player's beast companion, and later his own choice of mount (COMPANIONS.md). | Short, blunt, a teenager's questions. "I could hunt. I'm not going to. But I could." | Four-legged, dire-wolf rig, younger and leaner than Haska |
| **Ennis Marlow** | Tribute mage from Frostharbour, twenty years collared. The player's teacher. | Gentle, worn, exact. Short sentences. Touches his collar when he's thinking. | Human, old, ring of scar under the collar |
| **Harrow, the Collar-Smith** | Ironblood smith. Old, grey-bearded, forearms scarred white, tool roll across the chest. Armbands worn so long the skin has grown round them. The UI calls him "the Collar-Smith" until he gives his name at the end of Act 1. | Plain craftsman's talk. Guilty and dignified. Built one weakness into every collar on purpose. | Ironblood male |
| **Tamsin** | Freed captive from a drover family. Makes salve from steppe sage. Later the network researcher. Romance option. | Practical, frightened, kind. Grows into someone who reads maps better than anyone. | Eden human |
| **The Broker** | **The nemesis.** Barzuel's buyer of people. Fine coat too warm for the steppe, rings, a tally board. Secret: Elias Venn, an Earth intake child who fell through to Eden and was sold. Never fights; escapes every act until the end. | Polite, bored, exact. People are stock, war is chess. Never raises his voice. | Eden-dressed human, late thirties |
| **Skarn Grey-Hide** | The Broker's lead bodyguard and the player's fighting rival. 2.7 m, mantle of stitched grey hides, one ear gone, war axe. Beats the player in Act 1, takes their carbine, escapes the Pens, and comes back stronger each act. | Cruel and pleased with himself. "I like it when they come back." | Werewolf, named. Gains Ironblood plate in Act 2 |
| **The Collar-Master** | Orc elite guarding the arms wagons. Dungeon boss. | Barks, no real lines. | Orc elite |
| **The Red-Crest Lieutenant** | Lizardman boss at Silo Seven. Red crest, belt of tally knots. | No lines. | Lizardman captain |
| **Old Scar, Spotted Grin** | Side-quest elites: a werewolf who hunts escapees, a Bouda tracker. | No lines. | Werewolf elite, Bouda elite |

### Act 2: the Deep

| Character | Who | Voice | Model notes |
|---|---|---|---|
| **Marra Quell** | Water healer who ran from the tithe. Companion from Act 2. | Brisk, unsentimental, funny when tired. Heals while scolding. | Eden human, tribute mage who escaped (collar scar, no collar) |
| **Grell** | Starving werewolf deserter. Thin, mangy, sold his furs for food, no weapon. Companion from Act 2. Can earn a soul. | Hungry, honest, odd. Takes everything literally. Comic without trying to be. | Werewolf, named |
| **Overseer Vharn** | Barzuel's steward in Ashgate. Act 2 boss. **[OPEN] which steward** (proposal: Steward of Trade). Taller than most Ironblood, polished bronze robes over his armbands. | Formal, calm, sure he's right. Believes the bands keep order. | Ironblood male |
| **Ironblood gate-wardens** | Shieldwardens with halberds at Ashgate and Cinderhithe. | Formal. Recite rules. | Ironblood |
| **The Havenmere Exchange clerk** | **[NEW]** Who signs the player's house deed. | Brisk. | Eden human |
| **Tobin** | Freed captive who confesses he once informed for the garrison. He's still informing, for the Broker, who feeds the resistance through him. Revealed in Act 4. | Nervous, grateful, eager to help. | Eden human |
| **The Broker's lieutenants** | Factor Aldous Penhallow (Free Cities, the merchant), Captain Isolde Varr (coast, smuggler, romance option), Tithe-Master Corvane Hesk (borderlands), Red Dagny of the Dust Riders (steppe edge). Each holds a territory region. | Penhallow warm and generous with his name on nothing; Varr sharp and funny; Hesk counts heads; Dagny loud and in it for coin | See EXPANSION_PLAN.md 7a |
| **Romance characters** | Marra, Hale, Tamsin, Isolde, Kera Vosk, Saelen, Osric Lane, Hob Tarrant, Wren. | See ROMANCES.md | |

### Acts 3 to 7

| Character | Who | Voice |
|---|---|---|
| **A chain-warden** | Ironblood keeper of the sea-chain. Drowned Forge boss. Salt-stained bronze helm, chain wrapped round the arms. | Few words. Banded. |
| **The Leviathan** | Primordial sea beast, bound and drained by the sea-chain. | No speech. Sound and movement only. |
| **The Bronze Giant** | Barzuel's 12 m colossus. Anchor Tunnels boss. | Furnace roar. No speech. |
| **The Behemoth** | Primordial land beast, bound by the hill-chain. | No speech. |
| **Rook** | Bastion, from the books. Wind; green ward with branches in the light; air rope. Companion in Act 7. | Dry, warm, self-defensive, like a sibling. Short flat answers. Jokes when he's scared, when someone's hurting, or when a silence is about to get unbearable. Calls friends "brother". |
| **Gabriel** | Archangel, from the books. Companion in Act 7. | Talks fast with no pauses, amused, loves teaching ("a quarter step ahead of where it expects you"). Says what he shouldn't, then catches himself: "I am restrained." |
| **Nate, Selena, Adam, Richard** | Bastion, from the books. | Seen. One line each at most. They don't hold conversations with the player. |
| **Ileth** | Bastion. Cael'haran, heiress of House Caelis, earned a soul and defected. Water and ice. Wears Nate's armour under her own face. | Seen. **[OPEN]** how the resistance reacts to a Cael'haran in the war camp. |
| **Barzuel** | Judge of Matter, the enemy. | Seen rarely, felt everywhere. Heard once, through the Forge Heart. |

### Places and powers named in dialogue

- **Free Cities:** Havenmere (five quarters), Saltreach (free port), Selvara, Brightwater, Caldor. Frostharbour (Ennis's home).
- **The Deep:** Barzuel's realm. Ashgate, the City of Chains, under the Anvil Range. Cinderhithe quays.
- **The Horizon Steppe:** Sahariel's horde, the Khan. The host follows its Horizon Heart.
- **The Lowmarch:** Zadkiel's land. Wardens of Harmony.
- **Sanctuary:** the Regal Beasts' home under Remiel's law.
- **The Holding:** the player's farm in the borderland. Grows Earth wheat that came through with the silos.

---

## 3. The storyboard

### The seven acts

| Act | Zone | Levels (proposed) | The Broker this act | Skarn this act | Ends on |
|---|---|---|---|---|---|
| Prologue | Canterbury Silo Line (Earth) | 1–3 | Not yet | Not yet | Cost: the collapse takes the section |
| 1. The Collar | The Horizon Steppe | 3–10 | Buys Hale. Watches the Pens from a wagon, then leaves | The First Beating (takes the carbine). Escapes the Pens | Question: "two chains" |
| 2. The Deep | Free Cities, borderlands, Ashgate | 10–20 | The Offer, over tea. The Decoy column. Hides behind Havenmere law | Waits at Ashgate's gate in Ironblood plate | Cost: you leave Hale |
| 3. The Leviathan | Coast, Saltreach, the Endless Sea | 20–28 | Owns half the shipyard. Takes a harbour while you're at sea | The Hunt for Tarrow | Reversal: half the collars flicker |
| 4. The Behemoth | The central hills | 28–36 | Tobin revealed. The Fork. A council votes to protect him | The Anchor Tunnels, with a stolen chain shard | Reveal: every collar opens |
| 5. The Lowmarch | Zadkiel's land | 36–44 | Licensed by the Wardens of Harmony. Chasing him is a crime | Guards him | **[To write]** |
| 6. The Steppe | The Horizon Steppe, returned to | 44–52 | Sells the Khan new collars. The horde shelters him | Guards him | **[To write]** |
| 7. The Anvil | Barzuel's Deep | 52–60 | His emptied rooms and a chess piece. Caught only if the map is yours | Last stand at the Cinderhithe Quays | The last choice: two hearts |

The levels are a proposal for the new cap of 60. The Expansion Plan sets the pace (75–90 minutes a level on the main path), not the ranges.

### Where the story docs disagreed, and what stands

The Expansion Plan and BROKER_AND_SKARN.md were written on the same day and differ in places. BROKER_AND_SKARN.md was approved later, so it wins on the Broker and Skarn scenes. The Expansion Plan wins on structure.

| Point | Expansion Plan | Broker and Skarn | **Stands** |
|---|---|---|---|
| Skarn's first beating | During the camp raid, player still collared | On the Arms Tribute road, takes the carbine | **The Arms Tribute road** (A1.4b) |
| Skarn in Act 2 | Dungeon fight, escapes into the furnace halls | Waits at Ashgate's gate in Ironblood plate | **The gate** (A2.13) |
| Skarn in Act 3 | Duel on a burning ship | The Hunt for Tarrow | **The Hunt for Tarrow** (A3.10). The burning-ship duel can be an optional Sea-Chain phase |
| Skarn in Act 4 | Hill-Chain raid with a stolen chain shard | Not in Act 4 | **Mid-dungeon in the Anchor Tunnels, with the shard** (A4.3). The player breaks off a link, and Harrow builds the player's heart from it. The Expansion Plan's version had the player take the shard and Skarn escape on it in the same fight; this splits the two cleanly |
| The tithe-column reversal | Skarn raids the den while you're out | The Decoy: the real column goes by the mountains | **The Decoy** in the main story (A2.2). The den raid stays in the territory quest "The Column" |
| Where the Broker's secret is found | Not placed | Mary finds the intake record in Hesk's ledger | **Hesk's ledger** (A4.3) |

### Prologue: The Long Paddock (levels 1–3)

**Zone:** Canterbury Silo Line, Earth. Hub: the Levy Post.

#### P0 · The Boundary Fence (`p_wolves`) [IN GAME · DRAFT]

Cameron (22 Nov 2026): "in the beginning the first mission should be a normal fight of some kind. Some wolves or
something." So the prologue now opens with a plain fight, before the night goes wrong. Nothing has come through a
rift yet, so these are Earth's own wolves.

- **Where:** the boundary fence by the Petersens' paddock, east of the levy post (22, 19).
- **Play:** Rewi sends you, and you fight three waves: two Plains Wolves, two more, then Old Grey (an elite).
- **Camera:** over your shoulder at the pack → low on the wolf that looks up → pulling back as the last goes over the
  fence (docs/CUTSCENES.md).
- **Saves:** a save already past Harvest Week's start counts this as done (`skipIfStarted`).

All lines are DRAFT.

Sgt. Rewi: Hear that? Not the header. The Petersens' dogs are going spare.
Sgt. Rewi: Something's at the ewes on the boundary fence. Go and see to it, Farmer.

> Three ewes are down against the boundary fence. Grey shapes are working along the wire, low and quick.
> Wolves, down off the foothills in a dry year. One lifts its muzzle from the wool and looks at you.

After the fight:

> The last of the pack goes over the fence and away across the stubble.

Pvt. Hale: Wolves. This far down the plains.
Sgt. Rewi: Dry year. They're hungry. Back to me, Farmer.

#### P1 · Harvest Week (`p_harvest`) [IN GAME]

- **Where:** the stubble paddock by the silo row, midnight.
- **Camera:** wide on the floodlit silo row, header audible a mile off → walk with the section → Mary under the depot lamp.
- **Play:** walk the line to the depot.

> The header's still running at midnight.

Sgt. Rewi: Farmer. What's that noise?
You: Petersens' header, Sarge. Reel bearing's on its way out.
Sgt. Rewi: See? Useful.
Pvt. Hale: I could've told him it was a bearing.
Sgt. Rewi: You grew up above a laundromat.
Pvt. Hale: Next to a farm.
Sgt. Rewi: Across the road from a farm supply store.
Pvt. Hale: Which is basically a farm.

**The intake exchange.** In the Story Bible but **not yet in the code**. It goes straight after "Which is basically a farm." [IN GAME text, needs adding]

> Past the Petersens' boundary, one cottage light is still burning. The family on the back block came over the line from the collective in spring, with two kids and a handcart.

Pvt. Hale: Their eldest turns twelve next month. That's why they ran.
You: Ran from what?
Pvt. Hale: The intake. The collective takes them at twelve. Says it's so they eat. Family gets a stipend. Nobody ever says where the kid goes.
Sgt. Rewi: Eyes on the line, Corin.

**Canon update:** the Story Bible says "the bloc" here. Arc 4 canon uses "the collective", so this doc does too. Update the Story Bible when the line goes into the code.

At the depot:

Pvt. Hale: Goodnight, Sister.
Sister Mary: Goodnight, Corin.

> You carry a levy-issue carbine older than you are. In the pouch on your hip sit six charged rounds: mana-steel cores in ward jackets.
> They're the only bullets in the city that can kill what comes through a rift. Nothing's ever come through here.

- **Camera:** the header stops → the dogs → grain dust streaming sideways → a line of light drawn down the sky → a lizardman on the lip of the tear, tasting the air.

Pvt. Hale: They're here for the wheat.
Sgt. Rewi: Then they can't have it. Hale, Farmer, on me. Sister, get inside and bar the door.
Sister Mary: Yes, Sergeant.
Sgt. Rewi: To the silos. Move! [IN GAME · DRAFT]

#### P2 · Six Rounds (`p_six_rounds`) [IN GAME]

- **Play:** combat at the silo gantry. Six charged rounds. Kobolds and tusked raiders.

> Ropes drop from the tear. Kobolds swarm the silo ladders with hooks and nets.
> Hale fires first. Ordinary rounds spark off scale.

Sgt. Rewi: Good rounds, Farmer. Pick your shot.

After the fight:

> A man in an oilskin coat walks out of the dark with two short knives, and the orc in front of Rewi drops before you see him move.

Hermes: Evening. Wardens. Well, a Warden. Call me Hermes. Please don't salute.

#### P3 · Silo Seven (`p_silo_seven`), dungeon [IN GAME]

- **Boss:** the Red-Crest Lieutenant, hauling the chute open.

Sgt. Rewi: The main chute in seven's open. Something's working the gantry in there. Shut it down.

> You fire. Green light flares under its scales, and it folds over the rail.
> Five.

#### P4 · Nobody Gets Left (`p_left`) [IN GAME]

- **Camera:** the depot doorway: a dead lizardman with its own blade in its chest → Mary on her knees with spilled papers. Hold on her for one beat longer than feels natural.

You: Are you hurt?
Sister Mary: No. Mind the door.

> You don't think about it until much later. *(This is the one hindsight line in the game. It's in the Bible. Keep it.)*

- **Camera:** the tear closing like a lit fuse → everything leaning one way → hands grabbing jackets → a small dark shape in a habit goes past into the light → Hermes at the rail, not smiling.

Sgt. Rewi: Hold on to each other! Nobody gets left over there!
Hermes: Keep your heads down! I'll come and find you!

> The night folds shut.

#### Prologue side quests [IN GAME]

| ID | Title | Giver | Gist |
|---|---|---|---|
| `s_dogs` | The Petersens' Dogs | Hale | Find three-toed prints round the header. Hale: "Probably foxes. Big foxes. With shoes." |
| `s_rounds` | Spilled Rounds → **Count Them Twice** | Rewi | Pick up the spilled charged rounds. Reworked for Mary's path, below. |
| `s_door` | Bar the Door | Mary | Hold the depot door. "Nobody ever thinks to guard the paperwork." Mary's path, below. |
| `s_backblock` | **The Back Block** [NEW] | The family on the back block | Mary's path, below. |

#### Mary's path: the three prologue seeds [NEW]

Complete at least two of these, or Mary's path never opens. Nothing in the game says so. (EXPANSION_PLAN.md, Mary's path.)

| Quest | Order | Flag | What it asks |
|---|---|---|---|
| Bar the Door (`s_door`) | Templar | `templar_p` | Stand at the depot door with Mary while the kobolds come |
| Count Them Twice (`s_rounds`, reworked) | Sentinel | `sentinel_p` | One round is missing. Tell Rewi the truth |
| The Back Block (`s_backblock`) | Warden | `warden_p` | The family from over the line ask you to keep them secret. Keep it |

**Count Them Twice.** The rounds were signed out against Rewi's name.

Sgt. Rewi: You fired them all, Farmer. Pick up what didn't hit. We don't get more.
> You find four in the stubble. With the one still in your carbine, that's five.
Sgt. Rewi: Six, Farmer?
- *"Five. I lost one in the dark."* → `sentinel_p`.
  Sgt. Rewi: Then that's one on my name I'll have to explain to the depot.
  Sgt. Rewi: Next time, count them twice.
- *"Six, Sarge."* → no flag.
  Sgt. Rewi: Good.
  > Mary, at the depot door, writes something in her ledger.

**The Back Block.** On the walk to the depot, before the rift. The family who came over the line from the collective in spring.

> The cottage gate opens as you pass. A man in a farm coat steps out, keeping his voice down.
Back Block Father: You're levy. You keep a log, don't you? Of who's out here?
You: The sergeant does.
Back Block Father: The Trust reads those logs. They've got our name from the other side. If it's in your book, they'll send the van.
Back Block Father: Please. We're not here.

Later, at the depot, Rewi fills in the patrol log.
Sgt. Rewi: Anything on the back block, Farmer?
- *"Nothing, Sarge."* → `warden_p`.
- *"A family. They came over the line."* → no flag. Rewi writes it down.
  > Behind you, the cottage light goes out.

**Rule:** the Back Block father never names the Meridian Trust's people or what the intake is for. "The Trust" and "the van" are as far as the free city knows.

---

### Act 1: The Collar (levels 3–10)

**Zone:** the Horizon Steppe. Hub: the Den (a ravine with a stream).

#### A1.1 · The Collar (`a1_wake`) [IN GAME]

- **Where:** a Bouda slave camp, a wagon cage, morning. Two thin moons.
- **Camera:** black → the collar's rune in close-up as the player swallows → pull back through the bars to the steppe → Hale in the next cage on Canterbury grain sacks → Mary, straight-backed, ledger in her lap → Ennis.

Pvt. Hale: Morning. Good news. I found the wheat.
You: Where's Rewi?
Pvt. Hale: Haven't seen him. Haven't seen anyone. Except the Sister.
Ennis Marlow: Don't pull at it. Twenty years. You stop noticing. Mostly. Ennis Marlow. Frostharbour, once.
You: What is it?
Ennis Marlow: A promise. Theirs, not yours. Cast without leave and it bites.
You: I can't cast.
Ennis Marlow: Not yet.

> Your hands are warm. The rune at your throat hums, and the warmth drains out of your palms like water down a plughole.

Ennis Marlow: That. That's it biting.

- **Camera:** Mary watching the player's hands. She doesn't look surprised.
- **Camera:** the Horizon Heart, a crystal the size of a church, hauled on ropes by a hundred kobolds → the Broker walking the cages with a Bouda tally-keeper → Skarn Grey-Hide a step behind him. Hold on Skarn long enough for the player to remember him.
- **This is the player's first sight of the nemesis.** He splits the section and grades Hale like a sack of grain. Let it sting.

The Broker: This one. Earthborn, and earth-touched. The Deep pays double for those.
Pvt. Hale: Hey. We're a set. You can't split a set.
Pvt. Hale: Farmer! You're on dishes till I get back!
Sister Mary: We'll get him back.
Ennis Marlow: Then whatever you're going to do, do it tonight.

#### A1.2 · The Raid (`a1_raid`) [IN GAME]

- **Camera:** night, the steppe silent → the palisade explodes → lion, bear, elephant in that order → a grey wolf lands on the cage roof, pale gold eyes.
- **Play:** unarmed and collared, fight a Bouda guard. Then the first secret Templar decision.

Grey Wolf: Earthborn. Can you walk?

> The wolf is talking. You decide to deal with that later.

You: Yes.

**Choice:** Ennis is still in his jammed cage.
- *Go back for him* → flags `went_back`, `templar_t1`. "The grey wolf watches you do it."
- *Run for the gap* → flag `ran`. The wolf goes back for him instead.

#### A1.3 · The Deliberation (`a1_deliberation`) [IN GAME]

- **Where:** the den. Freed captives along the stream bank. Mother Vell lies down at the head of the ravine.
- **Camera:** low and wide, so the beasts fill the frame and the people look small.

Ardan: They smell of another world. And listen to their collars. They sing a note I've never heard. They could be leashes.
*(if went back)* Haska: This one went back for the old man. Leashes don't do that.
*(if went back)* Ardan: Leashes do whatever they're told.
*(if ran)* Ardan: This one ran. Haska had to go back for the old man.
*(if ran)* Haska: Everyone runs, the first time.
Mother Vell: What are you, child?
- *Friendly:* "A soldier. Levy, from a free city on Earth."
- *Aggressive:* "Someone who's going to pull that camp apart."
- *Apathetic:* "Tired. Ask me in the morning."

Ardan: Then tell me, soldier. What does that collar do?
- *"I don't know."* → `sentinel_t1`. Ardan: "Hm. At least that's honest."
- *"It stops me casting. That's all."* → Ardan: "That's all you've seen it do."
- *"Nothing I can't handle."* → Ardan: "Everyone says that. Until it bites."

Mother Vell: Then here is our word. You may stay. You may fight beside us. But you won't learn where we sleep until that collar is gone.
*(if ran)* Mother Vell: And Ardan will watch you, until you give him reason not to.
You: How do I get it off?
Mother Vell: Then you'll be the first. Find out what made it. Find out how to unmake it.
Haska: Welcome to the resistance. The pay is terrible.

**Note for writers:** Haska is "he". The player can be any gender, so nobody calls the player "he" or "she": use "this one", "the Earthborn" or the name. The code's line "He went back for the old man" needs this fix.

#### A1.3b · The Carbine (`a1_carbine`) [NEW]

The player gets their carbine back from the camp's loot, so Skarn can take it in A1.4b.

> The bears drag the camp's loot into the den: axes, chains, tally boards, a crate of grain sacks with the Canterbury co-op logo. Your levy carbine is on top.
Haska: This smells of you. And of the fire on the other side.
> One charged round is still in the chamber. The rest are gone.
Haska: Is that a weapon?
You: It was. One shot left.
Haska: Then save it for someone who deserves it.

#### A1.4 · The Arms Tribute (`a1_tribute`) [IN GAME · DRAFT]

Haska: The host sends wagons west every week. Arms, it says. Tribute. Nobody's ever looked inside.
Haska: Thin out the guards on the road, and we'll find out what they're carrying.

> Haska noses a crate open. It's full of collars, packed in straw.

Ennis Marlow: That mark. I've worn it twenty years.
Haska: Whose is it?
Ennis Marlow: Barzuel's.

#### A1.4b · The First Beating (`a1_first_beating`) [NEW]

From BROKER_AND_SKARN.md, scene 2. On the Arms Tribute road, after the crates are opened. A fight the player can't win.

- **Play:** Skarn can't be beaten. At 20% player health the fight ends in a cutscene. Sets `skarn_has_carbine`.
- **Camera:** the player on their back in the road → Skarn's foot on the carbine → he picks it up, sniffs it, slings it.

> Haska and the others are scattered down the road, chasing the wagon guards. You're alone when the werewolf in the grey mantle steps out of the grass.
Skarn Grey-Hide: The Earthborn from the cages. You walk like you think you're free.
> The fight is short. You end it on your back.
Skarn Grey-Hide: The Broker wants you whole. Lucky.
> He takes your carbine and slings it across his back.
Skarn Grey-Hide: Come and get it.

After, at the den:
Haska: You're alive. That's the main thing.
You: He took my carbine.
Haska: Then that's the second thing.

#### A1.5 · The Collar-Smith (`a1_smith`), dungeon [IN GAME, part DRAFT]

- **Boss:** the Collar-Master.
- **Camera:** after the boss, the last wagon. An Ironblood smith chained to it, iron bands round both arms.

Haska: There's a smith travelling with the next train of wagons. Ironblood. If anyone knows how a collar works, he does. Bring him back alive.
The Collar-Smith: You want to know who made these? He made us. He banded us first, so we'd never choose to leave. Then he made these.
The Collar-Smith: Barzuel collars every human mage in his service. The rest he sells to the host, and to every Judge.
Ennis Marlow: Twenty years, and nobody ever told me that. Ask him the next question. The one I never dared to.

#### A1.6 · Break Your Collar (`a1_break`) [IN GAME · DRAFT]

- **Camera:** close on the player's face → the rune whining → the screen greying at the edges → the crack → warmth stays in the palms.
- **Play:** choose an element (Fire, Water, Earth, Wind).

You: How do I break it?
The Collar-Smith: It drinks what you cast. Give it more than it can drink.
The Collar-Smith: Your own mana, all of it, at once. Past empty. It might kill you.
The Collar-Smith: Every collar I've ever made has that one weakness. I made sure of it.

> The collar cracks like ice on a trough, and the warmth in your hands doesn't drain this time.

Ennis Marlow: The first. You're the first.

#### A1.7 · Where We Sleep (`a1_where_we_sleep`) [NEW]

**Why it's needed:** Mother Vell's terms ("you won't learn where we sleep until that collar is gone") have no payoff in the code. This is also where the world opens: the free-play switch. Rank: **Unchained**.

- **Where:** the den at dusk, then a hidden side ravine.
- **Camera:** the broken collar in the player's hand → Mother Vell taking it in her trunk → the side ravine opening onto the real den: firelight, cubs, the gorillas' forge.

Mother Vell: You kept your side. Now we keep ours.
> She hangs your collar on a thorn at the mouth of the ravine. There are no others there yet.
Mother Vell: That's where we sleep. Now you know.
Haska: It's mostly mud. We were hoping you'd be disappointed.
Ardan: I'd still have waited another week.
Haska: He'd have waited a year.
Ardan: A year, then.

Mother Vell: Hear me, child. You owe us nothing now. The collar's gone, and so is the debt.
Mother Vell: Havenmere is east, past the downs. People make lives there. Some of them even make good ones.
Mother Vell: Or you stay, and fight, and the pay stays terrible.
- *"I'm staying. Hale's out there."* → `stay_resistance`
- *"I need to see Havenmere first."* → `free_path`
- *"Can I do both?"* → `both_paths`

*(any answer)* Mother Vell: The chains have held longer than any of us have lived. They'll hold a while longer. Come back when you're ready.
*(both_paths)* Haska: Both. The Earthborn wants both. I like this one.

**Design note:** whatever the answer, the main quest stays open. The war only moves when the player follows it ("the world waits"). Unlock: the den job board, the forge, the road to Havenmere.

#### A1.8 · The Pens (`a1_pens`), raid [IN GAME · DRAFT]

- **Boss:** Skarn Grey-Hide. Phases at 66% (calls the pack) and 33% (tears off his mantle).

Mother Vell: One collar broken. Now we know it can be done.
Mother Vell: The pens hold every captive the host has left. We take them all, tonight.
Skarn Grey-Hide: The Earthborn came back. Good. I like it when they come back.
Skarn Grey-Hide: Pack! To me!
> Skarn tears off his grey mantle. He isn't calling the pack any more.

**The end of the fight changes** (BROKER_AND_SKARN.md, scene 3). Skarn doesn't fall. At his last third he breaks off and goes over the palisade. He keeps the carbine.

- **Camera:** Skarn clearing the palisade → pull back to a closed wagon at the edge of the camp → the Broker inside, watching.

The Broker *(from the wagon, to no one)*: Mark it. Earthborn, collar broken, worth watching.
> The wagon is driven off into the dark. Nobody follows it.

After the boss [NEW]:
> The cages stand open. Mary walks the line of freed captives with her ledger, counting. When she gets to the end, she goes back and counts them again.
Sister Mary: Forty-three. Nobody left.

**Act 1 ends on a question** [IN GAME]:

- **Camera:** dawn. The collar-smith shouldering his tool roll at the den mouth.

The Collar-Smith: Every collar in Eden hangs on two chains. Nobody's ever seen where they go.

**Suggested addition** [NEW], so the player knows why he's leaving:

You: Come with us. You're free.
The Collar-Smith: I'm banded. Nobody in the Deep is free until the bands come off. I'll keep my anvil warm till then.
You: I never asked your name.
The Collar-Smith: Harrow. Nobody's used it in a long time.
> He walks west, toward the Anvil Range. He doesn't look back. From here the UI calls him Harrow.

#### A1.9 · Tarrow (`a1_tarrow`) [NEW]

COMPANIONS.md, line 2. After the Pens, a young dire wolf starts following the player round the den.

> A young wolf keeps turning up wherever you are: at the stream, at the forge, at the den mouth. He doesn't say anything. He just looks.
You: Can I help you?
Tarrow: Why do you walk on two legs? It looks slow.
Haska: That's Tarrow. My sister's son. He's decided you're interesting. I'm sorry.

#### Act 1: Mary's path, step 1: Thread (`mary_thread`) [IN GAME]

Only offered if the player completed two of the three prologue seeds. See A-Mary for the whole path.

Sister Mary: The captives' clothes are in rags. If you come across any blue thread, I could mend them.
- *"I'll find some."* → "Thank you."
- *"Mend them yourself."* → `mary_closed`. The test ends. She goes back to her ledger.
- *"If I see any."* → "That's all I ask."

On completion:
Ennis Marlow: That pattern. I've only seen it on the oldest Vigil banners.
Sister Mary: It's a common stitch.

#### Act 1 side quests [IN GAME]

| ID | Title | Giver | Gist and key line |
|---|---|---|---|
| `s_sage` | Steppe Sage | Tamsin | Five clumps for a collar salve. "I'll have a salve by morning." |
| `s_tamsin` | Tamsin's Walk | Mother Vell | Escort Tamsin to the drover track; a Bouda ambush. Tamsin: "It knew my name. It had my name on its tally." |
| `s_salt` | The Salt Pan | Ennis | Walk Ennis to the salt pan. "Flat and white all the way to the edge. I'd forgotten the sky did that." |
| `s_mouth` | Hold the Mouth | Ardan | Hold the den mouth. "You stood. I'll remember that." |
| `s_cart` | The Salvage Cart | Haska | Guard the cart until the bears bring the harness. |
| `s_scar` | Old Scar | Haska | Hunt the escapee-hunter. "Three people he caught. Three people we'll never find." |
| `s_snares` | Snare Lines | Ardan | Eight kobolds. "The cubs can run again. Hm. Good work." |
| `s_grin` | Spotted Grin | Ardan | The Bouda tracker. "Your name, and no one else's left. They want you badly, Earthborn. Let them want." |
| `s_wagon` | The Burned Wagon | Mother Vell | A courier's list marked with two crossed chains. "A thing burned is a thing someone wanted unseen." |
| `s_note` | The Note in the Iron | Ennis | Follow the collars' hum to the Heart. "Or something under the Heart. Something it hangs from." |
| `s_tokens` | Den Tokens | Mother Vell | Four carved tokens. "Now they're remembered again." |
| `s_iron` | Iron for the Smith | Collar-Smith (Harrow) | Unlocks the forge. "Make something that's yours." |
| `s_hale` | Hale's Trail | Mary | The broker's records: "The Deep. The Anvil road." |
| `s_ore` | Ore for the Forge | Collar-Smith | Gives the pick. Six iron ore. [DRAFT] |
| `s_steel` | Steel in the Downs | Collar-Smith | Four steel ore. Points to mana crystal past the north gate. [DRAFT] |

---

### Act 2: The Deep (levels 10–20) [NEW]

**Zones:** the Free Cities (Havenmere first) and Barzuel's borderlands. Ashgate under the Anvil Range.
**Act shape:** rank Runner → Fang. House, first businesses, guilds. The Broker shows his face. Ends on cost and decision: you leave Hale behind.
**Side quests:** SIDE_QUESTS_ACTS_2_TO_5.md, Act 2. **Territory:** the heartland and borderlands regions open as trade routes (EXPANSION_PLAN.md 7a).

#### A2.1 · Havenmere (`a2_havenmere`)

- **Where:** Havenmere's east gate, then the Exchange.
- **Camera:** the city from the road: five quarters, five colours of roof → the gate crowd → the Exchange floor, noisy.
- **Play:** the guild halls and the house deed unlock here. First rank: **Runner** (after the first freed column, A2.2).

Haska: I'll wait outside. Cities don't like wolves.
You: They'll like you.
Haska: They'll like me from a distance. Go on.

Exchange Clerk: Name?
You: [player name].
Exchange Clerk: Trade?
- *"Soldier."* → Exchange Clerk: "We've got lots of those. Most of them want to be something else."
- *"Smith."* → Exchange Clerk: "The Free Forge is down by the river. Mind the sparks."
- *"Haven't decided."* → Exchange Clerk: "That's the most honest thing anyone's said to me today."

#### A2.1b · The Offer (`a2_offer`) [NEW]

BROKER_AND_SKARN.md, scene 4. The Broker meets the player face to face.

- **Where:** Factor Penhallow's office at the Havenmere Exchange. Tea already poured. Penhallow smiles, says nothing useful and leaves the two of you alone.
- **Camera:** the Broker's rings on a teacup → his tally board on the desk, Hale's name on it → his face, bored.

The Broker: Sit. You've come a long way to be angry with me.
The Broker: I sold your friend. I can buy him back. The price is a map.
You: Of what?
The Broker: Where the wolves sleep.
- *Refuse* → The Broker smiles. "Of course. Then we'll do this the long way."
- *Pretend to agree* → He knows. "You're learning. Good. I hate an easy game."
- *Go for him* → The Exchange guards are already in the doorway.
  The Broker: I'm a licensed merchant in a free city. You'd be the criminal. Sit down.

**Rule:** the player can't hurt him here, or anywhere, until the last act. Havenmere law is his escape this act.

#### A2.2 · The First Column (`a2_column`)

- **Play:** free a tithe column of collared mages bound for the Deep. This one is real. Rank **Runner** when it's done. Wren is in this column (ROMANCES.md).
- **Choice:** by force, or buy it out (costs gold the player won't have later).

Ennis Marlow: Ten of them. I can hear their collars from here.
*(force)* Haska: The guards won't sell, and we're not asking.
*(buy)* The column's drover: Forty gold a head, and I never saw you.
*(buy)* You: Done.
*(buy)* Ennis Marlow: You paid for people. I don't know how I feel about that. Well. They're free. I'll feel about it later.

#### A2.3 · Marra Quell (`a2_marra`)

- **Where:** a borderland ferry crossing. Marra's hiding in the reeds, healing a boy.

Marra Quell: If you're from the tithe, I'll drown you. I'm a water healer. I know exactly how much water's in you.
You: We're not from the tithe.
Marra Quell: Then hold his head up. No, higher. Have you never held a head before?
Marra Quell: There. He'll live. Who are you, then?
You: The resistance.
Marra Quell: Does the resistance pay?
Haska: Terribly.
Marra Quell: Then I'll come. Someone should make sure you lot don't bleed out.

#### A2.4 · Grell (`a2_grell`)

- **Where:** a borderland grain store. Grell's caught stealing.
- **Choice:** feed him, or turn him in.

Grell: I'm not a thief. I'm hungry. Those are different.
You: You're a werewolf.
Grell: I'm a hungry werewolf. Also different.
Grell: I left the host. They eat first and the pack eats what's left, and I was what's left.
- *Feed him* → `grell_fed`. Grell: "That's the first thing anyone's given me that wasn't an order."
- *Turn him in* → `grell_turned`. Grell: "That's fair. I'd have turned me in."

*(fed, later, at the den)* Ardan: You brought a horde wolf into the den.
*(fed)* Grell: Ex-horde. I've checked.

#### A2.5 · Rewi (`a2_rewi`)

- **Where:** a tribute-city mine on Barzuel's border. Collared men hauling ore.
- **Camera:** the cage lift dropping into the dark → a voice calling the count → Rewi, thinner, still calling the count.

Sgt. Rewi: Forty-one, forty-two. Who's that? Lamp off, you'll get us all a hiding.
You: Sarge.
> He stops counting.
Sgt. Rewi: Farmer. You look terrible.
You: You look worse.
Sgt. Rewi: I've been down a mine. What's your excuse?
Sgt. Rewi: Where's Hale?
You: The Deep. We know where.
Sgt. Rewi: Then we're not done. Get me out of this collar, Private.

**Design note:** the player can't break Rewi's collar yet. Only their own broke by overdraw. Rewi's comes off in Act 4 when every collar opens. Until then he's at the den, organising the freed captives like a section.

#### A2.6 · The Garden (`mary_garden`), Mary's path step 4 (Templar)

- **Where:** the Holding, the player's farm in the borderland.
- **Play:** help Mary plant Earth herbs. At night, raiders hit the Holding.
- **Choice:** chase the stolen stores, or hold the line at the sleepers' tents.

Sister Mary: Rosemary. Thyme. Some parsley if it'll take. Things that smell like a kitchen.
You: Where did you get Earth seeds?
Sister Mary: In my pocket. I always carry a few.

At night:
Marra Quell: Raiders! They've got the grain cart!
- *Chase the cart* → no flag.
- *Hold at the tents* → `templar_t2`.

Next morning:
> Three raiders lie dead by the garden fence. Mary is weeding.
You: Mary, what happened here?
Sister Mary: The thyme's come up. Look.

#### A2.7 · The Letter (`mary_letters`), Mary's path step 2 (Warden)

- **Play:** carry letters from freed captives to their families. One letter is Mary's, addressed to no one, in a script nobody in Eden can read.
- **Choice:** read it, or keep it safe unopened.

Sister Mary: Would you keep this one for me? It doesn't need delivering.
You: Who's it for?
Sister Mary: Nobody you'd know.
- *Read it* → the script is unreadable. No flag.
- *Keep it, and don't ask* → `warden_t1`.

#### A2.8 · The Informer (`a2_informer`), a Warden decision on Mary's path

- **Where:** the den at night. A freed captive, Tobin, finds the player alone.

Tobin: I need to tell someone. When I was in the tribute city, I gave the garrison names. To eat. Two of them are in this den.
Tobin: Nobody knows. Do what you want with it.
- *Tell the council* → no flag. Ardan deals with it.
- *Keep his secret, and give him his chance* → `warden_t2`. You: "Then don't give them any more names." Tobin: "I won't. I swear I won't."

**What the player doesn't know:** the confession is the Broker's move. A small truth to hide a bigger one (revealed in A4.4). Either way, Tobin becomes the resistance's inside man in the Broker's trading house, and his intel is real enough to win quests. If the player reported him, the resistance recruits him anyway, without the player's say. Same leak, less sting.

#### A2.8b · The Decoy (`a2_decoy`) [NEW]

BROKER_AND_SKARN.md, scene 5. The first reversal: the quest log marks it complete, and the cost lands straight after.

Tobin: There's a column on the borderland road tomorrow night. Forty mages, light guard. I heard it in the counting house.
> You hit the column at the ford. It goes well. Too well. There are twelve in it, not forty.
> A folded note is pinned to the lead wagon, in a neat hand.
The Broker *(the note)*: Well played. Twelve for you. Forty for me.
Haska: The rest went by the mountains. The same night.
Sgt. Rewi: Then he knew we'd come.

**Territory version:** in the territory quest "The Column", the same move costs the den instead: Skarn raids it while you're out, and Grell stands at the mouth (COMPANIONS.md).

#### A2.9 · Ashgate (`a2_ashgate`)

- **Where:** the gate of Ashgate, then the furnace halls. Rank **Fang** on getting out.
- **Camera:** the Anvil Range at dusk → the gate carved with *Each gives what he can* → furnace halls, rows of Ironblood at anvils moving in step.
- **Play:** infiltration. Gate-wardens check passes.

Gate-Warden: State your trade and your quota.
You: Iron. Delivery for the third hall.
Gate-Warden: The third hall's quota was met at noon.
- *Bluff:* "Then they'll be ahead tomorrow." Gate-Warden: "Ahead is good. Pass."
- *Bribe* → Gate-Warden: "The Deep doesn't take coin at the gate." (fails, fight)

#### A2.10 · Hale (`a2_hale`)

- **Where:** the third hall. Hale at an anvil beside Harrow.
- **Camera:** sparks → Hale's back → he turns, sees the player, keeps hammering in time so nobody notices.

Pvt. Hale: Don't stop. Walk like you're carrying something heavy.
You: I'm getting you out.
Pvt. Hale: You're late. I did all the dishes.
Harrow: His collar's bound to the Heart itself. Cut it here and it kills him.
You: Then I'll find another way.
Pvt. Hale: Yeah. You will. Go and find it.
You: I'm not leaving you here again.
Pvt. Hale: You're not leaving me. I'm staying. There's a difference. I'm on shift.
Pvt. Hale: Go on, Farmer. Before Vharn does his rounds.

- **Act 2 cost:** the player has to walk away. There's no choice button. [Bible: "The game makes you, and he tells you to."]

At the tunnel mouth (EXPANSION_PLAN.md, Rewi's line):
Sgt. Rewi: Where's Hale?
You: He told me to go.
Sgt. Rewi: Nobody gets left over there.
You: I know.
Sgt. Rewi: Then we're coming back for him.

#### A2.11 · Ashgate's Foundries (`a2_vharn`), dungeon

- **Boss:** Overseer Vharn.

Overseer Vharn: You think the bands are cruel. Look at the halls. Nobody starves. Nobody's idle. Nobody's afraid.
You: Nobody chooses.
Overseer Vharn: Choosing is how people starve.
*(at 33% health)* Overseer Vharn: Wardens! The quota! Hold the quota!

#### A2.12 · The Forge Heart (`a2_heart`)

- **Camera:** from a high gallery: the Forge Heart, a furnace of light → two chains of light leaving it, one west toward the sea, one north toward the hills.
- **Play:** escape. No raid: you get out alive.

Harrow: There. West to the sea, north to the hills. That's where they go.
You: What's at the end of them?
Harrow: Something that was never meant to be held.

#### A2.13 · The Gate (`a2_gate`) [NEW]

BROKER_AND_SKARN.md, scene 6. The way out runs back through the gate of Ashgate.

- **Camera:** the gate from inside, the carved line *Each gives what he can* → Skarn standing in it, in new Ironblood plate → the player's carbine across his back.
- **Play:** a close fight. The player wins narrowly and runs. Skarn scales to the player.

Skarn Grey-Hide: The Earthborn again. You look better without the collar.
> You get past him. Just. He doesn't follow. He's laughing.
Skarn Grey-Hide: Faster than last time. Not fast enough.

---

### Act 3: The Leviathan (levels 20–28) [NEW]

**Zones:** Sanctuary, the coast, Saltreach, the Endless Sea. Rank **Packleader** on breaking the sea-chain.
**The Broker this act:** owns half the Saltreach shipyard and the sea routes. Escapes on a ship the player paid for. **Territory mode opens properly here** (A3.11).
**Side quests:** SIDE_QUESTS_ACTS_2_TO_5.md, Act 3.

**Guard for the whole act:** Sam is alive in Atlantis, by the Riven Lake, and nobody knows. Keep the sea campaign on the Endless Sea, west of Saltreach. Atlantis and its navy can be mentioned (they refuse tribute and hold the Riven Lake), but the player doesn't go there in this act, and no line may hint at a boy from Earth pulled out of the water.

#### A3.1 · Sanctuary (`a3_sanctuary`)

- **Where:** Sanctuary, under Remiel's law.
- **Camera:** stretcher-bearers coming in from the far gate → strangers from Earth, one unconscious → Mary goes very still. Keep the cohort small in frame and out of focus. The player only sees a group of young people.

**Lines from the Bible** [IN GAME text]:
Sister Mary: That's Nathaniel.
You: You know him?
Sister Mary: I put him to bed every night until he was ten.

> Mary goes to them. You're not asked to follow.

**Rule:** that's all the player learns here. No names but "Nathaniel", no explanation. What Mary tells the children belongs to the books. This is the opening of Book 2 (Nate wakes in Sanctuary), so the scene must match that chapter when it's drafted.

#### A3.2 · The Walk (`mary_walk`), main story (not a step on Mary's path)

- **Where:** Sanctuary's outer meadow, evening.

Sister Mary: Walk with me.
Sister Mary: They're all right. All of them.
You: Who are they?
Sister Mary: Children I used to know. They grew up.
Sister Mary: I've kept a lot of things for a long time. I'm done keeping them.
> She doesn't tell you what they were.

#### A3.3 · Saltreach (`a3_saltreach`)

- **Where:** the free port of Saltreach. A shipyard.
- **Play:** buy a shipyard share (a business) to get a fleet.

Hob Tarrant: You want ships for the open sea? Nobody sails past the reefs. Things live out there.
You: One thing. And it's chained.
Hob Tarrant: Chained's worse. Chained things are angry.

**Reversal** (EXPANSION_PLAN.md): you buy half the yard. Yard-Master Jory Kell holds the other half for the Broker, so the Broker now knows where your fleet is. The quest log says complete.

On the quay [NEW], the player meets Isolde Varr without knowing who she works for (ROMANCES.md):
> A woman in a sea coat is watching your hulls being caulked.
Isolde Varr: You're the one buying ships. Ambitious. Who are you planning to drown?
You: Who's asking?
Isolde Varr: Someone who sells rope. Come and see me when you need some.

#### A3.4 · Vespers (`mary_vespers`), Mary's path step 7 (Sentinel)

- **Camera:** dusk, a ring of freed captives, Mary praying aloud.

> She prays in a language you've never heard, and you understand every word. Marra's lips move along with it in her own tongue. So do Grell's.

Sister Mary: What did you hear?
- *"Nothing. It was just words."* → no flag.
- *"A prayer for the captives."* → no flag. *(too sure)*
- *"I'm not sure. I think I understood it."* → `sentinel_t2`. Sister Mary: "That's what most people hear."

#### A3.5 · The Broken Rule (`a3_officer`), Mary's path step 10, Taking the Lashes (Templar)

- **Where:** a free-city garrison. Someone in the resistance broke curfew; the officer wants someone punished.

Garrison Officer: One of yours was on the walls after the bell. Someone's taking ten lashes for it. I don't care who.
- *Name the one who did it* → no flag.
- *Refuse* → no flag. The resistance is fined.
- *Volunteer yourself* → `templar_t3`. Marra Quell, after: "Hold still. You're an idiot."

#### A3.6 · The Honour (`a3_honour`), proposed fourth Warden decision on Mary's path

- **Where:** Selvara's square after a rescue.

Selvara Herald: The city wishes to honour the one who led the rescue. Step forward.
- *Step forward* → no flag. Renown gain.
- *Let the credit go to someone else* → `warden_t3`. You push Rewi forward. Sgt. Rewi, under his breath: "I'll get you for this."

#### A3.7 · The Drowned Forge (`a3_drowned_forge`), dungeon

- **Boss:** a chain-warden.

Chain-Warden: The chain is fed. The chain is always fed.
*(defeated, quietly)* Chain-Warden: Who feeds it now?

#### A3.8 · The Sea-Chain (`a3_sea_chain`), raid

- **Boss:** the Leviathan, bound, drained and maddened.
- **Choice:** kill it (the chain dies with it), or free it (break the chain at the anchor; the Leviathan goes where it wants). **[OPEN]** whether this stays a choice.

Before the raid:
Haska: I don't swim.
Grell: I don't either. We could not swim together.

At the choice:
Ennis Marlow: It's been drinking from that chain longer than I've been alive. It doesn't know it's anything else.
- *Kill it* → `leviathan_killed`.
- *Free it* → `leviathan_freed`. > The chain parts at the anchor. The Leviathan sinks out of sight and doesn't come back up.

**Optional phase** (EXPANSION_PLAN.md): Skarn's duel on a burning ship can sit inside this raid as a mid-phase if the act needs another Skarn fight. It isn't required.

#### A3.8b · The Tide (`a3_tide`) [NEW]

BROKER_AND_SKARN.md, scene 8. The raid succeeds, but the Broker used it.

> Back in Saltreach, the harbour at Gull's Rest flies a different flag. While the fleet was at sea, the Broker's ships came in. On the territory map, the coast tilts.
> A mirror flashes from the cliffs. *(If Jess is found, she reads it. Otherwise Tamsin does, slowly.)*
The Broker *(by mirror signal)*: Your Leviathan for my harbour. I'd make that trade every time.

#### A3.9 · Half the Collars (`a3_flicker`), act ending: reversal

- **Camera:** cut across Eden. Collars flickering on necks in a tribute city, on the steppe, in the third hall at Ashgate. Hale looks at his. → Ashgate, deep: a hand on the Forge Heart (Barzuel, never fully seen) → twelve bronze giants uncurling.

Ennis Marlow: My collar. It went quiet. Just for a breath.
Haska: Then he felt it too.

#### A3.10 · The Hunt for Tarrow (`a3_tarrow_hunt`) [NEW]

BROKER_AND_SKARN.md scene 9, and the test in Tarrow's companion line. Can play any time in Act 3 once Tarrow is bonded.

> Tarrow went hunting alone. Haska finds his trail, and a Bouda's beside it.
> You find him in a gully with a collar on his neck. Skarn's pack is closing in.
Skarn Grey-Hide: A Regal pup in a collar. He'd have looked good on the Broker's wall.
- **Play:** hold off the pack. You can't use your magic on the collar: he has to break it himself, the way you did. A prompt tells you so once: *Tarrow has to do this.*
> The collar cracks.
Tarrow: It bit me.
You: They do that.
Tarrow: I bit it back.
> Skarn calls the pack off and goes, unhurried.

#### A3.11 · The Paid Bandits (`a3_bandits`) [NEW]

BROKER_AND_SKARN.md scene 7. Territory mode opens properly here (TERRITORY_BRIEF.md).

> Red Dagny's riders have been cutting your trade routes all season. When you clear their camp, the saddlebags are full of new coin.
Sgt. Rewi: This is Deep coin. Bandits don't get paid in Deep coin.
Tamsin: Unless someone wants us looking at bandits.
> The territory map opens. The Broker's network is already on it.

---

### Act 4: The Behemoth (levels 28–36) [NEW]

**Zone:** the central hills. Bronze giants hunt the resistance. Rank **Banner** on breaking the hill-chain.
**The Broker this act:** the Deep's agent in every free city, holding debts on councillors. A council votes to protect him. Tobin is revealed. **Act shape** (EXPANSION_PLAN.md): Act 3 was a clean hunt; Act 4 changes shape. You go into the Hill-Chain knowing the Broker has the plan.
**Side quests:** SIDE_QUESTS_ACTS_2_TO_5.md, Act 4 (Hesk is caught there).

#### A4.1 · The Lesson (`mary_lesson`), Mary's path step 11

Unlocks by time with Mary and level, not by act. At the player's house.

Sister Mary: Spar with me. Once.
You: Mary, I don't want to hurt you.
Sister Mary: That's kind.

> She disarms you three times. Each time is different: once behind a wall of light, once from a place she wasn't standing, once straight through your guard.

What she says next depends on the trials. The full result plays after the final dungeon, The Vigil (A-Mary); here she only hints.

**Undivided (both trials passed):**
Sister Mary: You stand in front of people, you keep what isn't yours to tell, and you say what you see. I'll teach you all three.

**Dual order (one trial passed):**
Sister Mary: I can teach you one more way. It's the one you've already been living.

**A blessing (neither):**
Sister Mary: You're a good soldier.
> She presses something into your hand. A small blue stitch on a scrap of cloth. It stays warm.

**Rule:** nobody names the orders here. The skill tree just grows a column with no title.

#### A4.2 · The Scouting Report (`a4_scouting`), story scene

Under the twelve-step path this is no longer scored. It stays as a story beat about Ardan.

- **Where:** the council in the hills. The player's scouting run shows a thing the council won't want to hear (the giants are guarding the anchor, not hunting the dens).

Ardan: Well? Are they coming for the dens?
- *Tell him what he wants to hear* → no flag.
- *Report it straight* → `sentinel_t3`, Ardan's favour drops.
  You: No. They're guarding the anchor. The dens were never the target. We moved everyone for nothing.
  Ardan: We moved everyone on my word.
  Ardan: Hm. Next time, tell me sooner.

#### A4.3 · The Anchor Tunnels (`a4_tunnels`), dungeon

- **Boss:** the Bronze Giant.
- **Mid-dungeon: Skarn and the shard** [NEW]. Halfway down, Skarn is waiting. A length of glowing chain is wired to his forearm. It drinks mana in a ring around him, the way a collar did. The hardest Skarn fight so far.

Skarn Grey-Hide: The Broker had a piece cut off the hill-chain. It drinks, like your collar did. Feel it.
> You break one link off the shard before he gets away on the rest.
Harrow *(after)*: That's off the chain itself. With this I can build something that answers it.

Sgt. Rewi: Whoever built that thing never had to fight it.
Grell: Whoever built it didn't build it to be fought. They built it to win.
Sgt. Rewi: Thanks, Grell.

#### A4.3b · The Player's Heart (`a4_heart`) [NEW]

EXPANSION_PLAN.md, the player's heart. Sets `player_heart`. From now on, any collar the player uses runs on this heart and drains their own people.

- **Where:** the den forge. Harrow, the link from Skarn's shard, and every mage who'll come.

Harrow: His Heart drinks from the beasts. This one will drink from us. Every mage who stands with you puts something in.
You: What does it do?
Harrow: It gets between his Heart and the chain. Long enough for you to break it.
> The mages put their hands on it, one after another. It lights. The den cheers. Mary doesn't.
Sister Mary: It's very like his.
Harrow: It's built to stop his.
Sister Mary: Yes.

#### A4.3c · The Secret (`a4_secret`) [NEW]

BROKER_AND_SKARN.md scene 11. Plays when the side quest "Hesk's Ledger" is done.

> Mary copies Hesk's ledger, twice. Near the back is an old entry in a different hand.
> *Elias Venn. Earthborn, twelve. Came through with a seal on his coat: a ring of gold leaves inside a blue circle. Sold to the Deep.*
Sister Mary: He was twelve.
*(if the player kept the Back Block family's secret)* You: That's the seal on the vans. The family on the back block ran from it.
Sister Mary: Then they were right to run.

**Rule:** this is as far as the player gets. Who runs the Trust and what the intake is for stay past reveal layer 3.

#### A4.4 · Tobin (`a4_tobin`) [NEW]

BROKER_AND_SKARN.md scene 10. Just before the Hill-Chain.

> Jess's mirrors catch a signal going out from the den at night. Tobin is on the ridge with a lamp.
Tobin: He said if I told you about the garrison, you'd never look further. He was right.
You: How long?
Tobin: Since the tribute city. Since before I met you.
- **Choose:** kill, trial or collar (`tobin_fate`).
*(if `warden_t2`)* Sister Mary: You gave him his chance. What he did with it is his.
> The Broker knows the whole plan for the Hill-Chain. You go anyway.

#### A4.5 · The Hill-Chain (`a4_hill_chain`), raid

- **Boss:** the Behemoth, half free and fighting its own chain.
- **A three-way fight** (EXPANSION_PLAN.md): the Broker's men are there to recapture the Behemoth and sell it to Barzuel. You fight both, and the beast doesn't know whose side you're on.
- **The player's heart** holds Barzuel's Heart off the chain while you break it.
- **Choice:** kill or free. Same rules as the Leviathan.

Grell: It's very big.
Marra Quell: Thank you, Grell.
Grell: I thought someone should say it.

#### A4.6 · Every Collar (`a4_open`), act ending: reveal

- **Camera:** the chain breaks → a sound like every bell at once → cut, cut, cut: collars falling open across Eden → the den: Ennis's hands lighting for the first time in twenty years → Rewi's collar dropping in the dust → Ashgate: Hale and Harrow's apprentices standing up from their anvils, bands sliding off the Ironblood around them → the territory map: the Broker's strength counter crashing across every region.

Ennis Marlow: Oh. I'd forgotten.
> Light runs between his fingers. He laughs, and can't stop.

Pvt. Hale: *(Ashgate, to the hall)* Right. Who wants to stop working?

**The Broker's worst loss.** His whole trade runs on collars. His counter-move, sold to the Khan, sets up Act 6.

#### A4.7 · Hale Rises (`a4_hale`)

- **Where:** the Deep, the Ironblood uprising beginning. Hale at the head of a crowd of freed Ironblood.

Pvt. Hale: Farmer! Took you long enough.
You: You told me to go.
Pvt. Hale: I tell you lots of things. You never listen to the good ones.
Pvt. Hale: Did you do the dishes?
You: No.
Pvt. Hale: Unbelievable.
> Rewi is behind you. He counts the section, gets to the end, and counts again.
Sgt. Rewi: Nobody left.

#### A4.8 · The Freed Ironblood (`a4_ironblood`)

- **Choice:** arm the freed Ironblood, or send them to safety.

Harrow: They've never chosen anything. Not once. Now they're choosing whether to fight.
- *Arm them* → those who choose to fight earn souls in the choosing, and the Muster grows.
- *Send them to safety* → they live.

Harrow *(either)*: Whatever they choose, it's theirs. That's the first thing that's ever been theirs.

#### A4.9 · The Fork (`a4_fork`) [NEW]

BROKER_AND_SKARN.md scene 12. The territory-mode fork, played once in the main story. Intel says a large force has moved onto the border of one of your territories. Attack his weakened land and he takes yours; reinforce, and you lose the chance. A Band with the numbers can split. TERRITORY_BRIEF.md has the rules.

---

### Act 5: The Lowmarch (levels 36–44) [NEW, outline only]

**Zone:** Zadkiel's land, under the Wardens of Harmony. **[To write]** the full act (EXPANSION_PLAN.md, section 8).

**Known beats:**
- **The Broker** flees here under a licence from the Wardens of Harmony. Chasing him becomes a crime.
- **The law is the enemy.** Some words are banned. The player has to work around the law, not through it.
- **Skarn** guards the Broker. One rival fight.
- **Canon guard:** the Wardens of Harmony are human constables in grey, courteous and always listening (Races of Eden). Zadkiel's Cael'haran stay mostly offstage; anything the player learns about the Cael'haran must not step on Ileth's arc or what House Caelis learns in Eden.

### Act 6: The Steppe (levels 44–52) [NEW, outline only]

**Zone:** the Horizon Steppe, returned to. **[To write]** the full act.

**Known beats:**
- **The Khan buys the Broker's new collars** after Act 4's collapse. The horde shelters the Broker in exchange.
- **The Regal Beasts' home ground.** Haska's, Ardan's and Mother Vell's fight becomes personal. Haska's brother's war band (COMPANIONS.md) is here, spared or gone.
- **Skarn** guards the Broker. One rival fight.
- **Canon guard:** Sahariel is a book antagonist. The act can push back his horde but mustn't resolve anything the books need.

---

### Act 7: The Anvil (levels 52–60) [NEW]

*(The old Act 5. Scene IDs change from `a5_` to `a7_`.)*

**Zone:** Barzuel's Deep. Rank **Marshal of the Free** on the council's vote. The intersection with the books.
**The Broker this act:** holds the last contract for the Forge Heart. Breaking the Heart and catching him become one goal.
**Side quests:** SIDE_QUESTS_ACTS_2_TO_5.md, the "Act 5" table (Ommun's name, the Muster calls).

#### A7.1 · The Cohort (`a7_cohort`)

- **Where:** the war camp before the Anvil Range.
- **Camera:** a group of young people walking up through the camp. Rook and Gabriel peel off toward the player. The others stay at the edge of the frame. One of them is Cael'haran (Ileth); a few of the resistance turn to look.
- **Context:** this is Bastion after the break with Vigil. They're here on their own account, not Vigil's.

Gabriel: You're the one with the army. I've been told you have an army. Is it this one? It's very muddy. That isn't a complaint, armies should be muddy, it means they've been somewhere.
Rook: He means hello.
Gabriel: I mean hello. Also, the gate.
Rook: We need the gate open. You know the tunnels.
You: Every one of them.
Rook: Good. Then we only need a plan, a miracle and someone to carry the bags.
Gabriel: I'll carry the bags.
Rook: He won't carry the bags.

**Rule:** Nate, Selena, Adam, Richard and Ileth can nod, or say one line each, no more. **[OPEN]** Cameron to approve any line they speak.

#### A7.1b · The Collar Wall (`a7_wall`) [NEW] **[OPEN: needs Cameron's yes]**

Optional scene at the player's house, if Rook comes there between missions. It's the one place Sam is allowed into the game: through Rook's grief, which is how the book uses him.

> Rook stands in front of the collar wall for a long time.
Rook: We've got a wall like this. Names cut in it.
You: Anyone you knew?
Rook: My little brother.
> He reads a few more of the names on the collars, then turns away.
Rook: Yours is better. Yours is the people who got out.

#### A7.2 · Opening the Way (`a7_missions`)

Missions that use the Act 2 knowledge of the Deep: the delvers' tunnels, the third hall, the quays at Cinderhithe. Sample barks:

Rook: Left or right?
You: Left.
Rook: You said that like you know.
You: I do.
Rook: That's new. I like it.

Gabriel: You see? That's all stealth is. You don't have to be silent. You only have to be a quarter step quieter than they're listening for.

#### A7.3 · The Rooms (`a7_rooms`) [NEW]

BROKER_AND_SKARN.md scene 13, and the side quest "The Broker's Rooms".

- **Where:** the Broker's rooms above the Cinderhithe quays, emptied an hour before you arrive.
- **Camera:** an empty coat hook → the desk → a chess board set out like the territory map, the game mid-play → one piece standing apart, left for you.
- **The piece depends on the map:** a pawn carved with your mark, or, if you hold most of the map, his own king laid on its side.

*(pawn)* Haska: He's telling you what you are.
*(king)* Haska: He's telling you he's not finished.

#### A7.4 · Skarn's Last Stand (`a7_skarn`) [NEW]

BROKER_AND_SKARN.md scene 14. The Cinderhithe Quays. Skarn at his strongest, with no Broker to run to. Grell tells you where his old wound is.

Grell: Left side, under the mantle. The pack all know. Nobody ever went for it.
Skarn Grey-Hide: He left me. Of course he left me. I'd have done the same.
> He goes down. Your carbine slides across the stones toward you. One charged round is still in it.
- **Choose:** kill, trial or collar (`skarn_fate`).
- *(collar)* Tarrow walks away. Grell, quietly: "Now he knows."


#### A7.5 · The Gate of Ashgate (`a7_gate`)

- **Camera:** the gate with its carved line, *Each gives what he can* → the cohort splitting off toward Barzuel → the player turning to the gate.

Rook: This is where we split up.
You: Go. We'll hold the gate.
Rook: Don't die. I've only just met you. It'd be a waste.

#### A7.6 · The Last Battle (`a7_battle`)

- **Play:** the player leads the Muster. Top-down battle view. What turns up depends on the Muster: free-city militias and ships, Regal Beasts, freed mages, freed Ironblood, and the Leviathan or Behemoth if they were freed.
- **Camera:** the Muster cresting the hill under the player's banner.

Mother Vell: Every banner on that hill is here because you asked, and nobody made them.
Haska: The pay's still terrible.
*(if Leviathan freed)* > Out past the reefs, something very large surfaces, and stays.

**Rule:** the cohort's fight with Barzuel is the book's. Show it only as light and sound from inside the mountain.

#### A7.7 · The Catch (`a7_catch`) [NEW]

BROKER_AND_SKARN.md scene 15. **Only if the player holds enough of the map to cut off his escape** (TERRITORY_BRIEF.md, endgame gates). Otherwise he gets away, and returns in the player's next season.

The Broker: You've built routes, posts, informers. You buy and you trade, and you've taken the board from me. You're me, done better.
You: I don't sell people.
The Broker: No. That's the part I never managed.
*(if the player knows his secret)* You: You were twelve. *(or)* You: Elias.
The Broker: Everyone's twelve once. Some of us were sold.
- **Choose:** kill, trial or collar (`broker_fate`). This choice feeds the ending.

#### A7.8 · The Forge Heart (`a7_heart`): the last choice

- **Where:** the Forge Heart chamber. Harrow beside the player. If the Broker was caught, he's in chains by the door.
- **Camera:** the Heart, quiet now, both chains gone → the player's hand on the control → the player's own heart, carried in by Harrow, still lit.

**Before it** (EXPANSION_PLAN.md, Mary and the hearts), Mary finds the player alone:
Sister Mary: Break yours first.
You: And if I need it?
Sister Mary: Then you'll always need it.

**The choice has two parts:** Barzuel's Heart, and the player's own.

Harrow: It still works. You could forge a collar tonight and it would hold.
Ardan [proposal: Ardan voices the Iron Peace]: Keep it. Only for the worst of them. Slavers. The Broker. Skarn's kind.
Haska: That's how it starts, Ardan.
Ardan: I know how it starts. I'm asking how it ends.
*(if the Broker is in the room)* The Broker: Go on. I'd keep it.
> The Heart hums. Under the hum, a voice you've never heard says it calmly, like a rule: *Each gives what he can.*

- *Break Barzuel's Heart, then break your own* → the free endings.
- *Break Barzuel's Heart, keep your own* → The Iron Peace.
- *Keep Barzuel's Heart* → The New Anvil.

**Mary's last line:**
- *(both broken)* Sister Mary: Goodnight. *(As she said it to Hale on the first night.)*
- *(the player's heart kept)* Sister Mary: There are still collars. *(Now it means yours.)*

#### Endings (narration)

| Ending | Needs | Closing lines |
|---|---|---|
Three inputs decide the ending (EXPANSION_PLAN.md): which hearts you break, your reputation from kill, trial or collar (feared, just, or like him), and how much of the map you hold.

| Ending | Needs | Closing lines |
|---|---|---|
| **Free Creation** | Break both hearts. Both beasts freed | > Every heart is dark and stays dark. Nobody in Eden will ever forge a collar again. Out at sea, and in the hills, something old goes back to being wild. |
| **The Marshal** | Break both hearts. Just reputation. 80%+ of the map | > The Free Cities have never agreed on anything. They agree on you. |
| **Homecoming** | Break both hearts. Choose to go home | Gabriel: "There's a road back. It's not a nice road, but it goes there." > Mary stays, and says goodnight. The collar wall stays behind in the house. |
| **The Hard Peace** | Break both hearts. Feared reputation | > Eden is free and the roads are safe, but people lower their voices when you pass. |
| **The Iron Peace** | Break Barzuel's Heart, keep yours | > A few collars, for those who deserve them. Then a few more. The last thing you see is the collar wall, with new names on it. Sister Mary: "There are still collars." |
| **The New Anvil** | Keep Barzuel's Heart, or both | > You hold the Deep's power now. Somewhere, the Broker smiles. The collar wall has no room left. |

- **The Broker's fate** layers on top of any ending: cornered (100% of the map), tried, collared, killed, or escaped. If he escaped, he returns in the player's season two.
- **Romance and companion epilogue lines** play after the ending (ROMANCES.md, COMPANIONS.md).
- No ending is a fail state.

---

### A-Mary · Mary's path (the twelve steps) [NEW]

EXPANSION_PLAN.md, Mary's path. Replaces the old six-step test. Nothing in the game names it. No quest marker until step 4.

**Eligibility:** two of the three prologue seeds (`templar_p`, `sentinel_p`, `warden_p`). Without them, Mary stays a clerk and the path never opens.

**Unlocking:** each step opens through time spent with Mary and the player's level, not by act. A dedicated player can finish early. Steps go in order.

| # | Step | Order decision | Flag | Key line |
|---|---|---|---|---|
| 1 | Thread (`mary_thread`) | — | `mary_1` | Ennis: "I've only seen it on the oldest Vigil banners." Mary: "It's a common stitch." |
| 2 | The Letter (A2.7) | Warden | `warden_t1` | Mary: "Would you keep this one for me? It doesn't need delivering." |
| 3 | The Ledger | Sentinel | `sentinel_t2` | One freed captive's name in your count is wrong. Owning up costs you face. Mary: "Then we'll write it again." |
| 4 | The Garden (A2.6) | Templar | `templar_t2` | Mary: "The thyme's come up. Look." |
| 5 | Mending | — | `mary_5` | She tells you one small, true thing about the children she raised, and nothing more. Mary: "One of them stole bread from the back of the basket. Nobody ever counts the back." |
| 6 | The Raiders by the Fence | Warden | `warden_t3` | Ardan asks what you saw Mary do the night of the garden. Keep her secret or tell him. Ardan: "Three raiders, and a clerk weeding." |
| 7 | Vespers (A3.4) | Sentinel | `sentinel_t3` | Mary: "That's what most people hear." |
| 8 | Grell at the Gate | Templar | `templar_t3` | Stand in front of Grell when Ardan wants him gone (COMPANIONS.md, Grell's opening). |
| 9 | The Hard Truth | Sentinel | `sentinel_t4` | Tell Marra what you've learned about her sister, though she'd rather not know. |
| 10 | Taking the Lashes (A3.5) | Templar | `templar_t4` | Marra: "Hold still. You're an idiot." |
| 11 | The Lesson (A4.1) | — | `mary_11` | She disarms you three times, in three different ways. |
| 12 | The Vigil | — | — | The final dungeon. |

**Four decisions per order:**
- **Templar:** going back for Ennis (A1.2, `templar_t1`), the Garden, Grell at the Gate, Taking the Lashes.
- **Sentinel:** "I don't know" to Ardan (A1.3, `sentinel_t1`), the Ledger, Vespers, the Hard Truth.
- **Warden:** the Letter, the Raiders by the Fence, Tobin's secret (A2.8, `warden_t2`), and **[proposal]** the Honour (A3.6, `warden_t4`). The Expansion Plan's list gives the Warden only three; the Honour is the natural fourth.
- *Flag names here replace the v1 numbering. The coder should map the existing `templar_t1` and `sentinel_t1` flags as they are and add the rest.*

**The Vigil, the final dungeon.** Three wings: protect others under attack (Templar), keep a secret under pressure (Warden), tell the truth when a lie would be easier (Sentinel). The player's own order's wing is always open; each other wing opens only if that order's four decisions were all right. At the end, Mary is waiting. She doesn't explain herself.

**Results** (lines from A4.1):
- **Undivided** (both other orders passed): "You stand in front of people, you keep what isn't yours to tell, and you say what you see. I'll teach you all three."
- **Dual order** (one passed): "I can teach you one more way. It's the one you've already been living."
- **A blessing** (neither): "You're a good soldier." The blue stitch that stays warm.
- **Nothing:** any cruelty to Mary ends the path on the spot (`mary_closed`).

**Mary counts every collar.** Each one the player uses goes on the collar wall, and next time they're home, she's counting the names, twice, and says nothing. Too many and she stops teaching. The triple order needs a clean wall. **[OPEN]** the number.

---

## 4. Free-play dialogue [NEW]

*For overheard NPC talk and everyday NPC lines (greetings, shopkeepers, guards, marks), see NPC_CHATTER.md. This section covers the guilds, the counter, villages and PvP notices.*

For the systems in "Living in Eden". All provisional names follow Systems Design. Keep barks short: one line, and plain.

### Guild entry and ranks

**The Free Forge** (Forge-Master, Havenmere)
- Entry: "Forge me a blade that doesn't snap. That's the whole test."
- Pass: "It'll hold. Welcome to the Forge. Your mark's yours now. Put it on everything."
- Fail: "It bent. Steel's not personal. Try again."
- Rank up: "Journeyman. You can stop sweeping."

**The Havenmere Exchange** (Factor of the Exchange)
- Entry: "Here's fifty gold. Bring me back more than fifty."
- Pass: "Seventy-two. You'll do."
- Rank up: "Your caravan licence. Don't make me regret the signature."

**The Wayfarers' Lodge** (Lodge-Keeper)
- Entry: "Something's been taking goats on the north road. Bring me back the reason."
- Pass: "That's a big reason. Sign the book."
- Bounty board: "Bounties are paid by whoever posts them. The Lodge just keeps the board."

### The daily board

- "Board's fresh. Pick one before the next fool does."
- "Nothing new till morning. Go and sleep."
- "That job's taken. Someone faster than you."

### The counter (shop-keeping)

**Customers walking in** (random pool):
- Adventurer: "Something for the road. Something that won't snap on a lizardman."
- Farmer: "Need a scythe blade. Last one was older than me."
- Freed captive: "I've got three coins and a long walk. What does three coins buy?"
- Ironblood freedman (after Act 4): "Good iron. Who taught you to fold it like that?"
- Drover: "Horse gear. Quick. I'm behind."
- Player customer: no line. The trade panel opens.

**Haggling: the customer's patience meter**
- High patience: "Fair enough. Let's talk."
- Middle: "You're pushing."
- Low: "Last offer, or I walk."
- Walks out: "Forget it. I'll try down the street."
- Pays well: "Worth it. I'll tell people."

**Player options** (selectable): Pitch it · Haggle · Offer something better · Refuse.

**Repair**
- Customer: "Took a hit at the crossing. Can you fix it before dark?"
- Good repair: "Like new. Better, maybe."
- Poor repair: "It'll do. Just about."

**Reforge**
- Customer: "Can you make this one stronger?"
- Success: "That's not the same blade. That's better."
- Failure: "You've actually ruined it." *(reputation down, materials lost)*

**Buying loot**
- Customer: "Found it in a dead orc. Don't ask which orc."
- Player offer accepted: "Done."
- Too low: "I'll melt it down myself first."

**Commissions**
- "I want a spear. Long, light, and done by the full moon. I'll pay double."

**The hired clerk** (when the player comes back to the shop)
- Good day: "Sold the three short swords. The man with the hat came back. He likes you."
- Bad day: "Quiet. Too quiet. Nobody buys swords when it rains."
- Low stock: "We're down to two shields and a ladle. Nobody wants the ladle."

### Founding a village

**The land registrar** (varies by power)
- Free City (friendly): "The land's yours if the coin is. Taxes on the first of the month."
- Sahariel's steppe (neutral): "The Khan doesn't sell land. He rents peace. Pay the tribute, or meet the raiders."
- Barzuel's Deep: "Arms quota, quarterly. The Deep doesn't ask twice."
- Zadkiel's Lowmarch: "Approved. These goods are banned. These words are banned. Have a pleasant settlement."
- Hostile: "The answer is no, and the question was unwise."
- Unclaimed wilds (text only): "No one holds this land. No one will protect it either."

**Settlers** (from freed camps)
- "You freed us. We'll build here, if you'll have us."
- "I was a smith before the collar. I'd like to be one again."

**The tribute choice**
- Envoy: "Your village has young mages. The domain requires its share."
- Options: Pay · Refuse · Smuggle them to the resistance.
- After refusing: "The domain will remember."

**Trade routes**
- Caravan master: "Route's open. Tell me what to carry and what not to sell under."
- Ambush: "We lost a wagon at the ford. Bandits, and they knew our day."

### PvP and settlement notices (system text)

Plain, no flavour, so players understand the rules.

- Shield: "Your settlement is shielded. Bands can't attack it."
- Shield lost: "You joined a settlement attack. Your shield is down."
- Shield back: "Seven days without an attack. Your shield is back."
- Bandit label: "Your Band attacked a trade caravan. You're marked as bandits until you pay restitution."
- Restitution owed: "Return [materials] and pay [gold] to [player] to clear the bandit mark."
- Bounty posted: "[Player] has posted a bounty of [gold] on [Band]."
- Friend protection: "You can't attack friends or Band mates."
- Cooldown: "You left [Band] recently. You can't attack its members for [time]."
- Oathbreaker: "You've betrayed friends or Band mates [n] times. You're marked as an Oathbreaker. All rewards are halved for [time]."
- Ravager: "Your Band has attacked members it removed. It's marked as Ravagers. All rewards are halved for [time]."
- Personal Ravager: "You took part in Ravager attacks again. The Ravager mark now follows your account."

**In-world flavour** for the same marks (spoken by NPCs to marked players):
- Lodge-Keeper to an Oathbreaker: "I know your name. Pay up front."
- Exchange clerk to bandits: "We don't trade with your sort. Try a fence."
- Guard to Ravagers: "Keep walking."

---

## 5. Fixes and open questions

### Story changes for `StoryData.h`

The coder's list for the prologue and Act 1. Items 1–7 are from BROKER_AND_SKARN.md. **Done in the code on 21 Nov** marks the ones made directly in `StoryData.h` (uncommitted, for review); the rest need the encounter or systems code.

| # | Change | Where | Status |
|---|---|---|---|
| 1 | **The Pens:** Skarn escapes at the end instead of dying. He goes over the palisade; add the Broker's wagon line | `the_pens` cleared beat, `a1_pens` | Done 21 Nov. After tearing off his mantle (33%) Skarn breaks off at 15% health; his pack goes with him and the raid counts as won (`Encounter::bossEscapesAt`). Phone-tested |
| 2 | **The First Beating:** a new scripted encounter on the Arms Tribute road. Unwinnable: ends at 20% player health in a cutscene. Removes the carbine, sets `skarn_has_carbine` | A1.4b | Done 21 Nov. A fight on the arms road (`skarn_road`, beacon at -26,-63): Skarn can't drop below half his health (blows show "Blocked"), and the fight ends when yours falls to 20% (`Encounter::endsAtPlayer`). Then back to Haska for his lines. The carbine is on Skarn's back afterwards (`carbine.glb`, 22 Nov). Phone-tested |
| 3 | **Skarn scaling:** Skarn's stats scale to the player's level each time he appears (Pens, Ashgate gate, Tarrow hunt, Anchor Tunnels, Acts 5–6, the Quays) | Encounter code | Done 21 Nov: Skarn spawns at the player's own level wherever he appears (`StoryData::scalesToPlayer`); phone-tested at levels 6 and 7 |
| 4 | **The carbine's return:** at Skarn's last stand, return it with one charged round | A7.4 | Later act |
| 5 | **The Broker never fights.** Dialogue and notes only. His escape is a cutscene unless territory mode has cut off his routes | All acts | Rule |
| 6 | **Tobin:** flag the Act 2 informer choice so Act 4 can reveal him; keep `warden_t2` whatever happens later | A2.8, A4.4 | Later act |
| 7 | **Kill, trial or collar:** the same three-way choice for Tobin, Skarn and the Broker, recorded for the endings | TERRITORY_BRIEF.md §7 | Act 1 done 21 Nov: a dungeon or raid boss that falls in the story (the Collar-Master) asks for the verdict once the scene's lines close. A boss who escapes (Skarn) doesn't. Tobin, Skarn and the Broker come in later acts |
| 8 | **The intake exchange** (Hale, You, Hale, Rewi), using "the collective" | P1, prologue arrival | Done 21 Nov |
| 9 | **Where We Sleep:** Mother Vell's payoff and the free-play switch | A1.7, after `a1_break` | Done 21 Nov |
| 10 | **The Carbine:** the player recovers it from the camp loot, one round left | A1.3b | Done 21 Nov |
| 11 | **Harrow and Tarrow:** Harrow gives his name as he leaves; Tarrow's first scene | A1.8 end, A1.9 | Done 21 Nov (the NPC list still says "The Collar-Smith"; renaming the NPC id needs a save-safe change) |
| 12 | **Mary's prologue seeds:** rework `s_rounds` into Count Them Twice; add `s_backblock`; set `templar_p`, `sentinel_p`, `warden_p`; gate `mary_thread` on two of three | Prologue | Done 21 Nov, the gate too (`Quest::requiresSome`) |
| 13 | **Player pronouns:** Haska's "He went back for the old man" assumes a male player. Use "This one went back" | `a1_deliberation` | Done 21 Nov |
| 14 | **The Broker beside Skarn in A1.1:** Skarn walks the cages a step behind the Broker | `a1_wake` | Done 21 Nov |
| 15 | **Act 1 arrival is empty** (`{}`). A first-visit beat could be the den at dawn | Act 1 zone | Draft lines below for Cameron to approve; not in the game. (A1.1 already plays the moment the player arrives, so the beat would go at the den's first morning, after `a1_deliberation` and before `a1_carbine`) |

**Item 15, draft (Claude, 22 Nov; not approved, not in the game).** The den's first morning:

> You wake on the stream bank with a bear's back for a wall. It hasn't noticed you, or it doesn't mind.
> The two moons are going down over the ravine. Somebody is already cooking.
> Your hand goes to your throat. The collar is still there. It was not a dream.

Haska: Up, Earthborn. Mother Vell doesn't wait breakfast for anyone. Not even for me.

**Mary's thread on old saves:** a save that left the prologue before the three seeds existed is let through to `mary_thread` as before (`Quest::requiresSomeOnlyWith`: the two-of-three gate applies only to saves holding `seeds_v2`, which `p_left` sets).

**The carbine** is a real model now (`carbine.glb`, `tools/props/carbine.py`, Meshy, 24 credits): on the player's back from `a1_carbine` (`has_carbine`) until Skarn takes it, then on Skarn's back (`skarn_has_carbine`). It isn't an inventory item: there's nothing to do with it until A7.4.

**Old saves:** the new steps (`a1_carbine`, `a1_first_beating`, `a1_where_we_sleep`) count as done in a save that has already started the quest after them (`Quest::skipIfStarted`), so they never play out of order.

### Fixes in other docs

1. The Story Bible still says "Hren'dar" in places. Keep Ironblood everywhere.
2. The Story Bible's intake lines say "the bloc". Use "the collective".
3. The Story Bible's Act 3 needs the Atlantis guard (Sam is alive there, canon 14 Nov).
4. The Story Bible's five acts and six-step Mary test are now superseded by the Expansion Plan. Mark them as such, or update the Bible.
5. **Name clashes:** the romance Osric Lane and the sub-lieutenant Clerk-Registrar Osric Dell; the romance Hob Tarrant and the sub-lieutenant Hob Greaves. Rename the sub-lieutenants (TERRITORY_BRIEF.md).
6. **Red Dagny** is "her" in the side quests and romance doc, "his" once in the Expansion Plan. Pick one. This doc uses "her".

### Open canon questions that touch dialogue

| Question | Affects |
|---|---|
| **The Broker's secret: when did the awakening programme start?** He'd have fallen through about 25 years before the game. Proposed: one of the programme's earliest generators tore too wide and the programme wrote him off. Canon doesn't fix the start date yet | A4.3c, A7.7 |
| Saelen against Ileth's canon | ROMANCES.md |
| Which steward Vharn is | A2.11 |
| Kill or free the beasts: keep as a choice? | A3.8, A4.5, endings |
| Is Barzuel's enslavement his own doing, or his stewards'? (C2) | A1.5, A2.11, A7.8 |
| Sanctuary in Act 2 or Act 3 | A3.1 timing |
| Lines for Nate, Selena, Adam, Richard or Ileth, if any | Act 7 |
| Ardan as the voice of the Iron Peace | A7.8 (proposal) |
| Rook's Sam line at the collar wall | A7.1b (proposal) |
| How the resistance treats Ileth, a Cael'haran | Act 7 |
| Season two's shadow-force cell, and whether Corvin Ashby is among them (a book character) | Seasons (EXPANSION_PLAN.md 7) |
| Where Mary's Sanctuary scene sits against Book 2's opening chapter | A3.1 |
| The Honour as the fourth Warden decision | A-Mary (proposal) |
| How many collars before Mary stops teaching | A-Mary |
| Guild names (provisional) | Section 4 |

### Settled since version 1

- Collar-smith: **Harrow**. Bear: **Ommun**. Missing section members: **Sione Latu** and **Jess Moran**. Romance names approved.
- **Hermes stays on Earth.**
- **Tarrow** is Haska's sister's son, free for the game.
- **The Broker's Earth name is Elias Venn.** Skarn takes the carbine and it comes back with one round.
- **A caught Hesk** is gone from territory mode too.
- **The Broker's rooms** leave a chess piece.

### Next pieces to write

- Acts 5 (the Lowmarch) and 6 (the Steppe) in full, with side quests, banter and chatter.
- Reversals for Acts 4, 5 and 6, built on Tobin's intel.
- The full Mary steps 3, 5, 6, 8 and 9, and the Vigil dungeon's name, boss and layout.
- Banter for the romance characters who aren't companions.
- The Frost Troll: keep it near Frostharbour, or retire it.
