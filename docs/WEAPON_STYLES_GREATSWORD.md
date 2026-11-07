# Weapon Styles: Greatsword (animation and rigging brief)

> **Linked canon.** Tracked in the [Canon Register](https://claude.ai/artifact/AY2yoxtAwCtyiyuPbMgQkb). **Depends on:** Systems Design (combat, orders, order variants), Magic System Canon V2 (order names). **Feeds:** the Rifts combat code and animation assets. **After any change, run:** *Canon check: I changed [what] in WEAPON_STYLES_GREATSWORD.md. Check every linked doc in the Canon Register for conflicts with the book and the game, list them, and propose the downstream changes.* (or /canon-sync)
> Coder: if a move can't be built as written, note it here and flag it, so the design docs get updated rather than drifting.

**Updated:** 7 Nov 2026. **For:** whoever rigs and animates characters for *Rifts*.

The greatsword has three fighting styles, each from a real historical school. They should look and feel different on screen. This doc gives the clip list for each style, the pipeline for building it with Meshy, and the events the combat code needs.

| Style | Source | Feel | Suggested order (not final) |
|---|---|---|---|
| **Montante** | Iberian two-hander, Figueiredo (1651) | Flowing, circular, never stops; holds space against groups | Warden |
| **Zweihänder** | German Landsknecht greatsword | Brutal, committed, breaks formations; four grip modes | Templar |
| **Spadone** | Italian, Marozzo (Bolognese school) | Measured, guard-to-guard, counters and thrusts | Sentinel ("Watcher's" skills) |

The order mapping is a suggestion, and order variants are still an open item in Systems Design. Don't hard-code it.

---

## 1. Pipeline

### What Meshy does

- **Auto-rig:** humanoid or quadruped models; T-pose or A-pose gives the best results. Unusual body shapes may not rig cleanly. Models made outside Meshy can be uploaded.
- **Animation library:** 500+ presets. The Fighting category has about 35 "Attacking with Weapon" clips (including Attack, Triple Combo Attack, Charged Slash, Charged Axe Chop and Axe Spin Attack) and about 18 Blocking clips. Other useful nearby clips: Reaping Swing, Axe Stance, Counterstrike, Dodge and Counter.
- **Export:** FBX (skeleton and animation) or GLB, for Unity, Unreal or Blender.
- **What it won't do:** author custom moves. Anything outside the library is done by exporting the rigged FBX and keyframing it in Blender (or retargeting Mixamo clips). Meshy's docs don't say how held props are handled, so don't rely on Meshy for weapon attachment.

### The workflow

1. **Generate or upload the character** in T-pose or A-pose, hands open and empty. Don't bake the sword into the character mesh.
2. **Auto-rig in Meshy.** Check the hands and fingers rig cleanly: two-handed grips depend on them.
3. **Pull base clips from the library** (the "Meshy base" column below). Treat them as a starting point and timing reference, not the finished move.
4. **Export FBX** with the skeleton.
5. **In Blender:** attach the sword (section 2), then edit or keyframe each clip to match the move descriptions here. Most montante and zweihänder moves will need hand-keying; nothing in the library does a looping figure-eight or a half-sword grip change.
6. **Export each clip** with the clip names below, one take per clip, 30 fps.
7. **If the game renders 2D sprites** rather than 3D models, render each clip from the fixed game camera into sprite sheets (Sprite Foundry pipeline), keeping the same clip names and event frames.

---

## 2. The sword asset

Model the greatsword as its own mesh, separate from the character.

| Item | Spec |
|---|---|
| Length | About shoulder height of the character, blade plus hilt (historical range 59–69 in / 150–175 cm). Long handle, roughly two to three hand-widths. |
| Ricasso | Unsharpened section above the guard, with small parrying hooks above it. Needed for the zweihänder half-sword grip. |
| Pivot / origin | At the main grip point (just below the crossguard), with the blade pointing along +Y. |
| Sockets / empties | `grip_main` (lead hand, below the guard), `grip_off` (rear hand, near the pommel), `grip_ricasso` (front hand when half-swording), `tip` (blade point, for trails and hit traces), `back_sheath` (where it rests on the back when sheathed). |
| Attachment | Parent to the right-hand bone at `grip_main`. The left hand follows `grip_off` (or `grip_ricasso`) with IK, so a grip change is a target swap, not a re-parent. |

---

## 3. Rules for every clip

**The five phases.** Every attack moves through them. The weighting is a starting point; tune it in-game.

| Phase | Roughly | What to show |
|---|---|---|
| Anticipation | 20–25% | Weight loads back, hips wind, blade drawn back. Long enough for the player to read the move. |
| Acceleration | 10–15% | Hips lead, then shoulders, then arms. The blade arrives last and fastest. |
| Contact | A few frames | The blade slows hard on impact and stops on the body; it doesn't pass through like air. |
| Drag / follow-through | 20–25% | Momentum carries the blade on; the body is pulled with it. Heavier = more drag. |
| Recovery | 25–30% | Back to guard. This is the punish window for enemies. |

**Things that make it read as heavy:**
- The body moves the sword; the arms mostly steer it.
- The long handle is a lever: the lead hand is the pivot, the rear hand pushes and pulls the pommel to steer the tip.
- Feet plant before big cuts. No sliding.
- After blocking out from reference, retime: tighten the frames into and out of contact so hits snap.
- At contact, check for strained elbows, broken wrists and fingers sliding off the grip.

**Root motion:** on for anything with steps (advances, retreats, pass steps). In-place for idles and loops.

### Animation events

Put these as markers in each clip so the combat code can read them. Names must match exactly.

| Event | Meaning |
|---|---|
| `hit_open` / `hit_close` | Damage window starts / ends. Use the `tip` socket for the hit trace. |
| `cancel_open` | From here, the next input can chain or cancel into another move. |
| `armor_open` / `armor_close` | Hits don't interrupt the move (zweihänder heavies only). |
| `grip_switch` | Swap the left-hand IK target (`grip_off` ↔ `grip_ricasso`). |
| `footstep_l` / `footstep_r` | Footstep sound and dust. |
| `trail_on` / `trail_off` | Blade trail VFX. |
| `knockback` | Push the target back (zweihänder). |

---

## 4. Shared clips (all styles)

| Clip | Description | Meshy base |
|---|---|---|
| `gs_draw` | Reach over the shoulder, draw from `back_sheath`, settle into the style's idle. | Keyframe |
| `gs_sheathe` | Reverse of draw. | Keyframe |
| `gs_walk`, `gs_run` | Sword resting on the shoulder or held angled across the body; the long blade affects the arm swing. | Library walk/run, edited arms |
| `gs_dodge` | Short roll or sidestep; the blade swings wide with the body. | Dodge and Counter (dodge part) |
| `gs_block` | Flat of the blade across the body, braced. | Blocking presets |
| `gs_hit_light`, `gs_hit_heavy`, `gs_stagger` | Hit reactions; heavy and stagger let the sword's weight drag the arms down. | Library hit reactions |
| `gs_death` | The sword drops separately (detach at the right frame). | Library death |

---

## 5. Montante: the circling storm

**Idea:** the blade never stops. Forehand and backhand cuts, rising and falling, chain into a continuous figure-eight while the fighter steps forward and back. Defence comes from motion, not from blocking. Built for fighting several enemies, holding doorways and streets, and guarding someone.

**Body:** upright and mobile. Hips and shoulders drive every arc. The grip is looser than the other styles, so the blade can turn over at the top of each loop.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `gs_mt_idle` | Blade held high and angled back over the right shoulder, weight light on the balls of the feet. Slow, ready sway. | — | Keyframe from a library idle |
| `gs_mt_talho` | Forehand cut: descending diagonal, right shoulder to left hip. Flows straight into a revés. | hit, cancel, trail | Attack / Charged Slash, edited |
| `gs_mt_reves` | Backhand cut: descending diagonal, left shoulder to right hip. Wrists turn over at the top. | hit, cancel, trail | Keyframe (mirror of talho) |
| `gs_mt_altibaxo` | Rising cut that turns over at the top and falls straight down on the same line. | hit ×2, cancel | Charged Upward Slash, edited |
| `gs_mt_cycle` | **Loop.** Continuous figure-eight of forehand and backhand cuts, in place. Area damage on each pass. Loops seamlessly. | hit per pass, footsteps | Keyframe |
| `gs_mt_cycle_advance` | The cycle while stepping forward. Root motion. | hit per pass, footsteps | Keyframe |
| `gs_mt_cycle_retreat` | The cycle while stepping back. Root motion. | hit per pass, footsteps | Keyframe |
| `gs_mt_spin_clear` | Finisher: one full 360° turn with the blade flat and wide, then recovery into idle. | hit, trail | Axe Spin Attack, edited |

**Code notes:** `gs_mt_cycle` is the core of the style. Let players hold the attack to keep it going, enter it from any cut at `cancel_open`, and leave it into `gs_mt_spin_clear` or idle. It's a natural fit for crowd clearing, chokepoints and escort quests.

---

## 6. Zweihänder: the formation breaker

**Idea:** the Landsknecht front-line sword, made to break into pike blocks, not to duel. It has four grip modes, and switching between them is the style's signature. It's hard to stop once moving, so the user keeps it swinging to stop enemies getting inside its reach.

**Body:** wide, low, rooted stance. Heavy follow-through and long recovery, balanced by armor windows and knockback.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `gs_zw_idle` | High guard: hilt by the right ear, blade angled up and back over the shoulder. Heavy, planted. | — | Keyframe |
| `gs_zw_overhead` | Big committed diagonal from the high guard down to the opposite knee. Long anticipation, huge drag, the body pulled after the blade. | hit, armor, knockback, trail | Charged Axe Chop / Charged Slash, edited |
| `gs_zw_sweep` | Wide horizontal wheel cut at waist height that clears a semicircle. Feet pivot with it. | hit, knockback, trail | Reaping Swing, edited |
| `gs_zw_grip_switch` | Front hand slides up past the guard onto the ricasso; the stance drops low and square, like a spearman. | `grip_switch` | Keyframe |
| `gs_zw_half_idle` | Half-sword stance: front hand on the ricasso, point forward at chest height. | — | Keyframe |
| `gs_zw_half_thrust` | Short, strong spear-like thrust from half-sword. Fast, precise, low drag. | hit, cancel | Keyframe |
| `gs_zw_pommel` | Close range: drive the pommel and hilt into the enemy's face or chest. | hit, knockback | Keyframe |
| `gs_zw_hook_pull` | Catch an enemy weapon or a polearm shaft with the crossguard and hooks, and rip it aside or out of their hands. | hit (disarm) | Keyframe |
| `gs_zw_grip_return` | Hand slides back to the long grip and the sword returns to the high guard. | `grip_switch` | Keyframe |

**Code notes:** treat long grip and half-sword as two move sets on one weapon, swapped by `gs_zw_grip_switch` and `gs_zw_grip_return`. The left-hand IK target changes at `grip_switch`, and the sword itself doesn't re-parent. `gs_zw_hook_pull` is a disarm or shield-strip.

---

## 7. Spadone: the duelist's greatsword

**Idea:** the most fencing-like of the three. It uses formal guards and drilled sequences (Marozzo's *assalti*), measured passing steps, and cuts and feints aimed at specific openings. The hands move along the long handle to change reach and power.

**Body:** upright, balanced, economical. Every move starts and ends in a clear, recognisable guard. More frames are spent reading the opponent; fewer are spent swinging.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `gs_sp_guard_head` | *Guardia di testa*: high guard over the head, taken on meeting an opponent. Default idle. | — | Keyframe |
| `gs_sp_guard_iron` | *Porta di ferro alta*: the sword extended forward from the shoulder. The character watches the front half of the blade at range. | — | Keyframe |
| `gs_sp_guard_change` | Clean transition between the two guards, with a small step. | footsteps | Keyframe |
| `gs_sp_pass_cut` | Passing step forward (rear foot passes the front) with a descending cut, ending in a guard. Root motion. | hit, footsteps, cancel | Attack, edited |
| `gs_sp_feint` | Start of a cut that stops and redirects to the other side. No damage on the first motion. | hit (second motion only) | Keyframe |
| `gs_sp_thrust` | Long, precise thrust from *porta di ferro alta*, with the hands sliding along the handle for reach. | hit, cancel | Keyframe |
| `gs_sp_parry_riposte` | Catch the incoming blow on the blade, then answer at once with a cut or thrust. | parry window, hit | Counterstrike, edited |

**Code notes:** this style suits a counter system. `gs_sp_parry_riposte` needs a parry window (add a `parry_open` / `parry_close` event pair) and should be rewarded for timing.

---

## 8. Hand-off checklist

- [ ] Character auto-rigs cleanly in Meshy; hands and fingers are usable for two-handed grips.
- [ ] Sword built to section 2 with all five sockets.
- [ ] Shared clips (section 4) done and in-game.
- [ ] Pick one style first and finish it end to end before the others. Suggested: the montante, because `gs_mt_cycle` proves out looping attacks, cancel windows and area hits.
- [ ] Every clip named exactly as above, 30 fps, with its events.
- [ ] Order mapping confirmed with Cameron before it's wired to the orders.

## Build notes (7 Nov 2026)

What was built, and where it differs from the brief:

- **All 35 clips are in the game,** with the clip names above and their events, on both bodies. A new character
  starts with the montante. You change style under PAUSE > FIGHTING STYLE, and the choice is saved with the
  character. The orders aren't wired to styles, as the brief asks.
- **No new Meshy clips.** The Meshy library clips the brief suggests (Reaping Swing, Counterstrike, Axe Stance and
  others) weren't bought: only 9 monthly credits were left. Every clip was authored in
  `tools/warden/gs_styles.py`. The blade's path is keyed, and both hands are solved onto the sword every frame. The
  legs and trunk come from clips the body already had: Attack, Thrust_Slash, Heavy_Hammer_Swing, Axe_Spin_Attack,
  Right_Hand_Sword_Slash, Casual_Walk and the idles. The Meshy clips can still replace those sources later.
- **The sword isn't remodelled.** It has no separate ricasso and no parrying hooks. `grip_ricasso` is a point on the
  blade, 8 cm above the guard. **Flag:** the half-sword grip would look better with a modelled ricasso and hooks.
- **The sockets are a JSON file, not empties in the GLB.** `models/game/greatsword_sockets.json` holds grip_main,
  grip_off, grip_ricasso, guard and tip. The back carry is a socket on the body, `BackSheath` on Spine02, in each
  body's sockets file.
- **The grip switch is baked into the clips.** The left hand's move from grip to ricasso is solved offline, not by
  the engine swapping IK targets. The `grip_switch` event changes the moveset.
- **The game can't play a clip backwards,** so the spadone has an extra clip, `gs_sp_guard_change_back` (porta di ferro
  back to guardia di testa).
- **Extra events:** `grab` and `release` (the draw and sheathe hand-over), `sword_drop` (the death), `disarm` (the
  hook) and `feint`. `parry_open`/`parry_close` are on gs_block and gs_sp_parry_riposte.
- **Armour now means something.** Before, nothing interrupted the player's attacks. Now, with the greatsword, a hit
  of 12% of max health or more cuts a move short, unless the move is in an armour window.
- **Footstep events are in the clips, but there's no dust or sound for them yet.**
- **Some wrists bend sharply.** The fastest montante loops behind the shoulders bend the wrists past 120° for a few
  frames. That's no worse than the old greatsword moves.
- **The 2D sprite path doesn't apply:** the game is 3D.

## Sources

- [Meshy: Animate guide](https://docs.meshy.ai/de/webapp/guides/animate) and [Meshy animation library, Fighting](https://www.meshy.ai/animation-library/fighting)
- [Rules of the Iberian two-handed sword (Figueiredo, 1651)](https://historical-weapons.com/rules-of-the-iberian-two-handed-sword-compiled-by-diego-gomez-de-figueiredo-in-1651/)
- [Zweihänder (Wikipedia)](https://en.wikipedia.org/wiki/Zweih%C3%A4nder), [Half-sword (Wikipedia)](https://en.wikipedia.org/wiki/Half-sword), [Zweihander techniques (Swordis)](https://swordis.com/blog/zweihander-techniques-and-fighting-styles/)
- [Marozzo: Art of the Two-Handed Sword](https://marozzo.com/courses/art-of-the-two-handed-sword/art-of-the-two-handed-sword-part-1-the-guards), [The Ten Parts of Marozzo's Spadone](https://www.vancouverswordplay.com/?p=5575)
- [Animating sword fights (Animation Mentor)](https://www.animationmentor.com/blog/tutorial-animate-sword-fights-battle-sequences/)
