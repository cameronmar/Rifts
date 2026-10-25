# Warden model pipeline (Blender 5.2, run headless)

Rebuilds `app/src/main/assets/models/warden.glb` from the Meshy-rigged export
(`3D Assets/Characters/Warden/meshy-2026-10/warden_anims.glb`, kept locally - git-ignored).

```
tools/warden/build.sh "3D Assets/Characters/Warden/meshy-2026-10/warden_anims.glb" app/src/main/assets/models/warden.glb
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
