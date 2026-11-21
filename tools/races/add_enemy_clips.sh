#!/bin/bash
# Gives the enemies more moves (docs/ENEMY_AI.md): copies Meshy library clips
# from the Warden (the same 24-joint Meshy skeleton) onto each enemy rig, then
# appends just those clips to the shipped enemy files, which keep everything else.
#
# Usage: [SRC=clips.glb CLIPS="A B"] tools/races/add_enemy_clips.sh [file.glb ...]   (default: every rigged enemy)
# Race moves (21 Nov): SRC is tools/races/enemy_moves.glb, Meshy library actions on a Meshy rig of the
# orc (meshy.py rig/anim, merged with merge_clips.py); see build_enemy_moves.sh for which race gets which.
# Files are paths under app/src/main/assets/models/. Running it twice is harmless:
# add_clips.py skips clips a file already has.
set -e
cd "$(dirname "$0")/../.."
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
SRC="${SRC:-app/src/main/assets/models/hero/warden.glb}"   # any GLB on the Meshy skeleton
M=app/src/main/assets/models
TMP="${TMPDIR:-/tmp}/rifts_enemy_clips"
mkdir -p "$TMP"
CLIPS="${CLIPS:-Double_Combo_Attack Charged_Slash Roundhouse_Kick Left_Hook_from_Guard Stand_Dodge Sword_Parry_Backward Roll_Dodge_1}"
FILES="${@:-game/orc_footsoldier.glb game/orc_captain.glb game/frost_troll.glb game/bouda.glb hero/bouda.glb game/kobold.glb game/werewolf.glb game/lizardman.glb game/bog_lizard.glb game/fallen.glb game/sythael.glb}"
for f in $FILES; do
    name=$(basename "$f" .glb)_$(dirname "$f")
    "$B" -b -P tools/warden/retarget_clips.py -- "$SRC" "$M/$f" "$TMP/$name.glb" > "$TMP/$name.log" 2>&1
    (cd tools/warden && python add_clips.py "../../$M/$f" "$TMP/$name.glb" "$TMP/${name}_out.glb" $CLIPS) > "$TMP/${name}_add.log" 2>&1
    cp "$TMP/${name}_out.glb" "$M/$f"
    echo "$f: $(grep -c 'add_clips: ' "$TMP/${name}_add.log") clips added"
done
