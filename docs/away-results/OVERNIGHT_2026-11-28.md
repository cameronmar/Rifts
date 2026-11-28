# Overnight, 28 Nov 2026

The phone has the newest build installed (branch `graphics-hd`, which holds everything below). Your save was
backed up before and compared after every session: unchanged. Nothing was pushed or merged into master.

## Branches (each starts from the one before)

| Branch | Commits | What |
|---|---|---|
| `forge-heat` | 7ef1e46, 1678c6e | The forge: tightened anvil, heat you manage, work instead of a fixed blow count, Strength/Smithing/Dexterity, Forge: master smith test mode, host tests |
| `free-movement` | 0c468eb, acc980a | Free movement in fights; close camera fix (shoulder against a wall) |
| `graphics-hd` | a8d187d, 2bc1644, fcbd6e4 | Higher definition by quality preset; close camera in front of ravine walls |

Merging `graphics-hd` into master brings all three.

## The forge

- **Tightened.** Taps count from the moment of the touch and are never dropped. 0.45 s between blows. Tap
  through the quench. The white core on the steel is exactly the GREAT zone, and a tick shows the heart against
  your hit.
- **Heat.** The bar's heat carries from blow to blow, shown by a HEAT strip with the working band marked. Below the
  band, blows count for less. Hold the hearth behind the anvil to reheat. Too long at white heat and it burns:
  every blow on the piece is worth 12% less.
- **Work.** Strength does more work per blow, so fewer blows. Harder metal needs more work. The floor is the
  technique's blows minus 2 (never under 2).
- **Smithing** widens the hot spot (+35% at 100). **Dexterity** forgives misses: a gentler drop-off past the
  core, and a floor under a tapped miss (up to 20%).
- **Forge level** sets how fast the coals reheat (1.0 s at level 1, 0.4 s at level 5) and how long the bar can
  sit at white heat.
- **To try:** TEST MODES > Crafting > **Forge: master smith** (Smithing 100, Strength and Dexterity +60, a level 5
  forge), or plain **Forge** for a new smith.

## Battle: free movement (docs/CINEMATIC.md, section G)

- Every combo cut of every weapon swings on the move: the upper body cuts while the legs run. Hold the stick as
  you attack, or push it mid-swing. Speed while swinging is 72% of running for light weapons, 58% medium, 45% heavy.
- Before the blow lands you can steer the swing, and it turns to a foe ahead.
- A cut whose target is just out of reach steps in to it.
- Whole-body swings (heavies) drift with the stick.
- DOD and ROL cancel a swing once its blow has landed.
- `--es live "'freemove off'"` turns it off, to compare with the old locked swings.
- Checked on the phone: greatsword, twin blades, spear, Dane axe, katana, one-handed sword, great hammer.
- **Not done:** replacing the historical styles' clips with new ones. Free movement applies to all of them as
  they are. Which styles feel least cinematic now is your call; tell me and I'll rework those moves.

## Graphics (definition)

- **High and Ultra draw the scene above screen resolution** (1.2x and 1.5x), on top of the 4x MSAA. The default
  stays Medium, because it costs frame rate in a crowded fight: about 24 fps at 1.0x, 19 at 1.25x and 17 at 1.5x
  in Horde. Settings > Graphics > Quality to try it.
- Anisotropic filtering 4x to 8x: the ground stays sharp further off.
- A fine third layer of ground grain near the camera (Medium and up).
- Props sample sharper texture levels (Medium -0.35, High/Ultra -0.6).

## Camera fixes found along the way

- The close camera hangs off the right shoulder. With that shoulder against a yurt or house, it sat inside the
  wall: it now moves in over the player. Its pull-in also eases back out.
- It is now kept in front of ravine walls and hillsides (the den).
- **Known, not fixed:** a test character starting at the den, pressed against the Regal Beasts, can begin with the
  camera inside a beast until it moves.

## Not done

- BUILD_ORDER step 12 (placement editor) and step 13 (balance report): set aside for your battle and graphics asks.
- Strength and Dexterity on the Rank Up screen's panel: it's already full. The rules still apply there.
- A bigger shadow map on Ultra: it needs the shadow code reworked to change size, so it was left for a session with you.
