"""Recuts a gear piece's neckline along a smooth curve.

gear_fit.py dropped each geared model's head by the nearest bone, which left
the collars of the torso and cloak pieces ragged: thin spikes and shards in
front of the neck and under the beard. Here everything inside an ellipsoid
about the neck (set above and a little ahead of the neck joint) is cut away
along the ellipsoid itself - each triangle the surface crosses is clipped,
its new corners blending their edge's attributes - so the collar ends in a
clean round line. Behind the neck (a hood, the cloak's back) is kept.

Usage: python gear_neck.py <piece.glb> [...]   (in place; torso and cloak pieces,
any body - the neck joint comes from the piece's own skin)
"""
import sys
import numpy as np
from glbio import Glb, mat_inv

# Ellipsoid: centre above / ahead of the neck joint, radii across, up, front-to-back (m).
CENTRE = (0.0, 0.075, 0.015)
RADII = (0.088, 0.105, 0.085)
BACK = 0.025     # kept: what lies this far behind the neck joint
EASE = 6.0       # how sharply the back is spared (1/m)


def field(P, neck):
    q = (P - (neck + np.array(CENTRE))) / np.array(RADII)
    inside = 1.0 - (q ** 2).sum(1)                       # > 0: cut
    behind = (P[:, 2] - (neck[2] - BACK)) * EASE        # < 0: behind the neck
    return np.minimum(inside, behind)


def clip(I, F):
    """Triangles clipped to F <= 0; vertices as ((index, weight), ...) blends."""
    verts, key, tris = [], {}, []
    def vid(q):
        k = tuple(sorted((i, round(w, 6)) for i, w in q.items() if w > 1e-7))
        if k not in key: key[k] = len(verts); verts.append(k)
        return key[k]
    for t in I:
        if (F[t] > 0).all(): continue
        poly = [{int(v): 1.0} for v in t]
        if (F[t] > 0).any():
            val = lambda q: sum(F[i] * w for i, w in q.items())
            out = []
            for k in range(len(poly)):
                a, b = poly[k], poly[(k + 1) % len(poly)]
                fa, fb = val(a), val(b)
                if fa <= 0: out.append(a)
                if (fa <= 0) != (fb <= 0):
                    s = fa / (fa - fb); m = {}
                    for i, w in a.items(): m[i] = m.get(i, 0) + w * (1 - s)
                    for i, w in b.items(): m[i] = m.get(i, 0) + w * s
                    out.append(m)
            poly = out
        if len(poly) < 3: continue
        ids = [vid(q) for q in poly]
        for k in range(1, len(ids) - 1):
            if len({ids[0], ids[k], ids[k + 1]}) == 3: tris.append((ids[0], ids[k], ids[k + 1]))
    return verts, np.array(tris)


def main():
    for path in sys.argv[1:]:
        g = Glb(path); J = g.json
        pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
        skin = J["skins"][0]
        names = [J["nodes"][i]["name"] for i in skin["joints"]]
        neck = np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index("neck")]))[12:15])
        P = np.array(g.read(at["POSITION"]))
        I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
        F = field(P, neck)
        if not (F[I] > 0).any():
            print("gear_neck: %s - nothing at the neck" % path); continue
        V, T = clip(I, F)
        new = {}
        for k, acc in at.items():
            a = J["accessors"][acc]
            rows = np.array(g.read(acc), dtype=float)   # (normalized ints read as 0..1)
            if k == "JOINTS_0":
                W = np.array(g.read(at["WEIGHTS_0"]), dtype=float)
                jj, ww = [], []
                for q in V:
                    d = {}
                    for i, t in q:
                        for j, w in zip(rows[i], W[i] * t):
                            if w > 0: d[int(j)] = d.get(int(j), 0) + w
                    top = sorted(d.items(), key=lambda kv: -kv[1])[:4]; s = sum(w for _, w in top) or 1
                    jj.append([j for j, _ in top] + [0] * (4 - len(top))); ww.append([w / s for _, w in top] + [0] * (4 - len(top)))
                new[k] = np.array(jj); new["WEIGHTS_0"] = np.array(ww)
                continue
            if k == "WEIGHTS_0": continue
            out = np.array([sum(rows[i] * t for i, t in q) for q in V])
            if k in ("NORMAL",):
                out /= np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-9)
            new[k] = out
        for k, out in new.items():
            a = J["accessors"][at[k]]; comp = a["componentType"]; typ = a["type"]
            if comp == 5126:
                rows = [tuple(map(float, r)) for r in out]
            else:
                if a.get("normalized") and k != "JOINTS_0": out = out * {5121: 255, 5123: 65535}[comp]
                rows = [tuple(int(round(x)) for x in r) for r in out]
            idx = g.append(rows, comp, typ, 34962)
            if a.get("normalized"): J["accessors"][idx]["normalized"] = True
            at[k] = idx
        Pn = new["POSITION"]
        J["accessors"][at["POSITION"]]["min"] = Pn.min(0).tolist()
        J["accessors"][at["POSITION"]]["max"] = Pn.max(0).tolist()
        pr["indices"] = g.append([int(x) for x in T.ravel()], 5123 if len(V) < 65536 else 5125, "SCALAR", 34963)
        g.save(path)
        print("gear_neck: %s - %d -> %d triangles" % (path.replace("\\", "/").split("/")[-1], len(I), len(T)))


if __name__ == "__main__":
    main()
