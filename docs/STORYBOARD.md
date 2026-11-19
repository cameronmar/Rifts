# Free Ground: Storyboard, Cast and Dialogue

*Version 1, 20 Nov 2026. Built from:*
- *the newest book canon: Canon Changes 14, 15 and 16 Nov 2026 (the Arc 3 work), the Arc 3 chat, the Lore Bible Earth (§10g, the free cities) and Magic System Canon V2;*
- *the game docs: Story Bible v2 (rev 82), Systems Design ("Living in Eden", rev 32), the Races of Eden sheet, the Canon Register;*
- *the live `StoryData.h` (19 Nov 2026).*

*Where the game's Story Bible is older than the book canon, the book canon wins, and this doc says so where it matters.*

This is the working script for the game. It's meant to be opened in other sessions as the reference for writing more scenes, barks and quest text. It covers:

1. How to use this doc (tags, voice rules)
2. The cast list, with voices
3. The storyboard, act by act, with every scene's dialogue
4. Free-play dialogue (guilds, the counter, villages, PvP notices)
5. Fixes the code needs and open questions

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
| **Two more of the section** | **[OPEN]** Names to come. | — | Prologue (background) | Scattered. Finding them is a side chain |
| **Hermes** | A Warden. Book character: Rook's teacher at Prime. In the free cities the Wardens answer rifts from the shadows (Earth bible, proposed). | Humour from age, competence and precision. Dry without being silly. Never clowns through grief. "Please don't salute." | Prologue | Says he'll come and find them. **[OPEN]** whether he does |

### Act 1: the steppe

| Character | Who | Voice | Model notes |
|---|---|---|---|
| **Haska** | Regal dire wolf. Grey, darker saddle, notched left ear. Vouches for the player. Companion from Act 1. | Warm, blunt, teasing. Gallows humour. "The pay is terrible." | Four-legged rig. Concept: `Regal_haska4.jpg` |
| **Ardan** | Regal lion. Near-black ash-streaked mane, claw scars across the nose. The council's sceptic. | Suspicious, terse, fair. Praise comes as one grudging word: "Hm. Good." | Four-legged. `Regal_ardan4.jpg` |
| **Mother Vell** | Regal elephant, eldest of the Council. One tusk broken short and capped in silver, faded blue shawl knotted with tokens. | Slow, final. Calls the player "child". Remembers everything word for word. | Four-legged. `Regal_vell4.jpg` |
| **The bear** | **[OPEN] needs a name.** Dark brown, pale spear scar on the chest. | Doesn't speak in Act 1. Pulls doors off cages. | Four-legged. `Regal_bear4.jpg` |
| **Ennis Marlow** | Tribute mage from Frostharbour, twenty years collared. The player's teacher. | Gentle, worn, exact. Short sentences. Touches his collar when he's thinking. | Human, old, ring of scar under the collar |
| **The Collar-Smith** | Ironblood smith. Old, grey-bearded, forearms scarred white, tool roll across the chest. Armbands worn so long the skin has grown round them. **[OPEN] needs a name.** | Plain craftsman's talk. Guilty and dignified. Built one weakness into every collar on purpose. | Ironblood male |
| **Tamsin** | Freed captive from a drover family. Makes salve from steppe sage. | Practical, frightened, kind. | Eden human |
| **The Broker** | Buys captives for the Deep. Fine coat too warm for the steppe, rings, a tally board. | Polite and bored. People are stock. | Eden human |
| **Skarn Grey-Hide** | Werewolf commander, raid boss of the Pens. 2.7 m, mantle of stitched grey hides, one ear gone, war axe. | Cruel and pleased with himself. | Werewolf, named |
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

### Acts 3 to 5

| Character | Who | Voice |
|---|---|---|
| **A chain-warden** | Ironblood keeper of the sea-chain. Drowned Forge boss. Salt-stained bronze helm, chain wrapped round the arms. | Few words. Banded. |
| **The Leviathan** | Primordial sea beast, bound and drained by the sea-chain. | No speech. Sound and movement only. |
| **The Bronze Giant** | Barzuel's 12 m colossus. Anchor Tunnels boss. | Furnace roar. No speech. |
| **The Behemoth** | Primordial land beast, bound by the hill-chain. | No speech. |
| **Rook** | Bastion, from the books. Wind; green ward with branches in the light; air rope. Companion in Act 5. | Dry, warm, self-defensive, like a sibling. Short flat answers. Jokes when he's scared, when someone's hurting, or when a silence is about to get unbearable. Calls friends "brother". |
| **Gabriel** | Archangel, from the books. Companion in Act 5. | Talks fast with no pauses, amused, loves teaching ("a quarter step ahead of where it expects you"). Says what he shouldn't, then catches himself: "I am restrained." |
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

### Prologue: The Long Paddock (levels 1–3)

**Zone:** Canterbury Silo Line, Earth. Hub: the Levy Post.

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
| `s_rounds` | Spilled Rounds | Rewi | Pick up three spilled charged rounds. "Count them twice." |
| `s_door` | Bar the Door | Mary | Hold the depot door. "Nobody ever thinks to guard the paperwork." |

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
- **Camera:** the Horizon Heart, a crystal the size of a church, hauled on ropes by a hundred kobolds → the Broker and a Bouda walking the cages.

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
*(if went back)* Haska: He went back for the old man. Leashes don't do that.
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

**Note for writers:** Haska is written "he" in the code. The race sheet doesn't fix Haska's sex. Keep "he".

#### A1.4 · The Arms Tribute (`a1_tribute`) [IN GAME · DRAFT]

Haska: The host sends wagons west every week. Arms, it says. Tribute. Nobody's ever looked inside.
Haska: Thin out the guards on the road, and we'll find out what they're carrying.

> Haska noses a crate open. It's full of collars, packed in straw.

Ennis Marlow: That mark. I've worn it twenty years.
Haska: Whose is it?
Ennis Marlow: Barzuel's.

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
*(both_paths)* Haska: Both. He wants both. I like him.

**Design note:** whatever the answer, the main quest stays open. The war only moves when the player follows it ("the world waits"). Unlock: the den job board, the forge, the road to Havenmere.

#### A1.8 · The Pens (`a1_pens`), raid [IN GAME · DRAFT]

- **Boss:** Skarn Grey-Hide. Phases at 66% (calls the pack) and 33% (tears off his mantle).

Mother Vell: One collar broken. Now we know it can be done.
Mother Vell: The pens hold every captive the host has left. We take them all, tonight.
Skarn Grey-Hide: The Earthborn came back. Good. I like it when they come back.
Skarn Grey-Hide: Pack! To me!
> Skarn tears off his grey mantle. He isn't calling the pack any more.

After the boss [NEW]:
> The cages stand open. Mary walks the line of freed captives with her ledger, counting. When she gets to the end, she goes back and counts them again.
Sister Mary: Forty-three. Nobody left.

**Act 1 ends on a question** [IN GAME]:

- **Camera:** dawn. The collar-smith shouldering his tool roll at the den mouth.

The Collar-Smith: Every collar in Eden hangs on two chains. Nobody's ever seen where they go.

**Suggested addition** [NEW], so the player knows why he's leaving:

You: Come with us. You're free.
The Collar-Smith: I'm banded. Nobody in the Deep is free until the bands come off. I'll keep my anvil warm till then.
> He walks west, toward the Anvil Range. He doesn't look back.

#### Act 1: Mary's test, step 1: Thread (`mary_thread`) [IN GAME]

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
| `s_iron` | Iron for the Smith | Collar-Smith | Unlocks the forge. "Make something that's yours." |
| `s_hale` | Hale's Trail | Mary | The broker's records: "The Deep. The Anvil road." |
| `s_ore` | Ore for the Forge | Collar-Smith | Gives the pick. Six iron ore. [DRAFT] |
| `s_steel` | Steel in the Downs | Collar-Smith | Four steel ore. Points to mana crystal past the north gate. [DRAFT] |

---

### Act 2: The Deep (levels 10–20) [NEW]

**Zones:** the Free Cities (Havenmere first) and Barzuel's borderlands. Ashgate under the Anvil Range.
**Act shape:** rank Runner → Fang. House, first businesses, guilds. Ends on cost and decision: you leave Hale behind.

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

#### A2.2 · The Tithe Column (`a2_column`)

- **Play:** free a tithe column of collared mages bound for the Deep.
- **Choice:** by force, or buy it out (costs gold the player won't have later).

Ennis Marlow: Twelve of them. I can hear their collars from here.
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

#### A2.6 · The Garden (`mary_garden`), Mary's test step 3 and Templar decision 2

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

#### A2.7 · The Letter (`mary_letters`), Mary's test step 2 and Warden decision 1

- **Play:** carry letters from freed captives to their families. One letter is Mary's, addressed to no one, in a script nobody in Eden can read.
- **Choice:** read it, or keep it safe unopened.

Sister Mary: Would you keep this one for me? It doesn't need delivering.
You: Who's it for?
Sister Mary: Nobody you'd know.
- *Read it* → the script is unreadable. No flag.
- *Keep it, and don't ask* → `warden_t1`.

#### A2.8 · The Informer (`a2_informer`), Warden decision 2

- **Where:** the den at night. A freed captive, Tobin [NEW name, change freely], finds the player alone.

Tobin: I need to tell someone. When I was in the tribute city, I gave the garrison names. To eat. Two of them are in this den.
Tobin: Nobody knows. Do what you want with it.
- *Tell the council* → no flag. Ardan deals with it.
- *Keep his secret, and give him his chance* → `warden_t2`. You: "Then don't give them any more names." Tobin: "I won't. I swear I won't."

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

- **Where:** the third hall. Hale at an anvil beside the collar-smith.
- **Camera:** sparks → Hale's back → he turns, sees the player, keeps hammering in time so nobody notices.

Pvt. Hale: Don't stop. Walk like you're carrying something heavy.
You: I'm getting you out.
Pvt. Hale: You're late. I did all the dishes.
The Collar-Smith: His collar's bound to the Heart itself. Cut it here and it kills him.
You: Then I'll find another way.
Pvt. Hale: Yeah. You will. Go and find it.
You: I'm not leaving you here again.
Pvt. Hale: You're not leaving me. I'm staying. There's a difference. I'm on shift.
Pvt. Hale: Go on, Farmer. Before Vharn does his rounds.

- **Act 2 cost:** the player has to walk away. There's no choice button. [Bible: "The game makes you, and he tells you to."]

#### A2.11 · Ashgate's Foundries (`a2_vharn`), dungeon

- **Boss:** Overseer Vharn.

Overseer Vharn: You think the bands are cruel. Look at the halls. Nobody starves. Nobody's idle. Nobody's afraid.
You: Nobody chooses.
Overseer Vharn: Choosing is how people starve.
*(at 33% health)* Overseer Vharn: Wardens! The quota! Hold the quota!

#### A2.12 · The Forge Heart (`a2_heart`)

- **Camera:** from a high gallery: the Forge Heart, a furnace of light → two chains of light leaving it, one west toward the sea, one north toward the hills.
- **Play:** escape. No raid: you get out alive.

The Collar-Smith: There. West to the sea, north to the hills. That's where they go.
You: What's at the end of them?
The Collar-Smith: Something that was never meant to be held.

---

### Act 3: The Leviathan (levels 20–28) [NEW]

**Zones:** Sanctuary, the coast, Saltreach, the Endless Sea. Rank **Packleader** on breaking the sea-chain.

**Guard for the whole act:** Sam is alive in Atlantis, by the Riven Lake, and nobody knows. Keep the sea campaign on the Endless Sea, west of Saltreach. Atlantis and its navy can be mentioned (they refuse tribute and hold the Riven Lake), but the player doesn't go there in this act, and no line may hint at a boy from Earth pulled out of the water.

#### A3.1 · Sanctuary (`a3_sanctuary`)

- **Where:** Sanctuary, under Remiel's law.
- **Camera:** stretcher-bearers coming in from the far gate → strangers from Earth, one unconscious → Mary goes very still. Keep the cohort small in frame and out of focus. The player only sees a group of young people.

**Lines from the Bible** [IN GAME text]:
Sister Mary: That's Nathaniel.
You: You know him?
Sister Mary: I put him to bed every night until he was ten.

> Mary goes to them. You're not asked to follow.

**Rule:** that is all the player learns here. No names but "Nathaniel", no explanation. What Mary tells the children belongs to the books. This is the opening of Book 2 (Nate wakes in Sanctuary), so the scene must match that chapter when it's drafted.

#### A3.2 · The Walk (`mary_walk`), Mary's test step 5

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

Shipwright [NEW]: You want ships for the open sea? Nobody sails past the reefs. Things live out there.
You: One thing. And it's chained.
Shipwright: Chained's worse. Chained things are angry.

#### A3.4 · Vespers (`mary_vespers`), Mary's test step 4 and Sentinel decision 2

- **Camera:** dusk, a ring of freed captives, Mary praying aloud.

> She prays in a language you've never heard, and you understand every word. Marra's lips move along with it in her own tongue. So do Grell's.

Sister Mary: What did you hear?
- *"Nothing. It was just words."* → no flag.
- *"A prayer for the captives."* → no flag. *(too sure)*
- *"I'm not sure. I think I understood it."* → `sentinel_t2`. Sister Mary: "That's what most people hear."

#### A3.5 · The Broken Rule (`a3_officer`), Templar decision 3

- **Where:** a free-city garrison. Someone in the resistance broke curfew; the officer wants someone punished.

Garrison Officer: One of yours was on the walls after the bell. Someone's taking ten lashes for it. I don't care who.
- *Name the one who did it* → no flag.
- *Refuse* → no flag. The resistance is fined.
- *Volunteer yourself* → `templar_t3`. Marra Quell, after: "Hold still. You're an idiot."

#### A3.6 · The Honour (`a3_honour`), Warden decision 3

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

#### A3.9 · Half the Collars (`a3_flicker`), act ending: reversal

- **Camera:** cut across Eden. Collars flickering on necks in a tribute city, on the steppe, in the third hall at Ashgate. Hale looks at his. → Ashgate, deep: a hand on the Forge Heart (Barzuel, never fully seen) → twelve bronze giants uncurling.

Ennis Marlow: My collar. It went quiet. Just for a breath.
Haska: Then he felt it too.

---

### Act 4: The Behemoth (levels 28–36) [NEW]

**Zone:** the central hills. Bronze giants hunt the resistance. Rank **Banner** on breaking the hill-chain.

#### A4.1 · The Lesson (`mary_lesson`), Mary's test step 6

Can play in Act 3 or Act 4, at the player's house.

Sister Mary: Spar with me. Once.
You: Mary, I don't want to hurt you.
Sister Mary: That's kind.

> She disarms you three times. Each time is different: once behind a wall of light, once from a place she wasn't standing, once straight through your guard.

What she says next depends on the trials:

**Undivided (both trials passed):**
Sister Mary: You stand in front of people, you keep what isn't yours to tell, and you say what you see. I'll teach you all three.

**Dual order (one trial passed):**
Sister Mary: I can teach you one more way. It's the one you've already been living.

**A blessing (neither):**
Sister Mary: You're a good soldier.
> She presses something into your hand. A small blue stitch on a scrap of cloth. It stays warm.

**Rule:** nobody names the orders here. The skill tree just grows a column with no title.

#### A4.2 · The Scouting Report (`a4_scouting`), Sentinel decision 3

- **Where:** the council in the hills. The player's scouting run shows a thing the council won't want to hear (the giants are guarding the anchor, not hunting the dens).

Ardan: Well? Are they coming for the dens?
- *Tell him what he wants to hear* → no flag.
- *Report it straight* → `sentinel_t3`, Ardan's favour drops.
  You: No. They're guarding the anchor. The dens were never the target. We moved everyone for nothing.
  Ardan: We moved everyone on my word.
  Ardan: Hm. Next time, tell me sooner.

#### A4.3 · The Anchor Tunnels (`a4_tunnels`), dungeon

- **Boss:** the Bronze Giant.

Sgt. Rewi: Whoever built that thing never had to fight it.
Grell: Whoever built it didn't build it to be fought. They built it to win.
Sgt. Rewi: Thanks, Grell.

#### A4.4 · The Hill-Chain (`a4_hill_chain`), raid

- **Boss:** the Behemoth, bound.
- **Choice:** kill or free. Same rules as the Leviathan.

Grell: It's very big.
Marra Quell: Thank you, Grell.
Grell: I thought someone should say it.

#### A4.5 · Every Collar (`a4_open`), act ending: reveal

- **Camera:** the chain breaks → a sound like every bell at once → cut, cut, cut: collars falling open across Eden → the den: Ennis's hands lighting for the first time in twenty years → Rewi's collar dropping in the dust → Ashgate: Hale and the collar-smith standing up from their anvils, bands sliding off the Ironblood around them.

Ennis Marlow: Oh. I'd forgotten.
> Light runs between his fingers. He laughs, and can't stop.

Pvt. Hale: *(Ashgate, to the hall)* Right. Who wants to stop working?

#### A4.6 · Hale Rises (`a4_hale`)

- **Where:** the Deep, the Ironblood uprising beginning. Hale at the head of a crowd of freed Ironblood.

Pvt. Hale: Farmer! Took you long enough.
You: You told me to go.
Pvt. Hale: I tell you lots of things. You never listen to the good ones.
Pvt. Hale: Did you do the dishes?
You: No.
Pvt. Hale: Unbelievable.

#### A4.7 · The Freed Ironblood (`a4_ironblood`)

- **Choice:** arm the freed Ironblood, or send them to safety.

The Collar-Smith: They've never chosen anything. Not once. Now they're choosing whether to fight.
- *Arm them* → those who choose to fight earn souls in the choosing, and the Muster grows.
- *Send them to safety* → they live.

The Collar-Smith *(either)*: Whatever they choose, it's theirs. That's the first thing that's ever been theirs.

---

### Act 5: The Anvil (levels 36–40) [NEW]

**Zone:** Barzuel's Deep. Rank **Marshal of the Free** on the council's vote. The intersection with the books.

#### A5.1 · The Cohort (`a5_cohort`)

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

#### A5.1b · The Collar Wall (`a5_wall`) [NEW] **[OPEN: needs Cameron's yes]**

Optional scene at the player's house, if Rook comes there between missions. It's the one place Sam is allowed into the game: through Rook's grief, which is how the book uses him.

> Rook stands in front of the collar wall for a long time.
Rook: We've got a wall like this. Names cut in it.
You: Anyone you knew?
Rook: My little brother.
> He reads a few more of the names on the collars, then turns away.
Rook: Yours is better. Yours is the people who got out.

#### A5.2 · Opening the Way (`a5_missions`)

Missions that use the Act 2 knowledge of the Deep: the delvers' tunnels, the third hall, the quays at Cinderhithe. Sample barks:

Rook: Left or right?
You: Left.
Rook: You said that like you know.
You: I do.
Rook: That's new. I like it.

Gabriel: You see? That's all stealth is. You don't have to be silent. You only have to be a quarter step quieter than they're listening for.

#### A5.3 · The Gate of Ashgate (`a5_gate`)

- **Camera:** the gate with its carved line, *Each gives what he can* → the cohort splitting off toward Barzuel → the player turning to the gate.

Rook: This is where we split up.
You: Go. We'll hold the gate.
Rook: Don't die. I've only just met you. It'd be a waste.

#### A5.4 · The Last Battle (`a5_battle`)

- **Play:** the player leads the Muster. Top-down battle view. What turns up depends on the Muster: free-city militias and ships, Regal Beasts, freed mages, freed Ironblood, and the Leviathan or Behemoth if they were freed.
- **Camera:** the Muster cresting the hill under the player's banner.

Mother Vell: Every banner on that hill is here because you asked, and nobody made them.
Haska: The pay's still terrible.
*(if Leviathan freed)* > Out past the reefs, something very large surfaces, and stays.

**Rule:** the cohort's fight with Barzuel is the book's. Show it only as light and sound from inside the mountain.

#### A5.5 · The Forge Heart (`a5_heart`): the last choice

- **Where:** the Forge Heart chamber. The collar-smith beside the player.
- **Camera:** the Heart, quiet now, both chains gone → the player's hand on the control.

The Collar-Smith: It still works. You could forge a collar tonight and it would hold.
Ardan [NEW proposal: Ardan voices the Iron Peace]: Keep it. Only for the worst of them. Slavers. The broker. Skarn's kind.
Haska: That's how it starts, Ardan.
Ardan: I know how it starts. I'm asking how it ends.
> The Heart hums. Under the hum, a voice you've never heard says it calmly, like a rule: *Each gives what he can.*

- *Break it* → the free endings.
- *Keep it, only for the worst* → The Iron Peace.

#### Endings (narration)

| Ending | Needs | Closing lines |
|---|---|---|
| **Free Creation** | Break the control; both beasts freed | > The Heart goes dark and stays dark. Nobody in Eden will ever forge a collar again. Out at sea, and in the hills, something old goes back to being wild. |
| **The Marshal** | Break the control; high rank and a strong Muster | > The Free Cities have never agreed on anything. They agree on you. |
| **Homecoming** | Break the control | Gabriel: "There's a road back. It's not a nice road, but it goes there." Sister Mary: "I'm staying. There are still collars." > The collar wall stays behind in the house. |
| **The Iron Peace** | Keep the control | > A few collars, for those who deserve them. Then a few more. The last thing you see is the collar wall, with new names on it. |

No ending is a fail state.

---

## 4. Free-play dialogue [NEW]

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

### Fixes the code needs

1. **The intake exchange is missing.** `StoryData.h` arrival for the prologue ends at "Which is basically a farm." Add the Bible's five lines (Hale, You, Hale, Rewi) from P1.
2. **Act 1 arrival is empty** (`{}`). A first-visit beat could be the den at dawn. Low priority.
3. **Mother Vell's terms have no payoff.** Add scene A1.7, Where We Sleep. It's also the right place for the free-play switch.
4. **CODER_PROMPT.md** says "bgfx or Diligent". Cameron chose bgfx. Update the line.
5. The Story Bible still says "Hren'dar" in places. The code already uses "Ironblood". Keep Ironblood everywhere.
6. The Story Bible's intake lines say "the bloc". Use "the collective" (Arc 4 canon) when they go in.
7. The Story Bible's rule "Sam lives only in Rook's grief" still holds, but its reason has changed: Sam is believed dead and is alive in Atlantis (canon 14 Nov). Add the Atlantis guard to the Bible's Act 3.

### Open canon questions that touch dialogue

| Question | Affects |
|---|---|
| The collar-smith's name | Every scene with him |
| The bear's name | Act 1, the raid |
| Which steward Vharn is | A2.11 |
| Names for the two missing section members | Side chain |
| Kill or free the beasts: keep as a choice? | A3.8, A4.4, endings |
| Is Barzuel's enslavement his own doing, or his stewards'? (C2) | A1.5, A2.11, A5.5 |
| Does Hermes come back, as he promised? | Possible Act 3–5 scene |
| Sanctuary in Act 2 or Act 3 | A3.1 timing |
| Lines for Nate, Selena or Adam, if any | Act 5 |
| Ardan as the voice of the Iron Peace | A5.5 (proposal) |
| Rook's Sam line at the collar wall | A5.1b (proposal) |
| How the resistance treats Ileth, a Cael'haran | Act 5 |
| The shadow force's survivors cross into Eden with a rift generator (canon 14 Nov). Does the game meet them? | Possible Act 4–5 side chain, or a later expansion |
| Where Mary's Sanctuary scene sits against Book 2's opening chapter | A3.1 |
| Guild names (provisional) | Section 4 |

### Next pieces to write

- Act 2–5 side quests (about 15 per act, like Act 1).
- Companion banter: Haska, Marra, Grell, Rewi, Hale.
- The two missing section members' side chain.
- The Frost Troll: keep it near Frostharbour, or retire it.
