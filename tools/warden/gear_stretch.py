"""Edge-stretch audit for a gear piece posed by the body's clips.

Gear pieces share the body's skeleton but carry no clips of their own, so
stretch.py (which plays a file's own actions) sees nothing to pose. This
skins the piece with every clip of the body file, exactly as the engine
does (linear blend, joint world * inverse bind), and reports per clip the
worst growth of any triangle edge and how many edges grow by more than
5 cm / 10 cm (absolute, so tiny edges don't dominate), plus which joints
own the worst edges.

Usage: python gear_stretch.py <body.glb> <piece.glb> [--frames N]
"""
import collections, sys
from glbio import Glb, mat_mul
from sword_audit import Rig


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    frames = int(sys.argv[sys.argv.index("--frames") + 1]) if "--frames" in sys.argv else 12
    rig = Rig(Glb(args[0]))
    g = Glb(args[1]); J = g.json
    prim = J["meshes"][0]["primitives"][0]
    P = g.read(prim["attributes"]["POSITION"]); Jn = g.read(prim["attributes"]["JOINTS_0"])
    W = g.read(prim["attributes"]["WEIGHTS_0"]); idx = g.read(prim["indices"])
    names = [J["nodes"][j]["name"] for j in J["skins"][0]["joints"]]
    ibm = g.read(J["skins"][0]["inverseBindMatrices"])
    edges = set()
    for t in range(0, len(idx) - 2, 3):
        a, b, c = idx[t], idx[t + 1], idx[t + 2]
        for e in ((a, b), (b, c), (c, a)): edges.add((min(e), max(e)))
    edges = sorted(edges)

    def skin(world):
        M = [mat_mul(world(n), list(ibm[k])) for k, n in enumerate(names)]
        out = []
        for p, j, w in zip(P, Jn, W):
            x = y = z = 0.0
            for c in range(4):
                if w[c] <= 0: continue
                m = M[j[c]]
                x += w[c] * (m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12])
                y += w[c] * (m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13])
                z += w[c] * (m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14])
            out.append((x, y, z))
        return out

    def length(Q, e):
        a, b = Q[e[0]], Q[e[1]]
        return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2) ** 0.5

    rest = skin(rig.world("", 0.0))
    rl = [length(rest, e) for e in edges]
    dom = [names[j[max(range(4), key=lambda c: w[c])]] for j, w in zip(Jn, W)]
    for clip in rig.anims:
        dur = rig.duration(clip)
        worst = [0.0] * len(edges)
        for s in range(frames + 1):
            Q = skin(rig.world(clip, dur * s / frames))
            for i, e in enumerate(edges):
                worst[i] = max(worst[i], length(Q, e) - rl[i])
        bad = [i for i, r in enumerate(worst) if r > 0.05]
        owners = collections.Counter(dom[edges[i][0]] for i in bad).most_common(3)
        print("%-26s max +%.2f m  >5cm %4d  >10cm %4d  %s" % (clip, max(worst), len(bad),
              sum(1 for r in worst if r > 0.10), owners if bad else ""), flush=True)


if __name__ == "__main__":
    main()
