"""Adds another gear set's body coverage to the shipped body.

gear_fit.py records in the body's COLOR_0 blue which pieces cover each
vertex (bit k = piece k), so worn gear hides the body under it. Another
set covers the body differently; fitting it writes its own body file with
its own blue masks. This copies those masks into a spare channel of the
shipped body, which the engine reads as more cover bits:

  set 2: COLOR_0 alpha -> bits 8-15   (manifest coverBit 8+k)
  set 3: COLOR_1 blue  -> bits 16-23  (coverBit 16+k)
  set 4: COLOR_1 alpha -> bits 24-31  (coverBit 24+k)

COLOR_1 is added (zeroed RGBA bytes) the first time set 3 or 4 is written.

The two bodies must be the same mesh (same vertex order - gear_fit keeps
the rigged body's), which is checked.

Usage: python add_cover_set.py <shipped_body.glb> <set_body.glb> <out.glb> [set number, default 2]
"""
import struct, sys
from glbio import Glb


def add_color1(g, prim, count):
    """Appends a zeroed normalized-byte RGBA COLOR_1 attribute."""
    while len(g.bin) % 4: g.bin.append(0)
    g.json["bufferViews"].append({"buffer": 0, "byteOffset": len(g.bin), "byteLength": count * 4})
    g.bin.extend(bytes(count * 4))
    g.json["accessors"].append({"bufferView": len(g.json["bufferViews"]) - 1, "componentType": 5121,
                                "normalized": True, "count": count, "type": "VEC4"})
    prim["COLOR_1"] = len(g.json["accessors"]) - 1


def main():
    dst, src, out = Glb(sys.argv[1]), Glb(sys.argv[2]), sys.argv[3]
    set_no = int(sys.argv[4]) if len(sys.argv) > 4 else 2
    attr, channel = {2: ("COLOR_0", 3), 3: ("COLOR_1", 2), 4: ("COLOR_1", 3)}[set_no]
    pd = dst.json["meshes"][0]["primitives"][0]["attributes"]
    ps = src.json["meshes"][0]["primitives"][0]["attributes"]
    A, B = dst.read(pd["POSITION"]), src.read(ps["POSITION"])
    UA, UB = dst.read(pd["TEXCOORD_0"]), src.read(ps["TEXCOORD_0"])
    if len(A) != len(B) or any(abs(x - y) > 1e-4 for p, q in zip(UA, UB) for x, y in zip(p, q)):
        sys.exit("add_cover_set: the bodies aren't the same mesh")
    cover = [c[2] for c in src.read(ps["COLOR_0"])]
    if attr not in pd: add_color1(dst, pd, len(A))
    a, n, fmt, off, st = dst._layout(pd[attr])
    assert n == 4 and fmt in ("H", "B") and a.get("normalized"), attr + " must be normalized RGBA"
    size, top = (2, 65535) if fmt == "H" else (1, 255)
    for k, v in enumerate(cover):
        struct.pack_into("<" + fmt, dst.bin, off + k * st + channel * size, int(round(max(0.0, min(1.0, v)) * top)))
    dst.save(out)
    print("add_cover_set: %d of %d body vertices covered by set %d (%s %s)"
          % (sum(1 for v in cover if v > 0.5 / 255), len(cover), set_no, attr, "rgba"[channel]))


if __name__ == "__main__":
    main()
