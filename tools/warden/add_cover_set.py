"""Adds a second gear set's body coverage to the shipped body.

gear_fit.py records in the body's COLOR_0 blue which pieces cover each
vertex (bit k = piece k), so worn gear hides the body under it. A second
set covers the body differently; fitting it writes its own body file with
its own blue masks. This copies those masks into COLOR_0 alpha of the
shipped body (unused until now) - the engine reads them as cover bits
8-15, and the second set's manifest gives its pieces coverBit 8+k.

The two bodies must be the same mesh (same vertex order - gear_fit keeps
the rigged body's), which is checked.

Usage: python add_cover_set.py <shipped_body.glb> <set_body.glb> <out.glb>
"""
import struct, sys
from glbio import Glb


def main():
    dst, src, out = Glb(sys.argv[1]), Glb(sys.argv[2]), sys.argv[3]
    pd = dst.json["meshes"][0]["primitives"][0]["attributes"]
    ps = src.json["meshes"][0]["primitives"][0]["attributes"]
    A, B = dst.read(pd["POSITION"]), src.read(ps["POSITION"])
    UA, UB = dst.read(pd["TEXCOORD_0"]), src.read(ps["TEXCOORD_0"])
    if len(A) != len(B) or any(abs(x - y) > 1e-4 for p, q in zip(UA, UB) for x, y in zip(p, q)):
        sys.exit("add_cover_set: the bodies aren't the same mesh")
    cover = [c[2] for c in src.read(ps["COLOR_0"])]
    a, n, fmt, off, st = dst._layout(pd["COLOR_0"])
    assert n == 4 and fmt in ("H", "B") and a.get("normalized"), "COLOR_0 must be normalized RGBA"
    size, top = (2, 65535) if fmt == "H" else (1, 255)
    for k, v in enumerate(cover):
        struct.pack_into("<" + fmt, dst.bin, off + k * st + 3 * size, int(round(max(0.0, min(1.0, v)) * top)))
    dst.save(out)
    print("add_cover_set: %d of %d body vertices covered by the second set" % (sum(1 for v in cover if v > 0.5 / 255), len(cover)))


if __name__ == "__main__":
    main()
