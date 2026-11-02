"""Repairs a hero head's colour texture, working from the mesh rather than the atlas.

specks: Meshy's bake leaves small dark triangles scattered over a face (a tiny UV
island that took its neighbour's colour). A triangle far off the colour of what's
round it in 3D, in a small clump of such triangles, is repainted with that colour.
Brows, lashes and beards are big clumps and stay; so do nostrils (facing down).

hem: fades the skin into <r,g,b> (heads.json "skin") towards the bottom edge, so the
head runs into the body's neck with no line.

Usage: python head_clean.py specks <model.glb> [outside x] [clump m^2] [regions.png: keeps the eyes]
         outside: only clumps at least this far off the centre line (a shirt's
         shoulders, not its laces)
       python head_clean.py hem <hem y> <r,g,b> <head.glb>
       python head_clean.py mask <head.glb> <regions.png>
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw
from glbio import Glb
from pad_textures import image_bytes, set_images

LUMA = np.array([0.299, 0.587, 0.114])
RINGS = 4           # triangles round each one, through shared corners
OFF = 0.09          # luminance away from the neighbourhood's median
CLUMP = 0.9e-4      # m^2: bigger clumps are real features
FADE = 0.03         # metres above the hem
EYE_GUARD = 0.032   # metres round an iris left alone


def load(path):
    g = Glb(path)
    prim = g.json['meshes'][0]['primitives'][0]
    at = prim['attributes']
    mat = g.json['materials'][prim['material']]
    src = g.json['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']
    tex = np.array(Image.open(io.BytesIO(image_bytes(g, src))).convert("RGB"), float) / 255
    P = np.array(g.read(at['POSITION']), float)
    N = np.array(g.read(at['NORMAL']), float)
    UV = np.array(g.read(at['TEXCOORD_0']), float)
    I = np.array(g.read(prim['indices']), dtype=np.int64).reshape(-1, 3)
    I = I[(I[:, 0] != I[:, 1]) & (I[:, 1] != I[:, 2]) & (I[:, 0] != I[:, 2])]
    return g, src, tex, P, N, UV, I


def save(g, src, tex, path):
    b = io.BytesIO()
    Image.fromarray((np.clip(tex, 0, 1) * 255).round().astype('uint8')).save(b, "JPEG", quality=95)
    set_images(g, {src: b.getvalue()})
    g.save(path)


def adjacency(P, I):
    """Triangles sharing a corner in 3D (UV seams split vertices)."""
    _, weld = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    weld = weld.ravel()
    at = [[] for _ in range(weld.max() + 1)]
    for t, tri in enumerate(weld[I]):
        for v in tri: at[v].append(t)
    return [sorted({n for v in tri for n in at[v]} - {t}) for t, tri in enumerate(weld[I])]


def specks(path, outside=0.0, clump_area=CLUMP, regions=None):
    g, src, tex, P, N, UV, I = load(path)
    h, w = tex.shape[:2]
    tc = UV[I].mean(1)
    colour = tex[(tc[:, 1] * (h - 1)).astype(int) % h, (tc[:, 0] * (w - 1)).astype(int) % w]
    # Sample a tiny triangle's centre and corners: its one texel may be a fluke.
    for k in range(3):
        c = UV[I[:, k]] * 0.7 + tc * 0.3
        colour = colour + tex[(c[:, 1] * (h - 1)).astype(int) % h, (c[:, 0] * (w - 1)).astype(int) % w]
    colour /= 4
    luma = colour @ LUMA
    near = adjacency(P, I)
    area = 0.5 * np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1)
    nrm = N[I].mean(1)
    # The neighbourhood's colour.
    med = np.zeros_like(colour)
    for t in range(len(I)):
        seen, front = {t}, [t]
        for _ in range(RINGS):
            front = [n for f in front for n in near[f] if n not in seen]
            seen.update(front)
        ids = list(seen)
        order = np.argsort(luma[ids])
        cum = np.cumsum(area[ids][order])
        med[t] = colour[ids][order[np.searchsorted(cum, cum[-1] * 0.5)]]
    odd = np.abs(luma - med @ LUMA) > OFF
    # A bigger clump allowance would take an eye's lashes and iris with it.
    keep = np.zeros(len(I), bool)
    if regions:
        mask = np.asarray(Image.open(regions).convert("RGB"), float) / 255
        mh, mw = mask.shape[:2]
        iris = P[mask[(UV[:, 1] * (mh - 1)).astype(int) % mh, (UV[:, 0] * (mw - 1)).astype(int) % mw, 2] > 0.5]
        centres = P[I].mean(1)
        for e in iris[:: max(1, len(iris) // 200)]:
            keep |= np.linalg.norm(centres - e, axis=1) < EYE_GUARD
    # Clumps of odd triangles.
    done = np.zeros(len(I), bool)
    paint = np.zeros(len(I), bool)
    for t in np.where(odd)[0]:
        if done[t]: continue
        clump, stack = [t], [t]
        done[t] = True
        while stack:
            for n in near[stack.pop()]:
                if odd[n] and not done[n]:
                    done[n] = True; clump.append(n); stack.append(n)
        c = np.array(clump)
        if area[c].sum() < clump_area and nrm[c, 1].mean() > -0.5 and np.abs(P[I[c], 0]).mean() >= outside and not keep[c].any(): paint[c] = True
    # Repaint: each triangle's texels, a texel over its edge.
    img = Image.fromarray((tex * 255).round().astype('uint8'))
    d = ImageDraw.Draw(img)
    for t in np.where(paint)[0]:
        fill = tuple(int(v * 255 + 0.5) for v in med[t])
        pts = [(UV[k, 0] * w, UV[k, 1] * h) for k in I[t]]
        d.polygon(pts, fill=fill)
        d.line(pts + pts[:1], fill=fill, width=2)
    save(g, src, np.asarray(img, float) / 255, path)
    print("head_clean: %s %d of %d triangles repainted (%d odd)" % (path, paint.sum(), len(I), odd.sum()))


def hem(path, y0, skin):
    g, src, tex, P, N, UV, I = load(path)
    h, w = tex.shape[:2]
    near = I[(P[I, 1].min(1) < y0 + FADE)]
    for tri in near:
        uv = UV[tri] * [w, h]
        x0, y_0 = np.floor(uv.min(0)).astype(int)
        x1, y_1 = np.ceil(uv.max(0)).astype(int) + 1
        xs, ys = np.meshgrid(np.arange(max(x0, 0), min(x1, w)), np.arange(max(y_0, 0), min(y_1, h)))
        if xs.size == 0: continue
        px = xs + 0.5
        py = ys + 0.5
        (ax, ay), (bx, by), (cx, cy) = uv
        d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-9: continue
        a = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / d
        b = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / d
        c = 1 - a - b
        inside = (a > -0.05) & (b > -0.05) & (c > -0.05)
        if not inside.any(): continue
        y = a * P[tri[0], 1] + b * P[tri[1], 1] + c * P[tri[2], 1]
        t = np.clip((y - y0) / FADE, 0, 1)
        # All of it, whatever the mask says: every beard ends above FADE, and
        # stubble marked hair would stay dark in flecks.
        k = ((1 - t * t * (3 - 2 * t)) * inside)[:, :, None]
        tex[ys, xs] = tex[ys, xs] * (1 - k) + np.array(skin) * k
    save(g, src, tex, path)
    print("head_clean: %s hem faded over %d triangles" % (path, len(near)))


def mask_fill(path, regions):
    """The recolour mask: a triangle with skin all round it in 3D is skin, whatever
    the atlas says (a swatch would otherwise leave seam bands in the texture's colour)."""
    g, src, tex, P, N, UV, I = load(path)
    img = Image.open(regions).convert("RGB")
    m = np.asarray(img, float) / 255
    h, w = m.shape[:2]
    tc = UV[I].mean(1)
    samples = [tc] + [UV[I[:, k]] * 0.7 + tc * 0.3 for k in range(3)]
    at = lambda c: m[(c[:, 1] * (h - 1)).astype(int) % h, (c[:, 0] * (w - 1)).astype(int) % w]
    tri = sum(at(c) for c in samples) / len(samples)
    near = adjacency(P, I)
    fill = np.zeros(len(I), bool)
    for t in range(len(I)):
        seen, front = {t}, [t]
        for _ in range(2):
            front = [n for f in front for n in near[f] if n not in seen]
            seen.update(front)
        ids = list(seen)
        fill[t] = tri[t, 0] < 0.9 and tri[t, 2] < 0.3 and np.median(tri[ids, 0]) > 0.7
    d = ImageDraw.Draw(img)
    for t in np.where(fill)[0]:
        pts = [(UV[k, 0] * w, UV[k, 1] * h) for k in I[t]]
        d.polygon(pts, fill=(255, 0, 0))
        d.line(pts + pts[:1], fill=(255, 0, 0), width=3)
    img.save(regions)
    print("head_clean: %s %d triangles marked skin" % (regions, fill.sum()))


if sys.argv[1] == "mask":
    mask_fill(sys.argv[2], sys.argv[3])
elif sys.argv[1] == "specks":
    specks(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 0.0, float(sys.argv[4]) if len(sys.argv) > 4 else CLUMP, sys.argv[5] if len(sys.argv) > 5 else None)
else:
    hem(sys.argv[4], float(sys.argv[2]), [float(v) for v in sys.argv[3].split(',')])
