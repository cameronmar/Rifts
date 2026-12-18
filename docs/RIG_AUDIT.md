# Rig audit (18 Dec 2026)

Cameron: "how about fixing the current rigging on the current characters?"

## The tools
- `python tools/rig/rig_audit.py [--only name] [--json out.json]`: poses every rigged character (models/game and
  models/hero) through every clip of its own, 8 frames each, and measures the skinned mesh against its rest:
  **crush** (triangles under a quarter of their rest area: a joint folding in on itself, a twisting wrist),
  **stretch** (over three times their rest area: skin pulled into webs and spikes), as a share of the surface, with
  the joint they hang on; and in the standing clips how far the feet sink or float. Clips borrowed from other rigs
  (`SkeletalModel::learn`) aren't checked; low-detail versions (`_lod`) have no clips of their own and aren't either.
- `python tools/rig/rig_render.py MODEL CLIP TIME out.png`: draws that frame front and side, crushed triangles red,
  stretched blue, to look at.
- `python tools/rig/rig_fix.py MODEL...`: smooths the bone weights only in the patches the audit flags (and a ring
  round them), keeping vertices in one place together (no tears) and four bones each. The model is audited again
  and kept only if its worst clip is better and no clip got worse by more than 0.2%.

## What was found (31 models)
Worst first, the worst clip of each: Vell's run (the neck/chest pulled into a spike, 4.2%), the Fallen's attack
(the mane and hood dragged by the arms, 3.8%), kobolds' and loyalists' rolls (the hips folding, 3.4% and 2.9%), the
bear's run (3.5%), the wolf's second bite (the skin between the front legs webbing, a sheet off a front paw, 3.0%),
Haska (2.6%), the werewolf, bog lizards, orcs and the rest under 2.5%. The Warden (both) is among the cleanest
(1.3-1.5%). No feet sink or float more than a few centimetres.

## Fixed (kept)
| Model | Worst before | After |
|---|---|---|
| game/wolf.glb (and Old Grey) | 2.99% | 1.07% |
| game/vell_rig.glb | 4.16% | 2.14% |
| game/fallen.glb | 3.84% | 3.42% |
| game/bear_rig.glb | 3.46% | 2.63% |
| game/haska_rig.glb | 2.61% | 0.45% |
| game/frost_troll.glb | 1.74% | 1.42% |
| game/sythael.glb | 1.71% | 1.16% |
| hero/werewolf, hero/bog_lizard, hero/orc_footsoldier, hero/bouda | 1.9-2.4% | 1.2-2.0% |

The wolf was looked at before and after: the sheet off the paw is gone and the web between the legs mostly so.

## Not fixed
Smoothing made something else worse, so these were left: the kobold, loyalist, werewolf (game), bog lizard (game),
orcs (game), lizard men, Ardan, the Fallen's menu model. Most of what's left is the hip folding in rolls and deep
crouches, which weights alone can't mend: it wants corrective shapes or a remodel (the Meshy list).
The Warden wasn't touched: its armour pieces are separate meshes fitted to the body's weights.
