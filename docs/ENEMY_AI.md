# Enemy AI

Cameron (21 Nov 2026): "they are too one-dimensional, they all move and do the same thing. Get them to move more
independently and attack more intelligently." He chose to let the sly types flank (strike from the side or behind)
and to keep the off-screen markers.

Code: `Simulation::updateEnemyBrain`, `rollTemper`, `startEnemySwing`, `readPlayer` (Simulation.cpp), `EnemyBrain`
(Simulation.h). How clever each one is, and the skills that leave something on you: [ENEMY_SKILLS.md](ENEMY_SKILLS.md).

## Temperament

Every enemy rolls one when it first thinks, weighted by its race. It also gets its own pace (±15%), reaction
time and waiting distance.

| Temper | Waits at | Comes in | Feints | Lunges | Other |
|---|---|---|---|---|---|
| Brute | just outside reach | after 0.3-1.1 s | 5% | 50% | up to 3 attack at once; often presses on after a swing; swings its heaviest at a blocker |
| Cautious | reach + 2.2 m | after 1.5-3 s | 30% | 25% | steps back out after each swing and after two blows taken; steps back from a heavy wind-up |
| Opportunist | reach + 1.8 m | after 1.8-3.8 s | 20% | 40% | **flanks**: works round to the player's side or back; always takes an opening |
| Coward | reach + 3 m | after 2.5-4.5 s | 10% | 10% | backs off whenever hit; flees once below 40% health; never takes openings |

Race weights (brute / cautious / opportunist / coward): orcs 45/25/15/15, lizardmen and bog lizards 15/30/50/5
(+15% pace), Frost Troll 80/20/0/0 (−15% pace), Bouda and werewolves 40/0/40/20 (+15%), kobolds 0/30/35/35,
the Fallen 20/40/40/0. Captains and above are never cowards.

## Moving

- **Hold** (waiting its turn). It circles at its waiting distance, drifting in and out, and turns back now and
  then. Enemies push apart so no two wait in the same spot. All but the flankers stay within about 70° of where
  the player faces.
- **Engage.** At most 3 enemies close in and swing at once (2, and 3 if brutes, before 17 Dec 2026; every blow also hits twice
  as hard since, `EnemyCards::kHitHarder`, but for the lesson fight's). The leader's war cry lifts the limit.
- **Retreat.** It backs off 2.5 m further than its waiting distance, then comes back.
- Bodies ease into their pace instead of snapping to it. Circling turns the body partly into the direction of
  travel. Backing off plays the walk backwards, still facing the player. There are no strafe clips yet.

## Attacking

- **Reading the player** (`readPlayer`):
  - A heavy blow winding up: wary enemies in front step back.
  - A swing's recovery, or stamina under 12%: an opening. Nearby enemies come in at once, ignoring the turn limit.
    Opportunists always do; the others do 30% of the time.
- **Parried, stunned** (15 Dec 2026). A parry (the timed press or a parrying weapon's window) stuns the enemy for
  `kParryStunMin`-`kParryStunMax` (1-3 s, at random; `stunFromParry`): it reels, stands, doesn't turn to follow you
  and can't strike. (Before: 1.6 s or 0.8 s of recovery, turning to face you.)
- **The perfect parry** (17 Dec 2026; the PC, which has a guard button). Cameron: the fights were too easy, with no
  skill in them. The guard pressed within `kPerfectGuard` (0.25 s) of a blow landing stops it, from any side, and lays
  the enemy open for `kOpenFor` (2.5 s; it pulses gold): the next blow kills it, or takes a quarter or less of a
  captain's, boss's or named enemy's health (`openedBlow`). A press within `kGuardMash` of the last one can't be
  perfect, and a feint still baits it. An attack press no longer parries, on the PC or the phone (it has a guard button too).
  Held, the guard takes 70% of blows from in front, each costing stamina, which comes back slowly behind it; a kick
  goes past it, and with no stamina it breaks for 1.5 s. Checks: `live autoguard 1`, `live captain`.
- **Critical hits, and swinging through** (17 Dec 2026). Cameron: "give a crit chance and that gives the slight
  stagger. Everything else allows them to swing through." A crit (8%, + 1% a point of Luck, + 0.5% a point of Dexterity, + the weapon's
  nature: `Item::kindCrit`, + what blacksmiths added: `Item::addedCrit`, 20% at most together or 35% with a mythical
  piece on; 50% at most in all; half as much damage again, `Character::getCritChance`) staggers the enemy and stops its swing. Any other blow only rocks it: no
  hit clip, and the swing comes on (`throughSwing`). A heavy blow still drives back one that isn't swinging; a
  cinematic skill's or a spell's own throw and a perfect parry work as before. (Before: every blow cancelled the
  swing, so mashing attack kept a crowd from ever hitting.) Check: `live crit 100`.
- **The chance** (15 Dec 2026). An enemy waiting its turn swings as soon as the player is within its reach and
  within `kChanceAim` (40 degrees) of where it faces: no turn limit, no urge to run down, only the `kSwingGap`
  between two enemies' swings. Not archers, and not one backing off after its own swing.
- **The Gauntlet's ground.** Horde mode used to start at the world's origin, inside a yurt the camera hides while
  you stand in it; the enemies, who can't walk through it, circled it. It now starts on the nearest spot with
  nothing solid within `kHordeClearRadius` (4 m). In the sword test the enemies' hits went from 4 in 28 s to 20 in 19 s.
- **Lunge.** It starts the swing from up to 2.2 m beyond reach and closes the gap during the wind-up.
- **Feint.** The swing stops just before it lands, inside the parry window. A parry pressed into a feint is spent,
  and the real blow comes straight after.
- **Swing choice.** Never the same swing twice in a row. On an opening it uses its quickest swing; a brute
  facing a raised shield uses its heaviest.
- **War cry.** The leader roars every 10-16 s while 3 or more enemies stand. For 3 s all of them come in, and the
  gap between swings shrinks to 60%. The opening taunt does the same for 2.5 s.

## Moves

Cameron (21 Nov): "the attack animations and behaviours of the enemies have to be a little more diverse too."

Every rigged enemy has seven more Meshy library clips. They are copied from the Warden, which uses the same Meshy
skeleton, by `tools/races/add_enemy_clips.sh` (`retarget_clips.py`, then `add_clips.py`); no Meshy credits.

| Move | Clip | Blows | Damage | What it does |
|---|---|---|---|---|
| attack, attack2, attack3 | the rig's own three | 1 | 1, 1.2, 1 | the hammer swing shoves harder |
| combo | Double_Combo_Attack | 2 | 0.7 each | steps in (root motion) |
| charged | Charged_Slash | 1 | 1.7 | long wind-up, big shove, a little more reach |
| kick | Roundhouse_Kick | 1 | 0.5 | gets past a raised shield or guard, throws the player back |
| hook | Left_Hook_from_Guard | 1 | 0.5 | the quickest blow, short reach |

- **Timing.** When a blow lands is found from the clip itself (`Simulation::enemyMove`): the striking hand's or
  foot's fastest moments, sampled once per rig. Before, every enemy swing landed at half its clip. The orc's
  hammer swing really lands at 79% of its clip and the spin at 35%. The telegraph wedge fills to each blow in
  turn.
- **Choice.** Weighted by temperament: brutes favour the heavy and charged blows, opportunists the combo and the
  kick, cowards the hook. The same move never comes twice in a row. A lunge favours the travelling moves, and a
  raised guard draws kicks and charged blows. On an opening it uses one of its two quickest moves.
- **Defence.** When the player swings at an enemy in front of them, within 3.6 m, the enemy may:
  - block (Sword_Parry_Backward): the blow does 20% damage, the popup says "Blocked", and the enemy doesn't flinch;
  - dodge (Stand_Dodge) or roll aside (Roll_Dodge_1, root motion): the blow misses and the popup says "Dodged".

  Chances by temperament (block / dodge / roll):

  | Temper | Block | Dodge | Roll |
  |---|---|---|---|
  | Brute | 8% | 0 | 0 |
  | Cautious | 15% | 8% | 2% |
  | Opportunist | 3% | 12% | 8% |
  | Coward | 2% | 10% | 10% |

  Elites and above get ×1.5. An enemy defends at most once every 3.5 s. **A heavy blow breaks a block.**
- On the phone (Horde, one minute of steady attacking): 16 combos, 8 charged, 6 kicks, 5 hooks, plus the basic
  swings. Enemies avoided about 1 swing in 7.

## Each race's own moves and footwork

From Meshy's animation library (21 Nov): the orc's low-detail body was rigged afresh (Meshy deletes tasks after
3 days; `meshy.py rig --task model.glb` sends a local file). The actions are in `tools/races/enemy_moves.glb`
(59 credits). `tools/races/build_enemy_moves.sh` gives each race its own. The game offers whatever moves a rig
carries.

| Race | Own moves |
|---|---|
| Orcs (and captains) | bash (shoulder push, gets past a guard), rising slash, reaping swing (2 blows), triple combo |
| Frost Troll | ground slam and leaping slam: they land **all around**, with a red ring telegraph, dust and a camera jolt |
| Werewolves, Bouda, kobolds | pounce: a running leap from 1-5 m beyond reach (at most every 7 s); triple combo |
| Lizardmen, bog lizards | leg sweep (gets past a guard); triple combo |
| Fallen, Sythael | reaping swing, rising slash, triple combo |

A race's own moves are weighted ×1.5 so they show.

**Footwork** on every rig:
- `back` (Walk_Fight_Back): steps back facing the player.
- `strafeL` / `strafeR` (Cautious_Crouch_Walk): sidesteps while circling. The clip is chosen by matching its own
  travel direction to the way the body moves, and played at the body's pace.

**Debug:** `--ei erace N` makes the next waves race N (MonsterRace order: 4 Fallen, 7 lizardmen, 9 Frost Troll,
13 werewolves); -1 turns it off.

Phone test, 21 Nov, Horde, one fresh wave per race:
- Trolls: 9 slams and 7 leaping slams.
- Werewolves: 4 pounces and 8 triple combos.
- Lizardmen: 3 sweeps.
- Fallen: 7 reaping swings, 8 rising slashes and 7 triple combos.
- No crashes.

## Checking it

The log tag AO prints `AI:` lines: each enemy's temperament, which side it comes in from, punishes, lunges,
feints and war cries.

Phone test on 21 Nov, Horde mode, waves 1-2:
- The opportunist came in from behind or the side 6 times out of 6.
- The other enemies came in from behind 4 times out of 36. Each time the player had turned mid-fight.

## Next

- Ranged enemies (Cael'haran archers) that keep their distance; shield bearers; leaders who send their men in.
