# Utility skills: ranks and perks

Status: the rank structure is built (19 Nov 2026); the perks below, other than the Blacksmith's, are proposals waiting on their skill's system.

Every utility skill has six ranks: Novice (5 levels), Apprentice (10), Journeyman (15), Master (20), Grand Master (25) and Legendary (30). A rank opens when the one before it is mastered, so 99 points master a skill and a character can master several. `SkillTreeData.h` has the caps.

The rule each skill follows, as the Blacksmith does: **reaching a rank opens something new** (what you can work, reach or face), and **something lands every 5 levels inside it**. Nothing is a bare "+1%": each perk is a thing the player notices.

## Built: the Blacksmith (Smithing)

Reaching a rank opens its metal (iron, steel, orichalcum, titanium, adamantium, mithril; critical fails 5% in it, 15% one above, none past that) and a technique. The perks, by rank and level (`SmithPerks.h`):

| Rank | 5 | 10 | 15 | 20 | 25 | 30 |
| --- | --- | --- | --- | --- | --- | --- |
| Novice | Steady Hands: hot spot 12% bigger (and Quench and Temper at 3) | | | | | |
| Apprentice | Bank the Fire: stays hot 15% longer | Salvage: a bar back from a failed rank-up, half the bars from a flawed piece | | | | |
| Journeyman | Careful Work: critical fails a fifth rarer | Fine Work: every forged stat 4% higher | Stone Sense: 1 in 4 failed rank-ups keeps the stone | | | |
| Master | Practised Hand: +2% to rank-ups | Sure Grip: never lose two ranks | Thrift: 10% less gold | Master's Eye: critical fails three tenths rarer | | |
| Grand Master | Finer Work: +4% more | Sure Hand: +2% more | Hold the Line: 1 in 3 critical fails caught | Lucky Hammer: +5% for Luck by hand | Perfect Strike: 1 in 5 clean rank-ups gain two ranks | |
| Legendary | Finest Work: +4% more | Master's Hand: +2% more | Living Steel: steel and orichalcum can't critically fail | Deep Quench: a quarter more durability | Luckier Hammer: +5% more | Legend's Hand: critical fails and flawed pieces halved |

## Proposed for the others

What each skill does now is noted; "no system yet" means the skill only counts toward order mastery today, so its perks wait on that system.

### Mining (system built: ore veins, the pick)

Built (19 Nov): Strong Back, Eye for Coal, Clean Cut, Quick Hands, Lucky Strike and Deep Seam (`Simulation::mineStrike`, `Character::miningPerk`). The rest wait on what they need (the map, the settlement's miners, stamina, the later ores). Ore access stays at Mining levels so Act 1's quests keep their pace: steel ore at 3 (inside Novice), mana crystal at 6 (inside Apprentice). Proposed for later ranks: Journeyman orichalcum, Master titanium, Grand Master adamantium, Legendary mithril, once those veins exist.

| Rank | 5 | 10 | 15 | 20 | 25 | 30 |
| --- | --- | --- | --- | --- | --- | --- |
| Novice | Strong Back: a vein takes one swing fewer | | | | | |
| Apprentice | Eye for Coal: coal from every iron vein | Clean Cut: +1 ore a vein | | | | |
| Journeyman | Prospector: veins show on the map | Quick Hands: veins come back a third sooner | Lucky Strike: 1 in 10 veins gives a mana stone | | | |
| Master | Deep Seam: +2 ore a vein | Foreman: the settlement's miners dig a fifth more | Sure Footing: no stamina for swings | Second Seam: 1 in 5 veins can be worked twice | | |
| Grand Master | Gem Eye: stones a grade better | Rich Seam: +3 ore | Vein Sense: the nearest unworked vein on the compass | Tireless: veins back in half the time | Mother Lode: 1 in 20 veins gives double | |
| Legendary | Heartstone: a chance of a Legendary stone | Master Foreman: miners dig half again | Pure Ore: smelting gives a bar more per batch | Endless Seam: veins never run out for you | Earth's Favour: double ore from mithril | Legend of the Deep: every vein gives a stone |

### Appraisal (system built: better loot)

| Rank | Opens | Every 5 levels |
| --- | --- | --- |
| Novice | Item worth shown on loot | Better drop rolls (the existing effect) |
| Apprentice | Sell for 5% more at counters | Spot a monster's rare drop before the kill |
| Journeyman | Hidden properties shown | Trade fee down to 7% |
| Master | Haggle: buy 5% cheaper | Fair-trade verdict also shows the best swap |
| Grand Master | Rare drops more often | Trade fee down to 5% |
| Legendary | Legendary drops possible | Sell for 15% more |

### Athleticism (system built: unarmed and stamina)

| Rank | Opens | Every 5 levels |
| --- | --- | --- |
| Novice | Sprint | Stamina +5% |
| Apprentice | Vault low walls | Dodge costs less stamina |
| Journeyman | Climb ledges | Run faster |
| Master | Second wind (stamina refill once a fight) | Fists hit harder |
| Grand Master | Wall run | Rolls go further |
| Legendary | Tireless: stamina never runs out out of combat | Unarmed knock-down |

### Cartographer (system built: the map)

| Rank | Opens | Every 5 levels |
| --- | --- | --- |
| Novice | Your own map marks | Fog clears a little further |
| Apprentice | Landmarks named at a distance | Travel time between known places down |
| Journeyman | Ore veins drawn on the map | Hidden paths shown |
| Master | Sell maps at the counter | Fast travel costs less |
| Grand Master | Rift sites marked | Weather shown ahead |
| Legendary | The whole zone revealed on entry | Secret places marked |

### Sneak (no system yet)

| Rank | Opens | Every 5 levels |
| --- | --- | --- |
| Novice | Crouch: harder to see | Quieter footsteps |
| Apprentice | Sneak attack (double damage) | Shadows hide you better |
| Journeyman | Pickpocket | Enemies notice you later |
| Master | Silent roll | Sneak attack x3 |
| Grand Master | Vanish (drop out of a fight once) | Move at full speed crouched |
| Legendary | Unseen in shadow | Assassinate a sleeping foe |

### Lock picking (no system yet)

Ranks open locks: Novice simple, Apprentice sturdy, Journeyman iron, Master guarded, Grand Master warded, Legendary Heart-sealed. Every 5 levels: picks break less, the sweet spot is wider, a pick is saved, chests give more.

### Support, Summoning, Enchanting, Alteration, Transfiguration (no systems yet)

These are the magic utility skills. Each rank should open a spell or a working (Support a heal, a shield, a cleanse, a revive...; Summoning a familiar per rank; Enchanting an enchantment per rank onto forged pieces, which ties into the forge; Alteration and Transfiguration a change per rank), with every 5 levels lengthening, strengthening or cheapening what the rank opened. To be designed with the magic systems.
