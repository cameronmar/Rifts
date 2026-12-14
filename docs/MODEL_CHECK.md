# Model check (29 Nov 2026)

Cameron: "double check vertices for models 1 by 1". Every one of the game's 316 `.glb` files was opened and
checked on its own by `tools/model_check.py`. Its result is in the table below.

## What was found

| Fault | Models | Now |
|---|---|---|
| Broken data (positions, indices, bones, weights) | 0 | |
| **Tears:** seams sealed at rest that opened 0.6-1.1 cm as the model moved | 8 | Mended |
| **Holes:** missing triangles that showed the model's inside, several on the faces | see below | 346 holes closed in 93 models |
| **Wrong picture area:** the Oak Staff (78% of its surface) and the chakram (27%) landed on their photo's pale ground | 2 | Mended |

**Tears** come from two vertices in the same place with different bone weights. Earlier checks only looked at
models standing still, where the seam is closed. They were in the Sentinel and Warden chest armour, the female
right forearm (undergarment) and female face 0's detailed head. `tools/model_fix.py` also evened out other
seams that opened less than the 0.5 cm limit (148 vertices in all).

**Holes.** The check first named 72 models. Its ring finder then learned to separate two holes that share a
corner, which found more. It casts rays through each opening and counts it only if it shows the model's inside
(or nothing). Close-ups of 45 models were looked at by eye before anything was filled. Each patch takes the
colour beside it. The repair was compared with the files in git: nothing but the holes' triangles and the seams'
weights changed.

## Left as they are

- **8 buildings** (the only models marked `HOLES`). For the dungeon halls and the weighbridge, the close-ups show
  flat panels, where filling would make the surface flicker. The other five weren't filled either.
- **Openings meant to be there** (`MEANT` in `model_check.py`): Silo Seven's roof hatch; the inside of the
  bodies' necks, under the head; and the lizardman's two openings, which look like the backs of his eyes.
- **118 models with covered openings:** something is just behind or in front of each, so they don't show.

## What it doesn't check

Gaps between separate pieces (where a glove meets a sleeve), how textures look (apart from a one-off scan for
photo backgrounds), normals, and holes larger than 4% of a model, which can't be told from a neck or a cuff. The
"holes up close" Cameron saw were never reproduced, so these repairs fit what was seen but aren't proof.

Each `tears` result comes from up to 52 poses, so a seam that only opens in another pose could be missed.

## Running it again

`python tools/model_check.py --md out.md` (about 3 minutes; `--only <text>` for some models).
`python tools/model_fix.py <models>` mends; `--dry` only lists. Don't point it at the buildings.

## Every model

`Small openings` are closed rings of open edges under 4% of the model's size. `That show` are the ones rays
say you'd see into.

| Model | Result | Triangles | Small openings | That show | Widest (% of size) | Split-weight seams | Widest tear, cm | Notes |
|---|---|---|---|---|---|---|---|---|
| celestial_guardian.glb | ok | 11596 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/ardan.glb | ok (covered) | 10322 | 5 | 0 | 0.31 | 0 | 0.0 | mended 29 Nov: 5 holes closed |
| game/ardan_rig.glb | ok (covered) | 10319 | 5 | 0 | 0.31 | 0 | 0.0 | mended 29 Nov: 5 holes closed |
| game/arrow.glb | ok | 86 | 0 | 0 | 0.00 | 0 | 0.0 | 16 empty triangles |
| game/bear.glb | ok (covered) | 13363 | 14 | 0 | 0.47 | 0 | 0.0 | mended 29 Nov: 15 holes closed |
| game/bear_rig.glb | ok (covered) | 13363 | 14 | 0 | 0.47 | 0 | 0.0 | mended 29 Nov: 15 holes closed |
| game/bearded_axe.glb | ok | 5763 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/bog_lizard.glb | ok (covered) | 11274 | 1 | 0 | 0.34 | 0 | 0.0 |  |
| game/bog_lizard_lod.glb | ok (covered) | 2614 | 3 | 0 | 0.39 | 0 | 0.0 |  |
| game/bouda.glb | ok (covered) | 11635 | 5 | 0 | 0.33 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/bouda_lod.glb | ok (covered) | 8848 | 6 | 0 | 0.45 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/buckler.glb | ok | 1152 | 0 | 0 | 0.00 | 0 | 0.0 | 96 empty triangles |
| game/carbine.glb | ok (covered) | 6067 | 5 | 0 | 0.81 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/celestial_guardian.glb | ok | 11596 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/chakram.glb | ok | 896 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/dagger.glb | ok | 6139 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/dagger_rev.glb | ok | 6139 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/dane_axe.glb | ok (covered) | 6206 | 6 | 0 | 0.38 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/fallen.glb | ok (covered) | 10984 | 6 | 0 | 0.66 | 0 | 0.0 | mended 29 Nov: 4 holes closed |
| game/fallen_blade.glb | ok (covered) | 3172 | 2 | 0 | 0.21 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/fallen_lod.glb | ok (covered) | 4560 | 5 | 0 | 0.49 | 0 | 0.0 | mended 29 Nov: 6 holes closed |
| game/frost_troll.glb | ok (covered) | 10665 | 1 | 0 | 0.24 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/frost_troll_lod.glb | ok (covered) | 3169 | 1 | 0 | 0.24 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/fst_cestus_l.glb | ok (covered) | 5914 | 1 | 0 | 0.60 | 0 | 0.0 |  |
| game/fst_cestus_l_f.glb | ok (covered) | 5914 | 1 | 0 | 0.59 | 0 | 0.0 |  |
| game/fst_cestus_r.glb | ok (covered) | 5914 | 1 | 0 | 0.61 | 0 | 0.0 |  |
| game/fst_cestus_r_f.glb | ok (covered) | 5914 | 1 | 0 | 0.59 | 0 | 0.0 |  |
| game/fst_focus_l.glb | ok (covered) | 6106 | 15 | 0 | 0.86 | 0 | 0.0 |  |
| game/fst_focus_l_f.glb | ok (covered) | 6106 | 15 | 0 | 0.85 | 0 | 0.0 |  |
| game/fst_focus_r.glb | ok (covered) | 6106 | 15 | 0 | 0.86 | 0 | 0.0 |  |
| game/fst_focus_r_f.glb | ok (covered) | 6106 | 15 | 0 | 0.85 | 0 | 0.0 |  |
| game/great_hammer.glb | ok (covered) | 7025 | 2 | 0 | 0.20 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/greatsword.glb | ok | 3083 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/haska.glb | ok (covered) | 9996 | 27 | 0 | 0.97 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/haska_rig.glb | ok (covered) | 9995 | 27 | 0 | 0.97 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/head_f0.glb | ok | 5492 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/head_f0_lod.glb | ok | 2074 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/head_f1.glb | ok (covered) | 5007 | 26 | 0 | 0.60 | 0 | 0.0 | mended 29 Nov: 5 holes closed |
| game/head_f1_lod.glb | ok (covered) | 3833 | 25 | 0 | 0.61 | 0 | 0.0 | mended 29 Nov: 6 holes closed |
| game/head_f2.glb | ok (covered) | 6436 | 4 | 0 | 0.26 | 0 | 0.0 | mended 29 Nov: 9 holes closed |
| game/head_f2_lod.glb | ok (covered) | 5064 | 4 | 0 | 0.26 | 0 | 0.0 | mended 29 Nov: 7 holes closed |
| game/head_f3.glb | ok | 5640 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/head_f3_lod.glb | ok | 3057 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/head_m0.glb | ok (covered) | 5857 | 2 | 0 | 0.25 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/head_m0_lod.glb | ok (covered) | 2464 | 2 | 0 | 0.25 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/head_m1.glb | ok | 5032 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/head_m1_lod.glb | ok | 2995 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/head_m2.glb | ok (covered) | 4884 | 1 | 0 | 0.24 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/head_m2_lod.glb | ok | 1145 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/head_m3.glb | ok (covered) | 5087 | 61 | 0 | 0.59 | 0 | 0.0 | mended 29 Nov: 11 holes closed |
| game/head_m3_lod.glb | ok (covered) | 4086 | 59 | 0 | 0.60 | 0 | 0.0 | mended 29 Nov: 9 holes closed |
| game/katana.glb | ok (covered) | 6161 | 1 | 0 | 0.20 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/kobold.glb | ok (covered) | 10002 | 7 | 0 | 1.02 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/kobold_lod.glb | ok (covered) | 7289 | 5 | 0 | 0.25 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/lizard_blade.glb | ok | 3160 | 0 | 0 | 0.00 | 0 | 0.0 | 2 empty triangles |
| game/lizardman.glb | ok (covered) | 12561 | 2 | 0 | 0.99 | 0 | 0.0 | 2 left open: the backs of the eyes, inside the head |
| game/lizardman_lod.glb | ok (covered) | 1883 | 2 | 0 | 0.82 | 0 | 0.0 |  |
| game/longbow.glb | ok (covered) | 3082 | 1 | 0 | 0.71 | 0 | 0.0 | 14 empty triangles; mended 29 Nov: 1 holes closed |
| game/longsword.glb | ok | 6271 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/mace.glb | ok | 6294 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/mage_staff.glb | ok | 568 | 0 | 0 | 0.00 | 0 | 0.0 | 32 empty triangles |
| game/mage_staff_back.glb | ok | 568 | 0 | 0 | 0.00 | 0 | 0.0 | 32 empty triangles |
| game/orc.glb | ok | 4692 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/orc_captain.glb | ok | 11700 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/orc_captain_lod.glb | ok | 4175 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/orc_cleaver.glb | ok (covered) | 2898 | 6 | 0 | 1.26 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/orc_footsoldier.glb | ok | 11864 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/orc_footsoldier_lod.glb | ok | 4128 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/orc_waraxe.glb | ok (covered) | 2709 | 2 | 0 | 1.30 | 0 | 0.0 |  |
| game/ore_iron.glb | ok | 1600 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/ore_mana.glb | ok | 1442 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/ore_spent.glb | ok | 1380 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/ore_steel.glb | ok | 2000 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/pickaxe.glb | ok | 156 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/pollaxe.glb | ok (covered) | 6032 | 6 | 0 | 0.40 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/props/boulder.glb | ok | 837 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/props/bush.glb | ok | 2387 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/props/deadtree.glb | ok | 2528 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/props/oak.glb | ok (covered) | 6074 | 1 | 0 | 0.26 | 0 | 0.0 |  |
| game/props/pine.glb | ok | 2197 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/props/reeds.glb | ok | 1369 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/round_shield.glb | ok (covered) | 5507 | 20 | 0 | 0.79 | 0 | 0.0 |  |
| game/saya.glb | ok (covered) | 1015 | 1 | 0 | 0.41 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/scutum.glb | ok (covered) | 5789 | 20 | 0 | 0.72 | 0 | 0.0 |  |
| game/sentinel_boots.glb | ok | 3111 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/sentinel_boots_f.glb | ok | 3112 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/sentinel_boots_f_lod.glb | ok | 777 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_boots_lod.glb | ok | 1044 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/sentinel_cloak.glb | ok | 6106 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_cloak_f.glb | ok | 6106 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_cloak_f_lod.glb | ok | 609 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_cloak_lod.glb | ok | 609 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_forearm_l.glb | ok (covered) | 3776 | 1 | 0 | 0.59 | 0 | 0.0 |  |
| game/sentinel_forearm_l_f.glb | ok (covered) | 3776 | 1 | 0 | 0.59 | 0 | 0.0 |  |
| game/sentinel_forearm_l_f_lod.glb | ok (covered) | 940 | 1 | 0 | 0.65 | 0 | 0.0 |  |
| game/sentinel_forearm_l_lod.glb | ok (covered) | 1496 | 1 | 0 | 0.64 | 0 | 0.0 |  |
| game/sentinel_forearm_r.glb | ok | 3684 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/sentinel_forearm_r_f.glb | ok | 3684 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/sentinel_forearm_r_f_lod.glb | ok | 919 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_forearm_r_lod.glb | ok | 1266 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_legs.glb | ok | 2230 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_legs_f.glb | ok | 2230 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_legs_f_lod.glb | ok | 819 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_legs_lod.glb | ok | 1090 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sentinel_torso.glb | ok (covered) | 4433 | 4 | 0 | 0.72 | 0 | 0.0 | 3 empty triangles; mended 29 Nov: 8 seam vertices |
| game/sentinel_torso_f.glb | ok (covered) | 4539 | 10 | 0 | 0.72 | 0 | 0.0 | 5 empty triangles; mended 29 Nov: 2 holes closed, 12 seam vertices |
| game/sentinel_torso_f_lod.glb | ok (covered) | 1136 | 1 | 0 | 0.75 | 0 | 0.0 | mended 29 Nov: 2 holes closed, 2 seam vertices |
| game/sentinel_torso_lod.glb | ok (covered) | 1814 | 2 | 0 | 0.75 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/settlements/cage_wagon.glb | ok | 4880 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/chest.glb | ok | 2001 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/chest_open.glb | ok | 2112 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/crates.glb | ok | 1852 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/depot.glb | HOLES | 8035 | 3 | 3 | 0.90 | 0 | 0.0 |  |
| game/settlements/dungeon_silo.glb | HOLES | 3764 | 42 | 33 | 1.17 | 0 | 0.0 |  |
| game/settlements/dungeon_vault.glb | HOLES | 3764 | 38 | 33 | 1.17 | 0 | 0.0 |  |
| game/settlements/farm_ammo_locker.glb | ok | 1327 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_auger.glb | ok (covered) | 1665 | 2 | 0 | 0.97 | 0 | 0.0 |  |
| game/settlements/farm_barn.glb | ok (covered) | 2763 | 13 | 0 | 1.16 | 0 | 0.0 |  |
| game/settlements/farm_ewe.glb | ok | 984 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_fence.glb | ok | 460 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_floodlight.glb | ok | 956 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_gate.glb | ok | 624 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_grain_truck.glb | ok (covered) | 3228 | 1 | 0 | 1.00 | 0 | 0.0 |  |
| game/settlements/farm_house.glb | ok (covered) | 3364 | 1 | 0 | 0.26 | 0 | 0.0 |  |
| game/settlements/farm_irrigator.glb | HOLES | 2391 | 3 | 1 | 0.96 | 0 | 0.0 |  |
| game/settlements/farm_kennel.glb | ok | 1498 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_notice_board.glb | ok | 1086 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_platform.glb | ok | 2100 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_rail.glb | ok | 833 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_shelterbelt.glb | ok | 2738 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_tank.glb | HOLES | 1481 | 1 | 1 | 0.89 | 0 | 0.0 |  |
| game/settlements/farm_toolbox.glb | ok | 1362 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_ute.glb | ok | 2970 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/farm_weighbridge.glb | HOLES | 1842 | 14 | 7 | 0.52 | 0 | 0.0 |  |
| game/settlements/farm_windmill.glb | HOLES | 2155 | 3 | 2 | 0.43 | 0 | 0.0 |  |
| game/settlements/firepit.glb | ok | 2531 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/header.glb | ok (covered) | 7105 | 2 | 0 | 1.26 | 0 | 0.0 |  |
| game/settlements/heart_wagon.glb | ok (covered) | 12499 | 18 | 0 | 0.90 | 0 | 0.0 |  |
| game/settlements/hide_rack.glb | ok | 1650 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/hide_tent.glb | ok | 2881 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/levy_post.glb | ok (covered) | 7625 | 4 | 0 | 0.70 | 0 | 0.0 |  |
| game/settlements/palisade.glb | ok (covered) | 2409 | 1 | 0 | 0.21 | 0 | 0.0 |  |
| game/settlements/palisade_gate.glb | ok | 4608 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/pen_fence.glb | ok | 1459 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/sacks.glb | ok | 1552 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/silo.glb | ok | 7571 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/silo_inside.glb | ok (covered) | 1698 | 10 | 0 | 0.80 | 0 | 0.0 | 32 empty triangles; 6 left open: the roof hatch |
| game/settlements/supply_cart.glb | ok | 3917 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/tally_table.glb | ok | 2476 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_farm.glb | ok | 5855 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_hall.glb | ok (covered) | 7733 | 6 | 0 | 1.25 | 0 | 0.0 |  |
| game/settlements/town_healer.glb | ok | 4718 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_house.glb | ok | 4305 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_mine.glb | ok (covered) | 6977 | 2 | 0 | 0.40 | 0 | 0.0 |  |
| game/settlements/town_plot.glb | ok | 1458 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_research_hall.glb | ok | 6154 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_smithy.glb | ok | 7705 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_storehouse.glb | ok | 5454 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_trader.glb | HOLES | 5374 | 2 | 1 | 0.40 | 0 | 0.0 |  |
| game/settlements/town_training_yard.glb | ok | 5228 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_war_room.glb | ok | 6554 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/town_wheat_field.glb | ok | 2548 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/war_tent.glb | ok | 6667 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/war_totem.glb | ok | 2292 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/settlements/watchtower.glb | ok (covered) | 3638 | 1 | 0 | 0.28 | 0 | 0.0 |  |
| game/settlements/yurt.glb | ok | 4806 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/spear.glb | ok | 6123 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/staff.glb | ok | 224 | 0 | 0 | 0.00 | 0 | 0.0 | 32 empty triangles |
| game/stonehorn_maul.glb | ok | 5024 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/sword.glb | ok (covered) | 4060 | 2 | 0 | 1.07 | 0 | 0.0 |  |
| game/sythael.glb | ok (covered) | 12784 | 2 | 0 | 0.83 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| game/sythael_blade.glb | ok (covered) | 2886 | 1 | 0 | 0.28 | 0 | 0.0 |  |
| game/sythael_lod.glb | ok (covered) | 6244 | 1 | 0 | 0.34 | 0 | 0.0 |  |
| game/templar_boots.glb | ok | 2263 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_boots_f.glb | ok | 2263 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_boots_f_lod.glb | ok | 844 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_boots_lod.glb | ok | 1242 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_cloak.glb | ok | 6020 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_cloak_f.glb | ok | 6020 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_cloak_f_lod.glb | ok | 602 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_cloak_lod.glb | ok | 602 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_l.glb | ok | 2577 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_l_f.glb | ok | 2577 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_l_f_lod.glb | ok (covered) | 869 | 1 | 0 | 0.33 | 0 | 0.0 |  |
| game/templar_forearm_l_lod.glb | ok | 1503 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_r.glb | ok | 2515 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_r_f.glb | ok | 2515 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_r_f_lod.glb | ok | 980 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_forearm_r_lod.glb | ok | 1518 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_legs.glb | ok | 3366 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_legs_f.glb | ok | 3366 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_legs_f_lod.glb | ok (covered) | 1325 | 1 | 0 | 0.44 | 0 | 0.0 |  |
| game/templar_legs_lod.glb | ok | 1835 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/templar_torso.glb | ok (covered) | 7583 | 5 | 0 | 0.90 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/templar_torso_f.glb | ok (covered) | 7689 | 10 | 0 | 0.90 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| game/templar_torso_f_lod.glb | ok (covered) | 2044 | 1 | 0 | 0.24 | 0 | 0.0 |  |
| game/templar_torso_lod.glb | ok (covered) | 3287 | 3 | 0 | 0.45 | 0 | 0.0 |  |
| game/troll_club.glb | ok | 3094 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_boots.glb | ok | 7611 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/under_boots_f.glb | ok | 7610 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/under_boots_f_lod.glb | ok | 3520 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/under_boots_lod.glb | ok (covered) | 3530 | 1 | 0 | 0.93 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/under_forearm_l.glb | ok | 340 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_forearm_l_f.glb | ok | 513 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_forearm_l_f_lod.glb | ok | 238 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_forearm_l_lod.glb | ok | 160 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_forearm_r.glb | ok | 465 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_forearm_r_f.glb | ok | 471 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 7 seam vertices |
| game/under_forearm_r_f_lod.glb | ok | 218 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 5 seam vertices |
| game/under_forearm_r_lod.glb | ok | 184 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_legs.glb | ok | 2218 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_legs_f.glb | ok | 2070 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_legs_f_lod.glb | ok | 516 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_legs_lod.glb | ok | 553 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_torso.glb | ok | 1728 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_torso_f.glb | ok | 1916 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_torso_f_lod.glb | ok | 478 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/under_torso_lod.glb | ok | 431 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_boots.glb | ok (covered) | 2943 | 1 | 0 | 0.77 | 0 | 0.0 |  |
| game/vanguard_boots_f.glb | ok (covered) | 2943 | 1 | 0 | 0.67 | 0 | 0.0 |  |
| game/vanguard_boots_f_lod.glb | ok | 756 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_boots_lod.glb | ok | 851 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_cloak.glb | ok | 6106 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_cloak_f.glb | ok | 6106 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_cloak_f_lod.glb | ok | 610 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_cloak_lod.glb | ok | 609 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_forearm_l.glb | ok (covered) | 3084 | 1 | 0 | 1.20 | 0 | 0.0 |  |
| game/vanguard_forearm_l_f.glb | ok (covered) | 3084 | 1 | 0 | 1.21 | 0 | 0.0 |  |
| game/vanguard_forearm_l_f_lod.glb | ok | 785 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_forearm_l_lod.glb | ok | 917 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_forearm_r.glb | ok (covered) | 3131 | 2 | 0 | 0.92 | 0 | 0.0 |  |
| game/vanguard_forearm_r_f.glb | ok (covered) | 3131 | 2 | 0 | 0.96 | 0 | 0.0 |  |
| game/vanguard_forearm_r_f_lod.glb | ok | 860 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_forearm_r_lod.glb | ok | 972 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/vanguard_legs.glb | ok | 3072 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/vanguard_legs_f.glb | ok | 3072 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/vanguard_legs_f_lod.glb | ok (covered) | 889 | 2 | 0 | 0.50 | 0 | 0.0 |  |
| game/vanguard_legs_lod.glb | ok (covered) | 970 | 2 | 0 | 0.50 | 0 | 0.0 |  |
| game/vanguard_torso.glb | ok (covered) | 7051 | 4 | 0 | 0.47 | 0 | 0.0 | 7 empty triangles; mended 29 Nov: 4 holes closed, 8 seam vertices |
| game/vanguard_torso_f.glb | ok (covered) | 7153 | 13 | 0 | 0.71 | 0 | 0.0 | 7 empty triangles; mended 29 Nov: 2 holes closed, 8 seam vertices |
| game/vanguard_torso_f_lod.glb | ok (covered) | 1784 | 2 | 0 | 0.52 | 0 | 0.0 | mended 29 Nov: 2 holes closed, 5 seam vertices |
| game/vanguard_torso_lod.glb | ok (covered) | 1778 | 2 | 0 | 0.45 | 0 | 0.0 | 1 empty triangles; mended 29 Nov: 1 holes closed, 4 seam vertices |
| game/vell.glb | ok (covered) | 10007 | 6 | 0 | 0.35 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/vell_rig.glb | ok (covered) | 10007 | 6 | 0 | 0.35 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| game/warden.glb | ok (covered) | 12604 | 5 | 0 | 0.50 | 0 | 0.0 | 1 left open: inside the neck, under the head |
| game/warden_body_grip.glb | ok (covered) | 12604 | 2 | 0 | 0.54 | 0 | 0.0 |  |
| game/warden_boots.glb | ok | 2619 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_boots_f.glb | ok | 2619 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_boots_f_lod.glb | ok | 654 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_boots_lod.glb | ok | 654 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_cloak.glb | ok | 5160 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_cloak_f.glb | ok | 5160 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_cloak_f_lod.glb | ok | 516 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_cloak_lod.glb | ok | 516 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_f.glb | ok (covered) | 15811 | 1 | 0 | 0.17 | 0 | 0.0 | 1 left open: inside the neck, under the head |
| game/warden_f_lod.glb | ok (covered) | 1896 | 1 | 0 | 0.17 | 0 | 0.0 | 1 left open: inside the neck, under the head |
| game/warden_female.glb | ok | 5110 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_l.glb | ok | 2861 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_l_f.glb | ok | 2861 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_l_f_lod.glb | ok | 714 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_l_lod.glb | ok | 781 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_r.glb | ok | 1874 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_r_f.glb | ok | 1874 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_r_f_lod.glb | ok | 465 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_r_grip.glb | ok | 1891 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_forearm_r_lod.glb | ok | 472 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_legs.glb | ok (covered) | 2252 | 1 | 0 | 0.18 | 0 | 0.0 |  |
| game/warden_legs_f.glb | ok (covered) | 2252 | 1 | 0 | 0.17 | 0 | 0.0 |  |
| game/warden_legs_f_lod.glb | ok | 559 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_legs_lod.glb | ok | 596 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_lod.glb | ok (covered) | 1511 | 5 | 0 | 0.39 | 0 | 0.0 |  |
| game/warden_male.glb | ok | 4994 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| game/warden_torso.glb | ok (covered) | 4960 | 2 | 0 | 0.39 | 0 | 0.0 | 9 empty triangles; mended 29 Nov: 2 holes closed, 9 seam vertices |
| game/warden_torso_f.glb | ok (covered) | 5067 | 8 | 0 | 0.73 | 0 | 0.0 | 9 empty triangles; mended 29 Nov: 4 holes closed, 9 seam vertices |
| game/warden_torso_f_lod.glb | ok | 1265 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed, 5 seam vertices |
| game/warden_torso_lod.glb | ok | 1245 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 3 seam vertices |
| game/werewolf.glb | ok (covered) | 10012 | 48 | 0 | 0.81 | 0 | 0.0 | mended 29 Nov: 9 holes closed |
| game/werewolf_lod.glb | ok (covered) | 7203 | 41 | 0 | 0.70 | 0 | 0.0 | mended 29 Nov: 19 holes closed |
| game/wolf.glb | ok (covered) | 9008 | 42 | 0 | 0.87 | 0 | 0.0 | mended 29 Nov: 6 holes closed |
| hero/ardan.glb | ok (covered) | 30900 | 32 | 0 | 0.51 | 0 | 0.0 | mended 29 Nov: 9 holes closed |
| hero/bear.glb | ok (covered) | 29882 | 28 | 0 | 0.71 | 0 | 0.0 | mended 29 Nov: 23 holes closed |
| hero/bouda.glb | ok (covered) | 31306 | 8 | 0 | 0.54 | 0 | 0.0 | mended 29 Nov: 7 holes closed |
| hero/haska.glb | ok (covered) | 27968 | 27 | 0 | 0.74 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| hero/head_f0.glb | ok | 78736 | 0 | 0 | 0.00 | 0 | 0.0 | 5460 empty triangles; mended 29 Nov: 6 holes closed, 25 seam vertices |
| hero/head_f1.glb | ok (covered) | 65344 | 35 | 0 | 1.11 | 0 | 0.0 | 824 empty triangles; mended 29 Nov: 11 holes closed, 3 seam vertices |
| hero/head_f2.glb | ok (covered) | 78774 | 8 | 0 | 0.23 | 0 | 0.0 | 184 empty triangles; mended 29 Nov: 7 holes closed |
| hero/head_f3.glb | ok | 75680 | 0 | 0 | 0.00 | 0 | 0.0 | 500 empty triangles; mended 29 Nov: 1 holes closed |
| hero/head_m0.glb | ok (covered) | 78318 | 1 | 0 | 0.22 | 0 | 0.0 | 200 empty triangles; mended 29 Nov: 9 holes closed |
| hero/head_m1.glb | ok (covered) | 67388 | 1 | 0 | 0.15 | 0 | 0.0 | 312 empty triangles; mended 29 Nov: 2 holes closed |
| hero/head_m2.glb | ok (covered) | 65580 | 1 | 0 | 0.18 | 0 | 0.0 | 408 empty triangles; mended 29 Nov: 6 holes closed |
| hero/head_m3.glb | ok (covered) | 59268 | 89 | 0 | 0.70 | 0 | 0.0 | 136 empty triangles; mended 29 Nov: 16 holes closed |
| hero/sentinel_cloak.glb | ok | 24424 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/sentinel_cloak_f.glb | ok | 24424 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/templar_cloak.glb | ok | 24080 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/templar_cloak_f.glb | ok | 24080 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_boots.glb | ok | 25360 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 3 holes closed |
| hero/under_boots_f.glb | ok | 25358 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 2 holes closed |
| hero/under_forearm_l.glb | ok | 5440 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_forearm_l_f.glb | ok | 8208 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_forearm_r.glb | ok | 7462 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 1 holes closed |
| hero/under_forearm_r_f.glb | ok | 7536 | 0 | 0 | 0.00 | 0 | 0.0 | mended 29 Nov: 35 seam vertices |
| hero/under_legs.glb | ok | 34528 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_legs_f.glb | ok | 33004 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_torso.glb | ok | 27648 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/under_torso_f.glb | ok | 30656 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/vanguard_cloak.glb | ok | 24424 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/vanguard_cloak_f.glb | ok | 24424 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/vell.glb | ok (covered) | 31321 | 3 | 0 | 0.33 | 0 | 0.0 | mended 29 Nov: 4 holes closed |
| hero/warden.glb | ok (covered) | 50416 | 6 | 0 | 0.48 | 0 | 0.0 | 2 left open: inside the neck, under the head |
| hero/warden_cloak.glb | ok | 20640 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/warden_cloak_f.glb | ok | 20640 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| hero/warden_f.glb | ok (covered) | 63244 | 1 | 0 | 0.16 | 0 | 0.0 | 1 left open: inside the neck, under the head |
| orc.glb | ok | 4692 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| stonehorn_maul.glb | ok | 5024 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| warden_female.glb | ok | 5110 | 0 | 0 | 0.00 | 0 | 0.0 |  |
| warden_male.glb | ok | 4994 | 0 | 0 | 0.00 | 0 | 0.0 |  |
