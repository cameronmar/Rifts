"""The loyalists' steel baton (the opening fight): a ribbed grip with a guard ring, two tapering steel
sections and a rounded tip. In metres, gripped at the origin with +Y along it, as the swords are.
The engine tints it (Renderer, batonModel_), so it has no pictures.

Usage: python make_baton.py <out.glb>
"""
import json, math, struct, sys
import numpy as np

SIDES = 14
# (y, radius): a hard edge is the same height twice.
PROFILE = [(-0.115, 0.0), (-0.115, 0.019), (-0.10, 0.021), (-0.10, 0.0165)]
for k in range(6):                                   # the grip's ribs
    y = -0.095 + k * 0.028
    PROFILE += [(y, 0.0165), (y + 0.005, 0.0185), (y + 0.018, 0.0185), (y + 0.023, 0.0165)]
PROFILE += [(0.075, 0.0165), (0.075, 0.026), (0.085, 0.026), (0.085, 0.0145), (0.285, 0.0135), (0.285, 0.0112),
            (0.50, 0.0102), (0.50, 0.0135), (0.512, 0.0155), (0.526, 0.0135), (0.534, 0.0)]


def main():
    P, N, I = [], [], []
    for (y0, r0), (y1, r1) in zip(PROFILE[:-1], PROFILE[1:]):
        if abs(y1 - y0) < 1e-9 and abs(r1 - r0) < 1e-9: continue
        n = np.array([y1 - y0, -(r1 - r0)]); n = n / np.linalg.norm(n)
        base = len(P)
        for k in range(SIDES + 1):
            a = 2 * math.pi * k / SIDES
            c, s = math.cos(a), math.sin(a)
            for y, r in ((y0, r0), (y1, r1)):
                P.append((r * c, y, r * s)); N.append((n[0] * c, n[1], n[0] * s))
        for k in range(SIDES):
            q = base + 2 * k
            I += [q, q + 1, q + 2, q + 2, q + 1, q + 3]
    P, N, I = np.array(P, '<f4'), np.array(N, '<f4'), np.array(I, '<u2')
    uv = np.zeros((len(P), 2), '<f4')
    blob, views = b'', []
    for a, target in ((P, 34962), (N, 34962), (uv, 34962), (I, 34963)):
        blob += b'\0' * (-len(blob) % 4)
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': a.nbytes, 'target': target})
        blob += a.tobytes()
    blob += b'\0' * (-len(blob) % 4)
    acc = [{'bufferView': 0, 'componentType': 5126, 'count': len(P), 'type': 'VEC3', 'min': P.min(0).tolist(), 'max': P.max(0).tolist()},
           {'bufferView': 1, 'componentType': 5126, 'count': len(N), 'type': 'VEC3'},
           {'bufferView': 2, 'componentType': 5126, 'count': len(uv), 'type': 'VEC2'},
           {'bufferView': 3, 'componentType': 5123, 'count': len(I), 'type': 'SCALAR'}]
    J = {'asset': {'version': '2.0', 'generator': 'make_baton.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
         'nodes': [{'mesh': 0, 'name': 'baton'}],
         'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3}]}],
         'accessors': acc, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    j = json.dumps(J).encode(); j += b' ' * (-len(j) % 4)
    with open(sys.argv[1], 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(blob)))
        f.write(struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(blob), 0x004E4942) + blob)
    print('baton: %d vertices, %d triangles, %.2f m' % (len(P), len(I) // 3, P[:, 1].max() - P[:, 1].min()))


if __name__ == '__main__':
    main()
