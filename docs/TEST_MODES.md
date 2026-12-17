# Test modes

Debug builds only. The title screen's **TEST MODES** button opens a menu of features in groups. START on a feature
makes a throwaway character and puts it where that feature is played, ready to test. Nothing has to be played
through first, and nothing a test run does is saved: not the save slots, and not the leaderboards.

Built 28 Nov 2026 to replace the old mode list. That list started every test as a new game, so the camp and its
fighting played for about 9 seconds before a timed skip moved you on, and the skip didn't always take.

## How it starts so fast

1. `testStart(skip, quest, place, x, z)` (JNI, `Renderer::TestStart`) arms the engine.
2. The test character is made in one frame (creator begin, update and finish together).
3. In the frame the character's story binds, `Renderer::applyTestStart` skips the story: every quest before
   `skip` is done, then `quest` is started if one is given. The prologue's world is never built and its opening
   never plays.
4. One frame later the player is placed, after the skip's own arrival has moved them.
5. Kotlin polls `testReady()` (about 1.2 s on the phone). Then it gives the kits, builds the town if the test
   needs one, switches to the HUD and runs the feature's own step, such as opening the smithy.

The menu stays up while the test sets itself up, so the camp is never seen. Log lines start with `TEST:`.

## Places

| place | Where |
|---|---|
| 0 | Where the story puts you (a chapter's own start) |
| 1 | At x,z |
| 2 | The raid gate (the Pens) |
| 3 | The hub, at the den |
| 4 | 20 m short of the first slaver camp, facing it |
| 5 | Beside the first ore vein, facing it |

## What every test character gets

- The forge kit: every bar, coal and ore, every mana stone grade, 20000 gold, and the Smithing tree's points.
- The town kit: 400 parts and the rank of Colonel.
- 50 Creation Shards.
- "Act 1 done" means every story quest up to and including Tarrow is complete. The skip target is `mary_thread`,
  the first quest after `a1_tarrow`.
- The Act 1 demo-end box ("Thank you for playing") is never shown in a test run.

## The menu

- **Town:** Settlement: new, Settlement: built up, Headquarters, Territory, Research.
- **Crafting:** Forge, Forge: master smith (every Smithing node capped, Strength and Dexterity +60, a level 5
  forge), Legendaries, Legendary drop, Mining.
- **Battle:** Dungeons, Rift runs, The Pens raid, The camp raid, Slaver camps, Band battle, Horde,
  Cinematic skills, Magic (fire, water, wind, earth, staff, quick attack, and the staff while collared), Sword: the
  starting blade, Out of the dark, Weapons and styles.
- **Story:** the prologue's very start, then a start at each chapter (Six Rounds, Silo Seven, The Collar, The
  Deliberation, The Arms Tribute, The Collar-Smith, Break Your Collar, The Pens), and Act 1 done.
- **World:** Free roam, First person, Close third person.

To add a test, add one `TestMode` to `testGroups` in `MainActivity.kt`.

## Phone test, 28 Nov

Each test was started from a fresh launch with saving off. The save, scores and settings matched the backup after.

| Test | Result |
|---|---|
| Forge | In the smithy about 2 s after START |
| The Pens raid | At the gate, the raid's opening lines up |
| Rift runs | The ladder at level 10, salvage 40 |
| Slaver camps | By the first camp, facing it |
| Settlement: new | On the Hall square with BUILD |
| Prologue: the very start | The prologue's opening, as a new game, without the creator |
| Legendaries | Echoing Edge equipped, waves under way |
| The Collar-Smith | At the den, with "Talk to Haska" up |

14 Dec 2026: every test started on the phone from a fresh launch (a script tapping each START in turn): all 43 start.
"Dead" STARTs were taps while the world still loaded (about 10 s after launch then, about 6.7 s now): START used to say
"try again" in a small line and do nothing; now it waits and starts by itself. The fifth group (World) sat below the screen's
edge; the group cards are shorter so all five show. (A script reading the screen with uiautomator can't read Headquarters:
the holo table never goes idle.)

## The game plays itself (18 Dec 2026)

Debug, on the PC with `--script`: `live play N` plays the opening without hands, but for the talking (`talk a|b|c` picks
the answers). It goes where the story points, does each lesson and fights.
- `play 1`: a beginner. Sees two blows in five coming and dodges or rolls; drinks when hurt.
- `play 2`: one who parries.
- `play 3`: a button-masher. The lessons (the story waits on them), then only the attack button: no guard, dodge, roll or
  potion. It comes to each story fight at full health, so the test is fair.
  Cameron: someone who only mashes should die to the bosses. Measured 18 Dec, both routes of the family fork:
  the Proctor puts the masher down with 60-65% of his health left. Old Grey (the wolves' leader, an Elite, not a boss)
  still falls to it, with a quarter to a third of its health left.
- Bosses (a captain or worse, a story boss) hold their swing through a critical's flinch, so lucky crits don't
  cancel their big blows; a parry or a heavy blow still does.
- `live autoevade 1|2`: dodges (1) or rolls (2) just before each blow lands, to test the perfect dodge and roll.
