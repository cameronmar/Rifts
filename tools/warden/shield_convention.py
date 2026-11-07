"""Re-expresses a shield GLB (Meshy image-to-3D) in the off-hand convention:
the grip at the origin, just behind the boss; the shield's up along +Y; its
face (the side the boss bulges toward) along +Z; metres. The left hand holds
it through the mirrored hand socket, like a sword held in the left hand (the
face takes the edge's place, out past the knuckles). Every shield in
docs/weapon_styles/02_SWORD_AND_SHIELD.md (buckler, scutum, Viking round
shield) is centre-gripped.

Only the base colour texture is kept (the weapon shader samples nothing else),
shrunk to --tex pixels.

Usage: python shield_convention.py <in.glb> <out.glb> <size in metres (its height)> [--tex 1024]
"""
import io, sys
import numpy as np
from PIL import Image
from glbio import Glb
import gs_styles


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    src, dst, size = args[0], args[1], float(args[2])
    tex = int(sys.argv[sys.argv.index('--tex') + 1]) if '--tex' in sys.argv else 1024
    g = Glb(src)
    prim = g.json['meshes'][0]['primitives'][0]
    P = np.array(g.read(prim['attributes']['POSITION']), float)
    N = np.array(g.read(prim['attributes']['NORMAL']), float)
    c = (P.min(0) + P.max(0)) / 2
    Q = P - c
    # The thinnest axis is the face's normal; up stays the model's up.
    w, v = np.linalg.eigh(np.cov(Q.T))
    n = v[:, 0]
    up = np.array([0, 1.0, 0]); up = up - (up @ n) * n; up /= np.linalg.norm(up)
    # Front: the boss bulges out at the centre.
    d = Q @ n
    r = np.linalg.norm(Q - np.outer(d, n), axis=1)
    centre = r < 0.18 * r.max()
    if np.percentile(d[centre], 95) < -np.percentile(-d[centre], 95): n = -n
    if abs(np.percentile(d[centre], 98)) < abs(np.percentile(d[centre], 2)): n = -n
    right = np.cross(up, n)
    R = np.stack([right, up, n])          # rows: new x, y, z
    Q = Q @ R.T
    k = size / (Q[:, 1].max() - Q[:, 1].min())
    Q *= k
    # The grip: behind the boss, a few centimetres back from the board.
    back = Q[:, 2].min()
    Q[:, 2] -= back - 0.035
    Q[:, 0] -= (Q[:, 0].max() + Q[:, 0].min()) / 2
    Q[:, 1] -= (Q[:, 1].max() + Q[:, 1].min()) / 2
    g.write(prim['attributes']['POSITION'], [tuple(p) for p in Q])
    g.write(prim['attributes']['NORMAL'], [tuple(x / max(np.linalg.norm(x), 1e-9)) for x in N @ R.T])
    # Base colour only, smaller.
    mat = g.json['materials'][prim.get('material', 0)]
    pbr = mat.get('pbrMetallicRoughness', {})
    base = pbr.get('baseColorTexture')
    for key in ('normalTexture', 'occlusionTexture', 'emissiveTexture'):
        mat.pop(key, None)
    pbr.pop('metallicRoughnessTexture', None)
    pbr['metallicFactor'] = 0.0
    if base is not None:
        img = g.json['images'][g.json['textures'][base['index']]['source']]
        bv = g.json['bufferViews'][img['bufferView']]
        o = bv.get('byteOffset', 0)
        im = Image.open(io.BytesIO(bytes(g.bin[o:o + bv['byteLength']]))).convert('RGB')
        im = im.resize((tex, tex), Image.LANCZOS)
        out = io.BytesIO(); im.save(out, 'JPEG', quality=88)
        data = out.getvalue()
        while len(g.bin) % 4: g.bin += b'\0'
        off = len(g.bin); g.bin += data
        g.json['bufferViews'].append({'buffer': 0, 'byteOffset': off, 'byteLength': len(data)})
        img['bufferView'] = len(g.json['bufferViews']) - 1
        img['mimeType'] = 'image/jpeg'
    used = {g.json['textures'][base['index']]['source']} if base is not None else set()
    # Drop the other images and textures (remap the base colour's).
    keep_tex = base['index'] if base is not None else None
    if keep_tex is not None:
        t = g.json['textures'][keep_tex]
        g.json['images'] = [g.json['images'][t['source']]]
        t['source'] = 0
        g.json['textures'] = [t]
        base['index'] = 0
    gs_styles.compact(g)
    g.save(dst)
    print(dst, 'size', [round(float(x), 3) for x in (Q.max(0) - Q.min(0))], 'scale', round(k, 3))


if __name__ == '__main__':
    main()
