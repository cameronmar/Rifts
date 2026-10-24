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
6. `hem.py` - remove tiny loose scraps around the hem

`stretch.py` alone is the audit: run it on any warden.glb to see edges stretching >2x / >4x by body region.
