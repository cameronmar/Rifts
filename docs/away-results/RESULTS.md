# Rifts - results log while you were away

## 1. Warden Reforged - done (commits 28d2a9b, 77c0d68)
- New Warden (Nathaniel, Warden order - taken from your Meshy prompts) generated clean in A-pose:
  base body (12.6k tris) + a matching geared version (Smart Topology, normal maps available).
- Rigged + all 14 of your animation picks re-applied (cast mirrored to the left hand).
- Gear is equippable and never part of the body: cut into 6 pieces (hooded cloak, cuirass,
  left bracer + shield generator, right bracer, leggings, boots), each skinned to the body's
  skeleton, drawn only while an item is in its slot. Body under worn gear isn't drawn.
  New CLOAK slot; new characters and your existing save get the Warden set.
- Sword hand curled into a real grip; weapons attach through a hand socket (any weapon fits);
  new Warden longsword (silver tree etched near the guard).
- Cloak hangs from the spine and only swings behind him (no more cloth across the chest).
- GPU skinning: draw 11.4 ms -> ~2 ms per frame on your phone, locked 60 fps.

Still to polish on the Warden: shoulder-armour stretch on the overhead swing, a few hood specks,
normal maps (detail baked in the texture is already there; this adds lighting depth).

## 2. Orc - foot soldier done (commit 6b27545)
- Boar-headed orc foot soldier (your lore: heavyset, ~8 ft, needle mane, tusks) regenerated clean in
  A-pose with empty hands; 2.4 m rig; 9 clips: axe idle, monster walk, run, charged axe chop,
  heavy hammer swing, axe spin attack, hit, death, chest-pound taunt.
- Crude cleaver-axe generated as its own weapon, held through the orc's grip socket.
- The taller, more muscular variant from the same batch is saved as the Captain concept.

## 3. Battle - first pass done (commits 8b10239, 69f08a5)
- The engaged orc notices you (chest-pound taunt), closes in (walks; runs when far), and swings -
  three axe attacks in rotation; damage lands on the swing's impact frame, only if you're in reach
  and in front of it. Hitting it interrupts its swing. It falls with a death clip.
- The rest of the squad spreads out on a ring around you; the next one steps in when one falls.
- Bodies hold space: you can't walk or lunge through orcs, orcs don't stack.
- You turn to face the engaged orc when you attack; spells aim at it.
- You fall with the death clip before respawning (no more instant reset).
- Sword never passes through the Warden: an audit tool checks every clip; two clips needed a small
  wrist correction, all 15 are clear now.
- Still 60 fps on the phone (draw ~2.8 ms with 4 orcs + the Warden in full gear).

Battle polish (commit e957199): floating damage numbers (gold dealt, red taken, "Dodged"), a pulsing
gold lock-on ring under the orc you're fighting, knockback both ways, and rolling/dodging through a
swing avoids it. Left: parry window re-hook, balance (an orc hit is ~6% of your health).

## 4. Skill web + spell icons (commits 86daf78, 7ce3132)
- The skill tree is now one interactive SKILL WEB: all 135 skills radiate from a RIFTS emblem by
  category (Fire / Water / Wind / Earth branches, weapon and utility chains), with tier rings spun
  between them. Drag to explore, pinch or double-tap to zoom, tap a skill for its card
  (level, progress, INVEST, and for spells EQUIP TO slot 1-4).
- 140 icons made in Meshy as 4x4 sheets (45 credits total).
- Spells now come from the trees: unlocked offensive nodes are castable (Ember Spark, Water Jet...),
  each element's first defensive node is its ward. The HUD spell slots show the equipped spells'
  icons instead of FIR / WAT / WIN / EAR.
- Menus now pause the battle (the orcs used to keep attacking while you browsed).

## 5. Fortress HQ redesign (commits a560d4a, c87aa63)
- The HQ is now Sanctum Prime's Warden command table - your space-fortress concept art IS the
  screen. Its six holographic stations (Quell the Horde, Guild, Mines, Missions, Rank, Squad) are
  real buttons: they glow when tapped and slide in a steel-and-gold panel with details and the
  station's action (Begin the Gauntlet, Hire Iron Miner, Dispatch Mission, Recruit...).

## 6. Placeholder content (commit c4e1c60)
- 16 item icons (Warden set, Warden's Blade, Iron Cleaver, ring, amulet, ingots, mana stone, gold,
  potion, loot sack) in the inventory grid and equipment list.
- New pack items: Iron Cleaver (equip it and the Warden actually holds the cleaver), Signet of the
  Silver Tree (ring), Sentinel's Eye Amulet.

## 7. More enemies (commits 8844e29, 1a0996f)
- Orc Captain (your lore's next rank): the taller, muscular orc with its own war axe; leads every
  5th wave, bigger and with longer reach.
- Lizardman (from your Meshy lore prompt: glossy black scales, black eyes, tail): human-sized, fast
  sword-style slashes with a serrated bone blade, screams when it notices you; every 4th wave is a
  Lizard-Men warband.
- Weapon files slimmed from ~7 MB to ~0.4 MB each (only the colour texture is used).

## 8. The Fallen - boss of the Commander/General waves (commit b0f5d23)
- From your lore: a 12 ft corrupted angel, long dark hair, sharp teeth, black feathered wings folded
  behind, jagged broken black armour with purple glints, and a broken greatsword with a winged guard.
- Leads every Commander and General wave (10th, 20th...) with an orc warband; stage 4 is all Fallen.
  Twice the size of the Warden, longer reach, 2x the race damage the game already gave the Fallen.
- Meshy's auto-rig bound the wings to the arms and thighs (they would have flapped and stretched with
  every swing); a new tool rebinds them to the torso so they ride the back. Sword audit: all 9 clips
  clear after small wrist corrections (enemy weapons now get those corrections like the Warden's).
- Phone: 60 fps, draw ~3.5 ms with the Fallen + 3 orcs + the Warden in full gear.
- Screenshots: C:/Users/camer/AppData/Local/Temp/claude/c--Users-camer-OneDrive-Desktop-Future-Foundries-Android-apps-Rifts/6e966ecf-5661-45fc-8ae6-4c814f8b3eda/scratchpad/docs/away-results/shots/fallen_concepts.jpg (concepts, I used the middle one),
  C:/Users/camer/AppData/Local/Temp/claude/c--Users-camer-OneDrive-Desktop-Future-Foundries-Android-apps-Rifts/6e966ecf-5661-45fc-8ae6-4c814f8b3eda/scratchpad/docs/away-results/shots/fallen_side_sheet.jpg (side-on test camera).
- Credits: 89 (2 concepts + blade image, 2 models, rig, 9 clips).

## 9. Warden polish - gear seams and specks (commits 7dd3582, e64b309)
- Found with a new audit that poses each gear piece with the Warden's clips and measures how far
  edges tear: the cuirass flanks had picked up arm weights (in A-pose the elbows hang at the waist)
  and Meshy had fused the elbows to the waist; the bracers had thigh weights (hands at the thighs).
  In swings those stretched into spikes up to a metre long.
- Fixed by a build step (stray weights dropped, the bridge cut, armpit seam smoothed): worst tear on
  the cuirass 0.80 -> 0.14 m (as clean as the body itself), bracers 1.0 -> 0.09 m.
- Removed 167 triangles of loose specks (flecks on the floor by his feet, a fleck at the hood, bridge
  fragments on the bracers).
- Phone: 60 fps, draw ~2.7 ms. Screenshots: docs/away-results/shots/warden_seams_before.jpg, docs/away-results/shots/warden_seams_after.jpg
  (close-up camera; the specks by his feet in the first frame are gone).

## 10. Normal maps (commit e20f94c)
- The character shader now applies normal maps; Meshy's maps are on the Warden's body and every
  gear piece. Plate edges, pauldron rims and straps get real relief from the light.
- Gear pieces used to load the same 2048px texture six times; identical textures are now shared
  (less GPU memory, draw time went down: ~1.9-2.4 ms, 60 fps).
- Honest note: the effect is subtle - his armour is near-black and the game's light is mostly
  ambient. See docs/away-results/shots/normal_maps_before_after.jpg (chest, before left / after right).

## 11. Parry works again (commit cc78428)
- The old parry could only trigger after the orc's blow had already landed. Now: when an enemy's
  swing is about to land, its gold lock-on ring flashes white - press attack then (last 0.35 s) and
  the Warden parries: no damage, the enemy staggers for 1.6 s, "Parried" pops up, +Luck XP.
- Mashing attack never parries (a press right after another is just a swing).
- Phone: 60 fps (draw ~3 ms). docs/away-results/shots/parry_sheet.jpg - test build that parried every swing.

## 12. Spell combo (commit d0c593e)
- Casting again while a cast plays now chains three different casts: (1) the quick off-hand flick,
  (2) a lunging two-handed push (x1.2 damage), (3) a finisher - he gathers low, rises with both arms
  high and releases (x1.6). After the finisher the next cast starts the combo over.
- Picked from 5 Meshy cast clips (15 credits), mirrored to his left hand like the first cast, and
  played a little faster than authored so the combo keeps pace with the sword.
- Checked: the sword in his right hand never passes through him in the new clips; the armour holds
  together (no tearing beyond the body's own). Phone: 60 fps; log showed cast 1 -> 2 -> 3 -> 1.
- docs/away-results/shots/spell_combo_clips.png (the 5 candidates as stick figures: I used rows 3 and 4),
  docs/away-results/shots/spell_combo_phone.jpg (on the phone - frames 1 and 3 are the lunging push).

## 13. Sythael, general of the Fallen (commit 7dd1789)
- Built from your own Meshy prompt for him (found in your task history; the image itself had expired):
  13 ft, refined and handsome rather than feral, a circlet, ornate majestic plate with silver filigree
  and feather-shaped pauldrons - still jagged and cracked with purple light - black wings folded
  behind. His own weapon: a corrupted angelic greatsword with a black-feather crossguard.
- Leads every General wave (20th, 40th...) with an orc warband; named "Sythael, General of the
  Fallen" (plain Fallen now show as "Fallen" instead of "Rift Invader").
- His wings spread wider than the Fallen's, past his arms - the wing tool now catches that too, so
  they ride his back instead of flapping with his arms. Sword audit clear (one wrist correction).
- Phone: 60 fps, draw ~3-4 ms. docs/away-results/shots/sythael_concepts.jpg (base Fallen, then two Sythael tries -
  I used the right one), docs/away-results/shots/sythael_phone.jpg (side-on test camera).
- Credits: 107 (concepts incl. a first pair that came out too close to the base Fallen, model, rig,
  9 clips, greatsword).

## 14. Second gear set: Vanguard (commit 901feb3)
- A full alternate set for the Warden: brushed steel breastplate and pauldrons, steel gauntlets,
  greaves and sabatons, and a long crimson hooded cloak. Made the same way as his Warden gear (same
  man, same pose, only the gear changed), cut into the same 6 equippable pieces, with normal maps.
- It's in your pack (Vanguard Crimson Cloak, Breastplate, Gauntlets L/R, Greaves, Sabatons) with
  icons - equip any piece and that slot switches; you can mix the two sets.
- Each set hides the body under it using its own coverage; each set's cloak has its own cloth sim.
- 16 new item icons: the 6 Vanguard pieces plus 10 for future gear (greatsword, kite shield,
  longbow, staff, mace, dagger, helm, ember ring, two potions).
- Phone: 60 fps, draw ~2.5-4 ms. docs/away-results/shots/vanguard_concepts.jpg (base, Warden set, two tries - I used
  the right one), docs/away-results/shots/vanguard_phone.jpg, docs/away-results/shots/vanguard_inventory.png, docs/away-results/shots/item_icons_2.png.
- Cleaner cuts (commit 76b5495): from behind, the steel backs had been cut in with the cloak and
  swung with it as grey shards. The fitting tool now tells cloak from armour by colour where they
  touch, and skirt panels between the thighs hang from the hips. Before/after:
  docs/away-results/shots/vanguard_cleaner_cuts.jpg (pairs: before, after). A little fraying remains at the cloak's
  shoulder edge. The Warden set is unchanged.
- Credits: 42 (2 concepts, the model, the icon sheet).

## 15. Where things stand
- Work order: 1 Warden, 2 orc, 3 battle, 4 more enemies (orc captain, lizardman, the Fallen,
  Sythael) are done; 6 skill web + HQ and 7 placeholder gear/skills/items are done.
- Waiting on you (see below): 5 more characters, balance, lighting, the story export.
- Next layer per the roadmap is terrain and biomes - I stopped there rather than start a new layer
  without you.
- Everything is merged to master and the normal build is on your phone. Meshy credits used this
  month: 675 (tools/meshy/credits_log.csv).

## Credits
Every Meshy task is logged in tools/meshy/credits_log.csv.

## Needs your decision
- **Story export**: I can't read your Claude Projects. A copy of the novel (or a character/world
  summary) in docs/story/ would let me match names, ranks and looks exactly instead of going from your
  Meshy prompts.
- **More characters**: are Rook, Selena and the Templars playable (switchable heroes / squad you
  control) or NPCs (HQ, missions, allies fighting beside you)? It changes how I build them.
- **Balance**: the test save's Warden is level 1 with low health; an orc hit is ~6% of health and a
  Commander Fallen kills him in seconds. Want me to tune enemy damage by wave, or the Warden's growth?
- **Lighting**: the game's light is flat (mostly ambient), which hides the new normal maps on the
  dark armour. Want a stronger key light / rim light on characters? It changes the overall look.

## Work queue, 2026-10-28 (all 60 fps on the phone, merged to master; your save checked unchanged)
- Rank benefits (33c5200): quartermaster stock improves with rank (Iron -> Adamantium grade), 5%/rank
  off, a locked preview of the next grade; Market discount from ranks in other orders (3% per step,
  max 40%); forge metals unlock by rank. HQ Rank station -> QUARTERMASTER.
- Spell tiers (fb4ce40): a distinct look per tier and more aura the higher it goes; shots/spell_tiers.jpg.
- Sentinel + Templar armour sets (040a158): shots/sentinel_templar_concepts.jpg, sentinel_templar_phone.jpg.
- Terrain, props, Frost Troll, Bog Lizardmen (db2d71a): shots/terrain_*.jpg, frost_troll_bog_lizard.jpg.
- Movesets (3d10853): greatsword, bare hands, bow; shots/moveset_*.jpg.
- Credits today: 493 (balance about 1,960; the terrain commit message says 255 - the real figure for
  terrain/props/enemies is 337, see tools/meshy/credits_log.csv).
