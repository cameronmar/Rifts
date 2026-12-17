# Rifts on the PC (BUILD_ORDER steps 14 and 15)

The phone's engine in a Windows window, with the in-engine UI where the phone has its Kotlin screens.
First cut 14 Dec 2026; the same evening: native OpenGL, frame pacing, the whole UI, a desktop shortcut.

## Build and run

```
sh tools/pc/fetch_deps.sh    # once: SDL3, ANGLE, the GLES headers, stb (into third_party/pc, not in git)
sh tools/pc/build.sh         # build-pc/rifts_pc.exe
build-pc/rifts_pc.exe        # the title screen; or the desktop's Rifts shortcut
build-pc/rifts_pc.exe --test "Magic: fire"
```

Visual Studio 2022 is needed (its clang-cl, CMake and Ninja). The game finds `app/src/main/assets` above
itself (`--assets DIR` otherwise) and logs to `build-pc/rifts_log.txt`. Saves (three slots and the account)
and the settings are files in `%APPDATA%\Rifts`.

Options: `--size 1600x900`, `--fullscreen`, `--gender 1`, `--list` (the tests), `--nosave`, `--menushot FILE`;
for measuring, overrides of the settings: `--msaa N`, `--scale F`, `--vsync 0|1|-1`, `--fps N`.
`--script "6:spell 1;8:shot a.bmp;9:quit"` runs steps (seconds after the test is in, or from the title with no
test): `spell N`, `attack`, `heavy`, `move DX DY`, `stop`, `dodge`, `roll`, `view N`, `use`, `choose N`,
`open SCREEN`, `click FX FY`, `key esc|i|c|k|j|m|e`, `newgame N`, `live CMD`, `shot FILE.bmp`, `gfx N`,
`msaa N`, `scale F`, `vsync N`, `quit`.

Checking UI work: `sh tools/pc/check_ui.sh FILE.cpp` compiles one file (15 s);
`sh tools/pc/ui_shot.sh OUTDIR "TEST|-" "SCRIPT"` builds, runs and saves the shots as PNG, one caller at a
time (a lock: the PC has 7.4 GB of RAM).

## How it's put together

| Piece | Phone | PC |
|---|---|---|
| Window, input | GameActivity, Kotlin views | SDL3 (`pc/pc_main.cpp`) |
| Graphics | OpenGL ES 3 | the desktop's OpenGL 4.3 (`pc/pc_gl_native.cpp`: a small EGL over SDL; the ES 3 shaders compile as they are). `RIFTS_GL=angle sh tools/pc/build.sh` builds the ANGLE (Direct3D 11) version into build-pc-angle |
| Assets, images | AAssetManager, AImageDecoder | `pc/shim/android/*`: the same calls on files and stb_image |
| HUD, menus | Kotlin | `app/src/main/cpp/ui/`: UiKit (the same nine-patch kit art, `assets/ui/kit`, and Cinzel), the Shell (MainActivity's work: title, saves, creator, HUD, dialogue, menus, autosave, settings, test modes), one file per screen in `ui/screens/` |

The engine changed only where it called Kotlin: those calls are `#ifdef __ANDROID__`, and on the PC they set
`Renderer::pcHud_` (the HUD's values; died / openShop / openForge), which the Shell reads. The world draws into
its own framebuffer (`gSceneFramebuffer`, Shadows.h) at the render scale with the chosen MSAA, then is stretched
onto the window; the engine's automatic resolution (`ANativeWindow_setBuffersGeometry`) scales it too. GL
functions come through `pc/pc_gl_calls.inc`, made by `python tools/pc/gen_gl_native.py` from every gl* call in
the sources: rerun it when new code uses a GL function no other file does.

## Sound

`ui/Sound.cpp` is Sfx.kt and Music.kt ported: the engine's queued effects (Simulation::Sfx ids, gain and pan),
the world's loops (fire, header engine, chute, insects), the ambient bed (night on the farm, wind elsewhere),
the music (title, steppe, night, camp, dungeon, battle, boss; crossfaded, a fight held 6 s, other changes
wanted 1.5 s first), menu_open / menu_close as a screen opens over the game, a blip on every press
(`Ui::onSound`). Music and Effects volumes are the pause menu's Settings. `pc/pc_audio.cpp` is the mixer: one
SDL3 stream, 48 kHz stereo float; the effects are the phone's `res/raw` WAVs kept 16-bit (~8.5 MB, loaded on
first use), the music's OGG decoded 4096 frames at a time as it plays (`stb_vorbis.c`, fetched by
`tools/pc/fetch_deps.sh`). WASAPI refused here once ("the handle is invalid", a session without its own
audio): it falls back to DirectSound. `--mute` runs without a device.

## The town view

On the town's ground TOWN VIEW sits in the target's place at the top (the HQ's SETTLEMENT goes there too, after
the trip if you're away): the settlement from above, Caesar III's corner-on view (Renderer::townView_). Left-drag
pans, the wheel zooms (`Renderer::townZoomBy`, the phone's pinch), ROTATE turns it a quarter, a click on a plot
opens its building; WASD and the fight's groups (attack, skills, ultimates, keys, quest row, E) step aside. WALK
comes back down; a fight, a scene or leaving the ground does by itself. Script verbs `town 1|0`, `rotate`.

## Controls

WASD move, hold the right mouse button to look, wheel zoom, left click attack (hold for heavy), 1-4 skills,
R and T the ultimates, F guard (pressed as a blow lands, a perfect parry; held, it takes 70% of blows from the front for stamina) - Q (or Space) roll, Shift dodge, Tab lock a target / next target (hold: let go), E talk / use / build / loot, V camera view.
Esc the pause menu (and back), I inventory, C character, K skills, J journal, M map. F2 hide the HUD, F3 the
frame rate, F11 full screen, F12 a screenshot. In a talk: click an answer, 1-9, or Enter / E / Space.

The HUD (`ui/Hud.cpp`) is laid out in containers (`HudBoxes`), each group of it in its own box, worked out from
the window's size each frame, so no two groups cover each other:

| Box | Where | Holds |
|-----|-------|-------|
| status | top left | the plate (drawn at its art's own shape, so the lion isn't stretched; the lion opens the HQ holo table, or the pause menu before the menu is given), level, bars |
| quest | under it | the quest line, (!) / (?), Saved, QST (journal) and AUTO (run to the objective) once quests are given |
| target | top, between status and nav | the target card |
| nav | top right | the quest compass and the docked map (`drawMiniMap` in `ui/screens/Map.cpp`, 40 m round you, north up; click it or M for the full map) |
| menu | under nav, same width | the quick keys only: C I K J (the forge, portal, settlement and game menu are in the lion's menu, the HQ dock); wraps into rows |
| keys | over combat | F guard, Q roll, Shift dodge, Tab target, once given; shrinks to fit |
| combat | bottom right | the attack and the skill arc: 48 dp sockets 30 degrees apart on an arc wide enough that they don't touch; each spell's picture cut round (`Ui::texRound`, once at load) to fill the ring's dark face, as the phone's isCircular icons |
| ults | left of combat | R and T, the kill meter |
| toast | over the E row | toasts (`Ui::toastArea`; elsewhere they sit low in the middle) |
| interact | bottom left to ults | what E does here |

`checkHudBoxes` logs `HUD: boxes clear at WxH` or each pair that overlaps, once per window size; F4 (script
`hudboxes 1`) outlines the boxes. The docked map takes a new ground picture only with a new world: the full
map's 8-second refresh costs 6-15 ms a time.

Controller: left stick move, right stick look, A attack (hold heavy), B roll, X Y LB RB skills, stick clicks
the ultimates, D-pad up use, down inventory, left dodge, right target, Back camera, Start pause. In menus the
mouse is needed for now (A is Enter, B is back).

## Speed (14 Dec, AMD Ryzen 7 5700U, Radeon Vega 8 integrated)

| | before | now |
|---|---|---|
| Horde 1280x720 | 42-53 | 60 (paced) |
| Horde 1920x1080 | | 51 |
| Cage close-up 1920x1080 | 20 (MSAA 4x) | 44 |
| Free roam / Magic: fire 1920x1080 | 33 / 36 | 52 / 57 |

What did it: vsync on this driver made the CPU and GPU take turns (frames of 18-20 ms where each side needed
~10); it's off by default and frames are paced to the screen's refresh rate instead. The native GL driver
halves the CPU's draw time against ANGLE. MSAA costs this GPU a great deal, so the PC starts without it
(Settings: 2x, 4x). Unpaced, Horde runs 91 fps at 720p. The biggest costs left (gfx bits): the scenery
props (one draw each), the Regal Beasts, water, normal maps.

## Whole models (15 Dec)

People and enemies are drawn with their full pieces within 32 m of the camera on the PC (the phone keeps 9 m,
`kFigureFullNear` in Renderer.h), and from the overhead camera too. The low-detail (`_lod`) pieces showed
holes and seams on a big screen: at 1080p a camp NPC's shirt had black holes through it from the usual camera.
Cost, Horde 1080p: draw 6.7 -> 7.4 ms. `RIFTS_LODNEAR=9` (metres) puts the old distance back for an A/B. F held: the crossed-forearms guard (`guard_x`, the sword in reverse grip), he walks at half speed.
The build runs two compile jobs (`NINJA_ARGS="-j 8"` for more): Ninja's default ran clang-cl out of memory.

## Steady 60 (15 Dec)

The dip "walking east" was not the east: 30-45 of every 120 frames missed the refresh anywhere, with every stage of
the frame twice as long on those frames (the scheduler setting the game aside for background work) and the
occasional 35-45 ms swap (the driver).
- The game runs above normal priority, with a 1 ms Windows timer (`pcRaisePriority`, pc_platform.cpp).
- The player's weapon is drawn from its own GPU copy, placed by a matrix (`Renderer::renderPlaced`; `deferHeld_`
  makes `buildPlacedModel` record the placement instead of copying 3,800 vertices every frame): 0.7-1.5 ms -> ~0.
- Average draw 8-9 ms -> 4-7 ms; 59-60 fps in each direction at 1080p, a few late frames a window. The PERF line
  now ends with `slow N worst X (draw, swap)`: frames over 18 ms and the worst of each.
- Left: the cloak's cloth on the CPU (1-2 ms), the UI (~2 ms), the shadow pass (~1.5 ms).

## Lessons

The phone's TutorialView: the lesson panel sits at the bottom left (its own HUD box), with the PC's keys in the wording, gems for lessons done, and the control to press beating. New HUD parts get a 6 s tip as they unlock. Script verbs `lesson <word>` (a tutorialShown word) and `tip <bits>` show them in any test.

## Menus on a wide window

The phone's screens fill the screen edge to edge; on a PC monitor that stretched them. Menu screens (pause, settings,
inventory, character, skills, journal, board, cards, dungeons, research, shop, territory, title, slots, tests) are
laid out in a centred frame of at most 16:10 (`Ui::setFrame`: the canvas shifts every quad and clip, the pointer
moves into it); their backdrop and dimming still cover the window. Screens over the live scene (creator, forge,
HQ table, buildings, map, loot) keep the whole window. The window opens maximized at the screen's size; the
dialogue box fits its words. The title's buttons are centred on their own height (QUIT ran off a 991 px window).

## Menus without a mouse

Arrow keys (a controller's D-pad or left stick) move a focus among whatever takes clicks in the screen on top, or in its modal: the nearest widget that way. Enter (A) presses it; Esc (B) is back. The focus wears a warm light and the kit's gold studs at its corners, and a scrolling list follows it. It lives in `Ui::clicked`, so every button, slot, row and custom hit area takes part with no work in the screens; the HUD under a menu doesn't. Moving the mouse hands control back.

## Quit to title

The phone has no quit to title (its QUIT closes the app). The PC's saves, then starts a fresh copy on the title screen, since the engine has no way back to an empty world short of resetting every system (dungeons, rifts, squad, lessons, cinematics, the story). The new copy gets `--after <pid>` and waits for the old one to close before it loads anything, so two games never sit in memory at once; it opens at the old window's size and place, and carries `--mute` / `--nosave`. Test switches relaunch the same way.

## Not yet

- Nothing left from the phone list of 14 Dec.
