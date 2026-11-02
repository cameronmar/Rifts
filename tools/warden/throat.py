"""Folds the male body's old under-chin into a throat. The busts have no throat
(they stop under the jaw) and the body's own neck flares forward into the base
head's bearded chin there, so a preset showed that chin as a jagged brown bowl
with daylight between it and the bust. One surface, nothing added: the kept
vertices above the throat line are pulled back onto a neck ellipse and lifted
inside the bust's jaw, wearing one clean skin texel instead of the beard.

Usage: python throat.py <body.glb> <out.glb> [--skin-only]
  --skin-only: just the clean skin (the female bodies: no chin to fold, but the
               old head's paint blotches the neck). Run once, from an unfolded body.
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes

HEAD_BIT = 6
# Metres from the Head joint.
START = -0.042      # where the fold starts to take effect
FULL = -0.022       # fully on the neck from here up
OLD_TOP = 0.012     # the highest kept vertex...
NEW_TOP = 0.033     # ...lands here, inside every preset's jaw
# The neck ellipse (the throat's z at the fold, half-width), z from the Head joint.
THROAT_Z = 0.013    # at FULL
TOP_Z = 0.031       # at NEW_TOP: the throat leans forward into the chin
CENTRE_Z = -0.050
HALF_X = 0.051
NECK_FROM = -0.075  # the neck wears clean skin from here up
CHEST = (-0.125, -0.095)   # where to find it
CHEST_F = (-0.065, -0.025) # (a woman's texture is a black top under the shirt lower down)


def main():
    g = Glb(sys.argv[1])
    prim = g.json['meshes'][0]['primitives'][0]
    at = prim['attributes']
    P = np.array(g.read(at['POSITION']), float)
    N = np.array(g.read(at['NORMAL']), float)
    UV = np.array(g.read(at['TEXCOORD_0']), float)
    C = np.array(g.read(at['COLOR_0']), float)
    I = np.array(g.read(prim['indices'])).reshape(-1, 3)
    names = [g.json['nodes'][j].get('name') for j in g.json['skins'][0]['joints']]
    ibm = g.read(g.json['skins'][0]['inverseBindMatrices'])
    head = np.linalg.inv(np.array(ibm[names.index('Head')]).reshape(4, 4).T)[:3, 3]
    head_y, head_z = head[1], head[2]

    covered = (np.round(C[:, 2] * 255).astype(int) >> HEAD_BIT & 1) > 0
    kept = np.zeros(len(P), bool)
    kept[I[~covered[I].all(1)].ravel()] = True

    cz = head_z + CENTRE_Z
    y = P[:, 1] - head_y
    # The front half of the neck only; the nape meets the bust's hair behind.
    sel = np.where(kept & (y > START) & (P[:, 2] > cz) & (np.abs(P[:, 0]) < 0.13))[0]
    if "--skin-only" in sys.argv: sel = sel[:0]
    t = np.clip((y[sel] - START) / (FULL - START), 0, 1)
    t = t * t * (3 - 2 * t)
    q = P[sel].copy()
    lift = np.clip((q[:, 1] - head_y - FULL) / (OLD_TOP - FULL), 0, 1)
    ny = head_y + FULL + lift * (NEW_TOP - FULL)
    front = cz + (head_z + THROAT_Z - cz) + lift * (TOP_Z - THROAT_Z)
    rz = front - cz
    # Radially onto the ellipse when outside it; what's already inside stays.
    ex, ez = q[:, 0] / HALF_X, (q[:, 2] - cz) / rz
    r = np.maximum(np.hypot(ex, ez), 1e-6)
    s = np.minimum(1.0, 1.0 / r)
    tx, tz = q[:, 0] * s, cz + (q[:, 2] - cz) * s
    moved = np.stack([q[:, 0] + (tx - q[:, 0]) * t,
                      np.where(y[sel] > FULL, ny, q[:, 1]),
                      q[:, 2] + (tz - q[:, 2]) * t], 1)
    P[sel] = moved

    nrm = np.stack([ex * s / HALF_X, np.zeros(len(sel)), ez * s / rz], 1)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-6)
    blended = N[sel] + (nrm - N[sel]) * t[:, None]
    N[sel] = blended / np.maximum(np.linalg.norm(blended, axis=1, keepdims=True), 1e-6)

    # The whole front of the neck wears one clean skin texel: the texture
    # there is the beard's edge, and stretching any of it reads as streaks.
    # The texel is the chest's, in the shirt's neckline, so the two meet.
    band = CHEST_F if "--skin-only" in sys.argv else CHEST
    chest = np.where(kept & (y > band[0]) & (y < band[1]) & (np.abs(P[:, 0]) < 0.03) & (P[:, 2] > cz))[0]
    if len(chest) == 0: raise SystemExit("throat: no chest skin to borrow")
    img = Image.open(io.BytesIO(image_bytes(g, 0))).convert("RGB")
    tex = np.asarray(img, float)
    at_uv = lambda uv: tex[(uv[:, 1] % 1 * (tex.shape[0] - 1)).astype(int), (uv[:, 0] % 1 * (tex.shape[1] - 1)).astype(int)]
    colours = at_uv(UV[chest])
    pick = chest[np.linalg.norm(colours - np.median(colours, 0), axis=1).argmin()]
    worn = np.where(kept & (y > NECK_FROM) & (P[:, 2] > cz) & (np.abs(P[:, 0]) < 0.08))[0]
    UV[worn] = UV[pick]
    print("throat: skin texel", at_uv(UV[pick:pick + 1])[0].round())

    g.write(at['POSITION'], [tuple(r) for r in P.tolist()])
    g.write(at['NORMAL'], [tuple(r) for r in N.tolist()])
    g.write(at['TEXCOORD_0'], [tuple(r) for r in UV.tolist()])
    g.save(sys.argv[2])
    print("throat: %d vertices folded, %d re-skinned -> %s" % (len(sel), len(worn), sys.argv[2]))


main()
