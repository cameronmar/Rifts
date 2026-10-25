"""Rebinds folded wings (or anything hanging behind the back) to the torso.

Meshy's auto-rig has no wing bones, so it skins folded wings to whatever is
nearest - the upper wing to the arms, the wingtips to the thighs - and they
flap and stretch with every swing and stride. Everything behind the back
plane (z < BACK_Z; the body faces +z) is moved onto the torso instead:
the chest joint at the top, blending to the hips toward the wingtips, so
the wings ride the body as one rigid piece. A short band in front of the
plane blends from the original weights so the wing roots don't tear.

Wings that spread sideways also reach past the arms at arm depth: with
--limbs, a vertex further than a body-part radius from every bone (scaled
to the model's height) counts as wing too.

Usage: python wing_weights.py <in.glb> <out.glb> [back_z] [blend] [--limbs]
"""
import struct, sys
from glbio import Glb, mat_inv

CHEST, HIPS = "Spine", "Hips"
# Body-part radius around each bone (metres on a 3.6 m model), keyed by the
# bone's start joint: generous, so armour stays with the body.
RADIUS = {"Hips": 0.45, "Spine02": 0.45, "Spine01": 0.45, "Spine": 0.45, "neck": 0.3, "Head": 0.32,
          "LeftShoulder": 0.3, "RightShoulder": 0.3, "LeftArm": 0.26, "RightArm": 0.26,
          "LeftForeArm": 0.2, "RightForeArm": 0.2, "LeftHand": 0.2, "RightHand": 0.2,
          "LeftUpLeg": 0.35, "RightUpLeg": 0.35, "LeftLeg": 0.25, "RightLeg": 0.25,
          "LeftFoot": 0.2, "RightFoot": 0.2}


def seg_dist(p, a, b):
    ab = [b[k] - a[k] for k in range(3)]
    t = sum((p[k] - a[k]) * ab[k] for k in range(3)) / max(1e-9, sum(x * x for x in ab))
    t = max(0.0, min(1.0, t))
    return sum((p[k] - a[k] - ab[k] * t) ** 2 for k in range(3)) ** 0.5


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src, dst = args[0], args[1]
    back_z = float(args[2]) if len(args) > 2 else -0.17
    blend = float(args[3]) if len(args) > 3 else 0.10
    limbs = "--limbs" in sys.argv
    g = Glb(src)
    J = g.json
    prim = J["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"]); Jn = g.read(prim["JOINTS_0"]); Wt = g.read(prim["WEIGHTS_0"])
    names = [J["nodes"][j]["name"] for j in J["skins"][0]["joints"]]
    chest, hips = names.index(CHEST), names.index(HIPS)
    ibm = g.read(J["skins"][0]["inverseBindMatrices"])
    chest_y = mat_inv(list(ibm[chest]))[13]   # the chest joint's bind height
    tip_y = min(p[1] for p in P if p[2] < back_z - blend)
    segs = []
    if limbs:
        node_of = J["skins"][0]["joints"]
        parent = {c: i for i, nd in enumerate(J["nodes"]) for c in nd.get("children", [])}
        pos = [mat_inv(list(m))[12:15] for m in ibm]
        scale = max(p[1] for p in P) / 3.6
        for k, node in enumerate(node_of):
            par = parent.get(node)
            if par in node_of and names[node_of.index(par)] in RADIUS:
                segs.append((pos[node_of.index(par)], pos[k], RADIUS[names[node_of.index(par)]] * scale))
            if names[k] in ("LeftHand", "RightHand", "Head"):
                segs.append((pos[k], pos[k], RADIUS[names[k]] * scale))
    J2, W2, moved = [], [], 0
    for p, j, w in zip(P, Jn, Wt):
        wing = min(1.0, max(0.0, (back_z + blend - p[2]) / blend)) if p[2] < back_z + blend else 0.0
        if segs and wing < 1.0:
            out = min(seg_dist(p, a, b) - r for a, b, r in segs)
            wing = max(wing, min(1.0, max(0.0, out / blend)))
        if wing <= 0.0:
            J2.append(j); W2.append(w); continue
        moved += 1
        t = min(1.0, max(0.0, (p[1] - tip_y) / max(1e-6, chest_y - tip_y)))
        acc = {}
        for c in range(4):
            if w[c] > 0: acc[j[c]] = acc.get(j[c], 0.0) + w[c] * (1.0 - wing)
        acc[chest] = acc.get(chest, 0.0) + wing * t
        acc[hips] = acc.get(hips, 0.0) + wing * (1.0 - t)
        top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(v for _, v in top) or 1.0
        top += [(0, 0.0)] * (4 - len(top))
        J2.append(tuple(k for k, _ in top)); W2.append(tuple(v / s for _, v in top))
    g.write(prim["WEIGHTS_0"], W2)
    a, n, fmt, off, st = g._layout(prim["JOINTS_0"])
    for k, r in enumerate(J2):
        struct.pack_into("<%d%s" % (n, fmt), g.bin, off + k * st, *[int(x) for x in r])
    g.save(dst)
    print("wing_weights: %d of %d vertices onto %s/%s (back plane z=%.2f, wingtips y=%.2f)"
          % (moved, len(P), CHEST, HIPS, back_z, tip_y))


if __name__ == "__main__":
    main()
