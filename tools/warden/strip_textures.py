"""Keeps only the base-colour texture in a GLB (the engine samples nothing
else yet) and drops the rest - normal / metallic-roughness / emissive
images Meshy embeds - rebuilding the binary chunk so their bytes go too.
Optionally re-encodes the kept image as JPEG at a max size.

Usage: python strip_textures.py <in.glb> <out.glb> [max_px]
"""
import io, json, sys
from glbio import Glb


def main():
    src, dst = sys.argv[1], sys.argv[2]
    max_px = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    g = Glb(src)
    J = g.json
    keep_tex = set()
    for m in J.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        if "baseColorTexture" in pbr: keep_tex.add(pbr["baseColorTexture"]["index"])
        for k in ("normalTexture", "occlusionTexture", "emissiveTexture"): m.pop(k, None)
        pbr.pop("metallicRoughnessTexture", None)
    keep_tex = sorted(keep_tex)
    tex_map = {old: new for new, old in enumerate(keep_tex)}
    J["textures"] = [J["textures"][i] for i in keep_tex]
    keep_img = sorted({t["source"] for t in J["textures"]})
    img_map = {old: new for new, old in enumerate(keep_img)}
    for t in J["textures"]: t["source"] = img_map[t["source"]]
    for m in J.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        if "baseColorTexture" in pbr: pbr["baseColorTexture"]["index"] = tex_map[pbr["baseColorTexture"]["index"]]
    images = [J["images"][i] for i in keep_img]
    # Gather every buffer view still referenced (accessors + kept images).
    used = {a["bufferView"] for a in J.get("accessors", []) if "bufferView" in a}
    used |= {im["bufferView"] for im in images}
    new_bin, view_map = bytearray(), {}
    new_views = []
    for old in sorted(used):
        bv = dict(J["bufferViews"][old])
        data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
        if max_px and any(im["bufferView"] == old for im in images):
            from PIL import Image
            im = Image.open(io.BytesIO(data)).convert("RGB")
            im.thumbnail((max_px, max_px))
            buf = io.BytesIO(); im.save(buf, "JPEG", quality=88); data = buf.getvalue()
            for img in images:
                if img["bufferView"] == old: img["mimeType"] = "image/jpeg"
        while len(new_bin) % 4: new_bin += b"\0"
        bv["byteOffset"] = len(new_bin); bv["byteLength"] = len(data)
        new_bin += data
        view_map[old] = len(new_views); new_views.append(bv)
    for a in J.get("accessors", []):
        if "bufferView" in a: a["bufferView"] = view_map[a["bufferView"]]
    for im in images: im["bufferView"] = view_map[im["bufferView"]]
    J["images"], J["bufferViews"] = images, new_views
    g.bin = new_bin
    g.save(dst)
    print("strip_textures: %s -> %d images, %.1f MB" % (dst, len(images), len(new_bin) / 1e6))


if __name__ == "__main__":
    main()
