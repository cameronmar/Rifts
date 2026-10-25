"""Re-expresses a sword-like weapon GLB in the shared weapon convention:
grip centre at the origin, blade along +Y, edge (the crossguard's long
axis) along +Z, metres. Characters hold any weapon through their hand
socket (see grip_hand.py), so weapons no longer depend on one rig.

The blade/grip/guard are found from the shape: the long principal axis is
the blade line, the crossguard is the widest slice, the blade is the longer
side of it and the grip is the stretch just past it on the other side.
For --axe (axes, maces, hammers): the widest slice is the head, +Y points
from the grip toward it, and the grip centre sits low on the haft.
Usage: python weapon_convention.py <in.glb> <out.glb> [units_per_metre] [--axe]
"""
import math, sys
from glbio import Glb
from grip_hand import principal_axes, dot, sub, cross

args = [a for a in sys.argv[1:] if not a.startswith("--")]
axe = "--axe" in sys.argv
src, dst = args[0], args[1]
upm = float(args[2]) if len(args) > 2 else 100.0
g = Glb(src)
attr = g.json["meshes"][0]["primitives"][0]["attributes"]
P = g.read(attr["POSITION"]); Nr = g.read(attr["NORMAL"])
c, (a0, a1, a2) = principal_axes(P)


def profile(axis):
    """Positions along axis, and the blade-width of each of nb slices."""
    s = [dot(sub(p, c), axis) for p in P]
    w = [abs(dot(sub(p, c), a1)) for p in P]
    lo, hi = min(s), max(s)
    step = (hi - lo) / NB
    width = [max([w[i] for i in range(len(P)) if lo + step * b <= s[i] < lo + step * (b + 1)] or [0])
             for b in range(NB)]
    return lo, step, width


NB = 40
lo, step, width = profile(a0)
guard = max(range(NB), key=lambda b: width[b])
if axe:
    if guard < NB // 2:                   # head must be at the +axis end
        a0 = [-x for x in a0]
        lo, step, width = profile(a0)
    grip = lo + step * NB * 0.2           # in the wrap, a fifth of the way up the haft
else:
    if guard > NB // 2:                   # blade (the long side) must run toward +axis
        a0 = [-x for x in a0]
        lo, step, width = profile(a0)
        guard = max(range(NB), key=lambda b: width[b])
    # The guard's pommel-side edge, then the grip centre a third of the way to the pommel end.
    edge = guard
    while edge > 0 and width[edge - 1] > width[guard] * 0.5: edge -= 1
    guard_low = lo + step * edge
    grip = guard_low - (guard_low - lo) * 0.35
Y, Z = a0, a1
X = cross(Y, Z)
origin = [c[k] + Y[k] * grip for k in range(3)]
P2 = [tuple(dot(sub(p, origin), ax) / upm for ax in (X, Y, Z)) for p in P]
N2 = [tuple(dot(n, ax) for ax in (X, Y, Z)) for n in Nr]
g.write(attr["POSITION"], P2); g.write(attr["NORMAL"], N2)
g.json["extras"] = {"convention": "weapon: grip centre at origin, blade +Y, edge +Z, metres"}
g.save(dst)
ys = [p[1] for p in P2]
print("weapon: length %.2f m, blade to %.2f m, pommel at %.2f m" % (max(ys) - min(ys), max(ys), min(ys)))
