> **Superseded (15 Nov 2026).** The game is full 3D with three camera views ([docs/CAMERA.md](docs/CAMERA.md)); the fixed isometric camera here is history.

# Rifts: Stage 1 - 2.5D Gameplay Stress Test

This plan defines the first playable milestone for the 2.5D pivot. The focus is on combat responsiveness and the leveling loop.

**Hybrid 2.5D approach**: this pivot kept the rigged 3D skeletal models (Warden/Orc) already built rather than switching to billboard sprite quads - the camera is locked to a fixed isometric angle instead, giving the 2.5D look/feel without discarding the animation work. The "Billboard Quads"/sprite tasks below are superseded by this decision and not implemented.

---

## 🌲 Environment: The Primeval Forest
- **Setting**: Start immediately in the `GREEN_FOREST` zone.
- **Atmosphere**: No dialogue or settlement interactions. Pure combat focus.
- **Lighting**: Static mid-day lighting, locked for Stage 1 regardless of real-world time.

---

## 👹 Enemies: The Orcs
- **Race**: `ORC` in `MonsterRace` (`Monster.h`) - the only race with a dedicated rig/mesh (`orc.glb`/`orc_anim.glb`). Every other race shares that same mesh via a color tint, which reads as "a recolored orc" rather than a distinct creature, so this stress test spawns the one race whose name actually matches what's on screen.
- **Scaling**: 4 rigged/animated orcs are on screen per wave at once (`squadMonsters_` in `Renderer.h`/`.cpp`) - one interactive target plus 3 idling nearby, promoted in one at a time as each kill clears.
- **Visuals**: 3D skeletal model (Warden/Orc rig), not a sprite - see the hybrid note above.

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

`Character::getXPRequiredForLevel()` already matches this curve closely enough (20/40/60/100/140 XP per level against a ~22 XP orc kill) that no override was needed - killing through the curve reaches well past level 6 without a separate test-only XP function.

---

## 🛠️ Implementation Tasks

### 1. C++ Engine (Renderer.cpp)
- [x] **Level Up Trigger**: `MODEL_BEAM` (Pillar of Light) fires on each level up.
- [x] **Wave Spawner**: Orcs spawn in waves of 1-3 and the next wave/squad member appears as soon as the current one dies - waves climb indefinitely rather than stopping after a fixed count.
- [ ] ~~**Billboard Quads**~~: superseded by the hybrid 2.5D decision - not implemented.

### 2. Character Logic (Character.cpp)
- [x] **XP Scaling**: matched by the existing curve (see above), no override needed.
- [x] **Auto-Equip**: player starts with all 4 elemental bolts equipped.

### 3. JNI & UI
- [x] **HUD Sync**: `bar_health`/`text_level` update live off engine state.
- [x] **Combat Log**: `[LEVEL UP!]` and `[KILLS: X]` both logged to logcat.

---

## 🎯 Verification Criteria
- [x] Player can move fluidly using the locked isometric camera - confirmed via a live on-device playtest (200+ kills, no crashes, camera stayed on a fixed 45° follow).
- [x] Killing the first Orc instantly grants Level 2 and the Light Pillar VFX (first kill's ~22 XP clears the 20 XP needed for level 2).
- [ ] ~~Game remains stable (60 FPS) with sprites instead of 3D models~~: N/A under the hybrid approach - stability was instead confirmed with 3D skeletal models across a sustained live playtest (203 kills to Level 9, no crashes/ANRs).
