"""What the fallen drop (docs/LOOT.md): a struck gold coin and a tied leather pouch, each with a texture
painted here. In metres, standing on y = 0.

Usage: python make_loot.py <models/game folder>
"""
import io, json, math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def save(path, P, N, UV, I, pic, rough, metal):
    P, N, UV, I = np.array(P, '<f4'), np.array(N, '<f4'), np.array(UV, '<f4'), np.array(I, '<u2')
    buf = io.BytesIO(); pic.save(buf, 'PNG'); png = buf.getvalue()
    blob, views = b'', []
    for a, t in ((P.tobytes(), 34962), (N.tobytes(), 34962), (UV.tobytes(), 34962), (I.tobytes(), 34963), (png, None)):
        blob += b'\0' * (-len(blob) % 4)
        v = {'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(a)}
        if t: v['target'] = t
        views.append(v); blob += a
    blob += b'\0' * (-len(blob) % 4)
    J = {'asset': {'version': '2.0', 'generator': 'make_loot.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
         'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
         'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': metal, 'roughnessFactor': rough}}],
         'textures': [{'source': 0}], 'images': [{'bufferView': 4, 'mimeType': 'image/png'}],
         'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': len(P), 'type': 'VEC3', 'min': P.min(0).tolist(), 'max': P.max(0).tolist()},
                       {'bufferView': 1, 'componentType': 5126, 'count': len(N), 'type': 'VEC3'},
                       {'bufferView': 2, 'componentType': 5126, 'count': len(UV), 'type': 'VEC2'},
                       {'bufferView': 3, 'componentType': 5123, 'count': len(I), 'type': 'SCALAR'}],
         'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    j = json.dumps(J).encode(); j += b' ' * (-len(j) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 20 + len(j) + 8 + len(blob)) + struct.pack('<II', len(j), 0x4E4F534A) + j
                + struct.pack('<II', len(blob), 0x004E4942) + blob)
    print(os.path.basename(path), len(P), 'vertices', len(I) // 3, 'triangles', len(png) // 1024, 'KB picture')


def lit(height, base, deep, bright, strength):
    """A picture shaded from a height map, as if struck or stitched."""
    gy, gx = np.gradient(height)
    shade = np.clip(0.5 - (gx + gy) * strength, 0, 1)[..., None]
    c = np.where(shade < 0.5, deep + (base - deep) * shade * 2, base + (bright - base) * (shade - 0.5) * 2)
    return Image.fromarray((np.clip(c, 0, 1) * 255).astype('uint8'))


def coin(path):
    n = 256
    h = Image.new('L', (n, n), 90); d = ImageDraw.Draw(h); m = n / 2
    d.ellipse((4, 4, n - 4, n - 4), fill=190); d.ellipse((22, 22, n - 22, n - 22), fill=90)        # the rim
    for k in range(40):                                                                            # its beads
        a = 2 * math.pi * k / 40; x, y = m + 97 * math.cos(a), m + 97 * math.sin(a)
        d.ellipse((x - 4, y - 4, x + 4, y + 4), fill=170)
    pts = []                                                                                       # an eight-pointed star
    for k in range(16):
        a = math.pi * k / 8 - math.pi / 2; r = 74 if k % 2 == 0 else 30
        pts.append((m + r * math.cos(a), m + r * math.sin(a)))
    d.polygon(pts, fill=200); d.ellipse((m - 17, m - 17, m + 17, m + 17), fill=110)
    H = np.array(h.filter(ImageFilter.GaussianBlur(1.8))).astype(float) / 255
    rng = np.random.default_rng(3)
    H += np.array(Image.fromarray((rng.random((n, n)) * 255).astype('uint8')).filter(ImageFilter.GaussianBlur(2))) / 255 * 0.06
    pic = lit(H, np.array([0.86, 0.64, 0.24]), np.array([0.30, 0.17, 0.05]), np.array([1.0, 0.92, 0.62]), 5.5)
    P, N, UV, I = [], [], [], []
    S, R, T, B = 24, 0.052, 0.011, 0.004
    for y, up in ((T, 1.0), (0.0, -1.0)):
        c = len(P); P.append((0, y, 0)); N.append((0, up, 0)); UV.append((0.5, 0.5))
        for k in range(S + 1):
            a = 2 * math.pi * k / S
            P.append(((R - B) * math.cos(a), y, (R - B) * math.sin(a))); N.append((0, up, 0))
            UV.append((0.5 + 0.48 * math.cos(a), 0.5 + 0.48 * math.sin(a)))
        for k in range(S): I += [c, c + 2 + k, c + 1 + k] if up > 0 else [c, c + 1 + k, c + 2 + k]
    ring = [(R - B, T, 0.7, 0.7), (R, T - B, 0.9, 0.4), (R, B, 0.9, -0.4), (R - B, 0.0, 0.7, -0.7)]
    for (r0, y0, n0, u0), (r1, y1, n1, u1) in zip(ring[:-1], ring[1:]):
        b = len(P)
        for k in range(S + 1):
            a = 2 * math.pi * k / S; c, s = math.cos(a), math.sin(a)
            for r, y, o, u in ((r0, y0, n0, u0), (r1, y1, n1, u1)):
                P.append((r * c, y, r * s)); N.append((o * c, u, o * s)); UV.append((0.5 + 0.46 * c, 0.5 + 0.46 * s))
        for k in range(S):
            q = b + 2 * k; I += [q, q + 2, q + 1, q + 1, q + 2, q + 3]
    save(path, P, N, UV, I, pic, 0.32, 0.9)


def pouch(path):
    n = 256
    rng = np.random.default_rng(8)
    def noise(blur): return np.array(Image.fromarray((rng.random((n, n)) * 255).astype('uint8')).filter(ImageFilter.GaussianBlur(blur))).astype(float) / 255
    H = noise(1.1) * 0.35 + (noise(5) - 0.5) * 2.2
    st = Image.new('L', (n, n), 0); d = ImageDraw.Draw(st)
    for k in range(16): d.rounded_rectangle((k * 16 + 3, 170, k * 16 + 11, 174), 2, fill=255)      # the stitching
    d.rectangle((0, 62, n, 76), fill=200)                                                          # the cord
    for k in range(32): d.line((k * 8, 76, k * 8 + 8, 62), fill=110, width=2)
    S0 = np.array(st.filter(ImageFilter.GaussianBlur(0.8))).astype(float) / 255
    pic = np.array(lit(H + S0 * 0.8, np.array([0.44, 0.28, 0.16]), np.array([0.13, 0.07, 0.04]), np.array([0.74, 0.53, 0.34]), 3.0)).astype(float)
    cord = np.zeros((n, n, 1)); cord[60:78] = 1
    pic = pic * (1 - 0.45 * cord) + np.array([206, 172, 108]) * 0.45 * cord
    pic = Image.fromarray(pic.astype('uint8'))
    # (height, radius, v): a full bag drawn in at the neck and open above it.
    prof = [(0.0, 0.0, 1.0), (0.0, 0.055, 0.95), (0.012, 0.083, 0.86), (0.045, 0.100, 0.74), (0.080, 0.094, 0.62), (0.112, 0.066, 0.48),
            (0.128, 0.034, 0.34), (0.134, 0.040, 0.30), (0.141, 0.040, 0.26), (0.147, 0.033, 0.22), (0.165, 0.048, 0.12), (0.183, 0.062, 0.03), (0.172, 0.040, 0.0)]
    S = 28
    rings = []
    for y, r, v in prof:
        row = []
        for k in range(S + 1):
            a = 2 * math.pi * k / S
            fold = 0.0 if y < 0.09 else min(1.0, (y - 0.09) / 0.05) * (0.06 if 0.13 < y < 0.145 else 0.16)
            rr = r * (1 + fold * math.sin(7 * a) + 0.03 * math.sin(2 * a + 1))
            row.append((rr * math.cos(a), max(0.0, y + (0.006 * math.sin(7 * a + 1) if y > 0.16 else 0)), rr * math.sin(a), 3 * k / S, v))
        rings.append(row)
    A = np.array(rings)
    Q = A[..., :3]
    du = np.roll(Q[:, :-1], -1, 1) - np.roll(Q[:, :-1], 1, 1)
    dv = np.gradient(Q[:, :-1], axis=0)
    nn = np.cross(dv, du); nn /= np.maximum(1e-9, np.linalg.norm(nn, axis=2, keepdims=True))
    nn = np.concatenate([nn, nn[:, :1]], 1)
    nn[0] = (0, -1, 0)
    if (nn[3, :, 0] * Q[3, :, 0] + nn[3, :, 2] * Q[3, :, 2]).mean() < 0: nn[1:] = -nn[1:]
    P, N, UV, I = Q.reshape(-1, 3).tolist(), nn.reshape(-1, 3).tolist(), A[..., 3:].reshape(-1, 2).tolist(), []
    W = S + 1
    for r in range(len(prof) - 1):
        for k in range(S):
            q = r * W + k; I += [q, q + W, q + 1, q + 1, q + W, q + W + 1]
    save(path, P, N, UV, I, pic, 0.85, 0.0)


if __name__ == '__main__':
    coin(os.path.join(sys.argv[1], 'coin.glb'))
    pouch(os.path.join(sys.argv[1], 'pouch.glb'))
