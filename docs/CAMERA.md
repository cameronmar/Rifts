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

- Top-down and close third person are in; the choice is a Graphics checkbox for now (it becomes a three-way pick when first person lands). Third person is a Settings choice on every phone, not tied to a graphics preset (Cameron, 21 Nov 2026).
- Turning the close view: drag on any open part of the screen. Soft lock-on keeps working in it.

## Open questions

- Is first person available on every preset, or only Medium and High?
- The table above only offers third person on High. Should Medium allow it too?
