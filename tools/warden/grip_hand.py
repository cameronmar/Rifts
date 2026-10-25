"""Closes the sword hand around a grip and writes the weapon socket.

Meshy's rig has no finger bones and the A-pose hands are open, so the
fingers are curled into a fist in the mesh itself: past the knuckle line,
each finger is bent along a circular arc (constant curvature, so fingers
keep their length), with every vertex keeping its offset from the
finger's centre line in the arc's local frame. The thumb sits above the
knuckle line and stays out. The grip's axis is the arc's centre line.

The socket is where a weapon's grip goes, in the hand joint's local space
(column-major 4x4). Weapon files share one convention: grip centre at the
origin, blade along +Y, edge along +Z, metres. The engine draws a weapon
with jointWorld(hand) * socket.

Gear that covers the hand (gloves) must get the same curl: pass it with
--also, and it is bent with the body's hand frame.
Usage: python grip_hand.py <body.glb> <out.glb> <sockets.json> [--also gear.glb out.glb ...]
"""
import json, math, sys
from glbio import Glb, mat_inv, mat_mul

HAND = "RightHand"
KNUCKLE = 0.53      # knuckle line, as a fraction of the hand's length from the wrist
CURL_DEG = 165.0    # total bend at the fingertips
GRIP_TILT = 20.0    # grip runs diagonally across the palm toward the index finger


def sub(a, b): return [a[k] - b[k] for k in range(3)]
def dot(a, b): return sum(a[k] * b[k] for k in range(3))
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
def norm(a):
    n = math.sqrt(dot(a, a)); return [x / n for x in a]
def axpy(s, a, b): return [s * a[k] + b[k] for k in range(3)]


def rotate(v, axis, ang):
    """Rodrigues rotation of vector v about unit axis."""
    c, s = math.cos(ang), math.sin(ang)
    return [v[k] * c + cross(axis, v)[k] * s + axis[k] * dot(axis, v) * (1 - c) for k in range(3)]


def principal_axes(pts):
    c = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
    C = [[sum((p[a] - c[a]) * (p[b] - c[b]) for p in pts) / len(pts) for b in range(3)] for a in range(3)]
    out = []
    for _ in range(3):
        v = [1.0, 0.31, 0.17]
        for _ in range(300):
            v = norm([sum(C[a][b] * v[b] for b in range(3)) for a in range(3)])
        lam = sum(v[a] * sum(C[a][b] * v[b] for b in range(3)) for a in range(3))
        out.append(v)
        C = [[C[a][b] - lam * v[a] * v[b] for b in range(3)] for a in range(3)]
    return c, out


def skin_data(g):
    J = g.json
    skin = J["skins"][0]
    names = [J["nodes"][i]["name"] for i in skin["joints"]]
    return names, g.read(skin["inverseBindMatrices"])


def hand_frame(body):
    """Wrist, finger (F), palm-normal (N) and knuckle-axis (A) directions,
    hand length, and the hand joint's inverse bind matrix - all in the
    mesh's bind space."""
    names, ibm = skin_data(body)
    h = names.index(HAND)
    prim = body.json["meshes"][0]["primitives"][0]["attributes"]
    P = body.read(prim["POSITION"]); Jn = body.read(prim["JOINTS_0"]); Wt = body.read(prim["WEIGHTS_0"])
    pts = [P[i] for i in range(len(P)) if Jn[i][max(range(4), key=lambda c: Wt[i][c])] == h]
    wrist = mat_inv(list(ibm[h]))[12:15]
    centre, (F, _, N) = principal_axes(pts)
    if dot(sub(centre, wrist), F) < 0: F = [-x for x in F]
    body_mid = [sum(p[k] for p in P) / len(P) for k in range(3)]
    # A-pose palms face the body: the palm normal points toward its midline.
    if (body_mid[0] - wrist[0]) * N[0] < 0: N = [-x for x in N]
    N = norm(sub(N, [F[k] * dot(N, F) for k in range(3)]))
    A = norm(cross(F, N))          # rotating F about A turns it toward the palm
    length = sorted(dot(sub(p, wrist), F) for p in pts)[int(len(pts) * 0.97)]
    return dict(wrist=wrist, F=F, N=N, A=A, length=length, ibm=list(ibm[h]), joint=h)


def finger_centre(g, fr):
    """Palm-normal offset of the fingers' centre line (median over the
    vertices past the knuckles)."""
    prim = g.json["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"])
    W, F, N, L = fr["wrist"], fr["F"], fr["N"], fr["length"]
    ns = sorted(dot(sub(p, W), N) for p in P
                if KNUCKLE * L < dot(sub(p, W), F) < L * 1.05 and abs(dot(sub(p, W), fr["A"])) < 0.09
                and abs(dot(sub(p, W), N)) < 0.05)
    return ns[len(ns) // 2]


def arc(fr):
    """Knuckle point on the finger centre line and the arc radius."""
    sk = KNUCKLE * fr["length"]
    radius = (fr["length"] - sk) / math.radians(CURL_DEG)
    return axpy(fr["n0"], fr["N"], axpy(sk, fr["F"], fr["wrist"])), radius


def curl(g, fr, joint_filter=True):
    """Bends finger vertices of g (positions + normals) around the grip."""
    prim = g.json["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"]); Nr = g.read(prim["NORMAL"])
    names, _ = skin_data(g)
    h = names.index(HAND)
    Jn = g.read(prim["JOINTS_0"]); Wt = g.read(prim["WEIGHTS_0"])
    W, F, N, A = fr["wrist"], fr["F"], fr["N"], fr["A"]
    K, R = arc(fr)
    moved = 0
    P2, N2 = list(P), list(Nr)
    for i, p in enumerate(P):
        hw = sum(Wt[i][c] for c in range(4) if Jn[i][c] == h)
        if joint_filter and hw < 0.05: continue
        d = sub(p, K)
        u, n, a = dot(d, F), dot(d, N), dot(d, A)
        if u <= 0: continue
        th = min(u / R, math.radians(CURL_DEG) * 1.1)   # the longest fingertips stop short of a spiral
        # Bend in proportion to how much the vertex follows the hand, so the
        # wrist and finger roots blend instead of tearing at a weight cutoff.
        if joint_filter: th *= min(1.0, hw / 0.8)
        Fl = [F[k] * math.cos(th) + N[k] * math.sin(th) for k in range(3)]   # local finger direction
        Nl = [-F[k] * math.sin(th) + N[k] * math.cos(th) for k in range(3)]  # local palm normal
        centre = [K[k] + R * math.sin(th) * F[k] + R * (1 - math.cos(th)) * N[k] for k in range(3)]
        P2[i] = tuple(centre[k] + n * Nl[k] + a * A[k] for k in range(3))
        N2[i] = tuple(rotate(list(Nr[i]), A, th))
        moved += 1
    g.write(prim["POSITION"], P2); g.write(prim["NORMAL"], N2)
    return moved


def socket(fr):
    """Grip frame in the hand joint's local space."""
    F, N, A = fr["F"], fr["N"], fr["A"]
    K, R = arc(fr)
    origin = axpy(R, N, K)                            # centre of the fingers' arc
    # The blade leaves on the thumb side: the knuckle axis's end that
    # points forward (+Z, where the character faces), tilted toward the
    # fingers because the grip crosses the palm diagonally.
    side = A if A[2] > 0 else [-x for x in A]
    t = math.radians(GRIP_TILT)
    Y = norm([side[k] * math.cos(t) + F[k] * math.sin(t) for k in range(3)])
    Z = [-x for x in N]                               # edge leads with the back of the hand
    Z = norm(sub(Z, [Y[k] * dot(Z, Y) for k in range(3)]))
    X = cross(Y, Z)
    world = X + [0] + Y + [0] + Z + [0] + origin + [1]
    return mat_mul(fr["ibm"], world)


def main():
    body_in, body_out, sockets_out = sys.argv[1:4]
    body = Glb(body_in)
    fr = hand_frame(body)
    fr["n0"] = finger_centre(body, fr)
    print("grip: hand length %.3f m, knuckles at %.3f m" % (fr["length"], KNUCKLE * fr["length"]))
    print("grip: curled %d body vertices" % curl(body, fr))
    body.save(body_out)
    extra = sys.argv[4:]
    if extra and extra[0] == "--also":
        it = iter(extra[1:])
        for src, dst in zip(it, it):
            g = Glb(src)
            print("grip: curled %d vertices of %s" % (curl(g, fr), src))
            g.save(dst)
    json.dump({"RightHand": {"joint": HAND, "matrix": socket(fr)}}, open(sockets_out, "w"), indent=1)
    print("grip: wrote", sockets_out)


if __name__ == "__main__":
    main()
