# Gameplay Upgrade 1

*Cameron, 23 Nov 2026. A full day's work, run unattended. Cameron is at work and won't be answering, so don't stop to ask: follow the rules below, decide, and record what you decided.*

## How to run today

- **Branch:** start a new branch `gameplay-upgrade-1` from the current branch (`prologue-feel`). Commit locally after each finished step with a clear message. **Don't push, and don't merge.**
- **Work through the steps in order.** If a step is blocked, write down why in the report (below), do what you can of it, and move on. Never sit waiting.
- **Build after every step** (`gradlew assembleDebug`) and run the tests in `tools/tests`. A step isn't done if the build is broken. If a change breaks something you can't fix in about an hour, revert that part and log it.
- **Check it with your own eyes:** for every step, save before/after screenshots to `docs/away-results/shots/` (the existing pattern) and look at them before calling it done.
- **Performance guard:** note the frame rate in the prologue, the den and the steppe before you start. No step may drop them more than 10%. If it does, put the new feature behind the graphics quality setting instead of cutting it.
- **Decision rules when unsure:**
  - Pick the option that's easier to undo.
  - Follow the existing docs: `CODER_PROMPT.md`, `BUILD_ORDER.md`, `WEAPON_BUILD_ORDER.md`, `weapon_styles/`, `PROLOGUE_LAYOUT.md`. If the code has to differ from a design doc, note it in that doc and in the report.
  - Story text and canon stay untouched. New lines you need get a `// DRAFT` mark.
- **Standing rules still apply:** work only in this repo, never copy `meshy.env` in, keep the Meshy API key out of commits.
- **End of day:** write `docs/away-results/GAMEPLAY_UPGRADE_1_REPORT.md` (format at the bottom).

## Step 1. One button: attack becomes interact

Full spec in `PROLOGUE_LAYOUT.md`, section 3. In short:

- The attack button is always **Attack** when a hostile is within ~8 m or you're in combat.
- Otherwise, the closest interactable within ~2.5 m in a ~60° cone in front of you turns the button into **Talk / Open / Mine / Harvest / Use / Build**, with an icon to match and a highlight on the target in the world.
- Remove the separate TALK, MINE and plot buttons from `CampDialogue.kt` and the HUD.
- Update the button's state every frame or ~100 ms (the 250 ms poll feels laggy).

**Done when:** you can walk up to Sgt. Rewi and talk, mine a vein in the den, and use a town plot, all with the one button, and an enemy nearby always gets attacked instead.

## Step 2. The whole body swings the weapon

The arms and the whole body must move in unison. Right now a swing can read as arms on a still body. A real swing starts in the feet and travels up: the feet plant, the hips turn, the spine and shoulders follow, then the arms, and the weapon comes last. Every weapon in `weapon_styles/` gets this treatment.

**Look online for inspiration, then build our own version.** Study gameplay footage and breakdowns of Skyrim, Final Fantasy XVI, Elden Ring, Monster Hunter and God of War, plus GDC animation talks on melee combat. Watch how the body leads each swing. **Don't copy animation data out of any game.** Use only licensed sources: Meshy's animation library (already on our rigs), the free MoCap Online sword pack, and other packs whose licence allows commercial use (log every pack and licence in the report).

What to build, checking what's already in `SkeletalModel` and `Renderer` first (crossfades, root motion and hit-stop exist):

1. **Full-body attack clips** for each weapon type: light combo, heavy and finisher. Each needs anticipation (wind-up), a strike, and follow-through with recovery. The hips and spine have to rotate into the swing, the weight shifts onto the front foot, and heavy attacks step in.
2. **Layered blending:** attacks play on the upper body, blended in down the spine (not a hard cut at the waist), while the legs keep moving. Big heavies and finishers take the whole body.
3. **Weapon weight:** daggers are fast with short wind-ups; greatswords, axes and hammers are slow, wide and carry momentum through the hips.
4. **The weapon rides the hand bone** through a socket, so the blade follows the arc exactly. Add a weapon trail on swings.
5. **Animation events drive combat:** damage, hit-stop, camera shake and cancel windows fire on markers in the clip (`hit_open`, `cancel_open` and so on, per `weapon_styles/00_README.md`), not on fixed timers. Events belong in `Simulation`, not `Renderer.cpp` (see `WEAPON_BUILD_ORDER.md`).
6. **Foot IK** so feet plant on slopes and stairs, and **look-at** so heads track targets.
7. **Hit reactions:** different flinches for hits from the front, back and sides, and a bigger stagger for heavy blows.
8. **Cinematic touches:** occasional slow-motion close-ups on finishing blows, and a small camera shake on heavy hits.

Work one weapon fully before the next: longsword first (the most common), then the carbine (the prologue's weapon), then greatsword, axes, maces and hammers, spear, daggers, bow, and the rest in `weapon_styles/` order.

**Done when:** side-by-side screenshots or short recordings of the longsword combo show the hips and shoulders turning with the swing, the feet planting, and the blade following the arc. Repeat for every weapon you finish.

## Step 3. Sound effects

There's already a basic set: `Sfx.kt` plays `res/raw/sfx_*.wav` made by `tools/sfx/make_sfx.py` (swings, hits, block, parry, dodge, spell, level-up, quest, coin, anvil, two ambient loops). Extend it so the game never feels silent:

- **Footsteps** by surface: stubble and grass, dirt, stone, wood, metal gantry.
- **Weapons:** a swing and impact sound per weapon class (blade, blunt, axe, bow release, carbine shot, carbine charged shot), plus metal-on-metal for blocks.
- **Interaction:** chest open, door and gate, pick on rock, harvest, a soft dialogue blip, pickup.
- **Creatures:** wolf growl, howl and yelp; kobold chatter; lizardman hiss; orc grunt; Regal Beast roar.
- **The prologue:** the header's engine that stops on cue, dogs barking at the Petersens', the grain chute, the rift opening and closing.
- **UI:** button tap, menu open and close, error.
- **Ambience** per zone, layered: wind, insects at night, distant fire crackle in camps.
- **Distance:** sounds get quieter and pan left or right with their position relative to the player.

Make them with `make_sfx.py` where synthesis sounds right, or use CC0 libraries (Kenney, CC0 sounds on OpenGameArt or Freesound). Record every file's source and licence in a `docs/SOUND_CREDITS.md`. Nothing without a clear licence.

**Done when:** a walk through the prologue, from the Levy Post to the wolf fight to silo seven, has sound for every action and the ambience never drops out.

## Step 4. Fill the prologue

Sections 1 and 2 of `PROLOGUE_LAYOUT.md`, in its order: floodlights on the silo line; shrink the play area to the box there (x −46…56, z −28…54, keeping every cutscene camera valid); then the boundary fence and gate, the ewes, the Petersens' farmstead, real standing wheat that sways, and the shelterbelt, rail embankment and centre-pivot irrigator at the edges.

**Done when:** screenshots from the Levy Post, the silo row and the boundary fence each show something worth looking at, and there's no stretch of walking longer than about 30 seconds without an event, a landmark or something to interact with.

## Step 5. Graphics lift

**Characters first:**
1. Normal maps baked from high-detail versions of the player and the main NPCs (`tools/warden/add_normal_map.py` exists; extend it).
2. 2K textures for the player, companions and bosses, 1K for crowds, with mipmaps.
3. Roughness and metal maps, so steel shines, leather is dull and skin is soft.
4. Soft wrap lighting on skin, a wet highlight on eyes, and hair as layered cards with soft edges.
5. Blinks and a few mouth shapes for dialogue in cutscene close-ups.

**Then the world:**
1. Tone mapping and a colour grade per zone (cold midnight blue for the prologue, dusty gold for the steppe).
2. Point lights from lamps, floodlights and fires that light the characters, and softer shadows.
3. Distance fog and haze.
4. Bloom on lamps, magic and the rift.
5. 4x MSAA.

Put the heavier features behind quality presets (Low, Medium, High, Ultra), with supersampling as a PC-only Ultra option.

**Crowd detail (29 Nov):** the scenery gives way to the fighters. The renderer counts the figures drawn within 25 m of the player. From 3 figures up to 8, an eased "crowd level" (0 to 1; in over about 1 s, out over about 3 s) changes the following:
- The prop range falls from 42 m to 26 m, and buildings from 75 m to 46 m.
- The wheat ring shrinks by 55%.
- The ground's fine grain pulls in from 18 m to 7 m from the eye.
- The fog comes about 30% closer, so the shorter ranges fade out instead of ending at a line.
- On High and Ultra, the soft four-tap shadow edge stays only in a ring round the player: 12 m, or 5 m in a crowd.

The characters, the render scale and the shadow casting are not touched. The ground is also drawn in tiles, and only the tiles in view are drawn (about 22 of 169). On 29 Nov in Horde on High, full crowd detail took a frame from 54 ms to 46 ms. Debug commands: `crowd 0..1` and `crowd -1` (counted), `softring <m>` and `softring 0` (by crowd), `terraincull off|on`. The PERF line shows `ground tiles` and `crowd N -> level`.

**Done when:** before/after screenshots of the player in the character creator and in the prologue at night show the difference clearly, and the frame rate is within the performance guard.

## Step 6. Interactive objects

Section 4 of `PROLOGUE_LAYOUT.md`: one `Interactable` system (chests and containers, mineable rocks, harvestable plants, doors, gates and levers, lore notes that add to Mary's ledger), with loot from `LootSystem.h`, saved state and respawn rules. Put in the prologue's set: the ammo locker, sacks and crates to search, the paddock gate, the depot door, the co-op notice board, and the header toolbox side bit. Add mineable rocks and chests on the steppe.

**Done when:** every object in the prologue's list works with the one button and stays opened after a save and reload.

## End-of-day report

Write `docs/away-results/GAMEPLAY_UPGRADE_1_REPORT.md`:

1. **Done:** each step, what changed, and its screenshots.
2. **Partly done or blocked:** what's left and exactly why.
3. **Decisions you made** without asking, so Cameron can overrule any of them.
4. **Frame rates** before and after, per zone.
5. **Assets and licences** you used.
6. **What to do next**, in order.
