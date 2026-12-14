#!/bin/sh
# Builds the PC game and takes pictures of the UI, one job at a time (a lock: other callers wait their turn;
# the PC has 7.4 GB of RAM and one build or run at once is what it takes).
#   tools/pc/ui_shot.sh OUTDIR "TEST NAME or -" "SCRIPT"
# The script runs from when the test is in (or from the title screen with "-"), e.g.
#   tools/pc/ui_shot.sh /tmp/shots "Forge" "2:open smithy;4:shot a.bmp;5:click 0.5 0.5;7:shot b.bmp;8:quit"
#   tools/pc/ui_shot.sh /tmp/shots - "1:newgame 3;6:shot creator.bmp;7:quit"
# Shots (.bmp) are written in OUTDIR and also saved as .png there; the game's log goes to OUTDIR/rifts_log.txt.
# Verbs: open SCREEN (pause settings inventory character skills journal map smithy forge rankup counter hq
# territory research board dungeons rifts shop cards style death loot building close), click FX FY (fractions
# of the window), guard 1|0 (F held), keydown K / keyup K (a real key by SDL name: f, q, space), key esc|i|c|k|j|m|e, choose N, use, newgame N, live CMD, shot FILE, quit. Nothing is saved.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$1; TEST=$2; SCRIPT=$3
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
LOCK="$ROOT/build-pc/.ui_lock"
python -c "
import os, sys, time
t0 = time.time()
while True:
    try: os.mkdir(sys.argv[1]); break
    except FileExistsError:
        if time.time() - os.path.getmtime(sys.argv[1]) > 900: os.rmdir(sys.argv[1]); continue   # a stale lock
        if time.time() - t0 > 1800: sys.exit('waited 30 min for the lock')
        time.sleep(3)
" "$LOCK" || exit 1
trap 'rmdir "$LOCK" 2>/dev/null' EXIT INT TERM
echo "ui_shot: building..."
sh "$ROOT/tools/pc/build.sh" 2>&1 | grep -E "error|FAILED|Built" | head -40
[ -f "$ROOT/build-pc/rifts_pc.exe" ] || exit 1
ARGS="--size 1280x720 --nosave"
cd "$OUT"
if [ "$TEST" = "-" ]; then timeout 240 "$ROOT/build-pc/rifts_pc.exe" $ARGS --script "$SCRIPT" >/dev/null 2>&1
else timeout 240 "$ROOT/build-pc/rifts_pc.exe" $ARGS --test "$TEST" --script "$SCRIPT" >/dev/null 2>&1; fi
cp "$ROOT/build-pc/rifts_log.txt" "$OUT/rifts_log.txt" 2>/dev/null
python -c "
import glob, os
from PIL import Image
for b in glob.glob('*.bmp'):
    Image.open(b).save(b[:-4] + '.png'); os.remove(b); print('ui_shot: ' + os.path.abspath(b[:-4] + '.png'))
"
grep -E "UI: no|SCRIPT: no" "$OUT/rifts_log.txt" | sort -u | head -20
