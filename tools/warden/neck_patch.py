"""Gives a body's bare neck and neckline real skin: every vertex that shows above
the shirt wears a small painted patch of the atlas (shaded under the jaw and at
the collar) instead of throat.py's single texel, which could hold no shading.
The patch's mean luminance is the body's recolour reference, so the engine's skin
colour lands on it exactly (natural skin: the worn head's tone, heads.json "skin").

Usage: python neck_patch.py <body.glb> <regions.png> <out.glb> <shirt.glb> <x,y,w,h free rect> <luma> <head.glb>...
  The rect is in texels of the 2048 base colour, clear of every UV island. Safe to
  rerun: the vertices are picked from cover bits, not from where they map now.
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images

HEAD_BIT, SHIRT_BIT = 6, 7
INSET = 8           # texels between the patch's UVs and the rect's edge (mip margin)
BINS = 12           # front (0) to nape (1)
CHIN = (0.0, 0.0)   # shade at the head's hem: front, nape (the head's own neck, above it, carries the jaw's)
CHIN_FALL = 0.018   # metres
COLLAR = 0.0        # shade where the neck goes into the shirt (more than a little streaks: few triangles carry it)
COLLAR_FALL = 0.012


def load(path):
    g = Glb(path)
    prim = g.json['meshes'][0]['primitives'][0]
    return g, prim, np.array(g.read(prim['attributes']['POSITION']), float), np.array(g.read(prim['indices'])).reshape(-1, 3)


def open_edge_points(P, I):
    """Positions on open edges (welded first: UV seams split vertices)."""
    _, weld = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    weld = weld.ravel()
    first = np.zeros(weld.max() + 1, int)
    first[weld] = np.arange(len(weld))
    edges = {}
    for t in weld[I]:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            k = (min(a, b), max(a, b))
            edges[k] = edges.get(k, 0) + 1
    return P[first[sorted({v for k, n in edges.items() if n == 1 for v in k})]]


def line_by_angle(P, cx, cz):
    """Low height of the points per front-to-nape angle bin (a head's open edges
    include its hair's), gaps filled."""
    a = np.abs(np.arctan2(P[:, 0] - cx, P[:, 2] - cz)) / np.pi
    b = np.minimum((a * BINS).astype(int), BINS - 1)
    out = np.full(BINS, np.nan)
    for k in range(BINS):
        if (b == k).any(): out[k] = np.percentile(P[b == k, 1], 15)
    ok = ~np.isnan(out)
    return np.interp(np.arange(BINS), np.where(ok)[0], out[ok])


def jpeg(a):
    b = io.BytesIO()
    Image.fromarray(a.astype('uint8')).save(b, "JPEG", quality=95)
    return b.getvalue()


def main():
    body, regions, out, shirt = sys.argv[1:5]
    rx, ry, rw, rh = [int(v) for v in sys.argv[5].split(',')]
    luma = float(sys.argv[6])
    g, prim, P, I = load(body)
    at = prim['attributes']
    UV = np.array(g.read(at['TEXCOORD_0']), float)
    bits = np.round(np.array(g.read(at['COLOR_0']), float)[:, 2] * 255).astype(int)
    names = [g.json['nodes'][j].get('name') for j in g.json['skins'][0]['joints']]
    ibm = g.read(g.json['skins'][0]['inverseBindMatrices'])
    head_at = np.linalg.inv(np.array(ibm[names.index('Head')]).reshape(4, 4).T)[:3, 3]
    cx, cz = head_at[0], head_at[2] - 0.05

    # What shows with a head and the shirt on: visible triangles' vertices, then
    # two rings further under the shirt so no triangle spanning the patch and the
    # atlas is ever drawn.
    hide_head = (bits >> HEAD_BIT & 1) > 0
    hide_shirt = (bits >> SHIRT_BIT & 1) > 0
    near = (P[:, 1] > head_at[1] - 0.33) & (np.abs(P[:, 0] - cx) < 0.2)
    shown = ~hide_head[I].all(1) & ~hide_shirt[I].all(1) & near[I].all(1)
    worn = np.zeros(len(P), bool)
    worn[I[shown].ravel()] = True
    live = ~hide_head[I].all(1) & near[I].all(1)
    for _ in range(2):
        worn[I[worn[I].any(1) & live].ravel()] = True

    # The jaw and collar lines the shading follows.
    jaw = []
    for h in sys.argv[7:]:
        _, _, hp, hi = load(h)
        jaw.append(line_by_angle(open_edge_points(hp, hi), cx, cz))
    jaw = np.median(jaw, 0)
    _, _, sp, si = load(shirt)
    edge = open_edge_points(sp, si)
    edge = edge[(edge[:, 1] > head_at[1] - 0.33) & (np.abs(edge[:, 0] - cx) < 0.16)]
    collar = line_by_angle(edge, cx, cz)
    print("neck_patch: jaw %.3f..%.3f, collar %.3f..%.3f" % (jaw.min(), jaw.max(), collar.min(), collar.max()))

    y_top, y_bot = P[worn, 1].max(), P[worn, 1].min()
    # Patch: columns front to nape, rows top to bottom.
    px, py, pw, ph = rx + INSET, ry + INSET, rw - 2 * INSET, rh - 2 * INSET
    u, v = np.linspace(0, 1, pw), np.linspace(0, 1, ph)
    ys = y_top + (y_bot - y_top) * v[:, None]
    centres = (np.arange(BINS) + 0.5) / BINS
    jaw_y = np.interp(u, centres, jaw)[None, :]
    col_y = np.interp(u, centres, collar)[None, :]
    chin = CHIN[0] + (CHIN[1] - CHIN[0]) * u[None, :]
    shade = 1.0 - chin * np.exp(-np.maximum(jaw_y - ys, 0.0) / CHIN_FALL)
    shade *= 1.0 - COLLAR * np.exp(-np.maximum(ys - col_y, 0.0) / COLLAR_FALL)

    mat = g.json['materials'][prim['material']]
    colour_i = g.json['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']
    normal_i = g.json['textures'][mat['normalTexture']['index']]['source']
    tex = np.array(Image.open(io.BytesIO(image_bytes(g, colour_i))).convert("RGB"), float)
    h, w = tex.shape[:2]
    # A warm neutral: the engine's repaint keeps only its luminance.
    base = np.array([0.80, 0.66, 0.58])
    base *= luma / (base @ [0.299, 0.587, 0.114]) * 255
    rng = np.random.default_rng(7)
    grain = Image.fromarray((rng.random((ph // 4 + 1, pw // 4 + 1)) * 255).astype('uint8')).resize((pw, ph), Image.BICUBIC)
    patch = base[None, None, :] * (shade * (0.985 + 0.03 * np.asarray(grain, float) / 255))[:, :, None]
    rows, cols = np.clip(np.arange(rh) - INSET, 0, ph - 1), np.clip(np.arange(rw) - INSET, 0, pw - 1)
    tex[ry:ry + rh, rx:rx + rw] = patch[rows][:, cols]

    nt = np.array(Image.open(io.BytesIO(image_bytes(g, normal_i))).convert("RGB"))
    k = nt.shape[0] / h
    nt[int(ry * k):int((ry + rh) * k), int(rx * k):int((rx + rw) * k)] = (128, 128, 255)
    set_images(g, {colour_i: jpeg(tex), normal_i: jpeg(nt)})

    a = np.abs(np.arctan2(P[worn, 0] - cx, P[worn, 2] - cz)) / np.pi
    t = (y_top - P[worn, 1]) / (y_top - y_bot)
    UV[worn, 0] = (px + 0.5 + a * (pw - 1)) / w
    UV[worn, 1] = (py + 0.5 + t * (ph - 1)) / h
    g.write(at['TEXCOORD_0'], [tuple(r) for r in UV.tolist()])
    g.save(out)

    m = np.array(Image.open(regions).convert("RGB"))
    k = m.shape[0] / h
    m[int(ry * k):int((ry + rh) * k), int(rx * k):int((rx + rw) * k)] = (255, 0, 0)
    Image.fromarray(m).save(regions)
    print("neck_patch: %d vertices worn, y %.3f..%.3f -> %s" % (worn.sum(), y_bot, y_top, out))


if __name__ == "__main__":
    main()
