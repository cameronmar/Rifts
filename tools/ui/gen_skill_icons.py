"""Skill icons for the skill web and HUD spell slots, made in Meshy as
4x4 sheets (16 icons per ~9-credit image) and sliced.

  - one sheet per element: its 15 skills in tree order + the element emblem
  - one motif sheet: a symbol per weapon/utility chain + the web's centre
    emblem; each chain's five ranks are composed from its motif with a
    rank ring (bronze, iron, steel, gold, radiant) and rank pips.

Usage: python gen_skill_icons.py <work_dir> <assets/icons/skills dir> [sheet ...]
       sheets: fire water wind earth motifs (default: all); existing sheet
       images in work_dir are reused, so re-slicing costs nothing.
"""
import json, os, re, sys
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "meshy"))
import meshy  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
STYLE = ("A square image divided into a perfect 4 by 4 grid of 16 equal square cells separated by thin black gutters. "
         "Each cell holds one fantasy RPG skill icon: a single bold, centered, instantly readable symbol on a dark "
         "charcoal background with a soft vignette, painterly dark-fantasy game art, consistent lighting and scale across "
         "all cells, high contrast, no frames, no text, no letters, no numbers. ")
ELEMENTS = {
    "fire": ("kFireTree", "FIRE: orange-red flames, embers, magma, molten gold", "Fire emblem: a stylized flame sigil"),
    "water": ("kWaterTree", "WATER: deep blue water, waves, foam, abyssal teal", "Water emblem: a stylized wave sigil"),
    "wind": ("kWindTree", "WIND: pale teal-white air currents, gusts, cyclones, feathers", "Wind emblem: a stylized swirl sigil"),
    "earth": ("kEarthTree", "EARTH: brown stone, boulders, crystals, cracked ground", "Earth emblem: a stylized mountain sigil"),
}
MOTIFS = [  # (tree, symbol)
    ("kOneHandedTree", "a single one-handed longsword"), ("kTwoHandedTree", "a heavy two-handed greataxe"),
    ("kRangedTree", "a drawn longbow with an arrow"), ("kShieldTree", "a heater shield"),
    ("kSmithingTree", "an anvil with a smithing hammer"), ("kLockpickingTree", "a padlock with a lockpick"),
    ("kSneakTree", "a hooded figure in shadow with a dagger"), ("kCartographerTree", "a rolled map with a compass"),
    ("kAppraisalTree", "a magnifying glass over a gemstone"), ("kAthleticismTree", "a winged boot in motion"),
    ("kTransfigurationTree", "a swirl turning a stone into a bird"), ("kSupportTree", "a silver tree emblem with healing light"),
    ("kSummoningTree", "a glowing summoning circle"), ("kEnchantingTree", "a glowing rune carved on a blade"),
    ("kAlterationTree", "a crystal changing shape"), ("center", "the RIFTS emblem: a cracked portal ring in steel and gold"),
]
RANK_RINGS = [(176, 120, 72), (150, 154, 162), (205, 212, 222), (227, 184, 92), (255, 236, 170)]


def slug(name):
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def trees():
    t = open(os.path.join(ROOT, "app/src/main/cpp/SkillTreeData.h"), encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"std::array<SkillNode,\s*\d+>\s*(k\w+Tree)\s*=\s*\{\{(.*?)\}\};", t, re.S):
        out[m.group(1)] = [n for n, _, _ in re.findall(r'\{"([^"]+)",\s*Branch::(\w+),\s*(\d)', m.group(2))]
    return out


def sheet(work, key, prompt):
    path = os.path.join(work, "sheet_%s.png" % key)
    if not os.path.exists(path):
        meshy.generate_image(path, prompt)
    return Image.open(path).convert("RGB")


def cells(img):
    """16 icons, each cropped inside its cell (past the gutters), 128 px."""
    w, h = img.size
    out = []
    for r in range(4):
        for c in range(4):
            x0, y0, x1, y1 = c * w / 4, r * h / 4, (c + 1) * w / 4, (r + 1) * h / 4
            m = (x1 - x0) * 0.07
            out.append(img.crop((int(x0 + m), int(y0 + m), int(x1 - m), int(y1 - m))).resize((128, 128), Image.LANCZOS))
    return out


def ranked(icon, rank):
    """A chain motif at rank 0-4: coloured rank ring + pips."""
    im = icon.copy().convert("RGBA")
    d = ImageDraw.Draw(im)
    col = RANK_RINGS[rank]
    d.ellipse((4, 4, 123, 123), outline=col + (255,), width=6 if rank < 4 else 8)
    if rank == 4:
        glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse((2, 2, 125, 125), outline=col + (160,), width=12)
        im = Image.alpha_composite(glow.filter(ImageFilter.GaussianBlur(4)), im)
        d = ImageDraw.Draw(im)
    for k in range(rank + 1):
        x = 64 + (k - rank / 2) * 13
        d.ellipse((x - 4, 108, x + 4, 116), fill=col + (255,), outline=(20, 20, 24, 255))
    return im


def main():
    work, out = sys.argv[1], sys.argv[2]
    want = sys.argv[3:] or list(ELEMENTS) + ["motifs"]
    os.makedirs(work, exist_ok=True); os.makedirs(out, exist_ok=True)
    tr = trees()
    for key in want:
        if key in ELEMENTS:
            tree, theme, emblem = ELEMENTS[key]
            names = tr[tree]
            listing = "; ".join("%d. %s" % (i + 1, n) for i, n in enumerate(names)) + "; 16. " + emblem
            img = sheet(work, key, STYLE + "Element theme " + theme + ". Cells in reading order (left to right, top to bottom): " + listing + ".")
            icons = cells(img)
            for n, ic in zip(names, icons): ic.save(os.path.join(out, slug(n) + ".png"))
            icons[15].save(os.path.join(out, "element_" + key + ".png"))
        elif key == "motifs":
            listing = "; ".join("%d. %s" % (i + 1, s) for i, (_, s) in enumerate(MOTIFS))
            img = sheet(work, key, STYLE + "Steel, gold and silver colours. Cells in reading order (left to right, top to bottom): " + listing + ".")
            icons = cells(img)
            for (tree, _), ic in zip(MOTIFS, icons):
                if tree == "center":
                    ic.save(os.path.join(out, "center_emblem.png")); continue
                for rank, n in enumerate(tr[tree]):
                    ranked(ic, rank).convert("RGB").save(os.path.join(out, slug(n) + ".png"))
        print("icons:", key)


if __name__ == "__main__":
    main()
