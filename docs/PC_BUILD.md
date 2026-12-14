# Rifts on the PC (BUILD_ORDER step 14, first cut)

The phone's engine, unchanged, in a Windows window. Built 14 Dec 2026 so the game can be tested on the PC.

## Build and run

```
sh tools/pc/fetch_deps.sh    # once: SDL3, ANGLE, the GLES headers, stb (into third_party/pc, not in git)
sh tools/pc/build.sh         # build-pc/rifts_pc.exe, the DLLs beside it
build-pc/rifts_pc.exe        # the test list
build-pc/rifts_pc.exe --test "Magic: fire"
```

Visual Studio 2022 is needed (its clang-cl, CMake and Ninja; the same clang the NDK uses, so the engine
compiles as it does for the phone). The game finds `app/src/main/assets` above itself (`--assets DIR`
otherwise) and logs to `build-pc/rifts_log.txt` (the phone's logcat lines) and the console.

Options: `--size 1600x900`, `--fullscreen`, `--gender 1`, `--list` (the tests), `--menushot FILE`, and
`--script "6:spell 1;8:shot a.bmp;9:quit"` for unattended checks (seconds after the test is in: `spell N`,
`attack`, `heavy`, `move DX DY`, `stop`, `dodge`, `roll`, `view N`, `use`, `choose N`, `live CMD`,
`shot FILE.bmp`, `quit`).

## How it's put together

| Piece | Phone | PC |
|---|---|---|
| Window, input | GameActivity, Kotlin views | SDL3 (`pc/pc_main.cpp`) |
| Graphics | OpenGL ES 3 on the Mali | ANGLE: OpenGL ES 3 on Direct3D 11. Every shader is the phone's own |
| EGL setup | `Renderer::initRenderer` | the same code: ANGLE's EGL takes the Win32 window |
| Assets | AAssetManager | `pc/shim/android/asset_manager.h`: the same calls, reading `app/src/main/assets` |
| Images | AImageDecoder | `pc/shim/android/imagedecoder.h` on stb_image (alpha premultiplied, as Android's) |
| Textures | ASTC copies (`assets/texc`) | the JPEG/PNG originals (desktop GPUs have no ASTC; the engine's own fallback) |
| HUD, menus | Kotlin | a plain text HUD drawn through `Renderer::beforeSwap_` |

The engine itself changed only where it called into Kotlin: the shop, forge, death and HUD callbacks and the
touch queue in `Renderer.cpp` are `#ifdef __ANDROID__`; on the PC `updateUI` fills `Renderer::pcHud_`.
`pc/shim/jni.h` holds opaque JNI types so `Renderer.h` compiles unchanged. `pc/shim/pc_compat.h` (forced
include) gives Windows `localtime_r`; `QuestBoard.h` works out the time zone itself there (no `tm_gmtoff`).
`<windows.h>` is kept out of every engine file (its `near`/`far` macros break the camera code): only
`pc_platform.cpp` includes it.

## Controls

Keyboard and mouse: WASD move, right-drag look, wheel zoom, left click or F attack (hold for heavy), 1-4
skills, R and T the ultimates, Space roll, Shift dodge, Tab switch target, E talk/use/mine, V camera view,
P pause, Esc the test list, F1 the keys, F11 full screen, F12 a screenshot. In a talk: 1-9 or Enter.

Controller (any SDL knows): left stick move, right stick look, A attack (hold heavy), B roll, X Y LB RB skills,
stick clicks the ultimates, D-pad up use, left dodge, right switch target, Back camera view, Start the list.

## What works, what doesn't yet

- Works: the tests in Battle, Story and World, the town tests to walk round, Legendaries, Mining. Fights,
  spells, the story's scenes and dialogue (answered from the keyboard), cutscenes, camera views.
- Needs the in-engine menus (step 15), greyed in the list: Headquarters, Territory, Research, Forge, Dungeons,
  Rift runs. Also the inventory, skills, map, loot window, building, saving, the creator and sound.
- A test runs once per launch, as on the phone (the app restarts between tests): picking another starts a
  new copy of the game on it.

## Speed (14 Dec, AMD Radeon integrated graphics, 1280x720)

World ready 10-14 s (the phone 6.7); a test ready 6 s after that. Magic: fire 43-47 fps, the Collar's cage
close-up 29-36. The time is on the CPU: `draw` is ~15 ms (the phone's ~4) - ANGLE turning each GL call into
Direct3D. To try: ANGLE's Vulkan back end, fewer draw calls (instancing), the ASTC textures transcoded for
desktop (BC7) so they don't decode from JPEG at load.
