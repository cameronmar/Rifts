"""Puts a skinned piece's joints in the body's order. The engine poses a piece
with the body's bone matrices by index, and Blender's exporter sorts sibling
joints by name, so anything round-tripped through it (decimate_piece.py,
make_lod.py) ends up driven by the wrong bones once the fingers are in the rig.

Usage: python match_joints.py <body.glb> <piece.glb> [<piece.glb> ...]
"""
import struct, sys
from glbio import Glb


def joint_names(g):
    return [g.json['nodes'][j].get('name') for j in g.json['skins'][0]['joints']]


def main():
    body = Glb(sys.argv[1])
    order = joint_names(body)
    for path in sys.argv[2:]:
        g = Glb(path)
        names = joint_names(g)
        if names == order:
            print("match_joints: %s already in order" % path); continue
        missing = sorted(set(names) - set(order))
        if missing: raise SystemExit("match_joints: %s has joints the body lacks: %s" % (path, missing))
        extra = sorted(set(order) - set(names))
        if extra: raise SystemExit("match_joints: %s lacks body joints: %s" % (path, extra))
        new_index = [order.index(n) for n in names]
        skin = g.json['skins'][0]
        nodes = {n: j for n, j in zip(names, skin['joints'])}
        ibm = g.read(skin['inverseBindMatrices'])
        ibm_by_name = dict(zip(names, ibm))
        skin['joints'] = [nodes[n] for n in order]
        g.write(skin['inverseBindMatrices'], [ibm_by_name[n] for n in order])
        for mesh in g.json['meshes']:
            for prim in mesh['primitives']:
                # (joint indices aren't floats: glbio.write doesn't take them)
                a, n, fmt, off, stride = g._layout(prim['attributes']['JOINTS_0'])
                for k in range(a['count']):
                    o = off + k * stride
                    row = struct.unpack_from('<%d%s' % (n, fmt), g.bin, o)
                    struct.pack_into('<%d%s' % (n, fmt), g.bin, o, *[new_index[j] for j in row])
        g.save(path)
        print("match_joints: %s reordered" % path)


main()
