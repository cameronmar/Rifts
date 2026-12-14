# Hidden magic

Built 30 Nov 2026 (Cameron). **Not phone-tested.** Rules in `app/src/main/cpp/HiddenMagic.h` (tests in
`tools/tests/live_rules_test.cpp`).

| Elements (both at Journeyman) | Wakes | Bolt | Wave |
| --- | --- | --- | --- |
| Fire + wind | Blast | Concussive Burst | Shockwave |
| Fire + water | Lightning | Spark Lance | Chain Storm |
| Water + wind | Ice | Frost Shard | Glacial Nova |
| Earth + water | Plant | Thorn Volley | Strangling Roots |
| Fire + earth | Lava | Magma Bolt | Molten Tide |
| Earth + wind | Sand | Scouring Blast | Sandstorm |
| All four mastered | Light | (unchanged: `Character::checkLightUnlock`, a branch mastered in each element) | |

- **Journeyman** is the title tree's word: every one of an element's three branches holds the Journeyman share of its
  levels (`titles.json`, 10% to start). The title tree doesn't need to be used; it's measured from the skill levels.
- **When it wakes:** a notice ("Hidden magic woken: Blast. Fire fed by wind...") with the level-up's burst of light and
  sound. Once per character (saved as `|hid`).
- **Its own tree (30 Nov, "just match it"):** each hidden magic has a full tree shaped like an element's: offence,
  wards and within, 5 skills each (90 in all), with an **ultimate** at the top of the offence. The trees are shut until
  the magic wakes; then its first offence skill starts at level 5, so the bolt opens at once. Points go in like any
  element's, and it appears on the title tree as a family of its own (Blast, Lightning, Ice, Plant, Lava, Sand), offered
  once woken. Its tier titles run Novice to Grandmaster Blastcaller, Stormcaller, Cryomancer, Druid, Volcanist and
  Sandshaper.
- **The spells:** offence tier 1 bullet, 2 bolt, 3 spikes, 4 wave, 5 ultimate (as an element's); the first wards skill is
  its ward. They hit 15% harder than the parents' of the same tier (`kComboPower`) and sit outside the counter cycle.
  Casting one trains its own offence, and each parent a little (0.4 of a cast). Its wards train its wards branch.

| Magic | Offence (bolt and wave kept from before) | Wards | Within |
| --- | --- | --- | --- |
| Blast | Flash Pop, Concussive Burst, Cluster Charge, Shockwave, **Skybreaker Detonation** | Recoil Screen, Blastproof Mantle, Shrapnel Ward, Cannonade Shell, Unshaken Thunder | Powder Nerves, Ringing Ears, Kindled Gale, Thunderous Pulse, Heart of the Powder Keg |
| Lightning | Static Prick, Spark Lance, Forked Bolt, Chain Storm, **Wrath of the Thunder King** | Static Veil, Grounding Ward, Arc Barrier, Faraday Aegis, Living Storm | Charged Nerves, Quickened Reflex, Ion Blood, Stormborn Soul, Heart of the Tempest Spark |
| Ice | Frost Needle, Frost Shard, Hailfall, Glacial Nova, **Absolute Zero** | Rime Veil, Frost Armour, Glacier Wall, Permafrost Aegis, Eternal Winter | Cold Blood, Winter's Breath, Frozen Patience, Glacial Soul, Heart of the Glacier |
| Plant | Seed Shot, Thorn Volley, Bramble Lash, Strangling Roots, **World Tree's Wrath** | Bark Skin, Thornward, Living Hedge, Ironwood Aegis, Evergreen | Green Pulse, Sap Blood, Deep Roots, Sylvan Soul, Heart of the Old Wood |
| Lava | Cinder Spit, Magma Bolt, Obsidian Hail, Molten Tide, **Caldera Eruption** | Basalt Skin, Slag Shell, Magma Wall, Obsidian Aegis, Undying Caldera | Warm Stone, Molten Core, Lava Veins, Volcanic Soul, Heart of the Caldera |
| Sand | Grit Spray, Scouring Blast, Sand Spikes, Sandstorm, **Desert's Maw** | Dust Veil, Sandskin, Dune Wall, Shifting Sands Aegis, Endless Desert | Dry Wind, Desert Patience, Shifting Step, Dune Soul, Heart of the Desert |

- **New elements in code:** `Element::BLAST`, `LAVA`, `SAND` (appended before `NONE`, so saved numbers keep their
  meaning), each with its own colours in `SpellFx` (Lightning, Ice, Plant and Light got colours too).

## Signature effects (`Simulation::hiddenEffect`, numbers in `HiddenMagic.h`)

| Magic | On an enemy it hits |
| --- | --- |
| Lightning | Leaps to the nearest other enemy within 7 m for half the damage |
| Ice | Slowed to half pace for 3 s |
| Plant | Rooted for 2 s, and a quarter of the damage comes back to you as health |
| Lava | The ground burns for 4 s: whoever stands in it (2.2 m) takes 15% of the hit a second |
| Sand | Blinded for 4 s: two swings in five go wide |
| Blast | Knocked back (the knockback reaction) |

## Not built yet

- Their own ultimate cinematics and icons: the ultimates use the shared ult storm in their element's colours. The
  passive (within) skills raise stats through the same paths as the elements' only where those read every tree.
- The ALL SKILLS view lists only the four elements; the trees show on the title tree. All names are placeholders for Cameron.
