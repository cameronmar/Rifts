# Longsword

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carriers:** Adam (Excalibur), Nuriel (the Flaming Sword of Eden). **After any change, run the canon check in the README.**

**Weapon code:** `ls`. **Sockets:** `grip_main`, `grip_off`, `grip_alt` (on the blade, for half-sword), `tip`, `edge_start`, `edge_end`, `sheath_hip_l`.

**The weapon:** a hand-and-a-half sword, about 110–130 cm, with a long enough handle for two hands. Lighter and quicker than the greatsword: it recovers fast, so it's built around chaining and reading the opponent rather than momentum.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Liechtenauer** | German, 14th–15th c. | Aggressive; take the initiative and keep it | Warden |
| **Fiore** | Italian, *Flower of Battle* (c. 1400) | Poised, reads the cross of blades, finishes with grapples | Sentinel |
| **Armoured half-sword** | German *Harnischfechten* | Heavy, close, brutal; fights a man in plate | Templar |

---

## Liechtenauer: the master cuts

**Idea:** strike first and keep the opponent reacting. The core is the five master cuts, each of which attacks and defends at once.

**Body:** forward and committed. Guards flow into cuts without pausing: high guard (*vom Tag*), the hanging guard by the head (*Ochs*), the low thrusting guard by the hip (*Pflug*) and the low "fool's" guard (*Alber*).

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ls_lich_idle` | *Vom Tag*: sword held up by the right shoulder, point up. | — | Combat Idle, edited |
| `ls_lich_zornhau` | Wrath cut: a strong diagonal from the right shoulder, taking the centre line. | hit, cancel, trail | Charged Slash, edited |
| `ls_lich_zwerchhau` | Crosswise cut: a horizontal cut to the head with the hands held high, hilt protecting the head. | hit, cancel | Left Slash, edited |
| `ls_lich_krumphau` | Crooked cut: hands crossed, striking the enemy's hands or blade from the side. | hit (disarm chance) | Keyframe |
| `ls_lich_schielhau` | Squinting cut: the short edge comes over onto the shoulder while the point threatens the face. | hit, cancel | Keyframe |
| `ls_lich_scheitelhau` | Parting cut: straight down the middle, arms fully extended, outreaching a low guard. | hit, trail | Sword Judgment, edited |
| `ls_lich_combo` | Zornhau into Zwerchhau into a thrust: the signature three-hit chain. | hit ×3, cancel | Triple Combo Attack, edited |

**Code notes:** this style rewards attacking first. A good fit is a bonus while the player keeps chaining without a gap.

## Fiore: the flower of battle

**Idea:** take a clear guard, meet the enemy's blade at the cross, and then choose: cut around, thrust, or step in and grapple or disarm.

**Body:** upright and settled, with clear poses. Key guards: *posta di donna* (sword back over the right shoulder), *posta di finestra* (sword up by the head, point at the face), *dente di zenghiaro* (boar's tooth: point low by the left knee).

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ls_fior_idle` | *Posta di donna*: sword cocked back over the right shoulder. | — | Keyframe |
| `ls_fior_guard_window` | Shift to *posta di finestra*. | — | Keyframe |
| `ls_fior_fendente` | Descending cut from *donna*, ending in a low guard. | hit, cancel | Attack, edited |
| `ls_fior_boar_thrust` | From boar's tooth, a rising thrust that drives the enemy's blade up and out. | hit, parry | Thrust Slash, edited |
| `ls_fior_cross_disarm` | Meet the blade at the cross, step in and wrench the sword from the enemy's hands. | parry, grab, hit (disarm) | Counterstrike, edited |
| `ls_fior_pommel_throw` | Step in, pommel to the face, leg behind theirs, throw. | grab, hit, throw | Keyframe |

**Code notes:** built for counters. `ls_fior_cross_disarm` needs a parry window and should only trigger from a timed parry.

## Armoured half-sword

**Idea:** a sword is near useless against plate, so the fighter grips the blade with the off hand and uses it like a short spear for the gaps. The murder-stroke (*Mordhau*) reverses the sword and hits with the crossguard like a hammer.

**Body:** low, square and close. Short, strong movements; no wide swings.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ls_harn_grip_switch` | Off hand slides from the handle onto the middle of the blade. | `grip_switch` | Keyframe |
| `ls_harn_idle` | Half-sword stance: point forward at the face, hilt by the hip. | — | Keyframe |
| `ls_harn_thrust` | Short, driving thrust at the armpit, visor or palm. | hit, armor | Keyframe |
| `ls_harn_mordhau` | Reverse the sword, grip the blade with both hands and hammer down with the crossguard. | hit, armor, knockback | Heavy Hammer Swing, edited |
| `ls_harn_bind_throw` | Use the sword as a lever across the enemy's body and throw them. | grab, throw | Keyframe |
| `ls_harn_grip_return` | Back to the normal grip. | `grip_switch` | Keyframe |

**Code notes:** treat this as a grip mode, like the zweihänder. It suits armoured enemies: bonus damage against high-defence targets.

## Sources

- [Fiore vs Liechtenauer: two masters, two traditions](https://hemapenzance.pages.dev/blog/fiore-vs-liechtenauer-two-masters-two-traditions)
- [Medieval German Longsword: the Hauptstücke of Johannes Liechtenauer](https://swordschool.teachable.com/courses/2304291)
- [The Longsword Techniques of Fiore dei Liberi](https://www.historicaleuropeanmartialarts.com/product/from-medieval-manuscript-to-modern-practice-the-longsword-techniques-of-fiore-dei-liberi/)
- [Historical swordfighting systems: an overview](https://science-and-fiction.org/swordfighting/historical_overview.html)
- [Half-sword (Wikipedia)](https://en.wikipedia.org/wiki/Half-sword)
