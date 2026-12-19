"""Unfolds triangles a refit turned inside out (19 Dec 2026: the dark "shards" on the Sentinel coat and
bracers were the backs of refitted triangles whose facing flipped against the source piece's).

    python tools/warden/unfold_refit.py <source piece.glb> <refitted piece.glb> [--dry]

Same topology only (refit_gear keeps the source's vertices and triangles). The refit is the source plus an
offset per vertex; where a triangle faces more than ~70 degrees away from the source's (or flips), the
offsets of its vertices and their ring are relaxed toward their neighbours' mean, a little at a time, until
none is left or 250 passes run. The piece's own detail (in the source positions) is untouched, only the
fold in the offsets is smoothed out. Seams stay closed (vertices at one source position move together).
Normals of the moved vertices are recomputed. Writes the refitted file in place.
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from glbio import Glb
from model_check import arr


def geometry(g):
    P, N, T, prims, base = [], [], [], [], 0
    for m in g.json["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            pos = arr(g, a["POSITION"]).astype(np.float64)
            idx = arr(g, p["indices"]).astype(np.int64).reshape(-1, 3)
            P.append(pos); T.append(idx + base)
            N.append(arr(g, a["NORMAL"]).astype(np.float64) if "NORMAL" in a else np.zeros_like(pos))
            prims.append((a["POSITION"], a.get("NORMAL"), base, len(pos)))
            base += len(pos)
    return np.vstack(P), np.vstack(N), np.vstack(T), prims


def facing(P, T):
    n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    return n / np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]


def main():
    src, dst = sys.argv[1:3]
    dry = "--dry" in sys.argv
    g0, g1 = Glb(src), Glb(dst)
    P0, _, T0, _ = geometry(g0)
    P1, N1, T1, prims = geometry(g1)
    if P0.shape != P1.shape or T0.shape != T1.shape or (T0 != T1).any():
        print("%s: topology differs, skipped" % os.path.basename(dst)); return
    # Weld by source position.
    key = np.round(P0 * 1e5).astype(np.int64)
    _, grp = np.unique(key, axis=0, return_inverse=True)
    grp = grp.ravel(); G = grp.max() + 1
    cnt = np.bincount(grp, minlength=G).astype(float)
    D = np.zeros((G, 3))
    for c in range(3): D[:, c] = np.bincount(grp, P1[:, c] - P0[:, c], minlength=G) / cnt
    Q0 = np.zeros((G, 3))
    for c in range(3): Q0[:, c] = np.bincount(grp, P0[:, c], minlength=G) / cnt
    TG = grp[T0]
    TG = TG[(TG[:, 0] != TG[:, 1]) & (TG[:, 1] != TG[:, 2]) & (TG[:, 0] != TG[:, 2])]
    n0 = facing(Q0, TG)
    edges = np.vstack([TG[:, [0, 1]], TG[:, [1, 2]], TG[:, [2, 0]]])
    edges = np.vstack([edges, edges[:, ::-1]])
    deg = np.bincount(edges[:, 0], minlength=G).astype(float)

    def bad(Dg):
        return (facing(Q0 + Dg, TG) * n0).sum(1) < 0.35

    b0 = bad(D); flipped0 = int(((facing(Q0 + D, TG) * n0).sum(1) < 0).sum())
    for it in range(250):
        b = bad(D)
        if not b.any(): break
        sel = np.zeros(G, bool); sel[TG[b].ravel()] = True
        ring = sel.copy(); ring[edges[sel[edges[:, 0]], 1]] = True   # and one ring out
        mean = np.zeros((G, 3))
        for c in range(3): mean[:, c] = np.bincount(edges[:, 0], D[edges[:, 1], c], minlength=G)
        mean /= np.maximum(deg, 1)[:, None]
        D[ring] = 0.5 * D[ring] + 0.5 * mean[ring]
    b1 = bad(D); flipped1 = int(((facing(Q0 + D, TG) * n0).sum(1) < 0).sum())
    newP = P0 + D[grp]
    moved = np.linalg.norm(newP - P1, axis=1) > 1e-6
    print("%s: flipped %d -> %d, bent %d -> %d, %d vertices moved (max %.1f mm), %d passes"
          % (os.path.basename(dst), flipped0, flipped1, int(b0.sum()), int(b1.sum()), int(moved.sum()),
             1000 * float(np.linalg.norm(newP - P1, axis=1).max()), it))
    if dry or not moved.any(): return
    # Normals: area-weighted from the new positions, for the moved vertices (by welded group).
    fn = np.cross(newP[T0[:, 1]] - newP[T0[:, 0]], newP[T0[:, 2]] - newP[T0[:, 0]])
    vn = np.zeros((G, 3))
    for k in range(3):
        for c in range(3): vn[:, c] += np.bincount(grp[T0[:, k]], fn[:, c], minlength=G)
    vn /= np.maximum(np.linalg.norm(vn, axis=1), 1e-12)[:, None]
    newN = N1.copy(); newN[moved] = vn[grp[moved]]
    for pos_acc, nrm_acc, base, n in prims:
        g1.write(pos_acc, [tuple(map(float, r)) for r in newP[base:base + n]])
        if nrm_acc is not None:
            g1.write(nrm_acc, [tuple(map(float, r)) for r in newN[base:base + n]])
    g1.save(dst)


if __name__ == "__main__":
    main()
