# Chakram

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carrier:** Selena (the Sudarshana Chakra: Vishnu's disc, which "never misses, always returns"). Her relic returns by its own power; a standard chakram doesn't, so the player's version uses magic or a tether to come back. **After any change, run the canon check in the README.**

**Weapon code:** `chk`. **Sockets:** `grip_main` (held on the index finger or in the hand), `projectile_spawn`, `chakram_rest` (several can be carried on the forearm, the turban or the belt). Add a `spin` bone on the chakram mesh for its rotation in flight.

**The weapon:** a flat steel ring, sharpened on the outer edge, 12–30 cm across. The Sikh Nihang warriors carried several, sometimes stacked on a tall turban, and threw them either spinning off the index finger or flat like a frisbee.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Nihang throws** | Sikh *chakkar* | Ranged, rhythmic, curving throws | Warden |
| **Hand-held ring** | Held as a slashing blade | Close, spinning slashes with the edge | Sentinel |

---

## Nihang throws

**Idea:** two throws. The *finger spin*: the ring is spun around the raised index finger to build speed, then released with a snap. The *flat throw*: gripped between finger and thumb and thrown sidearm with a flick of the wrist, flying flat and curving.

**Body:** sideways, throwing arm back. The finger spin is a showpiece wind-up; the flat throw is quick.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `chk_nih_idle` | Ring held at the side, a second ring ready. | — | Combat Idle, edited |
| `chk_nih_finger_spin` | Spin the ring on the raised index finger, then release overhead. Holdable for a charge. | `release` | Keyframe |
| `chk_nih_flat_throw` | Quick sidearm flick: the ring flies flat and curves. | `release` | Crouch Pull and Throw, edited |
| `chk_nih_double` | Both hands throw in quick succession. | `release` ×2 | Keyframe |
| `chk_nih_catch` | Catch the returning ring, spin it once and settle back to idle. | `catch` | Keyframe |

**Code notes:** the projectile follows a curve, not a straight line. For Selena's relic and the magic version, the ring hits up to N targets and returns to `catch`. Damage could build on each bounce.

## Hand-held ring

**Idea:** the chakram is held in the hand and used to slash with its outer edge in tight spinning arcs, close to the body. It can also catch and turn a blade.

**Body:** low and turning; strikes come from spinning the body.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `chk_held_idle` | Ring held in the hand, edge outward. | — | Keyframe |
| `chk_held_slash_combo` | Three spinning slashes, turning the body each time. | hit ×3, cancel, trail | Double Blade Spin, edited |
| `chk_held_parry` | Catch an incoming blade inside the ring and turn it aside. | parry | Keyframe |
| `chk_held_throw_close` | From a slash, release the ring at short range. | `release` | Keyframe |

## Sources

- [Chakram (Wikipedia)](https://en.Wikipedia.com/wiki/Chakram)
- [Gold-decorated quoits (Wallace Collection)](https://www.wallacecollection.org/explore/explore-in-depth/the-sikh-empire/sikh-arms-armour/spotlight-arms-armour/gold-decorated-quoits-chakkar-chakra-chakram/)
- [Weapon Wednesday: chakram from India (Royal Ontario Museum)](https://www.rom.on.ca/blogs/weapon-wednesday-chakram-india)
- [Weapon Masters: the deadly chakram (SikhNet)](https://www.sikhnet.com/daily-news/weapon-masters-deadly-chakram)
- [Chakkar (SikhiWiki)](https://www.sikhiwiki.org/index.php/Chakkar)
