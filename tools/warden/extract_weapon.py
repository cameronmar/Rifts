"""Extracts the sword from warden.glb into a standalone weapon GLB in
RightHand joint-local space (so the engine attaches it to the hand bone),
and writes the vertex indices of the removed geometry for the Blender step
that deletes it from the character.

Usage: python extract_weapon.py <warden.glb> <sword.glb> <sword_verts.json> [skin_uvs.json]
(skin_uvs.json from skin_verts.py: the fingers fused to the grip stay on
the body, where hands.py replaces them with a solid fist.)
"""
import json, struct, sys

src, dst, verts_json = sys.argv[1:4]
skin_uv = {tuple(p) for p in json.load(open(sys.argv[4]))} if len(sys.argv) > 4 else set()
b = open(src, 'rb').read()
jl = struct.unpack('<I', b[12:16])[0]
j = json.loads(b[20:20 + jl])
o = 20 + jl
bl = struct.unpack('<I', b[o:o + 4])[0]
data = b[o + 8:o + 8 + bl]

def acc(i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]
    n = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
    fmt, size = {5126: ('f', 4), 5125: ('I', 4), 5123: ('H', 2), 5121: ('B', 1)}[a['componentType']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); st = bv.get('byteStride', size * n)
    out = [struct.unpack_from('<%d%s' % (n, fmt), data, off + k * st) for k in range(a['count'])]
    if a.get('normalized') and fmt != 'f':
        mx = {'H': 65535.0, 'B': 255.0}[fmt]; out = [tuple(x / mx for x in t) for t in out]
    return out if n > 1 else [t[0] for t in out]

prim = j['meshes'][0]['primitives'][0]
A = prim['attributes']
P, Nrm, UV = acc(A['POSITION']), acc(A['NORMAL']), acc(A['TEXCOORD_0'])
skin_v = {v for v, t in enumerate(UV) if (round(t[0], 4), round(t[1], 4)) in skin_uv}
J, W = acc(A['JOINTS_0']), acc(A['WEIGHTS_0'])
I = acc(prim['indices'])
skin = j['skins'][0]
hand = [k for k, ni in enumerate(skin['joints']) if j['nodes'][ni]['name'] == 'RightHand'][0]
ibm = acc(skin['inverseBindMatrices'])[hand]          # column-major 4x4

def rigid(v):
    return v not in skin_v and any(J[v][c] == hand and W[v][c] > 0.999 for c in range(4))

# Connected pieces made only of rigid-to-hand vertices.
tris = [I[t:t + 3] for t in range(0, len(I), 3)]
parent = {}
def find(x):
    while parent.setdefault(x, x) != x:
        parent[x] = parent[parent[x]]; x = parent[x]
    return x
for a, bb, c in tris:
    if rigid(a) and rigid(bb) and rigid(c):
        parent[find(a)] = find(bb); parent[find(bb)] = find(c)
groups = {}
for v in parent: groups.setdefault(find(v), []).append(v)
# Everything rigid to the hand is the sword: fix_sword.py is the only step
# that makes vertices 100% RightHand (blade, crossguard, hilt).
sword = set()
for vs in groups.values(): sword.update(vs)
print("sword pieces", len(groups), "verts", len(sword))

def mul(m, v, w):
    return tuple(m[0 + r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * w for r in range(3))
order = sorted(sword); remap = {v: i for i, v in enumerate(order)}
pos = [mul(ibm, P[v], 1.0) for v in order]
nrm = []
for v in order:
    n = mul(ibm, Nrm[v], 0.0); L = sum(x * x for x in n) ** 0.5 or 1.0; nrm.append(tuple(x / L for x in n))
uv = [UV[v] for v in order]
idx = [remap[x] for t in tris if all(v in sword for v in t) for x in t]

# Texture: reuse the character's base-colour image.
mat = j['materials'][prim['material']]
img = j['images'][j['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]
ibv = j['bufferViews'][img['bufferView']]
img_bytes = data[ibv.get('byteOffset', 0):ibv.get('byteOffset', 0) + ibv['byteLength']]

def pack(fmt, rows):
    return b''.join(struct.pack('<' + fmt, *r) if isinstance(r, tuple) else struct.pack('<' + fmt, r) for r in rows)
chunks = [pack('3f', pos), pack('3f', nrm), pack('2f', uv), pack('I', idx), img_bytes]
buf = b''; views = []
for c in chunks:
    while len(buf) % 4: buf += b'\0'
    views.append({'buffer': 0, 'byteOffset': len(buf), 'byteLength': len(c)}); buf += c
mn = [min(p[k] for p in pos) for k in range(3)]; mx = [max(p[k] for p in pos) for k in range(3)]
gl = {
    'asset': {'version': '2.0', 'generator': 'tools/warden/extract_weapon.py'},
    'extras': {'attachJoint': 'RightHand', 'space': 'joint-local (raw skin units)'},
    'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'name': 'sword', 'mesh': 0}],
    'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
    'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': 0.6, 'roughnessFactor': 0.4}}],
    'textures': [{'source': 0}], 'images': [{'bufferView': 4, 'mimeType': img.get('mimeType', 'image/jpeg')}],
    'accessors': [
        {'bufferView': 0, 'componentType': 5126, 'count': len(pos), 'type': 'VEC3', 'min': mn, 'max': mx},
        {'bufferView': 1, 'componentType': 5126, 'count': len(nrm), 'type': 'VEC3'},
        {'bufferView': 2, 'componentType': 5126, 'count': len(uv), 'type': 'VEC2'},
        {'bufferView': 3, 'componentType': 5125, 'count': len(idx), 'type': 'SCALAR'}],
    'bufferViews': views, 'buffers': [{'byteLength': len(buf)}]}
js = json.dumps(gl).encode()
while len(js) % 4: js += b' '
while len(buf) % 4: buf += b'\0'
out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(buf))
out += struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(buf), 0x004E4942) + buf
open(dst, 'wb').write(out)
json.dump(order, open(verts_json, 'w'))
print("wrote", dst, len(pos), "verts", len(idx) // 3, "tris")
