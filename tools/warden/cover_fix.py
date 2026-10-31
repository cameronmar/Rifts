"""Clears a body's cover bit where its piece no longer covers it.

The engine hides a body triangle when all its corners carry the cover bit of
a worn piece. When a piece is cut back (a cloak rebuilt from the neck down, a
collar trimmed), the body it used to cover is still hidden - holes onto the
background. Here, for each piece and bit, body vertices farther than REACH
from every vertex of the piece (above MIN_Y - the neck and shoulders, where
the cutting was) lose the bit. Bits are only cleared, never set.

Usage: python cover_fix.py <body.glb> <out body.glb> <piece.glb>=<bit> [...]
"""
import struct, sys
import numpy as np
from glbio import Glb, mat_inv

REACH = 0.035    # m
BELOW_NECK = 0.25   # m: only body vertices above the neck joint less this


def main():
    src, dst = sys.argv[1:3]
    g = Glb(src); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"]))
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    neck = np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index("neck")]))[12:15])
    c0 = np.round(np.array(g.read(at["COLOR_0"])) * 255).astype(np.int64)
    c1 = np.round(np.array(g.read(at["COLOR_1"])) * 255).astype(np.int64)
    full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
    zone = P[:, 1] > neck[1] - BELOW_NECK
    for arg in sys.argv[3:]:
        path, bit = arg.rsplit("=", 1); bit = int(bit)
        pg = Glb(path); pp = pg.json["meshes"][0]["primitives"][0]
        Q = np.array(pg.read(pp["attributes"]["POSITION"]))
        Q = Q[np.unique(np.array(pg.read(pp["indices"])))]
        sel = np.where(zone & ((full >> bit) & 1 == 1))[0]
        far = np.ones(len(sel), bool)
        for k in range(0, len(sel), 512):
            d = np.linalg.norm(P[sel[k:k + 512], None] - Q[None], axis=2).min(1)
            far[k:k + 512] = d > REACH
        full[sel[far]] &= ~(1 << bit)
        print("cover_fix: bit %d (%s) - %d of %d covered vertices cleared" % (
            bit, path.replace("\\", "/").split("/")[-1], far.sum(), len(sel)))
    for acc, lo in ((at["COLOR_0"], 0), (at["COLOR_1"], 16)):
        a_, n_, fmt, off, st = g._layout(acc)
        size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
        for k in range(len(full)):
            struct.pack_into("<2" + fmt, g.bin, off + k * st + 2 * size,
                             int(full[k] >> lo & 255) * scale, int(full[k] >> (lo + 8) & 255) * scale)
    g.save(dst)


if __name__ == "__main__":
    main()
