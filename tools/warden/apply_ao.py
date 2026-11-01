"""Darkens a model's colour texture with a baked ambient-occlusion map (bake_ao.py).

The map is blurred a texel so the bake's noise doesn't show, raised to a
power so only real pockets darken (not every slight curve), then multiplied
into the colour by STRENGTH. Texels outside the UV islands are left to
pad_textures.py (run it afterwards). With a regions mask, hair (G) takes
the AO at full strength while skin (R) gets `skin` of it - a face wants its
sockets, not grime on the cheeks.

Usage: python apply_ao.py <in.glb> <ao.png> <out.glb> [strength=0.65] [power=1.6] [--regions mask.png skin=0.8] [--gain g]
  --gain: also scales the whole texture (a near-white shirt down to linen).
"""
import io, sys
import numpy as np
from PIL import Image, ImageFilter
from glbio import Glb
from pad_textures import image_bytes, set_images


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src, aop, dst = args[:3]
    strength = float(args[3]) if len(args) > 3 else 0.65
    power = float(args[4]) if len(args) > 4 else 1.6
    regions = skin_amt = None
    if "--regions" in sys.argv:
        i = sys.argv.index("--regions")
        regions = sys.argv[i + 1]; skin_amt = float(sys.argv[i + 2]) if len(sys.argv) > i + 2 else 0.8
    g = Glb(src); J = g.json
    mat = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    img_i = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    col = Image.open(io.BytesIO(image_bytes(g, img_i))).convert("RGB")
    ao = Image.open(aop).convert("L").resize(col.size, Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.0))
    raw = np.asarray(Image.open(aop).convert("L").resize(col.size, Image.NEAREST), np.float32) / 255.0
    a = np.asarray(ao, np.float32) / 255.0
    a = np.clip(a, 0, 1) ** power
    # Texels the bake never touched (outside every UV island) stay as they are.
    a[raw < 0.004] = 1.0
    amount = np.full(a.shape, strength, np.float32)
    if regions:
        m = np.asarray(Image.open(regions).convert("RGB").resize(col.size, Image.BILINEAR), np.float32) / 255.0
        # Eyes (B) keep their whites: the socket's shade is on the lids around them.
        amount = strength * (1.0 - m[..., 0] * (1.0 - skin_amt)) * (1.0 - m[..., 2])
    shade = 1.0 - amount * (1.0 - a)
    if "--gain" in sys.argv:
        shade = shade * float(sys.argv[sys.argv.index("--gain") + 1])
    c = np.asarray(col, np.float32) * shade[..., None]
    out = Image.fromarray(np.clip(c + 0.5, 0, 255).astype(np.uint8))
    buf = io.BytesIO(); out.save(buf, "JPEG", quality=92)
    set_images(g, {img_i: buf.getvalue()})
    g.save(dst)
    print("apply_ao: %s: mean AO %.3f, min %.3f; texture mean %.1f -> %.1f" % (
        dst.split("/")[-1], a.mean(), a.min(), np.asarray(col, np.float32).mean(), c.mean()))


if __name__ == "__main__":
    main()
