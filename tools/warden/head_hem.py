"""Gives a head a clean level bottom edge: triangles wholly below the hem go and the
vertices left below it are lifted onto it, so a ragged Meshy cut (and a bust's
flared shoulders) can't show. Run before neck_tuck.py, which fits the body inside.

Usage: python head_hem.py <hem y> <head.glb>...
"""
import struct, sys
import numpy as np
from glbio import Glb

ANGLES = 24
FLARE = 0.015   # metres


def main():
    hem = float(sys.argv[1])
    for f in sys.argv[2:]:
        g = Glb(f)
        prim = g.json['meshes'][0]['primitives'][0]
        P = np.array(g.read(prim['attributes']['POSITION']), float)
        I = np.array(g.read(prim['indices']), dtype=np.int64).reshape(-1, 3)
        below = P[:, 1] < hem
        gone = below[I].all(1)
        # Dropped triangles become degenerate: the counts stay as they are.
        I[gone] = I[gone][:, :1]
        a, n, fmt, off, st = g._layout(prim['indices'])
        for k, v in enumerate(I.ravel().tolist()):
            struct.pack_into('<' + fmt, g.bin, off + k * st, v)
        P[below, 1] = hem
        # A bust's flared shoulders: what's left near the hem keeps to the
        # neck's width just above it, angle by angle.
        cx, cz = np.median(P[:, 0]), np.median(P[:, 2])
        r = np.hypot(P[:, 0] - cx, P[:, 2] - cz)
        a = ((np.arctan2(P[:, 0] - cx, P[:, 2] - cz) + np.pi) / (2 * np.pi) * ANGLES).astype(int) % ANGLES
        above = (P[:, 1] > hem + FLARE) & (P[:, 1] < hem + 2 * FLARE)
        low = np.where(P[:, 1] < hem + FLARE)[0]
        limit = np.array([np.percentile(r[above & (a == k)], 30) if (above & (a == k)).any() else np.inf for k in range(ANGLES)])
        scale = np.minimum(1.0, (limit[a[low]] + 0.004) / np.maximum(r[low], 1e-6))
        P[low, 0] = cx + (P[low, 0] - cx) * scale
        P[low, 2] = cz + (P[low, 2] - cz) * scale
        g.write(prim['attributes']['POSITION'], [tuple(r) for r in P.tolist()])
        g.save(f)
        print("head_hem: %s %d triangles dropped, %d vertices on the hem" % (f, gone.sum(), below.sum()))


main()
