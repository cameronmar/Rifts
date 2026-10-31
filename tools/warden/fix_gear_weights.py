"""Drops the stray weights gear pieces pick up from the A-pose body.

gear_fit.py copies each gear vertex's weights from the nearest body vertex.
In A-pose the elbows hang beside the waist and the hands beside the thighs,
so some cuirass flank vertices copy arm weights and some bracer vertices
copy thigh/hip weights; in a swing those edges tear open by up to a metre
(gear_stretch.py shows it). Rules, per piece:

  torso      below the shoulders, arm-chain weight survives only on
             vertices close to the arm bones (the sleeves); further out it
             fades to nothing (the flanks). Pauldrons, above, are untouched.
  forearm_*  only that side's arm chain may move a bracer.
  every piece: loose islands under 30 triangles (floor flecks under the
             cloak, bridge fragments, specks at the hood) are dropped.

Removed weight goes to the spine joint at the vertex's height (torso) or
to that side's forearm (bracer).

Usage: python fix_gear_weights.py <assets/models/game dir> [name]
"""
import struct, sys
from glbio import Glb, mat_inv

KEEP_NEAR, DROP_FAR = 0.11, 0.14   # metres from the arm bones: full arm weight / none


def seg_dist(p, a, b):
    ab = [b[k] - a[k] for k in range(3)]
    t = sum((p[k] - a[k]) * ab[k] for k in range(3)) / max(1e-9, sum(x * x for x in ab))
    t = max(0.0, min(1.0, t))
    return sum((p[k] - a[k] - ab[k] * t) ** 2 for k in range(3)) ** 0.5


def fix(path, factor_for, fallback_for):
    """factor_for(p, joint_name) -> 0..1 share of that joint's weight to keep."""
    g = Glb(path); J = g.json
    prim = J["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"]); Jn = g.read(prim["JOINTS_0"]); Wt = g.read(prim["WEIGHTS_0"])
    names = [J["nodes"][j]["name"] for j in J["skins"][0]["joints"]]
    J2, W2, changed = [], [], 0
    for p, j, w in zip(P, Jn, Wt):
        kept = [(int(j[c]), w[c] * factor_for(p, names[int(j[c])])) for c in range(4) if w[c] > 0]
        total = sum(v for _, v in kept)
        if total > 0.999 * sum(w):
            J2.append(tuple(int(x) for x in j)); W2.append(tuple(w)); continue
        changed += 1
        # The removed share moves to the fallback joint (renormalising would
        # hand it straight back to the joint it was taken from).
        acc = {}
        for k, v in kept:
            if v > 1e-4: acc[k] = acc.get(k, 0.0) + v
        fb = names.index(fallback_for(p))
        acc[fb] = acc.get(fb, 0.0) + sum(w) - total
        kept = list(acc.items())
        s = sum(v for _, v in kept)
        kept = sorted(kept, key=lambda kv: -kv[1])[:4] + [(0, 0.0)] * (4 - min(4, len(kept)))
        J2.append(tuple(k for k, _ in kept)); W2.append(tuple(v / s for _, v in kept))
    g.write(prim["WEIGHTS_0"], W2)
    a, n, fmt, off, st = g._layout(prim["JOINTS_0"])
    for k, r in enumerate(J2):
        struct.pack_into("<%d%s" % (n, fmt), g.bin, off + k * st, *r)
    g.save(path)
    print("fix_gear_weights: %s - %d of %d vertices reweighted" % (path.split("/")[-1], changed, len(P)))
    return g


def cut_bridges(g, path, names, below_y):
    prim = g.json["meshes"][0]["primitives"][0]
    P = g.read(prim["attributes"]["POSITION"]); Jn = g.read(prim["attributes"]["JOINTS_0"])
    Wt = g.read(prim["attributes"]["WEIGHTS_0"]); idx = g.read(prim["indices"])
    arm = {k for k, n in enumerate(names) if n.endswith(("Arm", "ForeArm", "Hand"))}
    led = [sum(w[c] for c in range(4) if int(j[c]) in arm) > 0.5 for j, w in zip(Jn, Wt)]
    keep = []
    for t in range(0, len(idx) - 2, 3):
        tri = idx[t:t + 3]
        if all(P[v][1] < below_y for v in tri) and len({led[v] for v in tri}) > 1: continue
        keep += tri
    a, n, fmt, off, st = g._layout(prim["indices"])
    for k, v in enumerate(keep):
        struct.pack_into("<" + fmt, g.bin, off + k * st, v)
    a["count"] = len(keep)
    a.pop("min", None); a.pop("max", None)
    g.save(path)
    print("fix_gear_weights: %s - cut %d bridge triangles below y=%.2f"
          % (path.split("/")[-1], (len(idx) - len(keep)) // 3, below_y))


def smooth_weights(g, path, in_region, iterations=12):
    prim = g.json["meshes"][0]["primitives"][0]
    P = g.read(prim["attributes"]["POSITION"]); Jn = g.read(prim["attributes"]["JOINTS_0"])
    Wt = g.read(prim["attributes"]["WEIGHTS_0"]); idx = g.read(prim["indices"])
    # Weld by position: Meshy splits vertices along UV seams.
    weld, key_of = {}, []
    for p in P:
        key_of.append(weld.setdefault(tuple(round(x, 5) for x in p), len(weld)))
    nbr = [set() for _ in weld]
    for t in range(0, len(idx) - 2, 3):
        tri = [key_of[v] for v in idx[t:t + 3]]
        for a in tri:
            nbr[a].update(b for b in tri if b != a)
    W = [None] * len(weld)
    for v, (j, w) in enumerate(zip(Jn, Wt)):
        if W[key_of[v]] is None:
            W[key_of[v]] = {int(j[c]): w[c] for c in range(4) if w[c] > 0}
    region = [False] * len(weld)
    for v, p in enumerate(P):
        if in_region(p): region[key_of[v]] = True
    for _ in range(iterations):
        nxt = list(W)
        for k in range(len(W)):
            if not region[k] or not nbr[k]: continue
            acc = {j: 0.5 * x for j, x in W[k].items()}
            share = 0.5 / len(nbr[k])
            for b in nbr[k]:
                for j, x in W[b].items(): acc[j] = acc.get(j, 0.0) + share * x
            nxt[k] = acc
        W = nxt
    J2, W2 = [], []
    for v in range(len(P)):
        top = sorted(W[key_of[v]].items(), key=lambda kv: -kv[1])[:4]
        s = sum(x for _, x in top) or 1.0
        top += [(0, 0.0)] * (4 - len(top))
        J2.append(tuple(j for j, _ in top)); W2.append(tuple(x / s for _, x in top))
    g.write(prim["attributes"]["WEIGHTS_0"], W2)
    a, n, fmt, off, st = g._layout(prim["attributes"]["JOINTS_0"])
    for k, r in enumerate(J2):
        struct.pack_into("<%d%s" % (n, fmt), g.bin, off + k * st, *r)
    g.save(path)
    print("fix_gear_weights: %s - smoothed weights on %d vertices near the arms"
          % (path.split("/")[-1], sum(region)))


def drop_islands(path, min_tris=30):
    g = Glb(path); prim = g.json["meshes"][0]["primitives"][0]
    P = g.read(prim["attributes"]["POSITION"]); idx = g.read(prim["indices"])
    weld = {}
    key = [weld.setdefault(tuple(round(x, 5) for x in p), len(weld)) for p in P]
    par = list(range(len(weld)))

    def root(a):
        while par[a] != a:
            par[a] = par[par[a]]; a = par[a]
        return a
    for t in range(0, len(idx) - 2, 3):
        a, b, c = (key[v] for v in idx[t:t + 3])
        par[root(a)] = root(b); par[root(b)] = root(c)
    count = {}
    for t in range(0, len(idx) - 2, 3):
        r = root(key[idx[t]]); count[r] = count.get(r, 0) + 1
    keep = []
    for t in range(0, len(idx) - 2, 3):
        if count[root(key[idx[t]])] >= min_tris: keep += idx[t:t + 3]
    if len(keep) == len(idx): return
    a, n, fmt, off, st = g._layout(prim["indices"])
    for k, v in enumerate(keep):
        struct.pack_into("<" + fmt, g.bin, off + k * st, v)
    a["count"] = len(keep)
    a.pop("min", None); a.pop("max", None)
    g.save(path)
    print("fix_gear_weights: %s - dropped %d island triangles" % (path.split("/")[-1], (len(idx) - len(keep)) // 3))


def main():
    out = sys.argv[1].rstrip("/"); name = sys.argv[2] if len(sys.argv) > 2 else "warden"
    g = Glb("%s/%s_torso.glb" % (out, name)); J = g.json
    names = [J["nodes"][j]["name"] for j in J["skins"][0]["joints"]]
    ibm = g.read(J["skins"][0]["inverseBindMatrices"])
    pos = {n: mat_inv(list(m))[12:15] for n, m in zip(names, ibm)}
    arm = {side: [pos[side + "Arm"], pos[side + "ForeArm"], pos[side + "Hand"]] for side in ("Left", "Right")}
    shoulder_y = min(pos["LeftArm"][1], pos["RightArm"][1]) - 0.08

    def side_of(joint):
        for side in ("Left", "Right"):
            if joint in (side + "Arm", side + "ForeArm", side + "Hand"): return side
        return None

    def torso_factor(p, joint):
        side = side_of(joint)
        if not side or p[1] >= shoulder_y: return 1.0
        a, e, h = arm[side]
        d = min(seg_dist(p, a, e), seg_dist(p, e, h))
        return max(0.0, min(1.0, (DROP_FAR - d) / (DROP_FAR - KEEP_NEAR)))

    spine = sorted(((pos[n][1], n) for n in ("Spine02", "Spine01", "Spine")))

    def torso_fallback(p):
        return min(spine, key=lambda yn: abs(yn[0] - p[1]))[1]

    g = fix("%s/%s_torso.glb" % (out, name), torso_factor, torso_fallback)
    # Meshy fused the geared model's elbows to the waist: a bridge of
    # triangles between sleeve and flank that no weighting can keep whole
    # once the arm lifts. Below the elbows, cut triangles that join
    # arm-led and torso-led vertices.
    elbow_y = max(pos["LeftForeArm"][1], pos["RightForeArm"][1]) + 0.03
    cut_bridges(g, "%s/%s_torso.glb" % (out, name), names, elbow_y)
    # The armpit seam (sleeve back meeting the cuirass back) changes owner
    # across one edge; smooth the weights there so it eases over several.
    near_arm = lambda p: p[1] < shoulder_y + 0.06 and min(
        min(seg_dist(p, *arm[s][:2]), seg_dist(p, *arm[s][1:])) for s in arm) < 0.22
    smooth_weights(g, "%s/%s_torso.glb" % (out, name), near_arm)
    for side, tag in (("Left", "l"), ("Right", "r")):
        chain = {side + "Shoulder", side + "Arm", side + "ForeArm", side + "Hand"}
        fix("%s/%s_forearm_%s.glb" % (out, name, tag),
            lambda p, joint, chain=chain: 1.0 if joint in chain else 0.0,
            lambda p, side=side: side + "ForeArm")
    # Skirt panels (gambeson, tassets) that hang between the thighs belong to
    # neither leg: above the knees, the more evenly a vertex sits between the
    # two thigh bones, the more of its thigh weight moves to the hips.
    knee_y = max(pos["LeftLeg"][1], pos["RightLeg"][1])
    thigh = {s: (pos[s + "UpLeg"], pos[s + "Leg"]) for s in ("Left", "Right")}

    def skirt_factor(p, joint):
        if joint not in ("LeftUpLeg", "RightUpLeg") or p[1] <= knee_y: return 1.0
        gap = abs(seg_dist(p, *thigh["Left"]) - seg_dist(p, *thigh["Right"]))
        return min(1.0, gap / 0.08)

    fix("%s/%s_legs.glb" % (out, name), skirt_factor, lambda p: "Hips")
    import json
    for piece in json.load(open("%s/%s_gear.json" % (out, name)))["pieces"].values():
        drop_islands("%s/%s" % (out, piece["file"]))


if __name__ == "__main__":
    main()
