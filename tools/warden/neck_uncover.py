"""Shows the body again where a garment's neckline leaves it bare.

body_clothes.py marks body vertices a margin inside the shirt with its cover
bit, so the engine skips them while the shirt is worn. Round the neckline
the shirt's edge sits over vertices it doesn't actually cover (the chest
inside the round neckline): hidden, they opened a view into the hollow body
(the pink band under every head). Here, for each body vertex near the neck
that carries the bit, the garment must have a vertex in front of it along
its normal (within REACH, inside a CONE); otherwise the bit is cleared.

Usage: python neck_uncover.py <body.glb> <garment.glb> <bit> <out body.glb>
"""
import struct, sys
import numpy as np
from glbio import Glb, mat_inv

REACH = 0.03     # m in front of the vertex
CONE = 0.75      # cos of the half-angle round the normal
NEAR = 0.25      # m from the neck joint: only vertices this close are checked


def main():
    body_path, garment_path, bit, out_path = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    g = Glb(body_path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"])); N = np.array(g.read(at["NORMAL"]))
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    neck = np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index("neck")]))[12:15])
    c0 = np.round(np.array(g.read(at["COLOR_0"])) * 255).astype(int)
    c1 = np.round(np.array(g.read(at["COLOR_1"])) * 255).astype(int)
    full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
    gm = Glb(garment_path)
    GP = np.array(gm.read(gm.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"]))
    GP = GP[np.linalg.norm(GP - neck, axis=1) < NEAR + REACH]
    cand = np.where((np.linalg.norm(P - neck, axis=1) < NEAR) & ((full >> bit) & 1 == 1))[0]
    cleared = 0
    for v in cand:
        d = GP - P[v]
        dist = np.linalg.norm(d, axis=1)
        ok = (dist < REACH) & (dist > 1e-6)
        if not ok.any() or ((d[ok] @ N[v]) / dist[ok]).max() < CONE:
            full[v] &= ~(1 << bit); cleared += 1
    c0[:, 2], c0[:, 3], c1[:, 2], c1[:, 3] = full & 255, full >> 8 & 255, full >> 16 & 255, full >> 24 & 255
    for acc, c in ((at["COLOR_0"], c0), (at["COLOR_1"], c1)):
        a_, n_, fmt, off, st = g._layout(acc)
        size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
        for k, row in enumerate(c):
            struct.pack_into("<2" + fmt, g.bin, off + k * st + 2 * size, int(row[2]) * scale, int(row[3]) * scale)
    g.save(out_path)
    print("neck_uncover: bit %d cleared on %d of %d vertices near the neck -> %s" % (bit, cleared, len(cand), out_path))


if __name__ == "__main__":
    main()
