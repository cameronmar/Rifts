# Enemy roles and elite modifiers

BUILD_ORDER step 5 ("Combat feel"): "enemy roles per race, elite modifiers. Roles: Ironblood plate asks for
blunt weapons, shield walls for hooks, archers for gap closers; Bouda drag captives; werewolves go berserk at
low health." Cameron said yes to step 5 on 22 Nov 2026. How enemies move and choose their moves is in
[ENEMY_AI.md](ENEMY_AI.md).

Code: `Monster` (Monster.h: `MonsterAffix`, `raging()`), `Simulation::updateEnemyBrain`, the melee landing in
`Simulation::strikeCaught`, `Renderer::roleTint` and `refreshTargetCard`.

## Elite modifiers

Elites and captains roll one modifier; commanders and generals roll two. From wave 6 of a Horde run, one foot
soldier in ten rolls one too. Story enemies with their own names (Skarn, the Collar-Master) never do.

| Modifier | What it does | Colour |
|---|---|---|
| Swift | Moves 30% faster; the gap between swings is 25% shorter | amber |
| Ironhide | Plate. A light edged blow does 55%, a heavy one 80%, the half-sword 90%; a mace or hammer does full damage | steel blue |
| Frenzied | Goes berserk at 35% health, like a werewolf | rust |
| Vampiric | Each blow that lands on the player gives back 5% of its own health | wine |
| Unstoppable | Never flinches when hit (a parry still staggers it) | gold |

The modifiers' names go before the enemy's name on the target card ("Unstoppable Werewolf Elite").

## Berserk

Werewolves by nature, and any enemy with Frenzied, go berserk once they are at 35% health or less:
- they roar once (the taunt clip, a small camera jolt; log `AI: berserk`);
- they move 35% faster, swing with 40% shorter gaps and hit 25% harder;
- they never back off, never flee and ignore the turn limit;
- they pulse red, and the target card adds ", berserk".

A story boss held above 35% by its health floor (Skarn on the tribute road) never rages.

## Shield bearers

"Shield walls for hooks." A third of orc foot soldiers carry a round shield in the left hand (`round_shield.glb`
on a `LeftHand` socket mirrored from the orc's right).
- A blow from its front (within about 65° of where it faces) lands on the shield: 20% damage, "Blocked", no
  flinch, and it plays its block.
- A heavy blow from the front knocks the shield aside for 3 seconds: "Guard broken", and the blow lands.
- The hook (the zweihänder's `zw_hook_pull`, which tears a weapon aside) takes the shield with it.
- From the side or behind, there's no shield in the way. Rolling round it is the other answer.

The modifiers and shields have their own seeded random numbers: the game's `rand()` is never seeded, so every
launch had rolled the same ones.

## Archers

"Archers for gap closers." A third of lizardman and bog lizard foot soldiers are archers. Lizardmen were
chosen because they have a rig; Cael'haran archers can use the same role once they have one. Cameron can swap
the race.
- They wait 9 m or more away. They back off when the player comes within 6 m, and fight hand to hand only when
  cornered (2.2 m). A berserk archer forgets its bow.
- Every 2.6-4 s, from 4-20 m away and facing the player, it draws and looses: the Warden's `Archery_Shot`,
  copied onto both lizard rigs (`CLIPS="Archery_Shot" tools/races/add_enemy_clips.sh`), and the longbow in the
  left hand instead of its blade.
- The arrow flies straight at 24 m/s for 80% of a swing's damage. A roll or dodge through it avoids it
  ("Dodged"), and a raised shield in front stops it ("Blocked").

## Still to build

- **Bouda drag captives**: needs captives inside the fight (the Pens).
- **Ironblood plate** as a race: Ironhide is the same rule, ready for when Ironblood enemies have a rig.

## Phone test, 22 Nov

Horde with werewolves (`--ei erace 13`), three waves, no test boosts:
- Berserk triggered 6 times.
- Wave 3's elite rolled Unstoppable, and the card read "Unstoppable Werewolf Elite".
- No crashes. Save unchanged.

Horde with orcs: 13 light blows landed on shields; heavy blows knocked a shield aside 4 times. Save unchanged.

Horde with lizardmen (`--ei erace 7`): the archers loosed 28 arrows in a minute, and 27 hit a player standing
still. Save unchanged.
