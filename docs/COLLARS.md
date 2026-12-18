# The Collar-Master and the collars (18 Dec 2026)

Decisions: the project's notes (boss-verdicts.md); [placeholder] parts: placeholder-designs.md.

## The Collar-Master (the arms wagons, a1_smith)
- A captain (an orc), a heavy boss, the first that can be collared.
- [placeholder] His thrown collar on its chain: at one who keeps 1-5.5 m off, every 8 s or so, wound up slowly with
  the red "!". No guarding or parrying it. Caught, you're dragged to his feet and his heaviest blow comes next
  (`Simulation::collarThrow`). Roll or dodge it.
- Measured: a masher was caught and died with him on 73%; one who parries and rolls rolled the collar and beat him.
- Test mode: "The arms wagons" (Dungeons and raids).

## The verdict
- A beaten dungeon or raid boss awaits your verdict (`Fate::Book`): kill, trial, collar, and your orders' own.
  The phone always asked it; the PC now does too, as a list (`Ui::choice`, `Shell::showFate`).

## The Collar Room
- Collared bosses are generals: a raid's boss a main one, a dungeon's a medium one. [placeholder] The room holds
  one main and two medium to start, and one more of each per Hall level. Full, collaring is refused with a message
  until one is freed or killed (`Fate::Book::letGo`: freed, they stay with you if your trust is at least your fear,
  else go back to the enemy). The screen for that is still to make.
- [placeholder] Each general adds to your damage: +2% a main boss, +1% a medium one (`collarDamageMult`).
- Territory collars (generals of held ground) still go on the wall for its XP and aren't limited.
- Tests: tools/tests/collar_test.cpp.
- Still to make: a general fighting beside you in territory battles as itself, and its ultimate on your bar.
