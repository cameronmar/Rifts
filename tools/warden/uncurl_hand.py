"""Opens the sword hand that grip_hand.py closed into a fist.

grip_hand.py bent the right hand's fingers round a grip in the mesh itself
(the rig had no finger bones). With finger bones (finger_rig.py) the fist is
a pose instead, so the mesh goes back to the open A-pose hand: this inverts
grip_hand's bend exactly - a vertex's angle round the arc's centre gives back
how far along the finger it was, its distance from the centre its offset from
the finger's centre line. Gloves bent with --also are opened with the same
frame (their own hand weights, as when they were bent).

The frame comes either from the socket grip_hand wrote (the grip's centre is
the arc's centre, its axes the hand's: everything but the finger centre line's
offset follows) or, when the socket was replaced later (the female body's is
glove-matched), from the body as it was before grip_hand ran.

Usage: python uncurl_hand.py (--socket <sockets.json> | --before <pre-grip body.glb>) <body.glb>
                             <out.glb> [<glove.glb> <out.glb> ...]
"""
import json, math, sys
from glbio import Glb, mat_inv, mat_mul
import grip_hand as gh
from grip_hand import sub, dot, cross, norm, axpy


def frame_from_socket(body, socket):
    names, ibm = gh.skin_data(body)
    h = names.index(gh.HAND)
    world = mat_mul(mat_inv(list(ibm[h])), socket)
    Y, Z, origin = norm(world[4:7]), norm(world[8:11]), world[12:15]
    wrist = mat_inv(list(ibm[h]))[12:15]
    N = [-z for z in Z]
    t = math.radians(gh.GRIP_TILT)
    Q = norm(cross(N, Y))
    # Of the two finger directions that fit the grip's tilt, the one pointing
    # from the wrist into the hand.
    prim = body.json["meshes"][0]["primitives"][0]["attributes"]
    P = body.read(prim["POSITION"]); Jn = body.read(prim["JOINTS_0"]); Wt = body.read(prim["WEIGHTS_0"])
    pts = [P[i] for i in range(len(P)) if Jn[i][max(range(4), key=lambda c: Wt[i][c])] == h]
    centre = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
    F = max(([math.sin(t) * Y[k] + s * math.cos(t) * Q[k] for k in range(3)] for s in (1, -1)),
            key=lambda f: dot(f, sub(centre, wrist)))
    A = norm(cross(F, N))
    sk = dot(sub(origin, wrist), F)
    length = sk / gh.KNUCKLE
    R = (length - sk) / math.radians(gh.CURL_DEG)
    return dict(wrist=wrist, F=F, N=N, A=A, length=length, ibm=list(ibm[h]), joint=h,
                n0=dot(sub(origin, wrist), N) - R)


def frame_from_before(before):
    fr = gh.hand_frame(before)
    fr["n0"] = gh.finger_centre(before, fr)
    return fr


def uncurl(g, fr):
    """Inverse of grip_hand.curl (joint_filter on): positions and normals."""
    prim = g.json["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"]); Nr = g.read(prim["NORMAL"])
    names, _ = gh.skin_data(g)
    h = names.index(gh.HAND)
    Jn = g.read(prim["JOINTS_0"]); Wt = g.read(prim["WEIGHTS_0"])
    F, N, A = fr["F"], fr["N"], fr["A"]
    K, R = gh.arc(fr)
    C = axpy(R, N, K)
    top = math.radians(gh.CURL_DEG) * 1.1
    P2, N2 = list(P), list(Nr)
    # Each welded position: settled now, or a list of readings to choose
    # from once its neighbours are settled (empty: take theirs).
    key = lambda i: tuple(round(c, 5) for c in P[i])
    group = {}
    for i in range(len(P)): group.setdefault(key(i), []).append(i)
    unsure = {}
    for gk, members in group.items():
        i = members[0]
        hw = max(sum(Wt[j][c] for c in range(4) if Jn[j][c] == h) for j in members)
        if hw < 0.05: continue
        d = sub(P[i], C)
        x, y = dot(d, F), dot(d, N)
        # Behind the knuckle line nothing was bent, but for fingertips bent
        # past 180 degrees (the CURL_DEG * 1.1 overshoot) just behind it.
        if x < -0.004: continue
        f = min(1.0, hw / 0.8)
        rho = math.hypot(x, y)
        best = None
        for th, n in ((math.atan2(x, -y), R - rho), (math.atan2(-x, y), R + rho)):
            th %= 2 * math.pi
            if 0 < th <= top * f + 0.01 and (best is None or abs(n) < abs(best[1])):
                best = (th, n)
        if best is None: continue
        th, n = best
        u = th / f * R
        a = dot(sub(P[i], K), A)
        q = tuple(K[k] + u * F[k] + n * N[k] + a * A[k] for k in range(3))
        if rho < 0.004:
            unsure[gk] = []        # on the arc's centre: every angle lands there
        elif x <= 0:
            unsure[gk] = [(P[i], 0.0), (q, th)]
        else:
            for j in members: P2[j], N2[j] = q, tuple(gh.rotate(list(Nr[j]), A, -th))
    near = {gk: set() for gk in unsure}
    idx = [x[0] if isinstance(x, (list, tuple)) else x for x in g.read(g.json["meshes"][0]["primitives"][0]["indices"])]
    for t in range(0, len(idx), 3):
        tri = [key(v) for v in idx[t:t + 3]]
        for v in tri:
            if v in near: near[v].update(w for w in tri if w != v)
    # Settle outward from the certain ones: a reading that keeps the edges
    # to settled neighbours their length, or the neighbours' own shift.
    while unsure:
        ready = [gk for gk in unsure if any(w not in unsure for w in near[gk])]
        if not ready: break
        for gk in ready:
            members = group[gk]
            i = members[0]
            done = [group[w][0] for w in near[gk] if w not in unsure]
            if unsure[gk]:
                err = lambda pos: sum(abs(math.dist(pos, P2[w]) - math.dist(P[i], P[w])) for w in done)
                pos, th = min(unsure[gk], key=lambda c: err(c[0]))
            else:
                # Its place along the finger is the neighbours'; it sat on
                # the finger's palm side at the arc's radius.
                u = sum(dot(sub(P2[w], K), F) for w in done) / len(done)
                a = dot(sub(P[i], K), A)
                f = min(1.0, max(sum(Wt[j][c] for c in range(4) if Jn[j][c] == h) for j in members) / 0.8)
                pos, th = tuple(K[k] + u * F[k] + R * N[k] + a * A[k] for k in range(3)), max(0.0, u / R * f)
            for j in members:
                P2[j] = pos
                if th is not None: N2[j] = tuple(gh.rotate(list(Nr[j]), A, -th))
        for gk in ready: del unsure[gk]
    moved = sum(1 for i in range(len(P)) if P2[i] != P[i])
    g.write(prim["POSITION"], P2); g.write(prim["NORMAL"], N2)
    return moved


def main():
    mode, src = sys.argv[1:3]
    rest = sys.argv[3:]
    body = Glb(rest[0])
    fr = frame_from_socket(body, json.load(open(src))["RightHand"]["matrix"]) if mode == "--socket" \
        else frame_from_before(Glb(src))
    print("uncurl: hand length %.3f m, finger line %.4f m off the palm" % (fr["length"], fr["n0"]))
    for a, b in zip(rest[::2], rest[1::2]):
        g = body if a == rest[0] else Glb(a)
        print("uncurl: opened %d vertices of %s" % (uncurl(g, fr), a))
        g.save(b)


if __name__ == "__main__":
    main()
