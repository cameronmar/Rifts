# Gameplay Upgrade 1: report

*23 Nov 2026, run unattended on branch `gameplay-upgrade-1` (from `prologue-feel`). Not pushed, not merged.
Every step was built, unit-tested (`tools/tests/host.sh`, all pass) and checked on the phone. Your save was
backed up at the start of each phone session and compared at the end: unchanged every time.*

Commits, in order:

| Commit | Step |
|---|---|
| `62a2161` | 1. One button: attack becomes interact |
| `e888d73` | 2. The whole body swings the weapon |
| `61b3954` | 3. Sound effects |
| `a24c668`, `9453526` | 4. Fill the prologue (the second is the play box's z clamp, left out of the first) |
| `f15e5f8` | 5 and 6. Quality presets and the zone grade; interactive objects (they share Renderer code, so one commit) |
| `0f96ad5` | Medium quality tuned to stay inside the performance guard |

Screenshots are in `docs/away-results/shots/`, all named `gu1_s<step>_*.jpg`.

## 1. Done

### Step 1. One button (done)

- `Interact.h` picks the closest thing in reach (about 2.5 m) inside a 60° cone in front of you. Right up
  against something (within 75% of its reach), facing doesn't matter.
- A living enemy within 8 m, or the engaged one coming at you from within 16 m, keeps the button on **Attack**.
- Otherwise the button becomes **Talk / Open / Mine / Harvest / Use / Build / Search / Read**, with an icon. The
  icons are one Meshy sheet, in the bevelled gold-and-steel look: `tools/ui/action_icons.py`.
- A soft ring and a small glowing mote mark the target in the world.
- The button updates every 100 ms, and again on touch-down, so a tap acts on what's in front of you at that
  moment.
- The TALK, MINE and plot buttons are gone from `camp_dialogue.xml`.
- Unit tests for the picker are in `tools/tests/live_rules_test.cpp`.
- Checked on the phone:
  - talked to Sgt. Rewi;
  - mined a den vein;
  - opened the Hall's plot;
  - the button held Attack with orcs on top of me, and with a werewolf beside a steppe chest.
- Shots: `gu1_s1_talk_rewi`, `gu1_s1_talk_dialogue`, `gu1_s1_mine_vein`, `gu1_s1_build_plot`,
  `gu1_s1_build_hall`, `gu1_s1_enemy_attack`.

### Step 2. The whole body (done for the clips; see section 2 for what's left)

- **Longsword first.** Its seven attack clips that stood on an idle now have a body drive:
  - the hips lead the shoulders;
  - the weight coils, sinks and drives into the blow;
  - the lead foot steps in and back;
  - the rear foot pivots;
  - leg IK plants both feet.

  The clips are the zornhau, zwerchhau, krumphau, schielhau, the three-cut combo, Fiore's fendente and the
  half-sword thrust. The zwerchhau's hip lead is kept light, because a full lead bent the wrist (98° → 152°).
- **Every other weapon.** `gs_styles.py` now gives any attack clip that stands still and keys no body of its own
  a default drive by weapon weight:
  - light (daggers, fists, the chakram): a quick short step;
  - one-handed: a lunge;
  - heavy (axe, mace and hammer, spear, staff): a deep sink with the hips carrying the swing.

  That covers 42 clips across ten weapons. I audited each against its pre-change self. No clip gained a flag
  (bent wrist, short reach, blade through the body, foot out of reach). Clips whose Meshy source already has
  footwork were left alone. Bows have no blows, so they're untouched.
- **The cinematic layer now covers every melee weapon.** That's the wind-up hold, hit freeze, slash crescents,
  trails, slow motion and camera jolt; before, it covered only the greatsword, short sword and twin blades.
- **Weapon weight.** A dagger barely loads and snaps back. A greatsword, axe or hammer coils and holds longer and
  carries its follow-through further. Hit freeze is 45, 65 or 85 ms by weight.
- **Layered blending.** A light or one-handed weapon's first two combo cuts, started while moving, play on the
  chest and arms. The swing is blended down the spine (Spine 45%, Spine01 80%, above that 100%) while the legs
  keep walking at 55% speed. Finishers, heavies and every heavy weapon take the whole body.
- **Hit reactions.** A flinch is laid over any clip as an additive rotation (`PoseOverlay::add`):
  - the trunk snaps the way the blow pushes, whether from the front, back or a side;
  - a side blow also twists the shoulders away;
  - the flinch scales with the blow (8–24°);
  - heavy blows still play the weapon's stagger clip.
- **Look-at.** The head turns (up to about 57°) to the enemy you fight, or to the person the button is on.
- **Finishing blows.** The last enemy's fall now and then gets a close-up: on a heavy blow's kill, on the first
  fight's, and on every third after. The camera swings in to half the distance, in slow motion.
- **Already there:** the weapon rides the hand bone through its socket, and events drive damage and cancels.
- Shots:
  - `gu1_s2_ls_zornhau_before_after`, `gu1_s2_ls_combo_before_after`, `gu1_s2_ls_fendente_before_after`:
    offline renders of the real mesh with the hips, feet and blade arc;
  - `gu1_s2_auto_body_ax_mh_spr`: the axe, mace and spear, rendered with the greatsword as a stand-in prop;
  - `gu1_s2_ls_phone_combo`, `gu1_s2_ls_phone_moving`: frames from phone recordings.

### Step 3. Sound (done)

- 46 new sounds, all synthesised by `tools/sfx/make_sfx.py extras`, so they're the project's own work. They're
  listed in `docs/SOUND_CREDITS.md`.
- **Positional sound.** The engine now sends each sound with a gain and a stereo pan, from where it happened
  relative to the player and the camera.
- What plays:
  - footsteps by surface: stubble, grass, dirt, stone, wood, metal on the gantry and in silo seven;
  - swings and impacts by weapon class: blade, light, blunt, axe, bow;
  - a metal clang on a shield block;
  - race cries when an enemy swings and when it falls: wolf growl, yelp and howl, kobold chatter, lizard hiss,
    orc grunt, beast roar;
  - the wolves' howl when a pack comes on;
  - the Petersens' dogs barking from the farmstead until the wolves are dealt with, and again on their line;
  - the rift opening and closing;
  - a pick on rock;
  - an error buzz on notices;
  - menus opening and closing;
  - a soft blip on each dialogue line;
  - chest, door, gate, search and pickup sounds for Step 6's objects.
- **Loops that follow you:** the nearest fire's crackle, the header's engine (it stops on "The header stops."),
  silo seven's grain chute, and night insects over the ambience bed.
- **Two story lines got a cue name** (`header_stop`, `dogs`). The text is unchanged.
- **Checked on the phone, from the log:** footsteps, the dogs, all four loops, and in a wolf horde fight blade
  and axe swings and impacts, growls, howls, a yelp, parries and death cries.
- Shot: `gu1_s3_wolf_fight_sounds`.

### Step 4. Fill the prologue (done; a few small items left, see section 2)

- **The play box is shrunk** to x −46…56, z −28…54. All the cutscene cameras are inside it.
- **22 new Meshy pieces**, decimated for the phone (`tools/settlements/build_farm.sh`, about 260k → 75k
  triangles in all):
  - floodlights along the silo row and at the post;
  - the levy ute and the ammo locker;
  - two grain trucks queued with their lights on;
  - the weighbridge and its hut lamp;
  - the co-op notice board;
  - augers into silos three and six;
  - the rail and an empty platform past the depot;
  - the boundary fence and the paddock gate;
  - eight ewes;
  - the farmstead: house with porch light, barn, kennels, tank, windmill;
  - the cottage with one lit window;
  - the header's toolbox;
  - a macrocarpa shelterbelt along the north and south edges;
  - the centre-pivot irrigator across the east paddock.
- **Standing wheat as real geometry** (`Wheat.h`, reusable for Free Ground's farms). Clumps of crossed stalk
  cards with ears sway in rolling gusts. The field fills the Petersens' paddock, less the ewes' grazing, the
  farmstead and the swath the header has cut.
- **Light pools.** The two nearest lamps light the scene. Every lamp's pool is painted into the ground
  texture, because drawn pools cost 5 fps.
- Shots:
  - `gu1_s4_silo_row_before_after`: the opening shot, this morning and now;
  - `gu1_s4_levy_post_before_after`;
  - `gu1_s4_farmstead_wheat`;
  - `gu1_s4_fence_gate_ewes`;
  - `gu1_s4_standing_wheat`;
  - `gu1_s4_header_toolbox`.
- On the 30-second rule: walking the route, there's now something every few seconds:
  - the post: the ute, the locker and the fire;
  - the gate and the fence with the ewes;
  - the wheat, the header and the toolbox;
  - the farmstead;
  - the floodlit silo row with the trucks, weighbridge and notice board;
  - the depot: the door, the platform and the rail;
  - plus the sacks and crates.

### Step 5. Graphics lift (partly done, see section 2)

- **Settings > Graphics > Quality:** Low, Medium (the phone default), High, Ultra. It scales:
  - the farm's draw range;
  - the wheat's range (off on Low);
  - the soft four-tap shadow edge (High and Ultra).

  Debug: `--ei quality N`.
- **A colour grade per zone:** cold midnight blue for the prologue with the lamps kept warm, dusty gold for the
  steppe. It works on the light itself (the ambient toward the shadow tint, the moon or sun toward the highlight
  tint), so it costs nothing. The per-pixel version I tried first cost 5 fps. Shots: `gu1_s5_grade_prologue`,
  `gu1_s5_grade_steppe`.
- **Already in from earlier passes:**
  - 4x MSAA;
  - normal maps on the player and gear;
  - wrap light on skin;
  - a rim light;
  - specular by metalness;
  - the creator's portrait light;
  - distance fog;
  - fires lighting the characters.

  Floodlights now light the characters too.

### Step 6. Interactive objects (done)

- **One list per zone** (`Interactables.h`). Each object has a kind, place, reach, loot, respawn rule and text.
  Its state saves as story flags, so it survives a save and reload (checked with the debug dump's save round
  trip). Pieces follow the state: the gate swings open, and a looted chest stands open.
- **The prologue:**
  - the ammo locker (a few rounds of flavour, gold);
  - the header's toolbox (the reel bearing side bit; XP and gold);
  - five sack and crate piles to search, back each day;
  - the paddock gate, which opens and shuts;
  - the depot door and the co-op notice board, each adding an entry to Mary's ledger.
- **The steppe:** four chests, back each day, with gold, a mana stone and components.
- **Checked on the phone:** the locker, a sack pile, the toolbox, the gate (shut and open), the door, the notice
  board.
- The steppe chest gave Attack with a werewolf on me, which is correct. The last check, from 1.8 m away, missed
  because I wasn't facing it.
- Shots: `gu1_s6_ammo_locker`, `gu1_s6_paddock_gate`, `gu1_s6_notice_board`, `gu1_s6_steppe_chest`.

## 2. Partly done or blocked

- **The carbine (step 2).** There's no carbine weapon in the code, only a prop on your back. Giving it light,
  heavy and finisher moves means a new weapon: clips, a firing projectile, and the "six charged rounds" rule.
  The fire sounds (`carbine`, `carbine_charged`) are made and waiting.
- **Foot IK on slopes and stairs (step 2).** The feet are planted by the clips' own leg IK on flat ground only.
  Runtime foot IK needs the terrain height under each foot and a two-bone solve in the pose code. It's a contained
  next job: `playerAdditives` already has the joint frames.
- **Enemy hit flinches by direction (step 2).** Only the player has them. The enemies keep their hit clips.
- **Step 4 leftovers:**
  - moths and grain dust;
  - the field radio;
  - the depot's hand cart and ledger crates;
  - the conveyor and the gantry rail;
  - the three down ewes (the ewe model only stands).
- **Step 5 not done:**
  - Real bloom. There's no offscreen frame, so bloom means a new full-screen pass on a GPU that's already the
    limit. Lamps and spells get glow halos instead.
  - Blinks and mouth shapes (the heads have no eyelid or jaw controls).
  - Hair as layered cards.
  - A wet highlight on the eyes.
  - Ultra's supersampling, which is for the PC client: on the phone, Ultra is High.
  - 2K character textures. I left the textures alone, because Cameron's character pass on 22 Nov set them.
- **Mary's ledger has no screen yet.** The entries are saved (`lore:` flags), and the panel says
  "Added to Mary's ledger".

## 3. Decisions I made (overrule any of them)

1. **Attack range for the button:** 8 m, or 16 m if the engaged enemy has noticed you.
2. **Upper-body layering is only for light and one-handed weapons' first two combo cuts.** Heavy weapons always
   swing with the whole body.
3. **The default body drive** for every weapon's still-standing clips, by weight, rather than hand-tuning ~40
   clips. Any clip can opt out with `body=False`.
4. **All sounds are synthesised** rather than taken from CC0 libraries, so there are no licences to track. They
   can be swapped for recorded ones later.
5. **Prologue layout** (written into `PROLOGUE_LAYOUT.md`'s build notes):
   - The gate is on the fence line at (22, 11.4), not at about (8, 14).
   - The rail runs along the west edge past the depot; the shelterbelt runs along the north and south edges.
   - The ewes graze a strip by the fence where the wheat stops.
   - The floodlights stand on poles beside the silos, not on their tops.
6. **The fence, rail, platform, toolbox and ewes don't block movement**, so the wolf fight at the fence still
   works.
7. **Medium is the default quality.** The farm's far detail and the full wheat field are High.
8. **The colour grade works on the light**, not per pixel (performance).
9. **New lines are marked DRAFT** in `Interactables.h`:
   - the ammo locker's slots signed out to you;
   - the header's bearing;
   - the depot's warm kettle;
   - the co-op notice;
   - the sack and crate finds;
   - the chest finds.
10. **Meshy credits:** 555 spent today (47 tasks: 22 farm pieces and two chests, three concept retakes, one icon
    sheet), out of the monthly pool you pre-approved. 1,540 are left.

## 4. Frame rates (phone, fps)

**Before** is this morning's commit (`a79ae32`), rebuilt and measured back to back with **after** (today's last
build), in the same states and at the same phone temperature. Both used one script (a fresh character):

- the prologue at the levy post, the silo row and the fence;
- then zone 1 with its opening read through: the den's wake spot and the Horizon Camp.

| Place | Before | After, Medium (default) | Change |
|---|---|---|---|
| Prologue, levy post | 59.4 | 57.1 | -4% |
| Prologue, silo row | 60.1 | 59.6 | -1% |
| Prologue, by the fence and wheat | 60.1 | 55.6 | -7.5% |
| Den | 22.7 | 25.8 | no loss |
| Steppe camp | 27.1 | 29.8 | no loss |

Notes:

- **Every zone is inside the 10% guard on Medium.** Getting there took three changes:
  - the farm models were decimated;
  - the lamps' ground pools were painted into the terrain;
  - on Medium the wheat draws as a 14 m ring round you.
- **High draws the whole field and the farm's far detail.** It costs more: post about 50, silo row 50, fence 46,
  measured earlier in the day on a warm phone.
- **This morning's den and steppe readings (38 and 39) aren't comparable** with these. They were taken while a
  leftover prologue scene's wide establishing shot was on screen, not in play. In play, both builds sit in the
  20s on a warm phone: the steppe and den were already GPU-bound before today (BUILD_ORDER step 5's perf work).
- The phone ran warm all afternoon (SoC about 58 °C while charging). The absolute numbers are a few fps under a
  cool phone's. The before/after pairs were measured back to back, so their comparison holds.
- **Debug bits added for timing:** `--ei gfx` 64 (farm pieces off), 128 (wheat), 256 (lamp glows), 512 (lamp
  lights), 1024 (grade off).

## 5. Assets and licences

- **Meshy** (our subscription):
  - 22 settlement pieces: `farm_*`, `chest`, `chest_open`. Prompts are in `tools/settlements/pieces.json`; the
    originals are in `3D Assets/Settlements/`.
  - One sheet of action icons (`tools/ui/action_icons.py`).
- **Meshy's animation library** clips already on the rigs: the body drives build on them; no new clips.
- **Sounds:** all made in `tools/sfx/make_sfx.py` (`docs/SOUND_CREDITS.md`).
- **No third-party packs were used.** I didn't pull the MoCap Online pack or any CC0 sounds, so there are no
  licences to log.
- **Research** (ideas only, nothing copied):
  - Sony Santa Monica's GDC talks on God of War's animation (anticipation and weight within gameplay limits);
  - the V Rising write-up on upper-body masks over a separate leg layer;
  - the common practice of distinct hit reactions for the front, back and sides.

## 6. What to do next, in order

1. Play the prologue on the phone and pass the DRAFT lines (`Interactables.h`).
2. Decide on the carbine as a weapon: how many shots, how a charged round works, the moves. Then build it, since
   the sounds are ready.
3. Runtime foot IK on slopes and stairs, and enemy directional flinches.
4. A screen for Mary's ledger (the `lore:` entries).
5. The den and steppe are GPU-bound in the 20s on a warm phone. This was true before today too (section 4); it's
   BUILD_ORDER's step 5 perf work.
6. The leftover prologue props: moths and grain dust, the radio, the hand cart, the conveyor and gantry rail,
   the down ewes.
7. Bloom and supersampling with the PC client (BUILD_ORDER steps 14–15), where there's GPU to spare.
8. Merge `gameplay-upgrade-1` once you've played it.
