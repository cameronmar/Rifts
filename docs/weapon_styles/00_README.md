# Weapon Styles: index and shared pipeline

> **Linked canon.** Tracked in the [Canon Register](https://claude.ai/artifact/AY2yoxtAwCtyiyuPbMgQkb). **Depends on:** Systems Design (combat, orders, order variants), Lore Bible — Earth §2a (the relics and who carries what), Magic System Canon V2 (order names). **Feeds:** the Rifts combat code and animation assets. **After any change, run:** *Canon check: I changed [what] in weapon_styles/[file]. Check every linked doc in the Canon Register for conflicts with the book and the game, list them, and propose the downstream changes.* (or /canon-sync)
> Coder: if a move can't be built as written, note it in that weapon's doc and flag it, so the design docs get updated rather than drifting.

**Updated:** 7 Nov 2026. **For:** whoever rigs and animates characters for *Rifts* in Meshy and Blender.

Every weapon type has two or three fighting styles, each taken from a real martial tradition, so they look and feel different on screen. This file holds everything the weapon docs share: the Meshy pipeline, the phase timing, the event names and the shared clips. Each weapon doc only lists what's specific to that weapon.

## The weapon docs

| File | Weapon | Styles | Canon carriers |
|---|---|---|---|
| [`../WEAPON_STYLES_GREATSWORD.md`](../WEAPON_STYLES_GREATSWORD.md) | Greatsword | Montante, Zweihänder, Spadone | — |
| [`01_LONGSWORD.md`](01_LONGSWORD.md) | Longsword | Liechtenauer, Fiore, Armoured half-sword | Adam (Excalibur), Nuriel (Flaming Sword) |
| [`02_SWORD_AND_SHIELD.md`](02_SWORD_AND_SHIELD.md) | One-handed sword, shield | Sword and buckler, Shield wall, Round shield | Raphael (short sword), Rook and Sam (shields) |
| [`03_SPEAR.md`](03_SPEAR.md) | Spear | Qiang, Fiore spear, Spear and shield | Nate (Spear of Destiny) |
| [`04_KATANA.md`](04_KATANA.md) | Katana | Iaijutsu, Kenjutsu | Kusanagi |
| [`05_TWIN_BLADES.md`](05_TWIN_BLADES.md) | Twin blades | Double weave, Long and short | Selena (Amaterasu and Kagetsu), Michael |
| [`06_DAGGERS.md`](06_DAGGERS.md) | Daggers | Reverse grip, Dagger locks, Thrown | Hermes |
| [`07_FIST_WEAPONS.md`](07_FIST_WEAPONS.md) | Cestus, gauntlets | Caestus boxing, Pankration, Focus gauntlets | Richard (Cestus), Selena (gauntlets) |
| [`08_CHAKRAM.md`](08_CHAKRAM.md) | Chakram | Nihang throws, Hand-held ring | Selena (Sudarshana Chakra) |
| [`09_AXES.md`](09_AXES.md) | Axe | Dane axe, Bearded axe and shield, Thrown axe | — |
| [`10_MACES_AND_HAMMERS.md`](10_MACES_AND_HAMMERS.md) | Mace, war hammer, pollaxe | Mace and shield, Pollaxe, Great hammer | — (the orc's mace in Book 1) |
| [`11_STAFF.md`](11_STAFF.md) | Staff | Quarterstaff, Bōjutsu, Caster's staff | Moses's staff |
| [`12_BOW.md`](12_BOW.md) | Bow | Horse-archer, Longbow, Kyūdō | — |

**Code note:** there's no weapon type in the code yet (`Item.h` only has `HAND_L` and `HAND_R` slots). A `WeaponType` enum matching this table, plus a `FightingStyle` field, will be needed before any of this can be wired in.

### Suggested order mapping

Each weapon's styles are tagged with the order they suit best: **Templar** (strong, defensive, holds the line), **Warden** (agile, flowing, mobile) and **Sentinel** (precise, reads the enemy, counters; skills named "Watcher's"). These tags are suggestions only. Order variants are still an open item in Systems Design, so don't hard-code them.

---

## 1. Pipeline (Meshy → Blender → game)

**What Meshy does:** it auto-rigs humanoid and quadruped models (T-pose or A-pose works best) and has 500+ animation presets. It exports FBX (skeleton and animation) or GLB. It doesn't author custom moves, and its docs don't say how held props work.

**Meshy's weapon clips** (Fighting → Attacking with Weapon), useful as bases:
- **Melee:** Attack, Double Combo Attack, Triple Combo Attack, Weapon Combo 2, Left Slash, Thrust Slash, Charged Slash, Sword Judgment, Jump Attack, Double Blade Spin, Axe Spin Attack, Charged Axe Chop, Heavy Hammer Swing, Combat Idle.
- **Ranged:** Archery Shot (1–3), Archery Aim with Lateral Scan, Draw and Shoot from Back (1–2), Draw and Shoot Left, Side Shot, Run and Shoot, Walk Forward/Backward with Bow Aimed, Crouch Pull and Throw.
- **Other:** Simple Kick, 18 Blocking clips, Counterstrike, Dodge and Counter, Reaping Swing, Axe Stance.

**The workflow:**
1. Generate or upload the character in T-pose or A-pose, hands open and empty. Never bake a weapon into the character.
2. Auto-rig in Meshy. Check hands and fingers rig cleanly.
3. Pull the closest library clip for each move (the "Meshy base" column in every doc). It's a starting point and timing reference.
4. Export FBX with the skeleton.
5. In Blender, attach the weapon (section 3), then edit or keyframe each clip to match its description. "Keyframe" in the Meshy base column means nothing in the library is close.
6. Export each clip under its exact clip name, one take per clip, 30 fps.
7. If the game renders 2D sprites, render each clip from the fixed game camera into sprite sheets (Sprite Foundry pipeline), keeping clip names and event frames.

**Build order:** finish one weapon end to end before starting the next. Suggested order: greatsword (already specced), then sword and shield (proves blocking and the off-hand), then bow (proves projectiles), then the rest.

## 2. Phase timing (every attack)

| Phase | Roughly | What to show |
|---|---|---|
| Anticipation | 20–25% | Weight loads, hips wind, weapon drawn back. Long enough for the player to read. |
| Acceleration | 10–15% | Hips, then shoulders, then arms; the weapon arrives last and fastest. |
| Contact | A few frames | The weapon slows hard on impact and stops on the body. |
| Follow-through | 15–25% | Momentum carries on. Heavier weapons drag more; light ones snap back. |
| Recovery | 20–30% | Back to guard. The enemy's punish window. |

These are starting points to tune in-game. Light weapons (daggers, rapier-like thrusts) shrink anticipation and recovery; heavy ones (greatsword, Dane axe, great hammer) stretch them.

**What makes it read right:** the body moves the weapon, and the arms steer it. Feet plant before big strikes. After blocking from reference, tighten the frames into and out of contact so hits snap. Check for strained elbows and slipping grips at contact.

**Root motion:** on for anything with steps, lunges or rolls. In-place for idles and loops.

## 3. Weapon assets and sockets

Every weapon is its own mesh, parented to the right-hand bone at `grip_main`. The off hand follows an IK target, so changing grip is a target swap, not a re-parent. Each weapon doc lists which of these sockets it needs.

| Socket | Use |
|---|---|
| `grip_main` | Main hand grip; the weapon's pivot and origin. |
| `grip_off` | Off-hand grip (two-handed weapons). |
| `grip_alt` | A second off-hand position (half-sword, choked-up staff, spear slide). |
| `tip` | Point or striking face; used for hit traces and trails. |
| `edge_start` / `edge_end` | Ends of the cutting edge, for wide hit traces on big swings. |
| `sheath_back`, `sheath_hip_l`, `sheath_hip_r` | Where the weapon rests when sheathed. |
| `shield_arm` | Left forearm bone, for shields and bucklers. |
| `quiver` | Arrow origin on the back or hip. |
| `nock` / `string` | Bow: arrow nock point and the bowstring's pull point. |
| `projectile_spawn` | Where a thrown or fired projectile starts. |

## 4. Animation events

Put these as markers in each clip. Names must match exactly; the combat code reads them.

| Event | Meaning |
|---|---|
| `hit_open` / `hit_close` | Damage window. Trace from `tip` (or the edge sockets). |
| `cancel_open` | From here the next input can chain or cancel into another move. |
| `armor_open` / `armor_close` | Hits don't interrupt the move (heavy weapons). |
| `parry_open` / `parry_close` | A well-timed incoming hit is parried. |
| `block_open` / `block_close` | Blocking (shields, guards). |
| `grip_switch` | Swap the off-hand IK target. |
| `grab` / `throw` | Grapple start / release of the grappled target. |
| `knockback` | Push the target back. |
| `release` | A projectile leaves (arrow, thrown weapon, chakram). |
| `catch` | A returning weapon is caught. |
| `draw_full` | Bow at full draw (start of aim hold). |
| `sheathe` / `unsheathe` | Weapon moves between hand and sheath socket. |
| `footstep_l` / `footstep_r` | Footstep sound and dust. |
| `trail_on` / `trail_off` | Weapon trail VFX. |
| `cast` | Magic is released (staffs, gauntlets). |

## 5. Shared clips

Every weapon needs this set, prefixed with its weapon code (for example `ls_draw`, `bow_hit_heavy`):

| Clip | Description | Meshy base |
|---|---|---|
| `<w>_draw` / `<w>_sheathe` | Draw from and return to the weapon's sheath socket. | Keyframe |
| `<w>_idle_relaxed` | Out-of-combat idle holding the weapon. | Library idle, edited arms |
| `<w>_walk`, `<w>_run` | Locomotion with the weapon's carry pose. | Library walk/run, edited arms |
| `<w>_dodge` | Roll or sidestep with the weapon tucked in. | Dodge and Counter |
| `<w>_hit_light`, `<w>_hit_heavy`, `<w>_stagger` | Hit reactions. | Library hit reactions |
| `<w>_death` | The weapon detaches and falls separately. | Library death |

**Clip naming:** `<weapon>_<style>_<move>`, for example `ls_lich_zornhau`. The greatsword doc came first and uses `mt_`, `zw_` and `sp_`; rename those to `gs_mt_`, `gs_zw_` and `gs_sp_` when you build them, so every clip follows one scheme.

## Sources

- [Meshy: Animate guide](https://docs.meshy.ai/de/webapp/guides/animate) · [Meshy animation library, Attacking with Weapon](https://www.meshy.ai/animation-library/fighting/attackingwith-weapon/attack)
- [Animating sword fights (Animation Mentor)](https://www.animationmentor.com/blog/tutorial-animate-sword-fights-battle-sequences/)
- Per-tradition sources are in each weapon doc.
