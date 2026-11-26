# Slaver camps

**Built 27 Nov 2026** as step 9 of [BUILD_ORDER.md](BUILD_ORDER.md): slave-camp liberation as a repeatable activity on the Horizon Steppe. The code is `app/src/main/cpp/SlaverCamps.h` (rules), `Settlement.h` (`detail::slaverCamp`, the layouts) and `Renderer::updateCamps` (the fight). All numbers are placeholders.

## Where it comes from

The Systems Design doc says:

- Once the collar breaks, "the steppe stays dangerous (raids, patrols, slavers)".
- "Freeing camps" is one of the activities you can do again.
- "Settlers come from freed slave camps, so the resistance loop feeds the village with workers, smiths and guards."

## How it plays

1. **The camps open after the Pens** (`a1_pens` done). Before that they stand on the steppe with their captives, and walking in does nothing.
2. **There are four camps:** Dry Wash, Thornfold, The Salt Stakes and Ridge Pens. Each is two cage wagons by a fire, the slavers' tents and totem, and a stake windbreak. Each camp still held shows as a beacon on the minimap. Its slavers stand round the fire where you can see them (`Renderer::drawCampGuards`). A wave still to come waits there while you fight the one before it.
3. **Step within 13 m of a camp's middle and its slavers come at you** from where they stood.
   - The first wave is two Slavers (kobolds) and a Slave-Catcher (Bouda).
   - The second is the camp's master with another Slaver. Dry Wash and The Salt Stakes have a Slave-Master (werewolf captain); Thornfold and Ridge Pens have a Slave-Driver (Bouda captain).
4. **Walking more than 35 m away, or dying, breaks off the fight.** The camp stays held, and you can try again.
5. **Beat the last of them and the cages open.** The freed come out, and one of them thanks you and swears to you (five lines in `Slavers::thanks`). The "CAMP FREED" banner shows what you got:
   - **Gold:** 60 + 20 for each captive + 25 for each tier.
   - **XP:** a quarter of what you need for your next level.
   - **Fighters:** one in three of the freed (at least one) take up arms. They join the territory campaign's soldiers (`Territory::System::hire`).
   - **Settlers:** the rest go to your settlement (`Town::welcome`). Over the town's population limit, they move on one at a time, as anyone does.
   - **With no settlement yet, they wait at the den,** loyal to you and counted (Cameron, 27 Nov 2026). They sit round two fires down the ravine, one figure per person up to twelve. The day you found the settlement, they all go up to it.
6. **The slavers take a freed camp back after 6 hours** (real time) with 3 to 6 new captives. Each time a camp is freed, its slavers come back stronger:
   - one level higher each time, up to 4;
   - from the second time, an extra Slaver;
   - from the third time, a Catcher Veteran (elite).

Camp state saves with the character as the `slv` token.

## Testing (debug builds)

- `am broadcast -a com.example.rifts.DEBUG --es live camps` lists the camps.
- `--es live "\"camp free 1\""` frees a camp without the fight, and `"camp hold 1"` hands it back.
- To start past the Pens: `--es skip a1_tarrow`. Then pick KEEP EXPLORING on the end-of-demo dialog, never SAVE AND QUIT.
- PC tests: `tools/tests/host.sh` (the `Slavers` checks in `live_rules_test.cpp`).

## Decided (Cameron, 27 Nov 2026)

- With no settlement yet, the freed wait at the den, loyal to you and counted.
- The freed thank you and pledge their loyalty.
- The slavers can be seen round their fire before you walk in.
- The six-hour retake stays, each camp on its own timer.
- Camps come to the zones beyond Act 1 when those are built.
- The thanks lines are approved.
