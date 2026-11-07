# Axes

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon:** no named canon carrier. Suits enemy races and Earthborn soldiers alike. **After any change, run the canon check in the README.**

**Weapon code:** `ax`. **Sockets:** `grip_main`, `grip_off` (two-handed), `tip` (the blade's edge centre), `edge_start` / `edge_end` (the curve of the edge), `hook` (the beard of the head, for hooking), `sheath_back` or `sheath_hip_r`, `projectile_spawn`.

**The weapons:** a two-handed long axe, a one-handed bearded axe, and small throwing axes. All the weight sits in the head, so the swing is a big arc and the head drags hard after contact. The beard (the lower hook of the blade) can catch shields, weapons and limbs.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Dane axe** | Viking-age two-handed axe | Huge, slow arcs; hooks and pulls | Templar |
| **Bearded axe and shield** | Viking-age one-handed axe | Hook the shield, then strike | Warden |
| **Thrown axe** | Frankish *francisca*, general | Ranged opener | Any |

---

## Dane axe

**Idea:** a long two-handed axe whose reach outdoes most swords. Big diagonal and overhead arcs, with the hands sliding along the haft: close to the head for control, spread out to the end for reach and power. The beard hooks a shield's rim or a leg and drags it.

**Body:** wide stance; the whole body turns with each swing. Long recovery, broken up with armor windows.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ax_dane_idle` | Axe across the body, hands spread on the haft. | — | Axe Stance |
| `ax_dane_overhead` | Big overhead chop, the hands sliding to the end of the haft. | hit, armor, knockback, trail | Charged Axe Chop |
| `ax_dane_diagonal` | Diagonal arc, flowing on into a second diagonal the other way. | hit ×2, cancel | Weapon Combo 2, edited |
| `ax_dane_hook_pull` | Hook the beard over a shield rim or an ankle and pull hard. | grab, hit | Keyframe |
| `ax_dane_spin` | Full spinning swing that clears a circle. | hit (area), armor | Axe Spin Attack |
| `ax_dane_haft_jab` | Short jab with the butt end of the haft to make space. | hit, knockback | Keyframe |

## Bearded axe and shield

**Idea:** the one-handed axe and round shield work as a pair. The beard hooks the enemy's shield and pulls it away, opening them for a chop or a shield punch.

**Body:** upright, shield forward, axe raised behind it.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ax_beard_idle` | Shield forward, axe cocked high. | — | Combat Idle, edited |
| `ax_beard_chop` | Overhand chop over the top of the shield. | hit, cancel | Attack, edited |
| `ax_beard_shield_hook` | Hook the enemy's shield and yank it aside. | grab | Keyframe |
| `ax_beard_hook_chop` | Hook, then chop into the opening. | grab, hit | Keyframe |
| `ax_beard_combo` | Chop, shield punch, chop. | hit ×3, cancel | Triple Combo Attack, edited |

## Thrown axe

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `ax_throw` | Overhand throw: the axe tumbles end over end. | `release` | Crouch Pull and Throw, edited |
| `ax_throw_charge` | Throw while running in, then draw the main weapon. | `release`, `unsheathe` | Keyframe |

## Sources

- [Le Jeu de la Hache](https://www.thearma.org/spotlight/lejeudelahache.htm) (for axe-head and haft handling)
- [Differences in one-handed mace, axe and club vs. one-handed sword (ARMA forum)](https://thearma.org/forum/viewtopic.php?p=40493)
