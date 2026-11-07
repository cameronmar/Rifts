"""Fits a gauntlet or cestus (Meshy image-to-3D: a right hand, cuff down,
fingers up +Y) onto the body's right hand, rigidly on the RightHand joint
(the hands have no finger joints).

Writes the model in metres with its origin at the wrist (+Y toward the
fingers, +Z the back of the hand, -X the thumb), and a `GauntletR` socket
on RightHand in the body's sockets file. The game mirrors it for the left
hand, the way it mirrors the right-hand grip.

The model's own axes are given by --back (which of +x,-x,+z,-z is the back
of its hand); --len is its length in metres (cuff to fingertips); --over how
far the cuff runs up the forearm past the wrist (metres).

Usage: python gauntlet_fit.py <model.glb> <out.glb> <body.glb> <sockets.json> --back +z --len 0.30 --over 0.10
"""
import json, sys
import numpy as np
from glbio import Glb


def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def unit(v): return v / np.linalg.norm(v)


def hand_frame(body, sockets):
    """The right hand in its joint's local space: the wrist (joint origin),
    the hand's axis, the thumb and the units per metre."""
    g = Glb(body)
    J = g.json
    sk = J['skins'][0]
    names = [J['nodes'][j]['name'] for j in sk['joints']]
    ji = names.index('RightHand')
    ibm = np.array(g.read(sk['inverseBindMatrices'])[ji], float).reshape(4, 4).T
    prim = J['meshes'][0]['primitives'][0]
    P = np.array(g.read(prim['attributes']['POSITION']), float)
    Jt = np.array(g.read(prim['attributes']['JOINTS_0']), int)
    W = np.array(g.read(prim['attributes']['WEIGHTS_0']), float)
    w = (W * (Jt == ji)).sum(1)
    H = P[w > 0.6]
    Hl = (ibm @ np.c_[H, np.ones(len(H))].T).T[:, :3]
    sock = json.load(open(sockets))
    M = np.array(sock['RightHand']['matrix'], float).reshape(4, 4).T
    per_m = np.linalg.norm(M[:3, 0])                 # joint units per metre
    grip = M[:3, 3]
    thumb = unit(M[:3, 1])
    c = Hl.mean(0)
    axis = unit(c)                                   # wrist (origin) toward the hand's middle
    w_, v_ = np.linalg.eigh(np.cov(Hl.T))
    a = v_[:, 2] * np.sign(v_[:, 2] @ axis)
    length = (Hl @ a).max() / per_m
    return Hl, a, thumb, grip, per_m, length, sock


def main():
    src, dst, body, sockets = [a for a in sys.argv[1:] if not a.startswith('--') and not a[0] in '+-0123456789'][:4]
    back = arg('--back', '+z')
    length = float(arg('--len', '0.30'))
    over = float(arg('--over', '0.10'))
    Hl, a, thumb, grip, per_m, hand_len, sock = hand_frame(body, sockets)
    # The socket's frame in joint space: Y the hand's axis, X away from the thumb, Z = X x Y (the back).
    Y = a
    X = unit(-(thumb - (thumb @ Y) * Y))
    Z = np.cross(X, Y)
    palm = grip - (grip @ Y) * Y
    print('hand %.3f m long; back . palm-side %.2f (want < 0)' % (hand_len, unit(palm) @ Z))
    if unit(palm) @ Z > 0:                       # the thumb axis came out mirrored
        X = -X; Z = np.cross(X, Y)
    S = np.eye(4)
    S[:3, 0], S[:3, 1], S[:3, 2] = X * per_m, Y * per_m, Z * per_m
    S[:3, 3] = 0.0
    sock['GauntletR'] = {'joint': 'RightHand', 'matrix': [float(x) for x in S.T.reshape(-1)]}
    json.dump(sock, open(sockets, 'w'), indent=1)

    # The model: its back axis to +Z, fingers +Y, metres, the wrist at the origin.
    g = Glb(src)
    prim = g.json['meshes'][0]['primitives'][0]
    P = np.array(g.read(prim['attributes']['POSITION']), float)
    N = np.array(g.read(prim['attributes']['NORMAL']), float)
    b = {'+z': [0, 0, 1], '-z': [0, 0, -1], '+x': [1, 0, 0], '-x': [-1, 0, 0]}[back]
    b = np.array(b, float)
    R = np.stack([np.cross([0, 1.0, 0], b), [0, 1.0, 0], b])    # rows: new X, Y, Z in model coords
    Q = P @ R.T
    Nn = N @ R.T
    y0, y1 = Q[:, 1].min(), Q[:, 1].max()
    k = length / (y1 - y0)
    mid = (Q[:, [0, 2]].min(0) + Q[:, [0, 2]].max(0)) / 2
    Q = (Q - [mid[0], y0, mid[1]]) * k
    Q[:, 1] -= over                                  # the cuff runs back over the forearm
    g.write(prim['attributes']['POSITION'], [tuple(r) for r in Q])
    g.write(prim['attributes']['NORMAL'], [tuple(r) for r in Nn])
    for nd in g.json['nodes']:
        for key in ('rotation', 'scale', 'translation', 'matrix'): nd.pop(key, None)
    g.save(dst)
    print('model: %.2f m, %.2f m past the wrist (hand %.2f m); width %.3f, depth %.3f' %
          (length, length - over, hand_len, np.ptp(Q[:, 0]), np.ptp(Q[:, 2])))


if __name__ == '__main__':
    main()
