"""Refits every gear set made for one body onto another body with the same
joint names (the male Warden's sets onto the female body), and writes the
second body's cover masks for them.

Each gear vertex follows the joints it is weighted to: its offset from the
joint is turned by the swing that takes the source bone's direction onto
the target's and scaled by the bodies' size ratio, then laid at the target
joint. (Not a bind-matrix swap: the two Meshy rigs roll their bones
differently, which would twist every piece around its bones.) Then
anything still under the target's skin is pushed out along the skin's
normal, the push smoothed over the piece so plates bend instead of
crumpling. Hands are left alone - a gloved hand hides the bare one.

The pieces keep their geometry, UVs, cloth weights and skin weights; their
images are dropped (the engine borrows the source piece's textures), so a
refitted set costs a tenth of the original's space.

Cover masks (which body vertices each worn piece hides) go into the target
body as gear_fit.py / add_cover_set.py lay them out: set 1 in COLOR_0 blue,
2 in COLOR_0 alpha, 3 in COLOR_1 blue, 4 in COLOR_1 alpha, as normalized
bytes. The right hand's weapon socket is moved the same way as the gloves,
so weapons still sit in the gloved fist.

Usage: blender -b -P refit_gear.py -- <source_body.glb> <target_body.glb> <assets/models/game dir>
        <out_body.glb> <out_sockets.json> <suffix> <set_manifest.json>...
Pieces are written next to the originals as <file stem><suffix>.glb, with
manifests <set>_gear<suffix>.json.
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb, mat_inv, mat_mul
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, DST, MODELS, OUT_BODY, OUT_SOCKETS, SUFFIX = argv[:6]
MANIFESTS = argv[6:]
MARGIN = 0.006          # gear sits at least this far outside the skin (metres)
PUSH_DEPTH = 0.08       # deeper than this inside is another body part, not a poke-through
SMOOTH_PASSES = 8
HANDS = {"LeftHand", "RightHand"}
PRIMARY_CHILD = {"Hips": "Spine02", "Spine": "neck", "Head": "head_end"}


def skin_frames(g):
    """Joint name -> (bind world matrix (column-major), parent name)."""
    J = g.json
    skin = J["skins"][0]
    ibm = g.read(skin["inverseBindMatrices"])
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    parent = {}
    for k, nd in enumerate(J["nodes"]):
        for c in nd.get("children", []): parent[J["nodes"][c].get("name")] = nd.get("name")
    return names, {n: mat_inv(list(m)) for n, m in zip(names, ibm)}, parent, {n: list(m) for n, m in zip(names, ibm)}


src_g, dst_g = Glb(SRC), Glb(DST)
names, Wsrc, parent, _ = skin_frames(src_g)
dnames, Wdst, _, IBMdst = skin_frames(dst_g)
assert set(names) <= set(dnames), set(names) - set(dnames)
pos_of = lambda W, n: Vector(W[n][12:15])
children = {}
for n in names:
    if parent.get(n) in names: children.setdefault(parent[n], []).append(n)


def bone_dir(W, n):
    kids = children.get(n, [])
    c = PRIMARY_CHILD.get(n) if PRIMARY_CHILD.get(n) in kids else (kids[0] if len(kids) == 1 else None)
    return (pos_of(W, c) - pos_of(W, n)) if c else None


# Swing per joint (leaves take their parent's), and one girth scale for all.
swing = {}
def depth(n):
    d = 0
    while parent.get(n) in names: n = parent[n]; d += 1
    return d
for n in sorted(names, key=depth):
    a, b = bone_dir(Wsrc, n), bone_dir(Wdst, n)
    if a is not None and a.length > 1e-6 and b.length > 1e-6:
        swing[n] = a.normalized().rotation_difference(b.normalized()).to_matrix()
    else:
        swing[n] = swing.get(parent.get(n), Matrix.Identity(3))
up = 1   # glTF is Y-up
scale = (pos_of(Wdst, "head_end")[up] - min(pos_of(Wdst, n)[up] for n in names)) / \
        (pos_of(Wsrc, "head_end")[up] - min(pos_of(Wsrc, n)[up] for n in names))
print("refit: girth scale %.3f" % scale)


def move(p, n):
    return pos_of(Wdst, n) + scale * (swing[n] @ (Vector(p) - pos_of(Wsrc, n)))


# Target body surface (rest pose) for pushing gear out and measuring cover.
dprim = dst_g.json["meshes"][0]["primitives"][0]
BP = [Vector(p) for p in dst_g.read(dprim["attributes"]["POSITION"])]
BN = [Vector(n).normalized() for n in dst_g.read(dprim["attributes"]["NORMAL"])]
bidx = dst_g.read(dprim["indices"])
BF = [bidx[i:i + 3] for i in range(0, len(bidx), 3)]
body_bvh = BVHTree.FromPolygons(BP, BF)
bj = dst_g.read(dprim["attributes"]["JOINTS_0"]); bw = dst_g.read(dprim["attributes"]["WEIGHTS_0"])
body_dom = [dnames[j[max(range(4), key=lambda k: w[k])]] for j, w in zip(bj, bw)]


def strip_images(g):
    """Drops every image/texture/sampler and the bytes behind them."""
    J = g.json
    for m in J.get("materials", []):
        for k in ("normalTexture", "occlusionTexture", "emissiveTexture"): m.pop(k, None)
        pbr = m.get("pbrMetallicRoughness", {})
        pbr.pop("baseColorTexture", None); pbr.pop("metallicRoughnessTexture", None)
    used = sorted({a["bufferView"] for a in J["accessors"] if "bufferView" in a})
    new_bin, vmap, views = bytearray(), {}, []
    for old in used:
        bv = dict(J["bufferViews"][old])
        data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
        while len(new_bin) % 4: new_bin += b"\0"
        bv["byteOffset"] = len(new_bin); new_bin += data
        vmap[old] = len(views); views.append(bv)
    for a in J["accessors"]:
        if "bufferView" in a: a["bufferView"] = vmap[a["bufferView"]]
    for k in ("images", "textures", "samplers"): J.pop(k, None)
    J["bufferViews"] = views
    g.bin = new_bin


def refit_piece(path_in, path_out):
    g = Glb(path_in)
    J = g.json
    prim = J["meshes"][0]["primitives"][0]
    at = prim["attributes"]
    gnames = [J["nodes"][i]["name"] for i in J["skins"][0]["joints"]]
    P = g.read(at["POSITION"]); N = g.read(at["NORMAL"])
    JJ = g.read(at["JOINTS_0"]); WW = g.read(at["WEIGHTS_0"])
    newP, newN, dom = [], [], []
    for p, nrm, j, w in zip(P, N, JJ, WW):
        acc, nacc, tot = Vector(), Vector(), 0.0
        for k in range(4):
            if w[k] <= 0: continue
            n = gnames[j[k]]
            acc += w[k] * move(p, n); nacc += w[k] * (swing[n] @ Vector(nrm)); tot += w[k]
        newP.append(acc / tot if tot else Vector(p))
        newN.append(nacc.normalized() if nacc.length else Vector(nrm))
        dom.append(gnames[j[max(range(4), key=lambda k: w[k])]])
    # Push out of the skin, smoothed across the piece.
    need = []
    for i, p in enumerate(newP):
        if dom[i] in HANDS: need.append(None); continue
        loc, nrm, _, dist = body_bvh.find_nearest(p, PUSH_DEPTH + MARGIN)
        if loc is None: need.append(None); continue
        d = (p - loc).dot(nrm)
        need.append((nrm, MARGIN - d) if -PUSH_DEPTH < d < MARGIN else None)
    idx = g.read(prim["indices"])
    nbr = [set() for _ in newP]
    for t in range(0, len(idx), 3):
        a, b, c = idx[t:t + 3]
        nbr[a] |= {b, c}; nbr[b] |= {a, c}; nbr[c] |= {a, b}
    disp = [x[0] * x[1] if x else Vector() for x in need]
    for _ in range(SMOOTH_PASSES):
        disp = [(disp[i] + sum((disp[k] for k in nbr[i]), Vector()) / len(nbr[i])) * 0.5 if nbr[i] and dom[i] not in HANDS
                else disp[i] for i in range(len(disp))]
        for i, x in enumerate(need):   # never less than the poke-through needs
            if x:
                short = x[1] - disp[i].dot(x[0])
                if short > 0: disp[i] = disp[i] + x[0] * short
    pushed = sum(1 for x in need if x)
    newP = [p + d for p, d in zip(newP, disp)]
    g.write(at["POSITION"], [tuple(p) for p in newP])
    g.write(at["NORMAL"], [tuple(n) for n in newN])
    ibm_acc = J["skins"][0]["inverseBindMatrices"]
    g.write(ibm_acc, [tuple(IBMdst[n]) for n in gnames])
    strip_images(g)
    g.save(path_out)
    print("refit: %s  %d verts, %d pushed out, max push %.1f cm" %
          (os.path.basename(path_out), len(newP), pushed, 100 * max((d.length for d in disp), default=0)))
    return newP, [idx[t:t + 3] for t in range(0, len(idx), 3)]


# Every set: refit its pieces, then mark which body vertices each covers.
COVER_CHANNEL = {0: ("COLOR_0", 2), 8: ("COLOR_0", 3), 16: ("COLOR_1", 2), 24: ("COLOR_1", 3)}
masks = {("COLOR_0", 2): [0] * len(BP), ("COLOR_0", 3): [0] * len(BP),
         ("COLOR_1", 2): [0] * len(BP), ("COLOR_1", 3): [0] * len(BP)}
for mpath in MANIFESTS:
    man = json.load(open(mpath))
    out_man = dict(man); out_man["pieces"] = {}
    for name, p in man["pieces"].items():
        stem, ext = os.path.splitext(p["file"])
        out_file = stem + SUFFIX + ext
        verts, faces = refit_piece(os.path.join(MODELS, p["file"]), os.path.join(MODELS, out_file))
        out_man["pieces"][name] = dict(p, file=out_file, source=p["file"])
        base = p["coverBit"] // 8 * 8
        chan, bit = COVER_CHANNEL[base], p["coverBit"] - base
        bvh = BVHTree.FromPolygons(verts, faces)
        hit = 0
        # Gloves hide the whole bare hand and boots the whole foot (their
        # fingers and soles never line up exactly with the body's).
        whole = {"forearm_l": ("LeftHand",), "forearm_r": ("RightHand",),
                 "boots": ("LeftFoot", "LeftToeBase", "RightFoot", "RightToeBase")}.get(name, ())
        for i in range(len(BP)):
            if body_dom[i] in whole or bvh.ray_cast(BP[i] + BN[i] * 0.001, BN[i], 0.06)[0] is not None \
                    or bvh.find_nearest(BP[i], 0.012)[0] is not None:
                masks[chan][i] |= 1 << bit; hit += 1
        print("refit:   covers %d body vertices" % hit)
    stem = os.path.splitext(os.path.basename(mpath))[0]
    json.dump(out_man, open(os.path.join(MODELS, stem + SUFFIX + ".json"), "w"), indent=1)

# Cover masks into the body as normalized-byte RGBA COLOR_0 / COLOR_1.
J = dst_g.json
for attr in ("COLOR_0", "COLOR_1"):
    data = bytearray()
    for i in range(len(BP)):
        data += bytes((0, 0, masks[(attr, 2)][i], masks[(attr, 3)][i]))
    while len(dst_g.bin) % 4: dst_g.bin.append(0)
    J["bufferViews"].append({"buffer": 0, "byteOffset": len(dst_g.bin), "byteLength": len(data)})
    dst_g.bin.extend(data)
    J["accessors"].append({"bufferView": len(J["bufferViews"]) - 1, "componentType": 5121,
                           "normalized": True, "count": len(BP), "type": "VEC4"})
    dprim["attributes"][attr] = len(J["accessors"]) - 1
dst_g.save(OUT_BODY)
print("refit: body ->", OUT_BODY)

# The weapon socket, moved like the gloves: hand-local on the source, through
# the source hand's bind frame into the body, moved, back into the target hand.
sockets = json.load(open(os.path.join(MODELS, os.path.basename(SRC).replace(".glb", "_sockets.json"))))
for key, s in sockets.items():
    n = s["joint"]
    G = Matrix.Translation(pos_of(Wdst, n)) @ (swing[n] * scale).to_4x4() @ Matrix.Translation(-pos_of(Wsrc, n))
    Gc = [G[r][c] for c in range(4) for r in range(4)]
    s["matrix"] = mat_mul(IBMdst[n], mat_mul(Gc, mat_mul(Wsrc[n], s["matrix"])))
json.dump(sockets, open(OUT_SOCKETS, "w"), indent=1)
print("refit: sockets ->", OUT_SOCKETS)
