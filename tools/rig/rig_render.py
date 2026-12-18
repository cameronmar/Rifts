"""Draws a rigged model in one frame of one clip, front and side, crushed triangles red, stretched blue
(the rig audit's limits). Usage: python tools/rig/rig_render.py MODEL CLIP TIME OUT.png [--zoom JOINT]"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from rig_audit import Glb, Skeleton, surface, arr, skin, area, ASSETS


def frame(path, clip, t):
    g = Glb(path)
    P, T, J, W = surface(g)[:4]
    sk = Skeleton(g)
    s0 = g.json['skins'][0]
    joints = s0['joints']
    ibm = arr(g, s0['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    J = np.clip(J, 0, len(joints) - 1)
    rest = skin(P, J, W, joints, ibm, sk.world())
    V = skin(P, J, W, joints, ibm, sk.world(clip, t))
    a0 = area(rest, T)
    r = area(V, T) / np.maximum(a0, 1e-12)
    ok = a0 > np.percentile(a0, 20)
    return V, T, r, ok


def draw(V, T, r, ok, yaw, size=420):
    c, s = np.cos(yaw), np.sin(yaw)
    X = V[:, 0] * c + V[:, 2] * s
    Z = -V[:, 0] * s + V[:, 2] * c
    Y = V[:, 1]
    lo, hi = np.array([X.min(), Y.min()]), np.array([X.max(), Y.max()])
    k = (size - 20) / max(hi - lo)
    px = (X - (lo[0] + hi[0]) / 2) * k + size / 2
    py = size - 10 - (Y - lo[1]) * k
    n = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    view = np.array([s, 0, c])
    shade = np.abs(n @ view) * 0.75 + 0.25
    depth = Z[T].mean(1)
    img = Image.new('RGB', (size, size), (24, 24, 30))
    d = ImageDraw.Draw(img)
    for i in np.argsort(depth):
        v = int(200 * shade[i])
        col = (v, v, v)
        if ok[i] and r[i] < 0.25: col = (230, 40, 30)
        elif ok[i] and r[i] > 3.0: col = (40, 110, 240)
        tri = T[i]
        d.polygon([(px[tri[0]], py[tri[0]]), (px[tri[1]], py[tri[1]]), (px[tri[2]], py[tri[2]])], fill=col)
    return img


if __name__ == '__main__':
    path, clip, t, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
    if not os.path.isabs(path): path = os.path.join(ASSETS, path)
    V, T, r, ok = frame(path, clip, t)
    a, b = draw(V, T, r, ok, 0.0), draw(V, T, r, ok, np.pi / 2)
    im = Image.new('RGB', (a.width * 2, a.height)); im.paste(a, (0, 0)); im.paste(b, (a.width, 0))
    ImageDraw.Draw(im).text((6, 4), f"{os.path.basename(path)} {clip} {t:.2f}s", fill=(255, 220, 120))
    im.save(out)
