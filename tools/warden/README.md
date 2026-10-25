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
7. `hem.py` - remove tiny loose scraps around the hem
8. `extract_weapon.py` + `remove_verts.py` - sword becomes sword.glb
9. `undersuit.py` - dark bone-skinned tubes just inside the clothing so the scan's gaps never show background

Animation clips are merged in beforehand with `merge_clips.py` (input: `warden_anims2.glb`).

`stretch.py` alone is the audit: run it on any warden.glb to see edges stretching >2x / >4x by body region.
