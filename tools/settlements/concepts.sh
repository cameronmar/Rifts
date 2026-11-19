#!/bin/sh
# Concept images for every settlement piece in pieces.json (Meshy text-to-image),
# into "3D Assets/Settlements/<name>/concept.png". Skips pieces that already have one.
# Usage: tools/settlements/concepts.sh [name ...]
cd "$(dirname "$0")/../.."
export MESHY_API_KEY="${MESHY_API_KEY:-$(powershell -NoProfile -Command '[Environment]::GetEnvironmentVariable("MESHY_API_KEY","User")' | tr -d '\r')}"
names="$*"
[ -z "$names" ] && names=$(python -c "import json;print(' '.join(json.load(open('tools/settlements/pieces.json'))['pieces']))")
for n in $names; do
  out="3D Assets/Settlements/$n/concept.png"
  [ -f "$out" ] && continue
  mkdir -p "3D Assets/Settlements/$n"
  prompt=$(python -c "import json,sys;d=json.load(open('tools/settlements/pieces.json'));p=d['pieces']['$n'];print(p['prompt']+'. '+d[p.get('style','_style')])")
  python tools/meshy/meshy.py image "$out" --prompt "$prompt" --aspect 1:1 &
  sleep 2
done
wait
