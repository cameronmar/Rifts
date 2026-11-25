"""A back plate for a torso armour piece: covers the upper back and the tops of the
shoulders, from the neck's base down past the shoulder blades, where the Meshy
armours (made from front-facing concepts) leave the body bare - the pale band
seen between a cloak and the neck from behind (Cameron, 2026-11-26).

The plate is the body's own surface in that region, lifted off the skin along
its normals (so it fits every build and moves exactly with the body: same joints,
same weights), textured from the piece's own breastplate (the front island the
plate is projected onto), and appended to the piece's one primitive. The body's
triangles under it get the piece's cover bit, so they're not drawn while the
armour is worn (no skin poking through when the shoulders move).

Where the armour already has geometry further out than the plate (pauldrons,
straps, a fur collar), it stays on top; tighter than the plate, the plate covers it.

Usage: python add_backplate.py <body.glb> <body out.glb> <torso.glb> <cover bit> [<torso.glb> <cover bit>]...
       python add_backplate.py --cover <hero body.glb> <out.glb> <bit>...   (the hero tier: hide only)
   (writes each torso in place; run once per body - male pieces with warden.glb, _f with warden_f.glb;
    a piece that already has a plate (extras.backplate) is skipped)
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
from swap_mesh import read, compact, DT

LIFT = 0.016          # metres off the skin
FRONT = np.array([0.0, 0.0, 1.0])   # glTF +Z is the body's forward


def joint_pos(g, name):
    J = g.json; names = [J['nodes'][j]['name'] for j in J['skins'][0]['joints']]
    ibm = read(g, J['skins'][0]['inverseBindMatrices']).reshape(-1, 4, 4)
    return np.linalg.inv(ibm[names.index(name)].T)[:3, 3]


def region(body):
    """Body triangles (index rows) to plate: upper back and shoulder tops."""
    J = body.json; pr = J['meshes'][0]['primitives'][0]
    P = read(body, pr['attributes']['POSITION']).astype(np.float64)
    N = read(body, pr['attributes']['NORMAL']).astype(np.float64)
    T = read(body, pr['indices']).reshape(-1, 3).astype(np.int64)
    neck, arm_l, arm_r, spine = joint_pos(body, 'neck'), joint_pos(body, 'LeftArm'), joint_pos(body, 'RightArm'), joint_pos(body, 'Spine')
    y_top = neck[1] + 0.005                   # the neck's base at the sides and front
    y_collar = neck[1] + 0.045                # at the back the plate rises as a low collar (the head starts ~6 cm up)
    y_low = joint_pos(body, 'Spine01')[1] - 0.02   # down the middle of the back (the female armours open there)
    x_out = max(abs(arm_l[0]), abs(arm_r[0])) + 0.035
    c = P[T].mean(1); n = N[T].mean(1); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    back = (c[:, 2] - spine[2]) < 0.005                                    # behind the spine's line
    top = (n[:, 1] > 0.55) & ((c[:, 2] - spine[2]) < 0.06)                 # shoulder tops, a little forward
    behind_neck = (c[:, 2] < neck[2] - 0.07) & (n[:, 2] < -0.3)            # the nape, not the neck's sides
    # the slope from the shoulder up to the neck (what a camera behind and above sees), outside the neck itself
    off_neck = np.hypot(c[:, 0] - neck[0], (c[:, 2] - neck[2]) * 1.3) > 0.075
    slope = (n[:, 1] > 0.35) & off_neck
    high = np.where(behind_neck | slope, y_collar, y_top)
    sel = (c[:, 1] < high) & (c[:, 1] > y_low) & (np.abs(c[:, 0]) < x_out) & (back | top) & (n @ FRONT < 0.35)
    return T[sel], P, N


def texels(img_path_glb):
    """The piece's base colour image as an array (pieces without images borrow the male piece's)."""
    import io
    from PIL import Image
    from pad_textures import image_bytes
    g = Glb(img_path_glb); J = g.json
    m = J['materials'][0]; t = m['pbrMetallicRoughness']['baseColorTexture']['index']
    return np.asarray(Image.open(io.BytesIO(image_bytes(g, J['textures'][t]['source']))).convert('RGB'), dtype=np.float64)


def breastplate(piece, image):
    """The piece's plate material: of the UV islands facing forward at chest height, the one whose colour is
    nearest the piece's main colour (the templar's white plate, not its gold trim) (triangle rows, P, UV)."""
    J = piece.json; pr = J['meshes'][0]['primitives'][0]
    P = read(piece, pr['attributes']['POSITION']).astype(np.float64)
    N = read(piece, pr['attributes']['NORMAL']).astype(np.float64)
    UV = read(piece, pr['attributes']['TEXCOORD_0']).astype(np.float64)
    T = read(piece, pr['indices']).reshape(-1, 3).astype(np.int64)
    # islands: triangles joined by shared vertex indices (UV seams are split vertices)
    parent = np.arange(len(P))
    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    for t in T:
        r0 = find(t[0])
        for v in t[1:]:
            r = find(v)
            if r != r0: parent[r] = r0
    roots = np.array([find(t[0]) for t in T])
    c = P[T].mean(1); n = N[T].mean(1)
    front = (n @ FRONT > 0.7) & (c[:, 1] > 1.12) & (c[:, 1] < 1.42) & (np.abs(c[:, 0]) < 0.13)
    if not front.any(): raise SystemExit("add_backplate: no breastplate found")
    H, W = image.shape[:2]
    cuv = UV[T].mean(1)
    col = image[np.clip((cuv[:, 1] % 1) * H, 0, H - 1).astype(int), np.clip((cuv[:, 0] % 1) * W, 0, W - 1).astype(int)]
    area = np.linalg.norm(np.cross(P[T][:, 1] - P[T][:, 0], P[T][:, 2] - P[T][:, 0]), axis=1)
    main = np.median(np.repeat(col, np.maximum(1, (area / area.mean() * 3).astype(int)), axis=0), axis=0)
    ids, counts = np.unique(roots[front], return_counts=True)
    best, score = None, 1e18
    farea = {i: area[front & (roots == i)].sum() for i in ids}
    biggest = max(farea.values())
    for i, cnt in zip(ids, counts):
        if farea[i] < 0.25 * biggest: continue     # a real plate, not a trim strip stretched over the back
        m = front & (roots == i)
        d = np.linalg.norm(np.average(col[m], axis=0, weights=area[m]) - main)
        if d < score: best, score = i, d
    if best is None: best = ids[np.argmax(counts)]
    isl = roots == best
    keep = isl & (n @ FRONT > 0.5)
    return T[keep], P, UV


def project_uv(Q, bpT, bpP, bpUV):
    """UVs for plate points Q: their (x, y) mapped into the breastplate's middle and read off it."""
    tri = bpP[bpT][:, :, :2]          # (t, 3, 2) front projection
    lo, hi = tri.reshape(-1, 2).min(0), tri.reshape(-1, 2).max(0)
    qlo, qhi = Q[:, :2].min(0), Q[:, :2].max(0)
    mid, half = (lo + hi) / 2, (hi - lo) / 2 * 0.7
    q = mid + ((Q[:, :2] - (qlo + qhi) / 2) / np.maximum((qhi - qlo) / 2, 1e-6)) * half
    a, b, cc = tri[:, 0], tri[:, 1], tri[:, 2]
    v0, v1 = b - a, cc - a
    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
    out = np.zeros((len(Q), 2))
    cen = tri.mean(1)
    for k, p in enumerate(q):
        w = p - a
        with np.errstate(divide='ignore', invalid='ignore'):
            s = (w[:, 0] * v1[:, 1] - v1[:, 0] * w[:, 1]) / den
            t = (v0[:, 0] * w[:, 1] - w[:, 0] * v0[:, 1]) / den
        inside = np.where((s >= -1e-6) & (t >= -1e-6) & (s + t <= 1 + 1e-6) & np.isfinite(s))[0]
        if len(inside): i = inside[0]
        else:
            i = int(np.argmin(((cen - p) ** 2).sum(1))); s = t = np.full(len(tri), 1 / 3)
        uv = bpUV[bpT[i]]
        out[k] = uv[0] * (1 - s[i] - t[i]) + uv[1] * s[i] + uv[2] * t[i]
    return out


def add_plate(body, sel, P, N, path, bit):
    g = Glb(path); g.bin = bytearray(g.bin); J = g.json
    if J.get('extras', {}).get('backplate'): return "already has a plate"
    pr = J['meshes'][0]['primitives'][0]
    pj = [J['nodes'][j]['name'] for j in J['skins'][0]['joints']]
    bj = [body.json['nodes'][j]['name'] for j in body.json['skins'][0]['joints']]
    bpr = body.json['meshes'][0]['primitives'][0]
    BJ = read(body, bpr['attributes']['JOINTS_0']).astype(np.int64)
    BW = read(body, bpr['attributes']['WEIGHTS_0']).astype(np.float64)
    used, local = np.unique(sel, return_inverse=True)
    local = local.reshape(-1, 3)
    Q = P[used] + N[used] * LIFT
    male = path[:-6] + '.glb' if path.endswith('_f.glb') else path
    bpT, bpP, bpUV = breastplate(g, texels(male))
    uv = project_uv(Q, bpT, bpP, bpUV)
    # joints into the piece's list (by name); a joint the piece lacks loses its weight
    remap = np.array([pj.index(n) if n in pj else -1 for n in bj])
    jj = remap[BJ[used]]; ww = np.where(jj >= 0, BW[used], 0.0); jj = np.maximum(jj, 0)
    ww /= np.maximum(ww.sum(1, keepdims=True), 1e-9)
    # every attribute of the piece, the plate's rows appended
    old = {k: read(g, v) for k, v in pr['attributes'].items()}
    n0 = len(old['POSITION'])
    add = {'POSITION': Q, 'NORMAL': N[used], 'TEXCOORD_0': uv, 'JOINTS_0': jj, 'WEIGHTS_0': ww}
    new = {}
    for k, v in old.items():
        extra = add[k] if k in add else np.zeros((len(used), v.shape[1]))   # COLOR_0 (cloth/sleeve): none
        new[k] = np.concatenate([v.astype(np.float64), extra.astype(np.float64)])
    idx = np.concatenate([read(g, pr['indices']).reshape(-1).astype(np.int64), (local + n0).reshape(-1)])
    dropped = set(pr['attributes'].values()) | {pr['indices']}
    def put(arr, ctype, typ, norm=False, target=34962, minmax=False):
        if norm: arr = np.round(np.clip(arr, 0, 1) * (255 if ctype == 5121 else 65535))
        arr = np.ascontiguousarray(arr.astype(DT[ctype]))
        while len(g.bin) % 4: g.bin += b"\0"
        J['bufferViews'].append({"buffer": 0, "byteOffset": len(g.bin), "byteLength": arr.nbytes, "target": target})
        g.bin += arr.tobytes()
        a = {"bufferView": len(J['bufferViews']) - 1, "componentType": ctype, "count": len(arr), "type": typ}
        if norm: a["normalized"] = True
        if minmax: a["min"] = arr.min(0).tolist(); a["max"] = arr.max(0).tolist()
        J['accessors'].append(a); return len(J['accessors']) - 1
    attrs = {}
    for k, v in new.items():
        src = J['accessors'][pr['attributes'][k]]
        ct, typ, norm = src['componentType'], src['type'], src.get('normalized', False)
        attrs[k] = put(v, ct, typ, norm=norm, minmax=(k == 'POSITION'))
    pr['attributes'] = attrs
    pr['indices'] = put(idx, 5123 if len(new['POSITION']) < 65536 else 5125, "SCALAR", target=34963)
    compact(g, dropped)
    J.setdefault('extras', {})['backplate'] = True
    g.save(path)
    return "plate %d tris, %d verts (cover bit %d)" % (len(sel), len(used), bit)


def cover(body, sel, bits):
    """Sets the bits on the body vertices under the plate (COLOR_0 b/a = bits 0-15, COLOR_1 b/a = 16-31)."""
    J = body.json; pr = J['meshes'][0]['primitives'][0]
    used = np.unique(sel)
    for bit in bits:
        attr, ch = ('COLOR_0', 2 + bit // 8) if bit < 16 else ('COLOR_1', 2 + (bit - 16) // 8)
        a = J['accessors'][pr['attributes'][attr]]; bv = J['bufferViews'][a['bufferView']]
        size = {5121: 1, 5123: 2}[a['componentType']]
        stride = bv.get('byteStride', 4 * size); off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        full = 255 if size == 1 else 65535
        for v in used:
            at = off + v * stride + ch * size
            cur = int.from_bytes(body.bin[at:at + size], 'little')
            byte = int(round(cur / full * 255)) | (1 << (bit % 8))
            body.bin[at:at + size] = int(round(byte / 255 * full)).to_bytes(size, 'little')


def main():
    if sys.argv[1] == "--cover":   # a body that shares the plates (the hero tier): only hide what's under them
        body = Glb(sys.argv[2]); body.bin = bytearray(body.bin)
        sel, P, N = region(body)
        cover(body, sel, [int(b) for b in sys.argv[4:]]); body.save(sys.argv[3])
        print("add_backplate: %s: %d triangles hidden for bits %s" % (os.path.basename(sys.argv[3]), len(sel), sys.argv[4:]))
        return
    body_in, body_out = sys.argv[1], sys.argv[2]
    body = Glb(body_in); body.bin = bytearray(body.bin)
    sel, P, N = region(body)
    bits = []
    for path, bit in zip(sys.argv[3::2], sys.argv[4::2]):
        r = add_plate(body, sel, P, N, path, int(bit))
        print("add_backplate: %s: %s" % (os.path.basename(path), r))
        bits.append(int(bit))
    cover(body, sel, bits)
    body.save(body_out)
    print("add_backplate: %s: %d triangles under the plates hidden for bits %s" % (os.path.basename(body_out), len(sel), bits))


if __name__ == "__main__":
    main()
