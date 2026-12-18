"""Tattoo layer for a player body type (Cameron, 18 Dec 2026: body types recoloured for skin and hair, "or
tattoos"; claude/body-types.md). Writes <out.png> in the body's UV space, one design per channel:
    R  1 "Banded arms"    three bands round both upper arms
    G  2 "Rune sleeve"    a lattice sleeve on the right forearm between two border lines
    B  3 "Shoulder mark"  a sun mark on the left shoulder
(the design names are placeholders, as in the creator). Ink only lands on skin (the region map's red).

The designs are worked out per texel from where that texel sits on the arm in 3D (the rest pose): along
the bone (0 at the shoulder joint, 1 at the elbow or wrist) and round it, so they run across UV seams and
fit any body with the Meshy rig's joint names. The engine darkens skin by the chosen channel
(GpuSkinning.cpp, uTattoo).

Usage: python tools/warden/tattoo_bake.py <body.glb> <regions.png> <out.png> [size=1024]
"""
import math, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from glbio import Glb
from model_check import arr


def body_surface(g):
    """Positions, UVs, triangles of every skinned triangle primitive, joined."""
    P, U, T, base = [], [], [], 0
    for m in g.json["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            if p.get("mode", 4) != 4 or "TEXCOORD_0" not in a: continue
            pos, uv = arr(g, a["POSITION"]), arr(g, a["TEXCOORD_0"])
            idx = arr(g, p["indices"]).astype(np.int64).ravel()
            P.append(pos); U.append(uv); T.append(idx[:len(idx) // 3 * 3].reshape(-1, 3) + base); base += len(pos)
    return np.vstack(P), np.vstack(U), np.vstack(T)


def joint_positions(g):
    sk = g.json["skins"][0]
    ibm = arr(g, sk["inverseBindMatrices"]).reshape(-1, 4, 4)
    names = [g.json["nodes"][i]["name"] for i in sk["joints"]]
    out = {}
    for n, m in zip(names, ibm):
        w = np.linalg.inv(m.T)          # glTF matrices are column-major
        out[n] = w[:3, 3]
    return out


def main():
    body, regions, out = sys.argv[1:4]
    g = Glb(body)
    P, U, T = body_surface(g)
    J = joint_positions(g)
    size = int(sys.argv[4]) if len(sys.argv) > 4 else 1024   # finer than the region map: the designs have thin lines
    reg = Image.open(regions).convert("RGB").resize((size, size), Image.BILINEAR)
    W, H = reg.size
    skin = np.asarray(reg, np.float32)[:, :, 0] / 255.0
    centre_x = 0.5 * (J["LeftShoulder"][0] + J["RightShoulder"][0])

    # The arm segments: (name, start joint, end joint).
    segs = [(s, a, b) for s in ("Left", "Right") for a, b in ((s + "Arm", s + "ForeArm"), (s + "ForeArm", s + "Hand"))]

    # Rasterise every triangle near an arm into UV space, keeping each texel's 3D rest position.
    near = np.zeros(len(P), bool)
    for _, a, b in segs:
        A, B = J[a], J[b]; ax = B - A; L = np.linalg.norm(ax); ax /= L
        t = (P - A) @ ax
        r = np.linalg.norm((P - A) - np.outer(t, ax), axis=1)
        near |= (t > -0.12 * L) & (t < 1.1 * L) & (r < 0.14)
    tris = T[near[T].any(axis=1)]
    pos_img = np.zeros((H, W, 3), np.float32)
    has = np.zeros((H, W), bool)
    for tri in tris:
        uv = U[tri] * [W, H]
        x0, y0 = np.floor(uv.min(0)).astype(int); x1, y1 = np.ceil(uv.max(0)).astype(int)
        x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0: continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax_, ay), (bx, by), (cx, cy) = uv
        d = (by - cy) * (ax_ - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-12: continue
        l0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / d
        l1 = ((cy - ay) * (xs - cx) + (ax_ - cx) * (ys - cy)) / d
        l2 = 1 - l0 - l1
        inside = (l0 >= -0.01) & (l1 >= -0.01) & (l2 >= -0.01)
        if not inside.any(): continue
        p3 = l0[..., None] * P[tri[0]] + l1[..., None] * P[tri[1]] + l2[..., None] * P[tri[2]]
        sub = pos_img[y0:y1 + 1, x0:x1 + 1]; hs = has[y0:y1 + 1, x0:x1 + 1]
        sub[inside] = p3[inside]; hs[inside] = True

    ys, xs = np.nonzero(has)
    X = pos_img[ys, xs]
    # Each texel belongs to the arm segment whose bone it lies closest to.
    best = np.full(len(X), 1e9); seg_of = np.full(len(X), -1); tt = np.zeros(len(X)); th = np.zeros(len(X)); rr = np.zeros(len(X))
    for k, (side, a, b) in enumerate(segs):
        A, B = J[a], J[b]; ax = B - A; L = np.linalg.norm(ax); ax = ax / L
        t = (X - A) @ ax
        radial = (X - A) - np.outer(t, ax)
        r = np.linalg.norm(radial, axis=1)
        dist = r + np.maximum(0, -t) * 2 + np.maximum(0, t - L) * 2
        # Round the bone: 0 facing outward (away from the body), +/-pi on the inside.
        out_dir = np.array([1.0 if A[0] > centre_x else -1.0, 0.0, 0.0])
        u = out_dir - (out_dir @ ax) * ax; u /= np.linalg.norm(u); v = np.cross(ax, u)
        theta = np.arctan2(radial @ v, radial @ u)
        take = dist < best
        best[take] = dist[take]; seg_of[take] = k; tt[take] = t[take] / L; th[take] = theta[take]; rr[take] = r[take]

    def band(t, lo, hi, soft=0.006):
        return np.clip((t - lo) / soft, 0, 1) * np.clip((hi - t) / soft, 0, 1)

    upper = (seg_of == 0) | (seg_of == 2)
    right_fore = seg_of == 3
    left_upper = seg_of == 0
    # 1: three bands round both upper arms.
    d1 = upper * np.clip(band(tt, 0.50, 0.56) + band(tt, 0.61, 0.635) + band(tt, 0.67, 0.68), 0, 1)
    # 2: right forearm sleeve - border lines and a crossing lattice with dots in its cells.
    lat_a = np.abs(np.sin(math.pi * (tt * 14 + th / math.pi * 3)))
    lat_b = np.abs(np.sin(math.pi * (tt * 14 - th / math.pi * 3)))
    lattice = np.clip((0.2 - np.minimum(lat_a, lat_b)) / 0.06, 0, 1)
    dots = np.clip((0.12 - np.hypot(1 - lat_a, 1 - lat_b)) / 0.05, 0, 1)
    d2 = right_fore * np.clip(band(tt, 0.14, 0.165) + band(tt, 0.775, 0.80) + band(tt, 0.165, 0.775, 0.003) * np.maximum(lattice, dots), 0, 1)
    # 3: a sun on the left shoulder's outside: a ring, a disc and eight rays, in metres on the skin.
    sx = th * rr; sy = (tt - 0.16) * np.linalg.norm(J["LeftForeArm"] - J["LeftArm"])
    rad = np.hypot(sx, sy); ang = np.arctan2(sy, sx)
    ring = np.clip((0.0035 - np.abs(rad - 0.036)) / 0.0015, 0, 1)
    disc = np.clip((0.012 - rad) / 0.0015, 0, 1)
    rays = (rad > 0.018) * (rad < 0.031) * np.clip((0.16 - np.abs(np.sin(ang * 4))) / 0.06, 0, 1)
    d3 = left_upper * np.clip(ring + disc + rays, 0, 1)

    img = np.zeros((H, W, 3), np.float32)
    s = skin[ys, xs]
    for c, d in enumerate((d1, d2, d3)):
        img[ys, xs, c] = d * np.clip((s - 0.3) / 0.4, 0, 1)
    Image.fromarray((img * 255).round().astype(np.uint8), "RGB").save(out)
    print("tattoo_bake: %s, %dx%d, inked texels per design: %s" % (os.path.basename(out), W, H,
          [int((img[:, :, c] > 0.5).sum()) for c in range(3)]))


if __name__ == "__main__":
    main()
