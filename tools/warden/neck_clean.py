"""Cleans the visible neck under the face presets (Cameron, 22 Nov: the throat band).

The busts end 4 cm (men) / 1 cm (women) above the neck joint, and the body's own neck shows below them.
Its texture there still held red and grey patches from the original model's head, and neck_skin.py's band
(up to 3 cm above the joint, light texels only) never reached them, so they weren't even marked as skin:
they kept their raw colours under every skin swatch.

Here, across the neck (BAND about the neck joint, within REACH of its axis), every texel under the neck's
triangles is marked skin (R 255, G 0, B 0) and painted the neck's own median skin colour, keeping only its
fine grain (each texel's luminance against a small blur, within +-GRAIN), so patches of any size go.

Usage: python neck_clean.py <body.glb> <regions.png> <out regions.png> <out body.glb>
(the regions map is shared by the game and hero tiers: run it on the hero body, then again on the game
body with the already-cleaned map as both in and out.)
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from glbio import Glb, mat_inv
from pad_textures import image_bytes, set_images

BAND = (-0.12, 0.10)   # m about the neck joint: below the shirt's neckline up past where the bust ends
REACH = 0.13           # m from the neck's axis: the neck and its base, where the neckline shows it
GRAIN = 0.06


def main():
    body_path, mask_path, out_mask, out_body = sys.argv[1:5]
    g = Glb(body_path); J = g.json
    pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
    P = np.array(g.read(at["POSITION"])); UV = np.array(g.read(at["TEXCOORD_0"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    IBM = g.read(skin["inverseBindMatrices"])
    neck = np.array(mat_inv(list(IBM[names.index("neck")]))[12:15])
    r = np.linalg.norm(P[:, [0, 2]] - neck[[0, 2]], axis=1)
    inb = (P[:, 1] > neck[1] + BAND[0]) & (P[:, 1] < neck[1] + BAND[1]) & (r < REACH)
    tris = I[inb[I].all(1)]
    mat = J["materials"][pr.get("material", 0)]
    k = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
    W, H = im.size
    cover = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(cover)
    for t in tris:
        d.polygon([(UV[v, 0] * W, UV[v, 1] * H) for v in t], fill=255, outline=255)
    sel = np.asarray(cover.filter(ImageFilter.MaxFilter(3))) > 0
    # The mask: all of it skin.
    m = Image.open(mask_path).convert("RGB")
    a = np.array(m)
    msel = np.asarray(Image.fromarray(sel.astype(np.uint8) * 255).resize(m.size, Image.NEAREST)) > 0
    a[msel] = (255, 0, 0)
    Image.fromarray(a).save(out_mask)
    # The colour: the median of the skin texels just around the neck (marked skin, light), with grain.
    t = np.asarray(im, np.float32)
    big = np.array(Image.fromarray(a).resize(im.size, Image.NEAREST))
    lum = t @ np.array([0.299, 0.587, 0.114], np.float32)
    ring = np.asarray(cover.filter(ImageFilter.MaxFilter(41))) > 0
    ref_sel = ring & ~sel & (big[:, :, 0] > 128) & (big[:, :, 1] < 64) & (lum > 90)
    if ref_sel.sum() < 50: ref_sel = (big[:, :, 0] > 128) & (big[:, :, 1] < 64) & (lum > 90)
    ref = np.median(t[ref_sel], axis=0)
    blur = np.asarray(Image.fromarray(np.clip(lum, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)), np.float32)
    fine = np.clip(lum / np.maximum(blur, 1.0), 1 - GRAIN, 1 + GRAIN)
    t[sel] = np.clip(ref[None, :] * fine[sel][:, None], 0, 255)
    buf = io.BytesIO(); Image.fromarray(t.astype(np.uint8)).save(buf, "JPEG", quality=92)
    set_images(g, {k: buf.getvalue()}); g.save(out_body)
    print("neck_clean: %d triangles, %d texels painted skin %s -> %s, %s" % (len(tris), int(sel.sum()), ref.astype(int), out_mask, out_body))


if __name__ == "__main__":
    main()
