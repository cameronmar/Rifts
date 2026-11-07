# Maces and hammers

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon:** the orc in Book 1 carries "a mace so large it looked less like a weapon and more like part of a butcher's table". The great hammer style is the obvious fit for that kind of enemy. **After any change, run the canon check in the README.**

**Weapon code:** `mh`. **Sockets:** `grip_main`, `grip_off` (two-handed), `tip` (the striking head), `spike` (the back spike or top spike), `sheath_hip_r` or `sheath_back`, `shield_arm`.

**The weapons:** blunt weapons made for armoured enemies. They don't cut; they crush and stun. A one-handed flanged mace, the pollaxe (a two-handed hammer with an axe blade or spike, and a spike on top) and the great hammer.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Mace and shield** | Medieval knight's mace | Steady, armour-breaking, stunning | Templar |
| **Pollaxe** | *Le Jeu de la Hache* (15th c.) | Versatile: hammer, spike, hook and haft | Sentinel |
| **Great hammer** | Fantasy staple, enemy bruisers | Enormous, slow, earth-shaking | Templar (enemy bruisers) |

---

## Mace and shield

**Idea:** short, heavy blows that don't need an edge to hurt a man in armour. Hits stun or stagger more than they kill.

**Body:** upright behind the shield; short swings from the elbow and shoulder.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `mh_mace_idle` | Shield forward, mace raised behind it. | — | Combat Idle, edited |
| `mh_mace_strike` | Overhand strike over the shield. | hit, cancel | Attack, edited |
| `mh_mace_backhand` | Backhand strike to the side of the head. | hit, cancel | Left Slash, edited |
| `mh_mace_stun_blow` | Wound-up blow to the helm that stuns. | hit (stun), armor | Charged Slash, edited |

## Pollaxe

**Idea:** a two-handed weapon with a hammer head, an axe blade or back spike, a top spike and a spike on the butt. The 15th-century treatise *Le Jeu de la Hache* fights with all of them: thrust with the top spike, strike with the hammer, hook with the back, and jab with the butt or the haft.

**Body:** hands spread on the haft like a quarterstaff, upright, always ready to use either end.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `mh_poll_idle` | Haft held across the body, head high. | — | Axe Stance, edited |
| `mh_poll_hammer` | Overhead hammer blow. | hit, armor, knockback | Heavy Hammer Swing, edited |
| `mh_poll_top_thrust` | Thrust with the top spike. | hit, cancel | Thrust Slash, edited |
| `mh_poll_hook` | Hook the back spike behind a leg or neck and pull. | grab, hit | Keyframe |
| `mh_poll_butt_jab` | Reverse and drive the butt spike back. | hit | Keyframe |
| `mh_poll_haft_block` | Block with the haft held between both hands. | block | Block preset, edited |

## Great hammer

**Idea:** a hammer too heavy for normal people. Every swing is a commitment; every hit sends people flying. Best for big enemies and Templar heavy hitters.

**Body:** very wide stance; the weight of the head pulls the whole body through.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `mh_great_idle` | Hammer head resting on the ground, hands on the haft. | — | Keyframe |
| `mh_great_swing` | Huge horizontal swing. The head drags the body round. | hit, armor, knockback | Heavy Hammer Swing |
| `mh_great_slam` | Overhead slam into the ground: shockwave. | hit (area), armor, knockback | Charged Axe Chop, edited |
| `mh_great_spin` | Spin with the hammer at arm's length. | hit (area), armor | Axe Spin Attack, edited |

**Code notes:** for blunt weapons, damage to high-defence enemies should be strong and add stun or stagger, giving a reason to choose them over blades.

## Sources

- [Poleaxe (Wikipedia)](https://en.wikipedia.org/wiki/Poleaxe)
- [Le Jeu de la Hache (ARMA)](https://www.thearma.org/spotlight/lejeudelahache.htm)
- [Typological debates around *Le Jeu de la Hache*](https://libmast.utm.my/Record/doaj.art-08235db0667d45d89c05e86e4f4bc38e)
- [Differences in one-handed mace, axe and club vs. one-handed sword (ARMA forum)](https://thearma.org/forum/viewtopic.php?p=40493)
