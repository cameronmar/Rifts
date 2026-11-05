#!/bin/bash
# Builds a race character's cutscene and game models from its Meshy rig.
#
# Usage: tools/races/build_race.sh <race dir> <name> [shipped name]
#   e.g. tools/races/build_race.sh BeastMen bouda_m bouda
# Input, in "3D Assets/Races/<race dir>/3d/<name>/": rigged.glb from
#   python tools/meshy/meshy.py model <dir> --image front/<name>.png --polys 30000
#   python tools/meshy/meshy.py rig <dir> --task <model task id> --height <metres>
# Output:
#   models/hero/<shipped>.glb  the full ~30k mesh, 2K textures, every orc clip
#   models/game/<shipped>.glb  decimated to ~10k, 1K textures, the same clips
# Clips come from the orc foot soldier (retarget_clips.py), so the character
# shares the enemies' walk, idle, attack, hit, death and taunt by name.
#
# Four-legged beasts have no Meshy rig: tools/races/build_static.sh.
set -e
cd "$(dirname "$0")/../.."
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
d="3D Assets/Races/$1/3d/$2"
out="${3:-$2}"
CLIPS=app/src/main/assets/models/game/orc_footsoldier.glb
HERO=app/src/main/assets/models/hero
GAME=app/src/main/assets/models/game
TARGET_TRIS=10000

"$B" -b -P tools/warden/retarget_clips.py -- "$CLIPS" "$d/rigged.glb" "$HERO/$out.glb" > "$d/hero.log" 2>&1
tris=$(python -c "
import json,struct,sys
b=open(sys.argv[1],'rb').read(); l=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+l])
print(sum(j['accessors'][p['indices']]['count']//3 for m in j['meshes'] for p in m['primitives']))" "$d/rigged.glb")
ratio=$(python -c "print(min(1.0, $TARGET_TRIS / $tris))")
"$B" -b -P tools/warden/decimate_piece.py -- "$d/rigged.glb" "$d/game_mesh.glb" "$ratio" 1024 > "$d/decimate.log" 2>&1
"$B" -b -P tools/warden/retarget_clips.py -- "$CLIPS" "$d/game_mesh.glb" "$GAME/$out.glb" > "$d/game.log" 2>&1
echo "$out: hero $tris tris, game $(grep -o -- '-> [0-9]* tris' "$d/decimate.log" | head -1)"
