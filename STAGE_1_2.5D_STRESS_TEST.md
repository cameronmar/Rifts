# Rifts: Stage 1 - 2.5D Gameplay Stress Test

This plan defines the first playable milestone for the 2.5D pivot. The focus is on combat responsiveness and the leveling loop.

---

## 🌲 Environment: The Primeval Forest
- **Setting**: Start immediately in the `GREEN_FOREST` zone.
- **Atmosphere**: No dialogue or settlement interactions. Pure combat focus.
- **Lighting**: Static mid-day lighting to maximize visibility for sprite testing.

---

## 🦎 Enemies: The Lizard Men
- **New Race**: Add `LIZARD_MEN` to `MonsterRace` in `Monster.h`.
- **Scaling**: Lizard Men should spawn in waves of 1-3.
- **Visuals**: Use a placeholder 2D quad with a Lizard Man sprite (or high-contrast color tint).

---

## 📈 Accelerated Leveling Curve
For this test, the XP math in `Character.cpp` should be overridden or specifically tuned to follow this kill-based progression:

| Target Level | Kills Required | Total Kills |
| :--- | :--- | :--- |
| **Level 2** | 1 Kill | 1 |
| **Level 3** | 2 Kills | 3 |
| **Level 4** | 3 Kills | 6 |
| **Level 5** | 5 Kills | 11 |
| **Level 6** | 7 Kills | 18 |

---

## 🛠️ Implementation Tasks for "Other Coder"

### 1. C++ Engine (Renderer.cpp)
- [ ] **Billboard Quads**: Replace `MODEL_PLAYER_BODY` and `MODEL_ENEMY_BODY` draw calls with `renderBillboardQuad` logic.
- [ ] **Level Up Trigger**: Immediately trigger the `MODEL_BEAM` (Pillar of Light) visual effect on each level up.
- [ ] **Wave Spawner**: Automate the spawning of Lizard Men so that as soon as one dies, the next wave appears instantly.

### 2. Character Logic (Character.cpp)
- [ ] **XP Scaling**: Implement a `getTestXPForLevel` function that matches the Kill curve above.
- [ ] **Auto-Equip**: Give the player a basic Elemental Bolt (e.g., Wind Spike) immediately on start so they can fight.

### 3. JNI & UI
- [ ] **HUD Sync**: Ensure the `bar_health` and `text_level` in the top-left update instantly as the kills happen.
- [ ] **Combat Log**: Output `[LEVEL UP!]` and `[KILLS: X]` to the logcat for verification.

---

## 🎯 Verification Criteria
- [ ] Player can move fluidly using the 2.5D isometric camera.
- [ ] Killing the first Lizard Man instantly grants Level 2 and the Light Pillar VFX.
- [ ] Game remains stable (60 FPS) with sprites instead of 3D models.
