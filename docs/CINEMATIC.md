# Cinematic combat

Cameron (21 Nov 2026): "our animations stick to real life, they are not cinematic. We need cinematic animations
like Solo Leveling's game or Final Fantasy that catch the eye."

The clips stay true to fencing (the style scripts in tools/warden). The look comes from layers on top of them.

## A. The cinematic layer: built, greatsword, short sword and twin blades

These clips are covered: `gs_`, `mt_`, `zw_`, `sp_`, `ss_` and `tb_` (`Simulation::cineClip`). Other weapons are unchanged.

- **Timing** (`Simulation::cineWarp`). The pose is drawn at a warped clip time. The clip's own time is untouched, so events, parries, chains and damage keep their times.
  - **Wind-up** (0 to the first `hit_open`): 62% of the way to the chamber in the first 45%, a held breath to 74% at 85%, then the snap into the cut.
    - The effect fades out when the wind-up is shorter than 0.37 s, and is gone below 0.12 s (chained cuts).
  - **Hit window** (`hit_open`..last `hit_close`): unchanged.
  - **Follow-through**: 55% of the recovery in its first 22%, then a slow settle.
  - **Fixed points**: the clip's start, the hit window and the clip's end. The blade trace, root motion and crossfades use the same warp, so the blade still hits what it's seen to hit.
- **Hit freeze.** The world runs at 3% speed for 65 ms, or 110 ms on a knockback blow.
  - It happens once per blow, however many enemies the blow cuts through.
  - The camera's jolt runs in real time.
- **Slow motion.** The last enemy falls at 30% speed for 0.7 s, easing back to full speed. A heavy blow's kill gets 0.25 s.
- **Camera.** A shake that dies away (strength squared) and a punch in toward the player of up to 9%.
- **Slash.**
  - On each blow: a crescent of light across it, a ring bursting out and a short flash (`SpellFx::slashCrescent`).
  - The blade trails last 0.3 s (0.24 before). They are brighter, and their hot edge runs past the tip.
  - The twin blades' left blade leaves its own trail.
- **Debug:** `am broadcast -a com.example.rifts.DEBUG --ez cine false` turns all of this off to compare.

## Next

- **B, enemy reactions:** built 26 Nov 2026 (below).
- **C, cinematic skills:** built 26 Nov 2026 for One- and Two-Handed (below): five per weapon tree, opened at level 5 of each rank. Ranged and Shield built the same day. Still to come: a bigger trunk twist and lunges in the combos.
- **D, skill and ultimate moments:** built 26 Nov 2026 for the ultimates (below).

## B. Enemy reactions: built (26 Nov 2026)

Every blow that lands now moves the enemy's whole body, on top of its "hit" clip (`Simulation::Reaction`,
`blowTier`, `startReaction`, `stepReaction`; drawn by `Renderer::beginReaction`). The body and everything it
holds (weapon, shield, bow, carbine) are tipped and lifted together; shadows follow.

| Reaction | When | What it does |
|---|---|---|
| Flinch | a light blow | tips 6-8 degrees away from the blow and springs back (0.5 s) |
| Stagger | a combo's last cut, a held or extra move, any blow from a mace, hammer or heavy weapon, a parry | rocks back about 15 degrees, holds off balance, sways back up (1 s); its swing is cut off and it can't act |
| Knockback | a blow marked `knockback` from a light or one-handed weapon (sword and shield, longsword, fists, bow) | driven back about 1.5 m, leaning about 24 degrees, dust kicked off its skidding feet (1.15 s) |
| Launch | a marked blow from a heavy weapon (greatsword, axe, mace and hammer, spear, staff) | thrown about 0.9 m up and 2 m back, tumbling over; it hangs at the top, slams down (shock ring along the ground, stones, a dust wall, the body thud, a small camera shake), bounces, lies a moment and springs back up (about 2.3 s) |

- **Direction.** The push is away from the player, bent 30% the way the blade travelled.
- **Weight.** A captain or worse, a troll or a story boss is one step harder to move (a launch becomes a knockback, and
  so on); a general only ever flinches; an Unstoppable enemy doesn't react at all. A blow taken on a shield or guard
  only flinches.
- **Poise.** After a stagger or worse, for 1.6 s, a light blow can't stagger it again and a heavy blow can't launch it
  again (it's knocked back instead), so nothing can be locked down.
- **Juggle.** A blow on an enemy in the air keeps it up.
- **Wolves** roll onto their side when launched instead of going over backwards.
- **Killing blows.** A body knocked back or thrown still flies and slams down; the tilt gives way to its death clip.
- **Sound.** `sfx_body_thud` (three takes, `battle_sfx.py`): a deep driven thump, a slap, gear rattling, dirt.

Checked on the phone in Horde mode: staggers from the longsword's finishers and parries, the caestus's cross and
ground slam knocking orcs back, the Dane Axe's heavy launching them (about 1 s in the air) and the slam. Not yet:
the skid dust is hard to see in the dark arena; a get-up clip (it springs up by turning about its feet).

## C. Cinematic skills (26 Nov 2026)

Cameron (26 Nov 2026): the cinematic moves map onto the weapon skills. Each weapon tree (One-Handed, Two-Handed,
Ranged, Shield) opens one cinematic skill per rank, 5 levels into the rank: Recruit 5 opens the first, Fighter 5 the
second, up to the Grandmaster's ultimate. The first of each tree strikes from the attack button when the moment is
right; the rest go on the skill buttons (S1-S4, beside the spells) and fire when pressed. Every weapon of a tree does
the same skill in its own clips (moves without hit markers, like the starter sword's, use their impact moment). The
table is `CinematicSkills.h`; `Simulation::startShowpiece` (attack button), `startCinematic` and `stepShowpiece` play
them. A skill needs a weapon of its own tree in hand. The collar blocks magic, not these.

| Tree | Rank | Skill | Button | What it does |
|---|---|---|---|---|
| One-Handed | Recruit 5 | Dash-Strike | attack | a first cut with the foe 3.5-9 m off: you blur across the gap (about 22 m/s, streaks and dust) into the cut. 1.5 s |
| | Fighter 5 | Rising Slash | skill | in to the foe, a cut that throws it up; you spring up after it (1.5 m), keep with it and cut again in the air (a juggle), then drop. 6 s, 20 stamina |
| | Warrior 5 | Whirlwind | skill | the cut freezes at full stretch while you spin twice; every half turn sweeps everyone within 2.7 m. 9 s, 30 stamina |
| | Master 5 | Blade Storm | skill | you flash to the nearest foe not yet cut, up to five, cutting each as you arrive. 14 s, 40 stamina |
| | Grandmaster 5 | Severing Moon | skill | ultimate (D): the cut-in, then you flash through every foe within 9 m (up to eight, 0.08 s each) and back to where you stood; a held breath, then every cut lands at once (3x damage, all thrown). 45 s, 50 stamina |
| Two-Handed | Recruit 5 | Leaping Slam | attack (held) | among two or more foes, or one 3-8 m off: you leap (1.2 m and up), land as the blow opens, the ground bursts, everyone within 3 m takes a heavy blow (launched). 4 s |
| | Fighter 5 | Earthsplitter | skill | the overhead blow splits the ground ahead: a burst every 50 ms, a metre further each, 7 m, launching everyone on the line. 8 s, 25 stamina |
| | Warrior 5 | Cyclone | skill | the heavy move held at full stretch, three turns, 3.3 m, each sweep a knockback. 10 s, 35 stamina |
| | Master 5 | Meteor Drop | skill | a leap of 3 m and more onto a foe up to 12 m off, the clip slowed while you soar; a 2.4 burst and a launch within 4.5 m. 16 s, 45 stamina |
| | Grandmaster 5 | Worldbreaker | skill | ultimate (D): the cut-in, then a 5 m leap onto the foe (the clip at 45%), and the ground breaks in three rings, 2.5, 4.5 and 6.5 m out, 0.12 s apart (2.5x damage, all thrown). 45 s, 50 stamina |
| Ranged | Recruit 5 | Piercing Shot | attack | a bow shot at a foe 5 m or more off flies on 16 m through everyone in its line (1.6x, knocked back), drawn as an arrow. 2.5 s |
| | Fighter 5 | Arrow Rain | skill | fourteen arrows out of the sky on the foe and everyone within 2.5 m, staggering. 8 s, 25 stamina |
| | Warrior 5 | Vault Shot | skill | a 4 m flip back out of reach; at its top, three piercing arrows in a fan (knockback). 9 s, 30 stamina |
| | Master 5 | Hail of Arrows | skill | ten piercing shots in a second, turning from foe to foe; the last knocks back. 14 s, 40 stamina |
| | Grandmaster 5 | Starfall | skill | ultimate: the cut-in, one arrow into the sky, then thirty come down across 6 m round the foe (1.5x, all thrown). 45 s, 50 stamina |
| Shield (a shield on the arm, any weapon) | Recruit 5 | Shield Charge | attack | a press with a foe 3-9 m off (a shield bearer's Dash-Strike; holding attack raises the shield): a charge at 15 m/s bowling over everyone in the way (knockback). 3 s |
| | Fighter 5 | Bulwark Slam | skill | the rim driven into the ground ahead: everyone within about 3 m in front knocked back. 8 s, 25 stamina |
| | Warrior 5 | Shield Toss | skill | the shield thrown spinning (the chakram's flight, drawn as the shield): up to four foes in turn, each staggered, and back to the arm. 10 s, 30 stamina |
| | Master 5 | Aegis Break | skill | braced and untouchable for 0.7 s, then a burst: everything within 4 m thrown (2x). 14 s, 40 stamina |
| | Grandmaster 5 | Unbroken Rampart | skill | ultimate: the cut-in, then untouchable (3.5 s), three drives of 2.5 m behind the shield, each a line of bursts 6 m ahead, the last throwing them. 45 s, 50 stamina |

- **The skill tree.** A weapon rank's card names its cinematic skill and when it opens; once learned, a skill-button
  skill can be put on S1-S4 from the card's slot buttons (or the inventory's spell bar, where it shows with the spells).
- **Rules shared with B.** A skill's blows use the reactions: `forceTier_` makes Rising Slash, Earthsplitter and Meteor
  Drop throw what they hit, and Cyclone knock it back. Big enemies still resist one step.
- **Test kit:** `--ez cineskills true` raises the One- and Two-Handed ranks 1-4 to level 5 and slots the skills the
  weapon in hand can use.

Checked on the phone: Earthsplitter, Cyclone and Meteor Drop with the longsword; Rising Slash, Whirlwind and Blade
Storm with the twin blades and the starter sword; the dash and the slam as before. Polish the same evening: Blade
Storm passes through each foe and out the far side (it read as short steps in a crowd); skill arrows leave a streak
so they read on a phone; the thrown shield shows as itself, not a blur; the HUD's skill buttons follow their slots
twice a second, and under the story's collar a cinematic skill keeps its slot (the collar blanks only the spells:
it takes magic, not swordplay). Still: shields block the Whirlwind's sweeps from the front.

## D. The ultimates' cut-in (26 Nov 2026)

**Since 29 Nov 2026 kills charge every ultimate, and all of them reach further: see [ULTIMATES.md](ULTIMATES.md). It
replaces the cooldowns, stamina costs, once-a-battle limit and weapon ranges given here, and `staffNova` (section K).**

An ultimate (each tree's Grandmaster 5 skill) opens with a cut-in before its move:

- **The world holds** for 0.9 s (4% speed, `cutIn_`), the player caught in the move's wind-up.
- **The camera comes in close** from the side and a little ahead (`cutInShot_`, 1.25 s with the ease out), on whichever
  side of the player has fewer foes (`pickCutSide`); a foe standing between the camera and the player isn't drawn
  meanwhile (`Renderer::cutInHides`). From the front, the foes in front blocked the shot.
- **The weapon burns**: light gathers at the blade's tip and base.
- **The screen flashes and the skill's name sweeps across** on the gold plaque, tilted, low on the screen (`CutIn.kt`,
  queued by `Simulation::cineCue`; a name shows the banner, "!" just a flash). The landing flashes again.

Ranged and Shield (26 Nov 2026, the same day): skill arrows are projectiles drawn as arrows (`skillArrow`), a piercing
one striking everyone it passes once each; a skill's own blows go through `hitFoe` with the reaction they force.
`aegis_` keeps the player from being hurt. Checked on the phone with the Hunter's Longbow (all five) and the starter
sword with the Round Shield (all five); Arrow Rain's falling arrows are thin on the phone screen, and the thrown
shield shows mostly as its trail.

Checked on the phone: Severing Moon with the twin blades (four orcs thrown at once) and Worldbreaker with the
longsword (three rings, three orcs thrown), and the cut-in's shot. Not yet: cut-ins for the other skills (only the
ultimates have them).

## E. The whole body in the cut: built for the greatsword's frozen-stance moves

Cameron (22 Nov 2026), after the first play of the prologue: "while the swings are flashy the body does not move
with them. Please look at games like Skyrim and Final Fantasy: swinging a sword involves moving the whole body."

**The cause.** Some greatsword moves took their legs from a source clip that stands still:
- the montante's talho, revés, altibaxo and figure-eight stood on `Idle_02`, upright, knees straight;
- the zweihänder's half-sword thrust and pommel strike, and the spadone's thrust and feint, held a stance frame.

Only the arms and a little spine twist moved.

**The fix** (`gs_styles.py`, `body=` on a clip, laid over the source pose before the arms are solved):
- **Hips first.** The hips turn half the keyed trunk twist, 0.06 s ahead of the shoulders. The spine carries the rest,
  so the shoulders turn about 1.25 times as far as before, and the blade's keys turn with them.
- **Weight.** The body coils back and down a little before the blow. It then sinks (10-12 cm) and drives forward
  (13-18 cm) through the blow, leaning into it, and comes back up after.
- **Footwork.** The lead foot steps in before the blow (24-34 cm), and its weight stays over it. It steps back out by
  the move's chain point, so the next move starts from the guard. The rear foot pivots on its ball with the hips.
- **Feet planted.** Leg IK holds both feet where they stand or step. The audit flags a foot it can't reach
  (`LEG(mm@t)`); all eight moves pass.
- **Stance.** A slight athletic crouch is held through each move. It is gone at the move's ends, so the moves still
  meet the guard clips.

| Move | Step | Notes |
|---|---|---|
| `gs_mt_talho` | left foot | the default drive |
| `gs_mt_revés` | right foot (passing) | |
| `gs_mt_altibaxo` | left foot | the weight stays forward between its two blows |
| `gs_mt_cycle` | none (it loops) | a held crouch, a sink and push on each pass |
| `gs_zw_half_thrust`, `gs_zw_pommel` | right foot (the stance's front foot) | |
| `gs_sp_thrust`, `gs_sp_feint` | left foot | the hips turn less (a fencer's line) |

Moves whose source already has footwork keep it: the zweihänder overhead and sweep, the spin, the passing cut, the
dodge, the block and the hits. To add the drive to a move, give it `body=dict(...)` and check the audit and
`gs_render.py`.

**Next:** the same for the short sword and twin blades (`ss_`, `tb_`), whose scripts share `gs_styles.build`.


## F. Every weapon (GAMEPLAY_UPGRADE_1 step 2, 23 Nov 2026)

- **Body drive for every weapon.** The longsword's still-standing cuts got hand-set drives (`ls_styles.py`:
  zornhau, zwerchhau, krumphau, schielhau, the combo, Fiore's fendente, the half-sword thrust). Every other
  weapon's attack clip that stands on a still source (an idle or a held stance frame) and keys no body of its
  own now gets a default drive by weapon weight (`gs_styles.py` `AUTO_BODY`): light (daggers, fists, the
  chakram) a short quick step, one-handed a lunge, heavy (axe, mace and hammer, spear, staff) a deep sink with
  the hips carrying the swing. 42 clips across the short sword, twin blades and daggers, axe, mace and hammer,
  spear, katana, fists, staff and chakram; bows have no blows and are untouched. `body=False` opts a clip out;
  `NO_AUTO_BODY=1` turns it off for an audit. No clip gained an audit flag (bent wrist, reach, blade through
  the body, foot out of reach).
- **The cinematic layer covers every melee weapon** (`Simulation::cineClip`: `ls_`, `ax_`, `mh_`, `spr_`,
  `dg_`, `kat_`, `fst_`, `stf_`, `chk_` added).
- **Weight** (`Simulation::weaponWeight`): a dagger barely loads before the snap and recovers fast; a
  greatsword, axe or hammer coils and holds longer, and carries its follow-through further. The hit freeze is
  45 / 65 / 85 ms by weight (110 ms on a heavy blow).
- **Upper-body layering.** A light or one-handed weapon's first two combo cuts, started while moving, play on
  the chest and arms (blended in down the spine: Spine 45%, Spine01 80%, Spine02 and up 100%) while the legs
  keep walking at 55% speed. Heavies, finishers, and every heavy weapon take the whole body.
- **Hit reactions.** A flinch laid over any clip (`PoseOverlay::add`, `Renderer::playerAdditives`): the
  trunk snaps the way the blow pushes (front, back or a side), twists away from a side blow, and springs back.
  The heavier the blow (its share of your health), the further (8-24 degrees). Heavy blows still play the
  weapon's stagger clip.
- **Look-at.** The head turns (up to about 57 degrees) to the enemy you fight, or to the person the action
  button is on.
- **Finishing blows.** The last enemy's fall gets a close-up now and then (a heavy blow's kill, the first
  fight's, and every third after): the camera swings 40 degrees round and in to half the distance for about a
  second, in slow motion.

Not yet: foot IK on slopes and stairs (the feet are planted by the clips' own leg IK on flat ground only), the
carbine (no firing moveset exists), enemy-side directional flinches.

## G. Free movement in a fight (28 Nov 2026)

Cameron: every part of a fight, the quick strikes included, should have some free movement, and the historical
styles can give way where they aren't cinematic enough. Built in `Simulation` (`freeMove_`, on by default):

- **Swing on the move.** Every combo cut of every weapon (not just the light weapons' first two) plays its upper
  body over running legs when the stick is held as it starts, or pushed during it (up to 80% through the clip). A
  clip's root motion is dropped while it is layered: the legs carry the body. Speed while swinging is a share of
  running speed by weapon weight: 72% light, 58% medium, 45% heavy (`layeredRunShare`).
- **Steer before the blow.** Until a swing's blow lands it turns toward the stick (or a foe ahead, within 4.6 m) at
  420°/s, and the blow lands along the new facing.
- **Drift.** A whole-body swing (heavies, finishers without the stick) still follows its clip's root motion, plus
  28% of running speed along the stick.
- **Step in.** A cut whose target is just out of reach (up to 3.6 m, ahead) steps in to it at 11 m/s before the
  blow. Showpieces (dash, leap, charge) keep their own moves.
- **Cancel into evasion.** Once a swing's blow has landed, DOD and ROL cancel it.
- Debug: `--es live "freemove off"` restores the old locked swings for comparison.

Phone check: Weapons and styles test mode, the montante's combo with the stick held: the legs run under the cuts
and the player crosses the field mid-combo.

## H. Magic, step 1: casting basics and the quick attack (29 Nov 2026)

The plan: 1 casting basics (this), 2 a casting style per element (fire first), 3 magic showpieces (fire's ultimate
first), 4 the least cinematic weapon styles (the sword first).

- **Cast on the move.** With the stick held as a cast starts, or pushed during it, the chest and arms cast over
  running legs (`layered`). Before, the player stopped, then slid along in the whole-body pose. Until the spell
  leaves the hand the body faces its target; backing away, the legs run backwards.
- **No target.** With no living enemy within lock-on range (18 m) as it leaves the hand, the spell flies straight
  ahead for 18 m (`Projectile::free`, `flyFree`). It hits only what it touches, and stops at scenery or the ground.
  An ultimate doesn't fire without a target.
- **Damage** is worked out when the spell is released (or when a free one hits), against the enemy it's aimed at,
  not when the button is pressed. A cast knocked out of the hand is lost.
- **Quick attack.** A first-level attack spell (`SpellTier::BULLET`) can take the attack button's tap
  (`Character::setQuickSpell`): QUICK ATTACK on its skill card, and again to go back to the weapon. It needs empty
  hands or a mage's staff (sections I and J). With empty hands a hold is still the fists', and with no mana or with
  the collar on the fists strike. Parries come first.
- **Saved.** The four slots, by place (`|spells`), and the quick attack (`|quick`). Neither was saved before, so each
  load put the four starting spells back. Older saves still start with those four.
- Test mode: Battle > Magic: quick attack. Debug: live `quick <spell>|none`, `spellsave`.

Open: aimed spells always hit their target; the quick spells' damage against their 0.1 mana.
Not tested: running out of mana, the collar, a cast being interrupted, a free spell hitting an enemy.

## I. Magic, step 2: the magic circle, what's in the hands, and fire (29 Nov 2026)

- **The magic circle (Cameron).** Every spell comes out of a rune circle standing in front of the caster and facing
  the way they do (`Simulation::castCircleAt`, `SpellFx::castCircle`). It opens through the wind-up, the spell
  gathers at its middle, and it bursts open as the spell leaves (`castBurst`, with a shake and a punch-in that grow
  with the spell). The bigger the spell, the bigger the circle and the more of them stacked: 1, 1, 2, 2, 3, 3, 4
  from bullet to ultimate, in the element's colour. It stands 1.05 m ahead (1.75 m for a staff), past the fist's
  reach, and is drawn back from walls and hills so nothing is cast through them.
- **What's in the hands (Cameron).** With a spell on the quick attack, the hands are empty or hold a mage's staff:
  nothing else can be equipped in either hand (`Character::mageHeld`, `quickSpellBars`), and the pack says why.
  Setting one puts a barred weapon or shield in the pack; taking it off leaves the hands empty. A load never moves
  gear: an old save with a weapon and a quick spell keeps the weapon and drops the spell.
  - Empty hands: either hand or both. A mage's staff: every element is cast from it with the caster's staff's
    clips, loaded under other names (`mag_staff_*`) so a cast isn't taken for a blow.
  - A weapon in hand (spells on the skill buttons only): the left hand.
- **Fire is punched** (`tools/warden/mag_styles.py`, `castSetFor` in SimShared.h). The bigger the spell, the longer
  and lower the wind-up. The spell leaves as the blow lands.

  | Spell | Empty hands | With a weapon (left hand) | Leaves at |
  |---|---|---|---|
  | Ember Spark | left jab, right cross, both fists | jab, hook, straight | 0.24, 0.34, 0.60 s |
  | Flame Lash | the arm whipped over (left) | the same | 0.60 s |
  | Cinderstorm | both fists, gathered low and driven up | a left uppercut | 0.92 s |
  | Pyroclasm | arms crossed, then flung wide | a left backfist | 1.08 s |
  | Inferno Cataclysm | both fists raised overhead and slammed | the left fist | 2.02 s |

- **Balance.** Ember Spark's faster blows do 0.55, 0.65 and 1.0 of its damage, to keep the old combo's damage a
  second. The staff's do 0.75, 0.75 and 1.0. Cinderstorm and Pyroclasm do 1.2 and 1.4 for their longer wind-ups.
- **What leaves the hand looks like the spell's name** (`SpellFx::whip`, `funnel`, `wall`, picked in
  `SpellFx::projectile`). Before, every one of these flew as a fireball.

  | Spell | Shape | Speed |
  |---|---|---|
  | Flame Lash | a flaming whip from the hand to its tip, a wave running down it, a crack at the tip | 26 m/s |
  | Cinderstorm, Maelstrom, Cyclone Burst | a funnel travelling over the ground (16 rings of short curved strands and a soft core; embers, spray or grit drawn up it) | 9 m/s |
  | Pyroclasm, Tsunami Surge, Tectonic Slam | a wall across the line of the spell, its middle leading: a sheet of flame flinging molten rock, a breaking wave, a ridge of rock that sinks behind | 11 m/s |

  The whip needs the cast point: `Projectile::start` goes out as `FxEvent::from` on `SPELL_TRAIL`. The funnel and
  the wall follow the ground (`groundHeight` under the spell). Phone-tested 12-14 on fire and water. A first funnel of
  5 long strands read as a cage, and a first wall of thin columns read as candles: both got soft bodies.
- **Fixed:** particles with no speed set drifted off at random (`Particle::vel` was never initialised).
- Test modes: Battle > Magic: fire, Magic: staff, Magic: quick attack. Debug: live `firespells`, `hands`,
  `quicksave`; `camlog on` logs both ankles' heights through a cast (`FEET`). Check the toes too: see below.

**Two faults found in the weapon clips' generator** (both fixed later that day for every sword and the staff, and the
feet in every clip: section K. The other weapons still have the first):

1. `gs_styles.py` **loses the sign of `twist` and `lean`.** It finds the way to turn with the keyed angle itself, so
   the sign cancels. A twist of -30 turns the trunk the same way as +30, and a lean of -20 bends forward. Cuts keyed
   to coil one way and unwind the other don't (the hips, `body=`, do turn properly). `signed=True` on a clip fixes
   it; only `mag_styles.py` uses it, so rebuilding a weapon's clips doesn't change them yet.
2. Weapon clips built on **`Idle_02`** stand with their feet 43 cm apart and their toes 4-6 cm off the ground
   (measured in `ls_lich_zornhau`). The game stands in `Idle_Life`: 30 cm apart, feet flat. Fire is built on that.

Making punches with `gs_styles.py`: a hand out of reach is pulled in without a "miss" (read `pulls`); keys turn with
the chest, 40 degrees round as a blow lands (use `ahead`); and a hand's "edge" isn't its own axis (`settle`
straightens the wrist). Look at renders: a clip can pass the audit and still not look like a punch.

## J. The mage's staff and the ultimate buttons (29 Nov 2026)

- **The mage's staff (Cameron).** Some staves are melee weapons; a mage's staff is a special weapon only for casting.
  It's a kind of its own, `WeaponKind::MAGE_STAFF` (on the end of the list: items save the number). It has its own
  model and icon (`tools/props/mage_staff.py`; `mage_staff_back.glb` is the same staff turned over, so the crystal is
  at the shoulder when it's carried).
  - A tap casts (`tapSpell`): the quick attack's spell, or with none set a first-level attack spell from a button,
    or the one known best. A hold charges that spell; a parry answers with the ground cast. With nobody to aim at
    they go straight ahead.
  - It never swings. Out of mana nothing comes of any attack, and it says "Out of mana" (a hold and a parry's answer
    still play their casting motion). Collared, it stays on the back and the
    fists fight (section K). It can't use the two-handed tree's showpieces (`heldTree`), and has no raw force from its strike power.
  - Melee staves (Oak Staff, Shod Staff) are the quarterstaff or bojutsu. They can't be held with a quick spell, and
    the caster's style is gone from their list (one saved on it fights as the quarterstaff).
  - **Chosen in the character creator (Cameron), as the player's main weapon** (section K). Before that, the only one
    was the test kit's. Saves from before gear version 8 are given it with the other samples. It can't be forged and has no legendary.
- **Two ultimate buttons (Cameron)** to the right of the stick: slots 4 and 5 (`Character::kSkillSlots`, `kSlots`).
  Ultimates (an element's top attack spell, a weapon tree's last cinematic skill: `isUltimate`) go only there, and
  nothing else does. A skill's card offers only the buttons it can go on. A save with an ultimate on a skill button
  moves it. The buttons dim while theirs can't be used (`Renderer::slotReady`: the cooldown, mana, once a battle, the
  weapon in hand, the collar), and an empty one only shows a message.
- **Once a battle now ends:** five seconds with no foe within 25 m readies an ultimate spell again. It was once each
  time the game was started. Weapon ultimates keep their 45 s cooldowns.
- Debug: live `ultsave`, `nomana on|off` (the mana held at nothing).

The Oak Staff's pole was drawn mostly white (its texture's wood is a thin band and its UVs reached past it), and part
of the chakram the same; both mended 29 Nov (`docs/MODEL_CHECK.md`).

## K. Main-weapon staff, area ultimate, out of the dark, and the animation pass (29 Nov 2026)

- **The mage's staff is the creator's fifth weapon** (`StartingKit::MAGE_STAFF`, after UNARMED). The preview draws
  it from the back with the staff's own draw, so the creator's bodies have `stf_draw` and `stf_cast_idle`.
  - There's no magic until the collar breaks, and a mage's staff never swings. Until then it stays on the back and
    the player **fights with their fists** (`staffMuted`: `movesetInHand`, `stfArmed`, `heldWeaponType`). It used to
    leave them with no attack.
- **The staff's ultimate hits everything within 8 m of you** (`staffNova`, `kStaffNovaRadius`), its damage worked out
  against each foe, and throws them. If its target was caught in the burst it isn't hit again; a target further off
  still gets the aimed bolt. Only an ultimate cast from a mage's staff does this.
- **Out of the dark (Cameron), in the close third-person and first-person views.** A fresh group comes from 15-18 m
  off, 25-45 degrees to one side, spread out (`comeFromDark`, `darkSpot`; open ground, not inside solids, or nearer
  and further round). Dark gathers for 0.8 s while each is unseen (it can't act, be targeted or be hit, and has no
  shadow, marker or card), then it walks out as a black shape that lightens over 1.8 s. They come for you at once.
  - Underground they come out of the dark where they stand. Story scenes, a slaver camp's guards (in plain sight
    already) and the top-down view are unchanged.
  - Found on the phone: squad enemies were drawn at the height of the ground where they appeared, so after 15 m over
    a slope they were buried to the shoulders. Everyone's height now follows the ground each frame
    (`updateEnemies`), which also means shots at the engaged enemy go to where it is.
- **Feet (`tools/warden/feet_flat.py`).** The clip library tips every foot about 20 degrees toe-up and bends the toes
  back down, at a different height per clip. Measured on the soles of the male body, 587 of 674 standing feet
  were more than 2 cm toe-up, 300 stood more than 1.5 cm too high and 112 had toes or heels over 1.5 cm
  underground. Now it's 15 (the worst are walks at heel strike), 30 (the worst are runs) and 0.
  - **All** clips on both game bodies and the creator's bodies have been done, whatever the weapon, except
    deaths, rolls and vaults. Only the hips' height, legs and feet changed.
  - `idle_life.py`'s flat foot (22 Nov) had left the toes bent, 3 cm into the ground. Measure the sole, not the joint.
  - After rebuilding any weapon, run `feet_flat.py` again (clips already done are marked and skipped).
- **The starting sword (Warden's Blade, no shield)** had only the library's stock swings. It now has its own moves
  (`tools/warden/sw_styles.py`): cut, backhand and lunge, and a held heavy. Same damage a second as before.
- **Shoulders and hips turn together** in every sword clip (greatsword, longsword, sword and shield, katana) and the
  staff's: the generator lost the sign of `twist` and `lean`, so the shoulders turned against the hips after a
  forehand, and a lean back went forward. Four of the katana's blows and the shield's boss punch had been keyed
  backwards under that bug; those are flipped. **Spears, axes, maces, daggers, twin blades, fists, the chakram and
  the bow still have the bug.** Check each turn against its blow before signing them.
- **Wrists.** Keyed blades had bent wrists up to 162 degrees. In those clips a wrist now eases toward at most 85, as
  far as the left hand can follow (on the staff it can slide along the pole); the weapon tips with it. Clips over
  100 went from 57 to 7 on the male body: five draws or sheathes (left alone, so the weapon meets its sheath), the
  greatsword's death and a moment of `gs_mt_altibaxo`. Others still peak at 85-100.
- **Water, wind and earth have styles of their own** (`mag_styles.py`), instead of sharing three stock casts. Water
  gives way and pours forward; wind whips the whole body round, on light feet; earth is low, heaves and stomps.
  Nine clips each: the left hand's, and the right's or both for empty hands. Same damage a second as the old combo.
  Spells from a mage's staff use the staff's clips, which had the same foot, turn and wrist fixes.
- **Each spell its own move (14 Dec 2026).** Cameron: the moves didn't match the spells. Built in `moves.py` from
  library performances (new sources `library_src/throws.glb`, `pushes.glb`); 12 new clips (`_bolt`, `_wave` and
  their empty-handed `2`s), 51 `mag_` clips a body. Water Jet points, Tidal Slash sweeps, Maelstrom circles, Tsunami
  Surge crouches and heaves up; Gust Slash is three cutting sweeps, Wind Blade a turning cut, Cyclone Burst a spin,
  Tempest Fury a flurry; Stone Fling pitches, hurls over-arm, then scoops a stone and throws it; Rockslide shoves,
  Quake Fist slams the ground on one knee, Tectonic Slam leaps into a crouching slam (2.5 m forward). The earth
  ward is raised with the Quake Fist slam now. In `SpellFx::projectile`, Water Jet is a long stream, Tidal Slash a
  crescent of water, Rockslide a tumble of low stones, Quake Fist a churning heap of rock. Fire, the ultimates and
  the staff's first spell and ultimates are unchanged. From a mage's staff (same day) the second to fourth spells
  have their own moves too, 8 new `stf_cast_` clips (cast as `mag_staff_`, the left hand free): Flame Lash and Tidal
  Slash sweep, Cinderstorm heaves up, Pyroclasm and Maelstrom circle, Tsunami Surge is the channel, Wind Blade a
  turning cut, Cyclone Burst a spin, Tempest Fury a flurry, Rockslide a thrust, Quake Fist the slam, Tectonic Slam a leap. Seen on the phone: `movecheck` 88, 0 wrong.
- **Models:** `docs/MODEL_CHECK.md`.
- Debug: live `kits` (each creator weapon, saved and loaded), `movecheck` (each spell's and starting-sword move's
  moment is inside its clip's blow), `waterspells`, `windspells`, `earthspells`; `--ez creator true`
  opens the character creator with no save slot picked and nothing saved.
- Seen on the phone: `movecheck` 88 moves, 0 wrong; `kits` all five the same after a save and load; the staff drawn
  and held in the creator (male body); fists with the staff on the back while collared; the ultimate hitting and
  throwing all 4 round the player; enemies as black shapes lightening as they come, on the ground (close third
  person); the starting sword's four moves; moves from each new element and their ultimates (empty hands).
- Not seen on the phone: a female character; the rebuilt greatsword, longsword, shield, katana and melee staff moves;
  enemies coming out of the dark in first person, underground or in story fights; armed casting with the new
  elements; a target beyond 8 m when the ultimate goes off.
- Known: a level-up just before a story scene almost certainly leaves its flash frozen over the player while the
  scene is read (seen after a test mode's story skip, as a pale shape on the chest). Not fixed.

## L. Less stiff, sharper: three styles to choose from (29 Nov 2026)

**Replaced by section M the same day: the three styles, their setting and `animstyle` are gone. Still in use: the
forearm fix on the old clips, and playing marked clips without `cineWarp`.**

Cameron: "make the sword animations more sharper and less stiff to make it look natural ... sharpen up the spell
animations ... show me multiple animations for either so i can choose between."

What was measured:
- **The forearm spun half a turn in one frame.** It takes half of the hand's roll, and the roll wraps from 180 to
  -180. 106 of the 367 weapon and spell clips had a joint turning over 100 degrees in 1/60 s, among them 21 of the 39 spells. This
  was there before the wrist work in section K. `gs_styles.py` now follows the roll round. `polish.py --unflip-only`
  took out the spins (333 male, 370 female) in every weapon's clips, and the hands haven't moved at all at the
  clips' own frames. On the male body 16 clips still have a joint turning that far for other reasons. They're in
  the weapons that aren't restyled; easing them freely moved hands off weapons, so they were left.
- **Every joint was fastest in the same frame** (`sw_cut`: 0 ms from hips to hand).
- **Most moves were fastest before the blow.** `cineWarp` snaps at the end of the wind-up and plays the blow itself
  at normal speed.
- **Wind-ups froze:** 0.37 s in `sw_heavy`, 0.48 s in `mag_earth_wide`.
- **The clips had 30 frames a second,** five or six for a whole cut.

`tools/warden/polish.py` lays each move out again at 60 frames a second, quickest as the blow lands:
- the hips lead, then the spine, chest, arm, forearm and hand;
- the trunk winds up until the blow and carries past it;
- the hips sink and rebound over feet that stay put;
- the head and free arm overshoot and settle.

The starts, the ends and the markers don't change. Loops only have the spins taken out.

| Style | Feel |
|---|---|
| A crisp | A fast snap and a small follow-through that settles quickly |
| B flowing | Each joint clearly trails the last, with a long follow-through |
| C heavy | A big wind-up, an explosion into the blow, and the knees take it |

- **Not chosen yet.** Until then, both bodies hold the old clip and three styles (`sw_cut`, `sw_cut@A` ...) for the
  starting sword, the greatsword, the spells and the mage's staff casts. That's about 9 MB more a body. Once
  Cameron chooses, bake those in (`--style`, no `--keep-as`), drop the others and the setting, and consider the
  other weapons.
- **In the game:** Settings, Animation style. The sword's setting also covers the greatsword; the spells' covers
  every `mag_` clip, including the mage's staff casts. It starts on A for the sword and B for spells. Live
  `animstyle AB` sets both (0 is as before).
- A polished clip plays without `cineWarp` (`SkeletalModel::clipPolished`).
- Don't polish a clip twice: the tool refuses. Run it after `feet_flat.py`.
- A page compares them side by side (Now, A, B, C) and takes the choice:
  https://claude.ai/artifact/7yCGATF1FJNXBQ4oL2Nkct (private to Cameron).
- **Not seen on the phone yet:** the styles, the setting, how long the bigger bodies take to load, and what they
  do to memory.

## M. The rejected moves rebuilt from whole-body performances (29 Nov 2026)

Cameron: "redo the animations ... more movement and more natural as if a person was using the weapon with how that
weapons style is like, more movement in general for the character and weapon". Asked about scope, Cameron expected
only the rejected moves to change, so only these 51 did: the starting sword (4), the four greatsword moves on the
comparison page, all 39 spells and the mage's staff (4). `moves.py` has drafts for 33 moves of other weapons.
**They are not wanted: build one only when Cameron asks for it** (`WANTED`). Every other clip is the same as it
was in the section L bodies with the A/B/C styles left out.

- **Source:** Meshy's motion library (29 moves bought with a rig, 92 credits), clips from the orc's rig, and some
  already on the body. `library.py` puts them on the player's skeleton; `strips.py` draws a quick look.
- **`moves.py`** keeps the whole performance and fits the weapon to it: the left hand stays on the grip, the tip
  stays out of the ground, and the feet step back into the guard. Markers are moved to match.
- **`arms.py`** chooses both elbows over the whole move. Solving each frame alone let an elbow change sides (100
  degrees in 1/60 s), which looked like a forearm spin. The rig's elbows are true hinges.
- **Feet:** `feet_flat.py` sent knees after the toes, which shook spinning feet by up to 20 cm. These moves use
  `own_knees=True`; the default is unchanged.
- **Engine:** the 51 travel with root motion. Those moves alone (`clipPolished`) take their own travel off the
  step-in and stop short of the enemy. Every player action now starts its travel from zero, facing where the player
  faces (a cast kept the last swing's).
- **Timing:** times come from the clips. Damage follows the time to the next blow (sword, spells, staff casts);
  spell ultimates stay at 1. The caster's staff (a melee weapon) shares the four `stf_cast_*` clips, so its looks
  and timing changed too, and its damage was adjusted. Greatsword cancel times and damage are unchanged, but hits
  can land at a different moment.
- **Checked on the PC:** 349 of 400 clips on each body are identical to the build's input, the bodies' timings
  agree, the APK holds both bodies (before the last damage-only rebuild), and the PC tests pass. A turn over 60
  degrees in one frame is left in `mag_fire_cataclysm2` (both bodies) and `gs_mt_altibaxo` (female). A few quick
  foot reversals are left in the bare-handed fire ultimate, wind's third casts and the wind ultimates.
- **Not phone-tested.** Run `movecheck` and `kits`; look at travel near enemies and walls, each spell's hand and
  circle, the charge's hold, casting on the move, and the female body.
- **30 Nov 2026: the 33 drafts built too** (Cameron, the gameplay pass): the greatsword's zweihander sweep and both
  spadone moves, the longsword (6 Liechtenauer cuts and the combo, Fiore's fendente), the katana (4), axes (4), maces
  and hammers (6), the staff's quarterstaff and bo (4) and the fist styles (5). `WANTED` now covers every weapon.
  Built on Windows (`moves.py <body> <out> --only ...`, both game bodies); tables in `tools/warden/_backup_30nov/`
  beside the bodies as they were before. Both bodies grew about 2 MB. Flags from the build: `kat_ken_kiri_age`'s left
  hand falls 6-7% short of the grip (SHORT); a few moves had the weapon's end below ground and were lifted.
  **Not phone-tested.**

## N. Wards as shields (2 Dec 2026)

Cameron, 2 Dec: "make them cinematic as well in the sense that a fire ward should look like a fire shield projecting
in front of you." Before this a ward went up the instant its button was tapped, with half a second of sparks and a
ring at the feet; nothing showed while it was up.

- **The cast.** A ward is cast like a spell now (`Simulation::queueWard`): the element's own forward finisher plays,
  its magic circle opens in front, and at the release the circle becomes the shield (`raiseWard`). Fire drives a
  punch through it (both fists empty-handed), water pours it out, wind whips it round, earth stomps the wall up; a
  mage's staff pushes it out from its head. Hidden magic is raised with its first parent's move. The moves are
  `kWard*` in `SimShared.h` (`wardCastFor`). Knocked out of the cast before the release, the ward is lost, as a
  spell is. A body without the cast clips still raises it at once.
- **The shield** (`SpellFx::wardShield`): a disc 2 m across, bowed out 0.22 m like a real shield, 0.78 m ahead of the chest, facing where
  the player faces. Every ward has the element's colour, a turning rune, an inner rune and a bright rim. On top:
  | Ward | What it's made of |
  | --- | --- |
  | Fire | Flame licking up off the rim and the face, embers thrown higher |
  | Water | Two rims rippling against each other, rings running out from the middle, water running off the bottom |
  | Wind | Four crescents wheeling against each other, streaks whipping round the edge |
  | Earth | Fifteen stones that tear out of the ground into a wall as it forms, rocking a little; grit trickling off |
  | Lava | The stone wall, dark, with molten light between the stones, flame and smoke |
  | Ice | Pale stones as facets, glints, a cold breath drifting off |
  | Lightning | The wind's crescents with jagged bolts crawling across the face |
  | Sand | The wind's swirl full of grains |
  | Plant | A wall of bark-brown stones shedding leaves |
  | Blast | Flame and smoke |
  | Light | Gold flame |
- **When it shows** (`Renderer::drawWardShield`): it forms with a flash, a ring across its face and its element
  thrown out (`wardRaise`), and stays up while a fight is on and for 2.5 s after it's raised. Out of a fight it's
  put away (the ward still holds); scenes, the creator and the town view put it away too. In first person it's at
  45%, so it doesn't hide the fight.
- **A blow it turns** (`Character::noteWardHit`, counted in `CombatSystem::calculateMonsterAttack` whenever the ward
  takes some of a blow): a flash where it struck, a ring and the element thrown back out (`wardHit`), the shield
  flaring for 0.4 s and a small shake. Wards only take elemental blows (`MagicSystem::getWardNegation`): a wolf's
  bite or a loyalist's baton goes through untouched, so the shield doesn't flare for those.
- **Debug:** `live 'ward fire'` (water, wind, earth) puts that ward on the first spell button; `live 'wardup lava'`
  raises any element's shield at once, hidden magic included; `live wardhit` makes it take a blow.
- **Cost:** about 60 to 200 particles while it's up (fire and wind the most), well inside the 1,500 cap.

## O. The sword's fourth cut, and sharper swings (15 Dec 2026)

Cameron, 14 Dec: "add a 4th animation move after the moves end for the sword where he slices the middle whilst
bending slightly, make the animations of fighting with objects more sharper and natural".

- **`sw_slice`**: the starting sword's combo is four taps (cut, backhand, lunge, slice). Built by `moves.py`
  from `Charged_Slash` 0.72-1.75 s (a flat sweep at waist height, leaning into it), with the new `bend=` option
  (`bow()`: trunk bowed 8 degrees, hips sunk 5 cm on bent knees, feet kept) over the blow. Blow 0.40 s, cancel
  0.71, 1.40 s long, 0.75 damage. It sits at index [4] of `kOneHandedMoves` (after the held move), so
  `comboNext` / `isComboTap` in SimShared.h take the lunge on to it; the lunge chains at 0.84 now and the slice is
  the finisher. Both bodies got only the new clip (the other 420 are byte-identical). PC: `movecheck` 89, 0 wrong;
  the four land 0.7-0.85 s apart.
- **Sharper, every weapon and spell move**: `cineWarp` (the held breath before a blow and the whip through it) now
  also shapes the performed (polished) clips, at `kPolishedSharpen` 0.55 of its strength (0 turns it off). Only
  the drawn pose's time is moved: the blow, the cancel and damage happen when they did. A swing blends in over
  0.10 s instead of 0.18 (`kSwingCrossfadeSeconds`), and every crossfade is eased (`fadeWeightOf`) instead of linear.
- **Not phone-tested**; the APK was not rebuilt (no memory free at the time).

**15 Dec, second pass (Cameron: a clean slash line; slow, fast, slow; a held X guard; the fourth cut lower):**
- **The slash** (SpellFx swipe): one thin white line along the path the blade's edge took, widest at the blade and
  drawn to a point behind it, over a faint glow in the weapon's colour; 8 curve steps a sample, 0.22 s long. The
  sparks thrown off the tip every frame of a swing are gone (the hit's own burst stays).
- **The starting sword's timing** (`Simulation::swordWarp`, `kSwordEase` 0.65; 0.35 and a sine ease since 15 Dec, below): each `sw_` move eases in from a slow
  start to its quickest at the blow's middle and eases out into a slow recovery (speed 0.35 -> 2.0 -> 0.35). Pose
  time only: the hits land when they did (PC: the four 0.7-0.85 s apart, `movecheck` 0 wrong).
- **The PC's held guard** (F): `guard_x` (tools/warden/guard_pose.py) - forearms crossed in an X before the chin,
  elbows low, the sword standing up out of the right fist, chin tucked, knees a little bent. In over 0.18 s and held
  at `kGuardHoldAt` while F is down; a flinch doesn't break it; he stands his ground; let go, it blends back out.
- **`sw_slice` lower:** `bend=(30, 0.20, -20)` - the trunk bowed 30 degrees, hips 20 cm down, the arm raised 20 so
  the blade still crosses at 0.92 m (an opponent's stomach). His head drops from 1.53 to 1.18 m at the blow.
- **Smoothing pass (15 Dec 2026).** Cameron: "a bit glitchy". Measured every `sw_` clip frame by frame
  (largest joint step, largest change of joint speed, the first frame against idle):
  - The knees flipped for a frame in `sw_lunge`, `sw_slice` and `sw_heavy` (28 degrees in one frame): the leg IK's
    pole was a fixed forward point, so a bent knee could swap sides. `moves.py` (`bow()` and the tail step) and
    `guard_pose.py` now put the pole in the knee's own plane. Rebuilt `--only sw_` on both bodies: no leg spikes
    left. What remains over 18 degrees a frame is the sword hand at the blow (wanted).
  - `swordWarp`'s power curve gave a sudden change of speed at the blow. Now a sine ease each side of the blow:
    `kSwordEase` 0.35 = speed 0.65 at the start and end, 1.35 at the blow, smooth everywhere.
  - The 0.10 s swing crossfade is kept only from swing to swing; from idle or a walk (85-130 degrees apart) a swing
    blends in over the normal 0.18 s, so the first frame no longer pops.
- **Guard 2:** F held now lets him walk at half speed (`kGuardMoveShare` 0.5): `guard_x` plays on the upper body only,
  over the walk. The sword is held in reverse: `guard_pose.py` aims the blade down, out and a little ahead of the right
  fist (at least 0.32 m clear of the body), and the engine turns the sword half a turn in the fist (`guardGrip_`,
  0.16 s, `buildHeldModel`'s flip) so the end of the handle sits at the thumb and the blade runs down. Let go, it
  turns back.
- **The sword's walk and run** (15 Dec, `tools/warden/sw_walk.py`, clips `sw_walk` / `sw_run` on both bodies): the
  stock walk and run with the blade carried out from the right hip, point forward and away from the leg (the
  stock walk dragged it down along the shin), the trunk leaning forward (11 degrees walking, 10 more on the run's
  own) with the neck turning 60% of it back so he looks ahead. The hand holds the pose at 0.85, so some arm swing
  stays. The engine plays them while the plain sword is in hand (`movesetInHand() == ONE_HANDED_SET`).
  `gs_styles.py` gained `lean_head` for this.
- **Guard higher:** `guard_pose.py` `CHEST_UP` 0.30 -> 0.42: the wrists cross before the mouth and nose, the
  forearms covering the face.
- **Walk and run swing (15 Dec, 2):** the sword hand moves forward and back with the stock clip's own right-arm swing
  (`SWING_F` 0.45 of it, keyed every 0.07 s), the blade tipping with it (`PITCH`) so the wrist stays nearly straight
  (wrist bend 9 walking, 21 running): it no longer looks pinned.
- **Walk and run, trailing blade (15 Dec, 3):** Cameron: "a bit bent forward and sword raised up behind his body
  towards his legs at the back". `sw_walk.py`: the trunk leans 26 degrees walking, 20 on the run's own (the neck
  still turns 60% back, so he looks ahead); the sword hand sits behind the right hip (further back on the run) and
  the blade trails back past the legs, lifted off them and a little out (at least 0.25 m clear of the body). The
  hand keeps 0.22 of the stock arm swing; `PITCH` is 0 (the forward carry's tip-with-the-swing turned the trailing
  blade up to the shoulder). Both bodies, 0 flagged.
- **Walk redone, natural (15 Dec, 4):** Cameron: "walk naturally with the sword pointed down with fluid movement" (the
  walk only; the run keeps its trailing blade). `sw_walk.py` WALK: lean 3 degrees (the stock walk's posture), the arm
  hanging at his side, the blade pointing down, out from the leg and a little forward; the hand keeps 0.65 of the stock
  arm's swing (forward/back) and 0.45 up/down, and the tip trails the swing (`sway` -0.9 per metre), so the sword sways
  like a pendulum. The female body has its own grip (`WALK_F_POSE`: shorter arm; the blade a little more forward so
  her wrist isn't wrung). Both 0 flagged, 6-7 cm clear of the body.
- **Elbows and hands (15 Dec, 5):** Cameron: "the arm, it's bending backwards unnaturally". The arm IK put the
  elbow anywhere round the shoulder-wrist line and set only the upper arm's swing, so the elbow's hinge pointed
  sideways in sw_walk and backwards for most of sw_run (measured in the upper arm's frame: the stock walk bends about
  +x every frame; sw_run bent about -x 70-110 degrees). `gs_styles.py` gained `hinge` (opt-in per clip; sw_walk and
  sw_run only, so other weapons are unchanged): the upper arm is turned about its own line so the elbow bends about
  the axis the stock walk's elbow bends about (`hinge_axes`). Now +x every frame, both bodies. The walk's pose was
  searched again under it (wrist 37/33 degrees, was 76; twist under 90): hand at -0.49 (-0.43 for her), the blade
  down and a little forward. In the engine the free hand is half closed during sw_walk/sw_run (0.35 / 0.55 of a fist)
  instead of the run's splayed loose hand.
- **Elbows, properly (15 Dec, 6):** the hinge fix above made the elbow bend about the right axis but the solver still
  chose an elbow position IN FRONT of the arm (the whole arm turned round): measured from the body, the elbow stuck
  out +6..+11 cm forward walking and +11..+16 running, where the stock walk's points back (-1..-3) and the run's
  (-9..-17). With `hinge` the elbow is now placed back and out from the shoulder-wrist line (no wrist-led search),
  and a clip's own wrist limit (`wrist`=(20, 35) for both) lets the blade follow a relaxed wrist instead of the wrist
  bending to the keyed blade. Result, both bodies: elbows -5..-14 cm (back) every frame, wrists 34-35 degrees, walk
  twist 33-35, 0 flagged. The walk's blade now hangs down and forward (a relaxed carry); pointing it straight down
  needs the wrist bent past 25 degrees and the forearm wrung to 80-90. Walk hands at -0.505 (-0.46 for her): the arm
  hangs straighter (29-47 degrees) without reaching too far.
- **The run's arm, over the whole stride (15 Dec, 7):** the run's pose held the hand 0.30 m behind the shoulders
  with only 0.22 of the stock swing, so the upper arm sat 59-84 degrees behind the trunk every frame (past an easy
  reach back; the stock Run_03 swings -56..+20) and the leaned trunk made it read as bent backwards. The hand now
  rides at the stock run's mean (grip 0.29, -0.40, +0.02) with 0.7 of its swing, the blade hanging down by the leg
  and trailing back as the arm swings back; lean 20 -> 14. Measured: shoulder -51..-4 (her -49..+1), elbows -11..-16 cm
  (back), wrist 35, twist 87 / 78, 0 flagged. `SW_RUN='{json}'` overrides any RUN key for a search.
- **The roll** (`Simulation::rollWarp`, `kRollEase` 0.5): one sine over the whole roll, speed 0.5 off the mark,
  1.5 through the middle, 0.5 getting up; the body's travel follows the same curve (root motion), so the feet
  stay with the ground. Same length, same distance, the evade window unchanged (real time). The player only.

## When a tree's skills open (17 Dec 2026)

Cameron: the last skill came "way too quickly"; the first two should come fairly quickly, and the last want about half the
whole tree mastered. For the elements', the hidden magics' and the weapons' trees (`SkillTreeData::isOpen`):

| Skill | Opens with |
|---|---|
| 1st | the tree |
| 2nd | the 1st at level 5 |
| 3rd | the 2nd at 5, and 10% of the tree |
| 4th | the 3rd at 5, and 25% |
| 5th | the 4th at 5, and 50% |

The share is of the whole heading (all three lines of Fire). In an element's tree each skill counts up to level 20, so it
wants breadth; a weapon's five count whole. Half is about 145 points either way. A skill already begun stays open. Practice
that a closed skill can't take becomes free XP. A cinematic skill still comes at its own rank's 5th level.
