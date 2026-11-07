"""Makes the katana's scabbard (saya) from the katana itself: the blade's
triangles (everything past the guard), pushed out along their normals and
coloured black lacquer, so the scabbard follows the blade's curve exactly.
Its origin is its mouth (koiguchi), +Y along the blade: the left hand holds it
there in the iai draw, and on the hip it sits on KatSaya, the sheathed sword's
socket moved up the blade by the mouth's height (--from).

Usage: python saya.py <katana.glb> <out saya.glb> [--from 0.035] [--puff 0.007]
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
import gs_styles


def arg(name, default):
    return float(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default


def main():
    pos = [a for a in sys.argv[1:] if not a.startswith('--')]
    src, dst = pos[0], pos[1]
    y_from, puff = arg('--from', 0.17), arg('--puff', 0.007)
    g = Glb(src)
    prim = g.json['meshes'][0]['primitives'][0]
    P = np.array(g.read(prim['attributes']['POSITION']), float)
    N = np.array(g.read(prim['attributes']['NORMAL']), float)
    I = np.array(g.read(prim['indices']), int).reshape(-1, 3)
    keep = (P[I][:, :, 1] > y_from).all(1)
    I = I[keep]
    used = np.unique(I)
    remap = -np.ones(len(P), int); remap[used] = np.arange(len(used))
    Q = P[used] + N[used] * puff
    Q[:, 1] = np.maximum(Q[:, 1], y_from)          # the mouth stays at the guard
    Q[:, 1] += 0.01                                 # and a little proud of the blade's tip
    Q[:, 1] -= y_from                               # the origin at the mouth (where the left hand holds it)
    Nn = N[used]
    I = remap[I]
    acc = lambda rows, comp, typ, tgt=34962: g.append([tuple(r) for r in rows], comp, typ, tgt)
    prim['attributes'] = {'POSITION': acc(Q, 5126, 'VEC3'), 'NORMAL': acc(Nn, 5126, 'VEC3'),
                          'TEXCOORD_0': acc(np.full((len(Q), 2), 0.5), 5126, 'VEC2')}
    pa = g.json['accessors'][prim['attributes']['POSITION']]
    pa['min'] = Q.min(0).tolist(); pa['max'] = Q.max(0).tolist()
    prim['indices'] = g.append([int(x) for x in I.reshape(-1)], 5125, 'SCALAR', 34963)
    # Black lacquer with a little warmth.
    im = Image.new('RGB', (8, 8), (24, 18, 16))
    buf = io.BytesIO(); im.save(buf, 'PNG')
    while len(g.bin) % 4: g.bin += b'\0'
    off = len(g.bin); g.bin += buf.getvalue()
    g.json['bufferViews'].append({'buffer': 0, 'byteOffset': off, 'byteLength': len(buf.getvalue())})
    g.json['images'] = [{'bufferView': len(g.json['bufferViews']) - 1, 'mimeType': 'image/png'}]
    g.json['textures'] = [{'sampler': 0, 'source': 0}] if g.json.get('samplers') else [{'source': 0}]
    mat = g.json['materials'][0]
    mat.pop('normalTexture', None)
    mat.setdefault('pbrMetallicRoughness', {})['baseColorTexture'] = {'index': 0}
    gs_styles.compact(g)
    g.save(dst)
    print('saya: %d triangles, %.2f m long, %.3f thick' % (len(I), Q[:, 1].max(), np.ptp(Q[:, 0])))


if __name__ == '__main__':
    main()
