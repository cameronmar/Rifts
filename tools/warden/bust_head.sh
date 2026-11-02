#!/bin/bash
# One head preset from a Meshy bust, both tiers:
#   bust_head.sh <id (m1, f2...)> <bust model.glb> <"" or _f> <work dir for the AO bake>
# hero/head_<id>.glb   the bust fitted to the hero body (head_fit_bust.py), baked AO (bake_ao.py +
#                      apply_ao.py, skin 80%, eyes kept), the neck skirt's texel patch painted flat
#                      (skirt_paint.py), padded, Meshy's 2048 normal map
# game/head_<id>.glb   the same decimated to 30% at 1024 (decimate_piece.py), no AO like the other
#                      game heads; head_<id>_lod.glb (make_lod.py 0.1) for the camp's people
# game/head_<id>_regions.png   the recolour mask (head_mask.py); its luma line is printed last -
#                      put it in heads.json as the preset's luma (headLuma for index 0).
set -e
cd "$(dirname "$0")/../.."
id="$1"; bust="$2"; s="$3"; W="${4:-/tmp}"
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"; T=tools/warden
H=app/src/main/assets/models/hero; G=app/src/main/assets/models/game
mkdir -p "$W"
# The head ends a little above the neck joint; the body's own neck shows below (0.04 m: a man's jaw
# line, 0.01: a woman's - where the busts' necks stop).
cut=0.04; [ "$s" = "_f" ] && cut=0.01
python $T/head_fit_bust.py $H/warden$s.glb "$bust" $H/head_$id.glb 2048 --cut-above $cut
luma=$(python $T/head_mask.py $H/head_$id.glb $G/head_${id}_regions.png 1024 | tail -1)
"$B" -b -P $T/decimate_piece.py -- "$PWD/$H/head_$id.glb" "$PWD/$G/head_$id.glb" 0.3 1024 2>&1 | grep "decimate_piece: wrote"
"$B" -b -P $T/make_lod.py -- 0.1 "$PWD/$G/head_$id.glb" 2>&1 | grep "^lod"
python $T/match_joints.py $G/warden$s.glb $G/head_$id.glb $G/head_${id}_lod.glb   # (Blender re-sorts them)
"$B" -b -P $T/bake_ao.py -- $H/head_$id.glb "$W/head_$id.png" 2048 48 --occluder $H/warden$s.glb --occluder $H/under_torso$s.glb --drop-head 2>&1 | grep "^bake_ao"
python $T/apply_ao.py $H/head_$id.glb "$W/head_$id.png" $H/head_$id.glb 0.65 1.6 --regions $G/head_${id}_regions.png 0.8
python $T/skirt_paint.py $H/head_$id.glb $G/head_${id}_regions.png   # (no-op without a skirt)
python $T/pad_textures.py $H/head_$id.glb
echo "bust_head: $id done - $luma"
