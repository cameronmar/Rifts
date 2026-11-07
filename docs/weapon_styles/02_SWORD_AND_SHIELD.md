# One-handed sword and shield

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carriers:** Raphael (short sword); Rook and Sam (shields: Rook's wards became a wall, and Sam's shield tech carries the Aegis's mana). **After any change, run the canon check in the README.**

**Weapon code:** `ss`. **Sockets:** `grip_main`, `tip`, `edge_start`, `edge_end`, `sheath_hip_l`, `shield_arm` (shield and buckler parented to the left forearm).

**The weapons:** a one-handed sword (arming sword or short sword) with an off-hand shield. Three shield sizes give three styles: the small buckler held in the fist, the big rectangular shield for formations, and the round shield for open fighting. This doc also covers the shield on its own, for a Rook-style defender.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Sword and buckler** | I.33 (c. 1300), the oldest surviving fencing manual | Quick, technical, hands work together | Sentinel |
| **Shield wall** | Roman *gladius* and *scutum* | Disciplined, defensive, stab from behind cover | Templar |
| **Round shield** | Viking-age sword and round shield | Mobile; the shield is a weapon too | Warden |

---

## Sword and buckler (I.33)

**Idea:** the buckler is a small fist shield that protects the sword hand, and the two move together as one unit. The signature move is binding the enemy's sword, then pinning their arms with the buckler (*Schiltslac*) and striking.

**Body:** low, turned slightly sideways, sword and buckler close together. The first guard holds the sword low under the left arm.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ss_buck_idle` | First ward: sword under the left arm, buckler covering the hand. | — | Keyframe |
| `ss_buck_cut` | Quick cut with the buckler following the sword hand. | hit, cancel | Attack, edited |
| `ss_buck_bind` | Meet the enemy's blade and bind it. | parry | Keyframe |
| `ss_buck_shield_strike` | From the bind, the buckler pins the enemy's arms, then a cut. | grab, hit | Keyframe |
| `ss_buck_thrust` | Short, fast thrust under the buckler. | hit, cancel | Thrust Slash, edited |

## Shield wall (gladius and scutum)

**Idea:** stay behind a large shield, punch with it, and stab with the short sword through the gaps. It's a team style: it gets stronger next to allies.

**Body:** low crouch behind the shield, weight forward, sword held back at the hip, point forward.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ss_wall_idle` | Crouched behind the shield, sword ready at the hip. | block | Block preset, edited |
| `ss_wall_stab` | Short stab out from beside the shield, then straight back. | hit, block (shield stays up) | Thrust Slash, edited |
| `ss_wall_boss_punch` | Punch the shield's boss forward into the enemy. | hit, knockback | Keyframe |
| `ss_wall_brace` | Plant the feet and brace against a heavy blow or a charge. | block, armor | Block preset, edited |
| `ss_wall_advance` | Step forward behind the shield, pushing. Root motion. | block, footsteps | Keyframe |

**Code notes:** a bonus to block and damage while an ally stands next to the player suits the co-op design.

## Round shield (Viking age)

**Idea:** the round shield is held by a centre grip, so it moves freely. It can hook and drag the enemy's shield, punch with its rim, and even cut with its edge. The sword attacks the openings the shield makes.

**Body:** upright and mobile, shield held out in front, sword raised behind it.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ss_round_idle` | Shield forward, sword cocked high behind it. | — | Combat Idle, edited |
| `ss_round_cut` | Overhand cut over the top of the shield. | hit, cancel | Attack, edited |
| `ss_round_rim_strike` | Punch the shield's rim into the enemy's face. | hit, knockback | Keyframe |
| `ss_round_hook_pull` | Hook the enemy's shield with the rim and drag it aside, then cut. | grab, hit | Keyframe |
| `ss_round_combo` | Cut, rim strike, cut. | hit ×3, cancel | Triple Combo Attack, edited |

## Shield alone (defender)

For a character fighting with only a shield, or with wards as a shield (Rook):

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ss_shield_raise` | Raise the shield and hold. | block | Block preset |
| `ss_shield_cover_ally` | Step across to put the shield in front of an ally. Root motion. | block | Keyframe |
| `ss_shield_bash` | Two-handed shield charge. | hit, knockback, armor | Keyframe |
| `ss_shield_hold_ward` | Feet dragging back under sustained pressure, then holding. Pairs with a ward spell. | block, armor, cast | Keyframe |

## Sources

- [I.33 guards](https://www.thearma.org/Manuals/I33-guards.html) · [The guards of I.33 and their footwork and cuts](https://thearma.org/essays/I33-guards-footwork.html)
- [Lignitzer's sword and buckler teachings](https://thearma.org/essays/LeignitzerSandB.htm) · [The sword and buckler](https://thearma.org/essays/SwordandBucklerP3.htm)
