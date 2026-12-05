"""Embeds a material map in a GLB: occlusion (red), roughness (green), metal (blue).

The skinned shader (GpuSkinning.cpp) reads it as the material's
metallicRoughnessTexture and, when occlusionTexture names the same image, takes
occlusion from its red channel: real steel, leather and cloth instead of
guessing metal from the colour. Meshy writes tex_metallic.png and
tex_roughness.png next to each model when enable_pbr is on (meshy.py model);
the occlusion comes from bake_ao.py or bake_down.py. Gear pieces cut from one
geared model keep its UVs, so they all take that model's maps (identical bytes
share one GPU texture in the engine).

Usage: python add_orm.py <in.glb> <metallic.png> <roughness.png> <out.glb> [--ao ao.png] [--px 1024]
  [--ao-power 1.4] [--ao-strength 0.8]: occlusion = 1 - strength * (1 - ao^power) - a raw bake
  (mean ~0.6 over a whole figure) darkens every surface; this keeps the pockets and spares the rest.
Metal or roughness may be "-" for none (all matt dielectric: metal 0, roughness 1), or "mr" to take
them from the file's own metallicRoughnessTexture (Meshy's: roughness green, metal blue). An existing
metallicRoughnessTexture's image is replaced in place rather than a second one added.
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images


def main():
    args = sys.argv[1:]
    def opt(name, default=None):
        if name in args:
            i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
        return default
    ao_path = opt("--ao"); px = int(opt("--px", "1024")); ao_pow = float(opt("--ao-power", "1.4")); ao_str = float(opt("--ao-strength", "0.8"))
    src, metal_p, rough_p, dst = args[:4]
    size = (px, px)

    g = Glb(src); J = g.json
    mat0 = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    mr_tex = mat0.get("pbrMetallicRoughness", {}).get("metallicRoughnessTexture")
    own = None
    if mr_tex is not None and "mr" in (metal_p, rough_p):
        own = Image.open(io.BytesIO(image_bytes(g, J["textures"][mr_tex["index"]]["source"]))).convert("RGB")
        own = np.asarray(own.resize(size, Image.LANCZOS), np.uint8)

    def channel(path, fill, ch):
        if path == "mr":
            if own is None: raise SystemExit("add_orm: %s has no metallicRoughnessTexture" % src)
            return own[:, :, ch]
        if path in ("-", None):
            return np.full((px, px), fill, np.uint8)
        return np.asarray(Image.open(path).convert("L").resize(size, Image.LANCZOS), np.uint8)

    metal = channel(metal_p, 0, 2)
    rough = channel(rough_p, 255, 1)
    if ao_path:
        ao = np.asarray(Image.open(ao_path).convert("L").resize(size, Image.LANCZOS), np.float32) / 255.0
        ao = ((1.0 - ao_str * (1.0 - np.clip(ao, 0, 1) ** ao_pow)) * 255.0 + 0.5).astype(np.uint8)
    else:
        ao = np.full((px, px), 255, np.uint8)
    im = Image.fromarray(np.dstack([ao, rough, metal]), "RGB")
    # Full-resolution chroma: the three channels are separate data, not a colour.
    buf = io.BytesIO(); im.save(buf, "JPEG", quality=93, subsampling=0); data = buf.getvalue()

    if mr_tex is not None:
        tex = mr_tex["index"]
        set_images(g, {J["textures"][tex]["source"]: data})
    else:
        while len(g.bin) % 4: g.bin += b"\0"
        J["bufferViews"].append({"buffer": 0, "byteOffset": len(g.bin), "byteLength": len(data)})
        g.bin += data
        J.setdefault("images", []).append({"bufferView": len(J["bufferViews"]) - 1, "mimeType": "image/jpeg"})
        J.setdefault("textures", []).append({"source": len(J["images"]) - 1})
        tex = len(J["textures"]) - 1
    done = set()
    for m in J["meshes"]:
        for p in m["primitives"]:
            mi = p.get("material", 0)
            if mi in done or mi >= len(J.get("materials", [])): continue
            done.add(mi)
            mat = J["materials"][mi]
            pbr = mat.setdefault("pbrMetallicRoughness", {})
            pbr["metallicRoughnessTexture"] = {"index": tex}
            pbr["metallicFactor"] = 1.0
            pbr["roughnessFactor"] = 1.0
            if ao_path: mat["occlusionTexture"] = {"index": tex}
            else: mat.pop("occlusionTexture", None)
    g.save(dst)
    print("add_orm: %s (%dpx, %.2f MB, metal mean %.2f, rough mean %.2f%s)" % (
        dst.replace("\\", "/").split("/")[-1], px, len(data) / 1e6, metal.mean() / 255, rough.mean() / 255,
        ", ao mean %.2f" % (ao.mean() / 255) if ao_path else ""))


if __name__ == "__main__":
    main()
