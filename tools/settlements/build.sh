#!/bin/sh
# Builds the game's settlement pieces from the Meshy originals:
# "3D Assets/Settlements/<name>/model/model.glb" -> app/src/main/assets/models/game/settlements/<name>.glb
# keeping only the colour texture, as JPEG (1024 px for the big, close-seen
# pieces, 512 for the rest). Props normalises size and base at load.
cd "$(dirname "$0")/../.."
out=app/src/main/assets/models/game/settlements
mkdir -p "$out"
for d in "3D Assets/Settlements"/*/; do
  n=$(basename "$d")
  case $n in *_v1|*_bad) continue ;; esac   # earlier takes kept for reference
  [ -f "$d/model/model.glb" ] || continue
  case $n in heart_wagon|yurt|palisade|war_tent|palisade_gate|cage_wagon|silo|depot|header) px=1024 ;; *) px=512 ;; esac
  python tools/warden/strip_textures.py "$d/model/model.glb" "$out/$n.glb" $px
done
