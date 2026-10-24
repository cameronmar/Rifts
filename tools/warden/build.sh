#!/usr/bin/env bash
# Rebuilds warden.glb (+ sword.glb beside it) from the Meshy export.
# Usage: build.sh <warden_anims.glb> <out.glb> [workdir]
set -euo pipefail
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
HERE="$(cd "$(dirname "$0")" && pwd)"; IN="$1"; OUT="$2"; T="${3:-$(mktemp -d)}"
run() { "$B" -b --factory-startup -P "$HERE/$1" -- "${@:2}" 2>&1 | grep -E "^(sword|small|true|cut|cloth|sleeve|welded|removed|stretched|smoothed|hem|TOTAL|selected)" || true; }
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
run hem.py "$cur" "$T/6_hem.glb"                             # loose scraps around the hem
# The sword becomes its own resource (RightHand joint-local), removed from the body.
python -I "$HERE/extract_weapon.py" "$T/6_hem.glb" "$(dirname "$OUT")/sword.glb" "$T/sword_verts.json"
"$B" -b --factory-startup -P "$HERE/remove_verts.py" -- "$T/6_hem.glb" "$T/sword_verts.json" "$OUT" 2>&1 | grep -E "^removing" || true
run stretch.py "$OUT" "$T/final.json"
