# In-game cutscenes

Cameron (22 Nov 2026): "we also need to add some in-game cutscenes."

Cutscenes play in the engine, on the story's own scenes (STORYBOARD.md, "Cutscene format"). Any story line can
carry a camera shot. When that line comes up:
- the camera leaves the player and frames the shot;
- film bars slide in at the top and bottom;
- the HUD fades away, and the lines read over the bottom bar.

Each later line with a shot cuts to that shot. When the scene's last line closes, the bars go and the camera eases
back to the player.

## Writing a shot

In `StoryData.h`, wrap the line in `cam(...)`:

```cpp
cam(tell("The header stops."), "world", {30, 4, 22}, {40, 2.2f, 32}, {31, 3.8f, 23}, {40, 2.2f, 32}, 5.0f)
//       the line              anchor   eye from      look from        eye to        look to         seconds
cam(say("Sgt. Rewi", "Eyes on the line, Corin."), "Sgt. Rewi", {0.4f, 1.65f, 1.6f}, {0, 1.55f, 0})   // held
```

The eye and the look move from their first point to their second over the shot's seconds (eased), then hold until
the next shot.

**Anchors and their axes:**

| Anchor | Offsets |
|---|---|
| `"world"` | positions in the world (x, y, z) |
| `"player"`, a story person by name (`"Sgt. Rewi"`), `"enemy"` | (right, up, forward) of whoever it is, from their feet |
| `"pair:<person>"` (`"pair:Pvt. Hale"`, `"pair:enemy"`) | (side, up, along) from their feet, along running from them toward you: them, seen from your side, however far apart you stand |
| `"hub"` | world axes from the zone's hub fire |

**Cues** (the last argument) fire as the shot starts:

| Cue | What it does |
|---|---|
| `black_in`, `white_in` | fade up from black or white |
| `black_out`, `white_out` | fade down over the shot; it holds into the next scene's first cue (or 4 s after the scenes end) |
| `rift_open` | the tear over silo seven draws itself down the sky |
| `rift_close` | the tear burns shut from below |
| `shake` | the camera shakes |

**The tear.** It hangs over silo seven, x 33, z -21, from 16 to 50 m up. It is drawn with the blade-trail
ribbons. It is open from the end of Harvest Week until Nobody Gets Left closes it, and inside a scene it waits for
its cue.

**Code:**
- the shot rides on the line: `StoryBeat::shot` (`CamShot`, `QuestTracker.h`);
- `StoryDirector::cinematic` says which shot is on;
- `Renderer::cineCamera`, `cineAnchor`, `cineCue` and `drawRiftTear` do the camera, anchors, cues and tear;
- `Cinematic.kt` draws the bars, the HUD fade and the fades;
- `main.cpp` `cinematicState` passes the state across.

## The prologue's cutscenes

All lines are the storyboard's own; the shots follow its **Camera** notes.

| Scene | Shots |
|---|---|
| P1 opening (arrival) | From black: wide over the floodlit silo row → the header in the Petersens' paddock → a track along the silos → two-shots of Rewi and Hale through the banter → out over the paddock to the back block's light → Hale close for the intake → Rewi |
| P0 the wolves (fight start) | Over your shoulder at the pack → low on the wolf that looks up → after: pulling back from you as the last goes over the fence |
| P1 end: the rift | You and the carbine → the header stops → the dogs, out over the paddock → low up at silo seven as the grain streams (shake) → **the tear draws down the sky** → up at its lip → Hale, Rewi |
| P2 end: Hermes | Past your shoulder into the dark → up the side of silo seven |
| P4 the depot | The doorway and the dead lizardman → Mary on her knees → close on her, held longer than feels natural |
| P4 end: the pull | **The tear burns shut** → the pull (shake) → your boots → Rewi's shout (shake) → hands on jackets → up at Hermes at the rail → **white** |
| A1.1 the cage | From black: close at the collar → pulling back off the cage to the grass and the sky |

## The raid (A1.2, 26 Nov 2026)

STORYBOARD A1.2's camera, as seven shots on the raid's opening lines (`StoryData.h`, `a1_raid` offer; the long line
about the lion, bear and elephant is split into three so each beast gets its own shot):

| Line | Shot | Cue |
|---|---|---|
| Night. The steppe has gone quiet. | Over the cage line to the east gap | `raid_hush`: the four beasts aren't here yet |
| Then something roars, and the palisade explodes inward. | High over the camp, down on the gap | `raid_breach`: a burst of earth and dust at the gap, a roar, a thud, a shake |
| A lion the size of a cart horse comes through the gap. | Low between the wagons | `beast:lion`: it runs in from 16 m out to its place in the gap and roars |
| Behind it, a bear tears a wagon off its wheels. | High three-quarter | `beast:bear`: runs in 24 m to your cage, roars |
| Behind the bear comes an elephant. | Low, from the south | `beast:vell`: walks in 20 m over 5 s |
| A great grey wolf lands on top of your cage... | Three-quarter, at the roof | `beast:wolf`: leaps up onto your cage's roof and lands (its `land` clip) |
| Grey Wolf: Earthborn. Can you walk? | Close on its face | |

- **Moving people, first version: the beasts' entrances** (`Renderer::raidEntry_`, `drawRegalPieces`). Each raider
  beast is hidden from `raid_hush` until its cue, then goes from a point east of its place to the place: a steady
  pace easing in over the last 15%, turning to its set facing, the run or walk clip; the wolf's is a leap. They run
  on real time, because the world holds while the story's lines are read. When the scene ends they stand in their
  places as before.
- **The `ground` anchor:** world x and z, heights above the ground under each point (the steppe isn't at 0). The
  raid's shots use it.
- **A cutscene cheat:** in the wolf's shots the other three aren't drawn (`raidSolo_`); behind the wolf they
  crowded every angle. They're back the moment the scene ends.

Checked on the phone (screen recordings of the whole scene from `--es skip a1_raid`): each beast enters in its own
shot and the wolf's face fills the last. Not yet: the breach's dust is hard to see at night; the bear doesn't
actually tear a wagon off; the camp's people don't react.

## Next

- The rest of Act 1 (the den, the Pens).
- People who move in a shot, beyond the raid's beasts (walking to marks, set poses). Otherwise everyone stands
  where the story puts them, and story people within 25 m turn to face you while a cutscene is on.
- A skip button.

## Framing who speaks (2026-11-25)

Cameron: "make the cutscenes focus where it needs, e.g. upper body, and save detail that way."

- **Auto-framing.** Inside a scene (once a line with a `cam(...)` shot has started one), a spoken line with no
  shot of its own frames the speaker, from the waist up, seen from your side (`pair:<speaker>`). Your own lines
  cut to the reverse (`rpair:<them>`: you, from their side, kept on the same side of the line between you).
  Narration and a repeat of the same speaker hold the shot. A speaker can also be a place's named figure
  (`Figure::name` in Settlement.h: Pvt. Hale in his cage, The Broker) - name a figure to let the camera find it.
  A speaker with no figure here (a voice off, a zone person who has gone) holds the shot. Code: `StoryDirector::frameSpeakerLocked`,
  `CamShot::frame`, `Renderer::frameShot` (sized from the person's height, so the Regal Beasts frame the same way).
  A written `cam(...)` on a line always wins.
- **Detail where the camera looks.** People within 5 m of the camera's eye (`Renderer::kFigureFullNear`) wear the
  full body, head and gear; further off, the `_lod` pieces (`tools/warden/make_lod.py`). A framed shot is always
  inside that, so the person speaking is drawn at full detail and the crowd behind stays cheap.
- Quest beacons are hidden while a scene's shot is on.
