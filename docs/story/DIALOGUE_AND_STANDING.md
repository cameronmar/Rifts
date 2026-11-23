# Free Ground: Dialogue, Standing, Mercy and Iron

*Build brief for the coder. Version 3, 24 Nov 2026. Decisions approved by Cameron unless marked [PROPOSAL] or [OPEN].*

*Version 3 adds: loyalty and the last battle (section 9), and the audio section now builds on the game's existing synthesised sounds and `SOUND_CREDITS.md`.*

This covers how the player picks responses, how NPCs and factions feel about the player, what the player's choices make them, what that unlocks, who stands with them at the end, how kills leave bodies or loot piles, and how it all sounds. The lines in `STORYBOARD.md` (project copy: `Free_Ground_Storyboard.md`) will be rewritten to fit this system.

---

## 1. Dialogue choices

- At a choice point the player picks from **2–4 set responses** in a **vertical list**, written in the player's voice: short and practical.
- Each response carries:
  - **Traits:** one or two from section 2.
  - **Size:** small, notable or major.
  - **Conditions** (optional): standing band, Mercy or Iron score, flag, quest, item, order, companion present.
  - **Effects** (optional): set flags, open or close quests, give or take items, move a faction directly.
  - **Override** (optional): a writer can hand-set the standing change for one NPC in a big story moment.
- **No farming.** Each choice point fires once per character. Repeat conversations never change standing or the meters.
- **No dice.** There are no skill rolls. Better answers are unlocked by who the player has been (section 5).
- **No timers** on list choices. Only interrupts are timed (section 6).
- **Hidden vs locked:** ordinary responses that fail their conditions are hidden. **Blue and red responses that fail are shown greyed with a small lock**, so the player can see what a stronger Mercy or Iron would have opened.

---

## 2. Traits

Seven traits. Every response is tagged with one or two.

| Trait | Used for | Feeds |
|---|---|---|
| **Kind** | Helping, comforting, sparing, giving | Mercy |
| **Honest** | Telling the truth when a lie is easier, admitting you don't know | Mercy |
| **Brave** | Stepping forward, standing your ground, taking the risk | — |
| **Funny** | Jokes, teasing, playing along with a bit | — |
| **Practical** | Getting on with the job, the sensible answer | — |
| **Ruthless** | Cruelty, threats, taking what you want, cold maths with people | Iron |
| **Dismissive** | Shrugging it off, "not my problem", rudeness | Iron |

### How an NPC reacts

Each NPC has a taste for each trait: **Loves, Likes, Neutral, Dislikes, Hates.** The change depends on the response's size:

| Taste | Small | Notable | Major |
|---|---|---|---|
| Loves | +2 | +5 | +10 |
| Likes | +1 | +3 | +5 |
| Neutral | 0 | 0 | 0 |
| Dislikes | −1 | −3 | −5 |
| Hates | −2 | −5 | −10 |

Two traits: add both results.

### Starting tastes

Only traits that aren't Neutral are listed.

| NPC | Loves | Likes | Dislikes | Hates |
|---|---|---|---|---|
| Sgt. Rewi | Practical | Brave | Funny | Dismissive |
| Pvt. Hale | Funny | Kind, Brave | Practical | Dismissive |
| Sister Mary | Kind | Honest | — | Ruthless |
| Haska | Funny, Kind | Brave | Dismissive | Ruthless |
| Ardan | Honest | Brave | Funny | — |
| Mother Vell | Kind | Honest | Dismissive | Ruthless |
| Tarrow | Brave | Funny | Practical | Dismissive |
| Ennis Marlow | Kind | Honest | Ruthless | — |
| Harrow | Practical | Honest | — | Ruthless |
| Tamsin | Kind | Practical | Ruthless | — |
| Marra Quell | Practical | Funny | Dismissive | — |
| Grell | Honest, Kind | Funny | — | Ruthless |
| Skarn Grey-Hide | Brave, Ruthless | — | Funny | Kind |
| The Broker | Practical | Ruthless, Honest | Brave | — |

- **The Broker's score is how much he rates you.** High is bad news: he plans harder against you in territory mode.
- **Skarn approving** means he's enjoying the hunt more.
- Minor NPCs (Petersen, Dougie, shopkeepers) take a taste template by type: farmer, merchant, guard, freed captive, etc.

---

## 3. NPC standing

- Every named NPC has a score from **−100 to +100.**
- **Scores don't drift.** They only move when the player does something.
- **Starting scores:** White (0) unless set. Rewi and Hale start at +30 (Green). Ardan starts at −20 (Amber).
- **Witnesses:** NPCs present but not spoken to get half the change, rounded towards zero.

### Bands

| Band | Score | Colour |
|---|---|---|
| Friendly | +25 and up | Green |
| Neutral | −14 to +24 | White |
| Displeased | −15 to −49 | Amber |
| Hated | −50 and below | Red |

### On screen

After a choice, one short line per NPC whose score moved: **"Haska approves"** or **"Haska disapproves"**, coloured by the NPC's band **after** the change. No numbers.

### What each band does

| Band | Effect |
|---|---|
| **Green** | Extra lines and banter, extra side quests, better prices, companion and romance steps open |
| **White** | Normal |
| **Amber** | Curt lines, worse prices, some side quests hidden, companion and romance steps paused |
| **Red** | Refuses all interaction. The only option is **"Why don't you like me?"** The NPC gives the reason and one **amends task**. Finishing it sets them to −40 (Amber) |

### Red exceptions

- **Main-story NPCs** still play their story scenes when Red, in a cold variant, so the main quest can't lock.
- **Enemies** (the Broker, Skarn, lieutenants) show approves and disapproves but never refuse to talk.
- **Companions at Red** leave the party and wait at the den until the amends task is done.

---

## 4. Faction standing

Same range, bands and colours as NPCs. Scores don't drift.

| Faction | Who | Starts |
|---|---|---|
| **The Council** | The Regal Beasts, the den, Sanctuary | Amber (−20) |
| **The Free Cities** | Havenmere, Saltreach, Selvara, Brightwater, Caldor | White (0) |
| **The Ironblood** | Ironblood freedmen (after Act 4) and Harrow's people | White (0) |
| **The Horde** | Sahariel's host on the Horizon Steppe | Amber (−30) |
| **The Deep** | Barzuel's realm, stewards, gate-wardens | Amber (−30) |
| **The Lowmarch** | Zadkiel's land, the Wardens of Harmony | White (0) |

The player's **rank in the resistance** is a separate track.

### What moves a faction

- **NPC choices:** each named NPC belongs to one faction. When their score changes, their faction moves by a quarter of it, rounded towards zero. The witness rule doesn't apply.
- **Quests and actions** can move a faction directly.

### What a faction band does

| Band | Effect in that faction's lands |
|---|---|
| **Green** | Better prices, land can be bought, guards greet you, faction quests open |
| **White** | Normal. Land can be bought |
| **Amber** | Worse prices, no new land, guards watch you |
| **Red** | Barred from towns and gates; guards attack on sight. Amends: a fine at a registrar or a pardon quest, which sets the faction to −40 |

Village founding's "friendly or neutral with the controlling state" means **White or Green** with that faction.

---

## 5. Mercy and Iron (blue and red)

Two meters, like Mass Effect's Paragon and Renegade. **They only ever go up**, and they're separate: a player can build both.

| Meter | Colour | Grows from |
|---|---|---|
| **Mercy** | Blue | Kind and Honest responses. Choosing **trial** after a boss |
| **Iron** | Red | Ruthless and Dismissive responses. Choosing **kill** or **collar** after a boss |

Points per response: small **1**, notable **3**, major **5**. Kill, trial or collar: **5** each. Brave, Funny and Practical don't feed either meter.

*"Iron" also echoes the Iron Peace ending.*

### Blue and red responses

- Some responses are marked **blue (Mercy)** or **red (Iron)** and need a minimum score: `needsMercy: N` or `needsIron: N`.
- **Blue** responses calm, persuade or win people over: the peaceful way through, a better deal, someone saved.
- **Red** responses intimidate or force the issue: the fast way through, at a cost to someone.
- Both should be **better outcomes** than the ordinary responses, in different ways. That's the reward for committing to a path.
- The response text is drawn in blue or red. A locked one is greyed with a lock icon and the meter it needs.

**Threshold guide for writers** (tune in playtesting):

| Act | Typical blue/red threshold |
|---|---|
| Prologue | none (no blue or red options yet) |
| 1 | 10 |
| 2 | 25 |
| 3 | 45 |
| 4 | 65 |
| 5 | 85 |
| 6 | 105 |
| 7 | 125 |

Signature moments (the Broker caught, the Forge Heart) can ask for more.

### Colour note

The standing band Red (Hated) and red Iron responses share a colour but appear in different places: approval lines under the box, response text in the list. If playtesters confuse them, shift the Iron red toward crimson.

### Reputation for the endings

Mercy and Iron replace the old "feared or just" reputation:
- **Just:** Mercy leads Iron by a clear margin.
- **Feared:** Iron leads Mercy by a clear margin.
- **Like him** (like the Broker): the player has collared more than a set number of people. This stays tied to the collar wall, which Mary counts.

---

## 6. Interrupts

Like Mass Effect. During a cutscene, a **blue or red prompt** flashes for about **three seconds**. Tap it to act, or let it pass and the scene plays on.

- Blue example: pulling Hale back from a guard.
- Red example: putting a slaver through a door mid-speech.
- Interrupts carry traits and size like any response, and feed standing and the meters.
- Most interrupts are always available. A few strong ones need a Mercy or Iron score.
- On mobile, the prompt appears on the side of the screen it belongs to: blue left, red right.

---

## 7. Tagged options and interjections

- **Tagged options** only some players see, shown with a tag at the start of the line:
  - **[Farmer]** for the player's Earth background.
  - **[Templar] [Sentinel] [Warden]** for the player's own order. Each order gets its own way through some conversations.
  - **[Fang]**, **[Banner]** etc. for resistance rank.
  - **[Council: Green]** etc. for faction standing.
- **Companion interjections:** a companion in the party can cut into a conversation, and some options only appear if they're present ("Let Grell talk to him").
- **Camp scenes:** Green standing with a companion opens their deeper scenes in `story/CAMP_BANTER.md`.

---

## 8. Kept separate

- **Mary's order flags** stay hidden. They never feed standing or Mercy and Iron, and nothing on screen reacts to them.
- **No-choice story beats** stay that way (e.g. leaving Hale in Ashgate).

---

## 9. Loyalty and the last battle

Like Mass Effect 2's final mission. Standing decides who turns up for the last battle (A7.6) and who comes home from it.

### Companions

| Standing at A7.6 | Result |
|---|---|
| **Loyal:** Green, and their companion quest line is finished | Turns up, survives, and gets a hero moment in the battle |
| **Green** | Turns up. Survives if given a role that suits them |
| **White** | Turns up. Survives only if given a role that suits them **and** the Muster is strong |
| **Amber or Red** | Doesn't come |

### Roles at the war table

Before the battle the player assigns companions to roles. Each role has companions who suit it. Proposed fits [PROPOSAL]:

| Role | Suits |
|---|---|
| Hold the gate | Rewi, Ardan, Grell |
| Lead the beasts | Haska, Tarrow |
| The delvers' tunnels | Grell, Harrow |
| Guard the healers | Marra, Tamsin |
| Lead the freed Ironblood | Hale, Harrow |
| The quays and the ships | Isolde Varr, Hob Tarrant |
| The freed mages' line | Ennis |

Wrong fits aren't banned. They're risky, the way a White companion is.

### The Muster

Faction standing decides which forces come:

| Faction band | Forces |
|---|---|
| Green | Full force |
| White | A token force |
| Amber or Red | None |

- The Council brings the Regal Beasts. The Free Cities bring militias and ships. The Ironblood bring the freed Ironblood.
- A freed Leviathan or Behemoth joins as before.
- **Muster strength** = the forces above plus the share of the territory map the player holds. "Strong" is a threshold to tune in playtesting.

### Deaths

- A companion who falls is **gone for that character's save**. Their epilogue line changes to say so.
- **No fail state.** The battle is won however many fall. What changes is who's left.
- **Book characters never die in the game:** Mary, Rook, Gabriel and the rest of Bastion. [OPEN] any other character the books use.
- A romance partner can fall, like any other companion.

---

## 10. Gifts and favours

- **Gifts** through the NPC's dialogue menu. Each NPC has **loved** and **liked** item types (e.g. Grell: food; Harrow: good ore; Mary: Earth seeds and blue thread; Hale: anything sweet).
  - Loved: +2. Liked: +1. Anything else: 0.
  - One gift per NPC per in-game day.
  - Gifts can't lift an NPC past +50.
  - Gifts don't work on a Red NPC.
- **Favours:** small repeatable tasks an NPC offers at White or above. Each counts as +2 with that NPC. One per NPC per day.
- Gifts and favours don't feed Mercy or Iron.

---

## 11. Bodies and loot piles

- **Things from Earth leave bodies:** people, wolves, dogs.
- **The soul rule** (settled): **beings without a soul crumble; beings with a soul leave a body.**
  - Crumble: orcs, kobolds, lizardmen, Bouda, werewolves, and every other soulless rift creature, in Eden and on Earth.
  - Body: humans (Earth and Eden), Regal Beasts, Ironblood.
  - A being who **earns a soul** leaves a body from then on (Grell; freed Ironblood who choose to fight).
- **The pile:** ash and black fragments plus whatever the creature carried (weapons, hooks, tally knots, coin). This matches the book (a creature bursts "into ash and black fragments").
- **Looting:** the attack/interact button on the pile. It lasts two minutes or until looted, then blows away.
- **Story shots use the pile.** P4: the depot doorway holds an ash pile with the lizardman's own blade standing upright in it.

---

## 12. The dialogue box

- **Text:** signed-distance-field (SDF) fonts, so text stays sharp at every screen size and resolution.
- **Panels:** 9-slice frames, so borders stay clean at any line length.
- **Layout:** speaker portrait and name above the line; the response list below; approval lines under the box.
- **Colours:** NPC name in their band colour; responses white, blue (Mercy) or red (Iron); tags in a muted gold.
- Clean and plain. No heavy ornament.

---

## 13. Audio

### What's already there

- Every sound effect is synthesised by `tools/sfx/make_sfx.py` and listed in `SOUND_CREDITS.md`. The rule stands: **nothing goes in without a clear licence.**
- New effects for this work (a collar's hum and crack, a rift creature crumbling to ash, approval and disapproval chimes, the interrupt prompt) should be made the same way where they can.
- Anything from an outside library or AI tool gets a line in `SOUND_CREDITS.md` with its source and licence.

### Engine

- Voices need streaming, a voice bus with ducking (music dips under speech), and 3D positioning for barks. If the current playback can't do that, move it to **SoLoud** or **miniaudio**: free C/C++, Android and PC, fine beside bgfx.
- Mixing buses: **music, voice, SFX, ambience,** each with its own volume slider.
- Voice files in **Ogg Opus.**

### Voices: AI

- **AI voices** for every speaking NPC. Each character gets a designed voice, kept consistent across the game. Lines are regenerated whenever the script changes.
- **The player is silent.** Their responses are the list.
- **Regal Beasts** get voices processed deeper and less human. Skarn gets a growl layer.
- **Order of work:** barks and combat calls first, then main-story cutscenes, then companions, then side quests and chatter.
- **Size:** about 100 MB per ten hours of speech. Ship voices as an **optional voice pack download** so the base app stays small. Without the pack, the text still shows.
- The voice provider's licence must cover commercial game use, and no voice may imitate a real person. Log the provider in `SOUND_CREDITS.md`.
- **To write:** a voice design note per character (age, accent, pace, texture), taken from the cast list's voice column.

---

## 14. Data the code needs

Sketch only. Match it to `StoryData.h` conventions.

```cpp
enum class Trait { Kind, Honest, Brave, Funny, Practical, Ruthless, Dismissive };
enum class Size { Small, Notable, Major };
enum class Taste { Hates, Dislikes, Neutral, Likes, Loves };
enum class Tone { Plain, Mercy, Iron };   // text colour: white, blue, red

struct NpcDef {
    const char* id;
    const char* factionId;
    Taste tastes[7];
    int startScore;
    bool mainStory;      // Red still plays story scenes
    bool enemy;          // never refuses to talk
    bool bookProtected;  // never dies in the last battle
    const char* voiceId;
    const char* lovedItemTypes[4];
    const char* likedItemTypes[4];
    const char* suitedRoles[3];  // last-battle roles
};

struct StandingOverride { const char* npcId; int delta; };

struct DialogueOption {
    const char* text;
    const char* tag;          // "Farmer", "Templar", "Fang", or null
    Tone tone;
    int needsMercy;           // 0 = no requirement
    int needsIron;
    Trait traits[2]; int traitCount;
    Size size;
    const char* conditions;   // existing condition format
    const char* effects;      // flags, quests, items, faction deltas
    StandingOverride overrides[4]; int overrideCount;
    const char* voiceLine;    // NPC reply audio id
};

struct ChoicePoint {
    const char* id;            // fires once per character
    const char* speakerId;
    DialogueOption options[4]; int optionCount;
};

struct Interrupt {
    const char* id;
    Tone tone;                 // Mercy or Iron
    float window;              // seconds, default 3
    int needsMercy, needsIron;
    Trait traits[2]; int traitCount;
    Size size;
    const char* effects;
};

// Save data, per character
// map<npcId, int> npcScore;
// map<factionId, int> factionScore;
// int mercy, iron, collarCount;
// set<choicePointId> choicesMade;
// map<npcId, day> lastGiftDay, lastFavourDay;
// map<npcId, roleId> lastBattleRoles;
// set<npcId> fallen;
```

Scores clamp to −100…+100. Mercy and Iron have no cap. Alts start fresh on NPC scores, faction scores, Mercy and Iron (PvE progress is wiped for alts).

---

## 15. Open items

1. **Horde and Deep:** can story events push them to Red on their own?
2. **Collar count** that makes the player "like him".
3. **Muster strength** threshold for "strong".
4. **Role fits** for the last battle (section 9 is a proposal).
5. Any other book characters to protect from death in the last battle.
6. Item types each NPC loves and likes.
7. Amends tasks, one per main NPC.
8. Cold variants of main-story scenes for Red NPCs.
9. Voice design notes per character.
10. Pick the AI voice provider and check its licence.
