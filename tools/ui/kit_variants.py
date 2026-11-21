"""Derives the small UI kit pieces from the generated steel-and-gold kit (make_ninepatch.py output), so every
box, card, bar and badge on the menus is textured art, not a flat outline (Cameron, 21 Nov: no plain 2D borders).

  ui_box          the panel frame cut small, for boxes, list cards and small buttons
  ui_box_lit      the same, its gold polished and glowing: picked / done / selected
  ui_box_violet   weekly work: the gems and gold turned to amethyst
  ui_box_holo     the HQ holo table's plates: a projected cyan pane with a bright bevelled edge
  ui_box_holo_lit the same, brighter (the chosen one)
  ui_bar_trough   a HUD bar's recessed steel track with a gold lip
  ui_badge_lit    the socket ring with a warm glow (a mastered skill)

All are 9-patches whose padding lines span the whole image (no padding), so they drop in where a flat shape
drawable was without moving anything. Run from the repo root: python tools/ui/kit_variants.py
"""
import colorsys
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RES = os.path.join(ROOT, "app", "src", "main", "res", "drawable-xhdpi")


def load9(name):
    """The art without its 9-patch border, and the stretch spans (fractions) from the top and left marks."""
    im = Image.open(os.path.join(RES, name + ".9.png")).convert("RGBA")
    w, h = im.size
    a = np.array(im)
    top = a[0, 1:w - 1, 3] > 0
    left = a[1:h - 1, 0, 3] > 0
    return im.crop((1, 1, w - 1, h - 1)), spans(top), spans(left)


def spans(mask):
    out, start = [], None
    n = len(mask)
    for i, on in enumerate(list(mask) + [False]):
        if on and start is None: start = i
        if not on and start is not None: out.append((start / n, i / n)); start = None
    return out


def save9(im, sx, sy, name):
    """Writes a 9-patch: stretch marks at sx/sy (fractions), padding lines over the whole edge (no padding)."""
    w, h = im.size
    out = Image.new("RGBA", (w + 2, h + 2), (0, 0, 0, 0))
    out.paste(im, (1, 1))
    d = ImageDraw.Draw(out)
    black = (0, 0, 0, 255)
    for a, b in sx: d.line([(1 + int(a * w), 0), (int(b * w), 0)], fill=black)
    for a, b in sy: d.line([(0, 1 + int(a * h)), (0, int(b * h))], fill=black)
    d.line([(1, h + 1), (w, h + 1)], fill=black)       # content: the whole width
    d.line([(w + 1, 1), (w + 1, h)], fill=black)       # and height
    out.save(os.path.join(RES, name + ".9.png"))
    print("wrote", name, out.size)


def scaled(im, k):
    return im.resize((max(8, round(im.width * k)), max(8, round(im.height * k))), Image.LANCZOS)


def gold_mask(im):
    """Where the gold trim and blue gems are (saturated, bright), 0..1."""
    a = np.asarray(im).astype(np.float32) / 255.0
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    mx, mn = a[..., :3].max(-1), a[..., :3].min(-1)
    sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-4), 0)
    return np.clip((sat - 0.25) * 2.5, 0, 1) * np.clip((mx - 0.25) * 2.5, 0, 1) * al, a


def lit(im, colour=(240, 190, 90)):
    """Polish the gold and add a warm inner glow along the frame."""
    m, a = gold_mask(im)
    a[..., :3] = a[..., :3] * (1 + 0.9 * m[..., None])
    a[..., 0] += 0.15 * m; a[..., 1] += 0.09 * m
    out = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))
    w, h = out.size
    glow = Image.new("L", out.size, 0)
    ImageDraw.Draw(glow).rectangle((w * 0.06, h * 0.08, w * 0.94, h * 0.92), outline=255, width=max(2, w // 34))
    glow = glow.filter(ImageFilter.GaussianBlur(max(2, w // 50)))
    warm = Image.new("RGBA", out.size, colour + (0,))
    warm.putalpha(glow.point(lambda v: int(v * 0.8)))
    inside = Image.composite(warm, Image.new("RGBA", out.size, (0, 0, 0, 0)), out.getchannel("A"))
    return Image.alpha_composite(out, inside)


def hue_shift(im, to_hue, amount=1.0):
    """Turns the saturated parts (gold, gems) toward a hue, keeping their shading."""
    m, a = gold_mask(im)
    flat = a[..., :3].reshape(-1, 3)
    out = flat.copy()
    for i in np.nonzero(m.reshape(-1) > 0.02)[0]:
        h, l, s = colorsys.rgb_to_hls(*flat[i])
        out[i] = colorsys.hls_to_rgb(to_hue, l, s)
    mm = (m.reshape(-1, 1) * amount)
    a[..., :3] = (flat * (1 - mm) + out * mm).reshape(a[..., :3].shape)
    return Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))


def holo(w, h, bright):
    """A projected pane: translucent cyan, scan lines, a lit bevelled edge and corner brackets."""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    a = np.zeros((h, w, 4), np.float32)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    edge = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    base = 0.62 if bright else 0.5
    a[..., 0], a[..., 1], a[..., 2] = 0.03, 0.12, 0.17
    a[..., 3] = base + 0.08 * (1 - yy / h)                              # deeper toward the bottom
    a[..., 3] *= 1 - 0.18 * ((yy.astype(int) // 2) % 2)               # scan lines
    rim = np.exp(-edge / 1.6)                                            # the lit edge
    inner = np.exp(-np.abs(edge - 4) / 1.2) * 0.45                       # a second, inner line: the bevel
    glow = np.clip(rim + inner, 0, 1) * (1.0 if bright else 0.75)
    a[..., 0] += glow * 0.45; a[..., 1] += glow * 0.85; a[..., 2] += glow * 1.0
    a[..., 3] = np.clip(a[..., 3] + glow * 0.6, 0, 1)
    im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    c = (190, 245, 255, 255) if bright else (120, 215, 245, 235)
    L = min(w, h) // 4
    for x0, y0, sx, sy in ((2, 2, 1, 1), (w - 3, 2, -1, 1), (2, h - 3, 1, -1), (w - 3, h - 3, -1, -1)):
        d.line([(x0, y0), (x0 + sx * L, y0)], fill=c, width=2)
        d.line([(x0, y0), (x0, y0 + sy * L)], fill=c, width=2)
    return im


def trough(w, h):
    """A recessed steel bar track: dark, shadowed at the top, a gold lip and a highlight under it."""
    a = np.zeros((h, w, 4), np.float32)
    yy = np.mgrid[0:h, 0:w][0].astype(np.float32) / (h - 1)
    a[..., 0] = 0.05 + 0.05 * yy; a[..., 1] = 0.05 + 0.05 * yy; a[..., 2] = 0.07 + 0.06 * yy
    a[..., 3] = 0.85
    im = Image.fromarray((a * 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w - 1, h - 1), radius=4, outline=(140, 104, 44, 255), width=2)     # gold lip
    d.line([(4, 1), (w - 5, 1)], fill=(232, 196, 120, 200))                                       # its highlight
    d.line([(4, h - 2), (w - 5, h - 2)], fill=(70, 50, 20, 255))                                  # its shadow
    d.line([(3, 3), (w - 4, 3)], fill=(0, 0, 0, 200))                                             # the inner shadow
    return im


def round_lit(name, out):
    im = Image.open(os.path.join(RES, name + ".png")).convert("RGBA")
    lit(im).save(os.path.join(RES, out + ".png"))
    print("wrote", out)


if __name__ == "__main__":
    panel, sx, sy = load9("ui_panel_small")
    small = scaled(panel, 0.42)
    save9(small, sx, sy, "ui_box")
    save9(lit(small), sx, sy, "ui_box_lit")
    save9(lit(hue_shift(small, 0.77), (180, 120, 255)), sx, sy, "ui_box_violet")
    save9(holo(96, 64, False), [(0.3, 0.7)], [(0.3, 0.7)], "ui_box_holo")
    save9(holo(96, 64, True), [(0.3, 0.7)], [(0.3, 0.7)], "ui_box_holo_lit")
    save9(trough(48, 16), [(0.2, 0.8)], [(0.35, 0.65)], "ui_bar_trough")
    round_lit("ui_socket_ring", "ui_badge_lit")
