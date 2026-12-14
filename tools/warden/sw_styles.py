"""The one-handed sword with nothing in the other hand: the Warden's Blade a new character starts with.
It had only the clip library's stock swings (a slash, "Attack", "Thrust_Slash" and a jump), so the
starting sword moved nothing like the weapons with styles of their own (Cameron, 29 Nov: "fix ... sword
animations"). Cinematic moves, not a historical school:
  sw_cut     forehand, from over the right shoulder down across to the left hip
  sw_back    backhand, on from there: up and across to the right
  sw_lunge   finisher: drawn back by the hip, then everything behind a long thrust
  sw_heavy   the held blow: coiled, raised, brought down through the target
The hips lead, the shoulders follow, the free hand counterbalances, and every move starts from and
settles back into the standing idle. Engine: ONE_HANDED_SET (SimShared.h's kOneHandedMoves holds the
same times).

Every key here, for both hands, is laid out along the way the character FACES (right, up, forward from
between the shoulders), not the chest, which turns 40 degrees either way through a cut.

Usage: python sw_styles.py <body.glb> <sockets.json> <out.glb> [--only ...]
"""
import numpy as np
import gs_styles as G
import mag_styles as M            # settle(): the free hand's wrist kept straight, its reach real
from gs_styles import k
from fst_styles import L, UP, FWD

G.GUARD_Y, G.TIP_Y = 0.15, 0.82      # sword.glb

CLIPS = []
IDLE = [('Idle_Life', 0.0, 3.0, 1.0)]
REST = ((0.25, -0.46, 0.12), (0.25, -0.40, 0.88))      # low at the right side, point forward and out

# The free hand: before the chest, thrown back and out as the blade goes through, forward to aim.
CHEST = ((-0.16, -0.12, 0.30), UP, FWD)
OUT = ((-0.44, -0.16, -0.04), (0.2, 0.9, 0.3), (-0.6, 0.0, 0.8))
AIM = ((-0.14, 0.00, 0.46), UP, FWD)


def facing(spec, sock, sock_l, rig):
    """Turns the keys (laid out along the character's facing) into the chest's frame at each key's time."""
    _t, _o, _e, rep, _s = M._build(rig, spec, sock, sock_l)
    def turn(t, vecs):
        _mid, frame = rep['frames'][min(len(rep['frames']) - 1, int(round(t * G.FPS)))]
        return [None if v is None else tuple(float(x) for x in frame.T @ np.array([-v[0], v[1], v[2]])) for v in vecs]
    for field in ('keys', 'left'):
        spec[field] = [(key[0], *turn(key[0], key[1:])) for key in spec[field]]


def build(rig, spec, sock, sock_l):
    if not spec.get('faced'):
        facing(spec, sock, sock_l, rig)
        M.settle(spec, sock, sock_l, rig)
        spec['faced'] = True
    return M._build(rig, spec, sock, sock_l)
G.build = build


def move(name, length, keys, left, hit, cancel, twist, bend=None, ease0=0.35, **body):
    wr = [(0, ease0), (0.08, 1.0), (cancel, 1.0), (length, 0.0)]
    CLIPS.append(dict(name='sw_' + name, src=IDLE, length=length, keys=keys, left=left, edge='auto', signed=True, ahead={},
                      wr=wr, wl=[(0, 0.35), (0.12, 1.0), (cancel, 1.0), (length, 0.0)], twist=twist, lean=bend or [(0, 0)],
                      events=[('trail_on', hit[0] - 0.06), ('hit_open', hit[0]), ('hit_close', hit[1]),
                              ('trail_off', hit[1] + 0.06), ('cancel_open', cancel)], body=body))


LOW_LEFT = ((-0.26, -0.36, 0.30), (-0.80, -0.45, 0.38))
move('cut', 1.20,
     [k(0, REST), k(0.22, ((0.28, 0.16, -0.04), (0.35, 0.72, -0.60))), k(0.28, ((0.28, 0.18, -0.04), (0.35, 0.72, -0.60))),
      k(0.40, ((0.20, 0.08, 0.40), (0.40, 0.65, 0.65))), k(0.47, ((0.04, -0.12, 0.54), (-0.15, -0.10, 0.98))),
      k(0.58, LOW_LEFT), k(0.74, ((-0.28, -0.38, 0.26), (-0.86, -0.42, 0.28))), k(1.20, REST)],
     [L(0, *CHEST), L(0.26, *AIM), L(0.50, *OUT), L(0.74, *OUT), L(1.20, *CHEST)],
     (0.38, 0.55), 0.72, [(0, 0), (0.24, 30), (0.28, 31), (0.56, -30), (0.74, -27), (1.20, 0)],
     bend=[(0, 0), (0.26, -5), (0.50, 5), (1.20, 0)],
     step='Left', stride=0.32, drop=0.10, shift=0.15, lean=7, hips=0.5)
move('back', 1.15,
     [k(0, LOW_LEFT), k(0.18, ((-0.26, -0.20, 0.20), (-0.75, 0.15, -0.62))), k(0.24, ((-0.26, -0.18, 0.20), (-0.75, 0.18, -0.62))),
      k(0.36, ((-0.02, -0.08, 0.50), (-0.55, 0.10, 0.83))), k(0.44, ((0.22, 0.04, 0.50), (0.45, 0.25, 0.86))),
      k(0.56, ((0.50, 0.16, 0.20), (0.90, 0.40, -0.10))), k(0.72, ((0.50, 0.18, 0.10), (0.80, 0.48, -0.36))), k(1.15, REST)],
     [L(0, *CHEST), L(0.22, ((-0.04, -0.14, 0.26)), UP, FWD), L(0.48, *OUT), L(0.72, *OUT), L(1.15, *CHEST)],
     (0.33, 0.52), 0.70, [(0, -14), (0.20, -32), (0.24, -33), (0.54, 30), (0.72, 26), (1.15, 0)],
     step='Right', stride=0.28, drop=0.10, shift=0.14, lean=6, hips=0.5)
move('lunge', 1.65,
     [k(0, REST), k(0.32, ((0.30, -0.20, -0.16), (-0.10, 0.06, 0.99))), k(0.48, ((0.31, -0.20, -0.20), (-0.10, 0.06, 0.99))),
      k(0.66, ((0.06, -0.02, 0.78), (0.0, 0.02, 1.0))), k(0.94, ((0.06, -0.04, 0.76), (0.0, -0.02, 1.0))), k(1.65, REST)],
     [L(0, *CHEST), L(0.34, *AIM), L(0.48, *AIM), L(0.66, *OUT), L(0.96, *OUT), L(1.65, *CHEST)],
     (0.56, 0.74), 1.15, [(0, 0), (0.34, 36), (0.48, 38), (0.66, -36), (0.96, -32), (1.65, 0)],
     bend=[(0, 0), (0.40, -6), (0.66, 6), (1.0, 4), (1.65, 0)],
     step='Left', stride=0.46, drop=0.18, shift=0.24, lean=10, hips=0.55, base=0.05)
move('heavy', 2.20,
     [k(0, REST), k(0.42, ((0.34, -0.26, -0.16), (0.55, 0.10, -0.83))), k(0.72, ((0.26, 0.36, -0.06), (0.25, 0.60, -0.76))),
      k(0.90, ((0.24, 0.40, -0.08), (0.22, 0.56, -0.80))), k(1.03, ((0.12, 0.26, 0.42), (0.12, 0.72, 0.68))),
      k(1.10, ((0.02, -0.06, 0.58), (-0.05, -0.06, 1.0))), k(1.22, ((-0.10, -0.50, 0.42), (-0.30, -0.78, 0.55))),
      k(1.52, ((-0.11, -0.52, 0.40), (-0.32, -0.80, 0.50))), k(2.20, REST)],
     [L(0, *CHEST), L(0.50, *AIM), L(0.90, ((-0.18, 0.22, 0.34)), UP, FWD), L(1.14, *OUT), L(1.52, *OUT), L(2.20, *CHEST)],
     (1.00, 1.20), 1.50, [(0, 0), (0.42, 36), (0.90, 42), (1.18, -34), (1.52, -30), (2.20, 0)],
     bend=[(0, 0), (0.42, 6), (0.90, -12), (1.18, 18), (1.52, 15), (2.20, 0)],
     step='Left', stride=0.44, drop=0.18, shift=0.20, lean=9, hips=0.55, base=0.07)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('sw_',), sheath=[])
