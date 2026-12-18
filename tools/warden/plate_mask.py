"""The Proctor's plates as a map (claude/boss-types.md: four plates that crack and fall; the Meshy model has them
fused into the body). Writes <out.png> in the model's UV space, one plate per channel:
    R  the breastplate      G  the left shoulder      B  the right shoulder      A  both forearms
from the metal in its ORM texture (blue channel) and the nearest bone. The engine paints a fallen plate in his
coat's colour (GpuSkinning.cpp, uPlateGone), so the steel visibly goes, piece by piece.

Usage: python tools/warden/plate_mask.py <proctor.glb> <out.png> [size=1024]
"""
import io, os, sys
import numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from glbio import Glb
from model_check import arr


def image(g, tex_index):
    j = g.json
    bv = j["bufferViews"][j["images"][j["textures"][tex_index]["source"]]["bufferView"]]
    s = bv.get("byteOffset", 0)
    return Image.open(io.BytesIO(bytes(g.bin[s:s + bv["byteLength"]]))).convert("RGB")


def main():
    src, out = sys.argv[1:3]
    size = int(sys.argv[3]) if len(sys.argv) > 3 else 1024
    g = Glb(src)
    sk = g.json["skins"][0]
    names = [g.json["nodes"][i]["name"] for i in sk["joints"]]
    ibm = arr(g, sk["inverseBindMatrices"]).reshape(-1, 4, 4)
    J = {n: np.linalg.inv(m.T)[:3, 3] for n, m in zip(names, ibm)}
    # Plate centres along the bones: chest, each shoulder cap, each forearm's middle.
    centres = [
        (0, 0.5 * (J["Spine"] + J["Spine01"])),
        (1, 0.6 * J["LeftShoulder"] + 0.4 * J["LeftArm"]),
        (2, 0.6 * J["RightShoulder"] + 0.4 * J["RightArm"]),
        (3, 0.5 * (J["LeftForeArm"] + J["LeftHand"])),
        (3, 0.5 * (J["RightForeArm"] + J["RightHand"])),
    ]
    P, U, T, base = [], [], [], 0
    for m in g.json["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            if p.get("mode", 4) != 4 or "TEXCOORD_0" not in a: continue
            pos, uv = arr(g, a["POSITION"]), arr(g, a["TEXCOORD_0"])
            idx = arr(g, p["indices"]).astype(np.int64).ravel()
            P.append(pos); U.append(uv); T.append(idx[:len(idx) // 3 * 3].reshape(-1, 3) + base); base += len(pos)
    P, U, T = np.vstack(P), np.vstack(U), np.vstack(T)
    # Each vertex's plate: the nearest centre (none past 0.35 m: legs, head, hands).
    C = np.array([c for _, c in centres]); lab = np.array([k for k, _ in centres])
    d = np.linalg.norm(P[:, None, :] - C[None], axis=2)
    near = d.argmin(1); vplate = np.where(d.min(1) < 0.35, lab[near], -1)

    W = H = size
    plate = np.full((H, W), -1, np.int8)
    for tri in T:
        k = vplate[tri]
        if (k < 0).all(): continue
        kk = np.bincount(k[k >= 0]).argmax()
        uv = U[tri] * [W, H]
        x0, y0 = np.floor(uv.min(0)).astype(int); x1, y1 = np.ceil(uv.max(0)).astype(int)
        x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0: continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax, ay), (bx, by), (cx, cy) = uv
        dd = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(dd) < 1e-12: continue
        l0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / dd
        l1 = ((cy - ay) * (xs - cx) + (ax - cx) * (ys - cy)) / dd
        inside = (l0 >= -0.02) & (l1 >= -0.02) & (1 - l0 - l1 >= -0.02)
        sub = plate[y0:y1 + 1, x0:x1 + 1]; sub[inside] = kk

    mat = g.json["materials"][0]["pbrMetallicRoughness"]
    metal = np.asarray(image(g, mat["metallicRoughnessTexture"]["index"]).resize((W, H)), np.float32)[..., 2] / 255.0
    steel = np.clip((metal - 0.35) / 0.2, 0, 1)
    outimg = np.zeros((H, W, 4), np.float32)
    for k in range(4):
        outimg[..., k] = steel * (plate == k)
    im = Image.fromarray((outimg * 255).astype(np.uint8), "RGBA")
    # Close small gaps and carry each plate a texel or two past its edge (the mips blur islands together).
    chans = [c.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(3)) for c in im.split()]
    Image.merge("RGBA", chans).save(out)
    print("plate_mask: %s, %dx%d, texels per plate (breast, left, right, forearms): %s" % (
        os.path.basename(out), W, H, [int((outimg[..., k] > 0.5).sum()) for k in range(4)]))


if __name__ == "__main__":
    main()
