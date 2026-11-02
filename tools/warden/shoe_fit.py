"""Fits a Meshy shoe model onto a body's feet as its under_boots piece.

The shoe (a single left shoe, any size, heel at +X or -X, Y up) is placed
along each foot - from a little behind the heel to a little past the toes -
and its width scaled to the foot at the sole and to the trouser leg at the
shaft (the shaft goes over the trousers' hem, so the shaft's outside must be
wider than the trousers inside it). Below the instep the shoe keeps its own
proportions; the shaft is stretched up to SHAFT_TOP. The right shoe is the
left one mirrored. Each vertex is weighted Foot, blending to ToeBase ahead
of the toe joint (low down) and to Leg up the shaft, so the ankle bends in
the right place. Normals are rebuilt from the fitted mesh (the scaling isn't
uniform); the shoe's base colour and normal map come along at <tex> px.

Also, when asked:
  --legs <in> <out>   drops the trousers' rolled cuff (triangles wholly
                      below CUFF_CUT) so the hem ends inside the boot shaft;
  --body-out <out>    writes the body with cover bit BOOT_BIT on every
                      vertex inside the boots (foot and ankle below
                      SHAFT_TOP - HIDE_MARGIN), so the foot never pokes
                      through the shoe.

Usage: python shoe_fit.py <body.glb> <shoe model.glb> <out boots.glb> [tex=2048]
                          [--legs <in> <out>] [--body-out <out>]
"""
import io, json, struct, sys
import numpy as np
from PIL import Image
from glbio import Glb, mat_inv
from pad_textures import image_bytes

SHAFT_TOP = 0.20       # m: top of the boot shaft above the ground
INSTEP = 0.20          # of the shoe's own height, below which it keeps its proportions
HEEL_ROOM = 0.012      # m behind the heel
TOE_ROOM = 0.018       # m past the toes
SOLE_ROOM = 0.008      # m each side of the foot at the sole
SHAFT_ROOM = 0.007     # m round the trousers inside the shaft
CUFF_CUT = 0.185       # m: trouser triangles wholly below this go
BOOT_BIT = 23          # the under boots' cover bit (under_gear.json)
HIDE_MARGIN = 0.025    # m below the shaft top the body stays hidden
UP = np.array([0.0, 1.0, 0.0])


def unit(v): return v / np.linalg.norm(v)


def main():
    args = sys.argv[1:]
    legs = body_out = None
    if "--legs" in args:
        i = args.index("--legs"); legs = (args[i + 1], args[i + 2]); del args[i:i + 3]
    if "--body-out" in args:
        i = args.index("--body-out"); body_out = args[i + 1]; del args[i:i + 2]
    body_path, shoe_path, out_path = args[:3]
    tex = int(args[3]) if len(args) > 3 else 2048

    body = Glb(body_path); BJ = body.json
    bp = BJ["meshes"][0]["primitives"][0]; bat = bp["attributes"]
    BP = np.array(body.read(bat["POSITION"]))
    BJn = np.array(body.read(bat["JOINTS_0"])); BW = np.array(body.read(bat["WEIGHTS_0"]))
    skin = BJ["skins"][0]
    jnames = [BJ["nodes"][i]["name"] for i in skin["joints"]]
    IBM = body.read(skin["inverseBindMatrices"])
    jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(jnames, IBM)}

    shoe = Glb(shoe_path); SJ = shoe.json
    sp = SJ["meshes"][0]["primitives"][0]
    SP = np.array(shoe.read(sp["attributes"]["POSITION"]))
    SUV = np.array(shoe.read(sp["attributes"]["TEXCOORD_0"]))
    SI = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in shoe.read(sp["indices"])]).reshape(-1, 3)
    # The shoe's own frame: the heel is the taller end.
    xmin, xmax = SP[:, 0].min(), SP[:, 0].max()
    heel_plus = SP[SP[:, 0] > xmax - 0.25 * (xmax - xmin)][:, 1].max() > SP[SP[:, 0] < xmin + 0.25 * (xmax - xmin)][:, 1].max()
    along = (xmax - SP[:, 0]) if heel_plus else (SP[:, 0] - xmin)      # 0 at the heel, growing to the toe
    up = SP[:, 1] - SP[:, 1].min()
    side = SP[:, 2] - SP[SP[:, 1] < SP[:, 1].min() + 0.1 * up.max()][:, 2].mean()
    length, height = along.max(), up.max()
    sole_w = np.ptp(side[up < 0.15 * height])
    shaft_w = np.ptp(side[up > 0.8 * height])
    print("shoe_fit: shoe %.3f long, %.3f high, sole %.3f wide, shaft %.3f wide (%d tris)"
          % (length, height, sole_w, shaft_w, len(SI)))

    # Trouser legs (for the shaft width and the cuff cut).
    legs_g = Glb(legs[0]) if legs else None
    LP = np.array(legs_g.read(legs_g.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"])) if legs_g else None

    P_all, N_all, UV_all, J_all, W_all, I_all = [], [], [], [], [], []
    for sgn, pre in ((1, "Left"), (-1, "Right")):
        A, T, Lg = jpos[pre + "Foot"], jpos[pre + "ToeBase"], jpos[pre + "Leg"]
        Ag = A * [1, 0, 1]
        d = unit((T - A) * [1, 0, 1])
        s = np.cross(UP, d) * sgn                 # outward
        ji = [jnames.index(pre + "Foot"), jnames.index(pre + "ToeBase"), jnames.index(pre + "Leg")]
        wf = sum((BW * (BJn == j)).sum(1) for j in ji[:2])
        F = BP[wf > 0.3]
        fa, fs = (F - Ag) @ d, (F - Ag) @ s
        heel_t, toe_t = fa.min() - HEEL_ROOM, fa.max() + TOE_ROOM
        s_len = (toe_t - heel_t) / length
        width_t = np.ptp(fs) + 2 * SOLE_ROOM
        s_centre = (fs.min() + fs.max()) / 2
        # The shaft: round the trouser leg (or the shin) at the shaft's height.
        ring = LP if LP is not None else BP
        r = ring[(ring[:, 1] > 0.14) & (ring[:, 1] < SHAFT_TOP) & (np.linalg.norm((ring - A) * [1, 0, 1], axis=1) < 0.09)]
        shaft_t = max(np.ptp((r - Ag) @ s), np.ptp((r - Ag) @ d)) + 2 * SHAFT_ROOM
        shaft_c = ((r - Ag) @ s).mean()
        instep = INSTEP * height * s_len
        slope = (SHAFT_TOP - instep) / ((1 - INSTEP) * height)
        up_t = np.where(up <= INSTEP * height, up * s_len, instep + (up - INSTEP * height) * slope)
        blend = np.clip((up_t - 0.05) / (0.12 - 0.05), 0, 1)
        blend = blend * blend * (3 - 2 * blend)
        s_side = (1 - blend) * width_t / sole_w + blend * shaft_t / shaft_w
        c_side = (1 - blend) * s_centre + blend * shaft_c
        along_t = heel_t + along * s_len
        side_t = c_side + side * s_side * sgn
        P = Ag + np.outer(along_t, d) + np.outer(up_t, UP) + np.outer(side_t, s)
        print("shoe_fit: %s foot %.3f..%.3f along, %.3f wide; shoe scaled %.3f long, sides %.2f (sole) %.2f (shaft)"
              % (pre.lower(), fa.min(), fa.max(), np.ptp(fs), s_len, width_t / sole_w, shaft_t / shaft_w))
        # Weights.
        toe_along = (T - Ag) @ d
        w_toe = np.clip((along_t - (toe_along - 0.015)) / 0.04, 0, 1) * (up_t < 0.08)
        w_leg = np.clip((up_t - 0.125) / 0.07, 0, 1)
        w_foot = np.clip(1 - w_toe - w_leg, 0, 1)
        J = np.tile([ji[0], ji[1], ji[2], 0], (len(P), 1))
        W = np.stack([w_foot, w_toe, w_leg, np.zeros(len(P))], 1)
        W /= W.sum(1, keepdims=True)
        I = SI[:, ::-1] if sgn < 0 else SI      # mirrored: flip the winding
        base = sum(len(p) for p in P_all)
        P_all.append(P); UV_all.append(SUV); J_all.append(J); W_all.append(W); I_all.append(I + base)

    P = np.vstack(P_all); UV = np.vstack(UV_all); J = np.vstack(J_all); W = np.vstack(W_all); I = np.vstack(I_all)
    # Normals from the fitted mesh, shared across UV seams (welded by position).
    _, weld = np.unique(np.round(P, 5), axis=0, return_inverse=True); weld = weld.ravel()
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    N = np.zeros((weld.max() + 1, 3))
    for k in range(3): np.add.at(N, weld[I[:, k]], fn)
    N = N[weld]; N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)

    # Images: base colour and normal map.
    mat = SJ["materials"][sp.get("material", 0)]
    def img(ref): return SJ["textures"][ref["index"]]["source"]
    col = Image.open(io.BytesIO(image_bytes(shoe, img(mat["pbrMetallicRoughness"]["baseColorTexture"])))).convert("RGB")
    nrm = Image.open(io.BytesIO(image_bytes(shoe, img(mat["normalTexture"])))).convert("RGB") if "normalTexture" in mat else None
    def jpeg(im, q):
        im = im.resize((tex, tex), Image.LANCZOS) if im.width != tex else im
        b = io.BytesIO(); im.save(b, "JPEG", quality=q); return b.getvalue()

    out = Glb.__new__(Glb)
    out.json = {"asset": {"version": "2.0", "generator": "shoe_fit.py"}, "scene": 0,
                "scenes": [{"nodes": BJ["scenes"][BJ.get("scene", 0)]["nodes"]}],
                "nodes": json.loads(json.dumps(BJ["nodes"])), "skins": [], "meshes": [], "accessors": [],
                "bufferViews": [], "buffers": [{"byteLength": 0}], "materials": [], "textures": [], "images": [],
                "samplers": [{}]}
    for nd in out.json["nodes"]:
        nd.pop("mesh", None); nd.pop("skin", None)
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

    def add_image(data, mime):
        while len(out.bin) % 4: out.bin.append(0)
        out.json["bufferViews"].append({"buffer": 0, "byteOffset": len(out.bin), "byteLength": len(data)})
        out.bin += data
        out.json["images"].append({"bufferView": len(out.json["bufferViews"]) - 1, "mimeType": mime})
        out.json["textures"].append({"source": len(out.json["images"]) - 1, "sampler": 0})
        return len(out.json["textures"]) - 1

    f32 = lambda a: np.ascontiguousarray(a, dtype=np.float32).tobytes()
    pos_a = add(f32(P), 5126, "VEC3", len(P), 34962, (P.min(0).tolist(), P.max(0).tolist()))
    nrm_a = add(f32(N), 5126, "VEC3", len(P), 34962)
    uv_a = add(f32(UV), 5126, "VEC2", len(P), 34962)
    j_a = add(np.ascontiguousarray(J, dtype=np.uint8).tobytes(), 5121, "VEC4", len(P), 34962)
    w_a = add(f32(W), 5126, "VEC4", len(P), 34962)
    i_a = add(np.ascontiguousarray(I.ravel(), dtype=np.uint32).tobytes(), 5125, "SCALAR", I.size, 34963)
    ibm_a = add(f32(np.array([list(m) for m in IBM])), 5126, "MAT4", len(IBM))
    material = {"name": "boots", "pbrMetallicRoughness": {"baseColorTexture": {"index": add_image(jpeg(col, 92), "image/jpeg")},
                                                          "metallicFactor": 0.0, "roughnessFactor": 1.0}}
    if nrm is not None: material["normalTexture"] = {"index": add_image(jpeg(nrm, 95), "image/jpeg")}
    out.json["materials"].append(material)
    out.json["meshes"].append({"name": "boots", "primitives": [{"attributes": {"POSITION": pos_a, "NORMAL": nrm_a,
                               "TEXCOORD_0": uv_a, "JOINTS_0": j_a, "WEIGHTS_0": w_a}, "indices": i_a, "material": 0}]})
    out.json["skins"].append({"joints": skin["joints"], "inverseBindMatrices": ibm_a})
    mesh_node = next(k for k, nd in enumerate(BJ["nodes"]) if "mesh" in nd)
    out.json["nodes"][mesh_node]["mesh"] = 0; out.json["nodes"][mesh_node]["skin"] = 0
    out.save(out_path)
    print("shoe_fit: wrote %s - %d verts, %d tris, %.1f MB" % (out_path, len(P), len(I), len(out.bin) / 1e6))

    if legs:
        g = legs_g; pr = g.json["meshes"][0]["primitives"][0]
        LI = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in g.read(pr["indices"])]).reshape(-1, 3)
        keep = LI[~(LP[LI, 1] < CUFF_CUT).all(1)]
        comp = g.json["accessors"][pr["indices"]]["componentType"]
        pr["indices"] = g.append([int(x) for x in keep.ravel()], comp, "SCALAR", 34963)
        g.save(legs[1])
        print("shoe_fit: trousers %d of %d triangles kept (cuff below %.3f m dropped) -> %s" % (len(keep), len(LI), CUFF_CUT, legs[1]))

    if body_out:
        c0 = np.round(np.array(body.read(bat["COLOR_0"])) * 255).astype(int)
        c1 = np.round(np.array(body.read(bat["COLOR_1"])) * 255).astype(int)
        full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
        full &= ~(1 << BOOT_BIT)
        inside = BP[:, 1] < SHAFT_TOP - HIDE_MARGIN
        full[inside] |= 1 << BOOT_BIT
        c0[:, 2], c0[:, 3], c1[:, 2], c1[:, 3] = full & 255, full >> 8 & 255, full >> 16 & 255, full >> 24 & 255
        for acc, c in ((bat["COLOR_0"], c0), (bat["COLOR_1"], c1)):
            a_, n_, fmt, off, st = body._layout(acc)
            size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
            for k, r in enumerate(c):
                struct.pack_into("<2" + fmt, body.bin, off + k * st + 2 * size, int(r[2]) * scale, int(r[3]) * scale)
        body.save(body_out)
        print("shoe_fit: body cover bit %d on %d vertices -> %s" % (BOOT_BIT, int(inside.sum()), body_out))


if __name__ == "__main__":
    main()
