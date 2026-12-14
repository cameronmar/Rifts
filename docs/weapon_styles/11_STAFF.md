# Staff

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon:** Moses's staff was a relic wielded "with true understanding". The caster's staff style suits Adept-class characters. **After any change, run the canon check in the README.**

**Weapon code:** `stf`. **Sockets:** `grip_main`, `grip_off`, `grip_alt` (hands moving along the shaft), `tip` (top end), `tip_low` (bottom end), `cast_point` (the staff head, for spells), `sheath_back`.

**The weapon:** a straight wooden or metal staff, 1.8–2.5 m. Both ends strike. The hands slide and change position constantly, which makes it one of the most IK-heavy weapons.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Quarterstaff** | English, George Silver (1599) | Strong, simple, holds ground | Templar |
| **Bōjutsu** | Japanese staff art | Fast, spinning, both ends | Warden |
| **Caster's staff** | Book canon | Channels and throws magic; melee to make space | Sentinel / Adept |

---

## Quarterstaff

**Idea:** George Silver rated the quarterstaff above most weapons. It's held with hands spread roughly a third apart, the strikes are hard blows with either end, and the long reach keeps enemies away.

**Body:** upright, wide-set hands, small steps forward and back.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `stf_qs_idle` | Hands a third apart, front end angled at the enemy's face. | — | Keyframe |
| `stf_qs_overhead` | Overhead blow with the front end. | hit, cancel | Attack, edited |
| `stf_qs_thrust` | Thrust with the front end, the rear hand driving. | hit, knockback | Thrust Slash, edited |
| `stf_qs_back_end` | Bring the rear end round for a blow from the other side. | hit, cancel | Keyframe |
| `stf_qs_block` | Haft held across to take a blow. | block | Block preset, edited |

## Bōjutsu

**Idea:** the Japanese long staff (*bō*) spins, sweeps and strikes with both ends in fluid combinations, the hands sliding to change reach mid-move.

**Body:** low and dynamic; spins come from the body, not just the wrists.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `stf_bo_idle` | Staff held at the side, one end low. | — | Combat Idle, edited |
| `stf_bo_spin` | **Loop.** Figure-eight spin in front of the body. Deflects projectiles. | parry (projectiles), hit | Double Blade Spin, edited |
| `stf_bo_sweep` | Low sweep at the legs. | hit, knockback | Reaping Swing, edited |
| `stf_bo_combo` | Strike with one end, then the other, then a thrust. | hit ×3, cancel | Triple Combo Attack, edited |
| `stf_bo_vault` | Plant the staff and vault into a kick. Root motion. | hit | Keyframe |

## Caster's staff

> **Changed 29 Nov 2026 (Cameron).** Some staves are melee weapons, but a mage's staff is a special weapon used only for casting magic. It's now its own weapon (`MAGE_STAFF`) and never strikes, so the melee below no longer applies, and melee staves no longer have this style. See `docs/CINEMATIC.md`, sections J and K.

**Idea:** the staff focuses and throws magic from its head. Melee is a backup: short sweeps and pushes to get space to cast.

**Body:** upright, staff held in one hand or planted beside the caster.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `stf_cast_idle` | Staff planted beside the caster, head glowing. | — | Keyframe |
| `stf_cast_bolt` | Point the staff head and release. | `cast` | Search the library for "magic" or "cast"; else keyframe |
| `stf_cast_channel` | Staff raised in both hands, channelling. Holdable. | `cast` | Keyframe |
| `stf_cast_ground` | Strike the butt on the ground: area spell. | `cast` (area) | Keyframe |
| `stf_cast_push` | Sweep the staff to knock a close enemy back. | hit, knockback | Reaping Swing, edited |

## Sources

- [Quarterstaff (Wikipedia)](https://en.wikipedia.org/wiki/Quarterstaff)
- [The quarterstaff (Arms and Armor)](https://arms-n-armor.com/blogs/news/the-quarterstaff)
- [Bōjutsu (Wikipedia)](https://en.wikipedia.com/wiki/Bojutsu)
