"""Recolour mask for a head (a head_fit.py preset, or a base body's own head):
R = skin, G = hair (beards and brows too), B = iris, in the texture's UV space.

Only texels under the head's triangles count (the image is a whole-body
atlas). Skin is measured on the cheeks (front-facing, beside the nose tip); a texel is skin by how close its chromaticity is to that,
hair otherwise. The irises are found on the mesh: on each side of the face,
in the band where eyes sit (measured from the nose tip), the darkest vertex
by its texel; the dark texels
within a centimetre of it are iris. Prints the mean luminance of each region
(the shader's reference) as JSON.

Usage: python head_mask.py <head or body glb> <out.png> [size] [body region mask to keep off the head]
"""
import colorsys, io, json, math, struct, sys
from PIL import Image, ImageFilter
from glbio import Glb, mat_inv

SKIN_NEAR, SKIN_FAR = 0.05, 0.11     # chromaticity distance: fully skin .. fully hair
EYE_BAND = (0.012, 0.05)             # above the nose tip (metres)
EYE_SIDE = (0.018, 0.048)            # either side of the nose
EYE_DEPTH = 0.045                    # no deeper behind the nose tip than this
IRIS_RADIUS = 0.011
IRIS_LUMA = 0.5


def main(src, out, size, base_mask=None):
    g = Glb(src)
    J = g.json
    prim = J["meshes"][0]["primitives"][0]
    at = prim["attributes"]
    P = g.read(at["POSITION"]); N = g.read(at["NORMAL"]); UV = g.read(at["TEXCOORD_0"])
    jn = g.read(at["JOINTS_0"]); wt = g.read(at["WEIGHTS_0"])
    idx = g.read(prim["indices"])
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    W = {n: mat_inv(list(m)) for n, m in zip(names, g.read(skin["inverseBindMatrices"]))}
    head = W["Head"][12:15]
    headish = {names.index(n) for n in ("Head", "head_end", "headfront", "neck") if n in names}
    on_head = [any(j[k] in headish and w[k] > 0.3 for k in range(4)) and P[i][1] > W["neck"][13] for i, (j, w) in enumerate(zip(jn, wt))]
    tris = [idx[t:t + 3] for t in range(0, len(idx), 3) if all(on_head[v] for v in idx[t:t + 3])]

    mat = J["materials"][prim.get("material", 0)]["pbrMetallicRoughness"]
    img = J["images"][J["textures"][mat["baseColorTexture"]["index"]]["source"]]
    bv = J["bufferViews"][img["bufferView"]]
    tex = Image.open(io.BytesIO(bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]))).convert("RGB")
    tex = tex.resize((size, size), Image.LANCZOS)
    px = tex.load()
    texel = lambda uv: px[min(size - 1, max(0, int(uv[0] * size))), min(size - 1, max(0, int(uv[1] * size)))]
    luma = lambda c: (0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]) / 255
    chroma = lambda c: [x / max(1.0, sum(c)) for x in c[:2]] + [luma(c)]

    # Which texels belong to the head (and to which 3D point, for the iris search).
    owner = {}
    for t in tris:
        a, b, c = (UV[v] for v in t)
        xs = [p[0] * size for p in (a, b, c)]; ys = [p[1] * size for p in (a, b, c)]
        x0, x1 = int(min(xs)), int(max(xs)) + 1; y0, y1 = int(min(ys)), int(max(ys)) + 1
        d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
        if abs(d) < 1e-9: continue
        for y in range(max(0, y0), min(size, y1 + 1)):
            for x in range(max(0, x0), min(size, x1 + 1)):
                l0 = ((ys[1] - ys[2]) * (x + .5 - xs[2]) + (xs[2] - xs[1]) * (y + .5 - ys[2])) / d
                l1 = ((ys[2] - ys[0]) * (x + .5 - xs[2]) + (xs[0] - xs[2]) * (y + .5 - ys[2])) / d
                l2 = 1 - l0 - l1
                if min(l0, l1, l2) >= -0.02:
                    owner[(x, y)] = [sum(w * P[v][k] for w, v in zip((l0, l1, l2), t)) for k in range(3)]

    # Landmark: the nose tip, the head's most forward point.
    nose = max((P[v] for v in range(len(P)) if on_head[v] and P[v][1] > head[1]), key=lambda p: p[2])
    # Skin reference: cheeks - front-facing, beside and just below the nose tip.
    cheek = [texel(UV[v]) for t in tris for v in t
             if N[v][2] > 0.5 and -0.025 < P[v][1] - nose[1] < 0.005 and 0.025 < abs(P[v][0] - nose[0]) < 0.05]
    ref = [sorted(c[k] for c in cheek)[len(cheek) // 2] for k in range(3)] if cheek else [200, 150, 130]
    rc = chroma(ref)

    # Irises: the darkest vertex on each side of the face in the eye band.
    eyes = []
    for side in (-1, 1):
        cand = [v for v in range(len(P)) if on_head[v] and EYE_BAND[0] < P[v][1] - nose[1] < EYE_BAND[1]
                and EYE_SIDE[0] < side * (P[v][0] - nose[0]) < EYE_SIDE[1] and P[v][2] > nose[2] - EYE_DEPTH]
        if cand: eyes.append(min(cand, key=lambda v: luma(texel(UV[v]))))
    eye_pts = [P[v] for v in eyes]

    # Hair reference: the crown (the top 2.5 cm of the head). A bald crown is
    # skin-coloured; then hair is whatever is far enough from skin (beards).
    cdist = lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1]) + 0.3 * abs(a[2] - b[2])
    top = max(p[1] for p in owner.values())
    crown = [px[x, y] for (x, y), p3 in owner.items() if p3[1] > top - 0.025]
    hc = chroma([sorted(c[k] for c in crown)[len(crown) // 2] for k in range(3)]) if crown else None
    if hc is not None and cdist(hc, rc) < 0.06: hc = None
    in_mouth = lambda p: (-0.055 < p[1] - nose[1] < -0.012 and abs(p[0] - nose[0]) < 0.03
                          and p[2] > nose[2] - 0.045)
    mask = Image.new("RGB", (size, size)); mp = mask.load()
    sums = [[0.0, 0.0] for _ in range(3)]
    if base_mask:
        # A whole body: off the head, keep region_mask.py's body mask (hands, etc.).
        bm = Image.open(base_mask).convert("RGB").resize((size, size)); bp = bm.load()
        for y in range(size):
            for x in range(size):
                if (x, y) in owner: continue
                m = bp[x, y]; mp[x, y] = m
                for k in range(3):
                    sums[k][0] += m[k] / 255 * luma(px[x, y]); sums[k][1] += m[k] / 255
    for (x, y), p3 in owner.items():
        c = px[x, y]
        L = luma(c)
        iris = any(math.dist(p3, e) < IRIS_RADIUS for e in eye_pts) and L < IRIS_LUMA
        if iris:
            s_, h_, e_ = 0.0, 0.0, 1.0
        else:
            cc = chroma(c)
            dist = cdist(cc, rc)
            if hc is None:
                h_ = min(1.0, max(0.0, (dist - SKIN_NEAR) / (SKIN_FAR - SKIN_NEAR)))
            else:
                # Nearer the crown's colour than the cheeks' -> hair.
                dh = cdist(cc, hc)
                t = dist * dist / (dist * dist + dh * dh + 1e-9)
                h_ = min(1.0, max(0.0, (t - 0.35) / 0.3))
            if p3[1] < head[1] - 0.01:
                h_ = 0.0   # neck and collar: no hair down there
            elif in_mouth(p3) and not (L < 0.6 * luma(ref) or colorsys.rgb_to_hsv(*[x / 255 for x in c])[1] < 0.15):
                h_ = 0.0   # lips stay skin; a beard (darker, or grey) is still hair
            s_, e_ = 1 - h_, 0.0
        for k, w in enumerate((s_, h_, e_)):
            sums[k][0] += w * L; sums[k][1] += w
        mp[x, y] = (int(s_ * 255), int(h_ * 255), int(e_ * 255))
    mask.filter(ImageFilter.GaussianBlur(0.7)).save(out)
    means = [round(t / max(n, 1e-6), 3) for t, n in sums]
    print(json.dumps({"luma": means, "eyes": len(eye_pts), "texels": len(owner)}))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 1024, sys.argv[4] if len(sys.argv) > 4 else None)
