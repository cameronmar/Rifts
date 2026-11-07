# Spear

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carrier:** Nate (the Spear of Destiny). Michael drills him with it: "Run the spear up the line and back. Without dropping your foot." The player can use spears; the Spear of Destiny itself is Nate's. **After any change, run the canon check in the README.**

**Weapon code:** `spr`. **Sockets:** `grip_main` (rear hand), `grip_off` (front hand), `grip_alt` (front hand choked up near the head), `tip`, `sheath_back`, `projectile_spawn` (for throws).

**The weapon:** a spear about 2–2.5 m long. Reach is everything. The front hand guides, the rear hand drives, and the shaft slides through the front hand on a thrust.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Qiang** | Chinese spear | Whipping, circling tip; fast and fluid | Warden |
| **Fiore spear** | Italian, *Flower of Battle* | Clean guards, cover-and-thrust, exchanges | Sentinel |
| **Spear and shield** | Zulu *iklwa*, Greek hoplite | Close, shielded, short stabs | Templar |

---

## Qiang: the king of weapons

**Idea:** the tip moves in small circles to deflect and enter. The three core motions are the outward circle (*lan*), the inward circle (*na*) and the thrust (*zha*). They're chained into one rolling motion that parries and stabs together.

**Body:** low, long stance. The rear hand at the butt does most of the work, and the shaft slides through the front hand.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `spr_qiang_idle` | Low stance, tip at the enemy's eyes, rear hand at the hip. | — | Keyframe |
| `spr_qiang_lan_na_zha` | Outward circle, inward circle, thrust: the signature parry-and-stab. | parry, hit, cancel | Keyframe |
| `spr_qiang_thrust` | Long sliding thrust, the shaft running through the front hand. | hit, cancel | Thrust Slash, edited |
| `spr_qiang_sweep` | Low sweeping arc with the shaft at the legs. | hit, knockback | Reaping Swing, edited |
| `spr_qiang_spin` | Spin the spear around the body to clear space, then back to guard. | hit (area) | Double Blade Spin, edited |

## Fiore spear

**Idea:** take a guard, meet the enemy's spear with yours, cover it, and thrust down the line before they can recover. Also covers the *exchange of thrusts*: beat their point aside while stepping in.

**Body:** upright and balanced; clean transitions between a high guard (spear overhead, point down at the face) and a low guard (point at the knees).

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `spr_fior_idle_high` | Spear held overhead, point angled down at the enemy. | — | Keyframe |
| `spr_fior_idle_low` | Point low, rear hand high. | — | Keyframe |
| `spr_fior_cover_thrust` | Beat the enemy's point aside and thrust in one motion. | parry, hit | Counterstrike, edited |
| `spr_fior_overhead_thrust` | Thrust down from the high guard. | hit, cancel | Keyframe |
| `spr_fior_butt_strike` | Reverse and drive the butt into a close enemy. | hit, knockback | Keyframe |

## Spear and shield

**Idea:** a short stabbing spear held overhand or underhand next to a shield. Hook the enemy's shield aside with yours, then stab. Close, fast and brutal.

**Body:** crouched behind the shield, spear at shoulder height.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `spr_shld_idle` | Behind the shield, spear held overhand above it. | block | Block preset, edited |
| `spr_shld_overhand_stab` | Stab down over the top of the shield. | hit, cancel | Keyframe |
| `spr_shld_hook_stab` | Hook the enemy's shield aside with the edge of yours, then stab underarm. | grab, hit | Keyframe |
| `spr_shld_brace` | Plant the spear butt and brace against a charge. | armor, hit (on charging enemies) | Keyframe |

## Shared spear clips

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `spr_throw` | Run-up and overhand throw. | `release` | Crouch Pull and Throw, edited |
| `spr_vault` | Plant the spear and vault over a gap or an enemy. Root motion. | footsteps | Keyframe |

## Sources

- [Interpretation of Fiore dei Liberi's spear plays (Acta Periodica Duellatorum)](https://bop.unibe.ch/apd/article/view/7703)
- [A comparative analysis of traditional and modern spear fighting techniques](https://historyrise.com/article/a-comparative-analysis-of-traditional-and-modern-spear-fighting-techniques/)
- [Iklwa (Wikipedia)](https://EN.wikipedia.com/wiki/Iklwa) · [List of types of spears (Wikipedia)](https://en.wikipedia.org/wiki/List_of_types_of_spears)
