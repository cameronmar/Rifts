"""Rank icons the Meshy sheets (gen_skill_icons.py) don't cover, made offline:

  - Legendary: the sixth utility rank (SkillTreeData::kUtilityTierNames). Each
    utility skill's Grand Master icon gets a radiant orange ring and six pips.
  - Mining: its six ranks, from the pickaxe picture (item_icons.py's
    "pickaxe") on the sheets' charcoal ground, with the same rings and pips.

Usage: python tools/ui/rank_icons.py
-> app/src/main/assets/icons/skills/<rank>_<skill>.png (128 px)
"""
import math, os, re
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "app", "src", "main", "assets", "icons", "skills")
PICK = os.path.join(ROOT, "app", "src", "main", "assets", "ui", "icons", "pickaxe.png")
# gen_skill_icons.py's five rank rings, and the Legendary one after them.
RANK_RINGS = [(176, 120, 72), (150, 154, 162), (205, 212, 222), (227, 184, 92), (255, 236, 170), (255, 146, 54)]
RANKS = ["Novice", "Apprentice", "Journeyman", "Master", "Grand Master", "Legendary"]


def slug(name):
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def utility_words():
    """The word after the rank in each utility chain ("Blacksmith", "Miner"...)."""
    t = open(os.path.join(ROOT, "app/src/main/cpp/SkillTreeData.h"), encoding="utf-8").read()
    return sorted(set(re.findall(r'\{"Legendary ([^"]+)",', t)))


def ring(im, rank):
    """The rank ring at the icon's edge, glowing for the top two ranks."""
    col = RANK_RINGS[rank]
    if rank >= 4:
        glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse((2, 2, 125, 125), outline=col + (170,), width=12 if rank == 4 else 14)
        im = Image.alpha_composite(glow.filter(ImageFilter.GaussianBlur(4 if rank == 4 else 5)), im)
    ImageDraw.Draw(im).ellipse((4, 4, 123, 123), outline=col + (255,), width=6 if rank < 4 else 8 if rank == 4 else 9)
    return im


def pips(im, rank):
    d = ImageDraw.Draw(im)
    col = RANK_RINGS[rank]
    gap = 13 if rank < 5 else 12.5
    for k in range(rank + 1):
        x = 64 + (k - rank / 2) * gap
        r = 4 if rank < 5 else 3.5
        d.ellipse((x - r, 112 - r, x + r, 112 + r), fill=col + (255,), outline=(20, 20, 24, 255))
    return im


def legendary(gm):
    """A Grand Master icon raised to Legendary: the old pips covered, a new ring and six pips."""
    im = gm.convert("RGBA")
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((24, 103, 104, 121), radius=9, fill=(18, 16, 20, 255))
    im = ring(im, 5)
    return pips(im, 5)


def ground():
    """The sheets' look: dark charcoal with a soft vignette."""
    im = Image.new("RGBA", (128, 128), (0, 0, 0, 255))
    px = im.load()
    for y in range(128):
        for x in range(128):
            r = math.hypot(x - 64, y - 60) / 64.0
            v = max(0.0, 1.0 - r * r * 0.75)
            c = int(16 + 30 * v)
            px[x, y] = (c, c - 1, c + 2, 255)
    return im


def mining(rank):
    base = ground()
    pick = Image.open(PICK).convert("RGBA")
    pick = pick.crop(pick.getbbox()).rotate(-38, resample=Image.BICUBIC, expand=True)
    pick = ImageEnhance.Brightness(pick).enhance(1.45)
    s = 112.0 / max(pick.size)
    pick = pick.resize((max(1, int(pick.width * s)), max(1, int(pick.height * s))), Image.LANCZOS)
    # A warm rim, like the sheets' lighting.
    halo = Image.new("RGBA", pick.size, (255, 170, 80, 0))
    halo.putalpha(pick.split()[3].filter(ImageFilter.GaussianBlur(4)).point(lambda a: int(a * 0.7)))
    x, y = (128 - pick.width) // 2, (122 - pick.height) // 2
    base.alpha_composite(halo, (x, y))
    base.alpha_composite(pick, (x, y))
    return pips(ring(base, rank), rank)


def main():
    made = 0
    for word in utility_words():
        if word == "Miner": continue
        gm = os.path.join(OUT, slug("Grand Master " + word) + ".png")
        if not os.path.exists(gm):
            print("no Grand Master icon for", word); continue
        legendary(Image.open(gm)).convert("RGB").save(os.path.join(OUT, slug("Legendary " + word) + ".png"))
        made += 1
    for rank, name in enumerate(RANKS):
        mining(rank).convert("RGB").save(os.path.join(OUT, slug(name + " Miner") + ".png"))
        made += 1
    print("icons:", made)


if __name__ == "__main__":
    main()
