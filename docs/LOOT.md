# Loot

Cameron, 29 Nov 2026: "when enemies die what they leave behind should not be able to be interacted with during battle
but afterwards it will open a mini inventory ... the coloured squares that come out on the creature's death need to be
more graphical."

- **What's left:** soulless creatures leave ash, as before. Everyone else now leaves a leather pouch; their loot used
  to go straight into your pack. Coins lie beside it and a mana crystal floats above it.
- **When:** 1.2 seconds after a fight ends (`kLootCalm`), so tapping attack as the last enemy falls doesn't open it.
  In a story fight, gaps between waves still count as the fight (`Simulation::battleOn`). Before, it only checked
  whether an enemy was close. Piles glint when they can be opened.
- **LOOT had never worked on the action button:** it had no icon there (`ActionButton.ICONS`), so it fell back to
  Attack. A new `Interact::Kind` needs an icon and a label.
- **The window** (`LootWindow.kt`): LOOT on the action button gathers every pile within 5 m into one list. Tap a row to
  take it, or TAKE ALL. It closes when it's empty, you walk 6.5 m away, a fight
  starts, someone starts talking, or you press Back.
- **How long it lasts:** two minutes outside battle; fights don't use up the time. After that it's gone, pouches too.
  With more than 40 piles, the oldest is collected for you. Travelling collects everything; piles used to stay behind
  at the same coordinates in the next zone.
- **Dungeons:** drops work the same way between fights (you used to walk over them), and clearing the stage collects
  the rest. Leaving or falling loses them, as before.
- **Renown:** a pile gives its renown once, when it's emptied, so taking things one at a time doesn't earn more.
- **The death effects:** the coloured cubes are gone. A body gives off soft dust or dark smoke with flakes and embers,
  and real coins (`coin.glb`) and crystals spill out, spin, bounce and glint. The coin and pouch come from
  `tools/props/make_loot.py`, textures included.

The loot window reads piles from the UI thread and the game changes them on the render thread: take `lootMutex_` before
touching `ashPiles_`.

**Horde mode:** if waves overlap there's no quiet moment, so piles wait, and the oldest are collected past 40.

**Played on the phone (29 Nov 2026):** tapping attack as a story fight ended didn't open the window. After the opening's
fight LOOT was offered, and the window listed 30 gold and 3 mana stones from its three enemies. TAKE ALL took both,
closed the window and cleared the piles. Taking one row and closing when a pack attacked were tried on an earlier
build that night. **Not checked:** gear, rarer stones, dungeons, and the two-minute limit.

## Ranks (17 Dec 2026)

Cameron's ladder, for all gear (`EquipmentRank`, `ui/GearRanks.h`):

| Rank | Colour | Smith's crit work by that name |
|---|---|---|
| Standard | grey | to 4% |
| Good | green | to 6% |
| Fine | blue | to 8% |
| Epic | purple | to 12% |
| Unique | yellow | to 16% |
| Legendary | orange | to 20% |
| Mythical | red | to 35%, on a mythical piece only; one of a kind |

**Keen Edge** (the smithy; `Renderer::critEdgeAdd`): critical chance worked into any piece. Smithing's level sets a limit
(5% at 1, 20% at 100) and so does the mana stone (Common 5%, Uncommon 10%, Rare 15%, Legendary 20%). The work comes out at
60-100% of the lower one, and Luck's bonus (up to 0.5% a point) goes on top, past either limit. A piece holds 20% at most,
a mythical 35%. The better of the old and the new work is kept.

Items save the number and which ladder it's on (`Item::kRankLadder`). Older saves convert as they load: Special to Good,
Special+ to Fine, Unique stays Unique, Legendary and Legendary II to Legendary, Godly to Mythical. Nothing becomes Epic.

## The drop generator (17 Dec 2026)

Cameron: every enemy drops gold; "depending on the luck and the rarity, they can drop mana stones, they can drop crafting
materials, or they can drop weapons", with minimum drops you can expect from a captain. `LootSystem::generateLoot`.

An enemy has a rank on gear's ladder (`Monster::rank`), by its class, and higher for a rare one:

| Enemy | Rank | Mana stones | Materials | Gear | Gear's rank |
|---|---|---|---|---|---|
| Foot soldier | Standard | 35% Common | 50% | 5% | Standard to Fine |
| (rare) | Good | 50% Common | 65% | 12% | Standard to Epic |
| Elite | Fine | 70% Uncommon | 80% | 30% | Good to Unique |
| **Captain** | Epic | **always** Rare | **always** | **always** | **Fine** to Legendary |
| **Commander** | Unique | **always** Legendary | **always** | **always** | **Epic** to Legendary |
| **General** | Legendary | **always** Legendary | **always** | **always** | **Unique** to Legendary |

**Luck:** each point makes every chance 4% likelier (twice at most), gold 3% more (60% at most), a piece's step up a rank 1%
likelier (18% at no Luck, 45% at most), and a rare enemy 0.5% likelier (5% at no Luck, 25% at most).

**Rare enemies** (`Simulation::maybeRare`) are one to three ranks above their class: named for it ("Epic Orc Foot Soldier"),
its colour over them, 40% more health, 12% more damage and 60% more XP a step, and the drops of the rank they reach. Not story
people, the lesson fight or battles for ground.

**Gear:** 60% weapons, 30% armour and shields, 10% rings and amulets, its strength by the enemy's level (no more than two over
yours) and its rank; extra stats by rank. No critical chance: that comes from the weapon's kind or a blacksmith. A legendary
weapon is one of the named ones.

**Mythical** gear never drops. Cameron: it's the prize of the online seasons' competitions. `Character::addItemToInventory`
refuses one unless the reason is "season"; the seasons themselves need the server and aren't built.

Checks: `live drops LUCK`, `live rare N`, `live lootpile`.
