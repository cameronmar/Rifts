"""Paints a bust head's skirt patch flat: the disc of texels its neck skirt
maps to (head_fit_bust.py records it in the glb's extras) takes the median
colour of the clean skin round it, and the normal map's disc goes flat. Run
after apply_ao.py, which shades the patch with the skirt's own (hidden, dark)
occlusion.

Usage: python skirt_paint.py <head.glb> [regions.png]
  With the recolour mask the disc takes the median of the head's skin texels (the
  neck right under a chin is baked dark; the player's skin colour is applied by
  luma, so the average skin reads right); without it, the skin round the disc.
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images


def main():
    path = sys.argv[1]
    regions = sys.argv[2] if len(sys.argv) > 2 else None
    g = Glb(path); J = g.json
    ex = J.get("extras", {})
    if "skirtUV" not in ex:
        print("skirt_paint: no skirt patch recorded in", path); return
    u, v = ex["skirtUV"]; rad = ex["skirtRadius"]
    mat = J["materials"][J["meshes"][0]["primitives"][0].get("material", 0)]
    k = J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
    a = np.array(im); h, w = a.shape[:2]
    cx, cy = u * w, v * h
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.hypot(xx - cx, yy - cy)
    inner = d <= rad * w + 2
    ring = (d > rad * w + 4) & (d < rad * w + 12)
    if regions:
        m = np.array(Image.open(regions).convert("RGB").resize((w, h), Image.NEAREST))
        skin = (m[:, :, 0] > 128) & (m[:, :, 1] < 64) & (m[:, :, 2] < 64) & ~inner
        ring = skin if skin.sum() > 1000 else ring
    colour = np.median(a[ring].reshape(-1, 3), axis=0)
    a[inner] = colour
    buf = io.BytesIO(); Image.fromarray(a).save(buf, "JPEG", quality=92)
    repl = {k: buf.getvalue()}
    if "normalTexture" in mat:
        # The normal map too: flat (straight out) under the skirt.
        kn = J["textures"][mat["normalTexture"]["index"]]["source"]
        n = np.array(Image.open(io.BytesIO(image_bytes(g, kn))).convert("RGB"))
        if n.shape[:2] != a.shape[:2]:
            sy, sx = n.shape[0] / h, n.shape[1] / w
            yy2, xx2 = np.mgrid[0:n.shape[0], 0:n.shape[1]]
            inner_n = np.hypot(xx2 - cx * sx, yy2 - cy * sy) <= (rad * w + 2) * sx
        else:
            inner_n = inner
        n[inner_n] = (128, 128, 255)
        bn = io.BytesIO(); Image.fromarray(n).save(bn, "JPEG", quality=95); repl[kn] = bn.getvalue()
    set_images(g, repl); g.save(path)
    print("skirt_paint: %d texels at (%d, %d) painted %s%s" % (int(inner.sum()), cx, cy, colour.astype(int).tolist(),
                                                               ", normal map flattened" if "normalTexture" in mat else ""))


if __name__ == "__main__":
    main()
