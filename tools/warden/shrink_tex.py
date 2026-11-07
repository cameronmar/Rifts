"""Keeps only a GLB's base colour texture (the weapon shader samples nothing
else), shrunk to --tex pixels, and drops the rest - for Meshy models after
weapon_convention.py (shield_convention.py and pole_convention.py do this themselves).

Usage: python shrink_tex.py <in.glb> <out.glb> [--tex 1024]
"""
import io, sys
from PIL import Image
from glbio import Glb
import gs_styles


def shrink(g, tex=1024):
    prim = g.json['meshes'][0]['primitives'][0]
    mat = g.json['materials'][prim.get('material', 0)]
    pbr = mat.get('pbrMetallicRoughness', {})
    base = pbr.get('baseColorTexture')
    for key in ('normalTexture', 'occlusionTexture', 'emissiveTexture'): mat.pop(key, None)
    pbr.pop('metallicRoughnessTexture', None)
    pbr['metallicFactor'] = 0.0
    if base is None: return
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


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    tex = int(sys.argv[sys.argv.index('--tex') + 1]) if '--tex' in sys.argv else 1024
    g = Glb(args[0])
    shrink(g, tex)
    gs_styles.compact(g)
    g.save(args[1])
    print(args[1])
