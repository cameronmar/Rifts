# Ultimates

Cameron, 29 Nov 2026: "they will be charged by killstreak ... a meter go around the joystick control that fills with
each kill and then when it reaches max the skill highlights. I want them to be large AOE that are very powerful and
cinematic."

## The charge (`UltCharge.h`)

- Ten ordinary kills fill it. An elite counts as 2.5 and a captain as 4.
- A kill within 8 seconds of the last builds a streak: each is worth 25% more, up to double. A steady streak of
  ordinary kills fills it in about six.
- It never drains. An ultimate's kills don't count for 5 seconds, so it can't refill itself. It isn't saved.
- It replaces the once-a-battle limit, and ultimates no longer cost mana or stamina or have a cooldown.
- Both ultimate buttons share one charge.
- If a spell ultimate is cut off before it leaves the hand, the charge comes back. The player can't be hurt for 5
  seconds from the start of a spell ultimate, or about 4 for a weapon's.
- `UltMeterView.kt` lights up the stick's own ring (`ui_joystick_ring_lit.png`) and shows the streak count. When it's
  full, the ring breathes and the button glows and pulses.

## The element ultimates (`Simulation::stepUltStorm`)

Each starts with the weapon ultimates' camera cut-in and name. They reach 11 m, around the caster with a mage's staff
and otherwise around the target (or 5 m ahead without one). Outdoors, the camera then draws back to show it all.

| Element | What happens |
| --- | --- |
| Fire | 12 burning rocks fall on enemies and the ground, then a huge one |
| Water | A wave runs out, hitting each enemy once, then drags them back in |
| Wind | A cyclone pulls enemies in and whirls them round (captains and up resist) |
| Earth | The ground breaks open in five widening rings |

Each ends by throwing everyone in reach, with slow motion, a flash and a hard shake. The finale deals 1.6 times the
spell's damage. Before that, the wave and each ground ring add 0.5, each rock 0.35 and the cyclone 0.6 in total.

## The weapon ultimates

Severing Moon marks up to 14 enemies within 14 m, then breaks the ground 8 m round you. Worldbreaker has five rings,
out to 11.5 m. Starfall is 54 arrows over 9 m. Unbroken Rampart also strikes all round: 5, 7, then 9 m.

## In the demo

Breaking the collar gives you your element's ultimate (`Character::giveUltimate`), even if its skill isn't unlocked.
It goes on an ultimate button if both are empty. It's given again each time a save loads, so clearing both buttons
doesn't last past a reload.

TEST MODES, Battle: "Ultimates: fire / water / wind / earth". The live command `ult` fills the charge.

**Played on the phone (29 Nov 2026):** all four element ultimates, from the Ultimates test modes. The ring, the lit
button, the name, the cut-in and the pulled-back camera all worked, and each killed four level 1 orcs before its
finale. Kills then started filling the ring again. The earth cut-in's camera started inside a tent: it now takes the
clearer side and stays in front of whatever is in the way (`Simulation::clearTo`).

**Not checked:** the weapon ultimates, the mage's staff, getting one by breaking the collar, the finale on enemies
that survive to it, indoors, first person, and the frame rate. **Not tuned:** damage and fill rate.

## Tuning knobs (30 Nov 2026, for the balance pass after the phone test)

- **Fill rate:** `UltCharge::kNeed` (10 ordinary kills), with streaks (`kStreak`, `kStreakMore`, `kStreakMost`).
- **Element ultimates' damage:** `Spell::getBaseDamage` for `SpellTier::ULTIMATE` (300, plus Intelligence, gear and the
  enemy's resistances), now also the element counter cycle (x1.25 / x0.8, `MagicSystem::counterMult`).
- Left unchanged until Cameron has played them: the numbers should come from a real session, not a guess.
