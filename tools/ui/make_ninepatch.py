"""Turns the raw UI kit (gen_ui_kit.py output) into Android drawables:
crops to content, fills see-through interiors with dark steel, scales to an
xhdpi size, and writes 9-patch borders (stretch zones avoid corners and the
centre gems) - plus a pressed variant for buttons.

Usage: python make_ninepatch.py <raw_dir> <res_dir>"""
import os, sys
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

# name: (target height px @xhdpi or None, target width or None,
#        stretch-x segments, stretch-y segments, content pad (l,t,r,b) fractions,
#        fill interior, make pressed variant)
SPECS = {
    "panel_frame":  (None, 640, [(.20, .46), (.54, .80)], [(.22, .78)], (.07, .10, .07, .09), True, False),
    "title_plaque": (120, None, [(.24, .44), (.56, .76)], [(.40, .60)], (.20, .25, .20, .25), False, False),
    "button_gold":  (104, None, [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .22, .12, .22), False, True),
    "button_steel": (104, None, [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .22, .12, .22), False, True),
    "tab":          (84, None,  [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .20, .12, .20), False, True),
    "slot_frame":   (128, None, [(.22, .78)], [(.22, .78)], (.10, .10, .10, .10), True, True),
    "hud_plate":    (150, None, [(.45, .85)], [(.40, .60)], (.33, .18, .06, .18), False, False),
    "minimap_frame": (None, 300, [(.25, .43), (.57, .75)], [(.25, .75)], (.08, .10, .08, .08), False, False),
    "socket_ring":  (128, None, None, None, None, True, True),
    "close_button": (88, None, None, None, None, False, True),
    "action_button": (240, None, None, None, None, False, True),
    "joystick_ring": (300, None, None, None, None, False, False),
}
# Smaller cuts of the same art for tight spots (HUD boxes, tabs, list cells):
# 9-patch corners can't shrink below their pixel size, so a frame cut for a
# full-screen menu would balloon a 90dp minimap box.
ALIASES = {
    "panel_small": ("panel_frame", (None, 260, [(.20, .46), (.54, .80)], [(.22, .78)], (.07, .11, .07, .10), True, False)),
    "tab_small": ("tab", (64, None, [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .16, .12, .16), False, True)),
    "tab_gold": ("button_gold", (64, None, [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .16, .12, .16), False, False)),
    "button_gold_small": ("button_gold", (80, None, [(.14, .44), (.56, .86)], [(.40, .60)], (.12, .18, .12, .18), False, True)),
    "slot_small": ("slot_frame", (88, None, [(.22, .78)], [(.22, .78)], (.10, .10, .10, .10), True, True)),
}
INTERIOR = (16, 18, 24)


def fill_interior(im):
    """Paint the see-through middle (flood-filled from the centre) dark steel,
    with a faint inner vignette so it reads as a recessed panel."""
    a = im.getchannel("A")
    mask = a.point(lambda v: 255 if v < 200 else 0)
    w, h = im.size
    ImageDraw.floodfill(mask, (w // 2, h // 2), 128)
    inner = mask.point(lambda v: 255 if v == 128 else 0).filter(ImageFilter.MaxFilter(5))
    base = Image.new("RGBA", im.size, INTERIOR + (255,))
    glow = Image.new("L", im.size, 0)
    ImageDraw.Draw(glow).ellipse((w * .15, h * .1, w * .85, h * .9), fill=40)
    glow = glow.filter(ImageFilter.GaussianBlur(min(w, h) / 6))
    base = Image.composite(Image.new("RGBA", im.size, (40, 46, 60, 255)), base, glow)
    out = Image.alpha_composite(Image.composite(base, Image.new("RGBA", im.size, (0, 0, 0, 0)), inner), im)
    return out


def ninepatch(im, sx, sy, pad):
    w, h = im.size
    out = Image.new("RGBA", (w + 2, h + 2), (0, 0, 0, 0))
    out.paste(im, (1, 1))
    px = out.load()
    black = (0, 0, 0, 255)
    for a, b in sx:
        for x in range(int(a * w), int(b * w)): px[x + 1, 0] = black
    for a, b in sy:
        for y in range(int(a * h), int(b * h)): px[0, y + 1] = black
    l, t, r, b = pad
    for x in range(int(l * w), int((1 - r) * w)): px[x + 1, h + 1] = black
    for y in range(int(t * h), int((1 - b) * h)): px[w + 1, y + 1] = black
    return out


def pressed(im):
    d = ImageEnhance.Brightness(im).enhance(0.72)
    return ImageEnhance.Contrast(d).enhance(1.08)


def main():
    raw, res = sys.argv[1], sys.argv[2]
    out_dir = os.path.join(res, "drawable-xhdpi"); os.makedirs(out_dir, exist_ok=True)
    jobs = [(n, n, spec) for n, spec in SPECS.items()] + [(n, srcname, spec) for n, (srcname, spec) in ALIASES.items()]
    for name, srcname, (th, tw, sx, sy, pad, fill, press) in jobs:
        src = os.path.join(raw, srcname + ".png")
        if not os.path.exists(src): print("missing", name); continue
        im = Image.open(src).convert("RGBA")
        # Drop near-transparent fringe from background removal, then crop.
        a = im.getchannel("A").point(lambda v: 0 if v < 24 else v); im.putalpha(a)
        im = im.crop(im.getbbox())
        if fill: im = fill_interior(im)
        scale = th / im.height if th else tw / im.width
        im = im.resize((max(1, round(im.width * scale)), max(1, round(im.height * scale))), Image.LANCZOS)
        variants = [("", im)] + ([("_pressed", pressed(im))] if press else [])
        for suffix, v in variants:
            fname = "ui_" + name + suffix
            if sx:
                ninepatch(v, sx, sy, pad).save(os.path.join(out_dir, fname + ".9.png"))
            else:
                v.save(os.path.join(out_dir, fname + ".png"))
            print("wrote", fname, v.size)


if __name__ == "__main__":
    main()
