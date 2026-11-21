#!/bin/sh
# Meshy image-to-3D for every settlement piece with a concept and no model yet:
# "3D Assets/Settlements/<name>/concept.png" -> .../model/model.glb (+ textures, views).
# Usage: tools/settlements/models.sh [name ...]
cd "$(dirname "$0")/../.."
export MESHY_API_KEY="${MESHY_API_KEY:-$(powershell -NoProfile -Command '[Environment]::GetEnvironmentVariable("MESHY_API_KEY","User")' | tr -d '\r')}"
names="$*"
[ -z "$names" ] && names=$(python tools/settlements/piece_info.py names)   # pieces.json and kits.json
running=0
for n in $names; do
  d="3D Assets/Settlements/$n"
  [ -f "$d/model/model.glb" ] && continue
  [ -f "$d/concept.png" ] || { echo "no concept for $n"; continue; }
  polys=$(python tools/settlements/piece_info.py polys "$n")
  python tools/meshy/meshy.py model "$d/model" --image "$d/concept.png" --polys "$polys" --pose none &
  sleep 2
  running=$((running + 1))
  [ $((running % 8)) -eq 0 ] && wait   # Meshy limits how many tasks run at once: eight at a time
done
wait
