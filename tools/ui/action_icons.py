"""Icons for the HUD's one action button (docs/PROLOGUE_LAYOUT.md section 3):
the attack button swaps its icon for what a tap will do - Talk, Open, Mine,
Harvest, Use, Build... Made in Meshy as one 4x4 sheet (like gen_skill_icons.py),
sliced, and masked round so they sit inside the button's steel-and-gold ring.

Usage: python action_icons.py <work_dir>
       (an existing sheet_actions.png in work_dir is reused: re-slicing is free)
Writes app/src/main/res/drawable-nodpi/act_<name>.png
"""
import os, sys
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "meshy"))
import meshy  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "app", "src", "main", "res", "drawable-nodpi")
STYLE = ("A square image divided into a perfect 4 by 4 grid of 16 equal square cells separated by thin black gutters. "
         "Each cell holds one fantasy RPG action icon: a single bold, centered, instantly readable symbol rendered as "
         "polished embossed gold and steel metal with bevelled edges and soft 3D lighting, on a dark charcoal background "
         "with a soft vignette, consistent lighting and scale across all cells, high contrast, no frames, no text, "
         "no letters, no numbers. In reading order the cells are: ")
# In sheet order (16 cells).
ICONS = [
    ("attack", "two crossed swords"),
    ("talk", "a speech bubble"),
    ("open", "a treasure chest with its lid open"),
    ("mine", "a pickaxe striking a rock"),
    ("harvest", "a sickle over a sheaf of wheat"),
    ("use", "an open hand reaching for a lever"),
    ("build", "a hammer crossed with a carpenter's square"),
    ("search", "a burlap sack with a magnifying glass"),
    ("read", "an open book or ledger"),
    ("gate", "a wooden farm gate"),
    ("door", "a heavy wooden door with iron hinges"),
    ("repair", "a spanner and a toolbox"),
    ("pickup", "a hand picking up a coin"),
    ("rest", "a campfire"),
    ("enter", "a stone archway with light inside"),
    ("locked", "a padlock"),
]


def main():
    work = sys.argv[1]
    os.makedirs(work, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(work, "sheet_actions.png")
    if not os.path.exists(path):
        prompt = STYLE + "; ".join("%d) %s" % (i + 1, d) for i, (_, d) in enumerate(ICONS)) + "."
        if not meshy.generate_image(path, prompt):
            sys.exit("meshy failed")
    img = Image.open(path).convert("RGB")
    w, h = img.size
    size = 160
    mask = Image.new("L", (size * 4, size * 4), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, size * 4 - 1, size * 4 - 1), fill=255)
    mask = mask.filter(ImageFilter.GaussianBlur(size * 0.12)).resize((size, size), Image.LANCZOS)
    for i, (name, _) in enumerate(ICONS):
        r, c = divmod(i, 4)
        x0, y0, x1, y1 = c * w / 4, r * h / 4, (c + 1) * w / 4, (r + 1) * h / 4
        m = (x1 - x0) * 0.08
        cell = img.crop((int(x0 + m), int(y0 + m), int(x1 - m), int(y1 - m))).resize((size, size), Image.LANCZOS)
        out = Image.new("RGBA", (size, size))
        out.paste(cell, (0, 0), mask)
        out.save(os.path.join(OUT, "act_%s.png" % name))
        print("wrote act_%s.png" % name)


if __name__ == "__main__":
    main()
