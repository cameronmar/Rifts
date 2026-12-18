"""Closes holes in a body's cover bits (the body types, 19 Dec 2026).

The engine hides a body triangle when all its corners carry the cover bit of a worn piece. A body type wears
its own clothes, which stand a little off the skin, and refit_gear.py's cover test missed scattered vertices
under the long Sentinel coat: dark specks of the body's own top and trousers showed through the white coat.
Here a vertex takes a bit when at least FRACTION of its neighbours carry it, over a few passes: specks inside a
covered area fill, while an area's edge barely moves (an edge vertex has most neighbours outside). Bits are
only set, never cleared.

Usage: python cover_close.py <body.glb> <out body.glb> [passes=3]
"""
import struct, sys
import numpy as np
from glbio import Glb

FRACTION = 0.6


def main():
    src, dst = sys.argv[1:3]
    passes = int(sys.argv[3]) if len(sys.argv) > 3 else 3
    g = Glb(src); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    n = len(g.read(at["POSITION"]))
    c0 = np.round(np.array(g.read(at["COLOR_0"])) * 255).astype(np.int64)
    c1 = np.round(np.array(g.read(at["COLOR_1"])) * 255).astype(np.int64) if "COLOR_1" in at else np.zeros_like(c0)
    full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
    tri = np.array(g.read(pr["indices"])).reshape(-1, 3)
    edges = np.vstack([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]])
    edges = np.unique(np.sort(edges, axis=1), axis=0)
    # Vertices at the same place (UV seams) count as neighbours too.
    P = np.round(np.array(g.read(at["POSITION"])) * 1e4).astype(np.int64)
    _, first = np.unique(P, axis=0, return_inverse=True)
    deg = np.bincount(edges.ravel(), minlength=n).astype(float)
    before = full.copy()
    for _ in range(passes):
        add = np.zeros(n, np.int64)
        for bit in range(32):
            has = ((full >> bit) & 1).astype(float)
            if not has.any(): continue
            cnt = np.bincount(edges[:, 0], weights=has[edges[:, 1]], minlength=n) \
                + np.bincount(edges[:, 1], weights=has[edges[:, 0]], minlength=n)
            on = (cnt >= FRACTION * np.maximum(deg, 1)) & (deg > 0)
            # Seam twins share their bits.
            grp = np.bincount(first, weights=(has.astype(bool) | on).astype(float), minlength=first.max() + 1) > 0
            on |= grp[first]
            add |= on.astype(np.int64) << bit
        full |= add
    changed = int((full != before).sum())
    print("cover_close: %d of %d body vertices took bits they lacked" % (changed, n))
    for acc, lo in ((at["COLOR_0"], 0),) + (((at["COLOR_1"], 16),) if "COLOR_1" in at else ()):
        a_, n_, fmt, off, st = g._layout(acc)
        size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
        for k in range(n):
            struct.pack_into("<2" + fmt, g.bin, off + k * st + 2 * size,
                             int(full[k] >> lo & 255) * scale, int(full[k] >> (lo + 8) & 255) * scale)
    g.save(dst)


if __name__ == "__main__":
    main()
