# Rifts: Revised 2.5D Implementation Plan

This plan pivots the project from a full 3D environment to a **polished 2.5D perspective**. This approach reduces the graphical load on mobile devices while allowing for deep, responsive gameplay testing of the core RPG systems.

## 🎯 Goal
Create a high-fidelity 2.5D "isometric-style" demo where character and monster logic is fully tested using sprite-based visuals in a 3D-lit world.

---

## 🚩 Core Changes: 3D to 2.5D

### 1. Sprite-Based Rendering
- **From**: 3D Low-poly cubes/models.
- **To**: Animated 2D Sprites (Quads) that "billboard" (always face the camera).
- **Benefit**: Allows for expressive pixel art or high-res 2D art with significantly lower polygon counts.

### 2. Locked Isometric Camera
- **Camera**: Fixed at a ~45-degree angle.
- **Movement**: Player moves on a 2D plane (X, Z), but visuals give the illusion of depth.
- **Fog of War**: Stays relevant—fog is lifted as the sprite moves across the tile grid.

### 3. Simplified Asset Pipeline
- No more complex `.obj` loading for characters.
- Focus on `.png` sprite sheets and simple quad rendering.

---

## 🛠️ Phase-by-Phase Roadmap

### Phase 1: 2.5D Engine Foundation
- [ ] **Sprite Quad Renderer**: Implement a quad-rendering function in `Renderer.cpp` that takes a texture and a world position.
- [ ] **Billboard Logic**: Ensure all unit sprites (Player, NPCs, Monsters) rotate to face the camera.
- [ ] **Tiled Ground**: Replace the massive ground cube with a 2D tile-based system or a high-res pre-rendered ground texture.

### Phase 2: RPG Systems "True Test"
Since the load is reduced, we can push the depth of the systems:
- [ ] **Advanced Skill Tree**: Complete the logic for all skills in `Skill.h`, ensuring points spent actually modify C++ combat math.
- [ ] **Multi-Entity Combat**: Test the performance with 10+ monster sprites on screen at once (Horde Mode).
- [ ] **Status Visuals**: Use sprite tinting (e.g., flash white on hit, green for poison) to provide instant feedback.

### Phase 3: Gameplay & UI Polish
- [ ] **Snappy UI**: Optimize `MainActivity.kt` to handle rapid inventory/skill tree updates without dropping frames.
- [ ] **Diablo-style HUD**: Keep the refined layout but ensure icons and text are ultra-crisp.
- [ ] **Map Precision**: Fine-tune the minimap to show exact sprite positions and quest markers.

---

## 📋 Specific Technical Tasks

### C++ (The Engine)
- [ ] **Quad Geometry**: Modify `createModels()` to generate a single reusable Unit Quad instead of multiple cube types.
- [ ] **Animation System**: Implement a simple timer-based sprite index switcher for "Idle" and "Walk" cycles.
- [ ] **Collision**: Simplify raycasting to a 2D plane check for NPC/Monster tapping.

### Kotlin (The HUD)
- [ ] **Minimap Overhaul**: Ensure the 2D map accurately reflects the 2.5D plane coordinates.
- [ ] **Skill Tooltips**: Add popups when tapping skills in the tree to show detailed C++ stats (Damage, Mana Cost, Scaling).

---

## 🗂️ Updated File Roles
*   **Renderer.cpp**: Now handles a mix of 3D camera logic and 2D quad drawing.
*   **Character.cpp**: Stays identical—the "brain" doesn't care if the body is a cube or a sprite.
*   **TextureAsset.cpp**: Becomes critical—handles the loading of sprite sheets and character frames.
*   **hud_overlay.xml**: Stays as the primary Diablo-style interface.
