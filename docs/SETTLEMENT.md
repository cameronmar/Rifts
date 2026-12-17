# Free Ground: the player's settlement

*19 Nov 2026. Designed with Cameron in one session and built the same day on the `town-building` branch. It's the solo half of [BandCamp.md](BandCamp.md), and the start of "Living in Eden" item 6 in [CODER_PROMPT.md](CODER_PROMPT.md). Numbers, names and models are placeholders.*

## The idea

Once your collar is broken you can found a settlement of your own on the downs above the den's head. It's a place, not a menu: you go there, walk up to a plot and build on it. Each building is the home of a system the game already has, so building the town up is how those systems get better.

- **Solo:** it stays your settlement.
- **You create a Band:** it becomes the Band hub.
- **You join a Band:** you keep your settlement and lend its output and builders to the Band's hub (section 8).

## How the player uses it

| Step | What happens |
| --- | --- |
| Unlock | Completing **Break Your Collar** (`a1_break`) |
| Go there | HQ, then **SETTLEMENT** (bottom left). It puts you on the site. Refused mid-fight or mid-scene |
| Found it | On the site a **Found a settlement** button shows. Founding is free and raises the Hall |
| Build | Walk to a plot. A button named for it shows (**Farm**, **Houses**...). It opens that one building: its next level, cost and timer |
| Use it | A finished Blacksmith's panel takes you into the smithy (section 6); the Trader's Hut the market and the food sale; the Healer's Tent heals; the Mine Works hires miners |
| Put people to work | The Hall's panel is where labour is set: farmers, miners and builders, a person at a time |
| Overview | The Hall's panel also lists every building and what's under way |

Still to do: an NPC who offers the founding (the other door Cameron asked for), and a Band option in the HQ.

## The building screen

Tapping a plot's button opens that building's own screen (`BuildingScreen.kt`), in the forge's style. It replaced the plain blue list on 19 Nov.

- **The picture:** the building behind everything (`assets/ui/buildings`, rendered by `tools/settlements/building_pictures.py` from the host's camp set, the same stand-ins the plots use).
- **Cost boxes:** one each for gold, bars, components, the builders the level is sized for, and the time. A box lights when you have enough. Builders aren't a price: fewer than the crew is slower, and only none stops the build.
- **Down the left:** the town's people (with farmers, miners, idle and food) and its builders.
- **In the middle:** what the building does now and at the next level. While a level goes up, a bar fills as the builders work, with the time left. A level that finishes while the screen is open goes off in a burst of light and sparks.
- **Below:** BUILD, UPGRADE or CANCEL, and what a finished building is for (ENTER the smithy, TRADE, REST, SELL food).
- **At the Hall:** the three jobs, each with − and + to move a person at a time.

## Where it is

The steppe (`StoryData::kSteppe`), centre (-76, -2): the downs just north-west of the ravine's head. The Hall is at the centre and the ten other plots ring it at 13 m, starting due east with the Houses and then the Farm, so their rows run east and south-east: the only open ground that far out (the den's ravine is to the north-east, its rim 19 m from the Hall; the hand-mined iron veins are south and south-west; the downs rise to the west). The ground is dead level out to 40 m from the Hall and eases back into the downs by 52 m. **Plots are fixed**: you choose what to build, not where. Houses and farms run out from their plots in two rows, one more piece for each one built.

`Settlement::detail::freeGround()` lists every plot's pieces; they're hidden behind `town:` gates the Renderer answers from the character's town. The models are stand-ins from the host's camp set (the Hall is a war tent with the host's banners). An empty plot shows a short fence; a level under way shows crates and sacks.

## Safe ground

The settlement is an **exclusion zone**: no enemy can come within 36 m of the Hall. This is now a general rule (`Renderer::safeZones()`), and the camp's fire uses it too:

- No enemy can enter a zone; one that tries is held at its edge.
- No roaming pack starts on a player inside a zone or within 6 m of it.
- The settlement's ground is a zone from the day the collar breaks, founded or not.
- A pack that chased the player in gives up after 4 seconds, and none comes for 20 seconds.
- Story fights are the exception: they happen where they happen.
- Inside a zone counts as a safe place, so the forge works there.

A new safe town is one more line in `safeZones()`. The den's ravine is not a zone yet: packs don't start there, but one already chasing you can follow you in as far as the fire.

## The Hall, people and labour

**The Hall is the main building.** Its level decides how big the town can get:

| Hall level | Houses allowed | Farms allowed | Other buildings up to |
| --- | --- | --- | --- |
| 1 | 2 | 2 | level 1 |
| 2 | 4 | 4 | level 2 |
| 3 | 6 | 6 | level 3 (and two builds at once) |
| 4 | 8 | 8 | level 4 |
| 5 | 10 | 10 | level 5 |

The Hall itself is gated by rank: level 2 Sergeant, 3 Captain, 4 Major, 5 Colonel.

**Population has a limit, set by housing and food:**

- **Housing:** the 5 founders, plus 5 for every house.
- **Food:** what the farms' farmers grow, at 1 food per person an hour.
- **The limit is the lower of the two.** The population moves one person toward it every 5 minutes, up or down, and never falls below the 5 founders.

**Labour is set at the Hall.** People do nothing until they're given a job:

| Job | What they do | How many |
| --- | --- | --- |
| Farmers | 3 food an hour each | 2 to a farm |
| Miners | Dig coal and ore (section 5) | 4 to a Mine Works level |
| Builders | Raise the buildings | Any number |
| Idle | Nothing | Whoever's left |

- **Builders make builds go.** Every build is sized for a crew. That crew takes the listed time; more builders are faster, up to twice as fast; fewer are slower; with none it stops. Builders are shared between the builds under way.
- If the population falls below the number at work, builders are stood down first, then miners, then farmers.
- A full farm (2 farmers) feeds 6 people: its own two and four more. So a town needs about one farm for every house to fill its houses.
- Spare food is stored (100, +200 per Storehouse level) and sells at the Trader's Hut for 2 gold each, +10% per hut level.

## Buildings

| Building | What it does | Grows by | Hooked up? |
| --- | --- | --- | --- |
| Hall | The main building: limits, and labour | Level 1 to 5 | Yes |
| Houses | Housing | One more house: +5 people. Up to 2 per Hall level | Yes |
| Farm | Food | One more farm: work for 2 farmers. Up to 2 per Hall level | Yes |
| Mine Works | The mine (section 5) | Level: +4 miner places, +10% output, a rarer find | Yes |
| Blacksmith | Smelter and forge (section 6) | Level: a rarer bar it can smelt | Yes |
| Trader's Hut | The market; sells food for gold | Level: +10% food price | Food price yes; stock and prices no |
| Storehouse | Food cap; a stash | Level: +200 food | Food cap yes; stash no |
| Healer's Tent | Free healing in town | Nothing yet | Heals; levels add nothing |
| War Room | Missions | | No |
| Training Yard | The squad | | No |
| Collar Room | A room of the Hall, not a plot: +1% XP for each collared enemy's name on the wall | 5 more pegs (up to +5% more) for each Hall level | Yes |

## Costs

Levelled buildings (everything but houses and farms):

| To reach level | Gold | Bars | Components | Crew it's sized for | Time with that crew |
| --- | --- | --- | --- | --- | --- |
| 1 | 500 | none | 0 | 2 | 1 min |
| 2 | 2,000 | 50 iron | 5 | 3 | 15 min |
| 3 | 8,000 | 50 orichalcum | 20 | 5 | 2 h |
| 4 | 30,000 | 50 titanium | 60 | 8 | 8 h |
| 5 | 100,000 | 50 adamantium | 150 | 12 | 24 h |

- The Hall costs double.
- **The nth house or farm:** 400 x n gold, 5 x (n - 1) iron bars, a crew of 2, 2 x n minutes.
- One build at a time; two once the Hall is level 3. A build can be cancelled for a full refund. No pay-to-skip.
- Builds run in real time, including while the game is closed.

## 5. The mine

The mine is worked by the town's own people: miners are set at the Hall, 4 to a Mine Works level. Every level also adds 10% output, and is a milestone where the mine finds something rarer at half the rate of the find before:

| Mine Works level | Starts finding | Rate, against iron |
| --- | --- | --- |
| 1 | Coal and iron ore | 1 each |
| 2 | Orichalcum ore | 1/2 |
| 3 | Titanium ore | 1/4 |
| 4 | Adamantium ore | 1/8 |
| 5 | Mithril ore | 1/16 |

A miner digs 5 coal and 5 iron ore an hour before the level bonus. Coal and mithril are new (`MetalType::COAL`, `MITHRIL`). The HQ's old Mines station (miners hired for gold) is separate and unchanged.

## 6. The Blacksmith: the smithy

The Blacksmith's panel has one button, **ENTER**. It takes you into the smithy's shopfront (`SmithyScreen.kt`): a picture of the shop from the door, with the smelter in the left bay, the shop counter in the middle and the forge in the right bay. Tap the part you want. Every way into a forge now comes here first: the Blacksmith, the HUD's FRG button, the Collar-Smith and the forge test mode. The forge and the counter close back to the shopfront; LEAVE goes back out.

- **Smelter:** ore + coal → bars, ten a press. Bars are what buildings cost and what the forge uses. The smelter belongs to the settlement's Blacksmith: reached from anywhere else (the den's forge), the smelter says there isn't one yet.
- **Counter:** the market, for now. What a smith's own counter should sell is open (question 9).
- **Forge:** the forge screen, at the anvil (`ForgeScreen.kt`). Five boxes sit over the anvil: what to make, the technique, the metal, the mana stones and the properties. Tap a box to choose from what you have. With the piece and the metal placed, the range each stat can land in shows over the anvil. Then **FORGE BY HAND** (strike the steel on the anvil: your blows decide where each stat lands in its range, and Luck can carry it past the top) or **AUTO FORGE** (no anvil: steady, middling work, and no chance for Luck). The finished piece comes off the anvil in a burst of light and sparks, with where each stat landed. **RANK UP** on the same screen opens section 7. Mithril is the final metal: it's on the forge's metal row, and needs General rank and a master smith (Smithing 120 on the forge's scale).
- **Item pictures:** `tools/ui/item_icons.py` renders `assets/ui/icons`: the four mana stones, the six bars and coal, and one picture for each weapon, shield and armour type. Weapons and armour are rendered from the game's own models (armour from the Templar's plate); the crossbow, pollaxe, plain shield and helm have no model yet and are built from simple shapes. The forge and rank-up screens use them; the inventory and the shop don't yet.
- The picture is a Blender render (`tools/forge/shopfront.py`, which borrows the materials and the anvil from `smithy.py`). It's a first pass: the smelter's mouth and the ingots are overexposed.

| Bar | Ore | Coal each | Blacksmith level |
| --- | --- | --- | --- |
| Iron | Iron | 1 | 1 |
| Steel | Iron | 2 | 1 |
| Orichalcum | Orichalcum | 2 | 2 |
| Titanium | Titanium | 3 | 3 |
| Adamantium | Adamantium | 4 | 4 |
| Mithril | Mithril | 5 | 5 |

## 7. Ranking a weapon up

A player can keep their first weapon for the whole game. Ranking it up is harder than buying a better one, and ends up much stronger. It's on the forge's **RANK UP** screen (`RankUpScreen.kt`) and replaces the old one-press upgrade. The screen is the anvil with three boxes over it: the weapon, the mana stone and the material. Tapping a box opens your own weapons (in hand or in the inventory), stones or bars to choose from; the material has to be the metal the weapon's rank takes. With all three placed, the rank and the attempts show: one pip an attempt, filling as they're spent, the last ringed in gold because it can't fail. A rank gained goes off in a burst of light and sparks. Rules: `WeaponTempering.h`.

- A weapon has a rank from 1 to 10 in one metal, starting in steel.
- Each attempt costs bars, a mana stone and gold, spent whether it works or not. Smithing and Luck are rolled; a better stone helps.
- There are two ways to make the attempt. **STRIKE THE STEEL** plays the anvil (three blows) and your hitting counts: the average of the blows moves the chance, from +15% for perfect blows through nothing at 40% accuracy to −10% for misses. **AUTO RANK UP** skips the anvil and leaves the chance to Smithing, Luck and the stone.
- Attempts are capped and the last always works: 5 for rank 1 to 2, 7 for 2 to 3, two more each time up to 21.
- At rank 10 the weapon gets a title in its name, an attribute and an effect, then starts at rank 1 in the next metal: steel, orichalcum, titanium, adamantium, mithril. Above steel, attempts also cost iron.
- Every attempt trains Smithing (10 XP, 30 on a success).
- Mithril needs a master smith.

| Metal | Each attempt | Each rank adds | Title | Attribute | Effect |
| --- | --- | --- | --- | --- | --- |
| Steel | 2 steel, 1 stone, 100 gold | +6 damage, +2 defence | Tempered | +5 attack | Keen: +5% critical hits |
| Orichalcum | 2 orichalcum, 2 iron, 1 stone, 200 gold | +12, +4 | Gleaming | +10 attack | Mana-charged: +5 pierce |
| Titanium | 2 titanium, 2 iron, 1 stone, 300 gold | +18, +6 | Unyielding | +15 attack | True-balanced: +10% critical hits |
| Adamantium | 2 adamantium, 2 iron, 1 stone, 400 gold | +24, +8 | Indomitable | +20 attack | Unbreakable: +100 durability |
| Mithril | 2 mithril, 2 iron, 1 stone, 500 gold | +30, +10 | Mythic | +25 attack | Mythic edge: +25% damage |

Chance per attempt: 20%, +6% per 20 Smithing, +1% per point of Luck (up to 20), +5% per stone grade, −3% per rank gained, −8% per metal above steel; never under 5% or over 95% (98% when struck by hand). Over steel rank 1 to 10 an unskilled smith averages about 76 attempts, a grand master about 13, against a cap of 117.

### Critical fails (19 Nov)

A failed attempt can be a critical fail: the steel cracks (a red flash, cinders) and the weapon drops a rank, or two ranks about 3 times in 10. It loses what those ranks gave and its attempts start again. Rules in `WeaponTempering.h`.

- **Safe ranks:** 1, 4 and 7. A weapon never falls below the last safe rank it reached, and a finished metal (its title) is never lost. An attempt made on a safe rank can't critically fail.
- **Chance, of a failed attempt:** it goes by the weapon's metal against the smith's Blacksmith rank (below). 5% in the rank's own metal, 1.5% less for each rank the metal is below it (never under 1%), 15% in the metal one rank above. Then −0.15% per point of Luck (up to 20) and −1% per stone grade.
- **Struck by hand:** blows averaging 90% or better rule a critical fail out. Below that the chance is scaled: as it stands at 40% accuracy, 1.6 times for complete misses.
- **The last, certain attempt** can't critically fail.
- The screen shows the chance an auto attempt ends in a critical fail, and the safe rank.

The safe ranks are there because without them a weak smith on auto could not finish a metal at all (over 2,000 attempts in simulation). Simulated attempts to take a weapon from rank 1 to 10 in each metal (19 Nov, on the rank-based formula; Luck 5, Common stones; auto / by hand at 75%). A dash is a metal the smith can't work.

| Smith | Steel | Orichalcum | Titanium | Adamantium | Mithril |
| --- | --- | --- | --- | --- | --- |
| Novice | 248 / 54 | - | - | - | - |
| Apprentice | 65 / 36 | 284 / 57 | - | - | - |
| Journeyman | 43 / 28 | 77 / 40 | 303 / 60 | - | - |
| Master | 26 / 20 | 35 / 25 | 56 / 33 | 250 / 54 | - |
| Grand Master | 19 / 16 | 23 / 19 | 30 / 23 | 45 / 29 | 161 / 46 |
| Legendary | 14 / 12 | 16 / 13 | 18 / 15 | 22 / 18 | 29 / 22 |

Reaching a rank above is a grind on auto (250 to 300 attempts, the critical fails undoing the work) and fair by hand (about 55): the anvil is the way up.

### Flawed forgings

Normal forging has its own critical fail: a **Flawed** piece, with every stat under its range, less durability and the lowest grade. Auto forging risks it by the metal, on the same scale as rank-ups: 5% in the smith's own metal, less below, 15% one above. By hand it's the blows: an average under 35% of perfect risks it (under 50% in a metal above the smith's rank). Rules in `ForgeCraft.h` (`flawChance`).

### A better forge

Upgrading the settlement's Blacksmith improves every craft worked at its forge (`Town::forgeChanceBonus`, `Town::forgeXpMult`). Each level above the first adds:

- **+2.5% chance** (+10% at level 5): to a rank-up attempt taking, and to a forged stat beating its range when struck by hand. Flawed pieces get rarer too, by a tenth per level.
- **+15% Smithing XP** (+60% at level 5) from forging, rank-up attempts and smelting.

The building screen shows what the next level adds, and the forge and rank-up screens show what the forge gives now. A forge with no settlement behind it gives nothing extra.

### The Blacksmith ranks (19 Nov)

Every utility skill (Smithing, Mining, Sneak and the rest) is now six short ranks: Novice 5 levels, Apprentice 10, Journeyman 15, Master 20, Grand Master 25, Legendary 30. Each starts at level 1, so 99 points master a skill. A rank opens when the one before it is mastered. The element and weapon trees are unchanged. `SkillTreeData.h` has the caps.

For the Blacksmith, a rank is what you can work (`WeaponTempering.h`, `ForgeCraft.h`, `SmithPerks.h`):

- **Its metal:** critical fails and flawed pieces at 5% in the rank's metal, lower in the metals below it.
- **The metal above:** can be tried at a risk (15%). Anything past that can't be worked at all, in forging or in rank-ups.
- **A technique**, and perks at levels inside the rank.

| Rank | Levels | Metal | Technique |
| --- | --- | --- | --- |
| Novice | 5 | Iron | Plain Forging; Quench and Temper (at 3) |
| Apprentice | 10 | Steel | Folded Steel |
| Journeyman | 15 | Orichalcum | Pattern Welding |
| Master | 20 | Titanium | Rune Forging |
| Grand Master | 25 | Adamantium | Heart Forging |
| Legendary | 30 | Mithril | |

There is a perk every 5 levels of every rank: the full table is in `docs/UTILITY_SKILLS.md`.

Smithing as one number now runs 1 to 100 (levels across the ranks). It sets the stat ranges (full at 80), a second property at 8 and a third at 25, one more mana stone per 10, and +6% to a rank-up attempt per 10.

Pace (19 Nov): mastering Smithing takes 57,000 XP. Forging by hand gives 18 + 56 x accuracy + 5 per technique step (about 72 a piece at 75%), so crafting alone masters it in about 800 pieces: 40 days at 20 a day. Auto forging gives 15 + 2 per technique step. Skill points spent on Smithing and a better forge's XP bonus both shorten that.

The skill web's card for a Blacksmith rank lists all of this, ticked when earned. The Legendary ranks use the Grand Master's picture until they have their own.

Open: characters saved before this keep their levels only up to the new caps, and points spent above them aren't given back.

Test aid (debug builds): `am broadcast -a com.example.rifts.DEBUG --ei forgefate 1` makes every rank-up attempt a critical fail and every auto forging flawed; `--ei forgefate 0` puts it back.

## 8. Bands (designed, not built)

Needs the Band state on a server (CODER_PROMPT priority 5). Cameron's rule, 19 Nov:

- **A Band's hub is a town like any other**, with its own Hall setting its limits. It's the Band's, not any one member's.
- **A member keeps their own settlement.** Their houses and their population stay where they are and stay theirs.
- **A member can lend the Band their output:** what their farms grow and what their mine digs goes to the Band's stores instead of their own.
- **A member's builders can work on the Band's builds.** Every member's builders add up on a Band build.
- **Band buildings take much longer** than a solo player's (first guess: ten times the work), so they need many members' builders.

This replaces the first idea from the same day (a member's building levels lifting the hub's, with a snapshot handed back on leaving). Still to settle: how much of their output a member lends (all of it, or a share they choose), whether a leaver's lent builders simply come home, and the 48-hour wait before joining another Band.

## The town view (built 30 Nov 2026)

Cameron, 30 Nov: building happens from above, like Clash of Clans or Age of Empires, which is also lighter on the phone. Walking the town stays third person, to go into the shops and talk to people.

- **TOWN VIEW / WALK.** A button at the top centre of the HUD. It shows on the settlement's ground (founded, within 92 m of the Hall), out of a fight and out of the story's scenes. TOWN VIEW lifts the camera above the town and hides the stick. WALK brings you back down. A fight, a scene or walking off the ground drops you out of it.
- **The view.** The camera looks down at about 55 degrees from 25 to 90 m up. It starts over the Hall. Drag with one finger to pan (up to 90 m from the Hall) and pinch with two to zoom. Shadows are off while you're up there, and the far plane reaches 180 m so the whole town fits.
- **Tap a plot** to open its building screen, the same one the plot button opens on foot. A cottage plot opens Houses, and a field plot opens Farm.
- **Streets by Hall level.** The gaps between buildings are the 24 m grid lines round every built plot. Hall 1 leaves them grass. Hall 2 makes them mud paths, Hall 3 cobbled streets and Hall 4 and up paved city streets with kerbs. They are painted into the ground's colour map, so they cost nothing to draw. The ground is rebuilt when a new building adds streets or the Hall levels up, which takes a moment.
- **Townsfolk.** One walker for every 3 people, from 2 up to 12. Each walks from one building's door to another's along the streets at 1.35 m/s, waits 3 to 5 seconds, and goes on. A crowd gathers at the Trader's Hut, 2 for each of its levels (up to 8). They're drawn like the builders: everyday clothes and a head, the light pieces from above. They're drawn within 50 m of you on foot, or within 90 m of the view's centre from above.

Code: `Renderer::townViewOn/townTouch/townPlotAt/syncTownStreets/drawTownsfolk` and `Terrain::setTownStreets`. JNI: `setTownView`, `townViewAvailable` and `takeTownPick`. Kotlin: `MainActivity.syncTownView` (polled every 300 ms).

**14 Dec 2026 pass.** The TOWN VIEW button had never shown: its check treated `GameState::COMBAT` as a fight, but the
game is in that state whenever you're out in a zone, the town included. It now hides only while an enemy is engaged.
Also: the view starts higher (75 m, was 58; pinch from 25 to 110 m, far plane 230 m); the fog starts past the town
instead of greying it blue; the fighting controls (spells, attack/BUILD, dodge, roll, ultimates, target, quest row)
step aside up there and come back on WALK; it runs at 30 fps (shadows were already off). From the menus: the lion
menu's **TOWN VIEW** and the HQ's **SETTLEMENT** go straight up, taking you to the town first if you're away. Debug:
live `townview` says why the button is or isn't offered.

**14 Dec 2026, Caesar III view.** Cameron still found the build view too close and asked for Caesar III. The view is
now flat (orthographic) and looks down the diagonal at 30 degrees from a corner, so the 24 m plots read as diamonds
and the whole built-up town fits on one screen. The eye sits 220 m off; the zoom is the metres from the middle of the
screen to its top edge (starts at 30, pinch 10 to 55). **ROTATE**, next to WALK, turns the view a quarter at a time
(eased over about a third of a second). Drag pans with the finger at any turn (up to 110 m from the Hall), and a tap
still opens the plot under it (the pick casts straight down the view, with a second step for the slope). While up:
scenery draws out to the screen's corners (props' range scales with the zoom), the cutaway that hides trees between
the camera and the player is off, the wheat draws out to 60 m, and the fog starts past the eye's 220 m. Code:
`Camera::setOrthographic`, `Renderer::townAxes`, `kTownPitch`/`kTownEyeDist` in Renderer.h, JNI `turnTownView`.

Not yet: talking to the townsfolk, building placement by drag, and night lamps on the city streets.

## The Collar Room (built 1 Dec 2026)

Cameron, 1 Dec: the Collar Wall becomes a room in the Hall rather than a building of its own.

- **Getting in:** the Hall's building screen has **ENTER · THE COLLAR ROOM**. There's no plot to walk to and nothing to build; it opens with the Hall.
- **What's on the wall:** one collar for every enemy you gave the COLLAR verdict to (the Fates, `FateSystem.h`), each on its own peg with the name on a brass plate, oldest first. It's drawn in code (`CollarRoomScreen.kt`), so it needs no picture.
- **What it does:** +1% XP for each name on a peg, on all character XP (`Character::addOverallExperience`). The wall has 5 pegs for each Hall level, so up to +5% at Hall 1 and +25% at Hall 5. Names past the pegs still hang (dimmed, on nails) but add nothing until the Hall grows.
- **In code:** `Town::collarPegs` and `collarXpMult` (TownSystem.h), `Renderer::getCollarRoom` (JNI `getCollarRoom`). The old Collar Wall plot (`BuildingType::COLLAR_WALL`) can't be built and is skipped by the plot finder; the enum stays so saves keep their meaning.

## Saving

Two new tags on the character's save: `stead` (the town) and `stock` (components, bars and coal, miners, ore, mana stones). **Bars and mana stones weren't saved before this; a reload lost whatever you'd mined.** Items gained a tenth field for their rank-up state. Older saves load unchanged.

## Testing (debug builds)

- **The quick way: TEST MODES** on the title screen (bottom left, debug builds only). It opens a menu of game modes; picking one makes a throwaway character with everything the mode needs and puts them there, without playing the opening. Nothing a test run does is saved, until the app is restarted. It takes about ten seconds to set up, and the Act 1 opening scene still shows once: tap through it.
  - **Town and forge:** a town already standing (Hall, houses, farms, mine, blacksmith, trader, 12 people at work), with the collar broken, the forge kit, 400 components and Colonel rank, and the town's clock running 60 times faster (an hour's build takes a minute).
  - **Found a town from nothing:** the same kit on the empty site.
  - **Forge and weapon rank-ups:** the same standing town, straight into the Blacksmith's smithy, with every bar, coal, iron ore, mana stones and gold.
  - A new mode is one more entry in `testModes` in `MainActivity.kt`.
- `--es skip a1_pens`, then `--ez forgekit true` (the kit now includes mithril and coal), then HQ → SETTLEMENT.
- The DEBUG dump has a `town` line: levels, people, food, coal, ore, the plot in reach, the weapon's rank, and `save and reload same` (the save run through a load into a throwaway character and compared).
- Plots, by `--es goto`: Houses `-65,-2`, Farm `-67,-8.5`, Blacksmith `-79,-11.5`.
- The rules have headless tests that were run on the phone on 19 Nov (the Hall's limits, the population limit, labour, builders, food, mine milestones, smelter, saving; rank-up caps and chances). They aren't in the repo yet.

## Open questions

1. **Coal and the forge.** Cameron's rule is that the forge burns coal. Nothing gives coal before the settlement's mine, so applying it now would stop the Act 1 forge quests. Until that's settled the forge and rank-ups cost no coal. One way through: hand-mined iron veins also give coal.
2. **Ore and steel veins.** Hand-mined veins still give ready bars, and steel still has its own veins in the downs. The settlement's mine gives ore that needs smelting, and makes steel from iron ore and coal. Should veins give ore too, and should the steel veins go?
3. **Packs in the den.** Make the whole ravine an exclusion zone?
4. **The steward.** Who is the NPC that offers the founding?
5. **Does the town follow the story** past Act 1, or is it always reached from the HQ?
6. **The look.** The settlement screen is in the HQ's blue; the forge is in gold. The buildings are the host's tents and carts.
7. **Hall level 3 and up** needs Captain rank and orichalcum bars, which only the settlement's own mine supplies.
8. **Bands:** does a member lend all their output or a share, and how much longer should Band builds take?
9. **The smith's counter.** It opens the market for now. Should it sell its own stock (bars, coal, stones, the smith's weapons) and buy the player's forged gear?
