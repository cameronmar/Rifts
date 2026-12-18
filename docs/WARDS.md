# Wards

Cameron, 18 Dec 2026. The design and what's still to decide are in the project's notes (wards.md). Built 18 Dec.

## A shield over your health
- Raised (cast from a spell button, or `live wardup <element>`), a ward is a pool on top of your health:
  30% of full health at level 1, +5% a level, up to 80% (`Character::setWard`).
- Blows wear it by their element (`MagicSystem::wardTakes`): the element that beats it x2.5, its own x0.25, the
  one it beats x0.5, plain blows and the rest x1. A title's rank on the element makes it hold more. It takes what
  gets past the guard (`Character::wardAbsorb`, called after the guard, a block, the lessons' softening and the
  debug "tough").
- What's left of a blow when it breaks goes through to health. It shatters ("Your ward shatters.") and can't be
  raised again for 4 s.
- Up, it drains 2% of full mana a second and mana doesn't come back. At none it fades ("Out of mana: your ward
  fades."), about 50 s from full. Pressing the ward's button again puts it away.
- Shown as a band in its colour over the health bar (PC: Hud.cpp; phone: the health bar's secondaryProgress via
  `wardShown`), and its strength left on the "Fire ward" chip.

## On the block
- A ward spell's card (PC and phone) has PUT ON BLOCK. Then the guard raises it at once, no cast, and letting go
  puts it down. It drains only while held, keeps its wear between blocks and mends 5% a second while down, so
  tapping doesn't give a fresh one. Broken or out of mana, the block is the plain guard. Saved (`|bward`).

## A perfect parry with a ward up
- The attacker gets the ward's effect (`Simulation::wardRiposte`): fire, burning ground under it; water, soaked and
  slowed 4 s; wind, blown back; earth, rooted 3 s; hidden magic, that magic's own effect. Half as long on a boss.

## Tests
- `live wardup <element>`, `live wardinfo`, `live blockward` (the first known ward on the block).
- Measured: a fire ward of 209 over 698 health; a crowd of orcs shattered an earth ward in about 4 s; held up
  with no blows, it faded at 0 mana after about 50 s; on the block it came up with each guard, kept its wear
  (209, then 199), and each perfect parry set the attacker burning.

## Not yet
- Captains and mages raising wards of their own; the five ward skills' differences; each element's small extra;
  a ward keeping off the matching enemy skill; the effects on bosses halving with repeats.

## Enemy wards (18 Dec 2026, [placeholder] rules)
- A captain or worse whose race has an element raises a ward of it as the fight starts: a quarter of its health
  (`Simulation::enemyRaisesWard`). Not the story's own bosses, whose fights are tuned as they are. Mages too, once
  there are enemy mages.
- Your blows wear it as yours is worn (`MagicSystem::wardTakes`): your spell's element against its, weapons x1.
  Broken: "<name>'s ward breaks.", and what's left of the blow goes through.
- Drawn as the player's shield is, in front of it and facing you, fainter as it wears.
- Seen: a beast-man captain raised a wind ward of 252 and it broke under blows 15 s later.
