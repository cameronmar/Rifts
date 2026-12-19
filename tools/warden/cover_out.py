"""Hides body skin that pushes out through a torso piece (19 Dec 2026: the Heavy body's belly showed as a black
band through the front of the Sentinel coat - his own top stood out past the refitted coat).

The engine hides a body triangle when all its corners carry the cover bit of a worn piece. refit_gear.py's cover
test only marks body vertices under the piece; here a body vertex in the torso's band (from below the hips to
under the neck) also takes the piece's bit when it stands OUTSIDE the piece's surface, within REACH of it (the
nearest piece vertex's normal faces it). Hidden, it shows the piece behind it. Bits are only set, never cleared. Only trunk vertices (mostly hips/spine weighted), so arms stay.

Usage: python cover_out.py <body.glb> <out body.glb> <piece.glb>=<bit> [...]
"""
import struct, sys
import numpy as np
from glbio import Glb, mat_inv

REACH = 0.15       # m outside the piece (the Heavy belly stands ~10 cm out past the coat)
UNDER_NECK = 0.14  # m: the band stops this far under the neck joint (the collar line stays as it was)
BELOW_HIPS = 0.22  # m: and this far under the hips joint (the coat skirt over the thighs' tops)


def joint_pos(g, names, name):
    skin = g.json["skins"][0]
    return np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index(name)]))[12:15])


def main():
    src, dst = sys.argv[1:3]
    g = Glb(src); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"]))
    names = [J["nodes"][i]["name"] for i in J["skins"][0]["joints"]]
    neck, hips = joint_pos(g, names, "neck"), joint_pos(g, names, "Hips")
    c0 = np.round(np.array(g.read(at["COLOR_0"])) * 255).astype(np.int64)
    c1 = np.round(np.array(g.read(at["COLOR_1"])) * 255).astype(np.int64)
    full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
    band = (P[:, 1] < neck[1] - UNDER_NECK) & (P[:, 1] > hips[1] - BELOW_HIPS)
    # Only the trunk: vertices that move mostly with the hips and spine (an arm hanging beside the coat stays).
    low = [n.lower() for n in names]
    trunk_j = np.array([n == "hips" or "spine" in n or "chest" in n or "upleg" in n for n in low], float)
    jj = np.array(g.read(at["JOINTS_0"])).astype(int); ww = np.array(g.read(at["WEIGHTS_0"]))
    band &= (trunk_j[jj] * ww).sum(1) > 0.6
    for arg in sys.argv[3:]:
        path, bit = arg.rsplit("=", 1); bit = int(bit)
        pg = Glb(path); pp = pg.json["meshes"][0]["primitives"][0]
        Q = np.array(pg.read(pp["attributes"]["POSITION"])); NQ = np.array(pg.read(pp["attributes"]["NORMAL"]))
        used = np.unique(np.array(pg.read(pp["indices"])))
        Q, NQ = Q[used], NQ[used]
        sel = np.where(band & ((full >> bit) & 1 == 0))[0]
        take = np.zeros(len(sel), bool)
        for k in range(0, len(sel), 256):
            d = np.linalg.norm(P[sel[k:k + 256], None] - Q[None], axis=2)
            j = d.argmin(1); dist = d[np.arange(len(j)), j]
            out = ((P[sel[k:k + 256]] - Q[j]) * NQ[j]).sum(1) > 0
            take[k:k + 256] = out & (dist < REACH)
        full[sel[take]] |= 1 << bit
        print("cover_out: bit %d (%s) - %d body vertices outside it now hidden with it" % (
            bit, path.replace("\\", "/").split("/")[-1], take.sum()))
    for acc, lo in ((at["COLOR_0"], 0), (at["COLOR_1"], 16)):
        a_, n_, fmt, off, st = g._layout(acc)
        size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
        for k in range(len(full)):
            struct.pack_into("<2" + fmt, g.bin, off + k * st + 2 * size,
                             int(full[k] >> lo & 255) * scale, int(full[k] >> (lo + 8) & 255) * scale)
    g.save(dst)


if __name__ == "__main__":
    main()
