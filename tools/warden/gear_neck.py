"""Drops the spikes round a gear piece's collar.

gear_fit.py dropped each geared model's head by the nearest bone, which left
loose scraps, needle-thin slivers and spikes round the collars of the torso
pieces, in front of the neck and under the beard.

1. Near the neck (within RADIUS of the neck joint): every welded fragment
   smaller than FRAGMENT of the piece, and every triangle much longer than it
   is wide (longest edge squared over area above SLIVER), is dropped.
2. The neckline's teeth (whole triangles went with the head, so the edge
   zigzags): near the neck, triangles with two open edges (tips) are dropped
   for EAR_ROUNDS rounds, then each corner on the open edge is eased toward
   its two neighbours along it, EDGE_ROUNDS times - a straighter line.

A refitted (female) piece has the male piece's triangles but is split into
many small fragments by the refit: give it --like <male piece as it was
before gear_neck.py>, and the same triangles are dropped as on the male one
(its own neckline is still eased).

Usage: python gear_neck.py <piece.glb> [...]   (in place)
       python gear_neck.py --like <male piece.glb> <female piece.glb>
"""
import sys
import numpy as np
from glbio import Glb, mat_inv

RADIUS = 0.2       # m round the neck joint
FRAGMENT = 0.0     # fraction of the piece's triangles (off: the fragments near the
                   # necks turned out to be buckles and small plates, in pairs)
SLIVER = 40.0      # longest edge^2 / area
EAR_ROUNDS = 8     # rounds of tooth tips dropped
EDGE_ROUNDS = 12   # rounds of easing along the neckline
EASE_R = 0.11      # m from the neck's vertical axis: the collar line eased
EASE_BELOW = 0.04  # m below the neck joint it reaches


def load(path):
    g = Glb(path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    neck = np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index("neck")]))[12:15])
    P = np.array(g.read(at["POSITION"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    _, w = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    return g, pr, at, neck, P, I, w.ravel()


def open_edges(I, w):
    fe = np.sort(np.concatenate([w[I[:, [0, 1]]], w[I[:, [1, 2]]], w[I[:, [2, 0]]]]), axis=1)
    ue, inv, cnt = np.unique(fe, axis=0, return_inverse=True, return_counts=True)
    return (cnt[inv.ravel()] == 1).reshape(3, -1).T


def decide(P, I, w, neck):
    """Which triangles stay: scraps, slivers and tooth tips near the neck go."""
    par = list(range(w.max() + 1))
    def find(x):
        while par[x] != x: par[x] = par[par[x]]; x = par[x]
        return x
    for t in w[I]:
        a = find(t[0]); par[find(t[1])] = a; par[find(t[2])] = a
    root = np.array([find(x) for x in w[I[:, 0]]])
    ids, cnt = np.unique(root, return_counts=True)
    size = dict(zip(ids, cnt))
    near = np.linalg.norm(P[I].mean(1) - neck, axis=1) < RADIUS
    small = np.array([size[r] < FRAGMENT * len(I) for r in root])
    e = np.stack([np.linalg.norm(P[I[:, a]] - P[I[:, b]], axis=1) for a, b in ((0, 1), (1, 2), (2, 0))], 1)
    area = 0.5 * np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1)
    thin = e.max(1) ** 2 / np.maximum(area, 1e-12) > SLIVER
    keep = ~(near & (small | thin))
    counts = [int((near & small).sum()), int((near & thin & ~small).sum()), 0]
    for _ in range(EAR_ROUNDS):
        idx = np.where(keep)[0]
        ear = (open_edges(I[idx], w).sum(1) >= 2) & near[idx]
        if not ear.any(): break
        keep[idx[ear]] = False; counts[2] += int(ear.sum())
    return keep, counts


def ease(g, at, P, I, w, neck):
    """The neckline straightened: open-edge corners eased toward their neighbours."""
    fe = np.concatenate([w[I[:, [0, 1]]], w[I[:, [1, 2]]], w[I[:, [2, 0]]]])
    ue, cnt = np.unique(np.sort(fe, axis=1), axis=0, return_counts=True)
    nb = {}
    for x, y in ue[cnt == 1]:
        nb.setdefault(x, []).append(y); nb.setdefault(y, []).append(x)
    nw = w.max() + 1
    Q = np.zeros((nw, 3)); np.add.at(Q, w, P); Q /= np.bincount(w, minlength=nw)[:, None]
    # (only the collar's own line: lower down, open edges are the tops of
    # the breastplate and pauldrons, and easing them opened holes)
    movable = [x for x, ys in nb.items() if len(ys) == 2 and Q[x][1] > neck[1] - EASE_BELOW
               and np.linalg.norm(Q[x][[0, 2]] - neck[[0, 2]]) < EASE_R]
    for _ in range(EDGE_ROUNDS):
        Q2 = Q.copy()
        for x in movable: Q2[x] = Q[x] * 0.5 + (Q[nb[x][0]] + Q[nb[x][1]]) * 0.25
        Q = Q2
    g.write(at["POSITION"], [tuple(map(float, p)) for p in Q[w]])


def main():
    args = sys.argv[1:]
    like = None
    if args and args[0] == "--like":
        like, args = args[1], args[2:]
    for path in args:
        name = path.replace("\\", "/").split("/")[-1]
        g, pr, at, neck, P, I, w = load(path)
        if like:
            _, _, _, mneck, mP, mI, mw = load(like)
            assert mI.shape == I.shape and (mI == I).all(), "--like: not the same triangles"
            keep, counts = decide(mP, mI, mw, mneck)
        else:
            keep, counts = decide(P, I, w, neck)
        I = I[keep]
        ease(g, at, P, I, w, neck)
        comp = g.json["accessors"][pr["indices"]]["componentType"]
        pr["indices"] = g.append([int(x) for x in I.ravel()], comp, "SCALAR", 34963)
        g.save(path)
        print("gear_neck: %s - %d scrap, %d sliver and %d tooth-tip triangles dropped, neckline eased" % (name, *counts))


if __name__ == "__main__":
    main()
