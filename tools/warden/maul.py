"""Turns the Meshy war hammer (a claw hammer, once pole_convention.py has put it
in the weapon convention) into a two-handed maul: the claw is cut away, the
striking face is mirrored onto its side of the eye, and the head is enlarged.
The haft, the grip and the texture are kept.

The mirror is measured on the converted file (+Y up the haft, the head lying
along Z): the plane through the haft's axis, the face on the wider side.

Usage: python maul.py <great_hammer.glb in> <out.glb> [--grow 1.5] [--long 1.3]
"""
import sys
import numpy as np
from glbio import Glb
import gs_styles

HEAD_Y = 0.80    # the head (and the socket under it) is everything above this
FULL_Y = 0.93    # ... grown in full from here up, eased in below
EYE = 0.075      # half the eye's length along the head


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    src, dst = args[0], args[1]
    grow = float(sys.argv[sys.argv.index('--grow') + 1]) if '--grow' in sys.argv else 1.5
    long_ = float(sys.argv[sys.argv.index('--long') + 1]) if '--long' in sys.argv else 1.3
    g = Glb(src)
    prim = g.json['meshes'][0]['primitives'][0]
    at = prim['attributes']
    P = np.array(g.read(at['POSITION']), float)
    N = np.array(g.read(at['NORMAL']), float)
    UV = np.array(g.read(at['TEXCOORD_0']), float)
    I = np.array(g.read(prim['indices']), int).reshape(-1, 3)

    haft = (P[:, 1] > 0.3) & (P[:, 1] < 0.7)
    z0 = P[haft, 2].mean()                      # the haft's axis: the mirror plane
    head = P[:, 1] > HEAD_Y
    rel = P[:, 2] - z0
    # The face is the thick end (the claw tapers): the side whose head is wider across X.
    face_side = 1.0 if np.abs(P[head & (rel > EYE), 0]).max() > np.abs(P[head & (rel < -EYE), 0]).max() else -1.0
    # The whole head is made symmetric about the haft: each triangle on the claw's side of
    # the haft goes, each on the face's side is mirrored across (the eye included, so the
    # two halves meet on the plane with nothing open).
    cen = P[I].mean(1)
    side = (cen[:, 2] - z0) * face_side
    in_head = cen[:, 1] > HEAD_Y
    keep_tri = ~(in_head & (side < 0))
    copy_tri = in_head & (side >= 0)
    # The mirrored face: new vertices, the winding turned (a mirror flips it).
    ids = np.unique(I[copy_tri])
    remap = {int(v): len(P) + k for k, v in enumerate(ids)}
    P2 = P[ids].copy(); P2[:, 2] = 2 * z0 - P2[:, 2]
    N2 = N[ids].copy(); N2[:, 2] = -N2[:, 2]
    T2 = np.array([[remap[int(a)], remap[int(c)], remap[int(b)]] for a, b, c in I[copy_tri]], int)
    P = np.vstack([P, P2]); N = np.vstack([N, N2]); UV = np.vstack([UV, UV[ids]])
    tris = np.vstack([I[keep_tri], T2])

    # Grow the head: thicker and taller by `grow`, longer by `long_`, eased in over the socket.
    used = np.unique(tris)
    newidx = -np.ones(len(P), int); newidx[used] = np.arange(len(used))
    P, N, UV, tris = P[used], N[used], UV[used], newidx[tris]
    yc = P[P[:, 1] > FULL_Y, 1].mean()
    t = np.clip((P[:, 1] - HEAD_Y) / (FULL_Y - HEAD_Y), 0, 1)
    t = t * t * (3 - 2 * t)
    sx = 1 + (grow - 1) * t
    sz = 1 + (long_ - 1) * t
    P[:, 0] *= sx
    P[:, 2] = z0 + (P[:, 2] - z0) * sz
    P[:, 1] = np.where(P[:, 1] > HEAD_Y, yc + (P[:, 1] - yc) * sx, P[:, 1])
    lo = P[:, 1] < HEAD_Y + 1e-6
    P[:, 1] = np.where(lo, P[:, 1], np.maximum(P[:, 1], HEAD_Y))   # nothing pushed below the socket's start
    # Normals under a non-uniform scale: the inverse scale, renormalised.
    N[:, 0] /= sx; N[:, 1] /= sx; N[:, 2] /= sz
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)

    at['POSITION'] = g.append([tuple(p) for p in P], 5126, 'VEC3', 34962)
    g.json['accessors'][at['POSITION']]['min'] = [float(x) for x in P.min(0)]
    g.json['accessors'][at['POSITION']]['max'] = [float(x) for x in P.max(0)]
    at['NORMAL'] = g.append([tuple(n) for n in N], 5126, 'VEC3', 34962)
    at['TEXCOORD_0'] = g.append([tuple(u) for u in UV], 5126, 'VEC2', 34962)
    for k in list(at):
        if k not in ('POSITION', 'NORMAL', 'TEXCOORD_0'): at.pop(k)
    prim['indices'] = g.append([int(x) for x in tris.reshape(-1)], 5125, 'SCALAR', 34963)
    gs_styles.compact(g)
    g.save(dst)
    print(dst, 'faces', len(tris), 'face side', face_side, 'mirror z', round(z0, 4),
          'extent', [round(float(x), 3) for x in P.min(0)], [round(float(x), 3) for x in P.max(0)])


if __name__ == '__main__':
    main()
