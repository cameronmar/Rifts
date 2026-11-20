# Rifts: Road Map

**From 2026-11-04 the work follows [docs/BUILD_ORDER.md](docs/BUILD_ORDER.md) and [docs/DEV_BRIEF.md](docs/DEV_BRIEF.md)** (the Free Ground story, quest-driven). This file is the record of the rebuild so far.

The game is being rebuilt in layers, each one solid before the next goes on top:
**flat world → character & movement → battle → terrain → content.**

The RPG systems and menus (stats, XP, skills, inventory, shop, guilds, quests, fortress) stay wired in and untouched throughout - this rebuild is about the world and how it feels to move and fight in it.

The previous open world (forest/tundra/swamp terrain meshes) is preserved at git tag `pre-reset`.

## Today (2026-10-30) - worked top to bottom
1. [x] **Phone-test and merge** branch character-creation-2 (30 attribute / 10 skill points, female body in all four sets): sword in her fist, gear in a fight, 60 fps, save round trip - done: female Templar in the creator and in a fight at 60 fps (draw 3.1 ms); +/- buttons restyled so the signs show
2. [x] **Hair presets** - done as whole-head presets (face and hairstyle together): 3 extra heads per body (male: Clean-cut, Veteran, Shaven; female: Pixie, Bob, Crown braids) from Meshy concepts of the same person-shape (144 credits), cut at the neck and skinned to the body's skeleton (tools/warden/head_fit.py); the body's own head hides under cover bit 6. Hair colour tints each head's hair, beard and brows
3. [x] **Face presets + eye colour** - each head (and both bodies' own heads) has a skin/hair/iris mask (tools/warden/head_mask.py: cheeks vs crown colour, irises found beside the nose); Look tab has Face and hair / Hair colour / Eyes rows. Phone-tested at 60 fps (draw 4.7 ms)
4. [x] **Combat feel** (work queue 4): weapon mastery (levels in the weapon's tree out of all it holds, Character::weaponMastery) makes swings up to 40% faster and strips up to 80% of their sideways lurch; blade swipe trails (SpellFx::swipe) brighten and warm with mastery. Root motion now follows the clip's playback rate. Phone-tested, 60 fps
5. [x] **Renown** (work queue 2): renown = rank, reputation and standing with the other orders (Character::getRenown; Unknown..Legendary on the character sheet). The camp's people greet you by it, warmer if they respect you, wary if they fear you; a kind or hard word shapes respect and fear (Camp.h)
6. [x] **Recognition NPCs** (work queue 10): the camp in the west clearing (-25, 10) - a sanctuary enemies can't enter, gold marker on the map - with a quartermaster (trade), smith (forge works there), healer and an emissary from each other order. Emissaries hand out errands from their order's contract pool; finishing one earns recognition (Stranger, Ally, Friend, Honoured), gold and reputation, all saved. Camp people are posed once and drawn static with low-detail gear (tools/warden/make_lod.py) - 60 fps in the camp
7. [x] Results reported to the user in the session (they were present)
7b. [x] **Swarm fighting** (user, 2026-11-03: enemies shouldn't wait their turn, and they don't surround): every enemy in a wave runs the same brain (Renderer::updateEnemyBrain), rushing straight to its nearest striking point so the crowd bunches into the slash arc; swings start at least kSwingGap apart, recovery is spread 0.5-2.7 s. Parry, dodge and hit-interrupt apply to any enemy. Phone-tested at 60 fps. Parry and dodge against a crowd still need a hands-on try
7c. [x] **Enemy cards** (user, 2026-11-03): assets/enemies.json holds each race's baseline, class multipliers and growth per level (EnemyCards.h); Monster takes all its stats from there (health no longer scales off the player; level = wave). Defence now counts: physical damage x 100/(100+defence). The HUD's top banner shows the locked target and what each side deals; tap it (or Pause > Enemy Cards) for every card at any class and level. Numbers are placeholders for balance
7e. [x] **Greatsword moves** (user, 2026-11-03: every combo began kneeling, and it shouldn't share the sword's motion or damage): Meshy's library has no true two-handed set (its axe and hammer clips part the hands up to a metre), so tools/warden/gs_clips.py authors GS_Cleave, GS_Sweep, GS_Spin and GS_Heavy: source clips' legs and trunk, the blade path keyed in the chest's frame, both arms solved to the grip every frame. Each move starts where the last ended. Mid-swing an ATK press always carries the combo; parries happen outside a swing. Weapons' damage now counts (Character::getStrikePower, two-handed x1.6, higher move multipliers). Phone-tested at 60 fps: first hit 160 with a steel greatsword against 61 with the iron starting sword. Numbers are placeholders for balance
7f. [x] **Strength and Dexterity** (user, 2026-11-03; the Attack attribute is now called Strength): attack +4 per Strength, +2 per Dexterity; swing speed +0.4%/+0.8% and arc +0.8%/+0.4% per point, each capped at +60% (Character::swingSpeedBonus, arcBonus). Arc scales the blade's reach and its trail. Phone-tested: 15 points in each took a sword's first hit from 51 to 146, speed x1.05 to x1.23, arc x1.04 to x1.22. Numbers are placeholders for balance
7d. [ ] **Test phase boosts**: Character::kTestXpMult = 10 (overall and skill XP), kTestPointMult = 3 (skill and attribute points per level). Set both to 1 for release
8. [~] **Smoother graphics** (user, 2026-10-30): first pass done - soft wrapped sun with sky/ground light in every shader, normals turned with the model (light no longer rotates with a character), 4x anisotropic filtering; 4x MSAA and mipmaps were already on. 60 fps unchanged. Character pass 2026-11-03: one neck surface (head hems, tucked throats, painted neck patch), body skin follows the worn face, head colours rebuilt from the Meshy originals, seam cracks fixed (close-up mips, tangents, normal maps, recolour masks), darks lifted at play distance so gear reads; tools/warden/README.md step 29. Phone-tested at 60 fps (draw ~3.8 ms). Soft foot shadows under everyone (Renderer::drawFootShadows); shirt shoulder marks gone. Leftovers: faint seam lines on non-Natural skin swatches, a few cheek specks on Bun and Bob, faint lines where female necks meet the chest. In-game directional lighting and real shadows still to do
9. [x] **Character graphics + underclothes** (user, evening 2026-10-30): linen shirt, trousers and shoes as an "under" gear set (Meshy, 66 credits) worn in every empty slot and everywhere in the creator - tools/warden/under_fit.py, skin_bands.py; every character texture re-padded so UV seams stop showing as thin lines (pad_textures.py); a soft rim light in the skinned shader. 60 fps. Left: the shirt's belt-cord tail stretches in the run; faces still read a little rough at full-body distance (the texture is clean up close)

## Work queue (set 2026-10-28 with the user - worked top to bottom)
1. [x] **Rank benefits** - item quality in shops climbs with rank; growing discount at your own order's quartermaster; NPC shops outside your order give a cumulative discount that grows with multi-order ranks (the payoff of the secret quest). Done: ShopSystem.h - the quartermaster (HQ Rank station) sells your order's style at a metal/mana-stone grade set by rank (Iron -> Adamantium) with 5%/rank off and a locked preview of the next grade; the Market discounts 3% per rank step held in other orders (cap 40%); the forge works Orichalcum/Titanium/Adamantium from Lieutenant/Major/General
2. [x] **Renown** - rank raises renown; NPC respect and fear rise with it and show in their interactions (needs NPCs - built with recognition)
3. [x] **Spell tiers** - bolt / spikes / wave / ultimate each look distinct, with more aura the higher the tier, so players want to earn them. Done (SpellFx): bullet small, bolt, spikes = three spiralling bolts, spears = a lance, wave = a five-wide front, nova = a pulsing orb with orbiting motes, ultimate = twin turning rune circles and glints; impacts add ground shockwaves (spears+), a second ring and glints (nova+), a pillar of light and a burned rune circle (ultimate); casting spears+ draws a rune circle at your feet, nova+ raises light round you
4. [x] **Combat feel** - swings tighten with weapon mastery (e.g. one-handed): faster, more deliberate, balanced - no drunken stagger at higher levels (looser early is fine); weapon swipe trails
5. [x] **Sentinel light armour set** and a **Templar heavy set** (Meshy - asset spending approved by the user). Done: Sentinel = silver quilted rune coat, rune vambraces, royal-blue mantle; Templar = white-and-gold plate with a sunburst, purple cloak. Fitted like the Vanguard (tools/warden README step 10); body coverage for sets 3 and 4 rides in COLOR_1 blue/alpha (cover bits 16-31). Light armour wears the Sentinel look and heavy the Templar look unless named Vanguard/Warden; 16 icons. Known: a thin dark band at the Sentinel's wrists, slight cloak fraying at the shoulders. 75 credits
6. [x] **Terrain** - one continuous heightmap world: forest / tundra / swamp blending, mountain edges, fight clearings. Done: Terrain.h/.cpp - procedural heights (rolling forest hills, raised rough tundra, flat swamp with pools), noisy biome borders, a ring of mountains past the +-40 play area, five flattened clearings; a baked 1024 colour map + tiled detail texture in its own shader on static GPU buffers; groundHeight() samples the same function; the camera stays above the hills; built in ~0.6 s at load
7. [x] **New enemies** - Frost Troll (tundra), Bog Lizardman (swamp). Done: Meshy concept -> model -> rig -> 9 clips each; the troll (2.9 m, ice club, heavy-weapon clips, chest-pound taunt) leads tundra waves, takes 2.2x health, is weak to fire; Bog Lizardmen (bone blades) make up whole swamp warbands, resist water. Waves pick by the biome you're standing in
8. [x] **Biome props** - trees, rocks, reeds. Done: Props.h/.cpp - oak and bush (forest), snowy pine (tundra), dead tree and reeds (swamp), boulders; scattered from a fixed seed by biome, kept out of clearings and off mountainsides; one GPU mesh per kind drawn per nearby instance; trunks and boulders are solid; trees between the camera and the player are cut away. Known: Meshy's oak/bush leaves are shardy up close
9. [x] **Movesets** - two-handed, unarmed, ranged. Done: 11 Meshy clips on the Warden's own rig (two-handed: charged chop, hammer swing, spin, charged slash; unarmed: jab, hook, uppercut, roundhouse kick; bow: quick shot, full draw, draw-from-back) - the equipped weapon type picks the moveset; bows loose arrows at the release frame (range 26); Meshy greatsword (right hand) and longbow (left hand); both sold at the Market and given once to existing saves. Impact/release times measured from the clips; numbers are placeholders for the combat pass
10. [x] **Recognition + renown NPCs** - other orders' NPCs and optional quests, reacting to your renown

## Character creation (set 2026-10-29 with the user)
Presets and colours (no morph sliders), a typed name, an origin, starting attribute points and a starting weapon, shown on a live 3D preview.
- [x] **Creator screen** (CharacterCreator.kt): PLAY opens it; the engine draws the character behind the menus (Renderer::beginCreator - close front camera, character right of centre, drag to turn). Tabs: Order / Origin / Look / Kit / Stats / Skills; name with a random-name button; Begin / Back. Creator requests are queued statically, so it works while the engine is still loading
- [x] **Order** previews its starting armour: Wardens the Warden set, Sentinels the light set, Templars the heavy set (new characters now start in their own order's armour)
- [x] **Origin** (neutral names until the story export): Soldier, Hedge Mage, Smith's Apprentice, Hunter, Wanderer, Acolyte - a few levels in one skill line plus two attribute points (Character::applyCreation)
- [x] **Kit**: sword, greatsword, longbow or unarmed (+2 attribute points); the other sample weapons are no longer handed out to new characters
- [x] **Stats**: 30 creation points over the six attributes (hold +/- for 5), origin bonus shown; unspent points stay in the pool
- [x] **Skills** (2026-10-30): 10 skill points over the first skill of every tree (weapons, the four elements' three branches, crafts and arts), origin levels shown; spent through investPoint so caps hold, unspent points stay for the skill web
- [x] **Look**: skin and hair colour repaint the body texture by region (tools/warden/region_mask.py bakes models/warden_regions.png; the skinned shader recolours, keeping the texture's shading), height and build sliders scale body and gear; armour is set aside on the Look tab
- [x] Saved: name, origin and look ride in the save (`|origin`, `|look`, `|name`); older saves load with the default look. A new character starts at full health for its final stats
- [x] **Female base body** (2026-10-30, 38 Meshy credits): concept from a render of the male base body, Meshy model + rig (same 24 joints); the male's 28 clips retargeted onto her rig (tools/warden/retarget_clips.py) and all four gear sets refitted to her (refit_gear.py: swing per bone, pushed out of the skin, cover masks, images dropped - the pieces borrow the male pieces' textures, +5.7 MB). Body choice on the Look tab; drawn at 1.70 m. Phone-tested
- [x] **Face and hair presets** and eye colour (2026-10-30, see Today)
- [x] **Order identity** (user, 2026-10-30): order cards say what the order stands for, ending on a motto that hints at its gifts. Creation bonuses (Attack stands for strength): Templars +10 Attack/Constitution/Dexterity and 5 skill points locked to the elements' wards; Wardens +3 to all six and 5 more free skill points; Sentinels +10 Attack/Intelligence/Dexterity and 5 skill points locked to attack skills (weapons and each element's attack). Locked points must be spent before Begin; changing order clears skill picks

Needs the user: real rank titles, real order quest lines, balance numbers, story export (hidden multi-order mission, reader gems), stronger lighting, a hands-on playtest.

## Work order (set 2026-10-25)
1. **Warden Reforged** - the Warden completely fixed (below)
2. **Orc** - rebuilt the same clean way - [x] foot soldier done: A-pose boar-headed orc (Meshy), 2.4 m rig, 9 clips (axe idle, monster walk, run, axe chop / hammer swing / spin attack, hit, death, chest-pound taunt), cleaver held through its grip socket. The taller muscular variant is kept as the Captain concept
3. **Warden vs orc battle interaction** (Phase 2) until it is smooth
4. More enemies, then more characters
   - [x] Orc Captain (your lore's next rank): the taller, muscular orc, 2.7 m rig, same 9 clips, its own war axe; leads every Captain-class wave (every 5th) at a larger size and reach
   - [x] Lizardman (your lore: glossy black scales, black eyes, tail, tribal wrappings): human-sized, 9 clips (slashes, monster walk, scream as its notice taunt), serrated bone blade; leads a Lizard-Men warband every 4th wave
   - [x] Enemy kinds: model, weapon, draw size and reach/body size chosen by race and rank (orc foot soldier, orc captain, lizardman), used by drawing, AI reach and collisions
   - [x] The Fallen (your lore: 12 ft corrupted angels, black feathered wings, jagged broken armour, long hair, sharp teeth): wings folded behind and rebound to the torso, broken greatsword, 9 sword clips; leads every Commander/General wave (10th/20th) with an orc warband, and is the race of stage 4
   - [x] Sythael, the Fallen general (13 ft), from your own Meshy prompt: refined handsome face, circlet, ornate majestic plate with silver filigree and feather pauldrons, still jagged and purple-cracked; his own winged greatsword; leads every General wave (20th)
   - [x] Direction set (2026-10-28): the book's characters are not playable - the game runs in parallel in the novel's world; the player builds their own character (or a hybrid); pure RPG
   - [x] Character creation: choose your order (Wardens, Sentinels or Templars) - skills and skill points decide what you become (classless; class emerges from spending). The order is now saved (older saves load as Wardens). Full creator: see Character creation below
   - [x] Orders promote for different things - Sentinels: magic + combat mastery; Wardens: magic mastery, physical skills, combat mastery; Templars: defence, protection, physical skills, physical conditioning, defensive spells. Each rank needs a % in every valued mastery + order contracts + enemies defeated; then a rank trial in Quell the Horde (score target) earns it. Rank & Honours shows the checklist (OrderSystem.h)
   - [ ] OPEN THREAD (user): real order quest lines - order contracts (Patrol, Spellwork, Bulwark...) are placeholders
   - [ ] Tune the rank numbers (mastery %, contracts, kills, trial scores) with balance
   - [x] Armour types: anyone wears anything, each type shifts stats - light (Sentinels' favourite): mana + magic damage; medium (Wardens'): a little of everything; heavy (Templars'): most defence + damage reduction, but each piece needs 4 Constitution or stamina suffers (ArmorSystem.h; numbers are placeholders for balance). Warden set = medium, Vanguard = heavy; the character screen shows your armour and its requirement
   - [x] A light armour set for Sentinels (Meshy, like the Vanguard set) - and a Templar heavy set, see the work queue
   - [ ] Rank benefits per order: more of the order's shops, discounts and crafting options as you rank up
   - [ ] Recognition by other orders: visit their NPCs and do their optional quests
   - [ ] Hidden mission (needs a special easter egg from the book): unlocks true multi-order characters and the other orders' quests - waiting on the story export to pick the easter egg
   - [ ] OPEN THREAD (user): real rank titles per order - generic military ranks (Corporal ... General) are placeholders until then
   - [ ] Hidden gems for readers of the book: findable lore secrets that grant boosts
   - [x] Weapon files stripped to their base-colour texture (21 MB -> 1.2 MB; tools/warden/strip_textures.py)
5. In parallel: **skill trees and Fortress HQ** - restyle and redesign (the menus are now in scope). The skill tree becomes an **interactive skill web**: icon nodes linked in a web, pan with a drag and pinch to zoom in/out, steel-and-gold styling (art direction: 3D Assets/Menus/Meshy_AI_skilltree-menu-concept.png). Every spell has an icon; selecting a spell in the web equips it into the HUD spell slots, which show the equipped spells' icons instead of the fixed FIR/WAT/WIN/EAR buttons
   - [x] Skill web (SkillWebView): all 135 skills on one web around a central emblem - four elements (3 branches each), weapon and utility chains - pan, pinch/double-tap zoom, tap for a card with Invest and Equip-to-slot 1-4
   - [x] Spells come from the element trees: unlocked offensive nodes are castable (tier 0 bullet up to the ultimate), each element's first defensive node is its ward; spell power follows node level. HUD slots show the equipped spell (icon, or initials until icons exist)
   - [x] Menus pause the world (the battle used to carry on behind them)
   - [x] Fortress HQ redesigned as Sanctum Prime's Warden command table (the space-fortress concept art is the screen): six holographic stations - Quell the Horde, Guild, Mines, Missions, Rank, Squad - glow when tapped and open a steel-and-gold panel with details and the station's action
   - [x] Skill icons: 140 icons from five Meshy 4x4 sheets (45 credits, tools/ui/gen_skill_icons.py) - 15 per element + element emblems, weapon/utility chain motifs with bronze-to-radiant rank rings, the RIFTS centre emblem; shown on the web, its hubs and the HUD spell slots

6. **Placeholder content** so the systems can be built against real data: a starter set of equippable gear (the Warden gear pieces plus a few variants with stats), items/materials, and skills with icons for the skill web
   - [x] Item icons (one Meshy sheet, 16 icons): the Warden set, Warden's Blade, Iron Cleaver, ring, amulet, ingots, mana stone, gold, potion, loot sack - in the inventory grid and the equipment list
   - [x] Placeholder items in the pack: Iron Cleaver (second one-handed weapon - equipping it puts the cleaver model in the Warden's hand), Signet of the Silver Tree (ring), Sentinel's Eye Amulet; granted once to old saves
   - [x] Alternate visual gear sets: the Vanguard set (brushed steel plate, steel gauntlets/greaves/sabatons, crimson hooded cloak) - generated on the Warden's own A-pose, fitted with gear_fit.py, in the pack (6 items with icons); the body under each set is hidden by that set's own coverage. Cleaner cuts: gear_fit.py now uses the texture colour where the cloak lies flush on armour (steel backs no longer swing with the cloak), and fix_gear_weights.py hangs skirt panels between the thighs from the hips; a little fraying remains at the cloak's shoulder edge

Each step is merged to master once it is tested on the phone at 60 fps. Monthly Meshy credits (reset ~20 Nov, unused ones expire) may be spent on this work.

---

## Warden Reforged
A clean, modular Warden built for animation, replacing the patched scan. **Gear is equippable, so it is never part of the character model**: the player is a rigged base body (plain fitted base suit), and every gear piece (coat/cape, chest armour, hood, bracers/shield generator, boots, weapons) is its own file, weighted to the base body's skeleton and drawn only when equipped.
- [x] **GPU skinning** - bone matrices to the vertex shader, mesh uploaded once (GpuSkinning.cpp). Enemies/squad use it now: draw 11.4 -> 5.2ms, skinning 9.7 -> 4.4ms per frame on the phone (the rest is the current Warden's CPU cloth path, which goes with the new model)
- [x] **Equipment rendering** - base body + worn gear pieces (cloak+hood, cuirass, both bracers - shield generator on the left - leggings, boots), posed by one skeleton on the GPU; body under worn gear isn't drawn; a piece shows while an item is in its slot (new CLOAK slot; old saves get the Warden set once)
- [x] **Gear fitting** - tools/warden/gear_fit.py: geared Warden generated in the same A-pose, registered on the face, cut into pieces, weights copied from the body
- [x] **Gear seams** - gear no longer tears in swings: stray A-pose weights dropped (arm weights on the cuirass flanks, thigh weights on the bracers), the elbow-to-waist bridge cut, armpit seam smoothed, loose specks removed (tools/warden/fix_gear_weights.py, audited with gear_stretch.py). Worst tear: cuirass 0.80 -> 0.14 m (same as the body), bracers 1.0 -> 0.09 m
- [x] **Normal maps** in the shader - Meshy's normal maps on the body and every gear piece, tangents built at load; identical textures shared (gear pieces load the colour/normal maps once, not six times)
- [x] **Clean source** - Nathaniel (Warden order) regenerated in A-pose: base body 12.6k tris, geared 25k; rigged; all 14 clip picks re-applied (cast mirrored)
- [x] **Sword grip** - the sword hand is curled into a real grip; weapons attach through a hand socket (any weapon, any rig); new Warden longsword (Meshy)
- [ ] **Smart vertex placement** - fixed budget (~12-15k tris), dense at joints (edge loops), face, hands, cape hem and silhouette, sparse on flat panels; guided by the stretch heat map from his real animations; hidden surfaces removed. (So far: Meshy Smart Topology at a fixed budget, body under worn gear not drawn, stretch audited per clip with gear_stretch.py - a custom remesh only if lower counts are needed)
- [x] **New cape** - a clean sheet built for ClothSim: each set's cloak is its own gear piece with cape weights, swung by its own cloth sim, hanging only behind him (the old fused cape is gone)
- [x] **60 fps guard** - every change measured with the PERF log on the phone before it is kept (loop rule; Warden in full gear + 4 enemies: draw ~2.5-3.5 ms, locked 60 fps)
- **Done when:** idle and every animation look clean on the phone - no holes, shards, stretching or clipping

---

## Phase 0: Reset to a green plane
- [x] Commit and tag the old world (`pre-reset`)
- [x] Remove the forest/tundra/swamp terrain meshes, the forest height grid, region logic, and the wilderness floor slab
- [x] Remove placeholder props, the forest landmark, and trapdoor sub-map spawning
- [x] One flat green plane at y=0 (80×80), `groundHeight()` always returns 0
- [x] Verified on device: boots onto a plain green field, player standing on it, edge clamp holds

## Phase 1: Character & movement
- [x] Frame rate: was ~20 fps because native code built at -O0 (CPU skinning alone took 38ms/frame). Now -O2 → locked 60 fps, ~8ms of work per frame. A `PERF:` logcat line reports frame/draw/skinning/swap times every 120 frames. (GPU skinning is the next step if character count grows.)
- [x] Acceleration/deceleration instead of instant start/stop (movement now runs per frame from the stick vector - it used to move only when a touch event arrived, so speed depended on touch sample rate and holding the stick still stopped you)
- [x] Character turns smoothly (720°/s) to face the direction of travel
- [x] Walk vs run by joystick distance, animation playback rate matched to ground speed using the clips' measured stride speeds (Casual Walk 0.75 m/s, Run 3 4.5 m/s)
- [x] New Warden from Meshy: rebuilt at 30k tris from the original 2M-tri scan, re-rigged, 9 clips picked from Meshy's library (Idle 1, Casual Walk, Run 3, Roll Dodge 1, Stand Dodge, Double Combo Attack, Hit Reaction 1, Sword Parry Backward, Dying Backwards) - 32 credits
- [x] Roll and attack driven by the clip's own root motion (the animation's travel moves the player, so feet and path stay in sync); dodge is an in-place evasive lean
- [x] 0.18s crossfade between every clip change (the engine used to snap instantly between poses)
- [x] Fixed Warden mesh glitches from the auto-rig: the sword is now rigid to the right hand (it was weighted to the legs/hips and bent like a whip), and triangles fusing the hands/hilt to the cape were cut (they stretched into spikes/panels when the arms moved)
- [x] Sword re-seated in a real grip (~52° to the forearm instead of a straight extension of the arm), so wrist rotation shows in every swing
- [x] Cloak cloth simulation (ClothSim), strand-based: 7 rope strands x 6 points fanned around the back, pinned at the shoulders, with gravity, air drag (streams back and up when running), follow-the-leader length constraints and body capsules (lies along the back/legs at rest); the mesh bends along the strands like bones (rotation + position), ~40 points total. Cloak weights now cover shoulders to hem
- [x] Smoothed camera follow at one constant distance, same fixed 45° angle; near enemies it leans toward them instead of zooming
- [ ] **Done when:** running around the empty field feels good on the phone - needs the user's hands-on playtest

- [x] Sword is a separate resource (`sword.glb`, RightHand joint-local) attached to the hand each frame; starting loadout = one-handed "Warden's Blade" + magic cast from the off (left) hand
- [x] One-handed sword moveset (table-driven, kOneHandedMoves): tap ATK chains Right-hand Sword Slash -> Attack -> Thrust Slash (taps buffer; 0.5s grace after a hit), hold for Jump Attack (2.5x, lunges ~1m); each move's damage lands at its measured impact frame
- [x] Off-hand cast: Meshy's casts are all right-handed, so Mage Spell Cast is mirrored to the left hand in Blender (tools/warden/merge_clips.py); spells fire from the left hand at the release frame, and a tap during a cast chains another
- [x] Spell combos: casting during a cast chains cast 1 (quick flick) -> cast 2 (lunging two-handed push, x1.2) -> cast 3 finisher (gathers low, rises, releases, x1.6); Meshy clips mirrored to the left hand, sped up to keep the pace (15 credits)
- [x] Level-up effect: bright flash at the chest, a column of warm light, and a two-ring blast wave across the ground (procedural meshes, unlit shader mode) - replaces the scaled-cube pillar. The blast wave is a weak AOE: each enemy within ~4.6 units takes 0.5x attack as the leading ring reaches it (waiting squad orcs flinch but can't be killed by it)
- [x] Movesets for two-handed / unarmed / ranged once those weapons exist - see the work queue

## Phase 2: Battle
- [x] Enemy AI states: idle → notice (chest-pound taunt) → chase (walk, run when far) → attack (three axe swings; damage on the impact frame, only in reach and in front) → recover; a hit interrupts the swing; death clip
- [x] Player melee strikes in front: two strikes per attack at the combo's impact moments (0.67s, 1.17s), each hitting only enemies inside a strike zone in front of the player (it used to fire a homing projectile that hit from anywhere); recovery after the second swing can be cancelled by moving
- [x] **Bodies hold space**: every body is a circle on the ground; the player is pushed out of orcs (also during rolls/lunges), orcs push each other apart
- [x] **Sword never passes through its wielder**: tools/warden/sword_audit.py samples every clip and measures blade depth in body capsules sized from the mesh - the new grip is clear in 13 of 15 clips; Roll Dodge (3.6 cm into the shin) and Attack get a -15 deg wrist correction (socket clipAdjust, eased in/out), all 15 clear
- [x] Targeting: the engaged orc carries a pulsing gold lock-on ring, and attacks turn to face it
- [x] Damage lands on the swing's impact frame, not on the tap (player and orcs)
- [x] Hit flash, damage numbers, knockback: floating numbers (gold dealt, red taken, "Dodged") drawn by an Android overlay from engine-projected positions; hits shove the orc back (heavy more), orc hits shove the player
- [x] Squad of 3-4 orcs that surround the player without stacking: the squad takes slots on a ring around the player and walks to them; the next one steps in when the engaged orc falls
- [x] Dodge/roll invulnerability: an orc swing landing in the first 60-70% of a dodge/roll misses
- [x] Parry window re-hook: attack in the last 0.35 s of an enemy's wind-up (its lock-on ring flashes) parries - the Warden's parry clip, no damage, the enemy staggers 1.6 s, "Parried" popup; mashing attack never parries
- [x] Spells as projectiles: each cast fires its spell from the left hand at the release frame, aimed at the engaged enemy
- [x] Spell effects: fire flies as a fireball trailing flame and smoke, water as a bolt shedding droplets, wind as a spinning crescent blade, earth as a tumbling stone in a dust trail; each lands with its own burst (sparks, splash, gust ring, rock chunks), the casting hand glows as the spell gathers, wards flare round the caster; bigger tiers draw bigger (SpellFx - procedural particles, one small shader)
- [x] Distinct looks per spell tier (bolt / spikes / wave / ultimate) beyond size - see the work queue
- [ ] XP/level-up pacing and enemy damage balance - waiting on your call (see the results log)
- [x] Play the death clip on player death: he falls, input and enemy attacks stop, respawn when the clip ends
- [x] Attack faces the target instead of the last movement direction (within 4.5 units)
- **Done when:** fighting a squad of orcs on the flat field is fun and readable

## Phase 3: Terrain
- [x] One continuous procedural heightmap terrain across the whole world
- [x] Forest (centre), tundra, and swamp biomes blending into each other
- [x] Mountain ridges as the world's edges instead of an invisible wall
- [x] Flattened clearings where fights happen
- [x] `groundHeight()` sampled from the same function that builds the mesh (exact grounding)

## Phase 4: Content (Meshy)
- [x] One enemy creature per biome (Frost Troll - tundra, Bog Lizardman - swamp), rigged + animated like the orc
- [x] Props per biome: trees, rocks, reeds
- Meshy API key is set as the `MESHY_API_KEY` environment variable. Confirm credit cost before generating anything.

---

## UI reskin (steel & gold)
- [x] UI art kit generated in Meshy from the menu concepts (tools/ui/gen_ui_kit.py, ~108 credits) and cut into 9-patches (tools/ui/make_ninepatch.py): panel frame, title plaque, gold/steel buttons, tabs, slots, sockets, HUD plate, minimap frame, joystick ring, attack button
- [x] Theme: AppCompat (MaterialComponents was painting every button purple), Cinzel font, antique gold palette, press-down button animation, menus open with a staggered tilt-and-rise
- [x] HUD, inventory, forge, character, skill tree, pause, title restyled
- [x] Item / material / skill icons (Meshy batch) - 140 skill icons + 16 item icons (see the skill web and inventory)
- [x] Skill-tree hex nodes and Fortress HQ screen still use the old shapes - replaced by the skill web and the Sanctum Prime command table

## Known UI issues (not yet scheduled)
- Zone name doesn't change by region (moot until Phase 3)

---

## Free Ground: territory mode and live systems (docs/TERRITORY_BRIEF.md)
- [x] Step 1 (2026-11-20): `Authority.h` (Authority + LocalAuthority, audit log, craft cap, market rule, `nowSeconds()` with debug fast-forward), `GameConfig.h` + `assets/config/game_config.json`. Gold, xp, gear and shards go through it (Character's addGold/spendGold/addOverallExperience/addItemToInventory/addShards); towns, missions and the daily board read its clock. Debug panel (lion menu DEBUG, or `--es live hour|day|gold|shards|dump`). Unit tests: `tools/tests/run.sh` (30 checks, on the phone). Phone: AUTH lines grow as you play, PERF 60 fps.
- [x] Step 2 (2026-11-20): account/character split. `Account.h` (shards, titles, cosmetics, forge level, Band seat stub, slot 3 flag, the authority's log and clock) saved as "account" beside the three slots; old saves load as a new account. Both of the player's slots load unchanged (savecheck).
- [x] Step 3 (2026-11-20): `TerritorySystem.h` (states, timers, threshold check, strength counters, local strengths, pledges, hires, garrisons, fortify), `TerritoryData.h` (22 territories, regions, roads, placeholder unseating quests as ordinary quests), `TerritoryMapScreen.kt` (lion menu TERRITORIES). Takeover and defence fights use the dungeon arena until step 5. Phone: Holding Marches UNSCOUTED -> HELD and survived a counterattack (real fights), save round trip identical, PERF 60 fps. Unit tests 58/58.
- [x] Step 4 (2026-11-20): `VillainDirector.h` (the Broker: true/false leads, bandits, sacrifice, fork, charge; every 48 h with catch-up capped at 3; weighted to weakest or most profitable), `TitleSystem.h` (Against All Odds, fast-intel title; account-wide), scouting reports with skull, Tobin label rule, false trader reports before the reveal, lead cards on the map, HUD news every 10 s. Debug: fire any move, MOVE NOW, TOBIN/HEART toggles, QUICK HOLD. Phone: true lead and sacrifice struck and won in real fights (both titles, foothold), fork reinforced, bandits cleared, charge flipped an ungarrisoned territory, false lead card identical, catch-up over 4 fast-forwarded days. Unit tests 87/87. PERF 60 fps.
- [~] Step 5 (2026-11-20, working, NOT yet at 60 fps): territory battles in the dungeon arena with a roster of up to 8 (the player + hired soldiers and mages from the free troops, or the garrison when defending; up to a third mages). Allies (Simulation::Ally): follow the player, take the nearest enemy, longsword cuts / mage casts, take hits, fall and stay down; enemies go for the nearest of player or ally. Horde = waves x hordePerFighter x roster (captains and bosses stay one), split into pulls of at most 6 live; pay x roster; fallen allies are men lost. Allies wear the player bodies (low-detail warden_lod.glb / warden_f_lod.glb, posed by the full rig), Vanguard gear (full dress on the 3 nearest), heads; mages in plain clothes. Phone: 8-fighter defence of the Holding Marches won by the allies alone, +1520 gold. PERF: 24-39 fps in battle (target 60). Found: the arena alone is ~52 fps; ~1.5 ms per skinned figure whatever its vertex count or pixels (allies ~10 ms, 10 enemies ~10 ms) - looks like per-draw overhead (GpuSkinner::draw re-applies all lighting uniforms per draw). Fixed on the way: held weapons were rebuilt and re-uploaded every frame for every figure (Renderer::drawHeld now draws the cached mesh with a transform; also used by squad enemies). Next: profile the per-draw cost (AGI / Snapdragon Profiler), batch the lighting uniforms or merge each ally into one skinned mesh; debug gfx bits 8/16/32 hide ally weapons / gear / allies for timing.
- [x] Step 6 (2026-11-20): `FateSystem.h` (kill / trial / collar + Templar guard, Warden release, Sentinel expose; feared, just, likeHim, collarCount, trust, collar wall, timed trials; Templar softens kill's pledge penalty, Sentinel halves the trial, Warden softens the release's comeback, collar never softened). Asked after every takeover and a dungeon boss's first clear (dialog from the HUD poll). Kills: pledges slower, held territories refuse bribed bandits. Collars: +5 soldiers each, and a drain once player_heart is set. Phone: collar (+5 soldiers, wall), trial (500 g, 24 h), heart drain (20 -> 19). Sentinel's half-price trial checked in unit tests (test character is a Warden). Unit tests pass.
- [x] Step 7 (2026-11-20): `ResearchSystem.h` (three trees: Forge, Casting, the network; gold + real time; 1 slot, 2 at Research Hall level 3, a third as the account's permanent unlock (debug toggle); wages paid a day at a time, unpaid researchers pause and keep their progress). RESEARCH_HALL appended to the town (its own plot west of the ring; the ring keeps its ten places; HIDE_TENT stand-in). Network effects live: reports 15% sooner, trade posts 20% cheaper, shore-up +24 h. `ResearchScreen.kt` (lion menu RESEARCH). Phone: Fast Riders and Front Companies done, Safe Houses paused at 50% with the wage out, resumed on paying and finished. Unit tests pass.
- [~] Step 8 (2026-11-20, part): the daily craft cap (50) enforced at the forge, the weapon rank-up and the older forge/upgrade paths ("The forge is cold until tomorrow"); Creation Shards (account) since step 2. Still to do: several characters per account sharing titles and forge level, and alts carrying 5 slots (gear scaled to level, gold capped at 5000). Debug: `--es live craft49`.
- [x] Step 9 (2026-11-20): `Services.h`: Band (three NPC mates), Market (rejects), Store (debug grants through the Authority: `--es live buy100`), Integrity (clean, logs what it would flag), Leaderboard (local). Unit tests pass.
