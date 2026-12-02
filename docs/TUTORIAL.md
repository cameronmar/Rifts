# The opening and its lessons

Cameron, 29 Nov 2026: "the prologue should have a small tutorial ... the gameplay functions should become available
when they are unlocked and introduced ... collective bloc loyalists were chasing the family and you step in to stop
them ... attack, parry, magic, dodge and roll in that battle."

## The story (all DRAFT)

- It follows the arrival lines, where Hale has just said why the family on the back block ran from the collective.
  Their cottage light goes out, torches start across the paddock, and Rewi sends you.
- Quest `p_back_block` ("The Back Block"), fight `back_block` at (0, 14). It comes before the wolves. The family
  (`Settlement.h`, `shownFrom`) is in the world only from the fight until the quest ends.
- Characters say "the collective", never "the bloc" (STORYBOARD.md). The enemies are "Collective Loyalists".
- **Magic wakes on Earth, during this fight.** The player picks its element there, can use it for the rest of the
  prologue, and loses it to the collar in Eden. The collar's scene doesn't ask again (flag `earth_magic`). A save
  without that flag still gets the question there.
- Changed to fit: in the cage, "I can't cast." / "Not yet." becomes "I only started last night." / "Then you'll know
  what it's taking." when `earth_magic` is set. **The Story Bible still says magic first stirs in Eden. It hasn't been
  changed: that's Cameron's call.**

## The collar

`StoryDirector::collared()` was true until the collar broke, Earth included, so its messages showed from the start.
It's now true only off the silo line. `magicHeld()` asks the other question, whether magic can be cast yet, and
covers both the collar and Earth before the magic wakes.

## The lessons (`Tutorial.h`)

Attack (three hits), parry, magic, dodge, roll. Each waits for its own action, or moves on by itself after 60, 45, 40,
30 and 30 seconds. One loyalist can't fall until they're done, and you can't drop below 35% health. Then the second
wave is two loyalists.

- Dodge and roll stay once given (`given_dodge`, `given_roll`), even if the fight is left and tried again. During the
  lessons it takes 50 m to leave the fight instead of 30 m: practice rolls had ended it.
- Parry has no button: tap attack when the ring flashes. During that lesson the world runs at 30% speed while a parry
  would land.
- The magic lesson opens with the element question (`StoryData::magicWakes`). A second try skips it.
- `TutorialView.kt` draws the panel, the five gems and the pulsing button.

## What unlocks when (`HudUnlock`)

| Control | When |
| --- | --- |
| Spell, dodge, roll | Its lesson |
| Journal and auto-run | The first fight is won |
| Switch target | The wolves quest is taken |
| Full lion menu, empty spell buttons | The wolves are done |
| Dungeons | Silo Seven is done, or you're in Eden |
| Forge | The camp raid is done |
| Ultimate buttons, meter and settlement | The collar breaks |
| War table (territories, research, board and so on) | Free play starts |

Attack, the stick, map, compass and lion are always there. Until the full menu unlocks, the lion opens the pause menu,
so saving and settings are never out of reach. A control gained while playing gets a short tip; what a loaded save
already has doesn't. Test modes that skip ahead, and horde mode, unlock everything.

## Old saves

`p_back_block` counts as done if `p_wolves` has started. `skipIfStarted` is now worked out from the latest quest back,
so saves from before the wolves existed skip both.

## Tests

`host.sh opening` plays it through the real script: a new game, Eden and the collar with and without the opening's
magic, and five kinds of save. `host.sh` covers the lessons and unlocks. On the phone: TEST MODES, Story, "Prologue:
the very start".

## Played on the phone (29 Nov 2026, TEST MODES, saving off)

All five lessons were done by their own actions, the fight and quest were won, and Rewi had the wolves quest next.
Found and fixed:

- **The farm was missing** when the prologue was entered straight after launch. `Props::init` laid out the wilds but
  called them zone 0, so the farm (zone 0) counted as already built. Seen in a test start ("Props: 0 placed", now 84);
  CONTINUE on a prologue save takes the same path in the code, but hasn't been tried.
- The family wasn't in its own scene: who's shown only updates while time runs, and scenes pause it.
- Finished and unfinished gems looked the same, the loyalist stood too close, and the parry hint was cut off.

Not checked: the tips for new controls (none showed in the two checks after the fight, but each lasts 6 seconds and
the first may have gone by then), the other three elements in the lesson, a real new game through the
creator, and a lesson that moves on by itself (seen once, for dodge).

## Assets

- The loyalist: Meshy, 29 credits (concept 9, model 15, rig 5), then `tools/races/build_race.sh Human loyalist loyalist`
  and `add_enemy_clips.sh`. Baton: `tools/props/make_baton.py`.
- HUD icons: one Meshy sheet, 9 credits (`tools/ui/cut_hud_icons.py`).
