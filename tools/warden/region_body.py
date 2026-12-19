"""Recolour map (skin / hair) for a player body type that wears its own clothes (tools/warden/build_body.sh).

    python tools/warden/region_body.py <body.glb> <out.png> [size=1024]

region_mask.py tells skin from hair by hue alone, tuned on the Warden's texture; on a body that wears its own
top, trousers and boots it marks the brown trousers, the boots and the grey of a black top as skin, hair or
eyes, and the skin swatches turned them gold (19 Dec 2026). Here a texel can only be skin where the body is
bare - weighted to the neck, head, chest top, shoulders, arms and hands - and only hair on the
head; within those, hue decides as region_mask.py does. Eyes are not recoloured (the creator dropped them).

Writes R = skin, G = hair, B = 0 in the body's UV space and prints the regions' mean luminance, which
build_body.sh puts in <name>_look.json (the shader's recolour reference).
"""
import colorsys, io, os, sys
import numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from glbio import Glb
from model_check import arr


def base_color(g):
    j = g.json
    tex = j["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]
    bv = j["bufferViews"][j["images"][j["textures"][tex]["source"]]["bufferView"]]
    start = bv.get("byteOffset", 0)
    return Image.open(io.BytesIO(bytes(g.bin[start:start + bv["byteLength"]]))).convert("RGB")


def main():
    src, out = sys.argv[1:3]
    size = int(sys.argv[3]) if len(sys.argv) > 3 else 1024
    g = Glb(src)
    names = [g.json["nodes"][i]["name"] for i in g.json["skins"][0]["joints"]]
    low = [n.lower() for n in names]
    bare = np.array([("neck" in n or "head" in n or "arm" in n or "hand" in n or "thumb" in n or "index" in n
                      or "middle" in n or "ring" in n or "pinky" in n or "finger" in n or "shoulder" in n or n == "spine")
                     for n in low], float)   # (shoulders and the chest's top: bare round a sleeveless top, whose dark cloth hue rules out)
    head = np.array([("head" in n) for n in low], float)
    # The midriff a crop top leaves bare (the f2_ bodies, 19 Dec): the lower spine joints. The trousers' waistband
    # sits there too, so only the skin hue decides on it (no brightness rule).
    belly = np.array([n in ("spine01", "spine02") for n in low], float)

    P, U, T, BW, HW, MW, base = [], [], [], [], [], [], 0
    for m in g.json["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            if p.get("mode", 4) != 4 or "TEXCOORD_0" not in a or "JOINTS_0" not in a: continue
            uv = arr(g, a["TEXCOORD_0"]); jj = arr(g, a["JOINTS_0"]).astype(int); ww = arr(g, a["WEIGHTS_0"])
            idx = arr(g, p["indices"]).astype(np.int64).ravel()
            U.append(uv); T.append(idx[:len(idx) // 3 * 3].reshape(-1, 3) + base); base += len(uv)
            BW.append((bare[jj] * ww).sum(1)); HW.append((head[jj] * ww).sum(1)); MW.append((belly[jj] * ww).sum(1))
    U, T, BW, HW, MW = np.vstack(U), np.vstack(T), np.concatenate(BW), np.concatenate(HW), np.concatenate(MW)

    # Rasterise the per-vertex "bare" and "head" weights into UV space.
    W = H = size
    bare_img = np.zeros((H, W), np.float32); head_img = np.zeros((H, W), np.float32); belly_img = np.zeros((H, W), np.float32)
    footprint = np.zeros((H, W), bool)   # texels some triangle covers
    for tri in T:
        uv = U[tri] * [W, H]
        x0, y0 = np.floor(uv.min(0)).astype(int); x1, y1 = np.ceil(uv.max(0)).astype(int)
        x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0: continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax, ay), (bx, by), (cx, cy) = uv
        d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-12: continue
        l0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / d
        l1 = ((cy - ay) * (xs - cx) + (ax - cx) * (ys - cy)) / d
        l2 = 1 - l0 - l1
        inside = (l0 >= -0.02) & (l1 >= -0.02) & (l2 >= -0.02)
        if not inside.any(): continue
        b = l0 * BW[tri[0]] + l1 * BW[tri[1]] + l2 * BW[tri[2]]
        h = l0 * HW[tri[0]] + l1 * HW[tri[1]] + l2 * HW[tri[2]]
        footprint[y0:y1 + 1, x0:x1 + 1] |= inside
        m = l0 * MW[tri[0]] + l1 * MW[tri[1]] + l2 * MW[tri[2]]
        sm = belly_img[y0:y1 + 1, x0:x1 + 1]; sm[inside] = np.maximum(sm[inside], m[inside])
        sb = bare_img[y0:y1 + 1, x0:x1 + 1]; sh = head_img[y0:y1 + 1, x0:x1 + 1]
        sb[inside] = np.maximum(sb[inside], b[inside]); sh[inside] = np.maximum(sh[inside], h[inside])

    img = np.asarray(base_color(g).resize((W, H), Image.LANCZOS), np.float32) / 255.0
    r, gg, bb = img[..., 0], img[..., 1], img[..., 2]
    mx, mn = img.max(-1), img.min(-1)
    v = mx; s = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    # Hue in degrees, -180..180 (region_mask.py's thresholds).
    hue = np.zeros_like(v)
    d = np.maximum(mx - mn, 1e-6)
    hr = ((gg - bb) / d) % 6; hg = (bb - r) / d + 2; hb = (r - gg) / d + 4
    hue = np.where(mx == r, hr, np.where(mx == gg, hg, hb)) * 60.0
    hue = (hue + 180) % 360 - 180
    warm = ((hue < 50) & (hue > -18)) & (v > 0.10) & (s > 0.10)
    ramp = lambda x, a, b: np.clip((x - a) / (b - a), 0, 1)
    hairish = ramp(hue, 19, 24) * (1 - ramp(v, 0.72, 0.82))
    on_bare = ramp(bare_img, 0.35, 0.7)
    on_head = ramp(head_img, 0.35, 0.7)
    hair = warm * hairish * on_head
    # Hair is also the dark, low-saturation texels on the head (stubble, brows, a dark crop).
    hair = np.maximum(hair, on_head * (v < 0.22) * (v > 0.03))
    skin = warm * (1 - hairish) * on_bare * (1 - np.clip(hair, 0, 1))
    # Off the head, the only thing on bare-weighted parts that isn't skin is the dark edge of the top: there
    # brightness decides (pinkish highlights fell outside the hue test and stayed pale on a dark swatch).
    body_skin = np.clip((v - 0.22) / 0.08, 0, 1) * on_bare * (1 - on_head)
    skin = np.maximum(skin, body_skin)
    on_belly = ramp(belly_img, 0.35, 0.7) * (1 - on_bare)
    skin = np.maximum(skin, warm * (1 - hairish) * on_belly)
    # Pale pinkish highlights on the face and the midriff (19 Dec: the Warrior's forehead, cheek and belly stayed
    # pale on a dark swatch): bright, a little saturated, red to orange or pink. Not the whites of the eyes
    # (barely saturated) and not brown or blonde hair (hue past 19).
    pale = ((hue < 19) & (hue > -60)) * (v > 0.40) * (s > 0.08) * (s < 0.45)
    skin = np.maximum(skin, pale * np.maximum(on_head * (1 - np.clip(hair, 0, 1)), on_belly))
    luma = 0.299 * r + 0.587 * gg + 0.114 * bb
    means = [round(float((w * luma).sum() / max(w.sum(), 1e-6)), 3) for w in (skin, hair)] + [0.35]
    # Seams: Meshy's texture has thin light or dark lines along its seams and the island edges blur into
    # their neighbours, which left lines of unrecoloured skin across a dark or pale swatch (19 Dec). Close
    # small gaps inside each region (grow then shrink), then carry it out into the empty gutters around
    # the islands (texels no triangle covers), never onto another island.
    def close(a, k):
        im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))
        return np.asarray(im.filter(ImageFilter.MaxFilter(k)).filter(ImageFilter.MinFilter(k)), np.float32) / 255.0
    def grow(a, k):
        return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(k)),
                          np.float32) / 255.0
    skin = np.maximum(skin, close(skin, 5) * np.maximum(on_bare, on_belly))
    hair = np.maximum(hair, close(hair, 5) * on_head)
    gutter = ~footprint
    skin = np.where(gutter, grow(skin, 9), skin)
    hair = np.where(gutter, grow(hair, 9), hair)
    mask = np.stack([skin, hair, np.zeros_like(skin)], -1)
    Image.fromarray((mask * 255).round().astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(1)).save(out)
    print("region mean luma (skin, hair, eyes):", means)
    print("region_body: skin %.1f%%, hair %.1f%% of the texture" % (100 * skin.mean(), 100 * hair.mean()))


if __name__ == "__main__":
    main()
