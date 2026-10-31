"""Evens out a plain-cloth piece's texture: texels well off the cloth around
them take its colour.

body_clothes.py copies the trousers' look from the old fitted pieces, and
round the hips (hidden under a long tunic on the donor) those carry pale
scraps of the tunic's hem and smears. Trousers are plain cloth, so each texel
is compared with the median of the cloth around it (measured on a quarter-size
copy - a wide neighbourhood, cheaply), and one more than SPREAD off in
brightness takes the median's colour, keeping its own fine weave.

Usage: python cloth_clean.py <piece.glb> [...]   (in place; not for pieces with
laces or other real detail)
"""
import io, sys
import numpy as np
from PIL import Image, ImageFilter
from glbio import Glb
from pad_textures import image_bytes, set_images

SPREAD = 18      # brightness (0-255) off the local median that counts as a scrap
WINDOW = 25      # median window on the quarter-size copy (~100 texels)


def main():
    for path in sys.argv[1:]:
        g = Glb(path)
        im = Image.open(io.BytesIO(image_bytes(g, 0))).convert("RGB")
        w, h = im.size
        med = im.resize((w // 4, h // 4), Image.BILINEAR).filter(ImageFilter.MedianFilter(WINDOW)).resize((w, h), Image.BILINEAR)
        a, m = np.asarray(im, float), np.asarray(med, float)
        la, lm = a.mean(2), m.mean(2)
        off = np.abs(la - lm) > SPREAD
        # keep the weave: the median's colour plus this texel's small-scale detail
        fine = la - np.asarray(im.filter(ImageFilter.GaussianBlur(2)), float).mean(2)
        out = a.copy()
        out[off] = np.clip(m[off] + fine[off, None] * 0.6, 0, 255)
        buf = io.BytesIO(); Image.fromarray(out.astype(np.uint8)).save(buf, "JPEG", quality=92)
        set_images(g, {0: buf.getvalue()})
        g.save(path)
        print("cloth_clean: %s - %d texels evened (%.1f%%)" % (path, off.sum(), 100.0 * off.mean()))


if __name__ == "__main__":
    main()
