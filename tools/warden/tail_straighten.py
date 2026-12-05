"""Straightens the end of a tail that curls round on the ground (the detailed lizardman, 2026-12-06:
Meshy followed its concept, where the tail wraps forward round the left foot).

The tail below --cut (metres, mesh space, Y up, model facing +Z) is grown from a seed point on the
tail (--seed x,y,z); it must not touch the legs below the cut. Its centre line comes from geodesic
distance to the cut ring, in slices. From the first slice lying on the ground (centre lower than
--ground), the line's heading turns smoothly (over --blend metres) to straight back (-Z), and every
vertex is carried with its slice: turned about the vertical by the heading change and moved onto the
new line. Heights stay as they were, so the tail still lies on the ground. Normals and tangents turn
too; UVs and skin weights are untouched, unless --hips: then every vertex of the moved part is
weighted 1.0 to Hips (Meshy's rig has no tail bones and spreads the tail over the legs, which would
swing a straightened tail sideways when walking).

Usage: python tail_straighten.py <in.glb> <out.glb> --seed 0,0.05,-0.6 [--cut 0.62] [--ground 0.12]
       [--blend 0.25] [--hips]
"""
import sys, math, heapq
import numpy as np
from glbio import Glb

args = sys.argv[1:]
def opt(name, default=None, cast=str):
    if name in args:
        i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return cast(v)
    return default
seed = np.array([float(x) for x in opt("--seed").split(",")])
cut = opt("--cut", 0.62, float); ground = opt("--ground", 0.12, float); blend = opt("--blend", 0.25, float)
hips = "--hips" in args
if hips: args.remove("--hips")
src, dst = args

g = Glb(src)
prim = g.json["meshes"][0]["primitives"][0]; at = prim["attributes"]
P = np.array(g.read(at["POSITION"]), float)
F = np.array(g.read(prim["indices"]), int).reshape(-1, 3)
n = len(P)

# Weld by position (UV seams split vertices), then adjacency.
key = np.round(P / 1e-5).astype(np.int64)
_, weld, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
inv = inv.ravel(); W = P[weld]
nbr = [set() for _ in range(len(W))]
for a, b, c in inv[F]:
    nbr[a].update((b, c)); nbr[b].update((a, c)); nbr[c].update((a, b))

below = W[:, 1] < cut
s0 = int(np.argmin(np.where(below, np.linalg.norm(W - seed, axis=1), 1e9)))
tail = {s0}; st = [s0]
while st:
    v = st.pop()
    for u in nbr[v]:
        if below[u] and u not in tail: tail.add(u); st.append(u)
tail = np.array(sorted(tail))
mask = np.zeros(len(W), bool); mask[tail] = True
print("tail: %d welded vertices below %.2f m (of %d)" % (len(tail), cut, len(W)))
lo, hi = W[tail].min(0), W[tail].max(0)
print("tail: bounds x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f" % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))
if hi[2] > 0.3 and (W[tail][:, 1] > 0.3).sum() > len(tail) * 0.5:
    sys.exit("tail: region looks like it took in a leg - lower --cut or move --seed")

# Geodesic distance from the cut ring.
ring = [v for v in tail if any(not below[u] for u in nbr[v])]
d = np.full(len(W), np.inf); h = []
for v in ring: d[v] = 0; heapq.heappush(h, (0.0, v))
while h:
    dv, v = heapq.heappop(h)
    if dv > d[v]: continue
    for u in nbr[v]:
        if not mask[u]: continue
        nd = dv + np.linalg.norm(W[u] - W[v])
        if nd < d[u]: d[u] = nd; heapq.heappush(h, (nd, u))
L = d[tail].max(); STEP = 0.02
nb = int(L / STEP) + 1
C = np.zeros((nb, 3)); ok = np.zeros(nb, bool)
for b in range(nb):
    sel = tail[(d[tail] >= b * STEP) & (d[tail] < (b + 1) * STEP)]
    if len(sel): C[b] = W[sel].mean(0); ok[b] = True
C = C[ok]; S = (np.arange(nb)[ok] + 0.5) * STEP
# Smooth the line a little (slices of a bent tube wobble).
Cs = C.copy()
for k in range(1, len(C) - 1): Cs[k] = (C[k - 1] + 2 * C[k] + C[k + 1]) / 4
C = Cs
print("tail: %.2f m long below the cut, %d slices" % (L, len(C)))

# Heading of each slice (horizontal), and where the tail reaches the ground.
D = np.gradient(C, S, axis=0)
head = np.arctan2(D[:, 0], D[:, 2])        # 0 = +Z (forward); straight back = pi
on = np.where(C[:, 1] < ground)[0]
if not len(on): sys.exit("tail: never lies on the ground (raise --ground)")
k0 = on[0]
back = math.pi if head[k0] >= 0 else -math.pi
print("tail: on the ground from %.2f m (centre height %.3f), heading there %.0f deg, end heading %.0f deg"
      % (S[k0], C[k0, 1], math.degrees(head[k0]), math.degrees(head[-1])))

# New heading: unwrapped original until k0, then eased to straight back; integrate the new line.
hu = np.unwrap(head)
target = hu[k0] + ((back - head[k0] + math.pi) % (2 * math.pi) - math.pi)
newh = hu.copy()
for k in range(k0, len(C)):
    t = min(1.0, (S[k] - S[k0]) / blend); t = t * t * (3 - 2 * t)
    newh[k] = hu[k0] * (1 - t) + target * t
C2 = C.copy()
for k in range(k0 + 1, len(C)):
    seg = np.hypot(*(C[k, [0, 2]] - C[k - 1, [0, 2]]))
    C2[k, 0] = C2[k - 1, 0] + seg * math.sin(newh[k])
    C2[k, 2] = C2[k - 1, 2] + seg * math.cos(newh[k])
    C2[k, 1] = C[k, 1]
dh = newh - hu
print("tail: tip moved %.2f m, from (%.2f, %.2f) to (%.2f, %.2f) in x,z" % (
    np.linalg.norm(C2[-1] - C[-1]), C[-1, 0], C[-1, 2], C2[-1, 0], C2[-1, 2]))

# Carry every (unwelded) vertex with its slice; interpolate between slice centres by distance.
def interp(arr, s):
    return np.array([np.interp(s, S, arr[:, j]) for j in range(arr.shape[1])]).T
vt = mask[inv]
idx = np.where(vt)[0]; s_v = d[inv[idx]]
moving = s_v > S[k0] - STEP
idx, s_v = idx[moving], s_v[moving]
c_old = interp(C, s_v); c_new = interp(C2, s_v); a = np.interp(s_v, S, dh)
ca, sa = np.cos(a), np.sin(a)
def turn(v):
    x, z = v[:, 0], v[:, 2]
    out = v.copy(); out[:, 0] = ca * x + sa * z; out[:, 2] = -sa * x + ca * z
    return out
P2 = P.copy(); P2[idx] = c_new + turn(P[idx] - c_old)
g.write(at["POSITION"], [tuple(map(float, p)) for p in P2])
Nn = np.array(g.read(at["NORMAL"]), float); Nn[idx] = turn(Nn[idx])
g.write(at["NORMAL"], [tuple(map(float, p)) for p in Nn])
if "TANGENT" in at:
    T = np.array(g.read(at["TANGENT"]), float); T[idx, :3] = turn(T[idx, :3])
    g.write(at["TANGENT"], [tuple(map(float, p)) for p in T])
print("tail: moved %d vertices" % len(idx))

if hips:
    skin = g.json["skins"][0]; joints = [g.json["nodes"][j].get("name") for j in skin["joints"]]
    hj = joints.index("Hips")
    Jt = [list(r) for r in g.read(at["JOINTS_0"])]; Wt = [list(r) for r in g.read(at["WEIGHTS_0"])]
    # The whole part below the cut, eased: full Hips from the ground point on, blended above it.
    for i in np.where(vt)[0]:
        t = min(1.0, d[inv[i]] / max(S[k0], 1e-3))
        w = [x * (1 - t) for x in Wt[i]]
        if hj in Jt[i]: w[Jt[i].index(hj)] += t
        else:
            k = int(np.argmin(w)); Jt[i][k] = hj; w[k] = t
        tot = sum(w); Wt[i] = [x / tot for x in w]
    import struct
    def put(i, rows):   # any component type (glbio.write takes floats only); normalized ints rescaled
        a, nn, fmt, off, stp = g._layout(i)
        mx = {'H': 65535.0, 'B': 255.0}.get(fmt) if a.get('normalized') else None
        for k, r in enumerate(rows):
            vals = [int(round(x * mx)) for x in r] if mx else ([int(x) for x in r] if fmt != 'f' else list(r))
            if mx:   # rounding must still sum to full weight
                vals[int(np.argmax(vals))] += int(mx) - sum(vals)
            struct.pack_into('<%d%s' % (nn, fmt), g.bin, off + k * stp, *vals)
    put(at["JOINTS_0"], Jt); put(at["WEIGHTS_0"], Wt)
    print("tail: weights eased onto Hips below the cut")

acc = g.json["accessors"][at["POSITION"]]
acc["min"] = [float(x) for x in P2.min(0)]; acc["max"] = [float(x) for x in P2.max(0)]
g.save(dst)
print("tail: wrote", dst)
