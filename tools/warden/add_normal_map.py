"""Embeds a tangent-space normal map in a GLB as its material's normalTexture.

The engine's skinned shader reads it (tangents are built at load from the
UVs, so the file needs no TANGENT attribute). Meshy writes the normal map
next to each model as tex_normal.png; gear pieces cut from a geared model
keep its UVs, so they all take the geared model's map.

Usage: python add_normal_map.py <in.glb> <normal.png> <out.glb> [max_px=1024]
"""
import io, sys
from glbio import Glb
from PIL import Image


def main():
    src, nrm, dst = sys.argv[1], sys.argv[2], sys.argv[3]
    max_px = int(sys.argv[4]) if len(sys.argv) > 4 else 1024
    g = Glb(src); J = g.json
    im = Image.open(nrm).convert("RGB")
    im.thumbnail((max_px, max_px), Image.LANCZOS)
    buf = io.BytesIO(); im.save(buf, "JPEG", quality=92); data = buf.getvalue()
    mat = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    old = mat.get("normalTexture")
    while len(g.bin) % 4: g.bin += b"\0"
    J["bufferViews"].append({"buffer": 0, "byteOffset": len(g.bin), "byteLength": len(data)})
    g.bin += data
    J.setdefault("images", []).append({"bufferView": len(J["bufferViews"]) - 1, "mimeType": "image/jpeg"})
    J.setdefault("textures", []).append({"source": len(J["images"]) - 1})
    mat["normalTexture"] = {"index": len(J["textures"]) - 1}
    g.save(dst)
    print("add_normal_map: %s <- %s (%dx%d, %.2f MB)%s" % (dst.split("/")[-1], nrm.split("/")[-1], im.width, im.height,
          len(data) / 1e6, " (replaced an earlier one; run strip_textures.py first to drop it)" if old else ""))


if __name__ == "__main__":
    main()
