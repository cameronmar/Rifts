# Katana

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon:** Kusanagi is a relic of Eden (the Medjay's hoard, found at Atsuta Shrine) and becomes Rook's. **After any change, run the canon check in the README.**

**Weapon code:** `kat`. **Sockets:** `grip_main`, `grip_off`, `tip`, `edge_start`, `edge_end`, `sheath_hip_l` (the scabbard, *saya*, stays on the left hip and is animated as a separate object).

**The weapon:** a curved, single-edged two-handed sword, around 100 cm. It cuts by drawing the edge along the target, so every cut ends with a pull, not a chop.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Iaijutsu** | The art of the draw | Still, then sudden; one decisive cut from the sheath | Sentinel |
| **Kenjutsu** | Classical sword schools | Clean stances, committed cuts, steady pressure | Warden |

---

## Iaijutsu: the draw

**Idea:** the fight is decided in the draw. The sword comes out of the scabbard and cuts in one motion, followed by a finishing cut, a flick to clear the blade (*chiburi*) and a slow, controlled return to the sheath (*nōtō*).

**Body:** completely still before the draw, then explosive. The left hand pulls the scabbard back as the right draws, so the blade clears faster.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `kat_iai_ready` | Hand resting on the hilt, sword sheathed, weight low. Holdable (charge). | — | Keyframe |
| `kat_iai_nukitsuke` | Draw-cut: blade leaves the scabbard in a horizontal cut. The left hand pulls the scabbard back. | `unsheathe`, hit, trail | Keyframe |
| `kat_iai_kirioroshi` | Finishing cut straight down with both hands. | hit, trail | Sword Judgment, edited |
| `kat_iai_chiburi` | Sharp flick to clear the blade. | — | Keyframe |
| `kat_iai_noto` | Slow return to the scabbard. | `sheathe` | Keyframe |

**Code notes:** a natural charge attack. Holding `kat_iai_ready` builds damage, and the draw cut releases it. The sheathe at the end is a vulnerable window.

## Kenjutsu: the stances

**Idea:** five stances (*kamae*) set up the cuts: high (*jōdan*), middle (*chūdan*), low (*gedan*), the vertical shoulder stance (*hassō*) and the hidden blade behind the hip (*waki*). The cuts are the diagonal *kesa-giri*, the rising *kiri-age* and the thrust (*tsuki*).

**Body:** hips square, both hands on the hilt, small sliding steps. Cuts finish with the arms extended and the blade stopped at the target's height.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `kat_ken_idle` | *Chūdan*: point at the throat. | — | Combat Idle, edited |
| `kat_ken_stance_jodan` | Shift to *jōdan*: sword raised overhead. | — | Keyframe |
| `kat_ken_kesa_giri` | Diagonal cut from shoulder to opposite hip. | hit, cancel, trail | Charged Slash, edited |
| `kat_ken_kiri_age` | Rising diagonal from low. | hit, cancel, trail | Keyframe |
| `kat_ken_tsuki` | Straight thrust with a sliding step. | hit, cancel | Thrust Slash, edited |
| `kat_ken_combo` | *Kesa-giri*, *kiri-age*, *tsuki*. | hit ×3, cancel | Triple Combo Attack, edited |

## Sources

- [Bujinkan Iaijutsu](https://www.insideninjutsu.com/articles/bujinkan-iaijutsu)
