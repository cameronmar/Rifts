"""Builds the HQ holo table's art from the Meshy sources in "3D Assets/UI/hq_table":
the empty projector table (table_2.png -> res/drawable-nodpi/hq_table.jpg) and the
station icons (icon_<id>.png, glowing on black -> hq_icon_<id>.png with the black
made transparent, so they read as light over the table).

Usage: python tools/ui_hq_assets.py
"""
import os
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "3D Assets", "UI", "hq_table")
OUT = os.path.join(HERE, "..", "app", "src", "main", "res", "drawable-nodpi")

Image.open(os.path.join(SRC, "table_2.png")).convert("RGB").save(os.path.join(OUT, "hq_table.jpg"), quality=86)
for f in sorted(os.listdir(SRC)):
    if not f.startswith("icon_"): continue
    im = Image.open(os.path.join(SRC, f)).convert("RGB")
    px = im.load()
    w, h = im.size
    out = Image.new("RGBA", im.size)
    o = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            a = max(r, g, b)
            a = 0 if a < 14 else min(255, int((a - 14) * 1.15))   # the black goes; the glass keeps a faint haze
            k = 255.0 / max(1, max(r, g, b))
            o[x, y] = (min(255, int(r * k)), min(255, int(g * k)), min(255, int(b * k)), a)
    box = out.getchannel("A").point(lambda v: 255 if v > 40 else 0).getbbox()
    if box: out = out.crop(box)
    out.thumbnail((256, 256))
    name = "hq_icon_" + f[5:-4] + ".png"
    out.save(os.path.join(OUT, name))
    print(name, out.size)
