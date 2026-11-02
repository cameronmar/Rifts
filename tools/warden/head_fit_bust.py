"""Makes a swappable head preset from a Meshy bust (head and neck only).

Unlike head_fit.py's donors (whole bodies generated from the base body's
concept, which line up with it below the head), a bust shares nothing with
the base body, so it is fitted to the base head itself: scaled by the head's
width, set with its crown on the base crown, then refined by similarity ICP
(scale, rotation, offset) of its head against the base head's vertices. The
bust's neck usually stops under the jaw; its open bottom edge gets a skirt
down straight down to the cut below the neck joint, so no gap opens where the
base body is hidden (cover bit 6, from head_fit.py; the base neck below its
joint is still drawn and wraps the skirt).
Weighted neck -> Head across the neck like head_fit.py; the bust's base
colour and normal map come along (the normal map at <tex> px).

Usage: python head_fit_bust.py <base_body.glb> <bust model.glb> <out_head.glb> [tex=2048]
                               [--cut-above <m>] [--skirt] [--body-out <out body.glb>]
  --cut-above: the head ends this far ABOVE the neck joint instead (where the body's own neck takes
  over - busts' necks often stop under the jaw, and a neck of two surfaces fights); --skirt: a tube
  from the bust's neck bottom down to the cut (only sensible with the cut inside the collar).
  --body-out: the base body with cover bit 6 on every vertex the head replaces (above the cut; below the
  Head joint only the neck, within NECK_RADIUS of its axis) - once per body, any bust.
"""
import io, json, sys
import numpy as np
from PIL import Image
from glbio import Glb, mat_inv
from pad_textures import image_bytes

CUT_BELOW_NECK = 0.035   # m: the head reaches this far below the neck joint (inside the shirt's collar)
HEAD_BIT = 6             # the body's cover bit for a worn head preset (head_fit.py)
SKIRT_UV = 0.006         # the skirt's texel disc, as a fraction of the texture
SKIRT_SEGMENTS = 72      # round the neck
NECK_RADIUS = 0.085      # m: below the Head joint only this close to the neck axis counts as head
SHOULDER_UP = 0.07       # m above the Head joint (about the jaw) below which...
SHOULDER_IN = 0.10       # ...only vertices this close to the midline sideways are kept (not a bust's shoulders)
ICP_ROUNDS = 30


def unit(v): return v / np.linalg.norm(v)


def nearest(src, dst, chunk=2000):
    """Index and distance of each src point's nearest dst point (brute force, chunked)."""
    dst32 = dst.astype(np.float32); d2 = (dst32 ** 2).sum(1)
    idx, dist = np.empty(len(src), int), np.empty(len(src))
    for a in range(0, len(src), chunk):
        s32 = src[a:a + chunk].astype(np.float32)
        dd = d2[None, :] - 2 * s32 @ dst32.T + (s32 ** 2).sum(1)[:, None]
        k = dd.argmin(1); idx[a:a + chunk] = k; dist[a:a + chunk] = np.sqrt(np.maximum(dd[np.arange(len(k)), k], 0))
    return idx, dist


def main():
    args = sys.argv[1:]
    body_out = None; cut_above = None; skirt = False
    if "--body-out" in args:
        i = args.index("--body-out"); body_out = args[i + 1]; del args[i:i + 2]
    if "--cut-above" in args:
        i = args.index("--cut-above"); cut_above = float(args[i + 1]); del args[i:i + 2]
    if "--skirt" in args:
        args.remove("--skirt"); skirt = True
    base_path, bust_path, out_path = args[:3]
    tex = int(args[3]) if len(args) > 3 else 2048
    base = Glb(base_path); BJ = base.json
    bp = BJ["meshes"][0]["primitives"][0]
    BP = np.array(base.read(bp["attributes"]["POSITION"]))
    skin = BJ["skins"][0]
    jnames = [BJ["nodes"][i]["name"] for i in skin["joints"]]
    IBM = base.read(skin["inverseBindMatrices"])
    jpos = {n: np.array(mat_inv(list(m))[12:15]) for n, m in zip(jnames, IBM)}
    neck_y, head_y = jpos["neck"][1], jpos["Head"][1]
    axis = jpos["neck"][[0, 2]]
    # The base head with its neck above the joint - not the shoulders beside it.
    BH = BP[(BP[:, 1] > neck_y + 0.03) & ((BP[:, 1] > neck_y + 0.12) | (np.linalg.norm(BP[:, [0, 2]] - axis, axis=1) < 0.12))]

    bust = Glb(bust_path); SJ = bust.json
    sp = SJ["meshes"][0]["primitives"][0]
    D = np.array(bust.read(sp["attributes"]["POSITION"]), float)
    DN = np.array(bust.read(sp["attributes"]["NORMAL"]), float)
    DUV = np.array(bust.read(sp["attributes"]["TEXCOORD_0"]), float)
    DI = np.array([x[0] if isinstance(x, (list, tuple)) else x for x in bust.read(sp["indices"])]).reshape(-1, 3)
    mat = SJ["materials"][sp.get("material", 0)]
    def img(ref): return SJ["textures"][ref["index"]]["source"]
    COL = Image.open(io.BytesIO(image_bytes(bust, img(mat["pbrMetallicRoughness"]["baseColorTexture"])))).convert("RGB")
    COLA = np.asarray(COL, float)
    def texel_colours(uv):
        return COLA[np.clip((uv[:, 1] * COL.height).astype(int), 0, COL.height - 1),
                    np.clip((uv[:, 0] * COL.width).astype(int), 0, COL.width - 1)]

    # First guess: the widest band in the top half of each (the skull, not
    # the shoulders a bust may have) sets the scale; crowns level, centred.
    def widest(P):
        top, h = P[:, 1].max(), np.ptp(P[:, 1])
        best = 0
        for y0 in np.linspace(top - 0.05 * h, top - 0.5 * h, 30):
            b = P[np.abs(P[:, 1] - y0) < 0.025 * h]
            if len(b) > 20: best = max(best, np.ptp(b[:, 0]))
        return best
    s = widest(BH) / widest(D)
    D = D * s
    D += [BH[:, 0].mean() - D[:, 0].mean(), BH[:, 1].max() - D[:, 1].max(), BH[:, 2].mean() - D[:, 2].mean()]
    Rtot = np.eye(3)
    # Similarity ICP, bust head -> base head.
    bust_neck = D[:, 1].min() + 0.18 * np.ptp(D[:, 1])    # the bust's own neck is its bottom fifth
    for it in range(ICP_ROUNDS):
        src = D[D[:, 1] > bust_neck][::2]
        k, dist = nearest(src, BH)
        ok = dist < np.percentile(dist, 85)                 # drop the worst matches (hair that differs)
        src, dst = src[ok], BH[k[ok]]
        mu_s, mu_d = src.mean(0), dst.mean(0)
        A, B = src - mu_s, dst - mu_d
        U, S, Vt = np.linalg.svd(B.T @ A)
        d = np.sign(np.linalg.det(U @ Vt))
        R = U @ np.diag([1, 1, d]) @ Vt
        sc = (S * [1, 1, d]).sum() / (A ** 2).sum()
        D = (D - mu_s) @ R.T * sc + mu_d
        Rtot = R @ Rtot
        err = np.sqrt(((src - dst) ** 2).sum(1)).mean()
    print("head_fit_bust: fit error %.1f mm; bust spans y %.3f..%.3f (neck joint %.3f, Head joint %.3f)"
          % (err * 1000, D[:, 1].min(), D[:, 1].max(), neck_y, head_y))
    DN = DN @ Rtot.T

    # Keep the bust's faces above the cut; below the Head joint only round the
    # neck, and up to the jaw nothing out beside it (a bust's shoulders).
    cut = neck_y + cut_above if cut_above is not None else neck_y - CUT_BELOW_NECK
    r = np.linalg.norm(D[:, [0, 2]] - axis, axis=1)
    keep = (D[:, 1] > cut) & ((D[:, 1] >= head_y) | (r < NECK_RADIUS))          & ((D[:, 1] >= head_y + SHOULDER_UP) | (np.abs(D[:, 0] - axis[0]) < SHOULDER_IN))
    tris = DI[keep[DI].all(1)]

    # The skirt: a smooth tube the neck's own radius, from inside the bottom
    # of the bust's neck straight down to the cut inside the shirt's collar
    # (the base neck is hidden there, --body-out). Busts are often capped or
    # flare into shoulders at the bottom, so the tube isn't stitched on: it
    # starts a little up inside the neck, and the flare below is dropped. It
    # maps to a small disc of clean neck skin in the texture (skirt_paint.py
    # flattens the disc after the occlusion bake).
    P = D.copy(); N = DN.copy(); UV = DUV.copy()
    new_tris = []
    skirt_patch = None
    kept = np.unique(tris)
    near = kept[r[kept] < NECK_RADIUS]
    n = SKIRT_SEGMENTS
    centres = (np.arange(n) + 0.5) * 2 * np.pi / n - np.pi
    ang = np.arctan2(D[:, 0] - axis[0], D[:, 2] - axis[1])
    sector = np.minimum(((ang + np.pi) / (2 * np.pi) * n).astype(int), n - 1)
    if len(near):
        bottom = D[near, 1].min()
        # The base body's own neck surface, per sector and height (the shirt's
        # collar was built round it; a bust's own rim may be jaw or shoulder).
        # Its outer surface (the 80th percentile of the wall verts in each cell):
        # the base neck is hidden here, and the tube must stay inside the shirt.
        rb_all = np.linalg.norm(BP[:, [0, 2]] - axis, axis=1)
        ang_b = np.arctan2(BP[:, 0] - axis[0], BP[:, 2] - axis[1])
        sector_b = np.minimum(((ang_b + np.pi) / (2 * np.pi) * n).astype(int), n - 1)
        BN = np.array(base.read(bp["attributes"]["NORMAL"]))
        # Walls only (normals near horizontal): the collarbones and shoulder
        # tops slope up and would widen the front cells.
        base_neck = np.where((BP[:, 1] > cut - 0.01) & (BP[:, 1] < neck_y + 0.06) & (rb_all < NECK_RADIUS) & (rb_all > 0.015)
                             & (np.abs(BN[:, 1]) < 0.5))[0]
        def neck_radius(heights):
            R = np.full((n, len(heights)), np.nan)
            for j, y in enumerate(heights):
                # Below the throat (2 cm under the joint) the front wall is the
                # chest: those rows keep the throat's own outline.
                inb = base_neck[np.abs(BP[base_neck, 1] - max(y, neck_y - 0.02)) < 0.008]
                for k in range(n):
                    sel = inb[sector_b[inb] == k]
                    if len(sel) >= 2: R[k, j] = np.percentile(rb_all[sel], 80)
            if np.isnan(R).all(): R[:] = np.median(r[near])
            for _ in range(n):   # fill empty cells from their neighbours
                gap = np.isnan(R)
                if not gap.any(): break
                with np.errstate(all="ignore"):
                    fill = np.nanmean(np.stack([np.roll(R, 1, 0), np.roll(R, -1, 0), np.roll(R, 1, 1), np.roll(R, -1, 1)]), 0)
                ok = gap & ~np.isnan(fill)
                if not ok.any(): break
                R[ok] = fill[ok]
            R = (R + np.roll(R, 1, 0) + np.roll(R, -1, 0)) / 3
            return np.clip(R, 0.025, 0.08)
        ring_r = neck_radius([neck_y])[:, 0]
        # Drop the flare: anything in the bottom 3 cm wider than the neck, and
        # any shelf (a face pointing up or down) in the bottom 1.5 cm.
        flare = ((D[:, 1] < bottom + 0.015) & (r > ring_r[sector] + 0.006))               | ((D[:, 1] < bottom + 0.015) & (np.abs(DN[:, 1]) > 0.7))
        tris = tris[~flare[tris].any(1)]
        top_y = bottom + 0.02 if skirt else cut
        if top_y > cut + 0.005:
            rows = max(2, int(round((top_y - cut) / 0.01)) + 1)
            heights = np.linspace(top_y, cut, rows)
            R = neck_radius(heights)
            # Clean skin: of the neck's vertices just above the rim, the one
            # whose texel is nearest their median colour (skin, not beard).
            cand = near[(D[near, 1] > bottom + 0.003) & (D[near, 1] < bottom + 0.015) & (D[near, 2] > axis[1])]   # the front
            if len(cand) < 5: cand = near[(D[near, 1] > bottom + 0.003) & (D[near, 1] < bottom + 0.02)]
            if len(cand) == 0: cand = near
            cols = texel_colours(UV[cand])
            u0 = UV[cand[np.argmin(np.abs(cols - np.median(cols, 0)).sum(1))]]
            u0 = (np.floor(u0 * tex) + 0.5) / tex
            skirt_patch = (u0.tolist(), SKIRT_UV)
            extra_P, extra_N, extra_UV = [], [], []
            grid = {}
            for k, c in enumerate(centres):
                dirn = np.array([np.sin(c), 0, np.cos(c)])
                for j, y in enumerate(heights):
                    grid[(k, j)] = len(P) + len(extra_P)
                    # Below the throat the tube tucks inside the chest (the body
                    # shows there; the tube only fills the hidden throat).
                    rr = R[k, j] + (0.001 if y > neck_y - 0.01 else -0.006)
                    extra_P.append(np.array([axis[0], y, axis[1]]) + dirn * rr)
                    extra_N.append(dirn)
                    extra_UV.append(u0 + np.array([np.cos(c), np.sin(c)]) * SKIRT_UV * (j + 1) / rows)
            P = np.vstack([P, extra_P]); N = np.vstack([N, extra_N]); UV = np.vstack([UV, extra_UV])
            for k in range(n):
                k2 = (k + 1) % n
                for j in range(rows - 1):
                    a, b, c2, d = grid[(k, j)], grid[(k2, j)], grid[(k, j + 1)], grid[(k2, j + 1)]
                    new_tris += [[a, c2, b], [b, c2, d]]
            t0 = np.array(new_tris[0]); fn = np.cross(P[t0[1]] - P[t0[0]], P[t0[2]] - P[t0[0]])
            if fn @ N[t0[0]] < 0: new_tris = [[t[0], t[2], t[1]] for t in new_tris]
            print("head_fit_bust: skirt of %d x %d from y %.3f (neck bottom %.3f, radius %.3f..%.3f) down to the cut at %.3f"
                  % (n, rows, top_y, bottom, R.min(), R.max(), cut))
        else:
            print("head_fit_bust: no skirt (the bust's neck bottom %.3f, the cut %.3f)" % (bottom, cut))
    tris = np.vstack([tris, np.array(new_tris, dtype=tris.dtype)]) if new_tris else tris
    used = np.unique(tris)
    remap = -np.ones(len(P), int); remap[used] = np.arange(len(used))
    P, N, UV, I = P[used], N[used], UV[used], remap[tris]
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    print("head_fit_bust: head %d verts, %d tris" % (len(P), len(I)))

    # Weights: below the Head joint the base body's own (its nearest vertex:
    # the neck and its base bend with the spine the way the collar does),
    # blending to Head by the Head joint.
    hi = jnames.index("Head")
    BJn = np.array(base.read(bp["attributes"]["JOINTS_0"])); BW = np.array(base.read(bp["attributes"]["WEIGHTS_0"]))
    src = np.where((BP[:, 1] > cut - 0.05) & (BP[:, 1] < head_y + 0.05))[0]
    t = np.clip((P[:, 1] - neck_y) / max(head_y - neck_y, 1e-4), 0, 1)
    J = np.tile([hi, 0, 0, 0], (len(P), 1)); W = np.zeros((len(P), 4)); W[:, 0] = 1.0
    low = np.where(t < 1)[0]
    if len(low) and len(src):
        k, _ = nearest(P[low], BP[src])
        bj, bw = BJn[src[k]].copy(), BW[src[k]].copy()
        # The base throat leans on the Head bone too; below the Head joint
        # that would swing the neck out with every nod. Its share goes to the
        # neck bone (the Head's own share is the blend t above).
        bj[bj == hi] = jnames.index("neck")
        order = np.argsort(-bw, axis=1)[:, :3]
        bj = np.take_along_axis(bj, order, 1); bw = np.take_along_axis(bw, order, 1)
        bw /= np.maximum(bw.sum(1, keepdims=True), 1e-6)
        J[low, 1:] = bj; W[low, 1:] = bw * (1 - t[low])[:, None]; W[low, 0] = t[low]
    W /= W.sum(1, keepdims=True)

    col = COL
    nrm = Image.open(io.BytesIO(image_bytes(bust, img(mat["normalTexture"])))).convert("RGB") if "normalTexture" in mat else None
    def jpeg(im, q):
        if im.width != tex: im = im.resize((tex, tex), Image.LANCZOS)
        b = io.BytesIO(); im.save(b, "JPEG", quality=q); return b.getvalue()

    out = Glb.__new__(Glb)
    out.json = {"asset": {"version": "2.0", "generator": "head_fit_bust.py"}, "scene": 0,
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
    material = {"name": "head", "pbrMetallicRoughness": {"baseColorTexture": {"index": add_image(jpeg(col, 92), "image/jpeg")},
                                                         "metallicFactor": 0.0, "roughnessFactor": 1.0}}
    if nrm is not None: material["normalTexture"] = {"index": add_image(jpeg(nrm, 95), "image/jpeg")}
    out.json["materials"].append(material)
    out.json["meshes"].append({"name": "head", "primitives": [{"attributes": {"POSITION": pos_a, "NORMAL": nrm_a,
                               "TEXCOORD_0": uv_a, "JOINTS_0": j_a, "WEIGHTS_0": w_a}, "indices": i_a, "material": 0}]})
    out.json["skins"].append({"joints": skin["joints"], "inverseBindMatrices": ibm_a})
    if skirt_patch: out.json["extras"] = {"skirtUV": skirt_patch[0], "skirtRadius": skirt_patch[1]}
    mesh_node = next(k for k, nd in enumerate(BJ["nodes"]) if "mesh" in nd)
    out.json["nodes"][mesh_node]["mesh"] = 0; out.json["nodes"][mesh_node]["skin"] = 0
    out.save(out_path)
    print("head_fit_bust: wrote %s (%.1f MB)" % (out_path, len(out.bin) / 1e6))

    if body_out:
        import struct
        at = bp["attributes"]
        c0 = np.round(np.array(base.read(at["COLOR_0"])) * 255).astype(int)
        c1 = np.round(np.array(base.read(at["COLOR_1"])) * 255).astype(int)
        full = c0[:, 2] | c0[:, 3] << 8 | c1[:, 2] << 16 | c1[:, 3] << 24
        full &= ~(1 << HEAD_BIT)   # (set afresh - an earlier rule's bits don't linger)
        rb = np.linalg.norm(BP[:, [0, 2]] - axis, axis=1)
        # The head's own neck surface (bust and tube) per sector and height;
        # a base vertex inside it is hidden, one outside it (the chest in the
        # shirt's neckline, a fatter base neck) stays.
        hs = np.linspace(cut, head_y, 12)
        rp = np.linalg.norm(P[:, [0, 2]] - axis, axis=1)
        angp = np.arctan2(P[:, 0] - axis[0], P[:, 2] - axis[1])
        secp = np.minimum(((angp + np.pi) / (2 * np.pi) * n).astype(int), n - 1)
        Rb = np.full((n, len(hs)), np.nan)
        for j, y in enumerate(hs):
            inb = np.where((np.abs(P[:, 1] - y) < 0.008) & (rp < NECK_RADIUS + 0.02))[0]
            for k in range(n):
                sel = inb[secp[inb] == k]
                if len(sel) >= 2: Rb[k, j] = np.percentile(rp[sel], 80)
        for _ in range(n):
            gap = np.isnan(Rb)
            if not gap.any(): break
            with np.errstate(all="ignore"):
                fill = np.nanmean(np.stack([np.roll(Rb, 1, 0), np.roll(Rb, -1, 0), np.roll(Rb, 1, 1), np.roll(Rb, -1, 1)]), 0)
            ok = gap & ~np.isnan(fill)
            if not ok.any(): break
            Rb[ok] = fill[ok]
        Rb = np.nan_to_num(Rb, nan=0.0)
        row = np.clip(np.round((BP[:, 1] - cut) / max(hs[1] - hs[0], 1e-6)).astype(int), 0, len(hs) - 1)
        hide = (BP[:, 1] >= head_y) | ((BP[:, 1] > cut) & (rb < Rb[sector_b, row] - 0.002))
        # (with the cut above the neck joint the base neck below it stays whole)
        full[hide] |= 1 << HEAD_BIT
        c0[:, 2], c0[:, 3], c1[:, 2], c1[:, 3] = full & 255, full >> 8 & 255, full >> 16 & 255, full >> 24 & 255
        for acc, c in ((at["COLOR_0"], c0), (at["COLOR_1"], c1)):
            a_, n_, fmt, off, st = base._layout(acc)
            size, scale = {"B": (1, 1), "H": (2, 257)}[fmt]
            for k, row in enumerate(c):
                struct.pack_into("<2" + fmt, base.bin, off + k * st + 2 * size, int(row[2]) * scale, int(row[3]) * scale)
        base.save(body_out)
        print("head_fit_bust: body cover bit %d on %d vertices -> %s" % (HEAD_BIT, int(hide.sum()), body_out))


if __name__ == "__main__":
    main()
