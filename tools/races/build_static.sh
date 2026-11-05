#!/bin/bash
# Builds a four-legged beast's cutscene and game models from its Meshy mesh
# (no rig: Meshy only rigs two-legged characters, so these stand posed).
#
# Usage: tools/races/build_static.sh <race dir> <name> [shipped name]
#   e.g. tools/races/build_static.sh Regal haska4 haska
# Input: "3D Assets/Races/<race dir>/3d/<name>/model.glb" from
#   python tools/meshy/meshy.py model <dir> --image front/<name>.png --polys 30000 --pose none
# (front/<name>.png is the concept sheet's side profile.)
# Output: models/hero/<shipped>.glb (the full mesh) and models/game/<shipped>.glb (~10k, 1K textures).
set -e
cd "$(dirname "$0")/../.."
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
d="3D Assets/Races/$1/3d/$2"
out="${3:-$2}"
TARGET_TRIS=10000
cp "$d/model.glb" "app/src/main/assets/models/hero/$out.glb"
tris=$(python -c "
import json,struct,sys
b=open(sys.argv[1],'rb').read(); l=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+l])
print(sum(j['accessors'][p['indices']]['count']//3 for m in j['meshes'] for p in m['primitives']))" "$d/model.glb")
ratio=$(python -c "print(min(1.0, $TARGET_TRIS / $tris))")
"$B" -b -P tools/warden/decimate_piece.py -- "$d/model.glb" "app/src/main/assets/models/game/$out.glb" "$ratio" 1024 > "$d/decimate.log" 2>&1
echo "$out: hero $tris tris, game $(grep -o -- '-> [0-9]* tris' "$d/decimate.log" | head -1)"
