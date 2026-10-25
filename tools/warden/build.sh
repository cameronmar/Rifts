#!/usr/bin/env bash
# Rebuilds warden.glb (+ sword.glb beside it) from the Meshy export.
# Usage: build.sh <warden_anims.glb> <out.glb> [workdir]
set -euo pipefail
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
HERE="$(cd "$(dirname "$0")" && pwd)"; IN="$1"; OUT="$2"; T="${3:-$(mktemp -d)}"
run() { "$B" -b --factory-startup -P "$HERE/$1" -- "${@:2}" 2>&1 | grep -E "^(sword|small|true|cut|cloth|sleeve|welded|removed|stretched|smoothed|hem|TOTAL|selected|blended|undersuit|split|skin|hand)" || true; }
run fix_sword.py   "$IN"           "$T/1_sword.glb" 0.045   # sword rigid to RightHand
run arm_fix.py     "$T/1_sword.glb" "$T/2_arm.glb"           # only sleeves/hands follow arms; cape -> torso
run grip_cloak.py  "$T/2_arm.glb"   "$T/3_grip.glb" 55       # sword grip + cloth (R) / sleeve (G) weights
run clean_sword.py "$T/3_grip.glb"  "$T/4_clean.glb"         # weld seams, cut sword bridges, hand shards
cur="$T/4_clean.glb"
for pass in 1 2; do                                          # measure stretch over every clip, fix, repeat
  run stretch.py     "$cur" "$T/stretch$pass.json"
  run fix_stretch.py "$cur" "$T/stretch$pass.json" "$T/5_stretch$pass.glb"
  cur="$T/5_stretch$pass.glb"
done
for pass in 1 2; do                                          # soften remaining hard seams (no cuts)
  run stretch.py     "$cur" "$T/seam$pass.json"
  run blend_seams.py "$cur" "$T/seam$pass.json" "$T/5_seam$pass.glb"
  cur="$T/5_seam$pass.glb"
done
run hem.py "$cur" "$T/6_hem.glb"                             # loose scraps around the hem
# The sword becomes its own resource (RightHand joint-local), removed from the body.
run skin_verts.py "$T/6_hem.glb" "$T/skin_uvs.json"           # fingers fused to the grip stay off the sword
python -I "$HERE/extract_weapon.py" "$T/6_hem.glb" "$(dirname "$OUT")/sword.glb" "$T/sword_verts.json" "$T/skin_uvs.json"
"$B" -b --factory-startup -P "$HERE/remove_verts.py" -- "$T/6_hem.glb" "$T/sword_verts.json" "$T/7_nosword.glb" 2>&1 | grep -E "^removing" || true
# After the sword is out: split_limbs makes some hand vertices 100% RightHand,
# which extract_weapon would otherwise mistake for sword.
run split_limbs.py "$T/7_nosword.glb" "$T/8_split.glb"       # hands/sleeves no longer share weights with the thighs
run hands.py "$T/8_split.glb" "$T/9_hands.glb" "$T/6_hem.glb"             # solid fist on the sword hand, core in the other
run undersuit.py "$T/9_hands.glb" "$OUT"                   # dark inner body so gaps never show background
run stretch.py "$OUT" "$T/final.json"
