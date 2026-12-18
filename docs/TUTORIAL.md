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
- Parry is the guard, touched when the ring flashes (until 17 Dec 2026 it had no button: a tap on attack). During that lesson the world runs at 30% speed while a parry
  would land.
- The magic lesson opens with the element question (`StoryData::magicWakes`). A second try skips it.
- `TutorialView.kt` draws the panel, the five gems and the pulsing button.

## What unlocks when (`HudUnlock`)

| Control | When |
| --- | --- |
| Spell, dodge, roll | Its lesson |
| Journal and auto-run | The first fight is won |
| Lock on / switch target | The wolves quest is taken |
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

## The first boss, and the healing potion (17 Dec 2026)

Cameron: "It should be enemy, learn some controls and then minor quest, then boss battle ... Give them more life and hard
hits. Players have to dodge and heal. Make the first boss one that if a truly skilled player beats it they get a reward
that's a decent boost to power and if they don't it's the expected normal outcome." And: "introduce the healing potion as well".

The opening is now: the loyalists and the lessons, the wolves (the minor quest), **the Proctor**, then Harvest Week. DRAFT lines.

- **The Proctor** (`p_proctor`, fight `proctor` at (4, 17)). The truck that drove off after the first fight comes back with one man,
  Proctor Dunmore, a Captain at your level. No bound shade helps. `Encounter::losesAtPlayer`: at 4% health you're down, Hale and Rewi
  see him off, and the story goes on with nothing lost (`fell_proctor`). Beaten (`beat_proctor`), he leaves a Unique weapon of
  the kind you carry, two levels ahead, and a fourth potion for good. Saves already at Harvest Week skip him.
- **The healing potion.** Rewi gives you three with the wolves quest. X (D-Down on a controller; the bag has no controller button
  now) drinks one: 0.8 s at half speed, no swinging, then 40% of your health over 1.2 s. A blow or a roll stops the drink and the
  potion is kept. They fill again 4 s after a fight; an elite or better gives one back. The first time you're hurt, the lesson
  panel asks for it till you've drunk one (`drank_potion`). `kFlasks`, `kDrinkFor`, `kFlaskHeals` in SimShared.h.
- **Every boss** (Captain and up, and the one-off bosses): 1.6 times the health and 1.25 times the damage (`kBossHealth`,
  `kBossDamage`). Their heavy blows (a deep red mark on the ground) go through a held guard. Below half health they press harder.
  A perfect parry's bite out of them is 15%, 12% and 8% by class (25, 18 and 12 before).

Checks: TEST MODES, Story, "The Boundary Fence" and "The Proctor"; `live autoheal 1`. `opening_test.cpp` plays him won and lost.

## On the phone (17 Dec 2026)

- **Guard**: a button left of the attack cluster, held; touched just before a blow it's a perfect parry (`onGuard` sets the same
  flag as the PC's key). Attack no longer parries on the phone. The parry lesson points at it.
- **Healing potion**: over the guard, with how many are left; it beats when the hurt prompt is up. Switch target moved up beside them.
- Also brought over: Keen Edge at the smithy, the death screen's card, NEW tags and sorting in the pack, ranks' colours on loot and
  the target card, the crit, perfect parry and healing numbers, the same pictures for gear, and the first boss's banner.
- `--es open smithy|inventory|character|hud` (DEBUG broadcast) opens a screen for a check.

## Forks, and how people see you (18 Dec 2026)

Cameron: "in the tutorial we need to introduce forks that allow the player to choose and show the player that there is a reputation
system. Especially before the saving the family." The answers feed the standing system (docs/story/DIALOGUE_AND_STANDING.md). DRAFT lines.

1. **The loyalist at the back block.** Still a fight whichever you pick, with the lessons in it.
   - *Not on this side of the line.* (blue, `stood_for_family`): Mercy +5, the family Friendly, Rewi and Hale approve.
   - *Call me levy again.* (red, `fought_for_pride`): Iron +3, a little from the family ("I don't think that was for us").
   - *It's not my business. Take him.* (`gave_up_boy`): Iron +5, the mother hates you, Rewi and Hale cool. The boy is led off and
     isn't there afterwards. They come for you anyway: you've seen their faces. The girl asks about your hands, not the boy.
   After it, who approves and what it did for Mercy or Iron, then two lines on how it works. A second try at the fight doesn't ask again.
2. **The young wolf in the wire**, after the wolves: cut it loose (Mercy), finish it (neither), leave it crying (Iron).
3. **The Proctor**: *He's eleven* (Mercy), *Your three swung first* (Mercy, honest), *You should have brought four* (Iron). If you gave the
   boy up: *I was wrong. Give him back.*
4. **Beating the Proctor after giving the boy up**: the boy's in his truck, and you can take him home (`boy_home`), which undoes most of
   it with his parents. Lose, and he's gone. So the one way back is the hard fight.

Rewi's words, the back block side quest and the Proctor's lines follow. "Mercy +5" and "Iron +3" now show with every answer that moves them,
anywhere in the game, and the character sheet opens with Reputation, Factions and People. A line's condition can be `a&b` or `a|b`
(`QuestManager::holds`).

Checks: TEST MODES, Story, "Prologue: the very start"; `opening_test.cpp` plays the answers, the Proctor won and lost, and a save and load.

## The Proctor's fight (18 Dec 2026)

Cameron: the Proctor is a heavy, the first boss, and his fight is the second tutorial, about bosses. The design is in the
project's notes (boss-types, perfect-dodge).
- **A heavy.** He walks slower than the loyalists (rolls get away), comes straight at you, and holds his swing through a
  critical's flinch. He has two heavy blows now, learned from other rigs (the loyalists' rig had none): the charged
  overhead (from the orc) and the ground slam (from the troll). They go through a guard.
- **Four plates** (forearm, two shoulders, breastplate). While any are on, an ordinary blow loses a quarter. Heavy blows
  and a blow on him laid open by a perfect parry land in full and crack them twice as fast. One falls about every
  eighth of his health; each says so.
- **The stuck baton.** A perfect roll through one of his heavy blows puts the baton in the ground for 3 s. Not twice
  running. While it's stuck, every blow from within thirty degrees of his back is a critical. Nothing says so.
- **His second stage.** At zero health what's left of his plates comes off, he drinks, and gets up on 60% of his
  first health, full. Lighter: quicker (x1.5), his blows at 70%, no stuck baton, and he can be driven back by heavy
  blows. You get a potion back.
- **His lessons** (not the thugs': theirs stay as they are). Every other swing of his is the next lesson's kind: a
  plain one (perfect parry), a kick (perfect dodge), his heavy (perfect roll). As it comes in, time drops to a tenth and
  the panel shows the one button. Three tries each, then it moves on. Doing one anywhere in the fight counts.
  Kept in story flags (pl_parry, pl_dodge, pl_roll), so a second go skips them. Till all three are done or moved on
  from he can't go below 70% and can't put you down. "Lessons: skip" in the creator skips them.
- Measured (live play): a masher still loses, after sitting through the lessons; a parrier gets him to his second
  stage and through it; a roller sticks his baton.

## What can't be parried: the red "!" (18 Dec 2026)

Cameron: "the boss colors are confusing. I wasn't sure which was a parryable attack or not... have a red exclamation
mark appear above." A blow that can't be parried, a kick or a boss's heavy, now shows a big red "!" over the head of
whoever is swinging it, all through the wind-up and following them (PC: Hud.cpp; phone: DamagePopupView). Its mark on
the ground is the deep red as well (kicks were white before). These go through a held guard and, now, through a perfect
parry too (guardTakes): dodge or roll them. So white is "parry it", red with the "!" is "get out of the way".
A lesson blow of the Proctor's that lands does 30% of its damage. Measured: the masher still loses; a player who parries
the white and rolls the red beats both his stages with 73% health left.

## Old Grey (18 Dec 2026)

Cameron: a button-masher should lose to Old Grey too, and "make Old Grey have a strong attack that you have to dodge.
If you do not dodge, it'll take a huge chunk of life."
- A captain now (a boss's poise: he holds his swing through a critical's flinch), eased to 80% health and 85% on his
  ordinary bites, and no skill of his own.
- His lunge: every third swing, not within 6 s of the last, wound up slowly (the clip at 0.6) with the red "!". No
  guarding or parrying it; landed, it's 1.9 times his bite, about a quarter of your health, and throws you back.
- Measured (live play, from full health): the masher dies with him on 73-82%; the beginner dies with him on 60%; one
  who parries and rolls the red ones beats him with about a tenth of their health left.
- The wolf rig was mended for it (docs/RIG_AUDIT.md): his lunge pulled the chest into a web and tore a sheet off a paw.
