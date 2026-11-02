"""Marks a body's neck base as skin in its recolour mask.

The mask (head_mask.py) finds skin by chromaticity against the cheeks; the
painted band round the shirt's neckline (body_clothes.py / under_clean.py)
is off that and was left unmarked, so it kept its raw pink whatever skin
colour the player chose. Every texel under a triangle of the neck base
(vertices within BAND of the neck joint's height and REACH of its axis) that
isn't hair (G) becomes skin (R = 255).

With --tone, the body's colour texture is rewritten too: across the band
each texel's neighbourhood luminance is brought to the skin's median (the
neck was painted lighter and the chest in the neckline darker, which read
as a bib under every head); fine detail stays.

Usage: python neck_skin.py <body.glb> <regions.png> <out regions.png> [--tone <out body.glb>]
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from glbio import Glb, mat_inv
from pad_textures import image_bytes, set_images

BAND = (-0.12, 0.03)   # m about the neck joint
REACH = 0.17           # m from the neck axis


def main():
    body_path, mask_path, out_path = sys.argv[1:4]
    tone = sys.argv[sys.argv.index("--tone") + 1] if "--tone" in sys.argv else None
    g = Glb(body_path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"])); UV = np.array(g.read(at["TEXCOORD_0"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    IBM = g.read(skin["inverseBindMatrices"])
    neck = np.array(mat_inv(list(IBM[names.index("neck")]))[12:15])
    r = np.linalg.norm(P[:, [0, 2]] - neck[[0, 2]], axis=1)
    band = (P[:, 1] > neck[1] + BAND[0]) & (P[:, 1] < neck[1] + BAND[1]) & (r < REACH)
    tris = I[band[I].all(1)]
    m = Image.open(mask_path).convert("RGB")
    w, h = m.size
    cover = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(cover)
    for t in tris:
        d.polygon([(UV[v, 0] * w, UV[v, 1] * h) for v in t], fill=255, outline=255)
    c = np.asarray(cover) > 0
    a = np.array(m)
    hair = a[:, :, 1] > 64
    # Not the dark base layer under the clothes (never skin): the texture's own luminance decides.
    mat = J["materials"][pr.get("material", 0)]
    k = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
    lum = np.asarray(im.convert("L").resize((w, h), Image.BILINEAR))
    sel = c & ~hair & (lum > 70)
    before = (a[:, :, 0] > 128)[sel].mean() if sel.any() else 0
    a[sel, 0] = 255
    Image.fromarray(a).save(out_path)
    print("neck_skin: %d neck-base triangles, %d texels, %.0f%% were skin already -> %s"
          % (len(tris), int(sel.sum()), before * 100, out_path))
    if tone:
        t = np.asarray(im, np.float32)
        big = np.array(Image.fromarray(a).resize(im.size, Image.NEAREST))
        selt = np.array(Image.fromarray((sel * 255).astype(np.uint8)).resize(im.size, Image.NEAREST)) > 0
        skin_t = (big[:, :, 0] > 128) & (big[:, :, 1] < 64) & (big[:, :, 2] < 64) & ~selt
        luma = lambda x: x @ np.array([0.299, 0.587, 0.114], np.float32)
        ref, band = np.median(luma(t[skin_t])), np.median(luma(t[selt]))
        # Broad tone differences across the band (the neck lighter, the chest
        # darker) go; fine detail stays: each texel is scaled by the skin
        # median over its own neighbourhood's (blurred) luminance.
        L = luma(t)
        Lb = np.where(selt, L, 0.0); Wb = selt.astype(np.float32)
        rad = max(8, im.width // 85)
        blur = lambda x: np.asarray(Image.fromarray(np.clip(x, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(rad)), np.float32)
        Lb = blur(Lb); Wb = blur(Wb * 255.0) / 255.0
        local = Lb / np.maximum(Wb, 1e-3)
        scale = np.clip(ref / np.maximum(local, 1.0), 0.6, 1.6)
        t[selt] = np.clip(t[selt] * scale[selt][:, None], 0, 255)
        buf = io.BytesIO(); Image.fromarray(t.astype(np.uint8)).save(buf, "JPEG", quality=92)
        set_images(g, {k: buf.getvalue()}); g.save(tone)
        print("neck_skin: band luminance %.0f -> skin %.0f (%d texels) -> %s" % (band, ref, int(selt.sum()), tone))


if __name__ == "__main__":
    main()
