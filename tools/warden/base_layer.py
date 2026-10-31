"""Puts the body's dark base layer back where the underclothes cover it.

Earlier fittings painted bands of the base layer as skin where the old shirt
left the forearms bare. The body-shaped shirt covers them (body_clothes.py),
but under armour the body shows between the plates, and there skin read as a
hole where the base layer reads as an undersleeve. Inside the garments
(<body>.inside.npy from body_clothes.py) skin-coloured texels take the base
layer's colour again and leave the skin region of the recolour map.

Usage: python base_layer.py <body.glb> <inside.npy> <regions.png> <out body.glb> <out regions.png>
"""
import io, sys
import numpy as np
from PIL import Image, ImageFilter
from glbio import Glb
from pad_textures import image_bytes, set_images

DARK = 40


def main():
    src, inside, regions, dst, dst_regions = sys.argv[1:6]
    g = Glb(src)
    J = g.json
    mat = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    k = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    tex = np.asarray(Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB"), float)
    h, w, _ = tex.shape
    ins = np.asarray(Image.fromarray(np.load(inside)).resize((w, h)).filter(ImageFilter.MinFilter(5))) > 128
    reg_img = Image.open(regions).convert("RGB")
    reg = np.asarray(reg_img.resize((w, h)), float)
    mx = tex.max(2)
    base = tex[(mx < DARK)].mean(0)
    skinlike = (mx > 70) & (tex[..., 0] > tex[..., 2] + 15) & (reg[..., 1] < 80)   # (not hair)
    sel = ins & skinlike
    tex[sel] = base
    buf = io.BytesIO(); Image.fromarray(tex.astype(np.uint8)).save(buf, "JPEG", quality=92)
    set_images(g, {k: buf.getvalue()})
    g.save(dst)
    r = np.asarray(reg_img, float).copy()
    small = np.asarray(Image.fromarray((sel * 255).astype(np.uint8)).resize(reg_img.size)) > 128
    r[small, 0] = 0
    Image.fromarray(r.astype(np.uint8)).save(dst_regions)
    print("base_layer: %d texels back to the base layer %s -> %s" % (sel.sum(), tuple(int(x) for x in base), dst))


if __name__ == "__main__":
    main()
