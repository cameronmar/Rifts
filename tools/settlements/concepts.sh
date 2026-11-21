#!/bin/sh
# Concept images for every settlement piece in pieces.json (Meshy text-to-image),
# into "3D Assets/Settlements/<name>/concept.png". Skips pieces that already have one.
# Usage: tools/settlements/concepts.sh [name ...]
cd "$(dirname "$0")/../.."
export MESHY_API_KEY="${MESHY_API_KEY:-$(powershell -NoProfile -Command '[Environment]::GetEnvironmentVariable("MESHY_API_KEY","User")' | tr -d '\r')}"
names="$*"
[ -z "$names" ] && names=$(python tools/settlements/piece_info.py names)   # pieces.json and kits.json
running=0
for n in $names; do
  out="3D Assets/Settlements/$n/concept.png"
  [ -f "$out" ] && continue
  mkdir -p "3D Assets/Settlements/$n"
  prompt=$(python tools/settlements/piece_info.py prompt "$n")
  python tools/meshy/meshy.py image "$out" --prompt "$prompt" --aspect 1:1 &
  sleep 2
  running=$((running + 1))
  [ $((running % 8)) -eq 0 ] && wait   # Meshy limits how many tasks run at once: eight at a time
done
wait
