"""The starting sword's own walk and run (Cameron, 15 Dec 2026: "hold his sword more outwards and natural, and
let him bend forward a bit like he is streamlining"). The stock Casual_Walk / Run_03 legs and free arm, the
trunk leaning forward over the three spine joints (the hips stay level, so the feet are untouched; the neck turns
most of it back, so he looks ahead), the right
hand carrying the blade out from the hip, point forward and away from the leg. The hand is held at WR of the
pose, moved forward and back in step with the stock arm's own swing (SWING_F of it).

Usage: python sw_walk.py <body.glb> <sockets.json> <out.glb>   (the engine plays them for the plain sword:
Simulation, playerAnim_.walkClip / runClip)
"""
import sys
import numpy as np
import gs_styles as G
from gs_styles import k
from glbio import Glb

G.GUARD_Y, G.TIP_Y = 0.15, 0.82      # sword.glb

WALK_LEAN, RUN_LEAN = 26.0, 20.0     # degrees forward (on top of each clip's own: the run already leans into it)
HEAD_UP = 0.6                        # the neck turns back this share of it, so he looks ahead, not at the ground
WR = 1.0
SWING_F, SWING_U = 0.22, 0.25        # the share of the stock arm's swing (forward/back, up/down) the sword hand keeps
KEY_EVERY = 0.07                     # seconds between keys (several to a stride)
PITCH = 0.0                          # (the forward carry tipped the blade with the swing; trailing, it stays level)
# (grip: right, up, forward from between the shoulders; blade way)
# Cameron, 15 Dec (night): "a bit bent forward and sword raised up behind his body towards his legs at the back":
# the hand behind the right hip, the blade trailing back past the legs, lifted off them and a little out.
WALK = ((0.27, -0.42, -0.20), (0.30, 0.16, -0.94))
RUN = ((0.29, -0.36, -0.30), (0.34, 0.16, -0.93))     # the arm further back on the run, the blade higher



def swing(body, src, length, base):
    """Keys for the sword hand over one loop: the pose, moved forward and back with the stock clip's own right-arm
    swing (from between the shoulders, along the way he faces), so the arm still swings in step with the legs
    (Cameron, 15 Dec: the pinned hand looked stiff)."""
    rig = G.Rig(Glb(body))
    offs = []
    n = max(8, int(round(length / KEY_EVERY)))
    ts = [length * i / n for i in range(n + 1)]
    for t in ts:
        rig.set_local(rig.local(src, t)); rig.solve()
        l, r = rig.pos('LeftArm'), rig.pos('RightArm')
        mid = (l + r) / 2
        right = r - l; right[1] = 0; right = right / np.linalg.norm(right)
        fwd = np.cross(right, [0.0, 1.0, 0.0])
        if fwd[2] < 0: fwd = -fwd                       # the clips face +Z
        h = rig.pos('RightHand') - mid
        offs.append((float(h @ fwd), float(h[1])))
    mf = sum(o[0] for o in offs) / len(offs); mu = sum(o[1] for o in offs) / len(offs)
    (g, b) = base
    keys = []
    for t, (f, u) in zip(ts, offs):
        d = SWING_F * (f - mf)
        blade = np.array([b[0], b[1] + PITCH * d, b[2]]); blade = tuple(float(x) for x in blade / np.linalg.norm(blade))
        keys.append(k(t, ((g[0], g[1] + SWING_U * (u - mu), g[2] + d), blade)))
    keys[-1] = (length,) + keys[0][1:]                  # the loop closes on its first key
    return keys, max(o[0] for o in offs) - min(o[0] for o in offs)


def clips(body):
    out = []
    for name, src, length, pose, lean in (('sw_walk', 'Casual_Walk', 4.12, WALK, WALK_LEAN), ('sw_run', 'Run_03', 0.79, RUN, RUN_LEAN)):
        keys, reach = swing(body, src, length, pose)
        print('%s: the stock arm swings %.2f m; the sword hand %.2f m' % (name, reach, reach * SWING_F))
        out.append(dict(name=name, src=[(src, 0.0, length, 1.0)], length=length, keys=keys, wr=[(0, WR)], wl=[(0, 0.0)],
                        lean=[(0, lean)], signed=True, loop=True, no_match=True, lean_head=HEAD_UP))
    return out


if __name__ == '__main__':
    G.main(clips=clips(sys.argv[1]), prefix=('sw_walk', 'sw_run'), sheath=[])
