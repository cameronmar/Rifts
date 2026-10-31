"""Makes the underclothes from the body itself: a shirt and trousers that are
the body's own surface where the clothes go, pushed out a little and draped,
cut along clean lines, wearing the look of the fitted donor pieces.

The donor pieces (under_fit.py) carry a good linen look but another body's
shape - boxy, cut ragged at the collar, cuffs and hem where the donor's own
head, hands and arms were. Here:
- Shape: each garment is the body's triangles inside it, each edge cut along
  a smooth line (the hem and waist at a height, the cuffs at a distance from
  the wrist, the neckline on a plane tilted lower at the front), not along
  the body's triangles. The arms are exempt from the hem (in the A-pose the
  forearms hang below it) and the trunk from the cuffs.
- Drape: the copy is pushed out along the welded normals, smoothed a few
  rounds (so the cloth bridges the hollows instead of following every
  crease), then kept at least GAP outside the skin. Every edge gets a narrow
  wall back to the skin, so it reads as cloth with a thickness.
- Skinning: the body's own weights (a cut corner blends its edge's two),
  so it moves exactly as the body does in every clip.
- Look: each texel of the new texture (laid out in the body's UVs) takes the
  colour of the nearest point on the donor pieces; the donor's tangent-space
  normals are carried over through world space into the new layout.
- Pieces: the shirt splits into torso and forearms by the body's dominant
  joint (the armour slots), the trousers are the legs piece; the donor boots
  are kept. The body gets the pieces' cover bits wherever it lies a margin
  inside a garment.

Usage: blender -b -P body_clothes.py -- <body.glb> <donor pieces dir> <suffix "" or _f>
                                         <out dir> <out body.glb> [tex size=2048]
"""
import math, os, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from glbio import Glb, mat_inv

argv = sys.argv[sys.argv.index("--") + 1:]
BODY, DONOR_DIR, SUFFIX, OUT_DIR, OUT_BODY = argv[:5]
TEX = int(argv[5]) if len(argv) > 5 else 2048
NORMAL_MAP = "--no-normal" not in argv
GAP = 0.004        # cloth at least this far outside the skin (m)
COVER_MARGIN = 0.012   # body hidden this far inside a garment's edges
# Neck opening ellipsoid: centre above / ahead of the neck joint, then radii
# across, up and front-to-back (m).
CUFF = -0.01       # sleeves end this far before the wrist joint (m; past it, as the old shirt): with armour on, what
                   # the shirt leaves bare shows between elbow plates and gauntlets
HEM = 0.075        # shirt hem above the hip joint (m); the trousers reach 4 cm under it
LIFT = 0.12       # the shirt's low band copies the donor's cloth this far up (m)
SHOE = 0.08       # the donor shoes are kept up to this above the ankle joint (m)
NECK = (0.05, 0.005, 0.08, 0.085, 0.075)
PIECES = {"torso": 7, "forearm_l": 14, "forearm_r": 15, "legs": 22}

# --- The body.
base = Glb(BODY)
bp = base.json["meshes"][0]["primitives"][0]
at = bp["attributes"]
BP = np.array(base.read(at["POSITION"]))
BN = np.array(base.read(at["NORMAL"]))
BUV = np.array(base.read(at["TEXCOORD_0"]))
BJ = np.array(base.read(at["JOINTS_0"]), dtype=int)
BW = np.array(base.read(at["WEIGHTS_0"]))
BI = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in base.read(bp["indices"])]).reshape(-1, 3)
skin = base.json["skins"][0]
jnames = [base.json["nodes"][i]["name"] for i in skin["joints"]]
jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(jnames, base.read(skin["inverseBindMatrices"]))}
dom = np.array([jnames[BJ[i][int(np.argmax(BW[i]))]] for i in range(len(BP))])
ARMS = {"l": ("LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand"), "r": ("RightShoulder", "RightArm", "RightForeArm", "RightHand")}
FINGERS = ("Thumb", "Index", "Middle", "Ring", "Pinky")
side_of = np.array([next((s for s, js in ARMS.items() if d in js[1:] or (d.startswith(js[3][:-4]) and any(f in d for f in FINGERS))), "")
                    for d in dom])
is_arm = side_of != ""
neck, hips = jpos["neck"], jpos["Hips"]
_, weld = np.unique(np.round(BP, 5), axis=0, return_inverse=True)
weld = weld.ravel()

# --- The garments: per-vertex fields, kept where every field is <= 0.
def fields_shirt():
    F = []
    # Hem: the trunk below it goes (not the arms - they hang beside the hips).
    F.append(np.where(is_arm, -1.0, (hips[1] + HEM) - BP[:, 1]))
    # Neckline: a round opening - what lies inside an ellipsoid about the neck
    # (set a little forward, so the opening dips lower at the front).
    c = neck + np.array([0.0, NECK[0], NECK[1]])
    q = (BP - c) / np.array(NECK[2:])
    F.append(np.where(is_arm, -1.0, 1.0 - (q ** 2).sum(1)))
    F.append(BP[:, 1] - (neck[1] + 0.07))   # and the head above it
    for s, (sh, ua, fa, hd) in ARMS.items():
        d = (jpos[hd] - jpos[fa]) / np.linalg.norm(jpos[hd] - jpos[fa])
        F.append(np.where(side_of == s, (BP - jpos[hd]) @ d + CUFF, -1.0))
    return F

def fields_trousers():
    ank = min(jpos["LeftFoot"][1], jpos["RightFoot"][1])
    return [np.where(is_arm, 1.0, BP[:, 1] - (hips[1] + HEM + 0.04)),   # waist (under the shirt hem)
            (ank + SHOE - 0.05) - BP[:, 1]]                        # into the shoes

def clip(F):
    """Body triangles clipped to where every field is <= 0. Returns the
    vertices (each a blend of up to three body vertices, as a tuple of
    (vertex, weight)) and triangles over them."""
    verts, key = [], {}
    def vid(q):
        k = tuple(sorted((i, round(w, 6)) for i, w in q.items() if w > 1e-7))
        if k not in key: key[k] = len(verts); verts.append(k)
        return key[k]
    tris = []
    Fa = np.stack(F, 1)
    for t in BI:
        if (Fa[t] > 0).all(0).any(): continue   # wholly outside one edge
        poly = [{int(v): 1.0} for v in t]
        val = lambda q, f: sum(F[f][i] * w for i, w in q.items())
        for f in range(len(F)):
            if (Fa[t, f] <= 0).all(): continue
            out = []
            for k in range(len(poly)):
                a, b = poly[k], poly[(k + 1) % len(poly)]
                fa, fb = val(a, f), val(b, f)
                if fa <= 0: out.append(a)
                if (fa <= 0) != (fb <= 0):
                    s = fa / (fa - fb)
                    m = {}
                    for i, w in a.items(): m[i] = m.get(i, 0) + w * (1 - s)
                    for i, w in b.items(): m[i] = m.get(i, 0) + w * s
                    out.append(m)
            poly = out
            if len(poly) < 3: break
        if len(poly) < 3: continue
        ids = [vid(q) for q in poly]
        for k in range(1, len(ids) - 1):
            if len({ids[0], ids[k], ids[k + 1]}) == 3: tris.append((ids[0], ids[k], ids[k + 1]))
    return verts, np.array(tris)

def blend(arr, V):
    return np.array([sum(arr[i] * w for i, w in q) for q in V])

def blend_weights(V):
    J4, W4 = [], []
    for q in V:
        d = {}
        for i, t in q:
            for jj, ww in zip(BJ[i], BW[i] * t):
                if ww > 0: d[int(jj)] = d.get(int(jj), 0) + ww
        top = sorted(d.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in top) or 1
        J4.append([k for k, _ in top] + [0] * (4 - len(top))); W4.append([w / s for _, w in top] + [0] * (4 - len(top)))
    return np.array(J4), np.array(W4)

bvh_body = BVHTree.FromPolygons([tuple(p) for p in BP], [tuple(t) for t in BI])

def drape(P, T, thick, rounds, under=None):
    """Push out along welded normals, smooth, keep outside the skin (and
    outside the garment under, where they overlap)."""
    _, w = np.unique(np.round(P, 5), axis=0, return_inverse=True); w = w.ravel()
    n = w.max() + 1
    Q = np.zeros((n, 3)); np.add.at(Q, w, P); Q /= np.bincount(w, minlength=n)[:, None]
    E = np.unique(np.sort(np.concatenate([w[T[:, [0, 1]]], w[T[:, [1, 2]]], w[T[:, [2, 0]]]]), axis=1), axis=0)
    E = E[E[:, 0] != E[:, 1]]
    # boundary corners (edges with one triangle) only slide along the boundary
    fe = np.sort(np.concatenate([w[T[:, [0, 1]]], w[T[:, [1, 2]]], w[T[:, [2, 0]]]]), axis=1)
    ue, cnt = np.unique(fe, axis=0, return_counts=True)
    bnd = np.zeros(n, bool); bnd[ue[cnt == 1].ravel()] = True
    def normals(X):
        fn = np.cross(X[w[T[:, 1]]] - X[w[T[:, 0]]], X[w[T[:, 2]]] - X[w[T[:, 0]]])
        a = np.zeros((n, 3))
        for c in range(3): np.add.at(a, w[T[:, c]], fn)
        return a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-12)
    th = np.zeros(n); np.add.at(th, w, thick); th /= np.bincount(w, minlength=n)
    X = Q + normals(Q) * th[:, None]
    deg = np.bincount(E.ravel(), minlength=n).astype(float)
    be = E[bnd[E[:, 0]] & bnd[E[:, 1]]]
    bdeg = np.bincount(be.ravel(), minlength=n).astype(float)
    for _ in range(rounds):
        s = np.zeros((n, 3)); np.add.at(s, E[:, 0], X[E[:, 1]]); np.add.at(s, E[:, 1], X[E[:, 0]])
        sb = np.zeros((n, 3)); np.add.at(sb, be[:, 0], X[be[:, 1]]); np.add.at(sb, be[:, 1], X[be[:, 0]])
        avg = np.where(bnd[:, None], sb / np.maximum(bdeg, 1)[:, None], s / np.maximum(deg, 1)[:, None])
        X = X + 0.5 * (avg - X)
        for k in range(n):   # stay outside the skin
            loc, nrm, _, dist = bvh_body.find_nearest(Vector(X[k]))
            if loc is None: continue
            out = float(np.dot(X[k] - np.array(loc), np.array(nrm)))
            if out < GAP: X[k] = X[k] + np.array(nrm) * (GAP - out)
            if under is None: continue
            loc, nrm, _, dist = under.find_nearest(Vector(X[k]), 0.03)
            if loc is None: continue
            out = float(np.dot(X[k] - np.array(loc), np.array(nrm)))
            if out < GAP: X[k] = X[k] + np.array(nrm) * (GAP - out)
    return X[w], normals(X)[w], w, bnd[w], Q[w]

def wall(P, N, UV, J4, W4, T, w, bnd, inner):
    """A strip from each boundary edge back toward the skin."""
    fe = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
    key = np.sort(w[fe], axis=1)
    ue, inv, cnt = np.unique(key, axis=0, return_inverse=True, return_counts=True)
    edges = fe[cnt[inv.ravel()] == 1]
    P, N, UV, J4, W4 = list(P), list(N), list(UV), list(J4), list(W4)
    T = [tuple(t) for t in T]
    copy = {}
    def low(v):
        if v not in copy:
            copy[v] = len(P)
            P.append(inner[v] + (P[v] - inner[v]) * 0.25); N.append(N[v]); UV.append(UV[v]); J4.append(J4[v]); W4.append(W4[v])
        return copy[v]
    for a, b in edges:   # the triangle runs a -> b, so the wall b -> a faces out of the hole
        la, lb = low(a), low(b)
        T += [(b, a, la), (b, la, lb)]
    return np.array(P), np.array(N), np.array(UV), np.array(J4), np.array(W4), np.array(T), len(edges)

garments = {}
under = None   # the shirt is draped over the trousers' waist
for name, F, thick, rounds in (("trousers", fields_trousers(), 0.006, 4), ("shirt", fields_shirt(), 0.008, 6)):
    V, T = clip(F)
    P0 = blend(BP, V); UV = blend(BUV, V); J4, W4 = blend_weights(V)
    P, N, w, bnd, Q = drape(P0, T, np.full(len(P0), thick), rounds, under)
    under = BVHTree.FromPolygons([tuple(p) for p in P], [tuple(t) for t in T])
    P, N, UV, J4, W4, T, nw = wall(P, N, UV, J4, W4, T, w, bnd, P0)
    garments[name] = (V, P, N, UV, J4, W4, T, F)
    print("body_clothes: %s %d verts %d tris (%d edge strips)" % (name, len(P), len(T), nw))

# --- The look: colours and normals from the nearest donor surface.
def load_piece(path):
    g = Glb(path); pr = g.json["meshes"][0]["primitives"][0]; a = pr["attributes"]
    P = np.array(g.read(a["POSITION"])); UV = np.array(g.read(a["TEXCOORD_0"]))
    I = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
    return g, P, UV, I

def image_of(g, k):
    im = g.json["images"][k]; bv = g.json["bufferViews"][im["bufferView"]]
    data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
    fn = os.path.join(tempfile.gettempdir(), "bc_%d_%d.img" % (os.getpid(), k))
    open(fn, "wb").write(data)
    img = bpy.data.images.load(fn); img.colorspace_settings.name = "Non-Color"
    w, h = img.size
    px = np.empty(w * h * 4, np.float32); img.pixels.foreach_get(px)
    return px.reshape(h, w, 4)[::-1, :, :3].copy()   # row 0 = top (v = 0)

donor_g = None
donors = {}
for garment, names in (("shirt", ("torso", "forearm_l", "forearm_r")), ("trousers", ("legs",))):
    dP, dUV, dI = [], [], []
    for nm in names:
        g, P, UV, I = load_piece(os.path.join(DONOR_DIR, "under_%s%s.glb" % (nm, SUFFIX)))
        dI.append(I + sum(len(x) for x in dP)); dP.append(P); dUV.append(UV)
        donor_g = donor_g or g
    dP, dUV, dI = np.concatenate(dP), np.concatenate(dUV), np.concatenate(dI)
    donors[garment] = (dP, dUV, dI, BVHTree.FromPolygons([tuple(p) for p in dP], [tuple(t) for t in dI]))
dcol, dnrm = image_of(donor_g, 0), image_of(donor_g, 1)
# Each garment's usual brightness (the median over its donor's corners): the
# cord is what's well above it - tan trousers aren't cord.
cloth_mx = {}
for garment, (dP, dUV, dI, _) in donors.items():
    h, w, _ = dcol.shape
    c = dcol[np.clip((dUV[:, 1] * h).astype(int), 0, h - 1), np.clip((dUV[:, 0] * w).astype(int), 0, w - 1)]
    cloth_mx[garment] = float(np.median(c.max(1)))
print("body_clothes: cloth brightness", {k: round(v, 2) for k, v in cloth_mx.items()})

def tbn(P, UV, T):
    """Per-triangle tangent frames (columns T, B, N) from positions and UVs."""
    e1, e2 = P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]
    d1, d2 = UV[T[:, 1]] - UV[T[:, 0]], UV[T[:, 2]] - UV[T[:, 0]]
    r = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    r = np.where(np.abs(r) < 1e-12, 1e-12, r)
    tg = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / r[:, None]
    bt = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / r[:, None]
    n = np.cross(e1, e2)
    un = lambda v: v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-12)
    return un(tg), -un(bt), un(n)   # glTF's green is "up" in the image: -dP/dv (as GpuSkinning.cpp)

def sample(img, uv):
    h, w, _ = img.shape
    x = np.clip(uv[:, 0] * w - 0.5, 0, w - 1.001); y = np.clip(uv[:, 1] * h - 0.5, 0, h - 1.001)
    x0, y0 = x.astype(int), y.astype(int); fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy)
            + img[y0 + 1, x0] * (1 - fx) * fy + img[y0 + 1, x0 + 1] * fx * fy)

# Each garment its own texture: both are laid out in the body's UVs, and
# where the shirt's hem overlaps the trousers' waist they share texels.
textures = {}
for name, (V, P, N, UV, J4, W4, T, F) in garments.items():
    dP, dUV, dI, bvh_donor = donors[name]
    col = np.zeros((TEX, TEX, 3), np.float32); nrm = np.zeros((TEX, TEX, 3), np.float32)
    filled = np.zeros((TEX, TEX), bool)
    dT, dB, dN = tbn(dP, dUV, dI)
    sT, sB, sN = tbn(P, UV, T)
    for k, t in enumerate(T):
        uv = UV[t] * TEX
        lo = np.floor(uv.min(0)).astype(int); hi = np.ceil(uv.max(0)).astype(int)
        if (hi - lo).prod() == 0 or (hi - lo).max() > TEX // 4: continue   # edge strips: degenerate in UV
        gx, gy = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
        q = np.stack([gx.ravel(), gy.ravel()], 1)
        a, b, c = uv
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12: continue
        l1 = ((b[1] - c[1]) * (q[:, 0] - c[0]) + (c[0] - b[0]) * (q[:, 1] - c[1])) / den
        l2 = ((c[1] - a[1]) * (q[:, 0] - c[0]) + (a[0] - c[0]) * (q[:, 1] - c[1])) / den
        l3 = 1 - l1 - l2
        inside = (l1 >= -0.02) & (l2 >= -0.02) & (l3 >= -0.02)
        if not inside.any(): continue
        q, l1, l2, l3 = q[inside], l1[inside], l2[inside], l3[inside]
        px_ = np.clip(q.astype(int), 0, TEX - 1)
        pos = P[t[0]] * l1[:, None] + P[t[1]] * l2[:, None] + P[t[2]] * l3[:, None]
        duv = np.zeros((len(pos), 2)); dn = np.zeros((len(pos), 3)); ok = np.zeros(len(pos), bool)
        # Where the donor has no cloth near (below its shirt's hem; round the
        # hips of trousers it hid under a long tunic), a texel takes the weave
        # from LIFT further up the shirt or down the trousers (same folds,
        # same light), stepping again if that misses too; the trousers' cuffs
        # (the donor's stop at its boots' tops) look up instead.
        step = np.array([0.0, LIFT if name == "shirt" else -LIFT, 0.0])
        tries = [k * step for k in range(3)] + ([] if name == "shirt" else [-step, -2 * step])
        look = pos.copy()
        if name == "shirt":
            look[pos[:, 1] < hips[1] + HEM + 0.10] += step   # (the donor's hem band: cord and shadow)
        for m, p in enumerate(look):
            for off in tries:
                loc, _, f, dist = bvh_donor.find_nearest(Vector(p + off), 0.06)
                if loc is not None and dist < 0.025: break
            if loc is None: continue
            tri = dI[f]; A, B_, C = dP[tri]
            v0, v1, v2 = B_ - A, C - A, np.array(loc) - A
            d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
            dd = d00 * d11 - d01 * d01 or 1e-12
            bv_ = (d11 * d20 - d01 * d21) / dd; bw = (d00 * d21 - d01 * d20) / dd
            duv[m] = dUV[tri[0]] * (1 - bv_ - bw) + dUV[tri[1]] * bv_ + dUV[tri[2]] * bw
            dn[m] = f; ok[m] = True
        if not ok.any(): continue
        f_ = dn[ok, 0].astype(int)
        c_ = sample(dcol, duv[ok])
        tn = sample(dnrm, duv[ok]) * 2 - 1
        world = dT[f_] * tn[:, 0:1] + dB[f_] * tn[:, 1:2] + dN[f_] * tn[:, 2:3]
        local = np.stack([(world * sT[k]).sum(1), (world * sB[k]).sum(1), (world * sN[k]).sum(1)], 1)
        local /= np.maximum(np.linalg.norm(local, axis=1, keepdims=True), 1e-9)
        # Each garment keeps its own cloth: the donor's belt cord (dark on the
        # shirt's hem, pale on the trousers' waist) is left out and filled in
        # from the cloth around it.
        mx, mn = c_.max(1), c_.min(1)
        if name == "trousers": cord = (mx > cloth_mx[name] + 0.1) & ((mx - mn) / np.maximum(mx, 1e-6) < 0.25)
        else: cord = mx < 0.45   # (the laces stay - they're above the lifted band)
        keep = ~cord
        yy, xx = px_[ok, 1][keep], px_[ok, 0][keep]
        col[yy, xx] = c_[keep]; nrm[yy, xx] = local[keep] * 0.5 + 0.5; filled[yy, xx] = True
    print("body_clothes: %s - %d texels transferred" % (name, filled.sum()))
    # Pad: grow the islands outward so mipmaps and filtering never reach the void.
    for _ in range(48):
        grow = ~filled & (np.roll(filled, 1, 0) | np.roll(filled, -1, 0) | np.roll(filled, 1, 1) | np.roll(filled, -1, 1))
        if not grow.any(): break
        acc_c = np.zeros_like(col); acc_n = np.zeros_like(nrm); cnt = np.zeros((TEX, TEX, 1), np.float32)
        for ax, sh in ((0, 1), (0, -1), (1, 1), (1, -1)):
            m = np.roll(filled, sh, ax)[:, :, None]
            acc_c += np.roll(col, sh, ax) * m; acc_n += np.roll(nrm, sh, ax) * m; cnt += m
        col[grow] = (acc_c / np.maximum(cnt, 1))[grow]; nrm[grow] = (acc_n / np.maximum(cnt, 1))[grow]
        filled |= grow
    col[~filled] = col[filled].mean(0); nrm[~filled] = (0.5, 0.5, 1.0)
    textures[name] = (col, nrm)

def jpeg(arr, path):
    img = bpy.data.images.new("o", TEX, TEX)
    rgba = np.concatenate([arr[::-1], np.ones((TEX, TEX, 1), np.float32)], 2)
    img.pixels.foreach_set(rgba.ravel()); img.filepath_raw = path; img.file_format = "JPEG"
    img.save()   # (not save_render: that would apply the view transform)
    return open(path, "rb").read()
tmp = tempfile.gettempdir()
jpgs = {g_: (jpeg(np.clip(c, 0, 1), os.path.join(tmp, "bc_%s_col.jpg" % g_)), jpeg(np.clip(n, 0, 1), os.path.join(tmp, "bc_%s_nrm.jpg" % g_)))
        for g_, (c, n) in textures.items()}

# --- Pieces: the shirt split by the body's dominant joint, the trousers whole.
def write_piece(name, garment, P, N, UV, J4, W4, T):
    g = Glb(os.path.join(DONOR_DIR, "under_%s%s.glb" % (name, SUFFIX)))   # skin, nodes, material
    pr = g.json["meshes"][0]["primitives"][0]
    used = np.unique(T); remap = -np.ones(len(P), int); remap[used] = np.arange(len(used))
    P, N, UV, J4, W4, T = P[used], N[used], UV[used], J4[used], W4[used], remap[T]
    pr["attributes"] = {
        "POSITION": g.append([tuple(map(float, p)) for p in P], 5126, "VEC3", 34962),
        "NORMAL": g.append([tuple(map(float, n)) for n in N], 5126, "VEC3", 34962),
        "TEXCOORD_0": g.append([tuple(map(float, u)) for u in UV], 5126, "VEC2", 34962),
        "JOINTS_0": g.append([tuple(int(x) for x in j) for j in J4], 5121, "VEC4", 34962),
        "WEIGHTS_0": g.append([tuple(map(float, w)) for w in W4], 5126, "VEC4", 34962)}
    g.json["accessors"][pr["attributes"]["POSITION"]]["min"] = P.min(0).tolist()
    g.json["accessors"][pr["attributes"]["POSITION"]]["max"] = P.max(0).tolist()
    pr["indices"] = g.append([int(x) for x in T.ravel()], 5123 if len(P) < 65536 else 5125, "SCALAR", 34963)
    for k, data in enumerate(jpgs[garment]):
        while len(g.bin) % 4: g.bin += b"\0"
        off = len(g.bin); g.bin += data
        g.json["bufferViews"].append({"buffer": 0, "byteOffset": off, "byteLength": len(data)})
        g.json["images"][k] = {"bufferView": len(g.json["bufferViews"]) - 1, "mimeType": "image/jpeg"}
    if not NORMAL_MAP:
        for m in g.json["materials"]: m.pop("normalTexture", None)
    out = os.path.join(OUT_DIR, "under_%s%s.glb" % (name, SUFFIX))
    g.save(out)
    print("body_clothes: %-9s %5d verts %5d tris -> %s" % (name, len(P), len(T), out))

V, P, N, UV, J4, W4, T, F = garments["shirt"]
domJ = np.array([jnames[j[int(np.argmax(w))]] for j, w in zip(J4, W4)])
part = np.array(["forearm_l" if d in ("LeftForeArm", "LeftHand") else "forearm_r" if d in ("RightForeArm", "RightHand")
                 else "torso" for d in domJ])
tp = np.array([max(set(part[t]), key=list(part[t]).count) for t in T])
for name in ("torso", "forearm_l", "forearm_r"):
    write_piece(name, "shirt", P, N, UV, J4, W4, T[tp == name])
V, P, N, UV, J4, W4, T, F = garments["trousers"]
write_piece("legs", "trousers", P, N, UV, J4, W4, T)
# The donor boots carry the donor's trouser cuffs up to the armour boots'
# top (ragged, through the new trousers): only the shoes are kept.
g = Glb(os.path.join(DONOR_DIR, "under_boots%s.glb" % SUFFIX))
pr = g.json["meshes"][0]["primitives"][0]
Pb = np.array(g.read(pr["attributes"]["POSITION"]))
Ib = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
ank = min(jpos["LeftFoot"][1], jpos["RightFoot"][1])
keep = Ib[(Pb[Ib, 1] < ank + SHOE).all(1)]
pr["indices"] = g.append([int(x) for x in keep.ravel()], g.json["accessors"][pr["indices"]]["componentType"], "SCALAR", 34963)
g.save(os.path.join(OUT_DIR, "under_boots%s.glb" % SUFFIX))
print("body_clothes: boots     %d of %d triangles kept (the shoes)" % (len(keep), len(Ib)))

# --- Cover bits on the body: hidden where it lies a margin inside a garment.
c0 = np.round(np.array(base.read(at["COLOR_0"])) * 255).astype(int)
c1 = np.round(np.array(base.read(at["COLOR_1"])) * 255).astype(int)
full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
for b in PIECES.values(): full &= ~(1 << b)
inside_shirt = np.stack(fields_shirt(), 1).max(1) <= -COVER_MARGIN
inside_trousers = np.stack(fields_trousers(), 1).max(1) <= -COVER_MARGIN
bodypart = np.where(np.isin(dom, ["LeftForeArm", "LeftHand"]), 14, np.where(np.isin(dom, ["RightForeArm", "RightHand"]), 15, 7))
full[inside_shirt] |= 1 << bodypart[inside_shirt]
full[inside_trousers & ~is_arm] |= 1 << 22
c0[:, 2], c0[:, 3], c1[:, 2], c1[:, 3] = full & 255, full >> 8 & 255, full >> 16 & 255, full >> 24 & 255
for acc, c in ((at["COLOR_0"], c0), (at["COLOR_1"], c1)):
    # only blue and alpha (the bits) are rewritten; red and green keep their raw values
    a_, n_, fmt, off, st = base._layout(acc)
    size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
    for k, r in enumerate(c):
        struct.pack_into("<2" + fmt, base.bin, off + k * st + 2 * size, int(r[2]) * scale, int(r[3]) * scale)
base.save(OUT_BODY)
# The body's dark base layer shows wherever it is no longer covered (a
# neckline cut lower than the donor's): list the bare triangles for
# skin_bands.py to paint as skin.
import json
hidden_v = (full & sum(1 << b for b in PIECES.values())) != 0
paint = [[list(map(float, BUV[v])) for v in t] for t in BI if not hidden_v[t].all()]
json.dump(paint, open(OUT_BODY + ".paint.json", "w"))
# ...texel by texel (OUT_BODY.paint.npy, for skin_bands.py): a forearm
# triangle runs ~5 cm, and painting whole triangles the sleeve's edge crosses
# showed skin under armour between the elbow plates and the gauntlets (the
# base layer there reads as an undersleeve). Painted: what lies outside both
# garments, or within PAINT_IN of an edge (so no dark rim shows at a cuff).
PAINT_IN = 0.006
cover = np.minimum(np.stack(fields_shirt(), 1).max(1),
                   np.where(is_arm, 1.0, np.stack(fields_trousers(), 1).max(1)))
S = 2048
mask = np.zeros((S, S), np.uint8)
for t in BI:
    if (cover[t] < -PAINT_IN).all(): continue
    uv = BUV[t] * S
    lo = np.floor(uv.min(0)).astype(int); hi = np.ceil(uv.max(0)).astype(int) + 1
    if (hi - lo).max() > S // 4: continue
    gx, gy = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
    q = np.stack([gx.ravel(), gy.ravel()], 1)
    a, b, c = uv
    den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(den) < 1e-9: continue
    l1 = ((b[1] - c[1]) * (q[:, 0] - c[0]) + (c[0] - b[0]) * (q[:, 1] - c[1])) / den
    l2 = ((c[1] - a[1]) * (q[:, 0] - c[0]) + (a[0] - c[0]) * (q[:, 1] - c[1])) / den
    l3 = 1 - l1 - l2
    ins = (l1 >= -0.05) & (l2 >= -0.05) & (l3 >= -0.05)
    f = l1 * cover[t[0]] + l2 * cover[t[1]] + l3 * cover[t[2]]
    sel = ins & (f > -PAINT_IN)
    xy = np.clip(q[sel].astype(int), 0, S - 1)
    mask[xy[:, 1], xy[:, 0]] = 255
np.save(OUT_BODY + ".paint.npy", mask)
# ...and what lies well inside them (OUT_BODY.inside.npy, for base_layer.py):
# under armour that shows only between the plates.
inside = np.zeros((S, S), np.uint8)
for t in BI:
    if (cover[t] > -PAINT_IN).any(): continue
    uv = BUV[t] * S
    lo = np.floor(uv.min(0)).astype(int); hi = np.ceil(uv.max(0)).astype(int) + 1
    if (hi - lo).max() > S // 4: continue
    gx, gy = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
    q = np.stack([gx.ravel(), gy.ravel()], 1)
    a, b, c = uv
    den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(den) < 1e-9: continue
    l1 = ((b[1] - c[1]) * (q[:, 0] - c[0]) + (c[0] - b[0]) * (q[:, 1] - c[1])) / den
    l2 = ((c[1] - a[1]) * (q[:, 0] - c[0]) + (a[0] - c[0]) * (q[:, 1] - c[1])) / den
    ins = (l1 >= 0) & (l2 >= 0) & (1 - l1 - l2 >= 0)
    xy = np.clip(q[ins].astype(int), 0, S - 1)
    inside[xy[:, 1], xy[:, 0]] = 255
np.save(OUT_BODY + ".inside.npy", inside)
print("body_clothes: body cover - shirt %d, trousers %d vertices -> %s" % (inside_shirt.sum(), (inside_trousers & ~is_arm).sum(), OUT_BODY))
