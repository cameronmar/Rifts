# Performance pass (14 Dec 2026)

BUILD_ORDER step 3. Measured on the test phone: Mali-G52 MC2 (MT6769), 1600x720, 4x MSAA, Medium quality.
Each scene started fresh from the test menu and left running 40 s; numbers are the PERF log line's
average over the last few seconds.

| Scene (test mode) | Before | After | Scale |
| --- | --- | --- | --- |
| Free roam (the den, four Regal Beasts) | 34.8 | 57.6 | 0.75 |
| Act 1: The Collar (the cage close-up) | 27.5 | 45.7 | 0.75 |
| Band battle (7 allies) | 40.2 | 52.7 | 0.75 |
| Horde | 52.5 | 60.1 | 1.0 |
| Settlement: built up | 60.2 | 60.2 | 1.0 |
| Slaver camps | 60.1 | 59.6 | 1.0 |
| Dungeons (its menu over the den) | 31.6 | 30 (capped) | 1.0 |

## What the time went on

Eden is **fill-bound** on this GPU: the den ran 35 fps at full resolution and 60 at half. CPU drawing
is 5-9 ms everywhere; the rest was the swap waiting on the GPU. In the den at full resolution: the
Regal Beasts ~4.5 ms, shadows ~5.5 ms (character casters ~1.8, the props map's copy ~1, the lookups
~2.7), the ground ~4 ms, MSAA ~2.5 ms. Fog, point lights, anisotropic filtering and the Low preset made
no difference.

## Changes

1. **No `discard` in the skinned shader** (`GpuSkinning.cpp`). A shader that can discard turns off
   Mali's hidden-surface removal, so every covered pixel of a beast or figure was fully shaded. No
   skinned model has an alpha cut-out (all 383 model textures were checked: JPEG, apart from the silo
   interior, a static model). Den 35 -> 42 fps. (The static shader's discard was tested too: no gain, kept.)
2. **Shadow stand-ins for the Regal Beasts.** `make_lod.py --shadow` makes `<rig>_shadow.glb`: no
   texture, so it can collapse across seams (`-sa`): 10-13k triangles down to 0.9-1.6k. The beasts draw
   in full and cast with the stand-in (`GpuSkinner::setShadowStandIn`, loaded in `Renderer::regalRig`).
   Character shadows in the den: ~2 ms -> ~1 ms.
3. **Auto resolution** (`Renderer::autoResolution`). When frames run under ~56 fps *and* the swap waits
   (the GPU is behind), the 3D scene is drawn smaller in 5% steps down to 0.75; a step up is tried after
   6 s, the wait doubling each time a try fails (up to 60 s). The HUD stays sharp (Android views). Only at
   Low/Medium, 60 fps, not in the creator or town view, and off when Settings' "Lower resolution" is on.
   A GPU timer query was tried first: on the Mali it read twice the frame's time and slowed the frame.
4. **View culling for scenery** (`Props::draw`). Props were drawn by distance from the focus only,
   behind the camera too. Each kind's bounding sphere is measured at load and tested against the
   view's six planes. The cage close-up: 37 -> 46 fps.
5. **Menus at 30 fps.** A menu that pauses the world renders at 30 (the Dungeons list drew the den
   behind it at full cost). **The phone ignores `eglSwapInterval(2)`**, so 30 fps is paced by hand
   before the swap. This also makes the town view's 30 fps and Settings' 60 fps off actually work.

## Debug switches (for timing)

`adb shell am broadcast -a com.example.rifts.DEBUG --ei gfx N` (bits add up):
1 shadows, 16 character shadows, 32 props' shadow map, 2048 material maps, 16384 Regal Beasts,
32768 ground, 65536 water, 131072 skinned normal maps, 262144 scenery, 524288 camp and story figures,
1048576 scenery view culling off. `--ef rscale 0.75` fixes the scale (auto resolution off).
`adb shell setprop debug.rifts.nomsaa 1` then restart: no MSAA. The PERF line shows `scale`,
`props culled` and `swapint`.

## Still open

- The cage close-up (46) and band battle (53) are under 60 even at 0.75: scenery (the camp's detailed
  pieces, ~5 ms in view) and seven allies. Next candidates: LODs for the camp pieces at a distance,
  dropping the props shadow map copy (a second, character-only map), MSAA 2x at the 0.75 floor.
- Phone heat: long runs reach ~40 C and the numbers sag a few fps.
