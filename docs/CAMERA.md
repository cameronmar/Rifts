# Free Ground: Camera Views

**Decided by Cameron, 15 Nov 2026.** The game is full 3D. The player picks the view in Settings; graphics presets are a separate setting. Building the rig is step 4 of [BUILD_ORDER.md](BUILD_ORDER.md); first person is step 8.

## The three views

| View | What it is | Default on |
| --- | --- | --- |
| **Top-down** | High camera at a fixed angle. The cheapest view to draw | Weaker phones |
| **Close third person** | Over the shoulder; the camera orbits the character | Strong phones and PC |
| **First person** | "Full body": the camera sits in the character's head, with the head mesh hidden | Nothing (chosen by the player) |

### First person

- It uses the existing animations. There are **no separate first-person arm animations**.
- The camera is stabilised, so the head's bob and sway in the clips don't shake the view.
- Big moves switch to third person by themselves and back when they end: the montante loop, spins, slams, grapples and throws.

### Shared by every view

- Soft lock-on.
- Markers at the screen edge for threats you can't see.
- Attack telegraphs drawn on the ground.

## Where each view is allowed

| Mode | Views |
| --- | --- |
| Band battles | **Top-down only** |
| PvP bouts | **First or third person only** |
| Everything else | The player's choice |

## Graphics presets

Separate from the view: a player can pick any preset with any view the preset allows.

| Preset | Views | Resolution | Shadows | View distance | Frame rate |
| --- | --- | --- | --- | --- | --- |
| **Low** | Top-down | 720p | None | Short | 30 fps |
| **Medium** | Top-down | Native | On | Normal | 60 fps |
| **High** | Top-down or third person | Native | Full | Long | 60 fps |

Today's Settings already has the first pieces: Shadows on or off, Smooth 60 fps (off holds 30) and Lower resolution (three-quarter render scale, HUD stays sharp). See [DEMO.md](DEMO.md), "Graphics".

## Built (coder note, 20 Nov 2026)

- Top-down and close third person are in. Third person is a Settings choice on every phone, not tied to a graphics preset (Cameron, 21 Nov 2026).
- Turning the close view: drag on any open part of the screen. Soft lock-on keeps working in it.

## First person built (coder note, 27 Nov 2026)

- Settings > Camera view is a three-way pick: Top-down, Close third person, First person (pref `camview`; the old `cam3p` checkbox carries over). Debug: `am broadcast -a com.example.rifts.DEBUG --ei camview 2` (not saved).
- First person rides on the close view: picking it turns the close view on too, and first person blends in over it (`Renderer::fpBlend_`, a third of a second). Drags look round; you can look up and almost straight down to your feet.
- The eye sits just ahead of the head joint. The joint's height and sway are eased (`fpHead_`), so the clips' bob doesn't shake the view. Looking down moves the eye out over the chest, so the body below comes into view.
- The head, the head preset and a worn helm aren't drawn while the eye is in the head. The lens widens to 57 degrees and the near plane comes in to 6 cm, so the arms and weapon aren't cut away.
- Standing still, the body turns to where you look, so a swing goes where you face. Moving, it faces where it walks, as in the close view.
- Big moves step out to the close view and back when they end (`Renderer::fpBigMove`): every cinematic skill and cut-in, and clips with spin, slam, whirl, the grapples and throws (hip, bind, pommel, clinch) and the montante's loop. There's no kill close-up from the head.
- Not yet: the head still casts no shadow in first person; walking sideways turns the body under the view.

## Open questions

- Is first person available on every preset, or only Medium and High?
- The table above only offers third person on High. Should Medium allow it too?

## The wheel and the camera's finger; the bob (29 Nov 2026)

- **The wheel only follows its own thumb.** Cameron: after letting go of the wheel while dragging the camera, the
  camera's drag walked the character. Android gives a second finger on open screen to a control that's already
  held, so the wheel had both. When the thumb lifted, the camera's finger became the wheel's first one. Now
  `HudRoot` rebuilds each gesture without the camera's fingers before any control sees it, and the wheel
  (`setupJoystick`) follows one finger by its id until that finger lifts.
  - Test: `--es twotouch lift` (the thumb lifts, the camera's finger drags on) and `relift` (then the thumb comes
    back and lifts again). Each logs `TWOTOUCH:` lines with the player's position.
- **A slight bob on the move, in the two close views** (`camBob_`). It's a share of the head's own movement in the
  walk and run clips, so it keeps time with the feet: at most 2 cm up or down (1.2 cm in first person) and half
  that side to side. It fades out standing still, in whole-body moves and in scenes.
  Settings, Camera view turns it off. Live `camlog on` logs `BOB:`.

Neither the wheel fix nor the bob has been tried on the phone yet.

## Smoothing (15 Dec 2026)

"Camera glitches when animations are being played": logged every frame through combos, rolls and target changes.
- The lean toward the engaged enemy (35%) was all or nothing: a swing taking up a target moved the focus ~1.4 m
  at once (14 m/s for a frame). It now eases in and out (`camLeanW_`) and its aim glides between targets
  (`camLeanAt_`).
- The turn toward the target started at full speed. Its speed now eases (`camYawVel_`), and stops while the
  world is held. A drag still turns the close view directly.
- Measured: camera jerks over two scripted fights 1-4 -> 0.

## Lock-on (18 Dec 2026)

Cameron: the target button should lock a target, so the view and the attacks go the right way.
- **Tap** (PC: Tab, or the pad's target button): locks the nearest enemy. Tapped again: the next one round. With only
  one enemy there, a second tap lets go. **Hold** (0.4 s on PC, long-press on the phone): lets go.
- While locked the body always faces the target and swings steer to it. Sideways and back are footwork
  (strafeL, strafeR, back; slower than a run: `kLockSideShare`, `kLockBackShare`). The camera stays behind the player,
  facing the target; a drag holds it only for a moment.
- When the target dies the lock goes to the nearest enemy left. It drops beyond 22 m, or after 4 s with nobody to fight.
- Shown by a second, blue ring under the target, "Locked on" on its card and a blue tint on the phone's button.
- Test: `live lockinfo` (how far body and camera are off the target), `live unlock`.
- Measured: body within 3 degrees of the target moving in every direction; camera within about 20, more when
  standing right against it.
