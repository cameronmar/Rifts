# Daggers

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carrier:** Hermes (Gabriel) keeps daggers as his own weapons. **After any change, run the canon check in the README.**

**Weapon code:** `dg`. **Sockets:** `grip_main`, `grip_off_weapon` (second dagger), `tip`, `sheath_hip_r`, `sheath_hip_l`, `projectile_spawn`.

**The weapon:** a fighting knife or dagger, 25–40 cm. Very short reach, very fast. Animation is all about speed and getting inside: almost no anticipation, short recovery.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Reverse grip** | Filipino knife (*daga*) | Close, slashing, relentless | Warden |
| **Dagger locks** | Fiore's dagger plays | Disarms, joint locks, throws | Sentinel |
| **Thrown knives** | General | Ranged harassment | Any |

---

## Reverse grip

**Idea:** held with the blade down along the forearm, the knife slashes and hooks in short arcs and stabs downward. The free hand checks and pushes the enemy's arm aside.

**Body:** crouched, close, on the balls of the feet. Movements are short and come from the hips.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `dg_rev_idle` | Low crouch, blade down along the forearm, free hand up. | — | Combat Idle, edited |
| `dg_rev_slash_combo` | Four quick slashes, alternating directions. | hit ×4, cancel | Triple Combo Attack, edited (sped up) |
| `dg_rev_hook` | Hook behind the enemy's arm or neck and pull. | hit, grab | Keyframe |
| `dg_rev_down_stab` | Downward stab to the collarbone. | hit | Keyframe |
| `dg_rev_backstab` | Step behind and stab: high damage from behind. | hit | Keyframe |

## Dagger locks (Fiore)

**Idea:** most of Fiore's dagger plays are about the defender: catch the attacking arm, then lock, disarm or throw. The dagger is often taken from the attacker and turned on them.

**Body:** upright, ready to catch with both hands.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `dg_lock_idle` | Dagger held forward, free hand open to catch. | — | Keyframe |
| `dg_lock_catch_disarm` | Catch the attacker's wrist, twist and take the weapon. | parry, grab, hit (disarm) | Counterstrike, edited |
| `dg_lock_arm_break` | Catch, then lever the elbow. | parry, grab, hit | Keyframe |
| `dg_lock_throw` | Catch, step behind and throw them down. | parry, grab, throw | Keyframe |

## Thrown knives

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `dg_throw_single` | Quick overhand flick. | `release` | Crouch Pull and Throw, edited |
| `dg_throw_fan` | Three knives thrown in a fan from one hand. | `release` ×3 | Keyframe |
| `dg_throw_draw` | Draw a knife from the belt mid-move. | `unsheathe` | Keyframe |

## Sources

- [Filipino weaponry](https://jeet-kune-do.info/pages/filipino-weaponry)
- [Eskrima / Kali essentials (Black Belt)](https://www.blackbeltmag.com/eskrima-kali-essentials-the-filipino-martial-art-of-stick-hands-and-blades)
- [Historical swordfighting systems: an overview](https://science-and-fiction.org/swordfighting/historical_overview.html)
