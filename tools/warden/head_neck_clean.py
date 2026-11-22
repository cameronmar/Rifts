"""Cleans the strip of neck under a face preset's jaw (Cameron, 22 Nov: the throat band).

The busts (Meshy) carry the original's dark under-jaw shading on their short neck, and their recolour mask
marks only part of it as skin, in ragged texel steps: under any swatch it read as dark red patches between
the beard and the body's neck. Here every texel under the head's triangles below its bottom edge + BAND
that isn't hair (mask G) becomes skin (mask R 255) and is painted the head's own median skin colour, with
its fine grain kept (+-GRAIN).

Usage: python head_neck_clean.py <head.glb> <regions.png> [--band 0.05]  (both rewritten in place)
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from glbio import Glb
from pad_textures import image_bytes, set_images

GRAIN = 0.06


def main():
    head_path, mask_path = sys.argv[1:3]
    band = float(sys.argv[sys.argv.index("--band") + 1]) if "--band" in sys.argv else 0.05
    g = Glb(head_path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"])); UV = np.array(g.read(at["TEXCOORD_0"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    low = P[:, 1] < P[:, 1].min() + band
    tris = I[low[I].all(1)]
    mat = J["materials"][pr.get("material", 0)]
    k = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
    W, H = im.size
    cover = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(cover)
    for t in tris:
        d.polygon([(UV[v, 0] * W, UV[v, 1] * H) for v in t], fill=255, outline=255)
    area = np.asarray(cover.filter(ImageFilter.MaxFilter(3))) > 0
    m = Image.open(mask_path).convert("RGB")
    a = np.array(m)
    big = np.array(m.resize(im.size, Image.NEAREST))
    hair = big[:, :, 1] > 64
    sel = area & ~hair
    t = np.asarray(im, np.float32)
    lum = t @ np.array([0.299, 0.587, 0.114], np.float32)
    skin = (big[:, :, 0] > 128) & ~hair & ~area & (lum > 80)
    ref = np.median(t[skin], axis=0)
    blur = np.asarray(Image.fromarray(np.clip(lum, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)), np.float32)
    fine = np.clip(lum / np.maximum(blur, 1.0), 1 - GRAIN, 1 + GRAIN)
    t[sel] = np.clip(ref[None, :] * fine[sel][:, None], 0, 255)
    msel = np.asarray(Image.fromarray(sel.astype(np.uint8) * 255).resize(m.size, Image.NEAREST)) > 0
    a[msel] = (255, 0, 0)
    Image.fromarray(a).save(mask_path)
    buf = io.BytesIO(); Image.fromarray(t.astype(np.uint8)).save(buf, "JPEG", quality=92)
    set_images(g, {k: buf.getvalue()}); g.save(head_path)
    print("head_neck_clean: %s %d triangles, %d texels painted %s" % (head_path, len(tris), int(sel.sum()), ref.astype(int)))


if __name__ == "__main__":
    main()
