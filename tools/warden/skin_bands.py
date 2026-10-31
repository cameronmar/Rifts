"""Paints the base body's dark base layer as skin where the underclothes
leave it bare - the band past the shirt's cuffs and around its collar.

under_fit.py lists the body triangles that stay bare (hands, neck) in
<out body>.paint.json. Inside those, texels of the dark base layer (not hair)
take the body's mean skin colour and join the skin region of its recolour
mask, so they follow the creator's skin colour like the rest of the skin.

<paint> may also be a texel mask (.npy, body_clothes.py writes one).

Usage: python skin_bands.py <body.glb> <paint.json|.npy> <regions.png> <out body.glb> <out regions.png> [dark=40]
  (a head preset's neck rim - the donor's collar - is a dark grey: use ~80)
  dark=nonskin: dark-grey texels and every texel the region map doesn't call skin or hair (a rim's pale collar too)
"""
import io, json, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter
import numpy as np
from glbio import Glb

DARK = 40        # base layer: no channel above this (0-255)


def uv_mask(tris, size):
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    for t in tris:
        d.polygon([(u * size[0], v * size[1]) for u, v in t], fill=255)
    return m.filter(ImageFilter.MaxFilter(5))   # cover the triangles' edge texels


def main():
    src, paint, regions, dst, dst_regions = sys.argv[1:6]
    arg = sys.argv[6] if len(sys.argv) > 6 else str(DARK)
    nonskin = arg == "nonskin"
    dark_max = DARK if nonskin else int(arg)
    g = Glb(src)
    J = g.json
    tris = [] if paint.endswith(".npy") else json.load(open(paint))
    mat = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    img_i = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    bv = J["bufferViews"][J["images"][img_i]["bufferView"]]
    o = bv.get("byteOffset", 0)
    tex = Image.open(io.BytesIO(bytes(g.bin[o:o + bv["byteLength"]]))).convert("RGB")
    reg = Image.open(regions).convert("RGB")
    reg_t = reg.resize(tex.size)
    r, gch, b = tex.split()
    bright = ImageChops.lighter(ImageChops.lighter(r, gch), b)
    dark = bright.point(lambda x: 255 if x < dark_max else 0)
    if nonskin:   # (the dark collar may be marked skin in the map: dark-grey texels go too)
        dark = ImageChops.lighter(bright.point(lambda x: 255 if x < 80 else 0), reg_t.split()[0].point(lambda x: 255 if x < 128 else 0))
    not_hair = reg_t.split()[1].point(lambda x: 255 if x < 80 else 0)
    area = Image.fromarray(np.load(paint)).resize(tex.size) if paint.endswith(".npy") else uv_mask(tris, tex.size)
    mask = ImageChops.multiply(ImageChops.multiply(area, dark), not_hair)
    # The body's mean skin colour (strong skin texels).
    skin_sel = reg_t.split()[0].point(lambda x: 255 if x > 230 else 0)
    n = sum(skin_sel.histogram()[255:]) or 1
    mean = tuple(int(round(sum(i * h for i, h in enumerate(ch.histogram(skin_sel))) / n)) for ch in tex.split())
    painted = sum(mask.histogram()[128:])
    tex.paste(Image.new("RGB", tex.size, mean), (0, 0), mask)
    # Soften the painted edges into the skin around them.
    tex = Image.composite(tex.filter(ImageFilter.GaussianBlur(1.5)), tex, mask.filter(ImageFilter.MaxFilter(3)))
    buf = io.BytesIO(); tex.save(buf, "JPEG", quality=92); data = buf.getvalue()
    # Rebuild the binary chunk with the new image bytes.
    old_view = J["images"][img_i]["bufferView"]
    new_bin, views = bytearray(), []
    for k, view in enumerate(J["bufferViews"]):
        view = dict(view)
        chunk = data if k == old_view else bytes(g.bin[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]])
        while len(new_bin) % 4: new_bin += b"\0"
        view["byteOffset"] = len(new_bin); view["byteLength"] = len(chunk)
        new_bin += chunk; views.append(view)
    J["bufferViews"] = views
    J["images"][img_i]["mimeType"] = "image/jpeg"
    g.bin = new_bin
    g.save(dst)
    # Painted texels join the skin region.
    rr, rg, rb = reg.split()
    rr.paste(255, (0, 0), mask.resize(reg.size))
    Image.merge("RGB", (rr, rg, rb)).save(dst_regions)
    print("skin_bands: %d texels painted skin %s (%d triangles) -> %s, %s" % (painted, mean, len(tris), dst, dst_regions))


if __name__ == "__main__":
    main()
