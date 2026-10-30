"""Smooths a head's shading normals so a face lights evenly at a distance.

Meshy's heads are lumpy at the centimetre scale (the scan's pores and
creases, baked into the geometry): at 50 pixels tall each lump catches the
light on its own and the face reads as blotches. Here each head vertex's
normal is averaged with its neighbours' over a few passes (welded across UV
seams, so the seams stay shut), which keeps the face's form - brow, nose,
cheeks, jaw - but drops the lumps. The positions don't move.

Usage: python smooth_normals.py <model.glb> <out.glb> [--head] [passes]
  --head: only the head of a whole body (vertices weighted to the Head
  joint; the smoothing fades out down the neck).
"""
import sys
import numpy as np
from glbio import Glb

HEAD_JOINTS = ("Head", "head_end", "headfront")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src, dst = args[:2]
    passes = int(args[2]) if len(args) > 2 else 8
    head_only = "--head" in sys.argv
    g = Glb(src); J = g.json
    pr = J["meshes"][0]["primitives"][0]; a = pr["attributes"]
    P = np.array(g.read(a["POSITION"])); N = np.array(g.read(a["NORMAL"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    if head_only:
        names = [J["nodes"][i]["name"] for i in J["skins"][0]["joints"]]
        head = [names.index(n) for n in HEAD_JOINTS if n in names]
        Jn = np.array(g.read(a["JOINTS_0"])); Wt = np.array(g.read(a["WEIGHTS_0"]))
        amount = np.clip((Wt * np.isin(Jn, head)).sum(1) * 2 - 1, 0, 1)
    else:
        amount = np.ones(len(P))
    # Weld: one normal per position, shared by UV-seam duplicates.
    _, weld = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    weld = weld.ravel()
    n = weld.max() + 1
    acc = np.zeros((n, 3)); np.add.at(acc, weld, N)
    Nw = acc / np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
    edges = np.concatenate([weld[I[:, [0, 1]]], weld[I[:, [1, 2]]], weld[I[:, [2, 0]]]])
    edges = np.unique(np.sort(edges, axis=1), axis=0)
    edges = edges[edges[:, 0] != edges[:, 1]]
    deg = np.bincount(edges.ravel(), minlength=n)
    for _ in range(passes):
        s = Nw.copy()
        np.add.at(s, edges[:, 0], Nw[edges[:, 1]]); np.add.at(s, edges[:, 1], Nw[edges[:, 0]])
        s /= (deg + 1)[:, None]
        Nw = s / np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-9)
    out = N * (1 - amount[:, None]) + Nw[weld] * amount[:, None]
    out /= np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-9)
    g.write(a["NORMAL"], [tuple(map(float, v)) for v in out])
    g.save(dst)
    print("smooth_normals: %d vertices smoothed (%d passes) -> %s" % ((amount > 0).sum(), passes, dst))


if __name__ == "__main__":
    main()
