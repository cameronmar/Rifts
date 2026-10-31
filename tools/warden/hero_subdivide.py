"""Makes a hero (close-up) model from a game model: every triangle split in
four, the new corners bowed out along the surface's curve.

The split is Phong tessellation: a new point starts at its edge's middle and
moves to the average of its projections onto the two end corners' tangent
planes (by ALPHA), so flat stretches stay flat and curved ones round out -
the shoulders, skull and jaw lose their facets. The original corners stay
where they are, so everything fitted to the game model (gear, heads,
underclothes, cover bits, sockets) still fits the hero one.

Everything else carries over: skin, nodes and animations byte for byte; a
new point takes its edge's average UV, normal and tangent, its two corners'
joint weights (the four strongest), and the cover bits both corners share
(COLOR_0/1 blue and alpha - a hidden triangle stays hidden). Corners split
across a UV seam are moved as one (welded by position), so seams stay shut.

Usage: python hero_subdivide.py <game.glb> <hero.glb> [levels=1] [alpha=0.75]
"""
import sys
import numpy as np
from glbio import Glb

ALPHA = 0.75


def subdivide(P, N, I, attrs, alpha):
    """One level. P, N (n,3); I (t,3); attrs: name -> (array, rule)."""
    _, weld = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    weld = weld.ravel()
    # Shared normals per welded corner, so both sides of a seam bow alike.
    acc = np.zeros((weld.max() + 1, 3)); np.add.at(acc, weld, N)
    Nw = acc / np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
    mids = {}
    newP, newA = [P], {k: [a] for k, (a, _) in attrs.items()}
    pending = []
    def mid(i, j):
        key = (min(i, j), max(i, j))
        if key not in mids:
            mids[key] = len(P) + len(pending)
            pending.append(key)
        return mids[key]
    out = []
    for a, b, c in I:
        ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
        out += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
    E = np.array(pending)
    pa, pb = P[E[:, 0]], P[E[:, 1]]
    na, nb = Nw[weld[E[:, 0]]], Nw[weld[E[:, 1]]]
    m = (pa + pb) / 2
    proj = lambda q, p, n: q - ((q - p) * n).sum(1, keepdims=True) * n
    curved = (proj(m, pa, na) + proj(m, pb, nb)) / 2
    newP.append((1 - alpha) * m + alpha * curved)
    for k, (arr, rule) in attrs.items():
        x, y = arr[E[:, 0]], arr[E[:, 1]]
        if rule == "avg":
            v = (x + y) / 2
        elif rule == "unit":
            v = x + y
            v[:, :3] /= np.maximum(np.linalg.norm(v[:, :3], axis=1, keepdims=True), 1e-9)
            if v.shape[1] == 4: v[:, 3] = x[:, 3]   # tangent handedness
        elif rule == "and":   # COLOR: red/green averaged, blue/alpha cover bits shared by both
            v = (x + y) / 2
            v[:, 2:] = np.bitwise_and(x[:, 2:].astype(np.int64), y[:, 2:].astype(np.int64))
        elif rule == "joints":
            continue   # with weights below
        newA[k].append(v)
    if "JOINTS_0" in attrs:
        J, W = attrs["JOINTS_0"][0], attrs["WEIGHTS_0"][0]
        nj, nw = [], []
        for i, j in E:
            d = {}
            for jj, ww in zip(list(J[i]) + list(J[j]), list(W[i] / 2) + list(W[j] / 2)):
                if ww > 0: d[int(jj)] = d.get(int(jj), 0) + ww
            top = sorted(d.items(), key=lambda kv: -kv[1])[:4]
            s = sum(w for _, w in top) or 1
            nj.append([t[0] for t in top] + [0] * (4 - len(top)))
            nw.append([t[1] / s for t in top] + [0] * (4 - len(top)))
        newA["JOINTS_0"].append(np.array(nj)); newA["WEIGHTS_0"][-1:] = [np.array(nw)]
    P2 = np.concatenate(newP)
    A2 = {k: np.concatenate(v) for k, v in newA.items()}
    return P2, np.array(out), A2


def main():
    args = sys.argv[1:]
    src, dst = args[:2]
    levels = int(args[2]) if len(args) > 2 else 1
    alpha = float(args[3]) if len(args) > 3 else ALPHA
    g = Glb(src); J = g.json
    pr = J["meshes"][0]["primitives"][0]
    assert len(J["meshes"]) == 1 and len(J["meshes"][0]["primitives"]) == 1 and "targets" not in pr
    at = pr["attributes"]
    P = np.array(g.read(at["POSITION"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    rules = {"NORMAL": "unit", "TANGENT": "unit", "TEXCOORD_0": "avg", "TEXCOORD_1": "avg",
             "JOINTS_0": "joints", "WEIGHTS_0": "avg", "COLOR_0": "and", "COLOR_1": "and"}
    attrs, meta = {}, {}
    for k, acc in at.items():
        if k == "POSITION": continue
        assert k in rules, "no rule for " + k
        a = J["accessors"][acc]
        rows = np.array(g.read(acc), dtype=float)   # (normalized ints read as 0..1)
        if rules[k] == "and":
            rows = np.round(rows * 255)   # colours carry their bits as byte / 255
        attrs[k] = (rows, rules[k]); meta[k] = a
    N = attrs["NORMAL"][0] if "NORMAL" in attrs else np.zeros_like(P)
    t0 = len(I)
    for _ in range(levels):
        P, I, A = subdivide(P, attrs["NORMAL"][0][:, :3] if "NORMAL" in attrs else N, I, attrs, alpha)
        attrs = {k: (A[k], r) for k, (_, r) in attrs.items()}
    # Write: new accessors, same component types as the source.
    at["POSITION"] = g.append([tuple(map(float, p)) for p in P], 5126, "VEC3", 34962)
    J["accessors"][at["POSITION"]]["min"] = P.min(0).tolist()
    J["accessors"][at["POSITION"]]["max"] = P.max(0).tolist()
    for k, (arr, rule) in attrs.items():
        a = meta[k]; comp = a["componentType"]
        if rule == "and": arr = arr / 255.0
        if comp == 5126:
            rows = [tuple(map(float, r)) for r in arr]
        else:
            if a.get("normalized"): arr = arr * {5121: 255, 5123: 65535}[comp]
            rows = [tuple(int(x) for x in r) for r in np.round(arr)]
        idx = g.append(rows, comp, a["type"], 34962)
        if a.get("normalized"): J["accessors"][idx]["normalized"] = True
        at[k] = idx
    comp = 5123 if len(P) < 65536 else 5125
    pr["indices"] = g.append([int(x) for x in I.ravel()], comp, "SCALAR", 34963)
    g.save(dst)
    print("hero_subdivide: %s %d -> %d triangles, %d vertices -> %s" % (src, t0, len(I), len(P), dst))


if __name__ == "__main__":
    main()
