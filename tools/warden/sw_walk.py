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

# Per clip: (lean deg, head-up share, swing forward share, swing up share, blade tip-up per metre of swing,
#            blade tip-forward per metre of swing, (grip, blade way)).  Grip: right, up, forward from between the
#            shoulders; blade way the same axes.
# The walk (Cameron, 15 Dec night: "walk naturally with the sword pointed down with fluid movement"): upright
# (a stock walk's own posture and 3 degrees), the arm hanging easy at his side with the blade pointing down, a little
# out from the leg and forward; the hand keeps most of the stock arm's swing, and the tip trails the swing
# (pendulum), so the sword sways with the stride instead of being carried.
WALK = dict(wrist=20.0, lean=3.0, head=0.6, swing_f=0.65, swing_u=0.45, pitch=0.0, sway=-0.9,
            pose=((0.28, -0.505, 0.02), (0.25, -0.85, 0.45)))   # (the blade down and forward, as a relaxed wrist holds it)
# The run (15 Dec, late: "the sword and arm placement during the full run, its bent backwards unnaturally"): the
# old pose held the hand 0.30 m behind the shoulders with little swing, so the upper arm sat 60-84 degrees behind
# the trunk all stride (past a shoulder's easy reach back, and the stock run swings -56..+20).  Now the hand
# rides at the stock run's own mean, keeping most of its swing (shoulder -51..-4, the elbow pointing back), the
# blade hanging down beside the leg and trailing back as the arm swings back; a forward lean of 14.
RUN = dict(wrist=20.0, lean=14.0, head=0.6, swing_f=0.7, swing_u=0.4, pitch=0.0, sway=0.0,
           pose=((0.29, -0.40, 0.02), (0.25, -0.55, -0.80)))
WR = 1.0
KEY_EVERY = 0.07                     # seconds between keys (several to a stride)


def swing(body, src, length, c):
    """Keys for the sword hand over one loop: the pose, moved forward and back with the stock clip's own right-arm
    swing (from between the shoulders, along the way he faces), so the arm still swings in step with the legs;
    the blade tips up (pitch) and forward (sway) with the hand's travel."""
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
    (g, b) = c['pose']
    keys = []
    for t, (f, u) in zip(ts, offs):
        d = c['swing_f'] * (f - mf)
        blade = np.array([b[0], b[1] + c['pitch'] * d, b[2] + c['sway'] * d]); blade = tuple(float(x) for x in blade / np.linalg.norm(blade))
        keys.append(k(t, ((g[0], g[1] + c['swing_u'] * (u - mu), g[2] + d), blade)))
    keys[-1] = (length,) + keys[0][1:]                  # the loop closes on its first key
    return keys, max(o[0] for o in offs) - min(o[0] for o in offs)


# The female body's arm is shorter: the same hand point is out of its reach (pulls, the wrist wrung 180).
WALK_F_POSE = ((0.26, -0.46, 0.02), (0.25, -0.85, 0.45))   # (her shorter arm: no pulls, elbow bend 34-37)


def clips(body):
    out = []
    import os, json
    if 'warden_f' in body.replace('\\', '/').split('/')[-1]: WALK['pose'] = WALK_F_POSE
    if os.environ.get('SW_WALK_POSE'): WALK['pose'] = tuple(tuple(v) for v in json.loads(os.environ['SW_WALK_POSE']))   # (a search)
    if os.environ.get('SW_RUN'): RUN.update(json.loads(os.environ['SW_RUN']))   # (a search: any RUN keys)
    for name, src, length, c in (('sw_walk', 'Casual_Walk', 4.12, WALK), ('sw_run', 'Run_03', 0.79, RUN)):
        keys, reach = swing(body, src, length, c)
        print('%s: the stock arm swings %.2f m; the sword hand %.2f m' % (name, reach, reach * c['swing_f']))
        out.append(dict(name=name, src=[(src, 0.0, length, 1.0)], length=length, keys=keys, wr=[(0, WR)], wl=[(0, 0.0)],
                        lean=[(0, c['lean'])], signed=True, loop=True, no_match=True, lean_head=c['head'], hinge=True, wrist=(c['wrist'], c['wrist'] + 15.0) if c.get('wrist') else None))
    return out


if __name__ == '__main__':
    G.main(clips=clips(sys.argv[1]), prefix=('sw_walk', 'sw_run'), sheath=[])
