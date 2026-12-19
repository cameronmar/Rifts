#!/usr/bin/env bash
# Builds a detailed enemy (Meshy --detail model, rigged by Meshy) into the game's three tiers, the way the
# boar-orc was built (2026-12-04/05, docs in memory detail-models): the old enemy's clips retargeted onto
# the new rig, the sword hand closed round its grip (armed enemies), then
#   hero  : 60k, maps shrunk to 2048, material map (ORM) from Meshy's metal/roughness
#   game  : bake_down 14k, own UVs, 1024 maps baked from the full model + AO, ORM
#   lod   : bake_down 6k, the same, no clips
# every file reordered for the GPU (reorder_mesh.py) and order_check.py run on them.
# Blender jobs run ONE AT A TIME (the PC has 7.4 GB; parallel Blender ran it out of memory, 2026-12-05).
#
# Usage: build_enemy.sh <name> <work dir with rigged.glb + tex_*.png> <old game glb with clips> [armed 0|1] [--install]
#   <name> is the game file name (kobold -> models/game/kobold.glb).
set -euo pipefail
NAME="$1"; W="$2"; OLD="$3"; ARMED="${4:-0}"; INSTALL="${5:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
A="$ROOT/app/src/main/assets/models"
log() { echo "$(date +%H:%M:%S) [$NAME] $*"; }

log "retarget clips from $(basename "$OLD")"
"$B" -b -P "$HERE/retarget_clips.py" -- "$OLD" "$W/rigged.glb" "$W/hero_clips.glb" > "$W/retarget.log" 2>&1
grep -E "hip height ratio|wrote" "$W/retarget.log" | sed 's/\[.*//'

SRC="$W/hero_clips.glb"
if [ "$ARMED" = "1" ]; then
  log "close the sword hand, write the grip socket"
  python "$HERE/grip_hand.py" "$SRC" "$W/hero_grip.glb" "$W/${NAME}_sockets.json" > "$W/grip.log" 2>&1
  SRC="$W/hero_grip.glb"
fi

log "hero tier"
cp "$SRC" "$W/hero_pad.glb"; python "$HERE/pad_textures.py" "$W/hero_pad.glb" > "$W/pad.log" 2>&1
python "$HERE/resize_images.py" "$W/hero_pad.glb" "$W/hero_2k.glb" --px 2048 > "$W/resize.log" 2>&1
python "$HERE/add_orm.py" "$W/hero_2k.glb" "$W/tex_metallic.png" "$W/tex_roughness.png" "$W/hero.glb" --px 2048 > "$W/hero_orm.log" 2>&1

for tier in game:14000 lod:6000; do
  T="${tier%%:*}"; N="${tier##*:}"; mkdir -p "$W/$T"
  log "$T tier: bake_down $N triangles"
  "$B" -b -P "$HERE/bake_down.py" -- "$SRC" "$W/$T/$T.glb" "$N" 1024 > "$W/$T/bake.log" 2>&1
  python "$HERE/add_orm.py" "$W/$T/$T.glb" "$W/$T/$T.metal.png" "$W/$T/$T.rough.png" "$W/$T/${T}_orm.glb" \
      --ao "$W/$T/$T.ao.png" --px 1024 > "$W/$T/orm.log" 2>&1
done
python "$HERE/strip_clips.py" "$W/lod/lod_orm.glb" "$W/lod/lod_noclips.glb"

log "reorder for the GPU"
cp "$W/hero.glb" "$W/final_hero.glb"; cp "$W/game/game_orm.glb" "$W/final_game.glb"; cp "$W/lod/lod_noclips.glb" "$W/final_lod.glb"
for f in final_hero final_game final_lod; do python "$HERE/reorder_mesh.py" "$W/$f.glb" > /dev/null; done
python "$HERE/order_check.py" "$W/final_hero.glb" "$W/final_game.glb" "$W/final_lod.glb" | tail -4

if [ "$INSTALL" = "--install" ]; then
  log "install"
  cp "$W/final_game.glb" "$A/game/$NAME.glb"; cp "$W/final_lod.glb" "$A/game/${NAME}_lod.glb"   # (no hero copy: the game only loads close-ups for the player, 19 Dec)
  if [ "$ARMED" = "1" ]; then cp "$W/${NAME}_sockets.json" "$A/game/${NAME}_sockets.json"; fi
fi
log "done"
