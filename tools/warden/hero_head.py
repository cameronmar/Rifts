"""Makes a hero (close-up) head preset from a game one.

The game head's texture was shrunk to 1536 (strip_textures.py); the hero one
wears the Meshy original at full size, cleaned the same way (face_clean.py,
pad_textures.py), on the game head's mesh rounded by hero_subdivide.py. The
fit, weights, mask and recolour lumas carry over (same UVs, same colours).
Refuses an original that doesn't match the game texture (wrong file; ~12-21 is normal -
the game one padded over the parts of the original it dropped).

Usage: python hero_head.py <game head.glb> <original tex_base_color.png> <regions.png> <out hero head.glb>
"""
import io, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    game, original, regions, out = sys.argv[1:5]
    g = Glb(game)
    small = Image.open(io.BytesIO(image_bytes(g, 0))).convert("RGB")
    big = Image.open(original).convert("RGB")
    diff = np.abs(np.asarray(big.resize(small.size), float) - np.asarray(small, float)).mean()
    print("hero_head: %s vs original %dx%d - mean difference %.1f / 255" % (os.path.basename(game), big.width, big.height, diff))
    assert diff < 25, "the original doesn't match this head's texture"
    buf = io.BytesIO(); big.save(buf, "JPEG", quality=92)
    set_images(g, {0: buf.getvalue()})
    tmp = os.path.join(tempfile.gettempdir(), "hero_head_%d.glb" % os.getpid())
    g.save(tmp)
    run = lambda *a: subprocess.run([sys.executable, os.path.join(HERE, a[0])] + list(a[1:]), check=True)
    run("face_clean.py", tmp, regions, tmp)
    run("pad_textures.py", tmp)
    run("hero_subdivide.py", tmp, out)
    os.remove(tmp)


if __name__ == "__main__":
    main()
