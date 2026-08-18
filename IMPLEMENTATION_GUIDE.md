# Rifts: Technical Implementation & Demo Guide

This document provides a roadmap for completing the **Rifts Playable Demo**. It identifies critical architectural pitfalls and provides a task-based checklist to move from a stable build to a feature-complete slice.

---

## 🚩 Critical Watch-List (Previous Bottlenecks)

### 1. JNI Bridge Sync (The "Linker" Problem)
**Issue**: The Kotlin code (`MainActivity.kt`) calls `external` functions. These must be declared in `main.cpp` using the exact `Java_com_example_rifts_MainActivity_...` naming convention and then implemented in `Renderer.cpp`.
**Danger**: If the return type or parameter list differs by even one character (e.g., `void` vs `bool`), the C++ compiler will fail to link, or the app will crash instantly on a "NoSuchMethodError".

### 2. Initialization Race Conditions
**Issue**: The Android UI lifecycle (Handlers, XML inflation) starts before the C++ `Renderer` and the `Character` object (`player_`) are initialized.
**Solution**: Every JNI getter in `Renderer.cpp` **MUST** check `if (!player_) return ...;`. Failing to do this causes a `SIGSEGV` (Null Pointer) crash.

### 3. Asset Loading & Rendering
**Issue**: A "Black Screen" usually means the GL loop is running but `models_` is empty.
**Solution**: Ensure `cube.obj` and `android_robot.png` are in `src/main/assets`. I have implemented a procedural cube fallback in `Renderer::createModels()`, but this should be replaced with real asset loading logic once the filesystem paths are verified.

---

## 🛠️ Roadmap to Playable Demo V1

### Phase 1: The "Bridge" Completion
Ensure all stubbed functions in `Renderer.cpp` are connected to the underlying systems.

- [ ] **Combat Bridge**: Connect `handleSpell(int index)` to the `SpellSystem`.
- [ ] **Economy Bridge**: Connect `getShopItems()` and `buyShopItem(int index)` to `ShopSystem.h`.
- [ ] **Skill Bridge**: Connect `investSkillPoint(const std::string& name)` to `Character::investPoint`.
- [ ] **Save/Load Bridge**: Implement `getSerializedCharacterData` and `loadSerializedCharacterData` using the `Character::saveData/loadData` logic.

### Phase 2: RPG Systems Integration
- [ ] **XP Loop**: Ensure `processHit` rewards Experience to `player_`. Trigger the `MODEL_BEAM` visual when `player_->getLevel()` increases.
- [ ] **Loot Pop**: In `processHit`, when a monster dies, spawn `LootParticle` objects. Ensure the renderer actually draws `MODEL_LOOT_GOLD` at their positions.
- [ ] **Fog of War**: Implement the grid-traversal in `getFogOfWar` (currently returns a blank array). It should pull from `player_->getMap().fogOfWar`.

### Phase 3: Visual Polish & "Juice"
- [ ] **Animation States**:
    - [ ] `dodgeTimer_`: Animate the `playerRenderPos` (e.g., scale or dash).
    - [ ] `monsterHitTimer_`: Use this to tint the monster model red in the fragment shader (or pulse its scale).
- [ ] **Damage Numbers**: Replace the `MODEL_DAMAGE_TEXT` cubes with a simple 2D text projection or a more distinct 3D symbol.
- [ ] **Day/Night Transition**: Smoothly interpolate the `glClearColor` instead of hard-switching colors based on the hour.

### Phase 4: UI & Navigation
- [ ] **Minimap Scaling**: The `toggleFullscreenMap` logic in Kotlin works, but the Bitmap generation needs optimization to prevent UI lag.
- [ ] **Inventory Refresh**: Ensure `updateInventoryUI()` in Kotlin is called whenever an item is forged or looted.
- [ ] **Dialogue System**: Wire the Mass Effect-style choice buttons (`btn_choice_friendly`, etc.) to trigger `player_->getPersonality().addChoice()`.

---

## 📋 Comprehensive Task Checklist

### Core Engine
- [ ] Verify `ModelLoader` correctly reads from APK assets.
- [ ] Implement `Renderer::handleInput` to distinguish between "World Taps" and "UI Taps".
- [ ] Add `glDelete` calls to `Renderer` destructor to prevent memory leaks on Xiaomi devices.

### Gameplay
- [ ] Implement Monster "Stagger" logic during the 500ms Parry window.
- [ ] Add "Rift Entry" logic: When the player touches a `MODEL_SUBMAP` (Trapdoor), switch the `currentZone_` to a dungeon type.
- [ ] Balance `CombatSystem.h` multipliers for the three Orders (Sentinel/Warden/Templar).

### UI/UX
- [ ] Fix overlapping buttons on small 1080p screens.
- [ ] Add a "Loading" spinner while the NDK library is being loaded.
- [ ] Ensure the "START GAME" flow correctly wipes old character data.

---

## 🗂️ File Inventory for New Coder
*   `Renderer.cpp`: The heartbeat. Contains the GL loop and JNI implementations.
*   `Character.h/cpp`: The brain. Contains stats, skills, inventory, and logic.
*   `main.cpp`: The bridge. C-style JNI wrappers.
*   `MainActivity.kt`: The skin. Handles Android UI and lifecycle.
*   `hud_overlay.xml`: The interface. Diablo-style button layout.
