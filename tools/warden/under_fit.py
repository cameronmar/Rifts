"""Makes the underclothes set: what a character wears in any slot with no
armour (and everywhere in the character creator).

The donor is an unrigged Meshy model generated from a front render of the
base body wearing a linen shirt, trousers and shoes (same pose and framing).
It is fitted onto the base body like head_fit.py does (crotch scale + torso
and leg ICP), its head and hands dropped (the body supplies those), and the
rest cut into the armour slots' pieces - torso, forearm_l, forearm_r, legs,
boots (everything below the armour boots' top, so worn boots hide the
trouser cuffs) - split the way gear_fit.py splits armour. Each piece is
pushed just outside the body, weighted from the nearest body vertices and
written as a skinned piece on the base skeleton with the donor's textures.

The base body gets a cover bit per piece in the bits the armour sets leave
free (7, 14, 15, 22, 23), so the body under the clothes isn't drawn.

Textures: first shrink the donor's images next to it (system Python):
  python -c "from PIL import Image; [Image.open(d+'/tex_'+a+'.png').convert('RGB').resize((1024,1024)).save(d+'/'+b+'.jpg', quality=90) for a,b in (('base_color','color'),('normal','normal'))]"
Usage: blender -b -P under_fit.py -- <base_body.glb> <donor model.glb> <donor dir (color.jpg, normal.jpg)>
                                    <out models dir> <suffix, "" or "_f"> <out body.glb> <boots piece.glb>
"""
import io, json, math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from mathutils import Vector
from mathutils.kdtree import KDTree
from glbio import Glb, mat_inv

argv = sys.argv[sys.argv.index("--") + 1:]
BASE, DONOR, DONOR_DIR, OUT_DIR, SUFFIX, OUT_BODY, BOOTS = argv[:7]
PIECES = {"torso": ("TORSO", 7), "forearm_l": ("FOREARM_L", 14), "forearm_r": ("FOREARM_R", 15),
          "legs": ("LEG_L", 22), "boots": ("FOOT_R", 23)}
NECK_RADIUS = 0.085  # around the neck only the collar's lower edge is kept (as head_fit.py)
WRIST = 0.01         # sleeves end this far past the wrist joint; beyond is the donor's hand
GAP = 0.004          # clothes sit at least this far outside the skin (m)
COVER_DIST = 0.035   # body within this of a piece's cloth is hidden under it (m)

base = Glb(BASE)
bp = base.json["meshes"][0]["primitives"][0]
BP = np.array(base.read(bp["attributes"]["POSITION"]))
BN = np.array(base.read(bp["attributes"]["NORMAL"]))
BJ = np.array(base.read(bp["attributes"]["JOINTS_0"]), dtype=int)
BWt = np.array(base.read(bp["attributes"]["WEIGHTS_0"]))
skin = base.json["skins"][0]
jnames = [base.json["nodes"][i]["name"] for i in skin["joints"]]
IBM = base.read(skin["inverseBindMatrices"])
jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(jnames, IBM)}
neck_y, head_y = jpos["neck"][1], jpos["Head"][1]
neck_axis = jpos["neck"][[0, 2]]
dom = [jnames[BJ[i][int(np.argmax(BWt[i]))]] for i in range(len(BP))]
boots = Glb(BOOTS)
boot_top = np.array(boots.read(boots.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"]))[:, 1].max()
floor = BP[:, 1].min()

donor = Glb(DONOR)
dp = donor.json["meshes"][0]["primitives"][0]
DP = np.array(donor.read(dp["attributes"]["POSITION"]))
DN = np.array(donor.read(dp["attributes"]["NORMAL"]))
DUV = donor.read(dp["attributes"]["TEXCOORD_0"])
DI = donor.read(dp["indices"])


# --- Fit (as head_fit.py): crotch height sets the scale, then similarity ICP
# on the torso and legs.
def crotch(P):
    h = P[:, 1].max() - P[:, 1].min()
    return P[np.abs(P[:, 0] - P[:, 0].mean()) < 0.01 * h][:, 1].min()
s = (crotch(BP) - floor) / (crotch(DP) - DP[:, 1].min())
D = (DP - [0, DP[:, 1].min(), 0]) * s + [0, floor, 0]
D[:, 0] += BP[:, 0].mean() - D[:, 0].mean()
D[:, 2] += BP[:, 2].mean() - D[:, 2].mean()
kd = KDTree(len(BP))
for i, p in enumerate(BP): kd.insert(Vector(p), i)
kd.balance()
cx = BP[:, 0].mean()
below = lambda P: P[(P[:, 1] < neck_y - 0.06) & (np.abs(P[:, 0] - cx) < 0.14)]
Rtot = np.eye(3)
for it in range(25):
    src = below(D)[::3]
    dst = np.array([kd.find(Vector(p))[0] for p in src])
    mu_s, mu_d = src.mean(0), dst.mean(0)
    A, B = src - mu_s, dst - mu_d
    U, S, Vt = np.linalg.svd(B.T @ A)
    d = np.sign(np.linalg.det(U @ Vt))
    R = U @ np.diag([1, 1, d]) @ Vt
    sc = (S * [1, 1, d]).sum() / (A ** 2).sum()
    D = (D - mu_s) @ R.T * sc + mu_d
    Rtot = R @ Rtot
    err = np.sqrt(((src - dst) ** 2).sum(1)).mean()
print("under_fit: fit error %.1f mm after ICP" % (err * 1000))
DNr = DN @ Rtot.T

# --- Limbs: each donor holds its A-pose arms and legs at its own angles.
# Swing each limb about its root joint onto the body's - swing only (a sleeve
# is a tube, so twist about it is unconstrained): the direction from the root
# to the limb's middle is turned onto the body limb's, a few rounds - eased
# in over the first 10 cm so the cloth doesn't tear at the shoulder or hip.
from mathutils import Matrix, Quaternion
ARMS = {"l": ("LeftArm", "LeftForeArm", "LeftHand"), "r": ("RightArm", "RightForeArm", "RightHand")}
LEGS = {"l": ("LeftUpLeg", "LeftLeg", "LeftFoot"), "r": ("RightUpLeg", "RightLeg", "RightFoot")}
fdir = {side: (jpos[hd] - jpos[fa]) / np.linalg.norm(jpos[hd] - jpos[fa]) for side, (ua, fa, hd) in ARMS.items()}
crotch_y = crotch(BP)


def swing(name, root, joints, end, sel, soft=None):
    piv = jpos[root]
    adir = (jpos[end] - piv) / np.linalg.norm(jpos[end] - piv)
    L = float((jpos[end] - piv) @ adir)
    mid = lambda P: P[((P - piv) @ adir > 0.08) & ((P - piv) @ adir < L)].mean(0) - piv
    tgt = mid(BP[[i for i in range(len(BP)) if dom[i] in joints]]); tgt /= np.linalg.norm(tgt)
    sel = sel[(D[sel] - piv) @ adir > 0]
    R = np.eye(3)
    for it in range(4):
        cur = mid((D[sel] - piv) @ R.T + piv); cur /= np.linalg.norm(cur)
        ax = np.cross(cur, tgt); sn = np.linalg.norm(ax)
        if sn < 1e-6: break
        ax /= sn; th = math.atan2(sn, float(cur @ tgt))
        Kx = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
        R = (np.eye(3) + math.sin(th) * Kx + (1 - math.cos(th)) * Kx @ Kx) @ R
    q = Matrix(R.tolist()).to_quaternion()
    for i in sel:
        t = float((D[i] - piv) @ adir)
        w = min(1.0, max(0.0, t / 0.10)); w = w * w * (3 - 2 * w)
        if soft is not None: w *= soft[i]
        Rw = np.array(Quaternion().slerp(q, w).to_matrix())
        D[i] = (D[i] - piv) @ Rw.T + piv
        DNr[i] = DNr[i] @ Rw.T
    print("under_fit: %s swung %.1f deg (%d verts)" % (name, math.degrees(q.angle), len(sel)))


# An arm is what lies within 10 cm of the donor's arm axis - found from the
# body's arm axis, re-aimed a few rounds at the middle of what it catches (a
# sideways cut would take in wide hips, flanks and feet).
for side, (ua, fa, hd) in ARMS.items():
    piv = jpos[ua]
    L = float(np.linalg.norm(jpos[hd] - piv))
    ax = (jpos[hd] - piv) / L
    for it in range(4):
        t = (D - piv) @ ax
        rad = np.linalg.norm((D - piv) - np.outer(t, ax), axis=1)
        sel = np.where((t > -0.02) & (t < L + 0.15) & (rad < 0.10))[0]
        m = D[sel][(t[sel] > 0.08)].mean(0) - piv
        ax = m / np.linalg.norm(m)
    # Fully swung within 10 cm of the axis, easing out by 15 cm (a hard edge
    # tears the cloth there into flaps).
    wide = np.where((t > -0.02) & (t < L + 0.15) & (rad < 0.15))[0]
    soft = {i: min(1.0, max(0.0, (0.15 - rad[i]) / 0.05)) for i in wide}
    swing("arm " + side, ua, (ua, fa, hd), hd, wide, soft)
for side, (ul, ll, ft) in LEGS.items():
    sgn = np.sign(jpos[ul][0] - cx)
    swing("leg " + side, ul, (ul, ll), ft, np.where(((D[:, 0] - cx) * sgn > 0) & ((D[:, 0] - cx) * sgn < abs(jpos[ul][0] - cx) + 0.12)
                   & (D[:, 1] < crotch_y + 0.02))[0])   # (not the hands hanging beside the thighs)


# --- Which piece each vertex belongs to (None = head/hands, dropped; the body
# supplies those). Used for the donor and, for cover bits, the body.
hip_split = crotch_y + 0.10
def piece_for(p, j):
    if j in ("Head", "head_end", "headfront"): return None
    if any(f in j for f in ("Thumb", "Index", "Middle", "Ring", "Pinky")): return None   # the body's own fingers
    if p[1] > neck_y and (p[1] >= head_y or np.linalg.norm(p[[0, 2]] - neck_axis) < NECK_RADIUS): return None
    for side, (ua, fa, hd) in ARMS.items():
        if j in (fa, hd):
            return None if (p - jpos[hd]) @ fdir[side] > WRIST else "forearm_" + side
    if j in ("LeftArm", "RightArm", "LeftShoulder", "RightShoulder", "Spine", "Spine01", "Spine02", "neck"): return "torso"
    if p[1] < boot_top: return "boots"
    # The hips are shared: the shirt hem belongs to the shirt, below it trousers.
    if j == "Hips": return "legs" if p[1] < hip_split else "torso"
    return "legs"


near = [kd.find(Vector(p)) for p in D]
dpiece = [piece_for(p, dom[n[1]]) for p, n in zip(D, near)]
# Around the neck the shirt's collar is kept - linen texels (pale, unsaturated),
# not the donor's skin.
import bpy
img = bpy.data.images.load(os.path.join(DONOR_DIR, "color.jpg"))
iw, ih = img.size
px = np.empty(iw * ih * 4, dtype=np.float32); img.pixels.foreach_get(px); px = px.reshape(ih, iw, 4)
def linen(v):
    u, w = DUV[v]
    c = px[min(ih - 1, max(0, int((1 - w) * ih))), min(iw - 1, max(0, int(u * iw)))][:3]
    mx, mn = c.max(), c.min()
    return mx > 0.55 and (mx - mn) / mx < 0.2
neck_z = jpos["neck"][2]
collar = 0
for i, (p, n) in enumerate(zip(D, near)):
    # Behind the neck the collar sits in shadow and takes on the neck's tint
    # (neither reads as linen), and the body there follows the head: the
    # whole collar is kept, and under_clean.py repaints its pink as linen.
    back = p[2] < neck_z - 0.01 and p[1] < neck_y + 0.08
    if dpiece[i] is None and p[1] < head_y and np.linalg.norm(p - jpos["neck"]) < 0.2 \
            and dom[n[1]] not in ("LeftHand", "RightHand") \
            and (back or (dom[n[1]] not in ("Head", "head_end", "headfront") and linen(i))):
        dpiece[i] = "torso"; collar += 1
print("under_fit: %d collar vertices kept" % collar)
# At the cuffs only linen: the donor's skin past its sleeve ends is dropped.
cuff = 0
for i, p in enumerate(D):
    piece = dpiece[i]
    if piece in ("forearm_l", "forearm_r"):
        hd = ARMS[piece[-1]][2]
        if (p - jpos[hd]) @ fdir[piece[-1]] > -0.04 and not linen(i):
            dpiece[i] = None; cuff += 1
print("under_fit: %d skin vertices dropped at the cuffs" % cuff)
# Triangles go whole to their vertices' majority piece, so neighbouring pieces
# share their edge vertices and meet without gaps.
tris = [DI[i:i + 3] for i in range(0, len(DI), 3)]
tpiece = []
for t in tris:
    nn = [dpiece[v] for v in t if dpiece[v]]
    tpiece.append(max(set(nn), key=nn.count) if len(nn) >= 2 else None)
# Shirt hem and belt cord hanging below the hip split belong to the shirt (the
# trousers follow the feet - a cord tail there stretched after the back foot):
# linen-coloured triangles, and anything hanging loose off the body.
def shirtish(v):
    u, w = DUV[v]
    c = px[min(ih - 1, max(0, int((1 - w) * ih))), min(iw - 1, max(0, int(u * iw)))][:3]
    mx, mn = c.max(), c.min()
    return mx > 0.5 and (mx - mn) / mx < 0.25
moved = 0
for k, t in enumerate(tris):
    if tpiece[k] == "legs" and D[list(t), 1].min() > crotch_y - 0.2 and (
            all(shirtish(v) for v in t) or all(near[v][2] > 0.025 for v in t)):
        tpiece[k] = "torso"; moved += 1
print("under_fit: %d hem and cord triangles moved to the shirt" % moved)
# The donor has a few junk triangles spanning ankle to head; their far corner
# finds no joint of the piece to follow - a thin line across the body.
junk = 0
for k, t in enumerate(tris):
    if tpiece[k] and max(np.linalg.norm(D[t[a]] - D[t[b]]) for a, b in ((0, 1), (1, 2), (2, 0))) > 0.25:
        tpiece[k] = None; junk += 1
print("under_fit: %d junk triangles dropped" % junk)
live = sorted({v for t, tp in zip(tris, tpiece) if tp for v in t})

# --- Push the cloth outside the skin; weights come from the nearest body vertices.
P = D.copy()
for i in live:
    p = D[i]
    best = kd.find_n(Vector(p), 4)
    q = np.mean([BP[b[1]] for b in best], 0); n = np.mean([BN[b[1]] for b in best], 0)
    n /= np.linalg.norm(n) or 1
    out = np.dot(p - q, n)
    if out < GAP: P[i] = p + n * (GAP - out)
# Each piece follows only its own joints: cloth hanging loose (the belt cord's
# tail beside the hand, the shirt hem over the thighs) would otherwise take
# the weights of whatever body part hangs nearest in the A-pose and stretch
# after it.
SIDE = lambda s: ("%sArm" % s, "%sForeArm" % s, "%sHand" % s)
FOLLOW = {"torso": {"Hips", "Spine", "Spine01", "Spine02", "neck", "LeftShoulder", "RightShoulder",
                    "LeftArm", "RightArm", "LeftUpLeg", "RightUpLeg"},
          "forearm_l": set(SIDE("Left")), "forearm_r": set(SIDE("Right")),
          "legs": {"Hips", "LeftUpLeg", "LeftLeg", "LeftFoot", "RightUpLeg", "RightLeg", "RightFoot"},
          "boots": {"LeftLeg", "LeftFoot", "LeftToeBase", "RightLeg", "RightFoot", "RightToeBase"}}
# A vertex pieces share follows all their joints (so they meet at the seams),
# except where the donor's hanging hand is welded to the hem and cord (well
# below the elbows): there each piece's copy follows its own, so the sleeve and
# the hem part rather than stretch a triangle between hand and hips.
# (by position: a corner split across a UV seam is one corner)
ORIG = {}   # sliver corner copies (below) -> the vertex each copies
corner = lambda v: tuple(np.round(DP[ORIG.get(v, v)], 5))
vpieces = {}
for t, tp in zip(tris, tpiece):
    if tp:
        for v in t: vpieces.setdefault(corner(v), set()).add(tp)
elbow_y = min(jpos["LeftForeArm"][1], jpos["RightForeArm"][1])
_wcache = {}
def skin_weights(v, piece):
    p, pcs = P[v], vpieces.get(corner(v), {piece})
    if p[1] < elbow_y - 0.1 and "torso" in pcs and pcs & {"forearm_l", "forearm_r"}: pcs = {piece}
    key = (corner(v), tuple(sorted(pcs)))
    if key not in _wcache: _wcache[key] = _skin(p, pcs)
    return _wcache[key]


def _skin(p, pcs):
    follow = set().union(*(FOLLOW[pc] for pc in pcs))
    if pcs == {"torso"}:   # the upper arms only near them (not the hem by the hands)
        for side, (ua, fa, hd) in ARMS.items():
            seg = jpos[fa] - jpos[ua]
            t_ = min(1.0, max(0.0, float((p - jpos[ua]) @ seg / (seg @ seg))))
            if np.linalg.norm(p - jpos[ua] - t_ * seg) > 0.12: follow = follow - {ua}
    ok = {jnames.index(n) for n in follow}
    acc = {}
    for nn in (6, 24, 96):   # widen the search until some allowed joint is found
        for co, b, dist in kd.find_n(Vector(p), nn):
            w = 1.0 / max(dist, 0.004) ** 2
            for jj, ww in zip(BJ[b], BWt[b]):
                if ww > 0 and jj in ok: acc[jj] = acc.get(jj, 0) + w * ww
        if acc: break
    top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
    tot = sum(v for _, v in top)
    j4, w4 = [0] * 4, [0.0] * 4
    for k, (jj, v) in enumerate(top): j4[k] = int(jj); w4[k] = v / tot
    return j4, w4


# --- Textures, shared by every piece (identical bytes -> one GPU texture):
# color.jpg and normal.jpg in the donor dir, shrunk from Meshy's PNGs first
# (Blender's Python has no PIL - see the usage line).
color_img = open(os.path.join(DONOR_DIR, "color.jpg"), "rb").read()
normal_img = open(os.path.join(DONOR_DIR, "normal.jpg"), "rb").read()

flat = lambda rows, f: struct.pack("<%d%s" % (sum(len(r) for r in rows), f), *[x for r in rows for x in r])
# Smooth normals from the final (fitted, pushed-out) shape - the donor's own no
# longer match it - welded across UV seams so seams don't shade as creases.
Ia = np.array(DI).reshape(-1, 3)
fn = np.cross(P[Ia[:, 1]] - P[Ia[:, 0]], P[Ia[:, 2]] - P[Ia[:, 0]])
weld = {}
wid = np.array([weld.setdefault(tuple(np.round(q, 5)), len(weld)) for q in DP])
acc = np.zeros((len(weld), 3))
for c in range(3): np.add.at(acc, wid[Ia[:, c]], fn)
SN = acc[wid]
SN /= np.linalg.norm(SN, axis=1, keepdims=True) + 1e-12
# --- Slivers: Meshy's UVs include triangles too thin to hold a texel of their
# own; once the texture is padded (pad_textures.py drops island rims) they
# sample a neighbouring island - white specks and lines on the trousers. Such
# a triangle takes the UV of one solid texel of the nearest triangle that has
# one (its corners get their own copies, so its neighbours keep their UVs).
TEX = iw
cov = np.zeros((TEX, TEX), bool)
tsamp = []
for t in tris:
    uv = np.array([DUV[v] for v in t]) * TEX
    n = int(np.ceil(max(np.linalg.norm(uv[a] - uv[b]) for a, b in ((0, 1), (1, 2), (2, 0))) * 2)) + 1
    gi, gj = np.mgrid[0:n + 1, 0:n + 1]; k = gi + gj <= n
    pts = np.clip((np.stack([gi[k], gj[k], n - gi[k] - gj[k]], 1) / n @ uv).astype(int), 0, TEX - 1)
    cov[pts[:, 1], pts[:, 0]] = True
    tsamp.append(pts)
solid = cov.copy()
for dy in (-1, 0, 1):
    for dx in (-1, 0, 1): solid &= np.roll(np.roll(cov, dy, 0), dx, 1)
DUV = [list(u) for u in DUV]
P, SN = list(P), list(SN)
slivers = 0
for name in PIECES:
    good = [(k, pts[solid[pts[:, 1], pts[:, 0]]][0]) for k, (tp, pts) in enumerate(zip(tpiece, tsamp))
            if tp == name and solid[pts[:, 1], pts[:, 0]].any()]
    gkd = KDTree(len(good))
    for g, (k, _) in enumerate(good): gkd.insert(Vector(np.mean([P[v] for v in tris[k]], 0)), g)
    gkd.balance()
    for k, (tp, pts) in enumerate(zip(tpiece, tsamp)):
        if tp != name or solid[pts[:, 1], pts[:, 0]].any(): continue
        px_ = good[gkd.find(Vector(np.mean([P[v] for v in tris[k]], 0)))[1]][1]
        nt = []
        for v in tris[k]:
            P.append(P[v]); SN.append(SN[v])
            DUV.append([(px_[0] + 0.5) / TEX, (px_[1] + 0.5) / TEX]); nt.append(len(P) - 1); ORIG[len(P) - 1] = v
        tris[k] = nt; slivers += 1
P, SN = np.array(P), np.array(SN)
print("under_fit: %d sliver triangles given a solid texel" % slivers)
manifest = {"character": "under", "set": "under", "pieces": {}}
for name, (slot, bit) in PIECES.items():
    keep = [t for t, tp in zip(tris, tpiece) if tp == name]
    used = sorted({v for t in keep for v in t})
    remap = {v: k for k, v in enumerate(used)}
    idx = [remap[v] for t in keep for v in t]
    out = Glb.__new__(Glb)
    J0 = base.json
    out.json = {"asset": {"version": "2.0", "generator": "under_fit.py"}, "scene": 0,
                "scenes": [{"nodes": J0["scenes"][J0.get("scene", 0)]["nodes"]}],
                "nodes": json.loads(json.dumps(J0["nodes"])), "skins": [], "meshes": [], "accessors": [],
                "bufferViews": [], "buffers": [{"byteLength": 0}], "materials": [], "textures": [], "images": [],
                "samplers": [{}]}
    out.bin = bytearray()

    def add(data, comp, typ, count, target=None, minmax=None):
        while len(out.bin) % 4: out.bin.append(0)
        view = {"buffer": 0, "byteOffset": len(out.bin), "byteLength": len(data)}
        if target: view["target"] = target
        out.json["bufferViews"].append(view); out.bin += data
        acc = {"bufferView": len(out.json["bufferViews"]) - 1, "componentType": comp, "count": count, "type": typ}
        if minmax: acc["min"], acc["max"] = minmax
        out.json["accessors"].append(acc)
        return len(out.json["accessors"]) - 1

    def add_image(data):
        while len(out.bin) % 4: out.bin.append(0)
        out.json["bufferViews"].append({"buffer": 0, "byteOffset": len(out.bin), "byteLength": len(data)})
        out.bin += data
        out.json["images"].append({"bufferView": len(out.json["bufferViews"]) - 1, "mimeType": "image/jpeg"})
        out.json["textures"].append({"source": len(out.json["images"]) - 1, "sampler": 0})
        return len(out.json["textures"]) - 1

    pp = P[used]
    jw = [skin_weights(v, name) for v in used]
    nn = SN[used].tolist()
    attrs = {"POSITION": add(flat(pp.tolist(), "f"), 5126, "VEC3", len(used), 34962, (pp.min(0).tolist(), pp.max(0).tolist())),
             "NORMAL": add(flat(nn, "f"), 5126, "VEC3", len(used), 34962),
             "TEXCOORD_0": add(flat([list(DUV[v]) for v in used], "f"), 5126, "VEC2", len(used), 34962),
             "JOINTS_0": add(flat([j for j, w in jw], "B"), 5121, "VEC4", len(used), 34962),
             "WEIGHTS_0": add(flat([w for j, w in jw], "f"), 5126, "VEC4", len(used), 34962)}
    i_a = add(struct.pack("<%dI" % len(idx), *idx), 5125, "SCALAR", len(idx), 34963)
    ibm_a = add(flat([list(m) for m in IBM], "f"), 5126, "MAT4", len(IBM))
    ct, nt = add_image(color_img), add_image(normal_img)
    out.json["materials"].append({"name": "under", "pbrMetallicRoughness": {"baseColorTexture": {"index": ct},
                                  "metallicFactor": 0.0, "roughnessFactor": 1.0}, "normalTexture": {"index": nt}})
    out.json["meshes"].append({"name": name, "primitives": [{"attributes": attrs, "indices": i_a, "material": 0}]})
    out.json["skins"].append({"joints": skin["joints"], "inverseBindMatrices": ibm_a})
    for nd in out.json["nodes"]:
        if "mesh" in nd: nd["mesh"] = 0; nd["skin"] = 0
    fname = "under_%s%s.glb" % (name, SUFFIX)
    out.save(os.path.join(OUT_DIR, fname))
    manifest["pieces"][name] = {"file": fname, "slot": slot, "coverBit": bit, "vertices": len(used), "triangles": len(keep)}
    print("under_fit: %-9s %5d verts %5d tris -> %s" % (name, len(used), len(keep), fname))
json.dump(manifest, open(os.path.join(OUT_DIR, "under_gear%s.json" % SUFFIX), "w"), indent=1)
# For under_clean.py: the UVs of the lower trousers and shoes (below the crotch -
# above it the legs piece also holds the shirt hem) and of the shirt.
uvt = lambda t: [list(DUV[v]) for v in t]
clean = {"trousers": [uvt(t) for t, tp in zip(tris, tpiece) if tp in ("legs", "boots") and P[list(t), 1].mean() < crotch_y - 0.03],
         "shirt": [uvt(t) for t, tp in zip(tris, tpiece) if tp in ("torso", "forearm_l", "forearm_r")],
         # the shirt away from the laced neckline (whose cords are meant to be dark)
         "plain_shirt": [uvt(t) for t, tp in zip(tris, tpiece) if tp in ("torso", "forearm_l", "forearm_r")
                         and np.linalg.norm(P[list(t)].mean(0) - (jpos["neck"] + np.array([0, -0.08, 0.06]))) > 0.11]}
json.dump(clean, open(os.path.join(OUT_DIR, "under_clean%s.json" % SUFFIX), "w"))

# --- Cover bits on the body: a body vertex is hidden by a piece when that
# piece's cloth lies just outside it (and it isn't head or hand).
pkd = {}
for name in PIECES:
    ids = sorted({v for t, tp in zip(tris, tpiece) if tp == name for v in t})
    t = KDTree(len(ids))
    for k, i in enumerate(ids): t.insert(Vector(P[i]), k)
    t.balance(); pkd[name] = t
layout = {}
for attr in ("COLOR_0", "COLOR_1"):
    a, n, fmt, off, st = base._layout(bp["attributes"][attr])
    assert n == 4 and fmt in ("B", "H") and a.get("normalized"), attr
    layout[attr] = (fmt, off, st, (1, 255) if fmt == "B" else (2, 65535))
channel = {0: ("COLOR_0", 2), 1: ("COLOR_0", 3), 2: ("COLOR_1", 2), 3: ("COLOR_1", 3)}
# A sleeve hides the arm only as far as its cloth reaches (4 cm
# short of the cuff): past it the wrist shows, rather than a gap to the hand.
cuff_end = {}
for name in ("forearm_l", "forearm_r"):
    hd = ARMS[name[-1]][2]
    f, fa = fdir[name[-1]], jpos[ARMS[name[-1]][1]]
    ends = []
    for t, tp in zip(tris, tpiece):
        if tp != name: continue
        q = P[list(t)]; c = q.mean(0)
        n = np.cross(q[1] - q[0], q[2] - q[0])
        out = (c - fa) - ((c - fa) @ f) * f
        # Only cloth facing out of the arm shows (a cuff's turned-in lining is culled).
        if n @ out > 0: ends.append((c - jpos[hd]) @ f)
    cuff_end[name] = max(ends, default=-1.0) - 0.04
def hidden_by(p, j):
    name = piece_for(p, j)
    if name in cuff_end and (p - jpos[ARMS[name[-1]][2]]) @ fdir[name[-1]] > cuff_end[name]: return None
    # The back of the neck follows the head, so it isn't torso - but the
    # collar lies over it there, and the skin would show through the cloth.
    if name is None and j not in ("LeftHand", "RightHand") and p[1] < neck_y + 0.04 \
            and p[2] < neck_z - 0.01 and pkd["torso"].find(Vector(p))[2] < 0.02:
        return "torso"
    return name
counts = {}
for i, p in enumerate(BP):
    name = hidden_by(p, dom[i])
    for other, (slot, bit) in PIECES.items():
        attr, ch = channel[bit // 8]
        fmt, off, st, (size, top) = layout[attr]
        o = off + i * st + ch * size
        v = struct.unpack_from("<" + fmt, base.bin, o)[0]
        byte = int(round(v * 255 / top)) & ~(1 << (bit % 8))   # a rerun starts clean
        if other == name:
            byte |= 1 << (bit % 8)
            counts[name] = counts.get(name, 0) + 1
        struct.pack_into("<" + fmt, base.bin, o, int(round(byte * top / 255)))
base.save(OUT_BODY)
# Where the body still shows - hands and neck - its dark base layer reaches past
# the shirt's cuffs and collar; list those triangles' UVs so skin_bands.py can
# paint the base layer there as skin.
BUV = base.read(bp["attributes"]["TEXCOORD_0"])
BI = base.read(bp["indices"])
bare = lambda i: hidden_by(BP[i], dom[i]) is None and BP[i][1] < head_y
paint = [[list(BUV[v]) for v in BI[k:k + 3]] for k in range(0, len(BI), 3) if any(bare(v) for v in BI[k:k + 3])]
json.dump(paint, open(OUT_BODY + ".paint.json", "w"))
print("under_fit: %d bare triangles listed for skin_bands.py" % len(paint))
print("under_fit: body cover", counts, "->", OUT_BODY)
