"""The second UI art pass (3 Dec 2026): every HUD marker, menu symbol and small emblem that was still a flat
circle, stroke or text glyph, made as steel-and-gold art. Each sheet is ONE Meshy image-to-image call
(~9 credits, nano-banana-pro, styled on the menu concepts and the HUD icon sheet) holding a grid of pieces on
flat magenta, which this script keys out and cuts into separate see-through PNGs.

  python tools/ui/kit_sheets.py            cut every sheet in tools/ui/src (asks Meshy only for missing ones)
  python tools/ui/kit_sheets.py markers    just that sheet (or emblems, wide, wall)

Sheets live in tools/ui/src/sheet_<name>.png; to remake one, delete it and rerun (it costs credits).
Pieces go to app/src/main/res/drawable-nodpi/<name>.png (names below; None = a cell that isn't used).
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "meshy"))
OUT = os.path.join(ROOT, "app", "src", "main", "res", "drawable-nodpi")
REFS = [os.path.join(ROOT, "3D Assets", "Menus", "Meshy_AI_inventory-menu-concept.png"),
        os.path.join(HERE, "src", "hud_icons_sheet.png")]

STYLE = ("Game UI sprite sheet for a dark fantasy mobile RPG, matching the reference art exactly: engraved dark gunmetal "
         "steel, polished antique gold, small glowing blue sapphire gems, bevelled edges, soft top-left lighting, painterly "
         "3D rendered, crisp edges. The image is a perfect {n} by {n} grid of {k} equal square cells. The ENTIRE background, "
         "including between and around every piece, is one solid flat pure magenta colour (#FF00FF) with no gradient, "
         "no texture, no shadow, no vignette and no cell borders or gutter lines. Each cell holds exactly one isolated "
         "object, centred, seen straight on, filling about 70 percent of its cell, never touching the cell edges, with no "
         "drop shadow on the background. No text, no letters, no numbers, no words anywhere unless a cell asks for a "
         "punctuation mark. In reading order, left to right, top to bottom, the cells are: ")

# name -> (grid size, [(piece name, description)], output size in px)
SHEETS = {
    "markers": (4, 160, [
        ("hud_knob", "a joystick thumb knob seen from directly above: a round domed polished gunmetal steel boss with a thin antique gold rim and a small blue sapphire in its centre"),
        ("hud_compass_dial", "a round compass face seen from above: a dark engraved steel disc with a raised gold rim, eight small gold tick marks evenly round the inside of the rim (the four at top, bottom, left and right longer), a tiny blue gem at the very top of the rim, the centre plain dark steel"),
        ("hud_compass_needle", "a compass needle pointing straight up: a slender polished gold blade-shaped needle, the upper half bright gold, the lower half dark blued steel, a small round steel hub with a blue gem in the middle"),
        ("map_player", "a top-down map arrow pointing straight up: a polished silver steel arrowhead chevron with a gold edge and a notch cut in its back"),
        ("map_enemy", "a small round blood-red ruby gem set in a dark steel bezel"),
        ("map_fire", "a small bright orange flame inside a round gold bezel ring"),
        ("map_beacon", "a round gold ring setting with a glowing warm amber light in its middle"),
        ("map_objective", "a diamond shaped (a square turned 45 degrees) faceted golden topaz gem in a polished gold frame"),
        ("map_quest_new", "a bold polished gold exclamation mark embossed on a small round dark steel medallion with a gold rim"),
        ("map_quest_done", "a bold polished gold question mark embossed on a small round dark steel medallion with a gold rim"),
        ("map_person", "a small round sky-blue sapphire set in a polished silver bezel"),
        ("hud_slot_empty", "a dim dark steel disc with a faint engraved four-pointed star in its middle, unlit"),
        ("ui_stud_gold", "a small round polished gold stud, a domed rivet head"),
        ("ui_stud_steel", "a small round dim dark steel stud, a domed rivet head, unlit"),
        ("ui_crown", "a small ornate gold crown with three blue sapphires"),
        ("ui_dice", "two carved ivory dice with gold pips, tumbling"),
    ]),
    "emblems": (4, 192, [
        ("ui_medallion", "a round polished gold medallion with a raised eight-pointed star in relief on its face and a beaded rim"),
        ("ui_star", "a five-pointed star of polished bevelled gold, each point ridged down its middle"),
        ("ui_star_empty", "a five-pointed star of dark unlit steel, recessed and dull, with a thin dim gold edge"),
        ("ui_check", "a bold check mark (tick) of polished bevelled gold"),
        ("ui_plus", "a bold plus sign of polished bevelled gold with a small blue gem at its centre"),
        ("ui_minus", "a bold short horizontal bar of polished bevelled gold"),
        ("ui_skull", "a small grim skull emblem of pale bone-white steel with dark eye holes"),
        ("ui_keep", "a small castle keep tower emblem of dark steel with gold trim and a blue banner"),
        ("collar_on_peg", "a heavy black iron slave collar, a thick riveted ring with a broken hasp, hanging from a short round wooden peg above it"),
        ("collar_peg", "a short round dark wooden peg sticking out of a wall, seen from the front, with a little iron nail head"),
        ("ui_anvil", "a small dark steel blacksmith's anvil"),
        ("ui_gem_blue", "a round faceted blue sapphire in a gold bezel"),
        ("ui_gem_red", "a round faceted red ruby in a gold bezel"),
        ("ui_gem_green", "a round faceted green emerald in a gold bezel"),
        ("ui_gem_violet", "a round faceted violet amethyst in a gold bezel"),
        ("ui_gem_grey", "a round dull grey unlit stone in a dark steel bezel"),
    ]),
    # The inventory doll's empty slots that had no picture (shown dimmed), and a few spares.
    "slots": (3, 128, [
        ("slot_neck", "a gold necklace with a single blue sapphire pendant, laid in a loop"),
        ("slot_ear", "a single small gold earring with a dangling blue gem drop"),
        ("slot_shoulder", "a single steel shoulder pauldron with gold trim, seen from the side"),
        ("slot_ring", "a single gold ring with a blue sapphire, seen at a slight angle"),
        ("slot_belt", "a coiled dark leather belt with an ornate gold buckle"),
        ("slot_cloak", "a folded dark blue hooded cloak with a gold clasp"),
        ("ui_hourglass", "a small brass hourglass with blue sand"),
        ("ui_scroll", "a rolled parchment scroll tied with a red ribbon"),
        ("ui_key", "an ornate old gold key"),
    ]),
}


def generate(name):
    import meshy
    n, _, pieces = SHEETS[name]
    prompt = STYLE.format(n=n, k=n * n) + "; ".join("%d) %s" % (i + 1, d) for i, (_, d) in enumerate(pieces)) + "."
    path = os.path.join(HERE, "src", "sheet_%s.png" % name)
    if not meshy.generate_image(path, prompt, REFS, "1:1"):
        sys.exit("meshy failed: " + name)


def key_out(cell):
    """Alpha from how far each pixel is from the magenta, with the magenta taken back out of the edges."""
    a = np.asarray(cell.convert("RGB")).astype(np.float32) / 255.0
    border = np.concatenate([a[:6].reshape(-1, 3), a[-6:].reshape(-1, 3), a[:, :6].reshape(-1, 3), a[:, -6:].reshape(-1, 3)])
    keyc = np.median(border, 0)
    # Magenta-ness: red and blue both high and close together, green well under them. Only those pixels lose
    # alpha (by how much magenta is in them), so a violet gem, with its blue well above its red, stays solid.
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    lo = np.minimum(r, b)
    mag = lo - g
    km = min(keyc[0], keyc[2]) - keyc[1]
    pinkish = (np.abs(r - b) < 0.25 + 0.25 * (lo - g)) & (g < 0.45 * lo + 0.02)
    alpha = np.clip(1.0 - (mag - 0.08) / max(km - 0.30, 0.05), 0, 1)
    # Only the background and its edges: pink reached from the cell's border, or near-pure key (and a few
    # pixels round it) where it shows through a ring. A violet gem's pinker facets stay solid.
    m = Image.fromarray((pinkish * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))
    h, w = pinkish.shape
    for x, y in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        if m.getpixel((x, y)) == 255: ImageDraw.floodfill(m, (x, y), 128)
    pure = Image.fromarray(((mag > 0.75 * km) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(7))
    bg = (np.asarray(m) == 128) | (np.asarray(pure) > 0)
    alpha = np.where(pinkish & bg, alpha, 1.0)
    # Un-mix the key colour from the soft edge.
    al = np.maximum(alpha, 1e-3)[..., None]
    rgb = np.clip((a - (1 - al) * keyc) / al, 0, 1)
    # Any pink left on the soft edge: pull it to grey (only the edge: a violet gem is meant to be violet).
    spill = np.clip(np.minimum(rgb[..., 0], rgb[..., 2]) - rgb[..., 1], 0, 1) * (alpha < 0.98) * pinkish
    rgb[..., 0] -= spill * 0.8; rgb[..., 2] -= spill * 0.8
    out = np.dstack([np.clip(rgb, 0, 1), alpha])
    im = Image.fromarray((out * 255).astype(np.uint8), "RGBA")
    # Shave the outermost half-pixel of fringe.
    al8 = im.getchannel("A").filter(ImageFilter.MinFilter(3))
    im.putalpha(Image.fromarray(np.minimum(np.asarray(al8), np.asarray(im.getchannel("A")))))
    return im


def cut(name):
    n, size, pieces = SHEETS[name]
    sheet = Image.open(os.path.join(HERE, "src", "sheet_%s.png" % name)).convert("RGB")
    W, H = sheet.size
    for i, (piece, _) in enumerate(pieces):
        if piece is None: continue
        r, c = divmod(i, n)
        # A few pixels in from the cell's edge: some sheets come with faint gutter lines between cells.
        e = max(2, W // 250)
        cell = sheet.crop((int(c * W / n) + e, int(r * H / n) + e, int((c + 1) * W / n) - e, int((r + 1) * H / n) - e))
        im = key_out(cell)
        A = np.asarray(im.getchannel("A"))
        # The piece is the biggest solid thing in the cell; stray specks are dropped.
        ys, xs = np.where(A > 128)
        if len(xs) == 0: print("empty cell", piece); continue
        box = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
        im = im.crop(box)
        side = int(max(im.size) * 1.06) + 2
        sq = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        sq.paste(im, ((side - im.width) // 2, (side - im.height) // 2))
        sq.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, piece + ".png"))
        print("wrote", piece)


# Wide pieces, one under another on a 16:9 sheet: (name, description, width px, 9-patch stretch x, stretch y).
# They become 9-patches in drawable-xhdpi, stretched only along their plain middles.
WIDE = [
    ("ui_ribbon", "a wide crimson red silk ribbon banner, seen straight on, with forked swallowtail ends folded behind it, a thin gold thread edge along its top and bottom, its long middle plain and empty", 420, [(0.22, 0.78)], [(0.30, 0.62)]),
    ("ui_brass_plate", "a wide polished brass nameplate with bevelled edges, slightly rounded corners and a tiny rivet near each end, its face plain and empty", 300, [(0.15, 0.85)], [(0.35, 0.65)]),
    ("ui_ribbon_violet", None, 420, [(0.22, 0.78)], [(0.30, 0.62)]),     # the ribbon turned violet (weekly)
]
WIDE_PROMPT = ("Game UI sprite sheet for a dark fantasy mobile RPG, matching the reference art's materials and lighting. "
               "The whole background is one solid flat pure magenta colour (#FF00FF), no gradient, no shadow. Two pieces, "
               "each centred in its own half of the image, the top half and the bottom half, each about 80 percent of the "
               "image wide, seen straight on, never touching the edges. No text, no letters anywhere. Top: {0}. Bottom: {1}.")
WALL_PROMPT = ("A seamless tileable texture, seen straight on and evenly lit: a wall of dark aged oak timber planks running "
               "horizontally, each plank about one eighth of the image tall, deep brown with visible wood grain, worn edges, "
               "dark shadowed seams between planks, a few small iron nail heads. No objects, no text, fills the whole frame.")


def generate_wide():
    import meshy
    prompt = WIDE_PROMPT.format(WIDE[0][1], WIDE[1][1])
    if not meshy.generate_image(os.path.join(HERE, "src", "sheet_wide.png"), prompt, REFS, "16:9"):
        sys.exit("meshy failed: wide")


def cut_wide():
    sys.path.insert(0, HERE)
    from kit_variants import hue_shift, save9
    sheet = Image.open(os.path.join(HERE, "src", "sheet_wide.png")).convert("RGB")
    W, H = sheet.size
    made = {}
    for i, (name, desc, w, sx, sy) in enumerate(WIDE):
        if desc is None: continue
        im = key_out(sheet.crop((0, int(i * H / 2), W, int((i + 1) * H / 2))))
        A = np.asarray(im.getchannel("A"))
        ys, xs = np.where(A > 128)
        im = im.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
        im = im.resize((w, max(8, round(im.height * w / im.width))), Image.LANCZOS)
        made[name] = im
        save9(im, sx, sy, name)
    # Weekly: the red turned to amethyst, its gold kept.
    r = made["ui_ribbon"]
    a = np.asarray(r).astype(np.float32)
    red = np.clip((a[..., 0] - np.maximum(a[..., 1], a[..., 2]) - 30) / 60, 0, 1)[..., None]
    v = a.copy()
    lum = a[..., :3].max(-1, keepdims=True)
    v[..., :3] = a[..., :3] * (1 - red) + lum * np.array([0.62, 0.40, 1.0]) * red
    save9(Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)), WIDE[2][3], WIDE[2][4], "ui_ribbon_violet")


def make_wall():
    """The Collar Room's timber wall: generated once, then made to tile (each edge blended into the other)."""
    path = os.path.join(HERE, "src", "wall_timber.png")
    if not os.path.exists(path):
        import meshy
        if not meshy.generate_image(path, WALL_PROMPT, (), "1:1"):
            sys.exit("meshy failed: wall")
    im = Image.open(path).convert("RGB").resize((512, 512), Image.LANCZOS)
    a = np.asarray(im).astype(np.float32)
    rolled = np.roll(np.roll(a, 256, 0), 256, 1)
    yy, xx = np.mgrid[0:512, 0:512]
    # Weight toward the original in the middle, the shifted copy at the edges: the seams meet themselves.
    w = np.minimum(np.minimum(xx, 511 - xx), np.minimum(yy, 511 - yy)) / 64.0
    w = np.clip(w, 0, 1)[..., None]
    out = a * w + rolled * (1 - w)
    Image.fromarray(out.astype(np.uint8)).save(os.path.join(OUT, "wall_timber.jpg"), quality=88)
    print("wrote wall_timber.jpg")


def violet(names):
    """The weekly task's amethyst versions of gold pieces (kit_variants.hue_shift: the gold turned, its shading kept)."""
    sys.path.insert(0, HERE)
    from kit_variants import hue_shift
    for n in names:
        hue_shift(Image.open(os.path.join(OUT, n + ".png")).convert("RGBA"), 0.75).save(os.path.join(OUT, n + "_violet.png"))
        print("wrote", n + "_violet")


def tones():
    """The camp talk's interrupt button in its two tones (Mercy blue, Iron red): the gold button with its gold
    turned, so the bevel and engraving stay (a flat colour tint over it flattened the art)."""
    sys.path.insert(0, HERE)
    from kit_variants import load9, save9, hue_shift, lit
    im, sx, sy = load9("ui_button_gold")
    save9(lit(hue_shift(im, 0.585), (110, 180, 255)), sx, sy, "ui_button_mercy")
    save9(lit(hue_shift(im, 0.975), (255, 90, 90)), sx, sy, "ui_button_iron")


if __name__ == "__main__":
    for s in sys.argv[1:] or list(SHEETS) + ["wide", "wall", "tones"]:
        if s == "tones":
            tones(); continue
        if s == "emblems":
            if not os.path.exists(os.path.join(HERE, "src", "sheet_emblems.png")): generate(s)
            cut(s); violet(["ui_medallion", "ui_star"]); continue
        if s == "wide":
            if not os.path.exists(os.path.join(HERE, "src", "sheet_wide.png")): generate_wide()
            cut_wide(); continue
        if s == "wall":
            make_wall(); continue
        if not os.path.exists(os.path.join(HERE, "src", "sheet_%s.png" % s)):
            generate(s)
        cut(s)
