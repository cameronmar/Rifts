"""A copy of a body without its finger bones (finger_rig.py's joints 24-43): their weights go back to
the hand, the joints, their nodes and their animation channels are dropped. For fitting a new gear set
(gear_fit.py) and rigging its gloves (finger_rig.py appends finger joints to a hand that has none).

Usage: python strip_fingers.py <body.glb> <out.glb>
"""
import sys
import numpy as np
from glbio import Glb

g = Glb(sys.argv[1]); J = g.json
skin = J["skins"][0]
names = [J["nodes"][j]["name"] for j in skin["joints"]]
keep = [k for k, n in enumerate(names) if not any(f in n for f in ("Thumb", "Index", "Middle", "Ring", "Pinky"))]
assert keep == list(range(len(keep))), "finger joints are not all after the rig's own"
drop_nodes = {skin["joints"][k] for k in range(len(keep), len(names))}
hand = {k: names.index(("Right" if names[k].startswith("Right") else "Left") + "Hand") for k in range(len(keep), len(names))}

for m in J["meshes"]:
    for p in m["primitives"]:
        a = p["attributes"]
        if "JOINTS_0" not in a: continue
        Jt = np.array(g.read(a["JOINTS_0"]), int); W = np.array(g.read(a["WEIGHTS_0"]), float)
        rows_j, rows_w = [], []
        for js, ws in zip(Jt, W):
            w = {}
            for j, x in zip(js, ws):
                if x <= 0: continue
                j = hand.get(int(j), int(j)); w[j] = w.get(j, 0.0) + x
            top = sorted(w.items(), key=lambda kv: -kv[1])[:4]
            tot = sum(x for _, x in top) or 1.0
            top += [(0, 0.0)] * (4 - len(top))
            rows_j.append(tuple(j for j, _ in top)); rows_w.append(tuple(x / tot for _, x in top))
        a["JOINTS_0"] = g.append(rows_j, 5121, "VEC4", 34962)
        a["WEIGHTS_0"] = g.append(rows_w, 5126, "VEC4", 34962)
ibm = g.read(skin["inverseBindMatrices"])[:len(keep)]
skin["joints"] = skin["joints"][:len(keep)]
skin["inverseBindMatrices"] = g.append(ibm, 5126, "MAT4")
for n in J["nodes"]:
    if "children" in n: n["children"] = [c for c in n["children"] if c not in drop_nodes]
for a in J.get("animations", []):
    a["channels"] = [c for c in a["channels"] if c["target"].get("node") not in drop_nodes]
# (The dropped nodes stay in the list, unreferenced - indices elsewhere don't move.)
g.save(sys.argv[2])
print("strip_fingers: %s, %d -> %d joints" % (sys.argv[2].replace("\\", "/").split("/")[-1], len(names), len(keep)))
