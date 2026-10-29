"""Makes a swappable head from another Meshy model of the same person-shape:
the character creator's face/hair presets.

The donor is an unrigged Meshy model generated from the base body's concept
with only the head changed (same pose, framing and clothes), so everything
below the head lines up with the base body. The donor is fitted onto the
base body (scale + offset from the torso, refined by a few rounds of
closest-point matching on the torso), then everything above the cut - a
little below the neck joint, overlapping the base neck - is kept as the
head. It is weighted neck -> Head across the neck, Head above, and written
as a skinned piece on the base skeleton (same joints and inverse binds), with
the donor's base-colour image.

The base body gets cover bit 6 (COLOR_0 blue, unused by the gear sets) on
every vertex above the cut, so the engine hides the base head while a head
preset is worn.

Usage: blender -b -P head_fit.py -- <base_body.glb> <donor model.glb> <out_head.glb> [<out_body.glb>]
(out_body: write the body's cover bit - once per body.)
"""
import json, math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from mathutils import Vector
from mathutils.kdtree import KDTree
from glbio import Glb, mat_inv

argv = sys.argv[sys.argv.index("--") + 1:]
BASE, DONOR, OUT = argv[:3]
OUT_BODY = argv[3] if len(argv) > 3 else None
HEAD_BIT = 6
CUT_BELOW_NECK = 0.02    # donor head reaches this far below the neck joint (metres)
HIDE_ABOVE_NECK = 0.0    # base body hidden from the neck joint up
NECK_RADIUS = 0.085      # below the head joint, the donor is kept only this close to the neck axis

base = Glb(BASE)
bp_prim = base.json["meshes"][0]["primitives"][0]
BP = np.array(base.read(bp_prim["attributes"]["POSITION"]))
skin = base.json["skins"][0]
jnames = [base.json["nodes"][i]["name"] for i in skin["joints"]]
IBM = base.read(skin["inverseBindMatrices"])
jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(jnames, IBM)}
neck_y, head_y = jpos["neck"][1], jpos["Head"][1]

donor = Glb(DONOR)
dp = donor.json["meshes"][0]["primitives"][0]
DP = np.array(donor.read(dp["attributes"]["POSITION"]))
DN = np.array(donor.read(dp["attributes"]["NORMAL"]))
DUV = donor.read(dp["attributes"]["TEXCOORD_0"])
DI = donor.read(dp["indices"])


# First guess from the crotch (the lowest point on the centre line - the legs
# stand apart): feet to crotch sets the scale. Total height doesn't (hair
# differs) and arm span doesn't (the donors' A-poses hold the arms differently).
def crotch(P):
    h = P[:, 1].max() - P[:, 1].min()
    return P[np.abs(P[:, 0] - P[:, 0].mean()) < 0.01 * h][:, 1].min()
by0 = BP[:, 1].min()
dy0 = DP[:, 1].min()
s = (crotch(BP) - by0) / (crotch(DP) - dy0)
D = (DP - [0, dy0, 0]) * s + [0, by0, 0]
D[:, 0] += BP[:, 0].mean() - D[:, 0].mean()
D[:, 2] += BP[:, 2].mean() - D[:, 2].mean()

# Similarity ICP on the torso and legs (everything below the neck, arms included:
# the poses match), using the body as the target.
kd = KDTree(len(BP))
for i, p in enumerate(BP): kd.insert(Vector(p), i)
kd.balance()
# Torso and legs only: below the neck and inside the arms.
cx = BP[:, 0].mean()
below = lambda P: P[(P[:, 1] < neck_y - 0.06) & (np.abs(P[:, 0] - cx) < 0.14)]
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
    err = np.sqrt(((src - dst) ** 2).sum(1)).mean()
    Rtot = R if it == 0 else R @ Rtot
print("head_fit: fit error %.1f mm after ICP" % (err * 1000))

# Keep the donor's faces above the cut.
cut = neck_y - CUT_BELOW_NECK
tris = [DI[i:i + 3] for i in range(0, len(DI), 3)]
# Below the head joint only the neck itself (a cylinder round the joints),
# not the tops of the shoulders that rise past the cut.
axis = jpos["neck"][[0, 2]]
def in_head(v):
    p = D[v]
    if p[1] <= cut: return False
    return p[1] >= head_y or np.linalg.norm(p[[0, 2]] - axis) < NECK_RADIUS
keep_t = [t for t in tris if all(in_head(v) for v in t)]
used = sorted({v for t in keep_t for v in t})
remap = {v: k for k, v in enumerate(used)}
P = D[used]; N = DN[used]; UV = [DUV[v] for v in used]
idx = [remap[v] for t in keep_t for v in t]
print("head_fit: head %d verts, %d tris (cut at %.3f m)" % (len(P), len(keep_t), cut))

# Weights: neck below the neck joint, blending to Head by the head joint.
J = []; Wt = []
ni, hi = jnames.index("neck"), jnames.index("Head")
for p in P:
    t = min(1.0, max(0.0, (p[1] - neck_y) / max(head_y - neck_y, 1e-4)))
    J.append((hi, ni, 0, 0)); Wt.append((t, 1 - t, 0.0, 0.0))

# The donor's base-colour image.
mat = donor.json["materials"][0]["pbrMetallicRoughness"]
img = donor.json["images"][donor.json["textures"][mat["baseColorTexture"]["index"]]["source"]]
bv = donor.json["bufferViews"][img["bufferView"]]
img_bytes = bytes(donor.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])

# Write the head: base skeleton (nodes + skin), one skinned primitive.
out = Glb.__new__(Glb)
J0 = base.json
out.json = {"asset": {"version": "2.0", "generator": "head_fit.py"}, "scene": 0,
            "scenes": [{"nodes": J0["scenes"][J0.get("scene", 0)]["nodes"]}],
            "nodes": json.loads(json.dumps(J0["nodes"])), "skins": [], "meshes": [], "accessors": [],
            "bufferViews": [], "buffers": [{"byteLength": 0}], "materials": [], "textures": [], "images": [],
            "samplers": [{}]}
out.bin = bytearray()


def add(data, comp, typ, count, target=None, minmax=None, normalized=False):
    while len(out.bin) % 4: out.bin.append(0)
    view = {"buffer": 0, "byteOffset": len(out.bin), "byteLength": len(data)}
    if target: view["target"] = target
    out.json["bufferViews"].append(view); out.bin += data
    acc = {"bufferView": len(out.json["bufferViews"]) - 1, "componentType": comp, "count": count, "type": typ}
    if normalized: acc["normalized"] = True
    if minmax: acc["min"], acc["max"] = minmax
    out.json["accessors"].append(acc)
    return len(out.json["accessors"]) - 1


flat = lambda rows, f: struct.pack("<%d%s" % (sum(len(r) for r in rows), f), *[x for r in rows for x in r])
pos_a = add(flat(P.tolist(), "f"), 5126, "VEC3", len(P), 34962, (P.min(0).tolist(), P.max(0).tolist()))
nrm = [(n / (np.linalg.norm(n) or 1)).tolist() for n in (N @ Rtot.T)]
nrm_a = add(flat(nrm, "f"), 5126, "VEC3", len(P), 34962)
uv_a = add(flat([list(u) for u in UV], "f"), 5126, "VEC2", len(P), 34962)
j_a = add(flat(J, "B"), 5121, "VEC4", len(P), 34962)
w_a = add(flat(Wt, "f"), 5126, "VEC4", len(P), 34962)
i_a = add(struct.pack("<%dI" % len(idx), *idx), 5125, "SCALAR", len(idx), 34963)
ibm_a = add(flat([list(m) for m in IBM], "f"), 5126, "MAT4", len(IBM))
while len(out.bin) % 4: out.bin.append(0)
out.json["bufferViews"].append({"buffer": 0, "byteOffset": len(out.bin), "byteLength": len(img_bytes)})
out.bin += img_bytes
out.json["images"].append({"bufferView": len(out.json["bufferViews"]) - 1, "mimeType": img.get("mimeType", "image/png")})
out.json["textures"].append({"source": 0, "sampler": 0})
out.json["materials"].append({"name": "head", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0},
                              "metallicFactor": 0.0, "roughnessFactor": 1.0}})
out.json["meshes"].append({"name": "head", "primitives": [{"attributes": {"POSITION": pos_a, "NORMAL": nrm_a,
                           "TEXCOORD_0": uv_a, "JOINTS_0": j_a, "WEIGHTS_0": w_a}, "indices": i_a, "material": 0}]})
out.json["skins"].append({"joints": skin["joints"], "inverseBindMatrices": ibm_a})
# The mesh node: whichever node held the base body's mesh.
for nd in out.json["nodes"]:
    if "mesh" in nd: nd["mesh"] = 0; nd["skin"] = 0
out.save(OUT)
print("head_fit: wrote", OUT, "%.1f MB" % (len(out.bin) / 1e6))

if OUT_BODY:
    # Cover bit: hide the base head (above the neck joint) while a preset is worn.
    at = bp_prim["attributes"]
    acc = base.json["accessors"][at["COLOR_0"]]
    bvw = base.json["bufferViews"][acc["bufferView"]]
    comp = {5121: ("B", 1, 255), 5123: ("H", 2, 65535)}[acc["componentType"]]
    stride = bvw.get("byteStride", comp[1] * 4)
    off = bvw.get("byteOffset", 0) + acc.get("byteOffset", 0)
    hidden = 0
    for i, p in enumerate(BP):
        if p[1] <= neck_y + HIDE_ABOVE_NECK: continue
        if p[1] < head_y and np.linalg.norm(p[[0, 2]] - axis) >= NECK_RADIUS: continue
        o = off + i * stride + 2 * comp[1]
        v = struct.unpack_from("<" + comp[0], base.bin, o)[0]
        byte = int(round(v * 255 / comp[2])) | (1 << HEAD_BIT)
        struct.pack_into("<" + comp[0], base.bin, o, int(round(byte * comp[2] / 255)))
        hidden += 1
    base.save(OUT_BODY)
    print("head_fit: body cover bit %d on %d vertices -> %s" % (HEAD_BIT, hidden, OUT_BODY))
