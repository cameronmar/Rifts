#!/bin/sh
# Meshy image-to-3D for every settlement piece with a concept and no model yet:
# "3D Assets/Settlements/<name>/concept.png" -> .../model/model.glb (+ textures, views).
# Usage: tools/settlements/models.sh [name ...]
cd "$(dirname "$0")/../.."
export MESHY_API_KEY="${MESHY_API_KEY:-$(powershell -NoProfile -Command '[Environment]::GetEnvironmentVariable("MESHY_API_KEY","User")' | tr -d '\r')}"
names="$*"
[ -z "$names" ] && names=$(python -c "import json;print(' '.join(json.load(open('tools/settlements/pieces.json'))['pieces']))")
for n in $names; do
  d="3D Assets/Settlements/$n"
  [ -f "$d/model/model.glb" ] && continue
  [ -f "$d/concept.png" ] || { echo "no concept for $n"; continue; }
  polys=$(python -c "import json;print(json.load(open('tools/settlements/pieces.json'))['pieces']['$n']['polys'])")
  python tools/meshy/meshy.py model "$d/model" --image "$d/concept.png" --polys "$polys" --pose none &
  sleep 2
done
wait
