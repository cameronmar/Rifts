"""Draws a story zone's settlements from above, from layout_dump's output:
each piece's real footprint (its model's bounds at its height), the fires,
lanes, the hub/start/dungeon/raid spots. Pieces that go after a quest are
drawn dashed.

Usage: python plan.py <dump.txt> <out.png> [place-name or "x,z,half" to zoom on]
"""
import math, os, struct, json, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "..", "..", "app", "src", "main", "assets", "models", "game", "settlements")
HEIGHTS = {"heart_wagon": 12, "yurt": 4, "hide_tent": 3, "war_tent": 6, "cage_wagon": 3, "supply_cart": 2.2,
           "palisade": 3.5, "palisade_gate": 6.5, "pen_fence": 1.8, "firepit": 1.6, "hide_rack": 2.4,
           "war_totem": 5.5, "crates": 1.6, "watchtower": 8, "tally_table": 1.4, "sacks": 1.0}
COLOURS = {"heart_wagon": (120, 190, 235), "yurt": (150, 120, 90), "hide_tent": (170, 140, 100), "war_tent": (140, 60, 50),
           "cage_wagon": (60, 60, 60), "palisade": (100, 70, 40), "palisade_gate": (80, 50, 30), "pen_fence": (120, 90, 50),
           "watchtower": (90, 60, 35)}


def spec_heights():
    """Each piece's height from Settlement.h's spec table (the town's are set by town_heights.py)."""
    import re
    src = open(os.path.join(HERE, "..", "..", "app", "src", "main", "cpp", "Settlement.h"), encoding="utf-8").read()
    return {k: float(v) for k, v in re.findall(r'\{"(@?\w+)", ([\d.]+)f\}', src)}


HEIGHTS.update(spec_heights())


def footprint(name):
    """Half extents (x, z) in metres at the piece's height (as Props normalises)."""
    # '@': a model of its own in models/game/ (the Regal Beasts)
    path = os.path.join(MODELS, "..", name[1:] + ".glb") if name.startswith("@") else os.path.join(MODELS, name + ".glb")
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    a = j["accessors"][j["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
    h = a["max"][1] - a["min"][1]
    k = HEIGHTS[name] / h
    return (a["max"][0] - a["min"][0]) / 2 * k, (a["max"][2] - a["min"][2]) / 2 * k


def main():
    lines = [l.split() for l in open(sys.argv[1]) if l.strip()]
    zoom = sys.argv[3] if len(sys.argv) > 3 else None
    places = [(float(l[1]), float(l[2]), float(l[3]), " ".join(l[4:])) for l in lines if l[0] == "place"]
    ext = float(next(l[1] for l in lines if l[0] == "extent"))
    cx, cz, half = 0.0, 0.0, ext
    for x, z, r, name in places:
        if zoom and name == zoom: cx, cz, half = x, z, (r + 6 if r > 0 else 50)
    if zoom and zoom.count(",") == 2:   # "x,z,half": a square of its own
        cx, cz, half = map(float, zoom.split(","))
    S = 1400
    px = lambda x: (x - cx + half) / (2 * half) * S
    pz = lambda z: (z - cz + half) / (2 * half) * S
    im = Image.new("RGB", (S, S), (196, 186, 130))
    d = ImageDraw.Draw(im)
    for x, z, r, name in places:
        d.ellipse([px(x - r), pz(z - r), px(x + r), pz(z + r)], fill=(160, 140, 100))
        d.text((px(x - r) + 4, pz(z - r) - 14), name, fill=(40, 30, 20))
    # Ravines: the walls' outer edge, the floor, the stream.
    for l in lines:
        if l[0] != "ravine": continue
        fh, wt = float(l[1]), float(l[2])
        pts = [(float(l[i]), float(l[i + 1])) for i in range(4, len(l) - 1, 2)]
        for w, col in ((wt, (120, 110, 100)), (fh, (150, 160, 95))):
            for (ax, az), (bx, bz) in zip(pts, pts[1:]):
                d.line([px(ax), pz(az), px(bx), pz(bz)], fill=col, width=max(1, int(2 * w / (2 * half) * S)))
            for (qx, qz) in pts:
                r = w / (2 * half) * S
                d.ellipse([px(qx) - r, pz(qz) - r, px(qx) + r, pz(qz) + r], fill=col)
    for l in lines:
        if l[0] == "stream":
            x, z, h = float(l[1]), float(l[2]), float(l[3]); r = h / (2 * half) * S
            d.ellipse([px(x) - r, pz(z) - r, px(x) + r, pz(z) + r], fill=(60, 110, 140))
    for l in lines:
        if l[0] == "lane":
            d.line([px(float(l[1])), pz(float(l[2])), px(float(l[3])), pz(float(l[4]))], fill=(130, 105, 70), width=max(1, int(4 / (2 * half) * S)))
    feet = {}
    for l in lines:
        if l[0] != "piece": continue
        name, x, z, yaw, s, gone = l[1], float(l[2]), float(l[3]), float(l[4]), float(l[5]), l[6]
        if name not in feet: feet[name] = footprint(name)
        hx, hz = feet[name][0] * s, feet[name][1] * s
        c, n = math.cos(yaw), math.sin(yaw)
        # Model +x -> (c, -n), +z -> (n, c), as Props::draw.
        pts = [(x + ax * hx * c + az * hz * n, z - ax * hx * n + az * hz * c) for ax, az in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        poly = [(px(a), pz(b)) for a, b in pts]
        col = COLOURS.get(name, (110, 100, 80))
        if gone == "-":
            d.polygon(poly, fill=col, outline=(20, 20, 20))
        else:
            d.polygon(poly, outline=(200, 30, 30))
        # Front marker: a tick on the +z side.
        fx, fz = x + hz * n, z + hz * c
        d.line([px(x), pz(z), px(fx), pz(fz)], fill=(250, 250, 250), width=1)
    for l in lines:
        if l[0] == "fire":
            x, z = float(l[1]), float(l[2]); r = 4
            d.ellipse([px(x) - r, pz(z) - r, px(x) + r, pz(z) + r], fill=(255, 120, 20))
        if l[0] == "person":
            x, z, yaw = float(l[1]), float(l[2]), float(l[3]); r = 3
            d.ellipse([px(x) - r, pz(z) - r, px(x) + r, pz(z) + r], fill=(240, 230, 210), outline=(0, 0, 0))
            d.line([px(x), pz(z), px(x + 0.8 * math.sin(yaw)), pz(z + 0.8 * math.cos(yaw))], fill=(0, 0, 0))
        if l[0] == "stand":
            x, z, fx, fz = map(float, l[1:5]); r = 4
            d.ellipse([px(x) - r, pz(z) - r, px(x) + r, pz(z) + r], fill=(200, 40, 160))
            d.line([px(x), pz(z), px(fx), pz(fz)], fill=(200, 40, 160))
            d.text((px(x) + 6, pz(z) + 2), " ".join(l[5:]), fill=(120, 0, 90))
        if l[0] == "spot":
            x, z = float(l[2]), float(l[3]); r = 7
            d.ellipse([px(x) - r, pz(z) - r, px(x) + r, pz(z) + r], outline=(20, 20, 200), width=3)
            d.text((px(x) + 9, pz(z) - 6), l[1], fill=(20, 20, 200))
    d.text((8, 8), "north is up (-z); %.0f m across" % (2 * half), fill=(0, 0, 0))
    im.save(sys.argv[2])


if __name__ == "__main__":
    main()
