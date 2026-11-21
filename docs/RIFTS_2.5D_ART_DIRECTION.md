> **Retired (15 Nov 2026).** The game is full 3D, with three camera views: see [CAMERA.md](CAMERA.md) and [BUILD_ORDER.md](BUILD_ORDER.md). Don't follow this document; it's kept as a record. (Copied from the old `C:\dev\Rifts` copy.)

# Rifts — 2.5D Art Direction & Asset Spec

Single source of truth for how art enters the game. If code, mockups, and this
doc ever disagree, **this doc wins** until you deliberately change it. It exists
to stop the 3D / 2.5D / skeletal drift currently in the repo.

---

## 0. The one-sentence definition

Rifts is a **2.5D isometric RPG**: gameplay units are flat, camera-facing
**sprite billboards** standing on a **3D-lit ground**, viewed from a fixed
~45° angle. Menus are **2D Android UI**, not rendered through OpenGL.

Two art tracks, kept separate:

| Track | What it covers | Where it lives | Format |
| :-- | :-- | :-- | :-- |
| **Unit sprites** | player, lizard men, NPCs, props, VFX | C++ / OpenGL gameplay view | sprite-sheet PNG atlases |
| **Menu UI** | title, pause, character, inventory, forge, skill tree, hub | Kotlin/XML Android UI | 9-patch frames + icon PNGs |

The only 3D model that survives into the shipped game is the **hero on a
pedestal** on the character/inventory menus. Everything else in gameplay is a
sprite. This retires the skeletal-animation hot path (`SkeletalModel`,
`GLBLoader`) from combat — keep it *only* for that one menu model.

---

## 1. Camera & world (locked values)

These are fixed. Everything else is authored against them.

- **Projection**: perspective, 45° FOV (matches current `Renderer::render`).
- **Pitch**: camera looks down at **30°** from horizontal (the classic
  isometric-feel angle; true iso is 30°, not 45° — 45° is too top-down for
  readable sprites). Yaw fixed (no rotation).
- **Ground**: a single large tiled quad, `GL_REPEAT` texture. No cube ground.
- **Sprite plane**: unit quads billboard around the **Y axis only** (they yaw to
  face the camera but stay vertical — "cylindrical billboarding"). Full
  spherical billboarding makes ground units look like they're tipping over.
- **World unit**: 1.0 world unit = 1 tile. Player capsule ≈ 1.8 units tall.

---

## 2. Unit sprite spec

### 2.1 Canvas & pivot
- **Frame canvas**: **256 × 256 px**, transparent background.
- **Pivot**: bottom-center (x = 128, y = 256). The sprite's feet sit on the
  ground point. In-engine the quad is drawn so its bottom edge meets the
  ground-height sample (`forestGroundHeight`).
- **Headroom**: keep the character within the central 200 px; leave margin so
  motion frames (attack lunge) don't clip the canvas edge.
- **Consistent scale across a race**: all lizard-man frames use the same pixel
  height so they don't "breathe" between frames.

### 2.2 Animation clips (per unit)
Minimum set for the Stage-1 stress test:

| Clip | Frames | Loop? | Notes |
| :-- | :-- | :-- | :-- |
| `idle` | 4 | yes | subtle breathing/sway |
| `walk` | 6 | yes | drives locomotion |
| `attack` | 5 | no (one-shot) | fires projectile/melee on frame 3 |
| `hit` | 2 | no (one-shot) | flinch, also used for red tint |
| `death` | 5 | no | last frame holds, then fade |

Optional later: `run`, `cast`, `dodge`.

### 2.3 Sheet layout (atlas)
- One PNG **per unit per state group**, OR one packed atlas per unit.
- Grid: frames laid **left-to-right, top-to-bottom**, no padding gaps (tight
  grid keeps the UV math trivial). Power-of-two sheet dimensions.
- Example single-unit atlas: 256×256 frames, 6 columns →
  a `walk` row is 1536 × 256; a full 5-clip unit packs to **1536 × 1280**
  (6 cols × 5 rows, unused cells transparent).
- **Nearest-neighbor sampling** (already supported via
  `TextureAsset::createFromPixels(..., repeat=false)` — it sets nearest). This
  keeps sprites crisp; do NOT mipmap unit sprites.

### 2.4 Facing
For a fixed-camera iso game you can ship with **one facing** (sprite always
faces camera) and flip horizontally for left/right movement. 8-directional
sprites are a *later* upgrade, not needed for Stage 1. Flip = negate U in the
shader or swap UVs; no second texture.

### 2.5 Producing sprites from Meshy GLB models (the "conversion")
There is no "convert to 2.5D" button. The pipeline is **render the 3D model to
2D frames from the locked camera angle**:

1. Import the GLB into Blender.
2. Set an orthographic camera at the **30° iso pitch**, framing the model to the
   256 px canvas.
3. For each clip (idle/walk/attack/hit/death), render N evenly-spaced frames of
   the animation to transparent PNGs.
4. Run the frames through the packing script (§4) to build the atlas + a
   `.atlas.json` describing frame rects and clip ranges.
5. Drop the atlas into `app/src/main/assets/sprites/<unit>/`.

If a unit has no rig/animation, render a single idle frame and use a 1-frame
`idle` clip; add a shader "bob" for life.

---

## 3. Menu UI spec

The uploaded mockups are **reference, not shippable assets** — they're flat
baked images with fixed text/data. Rebuild each screen as Android UI using
sliced pieces.

### 3.1 What each mockup element becomes

| Mockup element | Asset type | Why |
| :-- | :-- | :-- |
| Ornate outer frame / border | **9-patch** (`.9.png`) | stretches to any panel size without distorting corners |
| Buttons (Resume, Play, Upgrade…) | 9-patch × 2 (normal + pressed) | scalable, tintable |
| Gold header plate ("FORGE", "PAUSED") | single PNG or 9-patch | fixed art, live text drawn on top |
| Stat/skill/item icons | individual transparent PNGs | swapped at runtime |
| Skill orbs (fire, ice, etc.) | individual PNGs + rank badge overlay | data-driven |
| Full-screen backgrounds | single large PNG per density | static |
| Corner gems / rivets | small PNGs | reused across all screens |

### 3.2 The reusable kit (build once, use everywhere)
All seven screens share a visual language. Extract these **once**:
`frame_border.9.png`, `button.9.png` + `button_pressed.9.png`,
`header_plate.9.png`, `panel_fill.9.png`, `gem_blue.png`, `gem_corner.png`,
`icon_close.png`. Screens 1–5 & 7 are the dark-gold fantasy kit. Screen 6
(space hub) is a **separate blue-holo sci-fi kit** — keep its pieces in a
distinct folder so the two styles never bleed together.

### 3.3 Density buckets
Android needs each raster asset at multiple densities. Author at **xxxhdpi**
(the biggest) and downscale:

| Bucket | Scale | Folder |
| :-- | :-- | :-- |
| mdpi | 1.0× | `res/drawable-mdpi/` |
| hdpi | 1.5× | `res/drawable-hdpi/` |
| xhdpi | 2.0× | `res/drawable-xhdpi/` |
| xxhdpi | 3.0× | `res/drawable-xxhdpi/` |
| xxxhdpi | 4.0× | `res/drawable-xxxhdpi/` |

Backgrounds can ship xhdpi+ only (they're large; low-density phones are rare at
`minSdk 33`). The script (§4) generates all buckets from one source.

### 3.4 Layout order to build
1. **Pause menu** — simplest, proves the pipeline end-to-end.
2. **Title screen** — background + buttons, no live data.
3. **Character / Inventory / Forge / Skill tree** — same kit + data-bound grids
   wired to existing JNI getters (`getAttributesInfo`, `getForgeMaterialsInfo`,
   `getSkillsInfo`, `getPlayerInventoryNames`, …).
4. **Hub** (sci-fi kit).
5. **Rotating hero model** on character/inventory — the one surviving 3D element.

---

## 4. Folder & naming conventions

```
app/src/main/assets/
  sprites/
    player_warden/
      player_warden.atlas.png
      player_warden.atlas.json      # frame rects + clip ranges
    lizardman/
      lizardman.atlas.png
      lizardman.atlas.json
    vfx/
      beam.atlas.png                # level-up pillar of light
  tiles/
    forest_ground.png               # GL_REPEAT tileable

app/src/main/res/
  drawable-xxxhdpi/                 # (+ other buckets, script-generated)
    ui_frame_border.9.png
    ui_button.9.png
    ui_button_pressed.9.png
    ui_header_plate.9.png
    icon_stat_attack.png
    skill_fire.png  skill_ice.png  ...
  drawable-nodpi/
    bg_title.png  bg_pause.png  bg_hub.png
```

Rules: lowercase snake_case; unit sprites `sprites/<unit>/<unit>.atlas.png`;
UI raster `ui_*`; icons `icon_*`; skills `skill_*`; backgrounds `bg_*`.

The `.atlas.json` schema (consumed by the C++ sprite loader you'll add):
```json
{
  "frameWidth": 256, "frameHeight": 256,
  "columns": 6, "rows": 5,
  "clips": {
    "idle":   { "row": 0, "count": 4, "fps": 6,  "loop": true  },
    "walk":   { "row": 1, "count": 6, "fps": 10, "loop": true  },
    "attack": { "row": 2, "count": 5, "fps": 14, "loop": false, "eventFrame": 3 },
    "hit":    { "row": 3, "count": 2, "fps": 12, "loop": false },
    "death":  { "row": 4, "count": 5, "fps": 8,  "loop": false }
  }
}
```

---

## 5. Code changes this implies (map to real files)

| File | Change |
| :-- | :-- |
| `Renderer.cpp` `createModels()` | build **one reusable unit quad**, not ~20 cube types. Keep the enum only for what still exists. |
| `Renderer.cpp` render loop | add `renderBillboardQuad(atlas, clip, frame, worldPos)`; yaw quad to camera; sample UV sub-rect from atlas by frame. |
| new `SpriteAtlas.h/.cpp` | load `.atlas.png` via `TextureAsset` + parse `.atlas.json`; expose `uvRectForClipFrame(clip, t)`. |
| `Renderer.h` `CharacterAnimState` | already exists — repoint it from skeletal clips to **atlas clip name + frame index** driven by `fps` and `deltaTime`. |
| `SkeletalModel.*`, `GLBLoader.*` | **remove from gameplay draw path**; retain only behind the menu hero model (or move to a `menu/` compile unit). |
| `TextureAsset` | already has `createFromPixels` (nearest) — use it for atlases. Add mipmaps=off path for sprites (it already is). |
| `MainActivity.kt` + `res/layout/*.xml` | rebuild each menu as native UI from the sliced kit; bind to existing JNI getters. |
| combat raycast | simplify to 2D-plane (X,Z) tap test per the 2.5D guide. |

---

## 6. Stage-1 minimum art checklist (to match STAGE_1_2.5D_STRESS_TEST.md)

- [ ] `forest_ground.png` tileable
- [ ] `player_warden` atlas: idle + walk + attack + hit + death
- [ ] `lizardman` atlas: idle + walk + attack + hit + death
- [ ] `vfx/beam` atlas (level-up pillar of light)
- [ ] Pause-menu UI kit (frame, button×2, header, gems)
- [ ] `bg_pause.png`
That's enough to run the "kill a lizard man → level up → light pillar" loop
looking like the target art.
