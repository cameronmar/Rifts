"""Evens out a face's skin so it reads clean at full-body distance.

Meshy bakes mottled shading into faces - dark patches a centimetre or two
across under the eyes, on the cheeks and round the mouth. Up close that
passes; at 45 pixels tall, mipmapped, the face looks dirty. Here, on the
skin only (the region mask's R), each texel's luminance is compared with the
skin around it in 3D (over the head's surface, so across UV seams) at two
sizes, and the mid-sized patches lose half their contrast against the broad
shading (eye sockets and the nose keep half their depth). Texels on a soft
mask edge (hairline, beard) change less and are left out of the averages.
Hair and eyes are untouched. Run pad_textures.py on the file afterwards.

Usage: python face_clean.py <model.glb> <regions.png> <out.glb> [--head]
  --head: only the head of a whole body (triangles weighted to the Head joint).
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images

VOXEL = 0.003        # m
BLOTCH_SMALL = 0.005 # m: patch size flattened...
BLOTCH_BIG = 0.02    # m: ...against the shading at this size
FLATTEN = 0.5        # fraction of the patch contrast removed
HEAD_JOINTS = ("Head", "head_end", "headfront")


def blur(grid, sigma):
    """Gaussian-ish blur (three box passes per axis) of a 3D (+channels) grid."""
    r = max(1, int(round(sigma * 1.0)))
    for ax in range(3):
        for _ in range(3):
            c = np.cumsum(np.pad(grid, [(r + 1, r) if a == ax else (0, 0) for a in range(grid.ndim)]), axis=ax)
            hi = np.take(c, np.arange(2 * r + 1, c.shape[ax]), axis=ax)
            lo = np.take(c, np.arange(0, c.shape[ax] - 2 * r - 1), axis=ax)
            grid = (hi - lo) / (2 * r + 1)
    return grid


def field(pos, vals, sel, sigma_vox, at):
    """Normalized blur of vals at pos[sel], sampled at pos[at]: (values, weight)."""
    pad = 3 * max(1, int(round(sigma_vox))) + 2
    lo = np.floor(np.minimum(pos[sel].min(0), pos[at].min(0))) - pad
    hi = np.ceil(np.maximum(pos[sel].max(0), pos[at].max(0))) + pad
    acc = np.zeros(tuple((hi - lo).astype(int) + 1) + (vals.shape[1] + 1,), np.float32)
    ijk = np.round(pos[sel] - lo).astype(int)
    np.add.at(acc, (ijk[:, 0], ijk[:, 1], ijk[:, 2]), np.concatenate([vals[sel], np.ones((sel.sum(), 1))], 1))
    s = trilinear(blur(acc, sigma_vox), pos[at] - lo)
    return s[:, :-1] / np.maximum(s[:, -1:], 1e-6), s[:, -1]


def trilinear(grid, p):
    p = np.clip(p, 0, np.array(grid.shape[:3]) - 1.001)
    i = np.floor(p).astype(int); f = p - i
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                out = out + grid[i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz] * w[:, None]
    return out


def main():
    src, mask_path, dst = sys.argv[1:4]
    head_only = "--head" in sys.argv[4:]
    g = Glb(src); J = g.json
    tex_i = J["textures"][J["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    raw = image_bytes(g, tex_i)
    fmt = "PNG" if raw[:4] == b"\x89PNG" else "JPEG"
    img = np.asarray(Image.open(io.BytesIO(raw)).convert("RGB")).astype(np.float64) / 255.0
    H, W = img.shape[:2]
    mask = np.asarray(Image.open(mask_path).convert("RGB").resize((W, H), Image.BILINEAR)).astype(np.float64) / 255.0
    names = [J["nodes"][i]["name"] for i in J["skins"][0]["joints"]]
    head = {names.index(n) for n in HEAD_JOINTS if n in names}
    tris, P, UV = [], [], []
    for prim in [p for m in J["meshes"] for p in m["primitives"]]:
        a = prim["attributes"]
        if "TEXCOORD_0" not in a or prim.get("material", 0) != 0: continue
        base = len(P)
        p, uv = g.read(a["POSITION"]), g.read(a["TEXCOORD_0"])
        idx = [x[0] if isinstance(x, (list, tuple)) else x for x in g.read(prim["indices"])]
        keep = None
        if head_only:
            jn, wt = g.read(a["JOINTS_0"]), g.read(a["WEIGHTS_0"])
            keep = [sum(w for j, w in zip(jn[v], wt[v]) if j in head) > 0.5 for v in range(len(p))]
        P += p; UV += uv
        for t in range(0, len(idx), 3):
            tri = idx[t:t + 3]
            if keep is None or all(keep[v] for v in tri): tris.append([base + v for v in tri])
    P, UV = np.array(P), np.array(UV)
    # Rasterize: every texel centre inside a triangle gets its 3D position.
    inside_any = np.zeros((H, W), bool); pos3 = np.zeros((H, W, 3))
    for t in tris:
        uv = UV[t] * [W, H]; x0, y0 = np.floor(uv.min(0)).astype(int); x1, y1 = np.ceil(uv.max(0)).astype(int)
        xs, ys = np.meshgrid(np.arange(max(x0, 0), min(x1 + 1, W)), np.arange(max(y0, 0), min(y1 + 1, H)))
        c = np.stack([xs.ravel() + 0.5, ys.ravel() + 0.5], 1)
        T = np.array([uv[1] - uv[0], uv[2] - uv[0]]).T
        if abs(np.linalg.det(T)) < 1e-9: continue
        l = np.linalg.solve(T, (c - uv[0]).T).T
        inside = (l[:, 0] >= -1e-3) & (l[:, 1] >= -1e-3) & (l.sum(1) <= 1 + 1e-3)
        if not inside.any(): continue
        l = l[inside]; px, py = xs.ravel()[inside], ys.ravel()[inside]
        pos3[py, px] = P[t[0]] + l[:, :1] * (P[t[1]] - P[t[0]]) + l[:, 1:] * (P[t[2]] - P[t[0]])
        inside_any[py, px] = True
    ty, tx = np.nonzero(inside_any)
    vp = pos3[ty, tx] / VOXEL
    col = img[ty, tx].copy()
    m = mask[ty, tx]
    out = col.copy()
    skin, sure = m[:, 0] > 0.5, m[:, 0] > 0.8
    if sure.sum() > 50:
        lum = (col @ [0.299, 0.587, 0.114])[:, None]
        small, _ = field(vp, lum, sure, BLOTCH_SMALL / VOXEL, skin)
        big, _ = field(vp, lum, sure, BLOTCH_BIG / VOXEL, skin)
        f = np.clip((big[:, 0] / np.maximum(small[:, 0], 1e-3)) ** FLATTEN, 0.8, 1.3)
        conf = np.clip((m[skin, 0] - 0.5) / 0.3, 0, 1)
        out[skin] *= (1 + (f - 1) * conf)[:, None]
    img[ty, tx] = np.clip(out, 0, 1)
    buf = io.BytesIO()
    Image.fromarray((img * 255 + 0.5).astype(np.uint8)).save(buf, fmt, **({"quality": 92} if fmt == "JPEG" else {}))
    set_images(g, {tex_i: buf.getvalue()})
    g.save(dst)
    print("face_clean: %d skin texels evened -> %s" % (skin.sum(), dst))


if __name__ == "__main__":
    main()
