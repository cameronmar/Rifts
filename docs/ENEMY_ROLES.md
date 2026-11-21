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

## Still to build

- **Shield bearers** ("shield walls for hooks"): blows from the front are blocked until the shield is pulled
  aside (the zweihänder hook), broken by a heavy blow or a kick, or the player gets round its side.
- **Archers** ("archers for gap closers"): keep their distance and shoot; the player's dashes and lunges close
  the gap.
- **Bouda drag captives**: needs captives inside the fight (the Pens).
- **Ironblood plate** as a race: Ironhide is the same rule, ready for when Ironblood enemies have a rig.

## Phone test, 22 Nov

Horde with werewolves (`--ei erace 13`), three waves, no test boosts:
- Berserk triggered 6 times.
- Wave 3's elite rolled Unstoppable, and the card read "Unstoppable Werewolf Elite".
- No crashes. Save unchanged.
