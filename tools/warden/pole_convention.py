"""Re-expresses a long-hafted weapon GLB (Meshy image-to-3D: a spear, a pollaxe,
a Dane axe, a staff) in the weapon convention: +Y along the haft toward the
head (the end whose slices are widest), the grip a given distance up from the
butt at the origin, the head's broad side facing +Z (so its edge lies along
X... the cutting plane is YZ), metres. Only the base colour texture is kept,
shrunk to --tex.

Usage: python pole_convention.py <in.glb> <out.glb> <length m> <grip from the butt, m> [--tex 1024]
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
import gs_styles


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    src, dst, length, grip = args[0], args[1], float(args[2]), float(args[3])
    tex = int(sys.argv[sys.argv.index('--tex') + 1]) if '--tex' in sys.argv else 1024
    g = Glb(src)
    prim = g.json['meshes'][0]['primitives'][0]
    P = np.array(g.read(prim['attributes']['POSITION']), float)
    N = np.array(g.read(prim['attributes']['NORMAL']), float)
    c = P.mean(0)
    w, v = np.linalg.eigh(np.cov((P - c).T))
    axis = v[:, 2]
    s = (P - c) @ axis
    # The head: the end whose quarter is widest.
    lo, hi = s.min(), s.max()
    def width(sel):
        Q = P[sel] - c
        Q = Q - np.outer(Q @ axis, axis)
        return np.linalg.norm(Q, axis=1).max() if sel.any() else 0
    if width(s < lo + 0.2 * (hi - lo)) > width(s > hi - 0.2 * (hi - lo)): axis = -axis; s = -s; lo, hi = -hi, -lo
    # The head's broad side: the widest direction across the top fifth.
    top = s > hi - 0.2 * (hi - lo)
    Q = (P[top] - c); Q = Q - np.outer(Q @ axis, axis)
    w2, v2 = np.linalg.eigh(np.cov(Q.T))
    broad = v2[:, 2]
    zax = broad - (broad @ axis) * axis    # the head's broad axis along +Z, like a sword's guard
    zax /= np.linalg.norm(zax)
    xax = np.cross(axis, zax)
    R = np.stack([xax, axis, zax])         # rows: new x, y, z
    k = length / (hi - lo)
    O = (P - c) @ R.T * k
    O[:, 1] -= O[:, 1].min() + grip        # the butt at -grip, the grip at 0
    cx = O[np.abs(O[:, 1]) < 0.2]
    if len(cx): O[:, 0] -= cx[:, 0].mean(); O[:, 2] -= cx[:, 2].mean()
    g.write(prim['attributes']['POSITION'], [tuple(p) for p in O])
    g.write(prim['attributes']['NORMAL'], [tuple(x / max(np.linalg.norm(x), 1e-9)) for x in N @ R.T])
    mat = g.json['materials'][prim.get('material', 0)]
    pbr = mat.get('pbrMetallicRoughness', {})
    base = pbr.get('baseColorTexture')
    for key in ('normalTexture', 'occlusionTexture', 'emissiveTexture'): mat.pop(key, None)
    pbr.pop('metallicRoughnessTexture', None)
    pbr['metallicFactor'] = 0.0
    if base is not None:
        img = g.json['images'][g.json['textures'][base['index']]['source']]
        bv = g.json['bufferViews'][img['bufferView']]
        o = bv.get('byteOffset', 0)
        im = Image.open(io.BytesIO(bytes(g.bin[o:o + bv['byteLength']]))).convert('RGB').resize((tex, tex), Image.LANCZOS)
        out = io.BytesIO(); im.save(out, 'JPEG', quality=88); data = out.getvalue()
        while len(g.bin) % 4: g.bin += b'\0'
        off = len(g.bin); g.bin += data
        g.json['bufferViews'].append({'buffer': 0, 'byteOffset': off, 'byteLength': len(data)})
        img['bufferView'] = len(g.json['bufferViews']) - 1; img['mimeType'] = 'image/jpeg'
        t = g.json['textures'][base['index']]
        g.json['images'] = [img]; t['source'] = 0; g.json['textures'] = [t]; base['index'] = 0
    gs_styles.compact(g)
    g.save(dst)
    print(dst, 'extent', [round(float(x), 3) for x in O.min(0)], [round(float(x), 3) for x in O.max(0)])


if __name__ == '__main__':
    main()
