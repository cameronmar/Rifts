"""Cleans the underclothes' texture of the donor's own skin and stray lines.

The donor's texture paints its skin into the cloth - a band of ankle between
the trouser cuffs and the shoes, frayed pink at the shirt's cuffs, the chest
in its laced neckline - and Meshy leaves thin pale lines along some trouser
seams. None of it follows the creator's skin colour. under_fit.py lists the
UVs of the lower trousers and shoes and of the shirt (under_clean<suffix>.json);
here, inside those:
  trousers, shoes: bright texels (the skin, the pale lines)
  shirt:           skin-coloured texels (warm: red well above green), and
                   away from the laces, thin dark strokes
are dropped and refilled from the cloth around them (pad_textures.grow).
Run it after pad_textures.py: padding refills each island's rim from the
nearest island, which near a shirt island can be linen - the corners of
trouser triangles then sampled white specks. Here the whole of every
trouser triangle (and a texel round it, for filtering) is checked.

Usage: python under_clean.py <models dir> <suffix, "" or "_f"> <under_clean.json>
"""
import io, json, os, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageMath
from glbio import Glb
from pad_textures import grow, image_bytes, set_images, used_images

PIECES = ("torso", "forearm_l", "forearm_r", "legs", "boots")
BRIGHT = 125     # trousers/shoes: any channel above this is skin or a seam line (0-255)
WARM = 35        # shirt: red this far above green is skin (linen and the cord are near grey)
STROKE = 35      # plain shirt: this much darker than the cloth around it is a drawn line


def uv_mask(tris, size):
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    for t in tris:
        d.polygon([(u * size[0], v * size[1]) for u, v in t], fill=255)
    return m


def main():
    models, suffix, listing = sys.argv[1:4]
    clean = json.load(open(listing))
    files = [os.path.join(models, "under_%s%s.glb" % (p, suffix)) for p in PIECES]
    glbs = [Glb(f) for f in files]
    g0 = glbs[0]
    img_i = g0.json["textures"][g0.json["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    tex = Image.open(io.BytesIO(image_bytes(g0, img_i))).convert("RGB")
    r, g, b = tex.split()
    bright = ImageChops.lighter(ImageChops.lighter(r, g), b).point(lambda x: 255 if x > BRIGHT else 0)
    warm = ImageMath.lambda_eval(lambda a: (a["r"] - a["g"] > WARM) * (a["r"] > 115) * 255, r=r, g=g).convert("L")
    trousers, shirt = uv_mask(clean["trousers"], tex.size), uv_mask(clean["shirt"], tex.size)
    grown = lambda m: m.filter(ImageFilter.MaxFilter(3))   # and the texels filtering blends in
    bad = ImageChops.lighter(ImageChops.subtract(ImageChops.multiply(grown(trousers), bright), shirt),
                             ImageChops.subtract(ImageChops.multiply(grown(shirt), warm), trousers))
    # The plain shirt: thin dark strokes Meshy drew across the linen (a texel
    # well below the cloth around it), not the laced neckline's cords.
    if "plain_shirt" in clean:
        lum = tex.convert("L")
        dark = ImageMath.lambda_eval(lambda a: (a["m"] - a["l"] > STROKE) * 255, m=lum.filter(ImageFilter.MedianFilter(15)), l=lum).convert("L")
        bad = ImageChops.lighter(bad, ImageChops.multiply(grown(uv_mask(clean["plain_shirt"], tex.size)), dark))
    bad = grown(bad)
    n = sum(bad.histogram()[128:])
    # Refill only from texels the cloth's triangles cover (padded rims included).
    every = [t for g_ in glbs for ts in used_images(g_).values() for t in ts]
    tex = grow(tex, ImageChops.subtract(uv_mask(every, tex.size), bad), rounds=64)
    buf = io.BytesIO(); tex.save(buf, "JPEG", quality=92); data = buf.getvalue()
    for f, g_ in zip(files, glbs):
        # Every piece embeds the same image (one GPU texture).
        k = g_.json["textures"][g_.json["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
        set_images(g_, {k: data})
        g_.save(f)
    print("under_clean: %d texels refilled -> %s" % (n, ", ".join(os.path.basename(f) for f in files)))


if __name__ == "__main__":
    main()
