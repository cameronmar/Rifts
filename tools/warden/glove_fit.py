"""Fits a Meshy gauntlet or cestus (a right hand: cuff down, fingers +Y, the
back of the hand toward --back, thumb to the left of the back) onto the
body's bare hand in the bind pose, and skins it like a glove piece: each
vertex copies the skin weights of the nearest bare-hand / forearm vertex, so
the fingers bend with the hand's finger joints (the engine poses a piece
with the body's joint count through Renderer::drawPlayerGear's glove path).

  --mode glove   the model's fingers are open (a gauntlet): fitted to the
                 open bind-pose hand, fingertips to fingertips
  --mode mitt    a closed fist (a cestus): rigid on the hand (the fingers
                 stay curled while it's worn), sized to the curled fist
  --wrist F      where the wrist is, as a fraction of the model's height
  --side r|l     which hand (the left takes the same right-hand model,
                 mirrored by the fit)

The skin, joints and nodes come from a template gear piece of the same body
(its joint count matches the body's). Only the base colour texture is kept.

Usage: python glove_fit.py <model.glb> <base_color.png> <template piece.glb> <body.glb> <out.glb>
        [--mode glove] [--back +z] [--wrist 0.4] [--side r] [--tex 512] [--fit 1.04]
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
import gs_styles


def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def unit(v): return v / np.linalg.norm(v)


def main():
    pos = [a for a in sys.argv[1:] if not a.startswith('--')]
    flags = {sys.argv[i] for i in range(len(sys.argv)) if sys.argv[i].startswith('--')}
    vals = {sys.argv[i + 1] for i in range(len(sys.argv) - 1) if sys.argv[i] in flags}
    src, tex_png, template, body, dst = [p for p in pos if p not in vals][:5]
    mode = arg('--mode', 'glove')
    back = arg('--back', '+z')
    wrist_f = float(arg('--wrist', '0.4'))
    side = arg('--side', 'r')
    fit = float(arg('--fit', '1.04'))
    S = 'Right' if side == 'r' else 'Left'

    # ---- the bare hand in the body's mesh space ----
    b = Glb(body)
    J = b.json
    sk = J['skins'][0]
    names = [J['nodes'][j]['name'] for j in sk['joints']]
    ibm = np.array(b.read(sk['inverseBindMatrices']), float).reshape(-1, 4, 4).transpose(0, 2, 1)
    prim = J['meshes'][0]['primitives'][0]
    BP = np.array(b.read(prim['attributes']['POSITION']), float)
    BJ = np.array(b.read(prim['attributes']['JOINTS_0']), int)
    BW = np.array(b.read(prim['attributes']['WEIGHTS_0']), float)
    def wsum(joints):
        idx = [names.index(n) for n in joints if n in names]
        return sum((BW * (BJ == i)).sum(1) for i in idx)
    fingers = [S + d + k for d in ('Thumb', 'Index', 'Middle', 'Ring', 'Pinky') for k in ('1', '2')]
    hand_w = wsum([S + 'Hand'] + fingers)
    arm_w = hand_w + wsum([S + 'ForeArm'])
    H = BP[hand_w > 0.5]
    wrist = np.linalg.inv(ibm[names.index(S + 'Hand')])[:3, 3]
    d = np.linalg.norm(H - wrist, axis=1)
    far = H[d > np.percentile(d, 90)]
    a = unit(far.mean(0) - wrist)
    hand_len = ((H - wrist) @ a).max()
    T = BP[wsum([S + 'Thumb1', S + 'Thumb2']) > 0.5].mean(0) - wrist
    T = unit(T - (T @ a) * a)
    # The back of the hand: -(T x a) for the right; the left is its mirror image, so +(T x a).
    X, Y, Z = -T, a, -np.cross(T, a) * (1 if side == 'r' else -1)
    # The hand's middle across its width and depth, near the knuckles.
    mid_band = H[np.abs((H - wrist) @ a - 0.45 * hand_len) < 0.12 * hand_len]
    c = mid_band.mean(0) - wrist
    cx, cz = c @ X, c @ Z
    depth = np.ptp((mid_band - wrist) @ Z)
    width = np.ptp((mid_band - wrist) @ X)
    print('%s hand: %.3f long, %.3f wide, %.3f deep (body units); mirrored frame: %s' %
          (S, hand_len, width, depth, np.linalg.det(np.stack([X, Y, Z])) < 0))

    # ---- the model, in its own hand frame (back +Z, fingers +Y) ----
    g = Glb(src)
    mp = g.json['meshes'][0]['primitives'][0]
    P = np.array(g.read(mp['attributes']['POSITION']), float)
    N = np.array(g.read(mp['attributes']['NORMAL']), float)
    UV = np.array(g.read(mp['attributes']['TEXCOORD_0']), float)
    I = np.array(g.read(mp['indices']), int).reshape(-1, 3)
    bv = {'+z': [0, 0, 1], '-z': [0, 0, -1], '+x': [1, 0, 0], '-x': [-1, 0, 0]}[back]
    bv = np.array(bv, float)
    R = np.stack([np.cross([0, 1.0, 0], bv), [0, 1.0, 0], bv])
    Q = P @ R.T
    Nm = N @ R.T
    y0, y1 = Q[:, 1].min(), Q[:, 1].max()
    Hm = y1 - y0
    wy = y0 + wrist_f * Hm
    # Past the wrist: fingertips to fingertips (glove), or round the curled fist (mitt).
    reach = hand_len * fit if mode == 'glove' else hand_len * 0.62 * fit
    k = reach / (y1 - wy)
    mband = Q[np.abs(Q[:, 1] - (wy + 0.45 * (y1 - wy))) < 0.12 * (y1 - wy)]
    mc = (mband.min(0) + mband.max(0)) / 2
    Q = (Q - [mc[0], wy, mc[2]]) * k
    off = [cx, 0.0, cz - (0.18 * depth if mode == 'mitt' else 0.0)]   # a fist sits toward the palm
    W = wrist + np.outer(Q[:, 0] + off[0], X) + np.outer(Q[:, 1], Y) + np.outer(Q[:, 2] + off[2], Z)
    Nw = np.outer(Nm[:, 0], X) + np.outer(Nm[:, 1], Y) + np.outer(Nm[:, 2], Z)
    Nw /= np.linalg.norm(Nw, axis=1, keepdims=True) + 1e-9
    if np.linalg.det(np.stack([X, Y, Z])) < 0: I = I[:, ::-1]   # a mirror turns the winding
    print('model: %.3f across, %.3f deep at the knuckles (hand %.3f x %.3f)' %
          (np.ptp(mband[:, 0]) * k, np.ptp(mband[:, 2]) * k, width, depth))

    # ---- skin weights: the nearest bare arm vertex ----
    A = np.where(arm_w > 0.5)[0]
    BA = BP[A]
    nn = np.concatenate([np.argmin(((W[i:i + 2000, None, :] - BA[None]) ** 2).sum(2), 1) for i in range(0, len(W), 2000)])
    src_v = A[nn]
    GJ = BJ[src_v].copy()
    GW = BW[src_v].copy()
    if mode == 'mitt':
        # Rigid on the hand past the wrist (the fingers' joints would bend it).
        hi = names.index(S + 'Hand')
        past = (W - wrist) @ Y > 0.0
        GJ[past] = [hi, 0, 0, 0]
        GW[past] = [1.0, 0, 0, 0]

    # ---- write it into the template's skin ----
    t = Glb(template)
    tp = t.json['meshes'][0]['primitives'][0]
    acc = lambda rows, comp, typ, tgt=34962: t.append([tuple(r) for r in rows], comp, typ, tgt)
    tp['attributes'] = {
        'POSITION': acc(W, 5126, 'VEC3'),
        'NORMAL': acc(Nw, 5126, 'VEC3'),
        'TEXCOORD_0': acc(UV, 5126, 'VEC2'),
        'COLOR_0': acc(np.tile([0, 0, 0, 1.0], (len(W), 1)), 5126, 'VEC4'),
        'JOINTS_0': acc(GJ, 5123, 'VEC4'),
        'WEIGHTS_0': acc(GW, 5126, 'VEC4'),
    }
    pa = t.json['accessors'][tp['attributes']['POSITION']]
    pa['min'] = W.min(0).tolist(); pa['max'] = W.max(0).tolist()
    tp['indices'] = t.append([int(x) for x in I.reshape(-1)], 5125, 'SCALAR', 34963)
    im = Image.open(tex_png).convert('RGB')
    size = int(arg('--tex', '512'))
    im = im.resize((size, size), Image.LANCZOS)
    buf = io.BytesIO(); im.save(buf, 'JPEG', quality=88)
    while len(t.bin) % 4: t.bin += b'\0'
    off_b = len(t.bin); t.bin += buf.getvalue()
    t.json['bufferViews'].append({'buffer': 0, 'byteOffset': off_b, 'byteLength': len(buf.getvalue())})
    t.json['images'] = [{'bufferView': len(t.json['bufferViews']) - 1, 'mimeType': 'image/jpeg'}]
    t.json['textures'] = [{'sampler': 0, 'source': 0}]
    mat = t.json['materials'][0]
    mat.pop('normalTexture', None)
    mat['pbrMetallicRoughness']['baseColorTexture'] = {'index': 0}
    for nd in t.json['nodes']:
        if 'mesh' in nd: nd['name'] = dst.replace('\\', '/').split('/')[-1][:-4]
    gs_styles.compact(t)
    t.save(dst)
    print('wrote', dst, len(W), 'vertices')


if __name__ == '__main__':
    main()
