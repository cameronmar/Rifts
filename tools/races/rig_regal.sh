#!/bin/bash
# Rigs and keys the Regal Beasts (BUILD_ORDER step 7) from their static game models with
# wolf_rig.py: models/game/<name>.glb -> models/game/<name>_rig.glb. They are rigged at wolf
# size (withers 0.80 m); the engine scales each to its height (Renderer, kRegalRigs).
# Usage: tools/races/rig_regal.sh [name ...]   (default: haska ardan vell bear)
set -e
cd "$(dirname "$0")/../.."
B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"
for n in ${@:-haska ardan vell bear}; do
    stride=1.0; drapes=none
    [ "$n" = vell ] && stride=0.55            # an elephant's short, heavy step (her drapes tear on a long one)
    [ "$n" = vell ] || [ "$n" = bear ] && drapes=drapes   # cloth and chains hanging between the legs
    "$B" -b -P tools/races/wolf_rig.py -- "app/src/main/assets/models/game/$n.glb" \
        "app/src/main/assets/models/game/${n}_rig.glb" 999999 0.80 $stride $drapes 2>&1 | grep -E "wolf_rig: (1|wrote|images)"
done
