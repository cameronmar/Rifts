"""Sets the town pieces' heights in Settlement.h so each fills its share of a
12 m grid plot (TownSystem.h). Props scales a piece to the given height and
keeps its proportions, so the footprint follows the model: here each model's
bounds (the built game .glb) give the height that makes its widest side the
target width below.

Usage: python tools/settlements/town_heights.py
"""
import os, re, struct, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "warden"))
from glbio import Glb

ROOT = os.path.join(HERE, "..", "..")
GAME = os.path.join(ROOT, "app/src/main/assets/models/game/settlements")
HDR = os.path.join(ROOT, "app/src/main/cpp/Settlement.h")

# widest side on the ground, metres
TARGET = {
    "town_hall": 11.5, "town_house": 5.4, "town_farm": 10.0, "town_wheat": 5.6, "town_mine": 10.5,
    "town_smithy": 10.0, "town_trader": 9.0, "town_storehouse": 6.0, "town_healer": 10.0,
    "town_war_room": 8.5, "town_training_yard": 11.0, "town_research_hall": 8.5, "town_plot": 11.6,
}
FILE = {"town_wheat": "town_wheat_field"}


def bounds(path):
    g = Glb(path)
    lo, hi = [1e9] * 3, [-1e9] * 3
    for m in g.json["meshes"]:
        for prim in m["primitives"]:
            a = g.json["accessors"][prim["attributes"]["POSITION"]]
            for i in range(3):
                lo[i] = min(lo[i], a["min"][i]); hi[i] = max(hi[i], a["max"][i])
    return lo, hi


out = {}
for key, width in TARGET.items():
    lo, hi = bounds(os.path.join(GAME, FILE.get(key, key) + ".glb"))
    h = hi[1] - lo[1]
    widest = max(hi[0] - lo[0], hi[2] - lo[2])
    height = width * h / widest
    out[key] = height
    print("%-20s model %.2f x %.2f x %.2f -> height %.2f m for %.1f m wide" % (key, hi[0] - lo[0], h, hi[2] - lo[2], height, width))

s = open(HDR, encoding="utf-8").read()
a = s.index("// TOWN_HEIGHTS")
b = s.index("// END_TOWN_HEIGHTS")
line_start = s.rfind("\n", 0, a) + 1
indent = s[line_start:a]
body = indent + "// TOWN_HEIGHTS (set from each model's bounds for its footprint on the grid; tools/settlements/town_heights.py)\n"
items = ['{"%s", %.2ff}' % (FILE.get(k, k) if k != "town_wheat" else "town_wheat_field", out[k]) for k in TARGET]
for i in range(0, len(items), 5):
    body += indent + ", ".join(items[i:i + 5]) + ",\n"
s = s[:line_start] + body + indent + s[b:]
open(HDR, "w", encoding="utf-8").write(s)
print("Settlement.h updated")
