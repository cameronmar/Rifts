<!-- Exported from the Claude Doc https://claude.ai/artifact/2wFpb6DeQZj2QQrAnHXQAr (rev 12) on 2026-11-05. Answer the open questions in either copy; tell Claude which one you edited. -->

# Free Ground — Band Camp Design

Nov 5, 2026

## What the camp is

Every Band (guild) owns one camp, and its members build it together: 14 buildings, each upgraded from level 1 to 5 by the whole Band pooling resources and time. It's the multiplayer home of Free Ground, the shared hub where members meet, craft, plan raids and defend the walls together.

- **Players do the work.** The camp has no story cast and no NPC workforce. The only NPCs are generic builders (they work on the upgrade sites) and one keeper per building, who opens its menu.
- **It sits on the Band design.** Bands, their seats (Banner, Second, Smith, Runner, Quartermaster, Blade), merit and leagues come from the [Multiplayer Design](https://claude.ai/artifact/G8cqf65tVJUTehJfpi5iXE). The camp is where those systems live in the world.
- **The genre model** is a cooperative mobile builder: shared upgrade projects, timers, donations, and a reason to log in together. Combat stays the game's core; the camp makes Band members better at it and gives them things to do between fights.

## Rules every building follows

- **Shared projects.** An upgrade is a project with a resource bar for each input (ore, timber, grain, gold, charged stones). Any member can donate; the project starts building when every bar is full.
- **Merit for donating.** Each donation earns the donor merit, the Band's personal currency, spent at the trader and the forge. Merit is capped per day so one rich member can't carry the whole camp.
- **Timed builds.** Once funded, an upgrade takes real time (minutes at level 1, about a day at level 5), run on the existing mission timers. The builders work on site so members can see it happen.
- **Speed it up together.** Members online in the camp can lend a hand at the site, and each helper cuts the remaining time a little (capped per player per day). Building is a reason to log in at the same time.
- **One upgrade per building at a time,** and two sites active across the camp at once, so the Band decides together what comes first. The Banner and Second set the queue.
- **Levels 1 to 5.** The guild centre's level caps every other building's level, so the Band grows its hub first.
- **Unlocks follow the story.** A building appears once enough members have reached its act, so new players aren't handed fourteen systems on day one.
- **Keepers, not cast.** Each building's keeper is a generic interface character (a smith, a clerk, a medic), with no name or story of their own.

## The buildings

Fourteen buildings in four groups. The core six were your list; the rest came out of the design docs and the story.

| Building | Group | What it does for the Band | Keeper | Plugs into |
| --- | --- | --- | --- | --- |
| Guild centre | Core | The Band hall: seats, the queue of upgrades, the league table, raid sign-ups. Caps every other building's level | Clerk | `GuildSystem` titles and buffs, leagues |
| Forge | Core | Band crafting and repair; its level sets the best gear the Band can make | Smith (keeper only; the Band's Smith seat is a player) | Forge level from the Smith's smithing skill, `EquipmentRank` |
| Barracks | Core | Training and squads: drills for skill XP, squad slots for Band raids and battles | Drillmaster | Squads, rank missions, raid sizes |
| Trader | Core | The Band's shop and its stall on the Havenmere Exchange: sells from the shared stores, buys resources | Factor | Marketplace, Quartermaster seat, merit |
| Library | Core | Band research: each node is a project the members fund together | Archivist | `GuildTechNode` research tree |
| Farm | Core | Grain for the mess hall and for trade; the camp's steady income | Farmhand | Businesses on timers |
| Quarters | Members | Each member's bunk and chest in the camp, and the count of captives the Band has freed. Freed captives raise build speed | Steward | The house (stash), raid rewards |
| Beast lodge | Members | The Regal Beasts' envoy to the Band. Picks one kind's boon per week | Envoy | Regal Beast kinds, weekly boons |
| Infirmary | Members | Faster recovery after deaths, healing between raid waves, revive charms | Medic | Death and respawn, raid healing |
| Mess hall | Members | Cooked food buffs from the farm's grain, and the board of daily Band contracts | Cook | Contracts (daily loop) |
| Charging circle | Craft | Charges mana stones for the forge and for spells | Charger | Mana stones, the stone-charging business |
| Mine and quarry | Craft | Ore and stone for building and smithing | Foreman | Existing mines |
| Palisade and towers | Defence | The camp's walls. Horde raids on the camp are a co-op event; tower levels carry into Band battles | Watch captain | Band battles (tower capture) |
| Collar wall | Prestige | Every collar the Band breaks and every raid boss it kills, on one wall. The league score | none | Collar wall (house), leagues |

## Levels

What each level adds. These are first numbers to play with, not balance.

| Building | Level 1 | Level 2 | Level 3 | Level 4 | Level 5 |
| --- | --- | --- | --- | --- | --- |
| Guild centre | 10 members, 2 build sites | 20 members | 30 members, Band raids | 40 members, leagues | 50 members, Band battles |
| Forge | Repairs, Standard gear | +5% crafting success | Special gear | Unique gear | Legendary I gear, a second anvil |
| Barracks | Drills (skill XP) | Squad of 4 | Squad of 8 (raids) | Squad of 12 | Squad of 20 (Band raids) |
| Trader | Band shop | Buys resources | Exchange stall | Lower listing fee | Two stalls |
| Library | 3 research nodes | 6 nodes | 10 nodes, shared lessons (mentor XP) | 14 nodes | All nodes |
| Farm | 1 field | 2 fields | Grain sells at the trader | 3 fields | 4 fields, harvest festival event |
| Quarters | Bunk and chest | Bigger chest | Freed captives: +5% build speed | +10% | +15%, decorations |
| Beast lodge | Wolves (scouting) | Bears (store guards) | Lions (wall defence) | Gorillas (build speed), tigers (sabotage) | Elephants (research), two boons a week |
| Infirmary | Faster respawn | Raid healing between waves | Revive charm (one a raid) | Revive charms for the squad | Field medic in Band raids |
| Mess hall | One daily contract | Food buffs | Three contracts | Feast before raid night (+XP) | Five contracts |
| Charging circle | Charge common stones | Rare stones | Faster charging | Epic stones | Legendary stones |
| Mine and quarry | Ore | Stone | Second shaft | Rare ore | Deep vein event |
| Palisade and towers | Stake wall | Two towers | Gate, four towers | Stone wall | Ward towers (carry into Band battles) |
| Collar wall | Records collars broken | Raid trophies | League badge | Trophy hall | Monument in the hub |

## Playing together in the camp

The camp earns its place by giving members reasons to be online at the same time.

| Activity | How often | What members do | What it gives |
| --- | --- | --- | --- |
| Wall defence | Weekly, at a time the Banner sets | A Horde warband attacks the palisade in waves. Members hold the gate and towers together | Resources, merit, Collar wall trophies; a lost defence damages a building, which members repair |
| Build drive | Any time a site is funded | Members at the site lend a hand to cut its timer | Faster upgrades, merit |
| Raid night | Weekly | Sign up at the guild centre, eat the feast at the mess hall, set out together | The raid's loot, plus the feast's XP buff |
| Daily contracts | Daily | Pick up Band contracts at the mess hall: kill counts, deliveries, gathering | Resources for the shared stores |
| Mentoring | Any time | A senior member groups with a newer one | Mentor XP (the library's shared lessons node), merit for carrying |
| Harvest festival | Monthly, farm level 5 | A camp-wide event with games and a market | Cosmetics, food buffs |

## Resources and costs

Six resources feed the shared stores. Most come from playing (fights, contracts, raids); the farm, mine and charging circle add a steady trickle on timers.

| Resource | Comes from | Spent on |
| --- | --- | --- |
| Gold | Loot, contracts, trader sales | Every upgrade, research |
| Timber | Contracts, wall defence, the trader | Most buildings, the palisade |
| Stone | Mine and quarry, wall defence | Guild centre, palisade, towers |
| Ore | Mine and quarry, salvage | Forge, barracks, gear |
| Grain | Farm, contracts | Mess hall food, sold at the trader |
| Charged stones | Charging circle, raid drops | Forge (high levels), library research, towers |

**Costs grow about 2.5 times a level.** A level-1 building costs what one member earns in an evening; a level-5 building takes a 20-member Band a couple of weeks of normal play. The guild centre costs 1.5 times the others at each level.

## Unlocks and build order

Buildings open as Band members reach each act, so the camp grows with the story.

| Act | Buildings that open |
| --- | --- |
| Act 1: The Collar | Guild centre, forge, trader, quarters |
| Act 2: The Deep | Barracks, library, mine and quarry, collar wall |
| Act 3: The Leviathan | Farm, mess hall, charging circle |
| Act 4: The Behemoth | Infirmary, beast lodge, palisade and towers |

Act 1 gives a working camp (hall, crafting, shop, chests); every later act adds a group, and Act 5 adds nothing new so the Band's attention goes to the last battle.

**Development order** (fits the Build Order's step 7, Bands on the online services):

1. Guild centre, forge, trader and quarters: the Band hall, crafting, the shop and members' chests. Enough for a camp people can stand in together.
2. Shared projects, donations, merit and timers: the loop that makes it a builder.
3. Barracks, library, farm, mess hall: squads, research, food and daily contracts.
4. Mine and quarry, charging circle, infirmary, beast lodge.
5. Palisade and towers with the wall-defence event, then the collar wall and leagues.

It needs the Band and camp state on the server (Nakama), so steps 1 and 2 start once accounts and cloud saves are in.

## Open questions

- [ ] Where is the camp? One map per Band (instanced), or plots on a shared zone that neighbouring Bands can see?
- [ ] Can a camp's buildings be lost to a failed wall defence, or only damaged and repaired?
- [ ] Do solo players get a small personal camp, or only the house?
- [ ] Merit cap per day, and whether merit can buy speed-ups.
- [ ] Camp layout: fixed plots per building, or members place them?
- [ ] The beast lodge's envoy: one generic envoy, or one per kind (still interface characters)?
