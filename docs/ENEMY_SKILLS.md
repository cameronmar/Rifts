# Enemy wits and skills

Cameron (17 Dec 2026): "we need to work on the enemies rigging and battle IQ. I want them to give a little more of a
challenge when the difficulty increases. And they should have a few basic skills that may cause status effects that you
have to dodge or block if your rating is high enough."

Rules: `EnemySkills.h`. Played by the Simulation (`rollTemper`, `updateEnemyBrain`, `startEnemySwing`, `landSkill`);
the rest of how they fight is in [ENEMY_AI.md](ENEMY_AI.md).

## Wits

Every enemy has its wits, 0 to 1 (`EnemySkills::iq`), on top of its temper:

- up to 0.5 from its level (all of it by level 31);
- 0.15 an elite, 0.25 a captain, 0.35 a commander, 0.45 a general;
- 0.07 for each step of rarity;
- up to 0.3 from the place: 0.015 a horde wave, 0.15 a Hard dungeon, 0.015 a rift's depth (`Simulation::harder`).

At 0 it fights as it did before. With its wits it:

| | |
|---|---|
| Thinks quicker | up to 45% less time between thoughts, 40% less waiting its turn, 35% less between swings |
| Defends more | up to 2.2 times as likely to block, sidestep or roll your swing |
| Reads a potion | comes at once when you drink, 10% of its thoughts with no wits to all of them |
| Waits out a roll | from 0.3: it holds its swing until the roll is nearly over |
| Feints at a parrier | each perfect parry of late adds to it, 55% at most |
| Breaks a guard | kicks, shield pushes and sweeps at a raised one |
| Takes openings | whatever its temper (not cowards) |
| Follows on | from 0.3: a quick second blow straight after the first; from 0.65 a third |
| Flanks | up to half of those who wouldn't (not brutes) |
| Uses others' blows | from 0.2, more to 0.7: see below |

Proctor Dunmore is left as he was tuned: no skill, hardly any wits.

## The rigs

Each race's rig carries only its own few blows, so all the humanoid ones (the same 24 joints) now learn the rest as the
game loads: the shield push, upward slash, reap and triple from the orc, the two slams from the troll, the leg sweep from
the lizard (`SkeletalModel::learn`). No new files. Each joint turns from its own rest as the other's turned from its,
1 to 4 degrees on average from Meshy's own retarget on the clips both have; a joint at rest some other way (the lizard's
neck) holds still. A race keeps to its own blows until it has the wits. Wolves are four-legged and keep to their own.

## Skills

| Skill | Who | Leaves |
|---|---|---|
| Rend | orcs, werewolves, wolves, beast-men, Cael'haran | Bleeding: 7% of full health over 6 s |
| Venom | lizardmen, bog lizards | Poisoned: 9% over 10 s |
| Frostbite | frost trolls | Slowed: 4 s, a third to two fifths off your pace |
| Firebrand | the Fallen, demons, angelic hosts | Burning: 8% over 4 s |
| Hamstring | kobolds, Bouda, humans, Hren'dar | Slowed, the same |

The share is 15% more for each class above foot soldier. The same thing again starts over; it doesn't pile up.

- **Who knows it** (`knows`): nobody below level 3. Then one foot soldier in five, rising to three in four; every elite and
  better, and every rare one.
- **You see it coming.** Its name goes up over its head and the mark on the ground takes its colour. It's never a feint and
  never a snatched blow at an opening. One enemy waits 8 to 16 s between them, and two enemies' are 2.5 to 4 s apart.
- **A roll, a dodge or a perfect parry** avoids it altogether.
- **A raised guard or shield** holds it off ("Held off") if your guard rating is at least the skill's; the blow itself is
  softened as usual. Weaker, the effect comes through, and a line says what it would have taken. A guard rated for it also
  stops a captain's heavy skill, which would go through any other. Standing with the guard up, you turn to face whoever is
  swinging at you (not in first person).
- **The skill's rating** (`rating`): 14, + 2 a level, + 8 a class, + 4 a step of rarity.
- **Your guard rating** (`Character::guardRating`): 10, + 1 a level, + 0.6 a point of block chance (the Shield tree, gear, a
  title), + 1 a point of Defense, + half a point of Constitution. It's on the character sheet. Level 3 with points in
  Defense holds a foot soldier's; keeping pace afterwards takes Defense, Shield or block gear.

What's on you shows under the target's card, on the PC and the phone. Support's Cleanse and dying clear it; Alteration's
Ironblood halves the damage.

Checks: `live foe RACE LEVEL CLASS` (the engaged enemy becomes that one), `live skills 1` (every one uses its skill
whenever it can; 2, nothing else), `live guardrating N` (-1: your own), `live tough 1`, `live conditions`.
