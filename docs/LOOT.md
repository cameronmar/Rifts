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
