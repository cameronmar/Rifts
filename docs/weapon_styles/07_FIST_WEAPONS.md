# Fist weapons: cestus and gauntlets

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carriers:** Richard (the Cestus of Hercules, "a demigod's fists"), Selena (her gauntlets focus her magic: bronze and dark steel, with mana-storage crystals at the cuffs). **After any change, run the canon check in the README.**

**Weapon code:** `fst`. **Sockets:** none for grips (the gauntlets are skinned to, or parented on, the hand and forearm bones). `tip` on each fist (`tip_r`, `tip_l`) for hit traces; `cast_point` on each palm for spells.

**The weapons:** armoured fist wraps or gauntlets. No reach at all, so every style is about closing distance. Gauntlets also serve casters as a focus.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Caestus boxing** | Ancient Greek and Roman boxing | Heavy, straight blows; guard high | Templar |
| **Pankration** | Ancient Greek all-in fighting | Strikes into grapples and throws | Warden |
| **Focus gauntlets** | Book canon (Selena) | Hands shape and throw magic, melee as backup | Sentinel / Adept |

---

## Caestus boxing

**Idea:** ancient boxers wrapped their fists in weighted leather (*caestus*). The blows were big and straight, mostly to the head, with a high lead arm to fend off.

**Body:** upright, lead arm extended, rear fist cocked by the jaw. Slow, crushing power.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `fst_cae_idle` | Lead arm out, rear fist cocked high. | — | Library: Punching or Kicking category |
| `fst_cae_jab` | Fast lead-hand strike. | hit, cancel | Library: Punching or Kicking category, edited |
| `fst_cae_cross` | Heavy straight rear-hand blow, full hip turn. | hit, knockback | Library: Punching or Kicking category, edited |
| `fst_cae_overhand` | Looping overhand hammer blow down onto the head. | hit, armor, knockback | Keyframe |
| `fst_cae_ground_slam` | Both fists hammered into the ground: shockwave. | hit (area), armor | Keyframe |

## Pankration

**Idea:** anything goes except biting and gouging: punches, kicks, then clinch, trip and throw. Ends on the ground.

**Body:** crouched, hands open, moving forward to clinch.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `fst_pank_idle` | Low, hands open and forward. | — | Keyframe |
| `fst_pank_strike_combo` | Punch, punch, kick. | hit ×3, cancel | Library: Punching or Kicking category, edited |
| `fst_pank_clinch` | Close in and grab the head or body. | grab | Keyframe |
| `fst_pank_knee` | Knees from the clinch. | hit ×2 | Library: Punching or Kicking category, edited |
| `fst_pank_hip_throw` | Turn in and throw over the hip. | throw, hit | Keyframe |
| `fst_pank_ground_pound` | Strikes on a downed enemy. | hit ×3 | Keyframe |

**Code notes:** grapples (`grab` / `throw`) need a paired animation on the enemy. Start with throws against standard human-sized enemies only.

## Focus gauntlets

**Idea:** in the books, Selena's gauntlets focus and store mana. The hands shape the spell, and the gauntlets take a strike if the enemy closes in. This style is mostly casting poses with quick melee to buy space.

**Body:** upright, hands working in front of the chest. Casting poses should match the element.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `fst_foc_idle` | Hands ready near the chest, crystals glowing. | — | Keyframe |
| `fst_foc_cast_bolt` | Quick one-handed throw of a spell. | `cast` | Search the library for "magic" or "cast"; else keyframe |
| `fst_foc_cast_charged` | Both hands draw energy together, then release. Holdable. | `cast` | Search the library for "magic" or "cast"; else keyframe |
| `fst_foc_ward` | Palms forward, ward raised. | block, `cast` | Block preset, edited |
| `fst_foc_palm_strike` | Close-range palm strike with a burst of magic. | hit, knockback, `cast` | Keyframe |

**Code notes:** the crystal glow should track stored mana. Selena's kit holds a set amount (see the canon), so the gauntlets can show charge level.

## Sources

- [Ancient Greek boxing (Wikipedia)](https://en.wikipedia.org/wiki/Ancient_Greek_boxing)
- [Boxing in the ancient world (Cambridge)](https://cambridge.org/core/services/aop-cambridge-core/content/view/42C9A4CFC2DF7BF6B4423A1230768B51/9781107058019c1_22-33.pdf/boxing-in-the-ancient-world.pdf)
- [The evolution of combat from Olympia to Rome](https://sportshistorynetwork.com/gladiators/evolution-of-combat-from-olympia-to-rome)
