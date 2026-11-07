# Bow

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon:** no named canon carrier. Remember that only mana kills what comes through a rift, so arrows need mana-charged heads (gem or crystal tips) to hurt rift creatures. **After any change, run the canon check in the README.**

**Weapon code:** `bow`. **Sockets:** `grip_main` (bow hand: the left hand for a right-handed archer), `string` (bowstring pull point, follows the drawing hand), `nock` (arrow nock point), `quiver`, `projectile_spawn`, `sheath_back`.

**The weapon:** a bow plus arrows. The arrow is a separate mesh: drawn from the quiver, nocked, held at full draw, then released. The bowstring must stay attached to the drawing hand through the whole draw, so it needs its own bones or a shape key.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Horse-archer** | Mongolian, thumb draw | Fast, mobile, shoots on the move | Warden |
| **Longbow** | English longbow | Heavy draw, big hits, volleys | Templar |
| **Kyūdō** | Japanese archery, the eight stages | Still, precise, perfect form | Sentinel |

Meshy has the most library support for this weapon. Start from its archery clips wherever possible.

---

## Horse-archer

**Idea:** the Mongols drew with the thumb, using a thumb ring, and shot fast from horseback in every direction. It's the most mobile style: shoot while moving, turn and shoot behind.

**Body:** light, always moving; the draw is short and quick.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `bow_horse_idle` | Bow held low, arrow ready between the fingers. | — | Combat Idle, edited |
| `bow_horse_quick_shot` | Fast thumb-draw shot. | `release` | Archery Shot 1 |
| `bow_horse_run_shot` | Shoot while running. | `release`, footsteps | Run and Shoot |
| `bow_horse_back_shot` | Turn at the waist and shoot behind while moving away. | `release` | Walk Backward While Shooting |
| `bow_horse_rapid` | Three arrows in quick succession. | `release` ×3 | Archery Shot 2, edited |

## Longbow

**Idea:** a tall bow with a very heavy draw, using the whole back to pull. Slow to draw, but each arrow hits hard; English archers shot in high arcs for volleys.

**Body:** square on, leaning into the bow; the draw comes from the back, not just the arms.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `bow_long_idle` | Tall bow held upright, arrow nocked. | — | Keyframe |
| `bow_long_draw_hold` | Full heavy draw to the ear, then hold. Holdable (charge). | `draw_full` | Archery Aim with Lateral Scan |
| `bow_long_release` | Release from full draw. | `release` | Archery Shot |
| `bow_long_volley` | Angle up and loose a high arc that lands in an area. | `release` (area) | Archery Shot 3, edited |
| `bow_long_stake` | Plant a sharpened stake against charges. | — | Keyframe |

## Kyūdō: the eight stages

**Idea:** Japanese archery breaks every shot into eight stages (*hassetsu*): footing, settling the body, readying the bow, raising, drawing apart, full draw, release and the remaining form after the release. In play, this is the precise, critical-hit shot.

**Body:** perfectly still and upright; the bow is raised above the head before the draw.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `bow_kyu_idle` | Standing still, bow and arrow held at the hip. | — | Keyframe |
| `bow_kyu_raise_draw` | Raise the bow above the head and draw down into full draw. | `draw_full` | Keyframe |
| `bow_kyu_release` | Release, then hold the form after the shot (*zanshin*). | `release` | Archery Shot, edited |
| `bow_kyu_aimed_shot` | The full sequence as one clip, for a charged critical shot. | `draw_full`, `release` | Keyframe |

## Shared bow clips

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `bow_draw_arrow` | Take an arrow from the quiver and nock it. | — | Draw and Shoot from Back |
| `bow_aim_walk` | Walk forward and back while aiming. | `draw_full` | Walk Forward / Backward with Bow Aimed |
| `bow_melee_bash` | Strike with the bow limb at close range. | hit, knockback | Keyframe |

## Sources

- [Bow draw (Wikipedia)](https://en.wikipedia.org/wiki/Bow_draw)
- [Mongol bow (Wikipedia)](https://wikipedia.com/wiki/Mongol_bow)
- [Mongolian horse archery (Wikiversity)](https://en.wikiversity.org/wiki/Mongolian_horse_archery)
