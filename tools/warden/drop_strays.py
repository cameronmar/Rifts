"""Drops stray scraps hanging below a gear piece.

Cutting the cloaks out of the geared model left scraps of it on the ground
by the feet - a few triangles each, weighted to the back, so they float
about between the boots as the body moves. Here every welded piece of the
mesh smaller than 5% of the largest that lies wholly below the largest's
lowest point (2 cm of slack) loses its triangles.

Usage: python drop_strays.py <piece.glb> [...]   (in place)
"""
import sys
import numpy as np
from glbio import Glb


def pieces(P, I):
    par = list(range(len(P)))
    def find(x):
        while par[x] != x:
            par[x] = par[par[x]]; x = par[x]
        return x
    seen = {}
    for i, p in enumerate(P):
        k = tuple(np.round(p, 5))
        if k in seen: par[find(i)] = find(seen[k])
        else: seen[k] = i
    for t in range(0, len(I), 3):
        for k in (1, 2):
            a, b = find(I[t]), find(I[t + k])
            if a != b: par[a] = b
    return [find(i) for i in range(len(P))]


def main():
    for f in sys.argv[1:]:
        g = Glb(f)
        pr = g.json["meshes"][0]["primitives"][0]
        P = np.array(g.read(pr["attributes"]["POSITION"]))
        I = [x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]
        root = pieces(P, I)
        members = {}
        for i, r in enumerate(root): members.setdefault(r, []).append(i)
        main_r = max(members, key=lambda r: len(members[r]))
        floor = P[members[main_r], 1].min() + 0.02
        drop = {r for r, m in members.items()
                if r != main_r and len(m) < 0.05 * len(members[main_r]) and P[m, 1].max() < floor}
        kept = [I[t + k] for t in range(0, len(I), 3) if root[I[t]] not in drop for k in range(3)]
        if len(kept) == len(I):
            print("drop_strays: %s - nothing below the hem" % f); continue
        comp = g.json["accessors"][pr["indices"]]["componentType"]
        pr["indices"] = g.append(kept, comp, "SCALAR", 34963)
        g.save(f)
        print("drop_strays: %s - %d scraps, %d triangles dropped" % (f, len(drop), (len(I) - len(kept)) // 3))


if __name__ == "__main__":
    main()
