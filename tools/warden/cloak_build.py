"""Rebuilds a cloak piece as one clean sheet, shaped and dressed like the old
(from the base of the neck down: the hoods don't survive as a sheet).

gear_fit.py cut the cloaks out of the geared models along the arms, so their
sides are ragged spikes from the shoulders to mid-back; some have holes, and
thin slivers sample other parts of the texture as pale streaks. Here the old
cloak is measured instead of patched: rows of horizontal rays fan out from the
body's axis (the hips, easing to the head for the hood) and the outermost hit
on the old cloak gives its radius at each angle and height. Each row's extent
is the span around the back the old cloak covers (small gaps - holes, spikes -
bridged), smoothed down the cloak, and the radii are median-smoothed, holes
filled; below the shoulders a row is never narrower than the one above (the
arms had carved the sides in), its sides then fitted to straight lines. The new sheet is a grid over that: smooth
sides, a smooth hem, no holes.

Each vertex takes the joints, weights and COLOR_0 (red: how much the cloth
simulation moves it) of the nearest old vertex, smoothed over the grid (the
old ones jump row to row: the rows skinned and swung apart into a sawtooth),
so it rides the skeleton and swings like the old one, as one sheet. The texture is laid out by angle and height (the same
for every body, so a female cloak still wears the male one's image); each texel
takes the colour of the nearest point on the old cloak, then cloth_clean.py
evens out the streaks. No normal map.

Usage: blender -b -P cloak_build.py -- <old cloak.glb> <out cloak.glb> [--no-image] [tex=1024]
  --no-image: a refitted (female) cloak: no image of its own, it shares the male's.
"""
import io, math, os, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
from glbio import Glb, mat_inv

argv = sys.argv[sys.argv.index("--") + 1:]
args = [a for a in argv if not a.startswith("--")]
SRC, DST = args[:2]
TEX = int(args[2]) if len(args) > 2 else 1024
NO_IMAGE = "--no-image" in argv
ROWS, SCAN, COLS = 72, 180, 44   # grid rows, scan angles round the body, columns of the new sheet
GAP = 8                          # scan angles of missing cloak bridged inside a row
TOP = 0.03                       # m above the neck joint the cloak starts (no hood: it was a flat sheet)
TOP_SPAN = 70.0                  # deg either side of straight back it reaches round the neck

g = Glb(SRC); J = g.json
pr = J["meshes"][0]["primitives"][0]; at = pr["attributes"]
P = np.array(g.read(at["POSITION"]))
UV = np.array(g.read(at["TEXCOORD_0"]))
I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
skin = J["skins"][0]
names = [J["nodes"][i]["name"] for i in skin["joints"]]
jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(names, g.read(skin["inverseBindMatrices"]))}
hips, neck, head = jpos["Hips"], jpos["neck"], jpos["Head"]

# Raw attribute bytes, copied per vertex from the nearest old vertex.
def raw_rows(acc):
    a, n, fmt, off, st = g._layout(acc)
    size = struct.calcsize("<%d%s" % (n, fmt))
    return [bytes(g.bin[off + k * st: off + k * st + size]) for k in range(a["count"])]
raw = {k: raw_rows(at[k]) for k in ("JOINTS_0", "WEIGHTS_0", "COLOR_0") if k in at}

bvh = BVHTree.FromPolygons([tuple(p) for p in P], [tuple(t) for t in I])
kd = KDTree(len(P))
for i, p in enumerate(P): kd.insert(Vector(p), i)
kd.balance()

lo, hi = np.percentile(P[:, 1], 0.5), min(np.percentile(P[:, 1], 99.7), neck[1] + TOP)
ys = np.linspace(hi, lo, ROWS)
def axis(y):
    t = min(1.0, max(0.0, (y - neck[1]) / 0.12))
    t = t * t * (3 - 2 * t)
    a = hips * (1 - t) + head * t
    return np.array([a[0], y, a[2]])
thetas = np.linspace(-math.pi, math.pi, SCAN, endpoint=False)
R = np.full((ROWS, SCAN), np.nan)
for r, y in enumerate(ys):
    o = axis(y)
    for c, th in enumerate(thetas):
        d = Vector((math.sin(th), 0.0, -math.cos(th)))
        start, far = Vector(o), None
        for _ in range(8):
            loc, nrm, idx, dist = bvh.ray_cast(start, d, 1.0)
            if loc is None: break
            far = (np.array(loc) - o) @ np.array(d)
            start = loc + d * 1e-4
        if far is not None and far > 0.03: R[r, c] = far

# Each row's span round the back: out from straight back (theta 0) both ways
# while there is cloak, bridging gaps up to GAP.
c0 = SCAN // 2
def reach(row, step):
    k, miss, last = c0, 0, c0
    while abs(k - c0) < SCAN // 2 - 1:
        k += step
        if np.isnan(row[k % SCAN]):
            miss += 1
            if miss > GAP: break
        else:
            miss, last = 0, k
    return last
left = np.array([reach(R[r], -1) if not np.isnan(R[r, c0 - 3:c0 + 4]).all() else c0 for r in range(ROWS)], float)
right = np.array([reach(R[r], 1) if not np.isnan(R[r, c0 - 3:c0 + 4]).all() else c0 for r in range(ROWS)], float)
# Round the neck the cloak stays behind the shoulders (the old hoods wrapped
# forward round the throat, through the armour's collar).
for r in range(ROWS):
    if ys[r] > neck[1] - 0.05:
        left[r] = max(left[r], c0 - SCAN * TOP_SPAN / 360); right[r] = min(right[r], c0 + SCAN * TOP_SPAN / 360)
valid = right - left > 4
rows = np.where(valid)[0]
r0, r1 = rows.min(), rows.max()
def smooth1(v, w):
    out = v.copy()
    for i in range(len(v)):
        s = v[max(0, i - w):i + w + 1]
        out[i] = np.median(s)
    k = np.array([1, 2, 3, 2, 1], float); k /= k.sum()
    return np.convolve(np.pad(out, 2, mode="edge"), k, mode="valid")
left = smooth1(left[r0:r1 + 1], 4) + 1.0     # (a column in from the ragged tips)
right = smooth1(right[r0:r1 + 1], 4) - 1.0
ys, R = ys[r0:r1 + 1], R[r0:r1 + 1]
n = len(ys)
# A cloak hangs from the shoulders and only widens below them (the old
# one's sides were carved away by the arms, pinching it in under them).
sh = int(np.argmax(ys < neck[1] - 0.05))
for r in range(sh + 1, n):
    left[r] = min(left[r], left[r - 1]); right[r] = max(right[r], right[r - 1])
# Radii: holes filled along the row, then a 5x5 median and a light blur.
for r in range(n):
    row = R[r]; ok = ~np.isnan(row)
    if ok.sum() < 2: R[r] = np.nanmean(R) if ok.sum() == 0 else row[ok][0]; continue
    xs = np.arange(SCAN)
    R[r] = np.interp(xs, np.concatenate([xs[ok] - SCAN, xs[ok], xs[ok] + SCAN]), np.tile(row[ok], 3))
M = R.copy()
for r in range(n):
    for c in range(SCAN):
        M[r, c] = np.median(R[max(0, r - 2):r + 3, [(c + d) % SCAN for d in range(-2, 3)]])
for _ in range(2): M = (M + np.roll(M, 1, 1) + np.roll(M, -1, 1)) / 3
for _ in range(8): M[1:-1] = (M[1:-1] * 2 + M[:-2] + M[2:]) / 4   # (cloth hangs smooth top to bottom)

# ...and its actual width (radius times the sine of the angle: under the arms
# the old cloak also sat closer in) never narrows below the shoulders either.
def lateral(r, cf):
    c = int(math.floor(cf)); f = cf - c
    rad = M[r, c % SCAN] * (1 - f) + M[r, (c + 1) % SCAN] * f
    return rad * abs(math.sin(-math.pi + 2 * math.pi * cf / SCAN))
LIMIT = SCAN * (100.0 / 360.0)   # no further round than 100 deg from straight back
for edge, step in ((left, -0.25), (right, 0.25)):
    want = 0.0
    for r in range(sh, n):
        while lateral(r, edge[r]) < want and abs(edge[r] - c0) < LIMIT: edge[r] += step
        want = max(want, lateral(r, edge[r]))
# Below the shoulders each side is a straight line (an A-line cloak): the
# least-squares fit of what that gave (the Warden's old sides bulged and dipped).
rr = np.arange(sh, n)
for edge in (left, right):
    k, b = np.polyfit(rr, edge[sh:], 1)
    edge[sh:] = k * rr + b
    edge[sh:] = np.clip(edge[sh:], c0 - LIMIT, c0 + LIMIT)

# The sheet.
verts, uvs = [], []
for r in range(n):
    o = axis(ys[r])
    for j in range(COLS):
        cf = left[r] + (right[r] - left[r]) * j / (COLS - 1)
        c = int(math.floor(cf)); f = cf - c
        rad = M[r, c % SCAN] * (1 - f) + M[r, (c + 1) % SCAN] * f
        th = -math.pi + 2 * math.pi * cf / SCAN
        verts.append(o + rad * np.array([math.sin(th), 0.0, -math.cos(th)]))
        uvs.append(((th + math.pi) / (2 * math.pi), (hi - ys[r]) / (hi - lo)))
V = np.array(verts); UVn = np.array(uvs)
# Each column hangs smooth from top to hem (ripples where noisy radii met the
# side edges): a few passes along the rows, the top and hem rows held.
G_ = V.reshape(n, COLS, 3)
for _ in range(10): G_[1:-1] = (G_[1:-1] * 2 + G_[:-2] + G_[2:]) / 4
V = G_.reshape(-1, 3)
T = []
for r in range(n - 1):
    for j in range(COLS - 1):
        a, b, c, d = r * COLS + j, r * COLS + j + 1, (r + 1) * COLS + j, (r + 1) * COLS + j + 1
        T += [(a, c, b), (b, c, d)]
T = np.array(T)
# Facing out (away from the axis).
fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
cen = V[T].mean(1)
out = cen - np.array([axis(y) for y in cen[:, 1]])
if (np.einsum("ij,ij->i", fn, out) < 0).mean() > 0.5: T = T[:, [0, 2, 1]]
fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
N = np.zeros_like(V)
for k in range(3): np.add.at(N, T[:, k], fn)
N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
near = [kd.find(Vector(p))[1] for p in V]

# Texture: each texel of the new layout from the nearest point on the old cloak.
def image_of(k):
    im = J["images"][k]; bv = J["bufferViews"][im["bufferView"]]
    fn_ = os.path.join(tempfile.gettempdir(), "cloak_%d.img" % os.getpid())
    open(fn_, "wb").write(bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]))
    img = bpy.data.images.load(fn_); img.colorspace_settings.name = "Non-Color"
    w, h = img.size
    px = np.empty(w * h * 4, np.float32); img.pixels.foreach_get(px)
    return px.reshape(h, w, 4)[::-1, :, :3].copy()
jpg = None
if not NO_IMAGE:
    old = image_of(0)
    oh, ow, _ = old.shape
    col = np.zeros((TEX, TEX, 3), np.float32); filled = np.zeros((TEX, TEX), bool)
    rowv = (np.arange(TEX) + 0.5) / TEX   # v of each texel row
    for ty in range(TEX):
        y = hi - rowv[ty] * (hi - lo)
        if y > ys[0] or y < ys[-1]: continue
        rf = (ys[0] - y) / (ys[0] - ys[-1]) * (n - 1); r = min(int(rf), n - 2); f = rf - r
        L = left[r] * (1 - f) + left[r + 1] * f; Rr = right[r] * (1 - f) + right[r + 1] * f
        o = axis(y)
        for tx in range(TEX):
            cf = (tx + 0.5) / TEX * SCAN
            if cf < L - 1 or cf > Rr + 1: continue
            c = int(math.floor(cf)); fc = cf - c
            rad = (M[r, c % SCAN] * (1 - fc) + M[r, (c + 1) % SCAN] * fc) * (1 - f) + \
                  (M[r + 1, c % SCAN] * (1 - fc) + M[r + 1, (c + 1) % SCAN] * fc) * f
            th = -math.pi + 2 * math.pi * cf / SCAN
            p = o + rad * np.array([math.sin(th), 0.0, -math.cos(th)])
            loc, _, fi, dist = bvh.find_nearest(Vector(p), 0.08)
            if loc is None: continue
            t = I[fi]; A, B, C = P[t]
            v0, v1, v2 = B - A, C - A, np.array(loc) - A
            d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
            dd = d00 * d11 - d01 * d01 or 1e-12
            bb = (d11 * d20 - d01 * d21) / dd; cc = (d00 * d21 - d01 * d20) / dd
            uv = UV[t[0]] * (1 - bb - cc) + UV[t[1]] * bb + UV[t[2]] * cc
            col[ty, tx] = old[min(oh - 1, max(0, int(uv[1] * oh))), min(ow - 1, max(0, int(uv[0] * ow)))]
            filled[ty, tx] = True
    for _ in range(64):   # pad
        grow = ~filled & (np.roll(filled, 1, 0) | np.roll(filled, -1, 0) | np.roll(filled, 1, 1) | np.roll(filled, -1, 1))
        if not grow.any(): break
        acc = np.zeros_like(col); cnt = np.zeros((TEX, TEX, 1), np.float32)
        for ax_, sh in ((0, 1), (0, -1), (1, 1), (1, -1)):
            m = np.roll(filled, sh, ax_)[:, :, None]
            acc += np.roll(col, sh, ax_) * m; cnt += m
        col[grow] = (acc / np.maximum(cnt, 1))[grow]; filled |= grow
    col[~filled] = col[filled].mean(0)
    img = bpy.data.images.new("c", TEX, TEX)
    img.pixels.foreach_set(np.concatenate([col[::-1], np.ones((TEX, TEX, 1), np.float32)], 2).ravel())
    path = os.path.join(tempfile.gettempdir(), "cloak_%d.jpg" % os.getpid())
    img.filepath_raw = path; img.file_format = "JPEG"; img.save()
    jpg = open(path, "rb").read()

# Write over the old piece (skin, nodes and material kept).
def append_raw(rows_bytes, src_acc):
    a = J["accessors"][src_acc]
    while len(g.bin) % 4: g.bin += b"\0"
    off = len(g.bin)
    for b in rows_bytes: g.bin += b
    J["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(g.bin) - off, "target": 34962})
    acc = {"bufferView": len(J["bufferViews"]) - 1, "componentType": a["componentType"], "count": len(rows_bytes), "type": a["type"]}
    if a.get("normalized"): acc["normalized"] = True
    J["accessors"].append(acc)
    return len(J["accessors"]) - 1
new = {"POSITION": g.append([tuple(map(float, p)) for p in V], 5126, "VEC3", 34962),
       "NORMAL": g.append([tuple(map(float, x)) for x in N], 5126, "VEC3", 34962),
       "TEXCOORD_0": g.append([tuple(map(float, u)) for u in UVn], 5126, "VEC2", 34962)}
# Joints, weights and cloth weight from the nearest old vertex are noisy row to
# row (the old cloak's were): smoothed over the grid, or the rows skin and
# swing apart into a sawtooth.
Jo = np.array(g.read(at["JOINTS_0"]), int)[near]; Wo = np.array(g.read(at["WEIGHTS_0"]), float)[near]
nj = len(names)
Wd = np.zeros((len(V), nj))
for k in range(4): np.add.at(Wd, (np.arange(len(V)), Jo[:, k]), Wo[:, k])
Co = np.array(g.read(at["COLOR_0"]), float)[near] if "COLOR_0" in at else None
def grid_smooth(A, passes):
    G2 = A.reshape(n, COLS, -1).copy()
    for _ in range(passes):
        H = G2.copy()
        H[1:-1] = (G2[1:-1] * 2 + G2[:-2] + G2[2:]) / 4
        H[:, 1:-1] = (H[:, 1:-1] * 2 + H[:, :-2] + H[:, 2:]) / 4
        G2 = H
    return G2.reshape(A.shape)
Wd = grid_smooth(Wd, 12)
top = np.argsort(-Wd, axis=1)[:, :4]
W4 = np.take_along_axis(Wd, top, 1); W4 /= np.maximum(W4.sum(1, keepdims=True), 1e-9)
new["JOINTS_0"] = g.append([tuple(int(x) for x in r) for r in top], 5121, "VEC4", 34962)
new["WEIGHTS_0"] = g.append([tuple(map(float, r)) for r in W4], 5126, "VEC4", 34962)
if Co is not None:
    Co[:, 0] = grid_smooth(Co[:, :1], 12)[:, 0]   # red: the cloth weight
    a = J["accessors"][at["COLOR_0"]]; comp = a["componentType"]
    scale = {5121: 255, 5123: 65535, 5126: 1}[comp]
    rows_c = [tuple((float(x) if comp == 5126 else int(round(x * scale))) for x in r) for r in Co]
    new["COLOR_0"] = g.append(rows_c, comp, "VEC4", 34962)
    if a.get("normalized"): J["accessors"][new["COLOR_0"]]["normalized"] = True
J["accessors"][new["POSITION"]]["min"] = V.min(0).tolist(); J["accessors"][new["POSITION"]]["max"] = V.max(0).tolist()
pr["attributes"] = new
pr["indices"] = g.append([int(x) for x in T.ravel()], 5123, "SCALAR", 34963)
for m in J["materials"]: m.pop("normalTexture", None)
if jpg is not None:
    while len(g.bin) % 4: g.bin += b"\0"
    off = len(g.bin); g.bin += jpg
    J["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(jpg)})
    J["images"][0] = {"bufferView": len(J["bufferViews"]) - 1, "mimeType": "image/jpeg"}
g.save(DST)
print("cloak_build: %s - %d rows, %d -> %d triangles%s -> %s" % (os.path.basename(SRC), n, len(I), len(T),
      "" if jpg is None else ", %dpx texture" % TEX, DST))
