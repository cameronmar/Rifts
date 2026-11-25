#!/bin/sh
# The Canterbury farm's pieces (pieces.json farm_*, chest*) for the phone: each Meshy
# original decimated (decimate_static.py, by how often it repeats) and stripped to its
# colour texture (strip_textures.py). GAMEPLAY_UPGRADE_1 step 4.
# Usage: tools/settlements/build_farm.sh [name ...]
cd "$(dirname "$0")/../.."
BLENDER="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
out=app/src/main/assets/models/game/settlements
tmp="${TMPDIR:-/tmp}/farm_dec"
mkdir -p "$tmp"
ratio_of() {
  case $1 in
    farm_fence|farm_ewe) echo 0.2 ;;
    farm_floodlight|farm_rail|farm_gate) echo 0.3 ;;
    farm_shelterbelt|farm_irrigator|farm_grain_truck|farm_ute|farm_platform) echo 0.35 ;;
    farm_toolbox|farm_ammo_locker|farm_notice_board|chest|chest_open) echo 0.5 ;;
    *) echo 0.45 ;;
  esac
}
names="$*"
[ -z "$names" ] && names=$(ls "3D Assets/Settlements" | grep -E '^(farm_|chest)')
for n in $names; do
  src="3D Assets/Settlements/$n/model/model.glb"
  [ -f "$src" ] || { echo "no model for $n"; continue; }
  case $n in farm_house|farm_barn|farm_grain_truck|farm_irrigator|farm_shelterbelt) px=1024 ;; *) px=512 ;; esac
  # (gltfpack, not decimate_static.py's Blender Decimate: that cracked every piece open along its UV seams.)
  python tools/warden/decimate_piece.py "$src" "$tmp/$n.glb" "$(ratio_of $n)" 4096 | sed 's/, images.*//'
  python tools/warden/strip_textures.py "$tmp/$n.glb" "$out/$n.glb" $px >/dev/null
done
