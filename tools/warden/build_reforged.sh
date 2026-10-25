#!/usr/bin/env bash
# Rebuilds a "reforged" character - rigged base body + equippable gear
# pieces + grip socket - from its Meshy sources, into app assets.
#
#   body_anims.glb  rigged base body with every clip merged (merge_clips.py,
#                   cast mirrored to the off hand)
#   geared.glb      the matching geared model, unrigged, straight from Meshy
#   body_raw.glb    the base body, unrigged, straight from Meshy
#
# Usage: build_reforged.sh <body_anims.glb> <geared.glb> <body_raw.glb> <assets/models dir> [name] [workdir]
# The Meshy steps that make the inputs are in tools/meshy/meshy.py (image ->
# model -> rig -> anim), see tools/warden/README.md.
set -euo pipefail
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
HERE="$(cd "$(dirname "$0")" && pwd)"
BODY="$1"; GEARED="$2"; RAW="$3"; OUT="$4"; NAME="${5:-warden}"; T="${6:-$(mktemp -d)}"

# Gear pieces + body cover masks (which body each piece hides).
"$B" -b --factory-startup -P "$HERE/gear_fit.py" -- "$BODY" "$GEARED" "$RAW" "$T" "$NAME" 2>&1 | grep -E "^gear:" | cut -c1-160
# Sword hand closed into a grip (body and its glove), socket written.
python "$HERE/grip_hand.py" "$T/${NAME}_body.glb" "$OUT/${NAME}.glb" "$OUT/${NAME}_sockets.json" \
       --also "$T/${NAME}_forearm_r.glb" "$OUT/${NAME}_forearm_r.glb"
for f in "$T"/${NAME}_*.glb; do
    case "$(basename "$f")" in ${NAME}_body.glb|${NAME}_forearm_r.glb) ;; *) cp "$f" "$OUT/";; esac
done
cp "$T/gear.json" "$OUT/${NAME}_gear.json"
# Stray weights copied from the A-pose body (elbows at the waist, hands at the
# thighs) tear gear open in swings - drop them; audit with gear_stretch.py.
python "$HERE/fix_gear_weights.py" "$OUT" "$NAME"
# Per-clip wrist corrections (found with sword_audit.py) ride in the socket file.
if [ -f "$HERE/${NAME}_clip_adjust.json" ]; then
    python - "$OUT/${NAME}_sockets.json" "$HERE/${NAME}_clip_adjust.json" <<'PY'
import json, sys
s = json.load(open(sys.argv[1])); s["RightHand"]["clipAdjust"] = json.load(open(sys.argv[2]))
json.dump(s, open(sys.argv[1], "w"), indent=1)
PY
fi
echo "reforged $NAME -> $OUT"
