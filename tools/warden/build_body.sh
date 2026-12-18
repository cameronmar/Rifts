#!/usr/bin/env bash
# Builds one of the player's body types (docs: claude/body-types.md, Cameron 18 Dec 2026: four bodies per
# gender, each a whole Meshy person like the Proctor, recoloured for skin and hair, with tattoos) into the
# files the engine loads for a player body (Renderer::loadPlayerBody):
#   models/game/<name>.glb            ~15k triangles, 2048 maps, every Warden clip, finger bones
#   models/game/<name>_lod.glb        small figures
#   models/game/<name>_sockets.json   the sword hand's grip (and the gloves' weapon socket from the refit)
#   models/game/<name>_fingers.json   the finger bones' rest data
#   models/game/<name>_stances.json   how the arms hold each weapon type
#   models/game/<name>_regions.png    skin / hair / eyes recolour map (means printed: Renderer's body table)
#   every armour set but "under" refitted onto it: <piece><suffix>.glb (+ _lod), <set>_gear<suffix>.json
# The body wears its own clothes (sleeveless top, trousers, boots), so the "under" set is not refitted:
# an empty slot shows the body's own.
#
# Input, in "3D Assets/Characters/Bodies/<dir>/": model/ (meshy.py model --detail --polys 30000 --pose a-pose,
# its tex_*.png) and rig/rigged.glb (meshy.py rig --height 1.82 men, 1.70 women).
#
# Usage: tools/warden/build_body.sh <dir> [--install]
#   e.g. tools/warden/build_body.sh m_athletic --install   -> body_m_athletic.glb, suffix _m_athletic
# Blender jobs one at a time (7.4 GB PC).
set -euo pipefail
DIR="$1"; INSTALL="${2:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
SRC="$ROOT/3D Assets/Characters/Bodies/$DIR"
W="$SRC/build"; mkdir -p "$W"
G="$ROOT/app/src/main/assets/models/game"
NAME="body_$DIR"; SUF="_$DIR"
TARGET_TRIS=15000
log() { echo "$(date +%H:%M:%S) [$NAME] $*"; }

log "game mesh: decimate to ~$TARGET_TRIS triangles, 2048 maps, normal map"
tris=$(python -c "
import json,struct,sys
b=open(sys.argv[1],'rb').read(); l=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+l])
print(sum(j['accessors'][p['indices']]['count']//3 for m in j['meshes'] for p in m['primitives']))" "$SRC/rig/rigged.glb")
ratio=$(python -c "print(min(1.0, $TARGET_TRIS / $tris))")
python "$HERE/decimate_piece.py" "$SRC/rig/rigged.glb" "$W/mesh.glb" "$ratio" 2048 > "$W/decimate.log" 2>&1
python "$HERE/add_normal_map.py" "$W/mesh.glb" "$SRC/model/tex_normal.png" "$W/mesh_n.glb" 2048 > "$W/normal.log" 2>&1
echo "  $tris -> $(grep -o -- '-> [0-9]* tris' "$W/decimate.log" | head -1)"

log "the Warden's clips"
"$B" -b -P "$HERE/retarget_clips.py" -- "$G/warden.glb" "$W/mesh_n.glb" "$W/clips.glb" > "$W/retarget.log" 2>&1
grep -E "hip height ratio" "$W/retarget.log" | sed 's/\[.*//' || true

log "sword hand, then fingers"
python "$HERE/grip_hand.py" "$W/clips.glb" "$W/grip.glb" "$W/grip_sockets.json" > "$W/grip.log" 2>&1
python "$HERE/uncurl_hand.py" --socket "$W/grip_sockets.json" "$W/grip.glb" "$W/open.glb" > "$W/uncurl.log" 2>&1
python "$HERE/finger_rig.py" "$W/open.glb" "$W/fingered.glb" "$W/${NAME}_fingers.json" > "$W/fingers.log" 2>&1

log "refit the armour sets (not under)"
mans=()
for s in warden vanguard sentinel templar; do [ -f "$G/${s}_gear.json" ] && mans+=("$G/${s}_gear.json"); done
"$B" -b -P "$HERE/refit_gear.py" -- "$G/warden.glb" "$W/fingered.glb" "$G" "$W/body.glb" "$W/${NAME}_sockets.json" "$SUF" "${mans[@]}" \
    > "$W/refit.log" 2>&1
tail -3 "$W/refit.log" | sed 's/^/  /'
pairs=()
for p in "$G"/*"$SUF".glb; do
  base="${p%$SUF.glb}.glb"
  case "$p" in *_lod"$SUF".glb) continue;; esac
  [ -f "$base" ] && pairs+=("$base" "$p")
done
python "$HERE/weld_refit.py" "${pairs[@]}" > "$W/weld.log" 2>&1 || echo "  (weld_refit: see weld.log)"
for ((i=1; i<${#pairs[@]}; i+=2)); do
  p="${pairs[$i]}"   # make_lod writes <piece>_lod.glb beside it
  python "$HERE/make_lod.py" 0.25 "$p" > /dev/null 2>&1 || echo "  (no lod for $(basename "$p"))"
done
echo "  $(( ${#pairs[@]} / 2 )) pieces refitted"

log "stances, recolour map, LOD, GPU order"
"$B" -b -P "$HERE/stance.py" -- "$W/body.glb" "$W/${NAME}_sockets.json" "$G" "$W/${NAME}_stances.json" "$W/stances.png" \
    > "$W/stance.log" 2>&1 || echo "  (stance.py failed: see stance.log)"
python "$HERE/region_body.py" "$W/body.glb" "$W/${NAME}_regions.png" > "$W/regions.log" 2>&1   # (bare skin and head hair only)
grep "region mean luma" "$W/regions.log" | sed 's/^/  /'
# The engine's per-body numbers: the regions' mean luminance (the recolour reference) and the height.
python -c "
import ast,json,re,sys
line=[l for l in open(sys.argv[1]) if 'region mean luma' in l][-1]
means=[float(x) for x in re.findall(r'[0-9.]+', line.split(':',1)[1])][:3]
json.dump({'luma':means,'height':float(sys.argv[3])}, open(sys.argv[2],'w'))" "$W/regions.log" "$W/${NAME}_look.json" \
    "$(case "$DIR" in m_lean) echo 1.86;; m_broad) echo 1.82;; m_heavy) echo 1.84;; f_lean) echo 1.74;; f_strong) echo 1.72;;
          f_sturdy) echo 1.68;; f2_agile|f2_toned) echo 1.70;; f2_warrior) echo 1.72;; f2_amazon) echo 1.80;; f_*) echo 1.70;; *) echo 1.80;; esac)"   # [placeholder heights, metres]
python "$HERE/tattoo_bake.py" "$W/body.glb" "$W/${NAME}_regions.png" "$W/${NAME}_tattoo.png" | sed 's/^/  /' \
    || echo "  (tattoo_bake failed)"
python "$HERE/pad_textures.py" "$W/body.glb" > /dev/null 2>&1 || true
cp "$W/body.glb" "$W/${NAME}.glb"; python "$HERE/reorder_mesh.py" "$W/${NAME}.glb" > /dev/null
python "$HERE/cover_close.py" "$W/${NAME}.glb" "$W/${NAME}.glb" | sed 's/^/  /'   # specks of the body through thin cloth
python "$HERE/make_lod.py" 0.12 "$W/${NAME}.glb" > /dev/null 2>&1 || echo "  (body lod failed)"   # -> ${NAME}_lod.glb

if [ "$INSTALL" = "--install" ]; then
  log "install"
  for f in "$NAME.glb" "${NAME}_lod.glb" "${NAME}_sockets.json" "${NAME}_fingers.json" "${NAME}_stances.json" "${NAME}_regions.png" "${NAME}_look.json" "${NAME}_tattoo.png"; do
    [ -f "$W/$f" ] && cp "$W/$f" "$G/$f" || echo "  missing $f"
  done
fi
log "done"
