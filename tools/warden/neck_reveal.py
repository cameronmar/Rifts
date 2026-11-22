"""Shows the body's own neck below the face presets (Cameron, 22 Nov: the throat band).

A face preset hides the body's head with cover bit 6. The busts stop 4 cm (men) / 1 cm (women) above the
neck joint, and the engine fades each bust's last 2.5 cm out (Renderer, GpuSkinner::setFade), but the body
triangles there still carried the bit: hidden, they left holes into the hollow neck (dark red, jagged).
Here bit 6 is cleared on every body vertex near the neck's axis (within REACH) that lies below the highest
of the given heads' bottom edges plus the fade, so the neck shows under every face.

Usage: python neck_reveal.py <body.glb> <out body.glb> <head.glb> [<head.glb> ...]
"""
import struct, sys
import numpy as np
from glbio import Glb, mat_inv

BIT = 6
FADE = 0.025      # m: the bust's fade (keep in step with the Renderer)
REACH = 0.11      # m from the neck's axis


def main():
    body_path, out_path, heads = sys.argv[1], sys.argv[2], sys.argv[3:]
    top = -1e9
    for h in heads:
        gh = Glb(h)
        HP = np.array(gh.read(gh.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"]))
        top = max(top, float(HP[:, 1].min()))
    top += FADE
    g = Glb(body_path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"]))
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    neck = np.array(mat_inv(list(g.read(skin["inverseBindMatrices"])[names.index("neck")]))[12:15])
    c0 = np.round(np.array(g.read(at["COLOR_0"])) * 255).astype(int)
    c1 = np.round(np.array(g.read(at["COLOR_1"])) * 255).astype(int)
    full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
    r = np.linalg.norm(P[:, [0, 2]] - neck[[0, 2]], axis=1)
    sel = (P[:, 1] < top) & (r < REACH) & ((full >> BIT) & 1 == 1)
    full[sel] &= ~(1 << BIT)
    c0[:, 2], c0[:, 3], c1[:, 2], c1[:, 3] = full & 255, full >> 8 & 255, full >> 16 & 255, full >> 24 & 255
    for acc, c in ((at["COLOR_0"], c0), (at["COLOR_1"], c1)):
        a_, n_, fmt, off, st = g._layout(acc)
        size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
        for k, row in enumerate(c):
            struct.pack_into("<2" + fmt, g.bin, off + k * st + 2 * size, int(row[2]) * scale, int(row[3]) * scale)
    g.save(out_path)
    print("neck_reveal: bit %d cleared on %d vertices below y %.3f (neck joint %.3f) -> %s" % (BIT, int(sel.sum()), top, neck[1], out_path))


if __name__ == "__main__":
    main()
