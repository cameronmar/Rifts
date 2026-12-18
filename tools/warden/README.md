# Warden model pipeline (Blender 5.2, run headless)

Rebuilds `app/src/main/assets/models/game/warden.glb` from the Meshy-rigged export
(`3D Assets/Characters/Warden/meshy-2026-10/warden_anims.glb`, kept locally - git-ignored).

Models live in two tiers under `app/src/main/assets/models/`: `game/` (normal
play) and `hero/` (close-ups: the character creator, cutscenes), with the same
file names. A hero scene loads the hero file where there is one, else the game
one (`modelFile()` in Renderer.cpp). Everything below writes into `game/`.

```
tools/warden/build.sh "3D Assets/Characters/Warden/meshy-2026-10/warden_anims.glb" app/src/main/assets/models/game/warden.glb
```

Steps (each a headless Blender script):
1. `fix_sword.py` - sword rigid to RightHand
2. `arm_fix.py` - only sleeves/hands/fingers follow the arms; cape and shoulder mantle go to the spine
3. `grip_cloak.py` - sword grip angle; COLOR_0 red = cape cloth weight, green = sleeve weight
4. `clean_sword.py` - weld seams, cut sword-to-hand bridges, drop hand shards
5. `stretch.py` + `fix_stretch.py` (x2) - measure every edge's worst stretch across all clips; cut faces where separate parts were fused, smooth weights where one part stretches
6. `blend_seams.py` (x2) - smooth skin weights in a band around remaining stretched seams (shoulder mantle/sleeve, hood/head) without cutting
7. `split_limbs.py` - vertices influenced by both an arm and a leg/hip (the rest pose has the hands against the thighs) keep only the dominant side - this was the source of shards flying off the sword hand
7b. `hem.py` - remove tiny loose scraps around the hem
8. `skin_verts.py` + `extract_weapon.py` + `remove_verts.py` - sword becomes sword.glb; skin-textured faces (the fingers the scan fused to the grip) are kept out of it
9. `hands.py` - the sword hand (only a cuff and broken finger shards left after extraction) becomes a closed gauntlet fist wrapped around the grip; the other hand gets a closed core so gaps between fingers show glove
10. `undersuit.py` - bone-skinned tubes (torso, neck, head, arms, legs) conforming to ~78% of the distance to the clothing in every direction, coloured from the nearest clothing, so the scan's gaps never show background

Geometry these steps add is coloured black: white vertex colour would read as full cape/sleeve cloth weight and the cloth sim would swing it.

Animation clips are merged in beforehand with `merge_clips.py` (input: `warden_anims2.glb`).

`stretch.py` alone is the audit: run it on any warden.glb to see edges stretching >2x / >4x by body region.

## Reforged pipeline (current Warden, 2026-10-25)

The patched-scan pipeline above is kept for reference; the Warden is now built clean:

1. `tools/meshy/meshy.py image` - A-pose concept of the base body (plain base layer, empty hands), then the
   same person in the same pose and framing wearing the gear (both via image-to-image).
2. `meshy.py model` (Smart Topology, A-pose, PBR) for both; `meshy.py rig` the base body; `meshy.py anim`
   the clip picks (two batches, max 10 each).
3. `merge_clips.py` - merge clip batches into one file, mirror the cast to the off hand.
4. `build_reforged.sh` - `gear_fit.py` cuts the geared model into equippable pieces fitted to the body
   (head/face dropped, split by nearest bone, cloak = what hangs off the back), copies body weights onto
   each piece, records which body each piece covers (COLOR_0 blue bits); `grip_hand.py` closes the sword
   hand around a grip (length-preserving finger bend) and writes the weapon socket.
5. Weapons: `weapon_convention.py` - grip centre at the origin, blade +Y, edge +Z, metres; held through
   the socket, so any weapon fits any rig.

6. Enemies follow the same steps (concept, model, rig, anim, `grip_hand.py`, `weapon_convention.py`,
   `strip_textures.py`). Winged rigs (the Fallen): `wing_weights.py` moves everything behind the back
   plane onto the chest/hips so folded wings ride the torso instead of the arms and thighs
   (--limbs also catches wings spread out past the arms: anything beyond a body-part radius of every bone).
   `sword_audit.py` then checks every clip; per-clip wrist corrections go in the sockets file's
   `clipAdjust`, keyed by the engine's one-shot names (attack3, hit, death, taunt...).
7. Gear seams: `gear_stretch.py <body.glb> <piece.glb>` skins a gear piece with the body's clips and
   reports how far its edges tear (metres). `fix_gear_weights.py` (run by build_reforged.sh) drops the
   stray weights gear copies from the A-pose body (arm weights on the cuirass flanks, thigh weights on
   the bracers), cuts the elbow-to-waist bridge Meshy fused into the geared model, and smooths the
   armpit seam. Torso worst tear +0.80 m -> +0.14 m, bracers +1.0 m -> +0.09 m.
8. Normal maps: `add_normal_map.py` embeds Meshy's tex_normal.png as the material's normalTexture
   (build_reforged.sh does it when BODY_NORMAL / GEAR_NORMAL are set). The engine builds tangents at
   load and the skinned shader applies the map; identical embedded images share one GPU texture.
9. New clips on a finished character: `meshy.py anim` on the body's rig, `merge_clips.py` into the rig
   source (mirror:/drop:), then `add_clips.py <warden.glb> <merged.glb> <out.glb> Clip...` copies just
   those clips into the shipped file (joints matched by name; rest poses must match - it checks).
10. A second gear set: generate the geared concept from the same base-body concept (keep him exactly,
   change only the gear), `meshy.py model` (25k), `gear_fit.py ... <set name>`, `grip_hand.py` (the
   set body + --also its right forearm), `fix_gear_weights.py`, `add_normal_map.py`, then
   `add_cover_set.py` writes the set's body coverage into COLOR_0 alpha of the shipped body; its
   manifest gets "set": "<name>" and coverBit 8+k. Items pick a set by name (Renderer::gearSetOf).
11. Sets three and four (Sentinel, Templar): the same recipe; `add_cover_set.py <body> <set body> <out> 3|4`
   writes their coverage into COLOR_1 blue/alpha (added on first use), read by the engine as cover bits
   16-23 / 24-31, so their manifests take coverBit 16+k / 24+k.
12. The female body (2026-10-30): concept from a front render of the male base body (same pose and framing),
   `meshy.py model` + `meshy.py rig --height 1.7`. `retarget_clips.py <warden.glb> <rigged.glb> <anims.glb>`
   copies every clip (each joint keeps the source's rotation away from rest, in armature space; hip travel
   scaled by hip height), `grip_hand.py` closes her sword hand, then
   `refit_gear.py <warden.glb> <her grip body> <models> <out body> <out sockets> _f <set manifests...>` moves
   every gear piece onto her (offset from each joint swung onto her bone direction, scaled by height, pushed
   out of her skin), writes `<piece>_f.glb` without images plus `<set>_gear_f.json`, her cover masks and the
   glove-matched weapon socket. Finish the body with `strip_textures.py` + `add_normal_map.py`, and
   `region_mask.py` for her recolour map (put its means in Renderer::playerRecolor).
13. Head presets (2026-10-30): image-to-image the base body's front render with only the head changed, `meshy.py model`,
   then `head_fit.py <body.glb> <donor model.glb> <head.glb> [<body out>]` fits the donor onto the body (crotch-height
   scale + torso/leg ICP), keeps the head and neck above the neck joint, weights it neck -> Head, and (with a body out)
   sets cover bit 6 on the body's own head. `strip_textures.py <head> <head> 1536` shrinks its image, and
   `head_mask.py <head.glb> <mask.png>` writes its skin/hair/iris mask (for a whole body add its region_mask.py png as
   the 4th argument). List them, with the printed luma, in models/heads.json.
14. Underclothes (2026-10-30): image-to-image the base body's front render wearing a linen shirt, trousers and shoes,
   `meshy.py model`, shrink its images to color.jpg / normal.jpg beside it (usage line in the script), then
   `under_fit.py <body.glb> <donor.glb> <donor dir> <models dir> <"" or _f> <out body.glb> <armour boots piece.glb>`:
   fits the donor (crotch scale + ICP, then each arm and leg swung about its root onto the body's), drops head and
   hands (keeping linen at the collar and cuffs), cuts it into the armour slots' pieces, pushes it outside the skin,
   weights it from the body and sets cover bits 7/14/15/22/23 on the body. `skin_bands.py` paints the body's dark base
   layer as skin where it still shows (wrists, neck) and adds it to the skin recolour region. The engine wears set
   "under" in any slot with nothing equipped.
15. Texture seams: `pad_textures.py <glb...> [mask.png=model.glb ...]` refills every texel outside the UV islands from
   the nearest island (Meshy blends neighbouring islands into its gutters, which shows as thin lines along seams).
   Images shared by several files are padded once against all their UVs. Run it after any new model or refit.
   For the underclothes run `pad_textures.py` on the pieces, then `under_clean.py <models dir> <"" or _f>
   <under_clean.json from under_fit.py>`: it refills the donor's own skin (ankles, cuffs, neckline) and pale seam
   lines inside the cloth from the cloth around them. under_fit.py also drops the donor's junk ankle-to-head
   triangles, gives UV slivers too thin to hold a texel one solid texel, moves the hem and belt cord to the shirt,
   and weights each piece only from joints it can follow (the hanging hand's weld to the hem parts rather than stretch).
16. Weapon stances (2026-10-31): `blender -b -P stance.py -- <body.glb> <sockets.json> <models dir> <out stances.json>
   [preview.png]` solves how the arms hold each weapon type over idle/walk/run (two-bone IK to the grip through the
   hand sockets: a raised two-handed guard, a low one-handed ready with a straight wrist) and writes the arm joints'
   local rotations to models/<body>_stances.json. The engine lays them over the locomotion clips (PoseOverlay),
   easing out while attacks and rolls play.
17. Faces at a distance (2026-10-31): `face_clean.py <model.glb> <regions.png> <out.glb> [--head]` halves the mid-sized
   dark patches baked into skin (measured over the head in 3D, across UV seams), then `pad_textures.py`;
   `smooth_normals.py <model.glb> <out.glb> --head [passes]` averages the head's shading normals (14 passes on the
   shipped bodies and head presets) so a lumpy face doesn't light as blotches. The engine stops character textures at
   mip 2 (islands sit edge to edge in Meshy's atlases and blur together below that) and samples half a level finer.
18. Fingers (2026-10-31): `uncurl_hand.py --socket <sockets.json> <body.glb> <out.glb> [<glove.glb> <out.glb>...]`
   opens the sword hand grip_hand.py closed (exactly: the socket holds the arc; the female's grip socket was
   scratchpad/female/female_sockets.json), then `finger_rig.py <body.glb> <out.glb> <body>_fingers.json
   [<piece.glb> <out.glb>...]` adds two bones per finger and thumb (joints 24-43, both hands, every hand file) and
   weights each mesh to its own fingers - a glove's joints sit at the glove's knuckles, and the engine poses them from
   the body's hand (SkeletalModel::reposeFrom). Hand shapes (relaxed, loose, grip, fist, open, bow string) and their
   drift live in Renderer::updatePlayerHands.
19. Idle (2026-10-31): `idle_life.py <body.glb> <out.glb>` bakes Idle_Life - five loops of Idle_02 with weight shifts
   (hips over one leg then the other, planted feet by IK, the free heel lifting, a far turned-out foot brought round,
   wrists and head moving a little). `drop_strays.py <piece.glb...>` drops gear scraps lying below a piece's hem.
   stance.py also writes the creator's draw poses: reach_hip, reach_back (+ draw_lift, draw_over), reach_back_l.
20. Body-shaped underclothes (2026-10-31): `body_clothes.py <body.glb> <donor pieces dir> <"" or _f> <out dir>
   <out body.glb> [tex size] [--no-normal]` replaces under_fit.py's pieces: shirt and trousers are the body's own
   triangles cut along smooth lines (hem, cuffs, round neckline), pushed out and draped, skinned with the body's
   weights, and textured from the nearest point of the old fitted pieces (kept in
   `3D Assets/Characters/originals/under_donor/`). The donor boots are trimmed to the shoes. Then
   `skin_bands.py <out body> <out body>.paint.json <regions> <body> <regions>`. Use --no-normal: the carried-over
   normal map shaded blotchy in game. Run it on the body as committed before the clothes (its cover bits are reset).
21. Hero tier (models/hero/, the creator's close-ups): run body_clothes.py at 2048 into a work dir, skin_bands.py,
   then `hero_subdivide.py <in.glb> <models/hero/name.glb>` for the body and each piece (triangles split in four,
   rounded; original corners kept, so fits and cover bits carry over). The engine swaps hero files in while the
   creator is open (Renderer::useHeroModels).
22. Hero heads (2026-10-31): `hero_head.py <game head.glb> <originals/heads/<h>/tex_base_color.png> <regions.png>
   <models/hero/head.glb>` - the Meshy original at 2048, face_clean.py + pad_textures.py, then hero_subdivide.py.
   The new round neckline shows each head preset's neck rim (the donor's collar, dark or pale): list the head's
   triangles touching its bottom 4 cm and run `skin_bands.py <head> <list.json> <regions> <head> <regions> nonskin`
   on the game head (before hero_head.py) and again on the hero head.
23. `cloth_clean.py <piece.glb>` evens out a plain-cloth texture (scraps and smears off the local median) - run on
   the trousers (under_legs*) after body_clothes.py. idle_life.py now also brings the A-pose arms in to hang by the
   sides, eases the elbows and wrists, plants the feet closer together, raises the hips onto nearly straight
   legs (LEG_REACH) and lifts the bowed head; run it on every body (both tiers) after body_clothes.py.
24. Under armour the body shows between the plates: what the underclothes cover must stay the base layer
   (an undersleeve), not skin. body_clothes.py writes `<out body>.paint.npy` (texels past the garments' edges)
   and `<out body>.inside.npy` (well inside them); run `base_layer.py <out body> <inside.npy> <regions> <tmp body>
   <tmp regions>` (old skin paint inside the clothes back to the base layer), then skin_bands.py with the .npy.
   Sleeves run CUFF (1 cm) past the wrist joint, as the old shirt's did, so the gauntlets cover the painted wrist.
25. Cloaks (2026-10-31): `blender -b -P cloak_build.py -- <old cloak.glb> <out.glb> [tex]` (`--no-image` for the
   _f cloaks) rebuilds each as one clean sheet measured from the old (originals: git history before this step):
   smooth A-line sides, no holes, joints/weights/cloth weight from the old smoothed over the grid, texture
   copied by angle and height. Then cloth_clean.py, hero_subdivide.py into models/hero/, make_lod.py 0.1.
   A hero cloak needs its own ClothSim (bound to its mesh's vertices): Renderer::useHeroModels makes one.
26. Collars and covers (2026-10-31): `gear_neck.py <torso.glb>...` drops slivers and tooth tips round the
   neckline and eases the collar line; female torsos take the male's trims with
   `gear_neck.py --like <male torso before gear_neck> <female torso>` (the refit splits them into fragments).
   Cloaks now start at the base of the neck. Then `cover_fix.py <body> <body> <piece>=<bit> ...` (cloak and torso
   of every set, game and hero bodies) clears cover bits the cut-back pieces no longer cover. Redo make_lod.py
   for the changed pieces at their old ratios.
27. Hero shading (2026-11-01): the hero files carry baked ambient occlusion in their colour textures - the
   engine has no shadows, so without it eye sockets, nostrils, the underside of the chin and the collar lit as
   bright as the cheeks. `blender -b -P bake_ao.py -- <target.glb> <ao.png> [size] [samples] --occluder <worn
   with.glb>... [--drop-head]` bakes it in the rest pose (Cycles, 0.35 m reach; a body with its underclothes,
   a piece with the body, a head preset with the body minus its own head), then `apply_ao.py <in> <ao.png>
   <out> [0.65 1.6 --regions <mask> 0.8]` multiplies it in (hair full, skin 80%), then `pad_textures.py`.
   The hero heads also embed Meshy's full 2048 normal maps (`add_normal_map.py ... 2048`; the originals under
   `3D Assets/Characters/originals/heads/<h>/`), and the female hero body its 2048 one. In the creator the
   skinned shader switches to a portrait light (GpuSkinning.cpp, uHero: a key from the camera's upper left
   with a short wrap, warm scatter at the terminator, a cool fill, dimmer sky, a highlight faint on skin and
   wet on the eyes, the normal map near full strength on skin); in play the soft world light is unchanged.
28. Stance, boots and bust heads (2026-11-02). Idle_02 leans the trunk 7 deg back with the hips behind the
   ankles and one foot 24 cm behind the other - it read as leaning backwards: idle_life.py now levels the feet
   (STAGGER), moves the hips HIPS_AHEAD of the ankles and pitches the trunk and head to SPINE_LEAN / HEAD_LEAN
   (re-run on every body, both tiers). The donor shoes (blobs) are replaced by a Meshy ankle boot
   (`originals/shoe/`, `meshy.py image` + `meshy.py model --pose none`): `shoe_fit.py <body> <shoe.glb>
   <out under_boots.glb> [tex] --legs <trousers in> <out> --body-out <body>` places and scales it on each foot
   (mirrored for the right; the shaft over the trousers, stretched to SHAFT_TOP), weights it Foot/ToeBase/Leg,
   drops the trousers' rolled cuff so the hem ends inside the shaft, and sets cover bit 23 on the body below
   the shaft (the foot never pokes through). Hero at 2048; the game copy by `blender -b -P decimate_piece.py
   -- <in> <out> 0.3 1024` (keeps images, unlike make_lod.py) then `match_joints.py <body> <piece...>`: pieces
   are posed by the body's bone index, and Blender's export sorts sibling joints by name, which moves every
   joint after the fingers (the head went to joint 27 and flew off the neck). The head presets were cut from whole-body
   Meshy models, so a face had ~300 texels and no socket depth; each is now a Meshy bust (head and neck
   only, `originals/busts/<h>/`: an image-to-image portrait from the old head's render, then image-to-3d at
   20k polys) fitted by `head_fit_bust.py <body> <bust.glb> <out head.glb> [tex]` (scaled by head width,
   similarity ICP against the base head, a bust's shoulders and bottom shelf dropped; the head ends
   `--cut-above` the neck joint (0.04 m men, 0.01 women: the jaw line, where the busts' necks stop) and the
   body's own neck shows below - two neck surfaces in one place fought in every pose, so the optional
   `--skirt` tube (a neck-shaped tube down to a cut inside the collar, on a clean-skin texel disc that
   `skirt_paint.py` flattens after the bake) is off; `--body-out` once per body sets cover bit 6 above the
   Head joint and inside the bust's neck above the cut; `bust_head.sh
   <id> <bust.glb> <"" or _f> <work dir>` runs fit, head_mask.py, decimate_piece.py, make_lod.py, bake_ao.py
   and apply_ao.py). The body's own heads (Bearded, Bun) are presets with files too: heads.json index 0 keeps
   the body's luma and adds file/mask/headLuma (Renderer::loadHeads, bodyRecolor_). The pink band above the
   collar was the body's painted neck base: lighter than its skin above, the chest in the neckline darker,
   so under every head it read as a bib. `neck_skin.py <body> <regions> <out> --tone <body>` marks the band
   skin and flattens its tone to the skin median (fine detail kept); run on both tiers' bodies.
   `throat.py <body> <out>` (male bodies, both tiers, once): folds the under-chin the busts leave showing back
   into a throat that rises inside their jaws (the body's only neck surface there), and gives the neck's front
   one clean skin texel from the chest; `--skin-only` does just the skin (female bodies).
   (`neck_uncover.py` clears a garment's cover bit where it doesn't actually sit in front of the body - not
   used on the shirt: its collar bit was right and clearing it bared the shoulders.)
29. One neck, clean faces (2026-11-03). Run after bust_head.sh, in this order (hem 1.530 men, 1.440 women).
   Heads: `head_hem.py <hem> <head.glb>...` (hero, game, lod: level bottom edge, no flared shoulders);
   `head_colour.py <hero head> <bust model.glb>` back to Meshy's own colour (our pad/decimate passes put dark
   lines on every seam - never run pad_textures.py or seam_normals.py --colour on a head's colour);
   `head_clean.py specks <hero head>`; `head_colour.py <game head> <hero head>`; bake_ao.py with the SHIRT as
   the only occluder (the body's neck is inside the head and blackens it); apply_ao.py; `head_skin.py` into
   heads.json "skin"; `head_clean.py hem <hem> <r,g,b> <head>` on both tiers; `seam_normals.py <head>` on both;
   `mask_close.py <regions>` then `head_clean.py mask <hero head> <regions>`.
   Bodies, from a body that hasn't been tucked: `neck_tuck.py <body> <out> <hem> <shirt> <heads...>` (the
   throat inside the head's neck, never touching anything at the collar), then `neck_patch.py <body>
   <regions> <out> <shirt> <rect> <luma> <heads...>` - rects 1688,0,156,80 luma 0.64 (men),
   688,572,104,112 luma 0.72 (women) - giving the neck a painted atlas patch instead of throat.py's texel.
   The engine samples close-ups on the top mip levels (lower ones blend a skin island with the hair beside it,
   which showed as cracks) and normalises each triangle's tangent vote (a sliver used to swamp its neighbours).
   Bigger specks: `head_clean.py specks <hero head> 0 2.5e-4 <regions>` - always pass the regions at this size: without
   them it erases eyes. Shirt marks: `head_clean.py specks <hero shirt> 0.1 8e-4` (off the centre line, so the laces stay).
30. Greatsword moves (2026-11-03): `gs_clips.py <game body.glb> <sockets.json> <out.glb> [preview.png]` (both game bodies; the hero tier never attacks) writes GS_Cleave, GS_Sweep, GS_Spin and GS_Heavy from the keyed blade paths at its top, on the source clips' legs and trunk, both hands solved to the grip every frame. Safe to rerun. Change a key, look at the stick-figure preview, then keep the engine's impact times in kTwoHandedMoves in step.
31. Greatsword styles (2026-11-07, docs/WEAPON_STYLES_GREATSWORD.md): `gs_styles.py <body.glb> <sockets.json> <out.glb>
   [--preview dir] [--only clip,...] [--sockets-out sockets.json] [--sword-sockets out.json] [--detail]` writes the 35
   clips of the montante (mt_), zweihander (zw_), spadone (sp_) and the shared ones (gs_), each with its events in the
   animation's extras (hit_open/close, cancel_open, armor, knockback, grip_switch, grab/release, sword_drop, disarm,
   parry_open/close, footsteps). Like gs_clips.py it lays a keyed blade path over source clips' legs and trunk, and
   adds: several sources crossfaded, keyed trunk twist and lean, the left hand's place on the sword (grip or ricasso),
   per-hand IK weights (draw, carry, death), the blade's roll chosen for the least wrist bend (dynamic programming over
   the clip), elbows placed per frame, the forearm taking half the roll, each move starting and ending on its style's
   guard, and keys that face where the character faces (`follow` sets how much of the source chest's turn they take).
   Its audit flags bent wrists, short reach and the blade through the body. Run on both game bodies with
   --sockets-out (the BackSheath socket the sword rides on) and on both hero bodies with --only for the creator's
   clips (gs_draw, gs_sheathe and the five guards). It compacts the file, so reruns don't grow it.
   `gs_render.py <body.glb> <sockets.json> <greatsword.glb> <out dir> [clips] [--frames N]` renders the clips on the
   real mesh with the sword (front three-quarter and side), hit windows in red.
32. The whole body in the cut (2026-11-22, docs/CINEMATIC.md section E): a clip's `body=dict(step, stride, drop,
   shift, lean, hips, spine)` in gs_styles.py lays a body drive over a still source. The hips lead the keyed
   twist, the weight sinks and drives into each blow, the lead foot steps in and back out, the rear foot pivots,
   and leg IK (`solve_leg`) keeps the feet planted. The audit adds `LEG(mm@t)` for a foot out of reach. Rerun the
   driven clips on both game bodies with `--only`:
   gs_mt_talho, gs_mt_reves, gs_mt_altibaxo, gs_mt_cycle, gs_zw_half_thrust, gs_zw_pommel, gs_sp_thrust, gs_sp_feint.
33. Four-legged beasts (2026-11-22): `blender -b -P ../races/wolf_rig.py -- <meshy model.glb> <out.glb> [tris] [withers m]`
   rigs a Meshy quadruped (Meshy won't). It places a skeleton from the mesh (the leg columns, the head end, the
   hanging tail), weights each vertex by distance with masks (a leg's bones take only that leg; the tail only its
   own bones), keys the clips with paw IK, bakes them, and exports only the deforming bones. The clips are idle,
   walk, run, attack, attack2, hit, death, taunt, strafeL/R and back, under the engine's enemy names.
   `python ../races/clip_render.py <glb> <out dir> [clips] [--frames N] [--bones]` renders any skinned glb's clips.
   The wolf's mesh is "3D Assets/Races/Beasts/3d/wolf/model.glb".
34. Closed LODs (2026-11-25): every `_lod.glb` made by Blender's Decimate was cracked open along its UV seams
   (about one open edge per triangle; the camp's people, allies and workers looked shredded). `make_lod.py` now
   runs gltfpack (meshoptimizer: seams kept paired, UVs exact) - `python make_lod.py <ratio> <piece.glb>...`
   (Blender invocation still works), needs node/npx or `$GLTFPACK`. Bodies and cloth reach the ratio; Meshy
   pieces with many UV islands (heads, templar/sentinel gear) stop at 0.5-0.75 rather than tear. All the
   bodies', heads' and gear LODs were rebuilt; cloaks (already closed) and enemies were not - the enemies' LODs
   are still cracked, and closed ones would cost ~3x the triangles in a horde (measure fps first; gltfpack 1.x
   `-se 0.02` halves that). Audit a LOD: open edges per triangle (welded by position) should be near the full piece's.
   Cost on the phone (same camp cutscene, 60 fps setting): 42 fps with the old cracked LODs, 31 with these -
   mostly the heads (~3.2k tris, were 0.5k) and work boots (~3.8k, were 0.8k) over ~25 figures.
   (Those 31 fps were wrong: see 35 - the gltfpack LODs didn't load at all and the full pieces were drawn.)
35. gltfpack everywhere, and the weights fix (2026-11-25, later): gltfpack writes WEIGHTS_0 as normalized bytes,
   which SkeletalModel's readFloatAttribute rejected, so every gltfpack piece failed to load (the camp fell back
   to the full pieces). The reader now takes float or normalized u8/u16. With the LODs really in use the camp runs
   ~56 fps (was 31-42). `decimate_piece.py` (the game tier) is gltfpack too - plain Python now, as are the calls
   in bust_head.sh, build_race.sh and build_static.sh; its ratios aren't Blender's (a 78k bust at 0.075 is
   the old game head's ~6k). The 8 game heads were rebuilt from the hero heads with the old game heads' images
   (`--images-from`: the hero copies carry AO the game ones don't) - their Blender cracks were the dark flecks on
   faces in cutscene close-ups. Enemies: kobold, werewolf and bouda's game models were cracked too (Blender
   decimate, ~1.3 open edges per triangle); `swap_mesh.py <simplified.glb> <game.glb>` put a gltfpack mesh from
   the Meshy rig into each, keeping their clips and textures (joints matched by name, bind poses checked). All 10
   enemy LODs rebuilt at 0.15: Meshy UV islands stop most at 0.3-0.8 (no -sp/-sa: -sa scrambles the texture),
   and a werewolf horde still ran 30-40 fps against 22-26 with the old cracked files (same test, same phone).
36. The crack audit (2026-11-25, last): every shipped glb measured (open edges per triangle, welded by position,
   against its hero/source copy). Fixed: the female gear (refit_gear.py pushes each side of a UV seam apart,
   up to 7 cm: `python weld_refit.py --all <models/game>` after every refit, then make_lod 0.25 on the _f pieces);
   under_boots(_f) and the Regal Beasts (ardan, bear, haska, vell) re-made from their hero copies with
   decimate_piece.py; the farm and chests (build_farm.sh now uses decimate_piece.py, not decimate_static.py);
   the wolf (wolf_rig.py decimates in Blender: rig with tris=10000000, gltfpack the result to 9000, then
   `swap_mesh.py <that> <the full rig> models/game/wolf.glb` keeps the clips). Left as they are: head_f1/m3
   (their hero copies' hair is open), the dungeon halls (open floor/wall panels), farm pieces whose Meshy
   originals are open.
37. Back plates (2026-11-26): the Meshy torso armours (made from front concepts) left the upper back and the
   shoulder tops bare - from the game camera, a pale band between cloak and neck. `add_backplate.py <body>
   <body out> <torso> <bit>...` lifts the body's own surface there 1.6 cm (neck base to mid-back, a low collar
   at the nape, the shoulder slope), skins it with the body's weights, textures it from the piece's breastplate
   island nearest its main colour, appends it to the piece, and sets the torso's cover bit on the body under it;
   `--cover` does the same hiding on the hero bodies. Run on warden.glb with the 4 male torsos and warden_f.glb
   with the 4 _f torsos (bits 0, 8, 16, 24), then make_lod 0.25 on the torsos and 0.12 on the bodies. A piece is
   marked extras.backplate and skipped on a second run. (Blender's rest-pose renders misplace the female
   pieces against the female body - check them in the engine.) Under-clothes are already per slot: an empty
   slot shows them, an armoured one never does (Renderer::wornPiece, poseFigure).

29. Body types (2026-12-19; Cameron 18 Dec: four whole bodies per gender instead of face presets and sliders,
   recoloured for skin and hair, with tattoos; project doc claude/body-types.md). Each is a Meshy person made like
   the Proctor: `meshy.py image` (A-pose, plain sleeveless top, trousers, boots, bare arms, mid-brown hair, medium
   skin; the Proctor's concept as the style reference), `meshy.py model --detail --polys 30000 --pose a-pose`,
   `meshy.py rig --height 1.82|1.70`, into `3D Assets/Characters/Bodies/<dir>/model|rig`. Then
   `build_body.sh <dir> --install` writes body_<dir>.glb (+ _lod, _sockets, _fingers, _stances, _regions.png,
   _look.json, _tattoo.png) and refits every set but "under" as <piece>_<dir>.glb (the body wears its own clothes).
   `region_body.py` replaces region_mask.py for these: skin only where the body is bare (joint weights), hair only
   on the head, gaps closed and carried into the gutters (region_mask.py's hue test turned the trousers and the
   top gold). `tattoo_bake.py` bakes the three designs, one per channel, from the arm bones. finger_rig.py now
   tries a tighter thumb gap when no thumb stands out (the women's thumbs lie along the index finger).
   Size: each body carries the Warden's 421 clips (~13 MB); sharing one set at load would save most of it.
