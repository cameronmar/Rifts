# The title tree (the skill screen)

Built 30 Nov 2026 from Cameron's mock-up sessions. **Not phone-tested.** The skill screen opens on it; ALL SKILLS in
the header shows the old skill web (TITLES comes back).

## How it plays

- **Start:** three placeholders: magic (up), weapons (down right), utility (down left). Pick a skill in one: your
  first title circle appears ("Apprentice fire mage").
- **A title circle** shows the three skills that keep its title, as placeholders round it, each with its levels and
  what the next rank needs ("4/30"). Tap one: the side panel offers **Learn/Train** it (a skill point into the next
  node of that skill), or **Grow a new branch** with any other skill.
- **A rank** (Apprentice, Journeyman, Master, Grand master, Legendary) comes only when all three skills pass its share.
  The circle bursts and the title scales in.
- **A new branch** grows a new title circle out of that placeholder, named for the pair ("fire assassin"; hand-named
  pairs like "battle engineer" win). One branch per placeholder.
- **One family once:** picking a skill already on the tree takes you to it instead.
- **Unlearn this title** (one nothing grew from): the points spent through it come back, less one.
- **Wear one title** (Cameron, 30 Nov): **Wear this title** in the side panel (Take off to remove it). The worn title
  shows over the character with their name (the overlay's nameplate; not in first person or the creator), and only it
  boosts its three skills, so titles never stack. The first title goes on by itself; unlearning the worn one takes it off.
- **The worn title's rank boosts its three skills:** Journeyman +3%, Master +6%, Grand master +10%, Legendary +15%
  (`boost` in `titles.json`). An element's offence hits harder and its wards hold more; a weapon's blows land harder
  (bare hands: Athleticism's), a shield blocks more often; a utility skill or magic school learns faster.
- Earned titles are listed bottom left. Drag to pan, pinch to zoom, double-tap to frame the whole tree.
- New circles are placed so circles, placeholders and branch lines never overlap (TitleTreeView.place): straight out
  from the placeholder, swung up to 90 degrees either way, then further out; if there's truly no room it says so.

## Where things are

| Part | File |
| --- | --- |
| Rules, families, tracks, ranks, save (`|ttree`) | `app/src/main/cpp/TitleTree.h` (unit tests in `tools/tests/live_rules_test.cpp`) |
| Names, pairs, rank shares, each title's three skills | `app/src/main/assets/config/titles.json` (edit freely; missing keys keep defaults) |
| Spending, ranking up, unlearning | `Renderer::getTitleTree/titleAdd/titleTrain/titleUnlearn` |
| The view and its layout | `TitleTreeView.kt`; panel and wiring in `MainActivity.kt` (`setupTitleTree`, `refreshTitleTree`) |

## Decisions to check (placeholders)

- **The three skills of a title:** an element's three branches (offence, wards, within). A weapon or utility skill's
  own chain plus two companions (Sword: sword, shield, athleticism; Blacksmith: smithing, mining, enchanting; ...).
- **Ranks** are a share of each skill's levels: 10% Journeyman, 30% Master, 60% Grand master, 90% Legendary. Levels
  from use count as well as points.
- **Magic** holds the four elements and the five magic schools (Support, Summoning, Enchanting, Alteration,
  Transfiguration); **weapons** the four weapon trees; **utility** the other seven.
- All 20 solo titles and 15 hand-named pairs are placeholders for Cameron to rename in `titles.json`.
- Points spent here go in at once (no COMMIT); the old web's draft-and-commit is unchanged.
