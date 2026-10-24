# Warden model pipeline (Blender 5.2, run headless)

Rebuilds `app/src/main/assets/models/warden.glb` from the Meshy-rigged export
(`3D Assets/Characters/Warden/meshy-2026-10/warden_anims.glb`, kept locally - git-ignored).

```
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
"$B" -b --factory-startup -P fix_sword.py   -- warden_anims.glb  w_sword.glb 0.045  # sword rigid to RightHand
"$B" -b --factory-startup -P arm_fix.py     -- w_sword.glb       w_arm.glb          # only sleeves/hands follow arms; cape -> torso
"$B" -b --factory-startup -P grip_cloak.py  -- w_arm.glb         w_grip.glb   55    # sword grip angle + cloth weights (COLOR_0)
"$B" -b --factory-startup -P clean_sword.py -- w_grip.glb        warden.glb         # weld seams, cut sword bridges, drop hand shards
```
