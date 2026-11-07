# Rifts: Weapon Build Order

> **Linked canon.** Tracked in the [Canon Register](https://claude.ai/artifact/AY2yoxtAwCtyiyuPbMgQkb). **Depends on:** `weapon_styles/` (the specs), `WEAPON_STYLES_GREATSWORD.md`, `BUILD_ORDER.md`. **Feeds:** the Rifts combat code and animation assets. **After any change, run:** *Canon check: I changed [what] in WEAPON_BUILD_ORDER.md. Check every linked doc in the Canon Register for conflicts with the book and the game, list them, and propose the downstream changes.* (or /canon-sync)
> Coder: if the code has to differ from the design docs, note it here and flag it, so the design docs get updated rather than drifting.

**Updated:** 7 Nov 2026. This is the order for building the weapons and their fighting styles. The specs are in `weapon_styles/00_README.md` (shared pipeline, sockets, events) and one doc per weapon.

## Where it fits in the main build order

Weapons are part of **step 4 (combat systems)** in `BUILD_ORDER.md`, and they lean on the steps around it:

- **Step 2 first.** Animation events (`hit_open`, `cancel_open`, `release` and so on) must feed the new `Simulation`, not `Renderer.cpp`. A server will need to read hit windows without drawing anything.
- **Step 3 helps.** Area attacks (the montante cycle, spins, slams) only matter with several monsters on screen.
- **Step 5 overlaps.** Casting weapons (focus gauntlets, the caster's staff) and the style-to-order tags hook into orders and order variants.

## The rule behind the order

**Each weapon adds exactly one new piece of tech, and reuses everything before it.** So the early weapons are the ones that prove the hard systems, and the later ones are mostly animation work on top of systems that already exist.

## The order

| Step | What | New tech it proves | Why it's here |
|---|---|---|---|
| W0 | **Groundwork.** `WeaponType` and `FightingStyle` enums; equipping a weapon to `HAND_R` / `HAND_L`; the animation event reader; socket and off-hand IK setup; the clip naming scheme. Rig one character in Meshy and check the hands. | The whole pipeline end to end | Nothing else can be tested without it. Do it with one test clip before animating anything properly |
| W1 | **Shared clips** (draw, sheathe, idle, walk, run, dodge, hit reactions, death) **and the greatsword**, starting with the montante, then the zweihänder, then the spadone | Combo chaining and cancel windows, held loops (`mt_cycle`), area hits, armor windows, knockback, grip switching (half-sword), parry windows | The greatsword alone covers most of the melee systems. Once it works, most other melee weapons are new animations on the same code |
| W2 | **Sword and shield** | Blocking, an off-hand item on `shield_arm`, block-while-attacking, the ally-adjacent bonus (shield wall) | Every melee weapon after this assumes blocking works. Also gives Rook's defender kit early |
| W3 | **Bow** | Projectiles (`release`), hold-to-charge (`draw_full`), aiming while moving, ammo from the `quiver` | The first ranged weapon. Meshy has the most library clips for it, so it's quick, and every thrown weapon after it reuses the projectile code |
| W4 | **Spear** | Long reach and hand sliding along the shaft, plus throwing (reuses W3) | Nate's weapon. Proves reach and sliding-grip IK, which the staff and pollaxe reuse |
| W5 | **Longsword** | Grapples and disarms: paired animations between player and enemy (`grab`, `throw`) | Adam's weapon. Reuses grip switch (W1) and parries (W1). Grapples are the hard new part, so they get their own step |
| W6 | **Twin blades and daggers** | Dual wield: a second weapon on `grip_off_weapon`, both hands attacking | Selena's blades and Hermes's daggers. Daggers also reuse throwing (W3) and grapples (W5) |
| W7 | **Fist weapons and staff** | Casting from a weapon (`cast`), charge-level glow on gauntlet crystals and staff heads | Ties weapons into magic and the orders (main step 5). Richard's and Selena's gauntlets, and the Adept caster's staff |
| W8 | **Axes, maces and hammers** | Hooking with a weapon (reuses `grab`), stun on hit, bonus against high-defence enemies | Mostly reuse: heavy swings from W1, shields from W2, hooks from W5. Also what the big enemies (the orc's mace) need |
| W9 | **Katana and chakram** | The scabbard as its own animated object (iai draw-cut), and a returning projectile (`catch`) | The most specialised mechanics, saved for last. Kusanagi and Selena's Sudarshana Chakra |

## The shape of it

- **W0 to W3 are the core.** After them, the game has heavy melee, blocking and ranged combat, which is enough for a real playtest.
- **W4 to W6 bring in the canon characters' weapons** (Nate, Adam, Selena, Hermes), which matters once canon characters cross over.
- **W7 is the bridge to magic.** It can move earlier if the orders work (main step 5) starts before the melee weapons are done.
- **W8 and W9 are mostly content.** Little new code, lots of animation. They can be shared out to other animators in parallel.

## Allowed swaps

- **W3 and W4 can trade** if Nate's spear is wanted sooner for the story. The spear's throw then waits for W3's projectile code.
- **Enemies can jump the queue.** If an enemy type needs a weapon early (for example a mace-wielding brute in Act 1), build just its clips from W8 ahead of time. The shared code is already there after W2.

## Done means

For each step, a weapon is done when:

- [ ] Every clip in its doc exists, named exactly, 30 fps, with its events.
- [ ] The events drive the `Simulation` (hits, cancels, blocks, releases), not just the visuals.
- [ ] It's playable against several monsters at once at the Stage 1 target (60 fps).
- [ ] Sprite sheets are rendered, if the game is still using 2D sprites.
- [ ] Anything that couldn't be built as specced is noted in the weapon's doc.

## Build notes (7 Nov 2026)

What's built, and where the code differs from the docs.

**Main step 2 first.** The rules now run in `Simulation` (`app/src/main/cpp/Simulation.h/.cpp`), with no drawing:
movement, moves, enemies and their AI, strikes, damage, projectiles, spawning, death and the story's events. Clip
events (`hit_open`, `cancel_open`, `block_open`, ...) are read there, and the blade's hit trace is posed from the
skeleton there, not from the drawn sword. **Flag:** story pacing (`updateStory`) and the camp still sit on the
drawing side, because they pose their people as they go; they move next. For now `Renderer` derives from
`Simulation` rather than owning one.

**W0 (groundwork): done.**
- **Weapon kinds.** The weapons are `WeaponKind`, not `WeaponType`. **Flag:** the code already used `WeaponType`
  for the skill-tree categories (one-handed, two-handed, ranged), and saves store it. Each kind belongs to one of
  those categories.
- **Styles.** Each weapon kind has its own fighting style per character, saved as `|wstyle`.
- **Event reader.** Each clip's events live in the glTF animation's `extras`, and `SkeletalModel::clipEvents`
  reads them.
- **Off-hand IK is baked into the clips.** It's solved offline by the clip tools in `tools/warden/`, not at runtime.
  A grip change in the docs' sense is a different hand target in the clip, not an IK swap in the engine.
- **Naming.** Every clip follows `<weapon>_<style>_<move>`; the greatsword's were renamed `gs_mt_`, `gs_zw_`,
  `gs_sp_`.

**W1 (greatsword): done.** See `WEAPON_STYLES_GREATSWORD.md`'s build notes.

**W2 (sword and shield): done.**
- **Clips.** All 29 clips from `02_SWORD_AND_SHIELD.md` (`tools/warden/ss_styles.py`).
- **Choosing a style.** The style is the shield carried: buckler, scutum or round shield. New characters get all
  three.
- **Blocking.** Holding ATK raises the shield. A blocked blow from the front loses 50% (buckler), 85% (scutum) or
  70% (round shield) of its damage, and costs stamina. With the scutum, holding the shield up and pushing the
  stick advances behind it.
- **Attacks that keep the shield up.** The wall's stab and boss punch carry `block_open`, so the shield stays up
  through them.
- **Counters.** A parry is answered with the style's counter: the buckler's bind and strike, the boss punch, or the
  round shield's combo.
- **The ally bonus.** The shield wall takes +10% block and deals +15% damage with an ally within 3 m (the story's
  people for now; co-op players later).
- **Flag: the shields are held in the hand.** The buckler, scutum and Viking round shield are all centre-gripped,
  so they're held in the left hand on their grip, not strapped to a `shield_arm` socket.
- **The defender clips have no button yet.** The "shield alone" clips (raise, bash, cover ally, hold ward) are
  built, and raise is the block, but nothing triggers bash, cover ally or hold ward. They wait for Rook's
  defender kit and co-op allies.

**W3 (bow): done.**
- **Clips.** All 27 clips from `12_BOW.md` (`tools/warden/bow_styles.py`). The bow is held in the left hand, and the
  drawing hand is solved onto the string.
- **Styles, from the pause menu:**
  - **Horse-archer.** A tap is a quick shot; while running it becomes a shot on the run, and while moving away from
    the target a shot behind. Holding fires three rapid arrows.
  - **Longbow.** A tap is a volley that lands on everyone within 2.5 m of the target. Holding draws, freezes at
    `draw_full`, and charges up to 1.8× while held. Letting go looses the arrow.
  - **Kyudo.** A tap is the full eight-stage shot. Holding raises and draws, and a full charge is a 2.2× critical.
- **Aiming while moving.** At full draw you can walk (at half speed, `bow_aim_walk`) and stay aimed at the target.
- **Close range.** An enemy inside 1.3 m gets a bow bash.
- **The quiver** holds 24 arrows and refills out of a fight.
- **The string.** longbow.glb's modelled string was removed. The game draws the string itself, from the tips to the
  drawing hand while an arrow is nocked (`Renderer::drawBowString`), and draws the nocked arrow (arrow.glb).
- **Flag: no Meshy archery clips were added.** Its "Run and Shoot", "Walk Backward While Shooting" and the rest
  would need a new rig (5 credits) and paid animations. The bow clips were authored instead, over the legs of clips
  the body already had.
- **The stake has no effect yet.** `bow_long_stake` is built and marks a `stake` event, but planting a stake does
  nothing in game: there are no charge attacks to stop.

**W4 (spear): done.**
- **Clips.** All 26 clips from `03_SPEAR.md` (`tools/warden/spr_styles.py`).
- **The model.** spear.glb is converted by `pole_convention.py`: 2.2 m long, with the rear grip 35 cm from the butt.
- **The sliding grip.** The front hand's place on the shaft is keyed, so on a thrust the shaft slides through it.
- **Styles, from the pause menu:**
  - **Qiang:** thrust, lan-na-zha (with a parry window), then a sweep that knocks back. Holding spins to clear the
    ground.
  - **Fiore:** holding changes between the high and low guard. Taps are the overhead thrust, cover-and-thrust,
    then the butt strike.
  - **Spear and shield:** this style needs a shield on. Taps stab over the shield and hook-and-stab, and holding
    raises the shield (W2's block).
- **Reach.** The traced blade reaches with the shaft on its own. The fallback strike zone reaches 1.8× further.
- **Throwing.** A tap at a target more than 5 m away throws the spear (a projectile at 1.4× damage).
- **The vault.** ROL vaults (`spr_vault`).
- **Flag: a thrown spear isn't lost.** It's back in hand after the throw clip; there's nothing to fetch.
- **Flag: the vault is a forward leap.** It's built on the roll's travel, so it doesn't clear a set gap.

**W5 (longsword): done.**
- **Clips.** All 29 clips from `01_LONGSWORD.md` (`tools/warden/ls_styles.py`).
- **The model.** longsword.glb is 1.2 m (`weapon_convention.py` then `shrink_tex.py`).
- **Liechtenauer.** Taps chain the master cuts, and each hit chained without a gap adds 10% damage, up to 30%.
  Holding plays the Zornhau-Zwerchhau-thrust combo. A parry is answered with the Krumphau, which disarms.
- **Fiore.** Taps are the fendente, the boar's-tooth thrust, then the pommel strike that grabs and throws. Holding
  shifts to posta di finestra. A parry is answered with the cross and disarm.
- **Armoured half-sword.** It's a grip mode, like the zweihänder's: holding switches grip. On the half-sword, a
  thrust, the Mordhau (the crossguard as a hammer, knocking back) and the lever throw. Its blows find the gaps in
  armour, so at least 80% lands, whatever the defence.
- **Flag: grapples aren't truly paired animations.** The enemies' rigs have no matching clips. At `grab` the engaged
  enemy is pulled in front of you and held reeling; at `throw` it's hurled away and stunned for 2 s. On the phone,
  the throw played but no grab was logged, because the enemy wasn't within 3 m at the grab moment.
- **Flag: posta di finestra is only a transition.** It's played as a short clip and has no idle of its own; the
  doc lists no finestra idle.

**W6 (twin blades and daggers): done.**
- **Clips.** All 20 twin-blade clips (`05_TWIN_BLADES.md`) and all 22 dagger clips (`06_DAGGERS.md`), from
  `tools/warden/tb_dg_styles.py`. The left hand's weapon is keyed on its own, like the shield.
- **Dual wield.** The second blade is drawn at the left hand (on its own socket, crossed on the back while put
  away: `TbBack` and `TbBackL`). It has its own hit trace, so both blades strike what they pass through. The double
  weave uses the sword model in both hands; long and short uses a sword and a dagger.
- **The model.** dagger.glb (0.38 m) comes from Meshy. dagger_rev.glb is the same knife turned round for the
  reverse grip, so the blade leaves the fist on the little finger's side.
- **Double weave.** Taps: the scissor, twice, then the lunge. Holding keeps the weave going (it costs stamina each
  pass); letting go ends it with the spinning cut. A parry is answered with the spin.
- **Long and short.** Taps: the thrust, the close stab with the dagger, then the trap (grab and disarm). Holding
  traps. A parry is answered with the parry-strike: the dagger opens a parry window (`parry_open`..`parry_close`)
  that turns aside a blow from the front, and the sword strikes in the same beat.
- **Reverse grip.** Taps: the four-slash combo, the hook (grabs), the downward stab. Holding is the backstab: you
  come round behind the engaged enemy and the stab does double damage.
- **Dagger locks.** Taps: the arm break, the catch-and-disarm, the throw. Each opens with a parry window and a
  grab. A parry is answered with the catch-and-disarm.
- **Thrown knives.** 8 knives on the belt. Taps throw one, the third a fan of three (12 degrees apart). Holding
  draws three more from the belt. Out of a fight they're picked up again, one each half second.
- **Flag: one dagger, not a pair.** `06_DAGGERS.md` lists a `grip_off_weapon` socket for a second dagger, but all
  its clips describe the off hand as free (checking, catching). The item is a single Fighting Knife, and the off
  hand is empty.
- **Flag: Selena's fire through the blades** (the damage-over-time add-on) waits for the orders' magic (W7, main
  step 5).
- **Saves.** Saves from before this get the twin blades, the knife, and any of the W2-W5 samples they missed
  (gear version 5).

**W7 (fist weapons and staff): done.**
- **Clips.** All 24 fist clips (`07_FIST_WEAPONS.md`, `tools/warden/fst_styles.py`) and all 25 staff clips
  (`11_STAFF.md`, `tools/warden/stf_styles.py`). Each fist is keyed like a held item (the grip in the middle of the
  fist, the thumb's axis, the way the knuckles face).
- **The gauntlets.** The Meshy cestus and focus gauntlet are fitted onto the bare hands and skinned like gloves
  (`tools/warden/glove_fit.py`: each vertex copies the nearest hand vertex's weights). The focus gauntlet's fingers
  follow the hand's finger joints; the cestus is rigid on the hand, sized to the closed fist. One right-hand model
  serves both hands (the fit mirrors it), for both bodies: `fst_cestus_*.glb`, `fst_focus_*.glb`.
- **The `cast` event.** A weapon casts your first equipped spell if you can (its mana, its element), or raw force
  for 6 mana with no spell. The focus gauntlets' crystals and the caster's staff head glow with the mana you hold
  (brighter above 40% and 80%).
- **Held casts.** The focus gauntlets' charged cast and the staff's channel stop at `draw_full` while ATK is held,
  and the charge grows to double at 1.5 s; let go and the cast goes on.
- **Caestus boxing.** Taps: jab, cross, overhand (armour, knockback). Holding slams the ground: a shockwave on
  everyone within 2.8 m. A parry is answered with the cross.
- **Pankration.** Taps: punch-punch-kick, the clinch (grab), the hip throw. Holding knees from the clinch. A parry
  is answered with the ground pound.
- **Focus gauntlets.** Taps: cast, cast, a palm strike with a burst of magic on whoever it hits. Holding charges a
  cast. A parry raises the ward, which takes 70% of a blow from the front.
- **Quarterstaff.** Taps: overhead, the back end, the thrust (knockback). Holding takes a blow on the haft (70%).
- **Bojutsu.** Taps: the three-hit combo, the sweep (knockback), the vault. Holding keeps the staff spinning
  (stamina each pass); letting go ends in the sweep.
- **Caster's staff.** Taps: cast, cast, the push (knockback). Holding channels a charged cast. A parry strikes the
  butt on the ground: an area spell 3 m across.
- **Flag: the hands sit closer on the staff than the doc's "a third apart".** A third of the 1.85 m staff is 0.6 m,
  out of the arms' reach in most poses; the quarterstaff uses 0.42 m and the bo 0.25-0.35 m.
- **Flag: the bo spin's parry is a full parry window** (it turns aside melee blows too); projectiles aren't
  deflected yet.
- **Flag: no paired animations for grapples** (as in W5): the clinch pulls the enemy in, the hip throw hurls it.
- **Debug.** `--ez gauntlet true` starts horde mode (endless waves) to test on.

**W8 (axes, maces and hammers): done.**
- **Clips.** All 23 axe clips (`09_AXES.md`, `tools/warden/ax_styles.py`) and all 24 mace and hammer clips
  (`10_MACES_AND_HAMMERS.md`, `tools/warden/mh_styles.py`).
- **Models.** dane_axe.glb (1.6 m), pollaxe.glb (1.8 m) and great_hammer.glb (1.4 m) via `pole_convention.py`;
  bearded_axe.glb (0.71 m, turned so its bit faces the edge direction) and mace.glb (0.65 m) via
  `weapon_convention.py --axe`.
- **Items.** Dane Axe, Bearded Axe, Flanged Mace, Pollaxe, Great Hammer (older saves get them: gear version 7).
- **Dane axe.** Taps: two diagonals, the overhead (armour, knockback, the hands sliding to the haft's end), the spin.
  Holding hooks with the beard and pulls (grab). A parry is answered with the haft jab.
- **Bearded axe and shield.** Taps: chop, chop-shield punch-chop, hook-and-chop. Holding hooks the shield aside
  (grab). With a shield equipped it's on the left arm, as in sword and shield.
- **Thrown axe.** Three on the belt (back after a fight). Taps throw; the third throws on the run.
- **Mace and shield.** Taps: strike, backhand, the stun blow (stuns for 2 s).
- **Pollaxe.** Taps: top-spike thrust, hammer (armour, knockback), hook (grab). Holding blocks on the haft (70%).
  A parry is answered with the butt jab.
- **Great hammer.** Taps: the huge swing, the slam (a shockwave round the blow), the spin. All with armour.
- **Blunt weapons** (mace, pollaxe, great hammer): at least 70% of a blow lands through any armour, and each hit
  staggers the engaged enemy for 0.5 s.
- **Flag: the weapon picks the style, not the picker.** A Dane Axe always fights as the Dane axe; a Bearded Axe
  fights with the shield or thrown (the pause menu's choice). Each mace and hammer is its own style.
- **Flag: the shared clips carry the weapon in the right hand alone** (the two-handed ones on the shoulder), so one
  set serves the one- and two-handed weapons.
- **Thrown axes and knives fly as themselves** (fixed 8 Nov): the bearded axe and the knife tumble end over end, and a
  thrown spear flies point first (`Renderer::drawThrownWeapons`).
- **The great hammer is a maul** (fixed 8 Nov): `tools/warden/maul.py` cuts the claw off Meshy's war hammer, mirrors
  the striking face across the haft and enlarges the head (x1.5 thick and tall, x1.3 long).

**W9 (katana and chakram): done.** All 21 katana clips (`04_KATANA.md`, `tools/warden/kat_styles.py`) and all 19
chakram clips (`08_CHAKRAM.md`, `tools/warden/chk_styles.py`).
- **The scabbard is its own object.** saya.glb is made from the katana's blade (`tools/warden/saya.py`: pushed
  out a few millimetres, black lacquer), so it follows the blade's curve. It sits on the left hip (`KatSaya`, the
  sheathed sword on `KatHipL`), and in the iai clips it's the left hand's item: the hand takes its mouth, pulls it
  back as the right hand draws, and holds it for the return. Those clips begin and end with it at its hip rest, so
  it passes between hand and hip without a jump.
- **The model.** katana.glb (1.0 m, `weapon_convention.py`, turned so the edge is the curve's outer side).
- **Iaijutsu.** The sword stays in the scabbard in a fight. Sheathed: tap to draw and cut in one motion
  (`unsheathe` at the draw); hold to wait in the ready stance, the charge building to double at 1.5 s, and let go
  to draw-cut with it. Drawn: tap for the finishing cut; hold (or the combo's third tap) to flick the blade, which
  flows into the slow return (`sheathe`). A parry while drawn sheathes; while sheathed it draw-cuts.
- **Kenjutsu.** Taps: kesa-giri, kiri-age, the thrust. Holding rises to jodan. A parry is answered with the
  three-cut combo.
- **Chakram (Nihang).** Two rings. A throw curves in, strikes the engaged enemy, then bounces to the nearest
  enemy it hasn't struck (up to three in all, each bounce 10% harder) and comes back; the catch plays when it
  returns. The double throws both, curving opposite ways. Holding spins a ring up on the finger, charging it.
  Rings out of a fight come home. In flight a ring is a spinning steel ring of particles.
- **Chakram (held).** Taps: three spinning slashes, a close throw. Holding catches a blade in the ring (a parry).
- **The iai's sheathe is vulnerable** (fixed 8 Nov): a blow that lands during `kat_iai_noto` deals 1.5x
  (`kNotoVulnerable`), logged as "caught sheathing".
- **Flag: jodan is only a transition** (as Fiore's finestra): the doc has no jodan idle, so the stance returns to
  chudan.
- **Flag: the chakram is a one-handed weapon** (its skill is One-Handed), so the held style uses the blade trace
  and the throws need no bow.

**Checks before merging (7 Nov 2026).** The full Act 1 run on the phone (all 11 stages to the end dialog), the
prologue, and every style of every weapon on both bodies, with no crashes. Fixes from them:
- A move with no blow of its own (a clinch, a guard change) now lets the combo go on at its `cancel_open`; before,
  pankration's clinch could never chain into the hip throw.
- The caster's ground cast no longer also sets off the caestus slam's physical shockwave.
- Debug builds: `--ez tough true` (enemies 8x health, the player unhurt) and `--ez awaken true` (fire magic), to
  reach moves in a test before the enemy dies.

**Fixes after the merge (8 Nov 2026).**
- **The spear throw had never fired.** Clips a tap plays in place of the moveset's own (`spr_throw`, the horse
  archer's `bow_horse_run_shot` and `bow_horse_back_shot`) weren't counted as attack clips, so their `release`
  never ran. They are now (`isAttackClip`); the spear throw is tested on the phone.
- **Every weapon after the bow could bash with it and throw like a spear.** The checks were `set >= BOW_HORSE_SET`
  and `set >= SPR_QIANG_SET`, written when those were the last movesets. Each is now bounded to its own weapon.
- **Out of throwing axes, taps chop** with the axe in hand, rather than miming a throw.
- **Old saves:** both of the phone's saves (gear version 4) were run through the real load (`--ez savecheck true`,
  read-only): every weapon added since arrives with the right kind.
- Debug aids: `--ez savecheck true`, `--ef camzoom 0.3` (camera drawn in), `--es stick "0,-1"` (the stick held).

**Models.**
- **From Meshy (13):** scutum, round shield, cestus, focus gauntlet, spear, longsword, katana, dagger, Dane axe,
  bearded axe, mace, war hammer and pollaxe, made from three concept sheets (222 credits).
- **Scripted (3):** the buckler, chakram and staff are simple shapes, built in Blender by
  `tools/warden/simple_props.py`.
- The war hammer came out as a claw hammer; `maul.py` reshapes it (see W8).

