"""Casting styles (docs/CINEMATIC.md section I): how each element's spells are thrown.

Water flows, wind whips round, earth stomps: see each one below. Fire is thrown with punches. Spells leave the left hand (the right holds the weapon), so
every blow is the left fist's, driven from the hips, with the weapon arm pulled back as it
lands. The bigger the spell, the longer and lower the wind-up:
  mag_fire_jab, mag_fire_hook, mag_fire_drive   Ember Spark's combo (bullet)
  mag_fire_lash    Flame Lash (bolt): an overhand thrown like a whip
  mag_fire_rise    Cinderstorm (spikes): gathered low, an uppercut
  mag_fire_sweep   Pyroclasm (wave): coiled across the body, a wide backfist
  mag_fire_cataclysm  Inferno Cataclysm (ultimate): gathered, raised, slammed down
Empty-handed, either fist or both: jab, mag_fire_cross (the right), mag_fire_twin (both) for
Ember Spark; mag_fire_lash; and both fists for the rest (rise2, sweep2, cataclysm2).

The hands are keyed as in fst_styles.py ("blade" is the left thumb's axis, "edge" the way
the knuckles face). hit_open/hit_close time the body drive (and the engine's cineWarp): the
spell leaves between them - SimShared.h's cast tables hold that time.

Usage: python mag_styles.py <body.glb> <sockets.json> <out.glb> [--only ...]
"""
import numpy as np
import gs_styles as G
from gs_styles import k
from fst_styles import L, UP, FWD, FLAT_L

G.GUARD_Y, G.TIP_Y = 0.12, 0.85      # the one-handed sword, for the audit

CLIPS = []
ELEMENT = 'fire'
# The idle the game stands in. Not Idle_02, which the weapon scripts build on: its feet are 43 cm apart
# (30 here) and its toes 4-6 cm off the ground, so the front foot looked lifted through a whole move.
IDLE = [('Idle_Life', 0.0, 3.0, 1.0)]

# The weapon: low at the right side, its point forward and out; pulled back as a blow lands.
REST = ((0.25, -0.46, 0.12), (0.25, -0.40, 0.88))
BACK = ((0.30, -0.44, 0.00), (0.25, -0.30, 0.92))
# The left fist up before the chest.
GUARD = ((-0.14, -0.04, 0.32), UP, FWD)
DOWN = (0.0, -0.6, 0.8)


# weapon_frame: which column of its matrix is the edge.
EDGE = [i for i in range(3) if abs(G.weapon_frame(np.zeros(3), np.array([0.0, 1, 0]), np.array([0.0, 0, 1]))[2, i]) > 0.99][0]


def settle(spec, sock, sock_l, rig, passes=8, bend=25.0):
    """Moves the fists' keys to where the arms can really put them, and turns each toward a straight
    wrist (at most `bend` degrees). gs_styles.py pulls a hand that's out of reach in toward the chest
    without reporting a miss, and its "edge" isn't the hand's own axis (the socket sits at an angle
    in the fist), so a pose that reads well on paper can still wring the wrist. The left hand always;
    the right too when nothing's in it (spec['bare']). `ahead` keys are measured along the
    character's own facing, not the chest's, which is 40 degrees round as a blow lands."""
    full = dict(spec, wl=[(0, 1.0)], wr=[(0, 1.0)])   # the first and last poses too, where the arms ease in and out
    hands = [('Left', 'left', sock_l, spec['ahead'])]
    if spec.get('bare'): hands.append(('Right', 'keys', sock, spec['ahead_r']))
    for _ in range(passes):
        for _side, field, _sk, _ahead in hands: full[field] = spec[field]
        times, out, _e, rep, _s = _build(rig, full, sock, sock_l)
        for side, field, sk, ahead in hands:
            keys = []
            for t, pos, blade, edge in spec[field]:
                i = min(len(times) - 1, int(round(t * G.FPS)))
                rig.L = {n: [out[i][n][0], out[i][n][1], rig.base[n][2]] for n in out[i]}
                rig.solve()
                mid, frame = rep['frames'][i]
                held = rig.W[rig.index[side + 'Hand']] @ sk
                fist = frame.T @ (held[:3, 3] - mid)
                world = ahead.get(t)
                if world is not None:
                    # A blow: straight ahead, the arm out from its own shoulder (as long as it goes,
                    # if that's short of the mark).
                    at = mid + np.array([-world[0], world[1], world[2]])
                    sh = rig.pos(side + 'Arm')
                    arm = np.linalg.norm(rig.pos(side + 'ForeArm') - sh) + np.linalg.norm(rig.pos(side + 'Hand') - rig.pos(side + 'ForeArm'))
                    palm = np.linalg.norm(held[:3, 3] - rig.pos(side + 'Hand'))
                    at = sh + (at - sh) * min(1.0, (arm * 0.955 + palm * 0.8) / np.linalg.norm(at - sh))
                    pos = tuple(float(x) for x in frame.T @ (at - mid))
                elif abs(times[i] - t) < 0.02 and np.linalg.norm(fist - np.array(pos)) > 0.05:
                    pos = tuple(float(x) for x in fist)      # (a key between two frames reads a little off)
                swing, _t = rig.swing_twist(side)
                if swing > bend:
                    # The hand turned back toward the forearm's line by the excess (its roll kept).
                    h = rig.index[side + 'Hand']
                    axis = G.unit(rig.base[h][0])
                    P = rig.W[rig.parent[h]][:3, :3]; P = P / np.linalg.norm(P, axis=0)
                    d = G.quat_to_m(G.unit(rig.L[h][1])) @ G.quat_to_m(G.unit(rig.base[h][1])).T
                    turn = G.rot_between(d @ axis, axis)
                    ang = np.arccos(np.clip((np.trace(turn) - 1) / 2, -1, 1))
                    w = np.array([turn[2, 1] - turn[1, 2], turn[0, 2] - turn[2, 0], turn[1, 0] - turn[0, 1]])
                    if ang > 1e-4:
                        part = P @ G.axis_angle(w, min(ang, np.radians(swing - bend + 4))) @ P.T
                        S = part @ held[:3, :3]
                        S = frame.T @ (S / np.linalg.norm(S, axis=0))
                        blade, edge = tuple(S[:, 1]), tuple(S[:, EDGE])
                keys.append((t, pos, blade, edge))
            spec[field] = keys
    return spec


_build = G.build
def build(rig, spec, sock, sock_l):
    if not spec.get('settled'):
        settle(spec, sock, sock_l, rig)
        spec['settled'] = True
    return _build(rig, spec, sock, sock_l)
G.build = build


def fire(name, length, left, right, hit, cancel, twist, bend=None, ahead=None, **body):
    """The arms ease in from, and out to, the idle's own. ahead: {time: (right, up, forward)}, the left
    hand's keys measured from between the shoulders along the character's own facing (settle)."""
    ease = [(0, 0.35), (0.08, 1.0), (cancel, 1.0), (length, 0.0)]
    CLIPS.append(dict(name='mag_%s_%s' % (ELEMENT, name), src=IDLE, length=length, keys=right, left=left, edge='auto',
                      wr=ease, wl=ease, twist=twist, lean=bend or [(0, 0)], signed=True, ahead=ahead or {},
                      events=[('hit_open', hit[0]), ('hit_close', hit[1]), ('cancel_open', cancel)], body=body))


# --- Ember Spark: jab, rising hook, the straight with everything behind it ---
fire('jab', 0.80,
     [L(0, *GUARD), L(0.10, (-0.20, -0.08, 0.10), UP, FWD), L(0.24, (-0.10, 0.04, 0.60), FLAT_L, FWD),
      L(0.40, (-0.11, 0.02, 0.52), FLAT_L, FWD), L(0.80, *GUARD)],
     [k(0, REST), k(0.10, REST), k(0.24, BACK), k(0.80, REST)],
     (0.16, 0.28), 0.46, [(0, 0), (0.10, -14), (0.25, 24), (0.42, 14), (0.80, 0)],
     ahead={0.24: (-0.06, 0.03, 0.80), 0.40: (-0.07, 0.01, 0.66)},
     step='Left', stride=0.22, drop=0.07, shift=0.10, lean=5)
fire('hook', 0.95,
     [L(0, *GUARD), L(0.16, (-0.26, -0.30, 0.06), (-0.2, 0.9, 0.3), FWD), L(0.34, (-0.16, 0.12, 0.50), (0.8, 0.5, 0.0), (0.1, 0.5, 0.85)),
      L(0.50, (-0.12, 0.20, 0.44), (0.8, 0.5, 0.0), (0.1, 0.6, 0.8)), L(0.95, *GUARD)],
     [k(0, REST), k(0.16, REST), k(0.34, BACK), k(0.95, REST)],
     (0.25, 0.40), 0.58, [(0, 0), (0.16, -24), (0.36, 32), (0.54, 20), (0.95, 0)],
     ahead={0.34: (-0.04, 0.10, 0.46), 0.50: (0.02, 0.28, 0.42)},
     step='Left', stride=0.20, drop=0.09, shift=0.10, lean=3)
fire('drive', 1.35,
     [L(0, *GUARD), L(0.34, (-0.28, -0.02, -0.02), UP, FWD), L(0.42, (-0.28, -0.02, -0.03), UP, FWD),
      L(0.60, (-0.10, 0.02, 0.62), FLAT_L, FWD), L(0.84, (-0.10, 0.00, 0.58), FLAT_L, FWD), L(1.35, *GUARD)],
     [k(0, REST), k(0.36, ((0.20, -0.36, 0.24), (0.20, -0.30, 0.93))), k(0.60, BACK), k(0.84, BACK), k(1.35, REST)],
     (0.50, 0.66), 0.92, [(0, 0), (0.36, -34), (0.42, -35), (0.62, 38), (0.86, 30), (1.35, 0)],
     ahead={0.60: (-0.04, 0.02, 0.90), 0.84: (-0.04, 0.00, 0.84)},
     step='Left', stride=0.34, drop=0.13, shift=0.17, lean=9)

# --- Flame Lash: the arm thrown over like a whip ---
fire('lash', 1.30,
     [L(0, *GUARD), L(0.34, (-0.28, 0.34, -0.02), (0.2, 0.5, -0.8), (0.0, 0.8, 0.5)), L(0.42, (-0.28, 0.36, -0.04), (0.2, 0.5, -0.8), (0.0, 0.8, 0.5)),
      L(0.60, (-0.16, 0.06, 0.58), (0.6, 0.6, 0.4), DOWN), L(0.80, (-0.06, -0.26, 0.46), (0.6, 0.4, 0.6), DOWN), L(1.30, *GUARD)],
     [k(0, REST), k(0.40, ((0.20, -0.36, 0.24), (0.20, -0.30, 0.93))), k(0.62, BACK), k(0.84, BACK), k(1.30, REST)],
     (0.50, 0.68), 0.88, [(0, 0), (0.40, -30), (0.62, 34), (0.84, 26), (1.30, 0)], bend=[(0, 0), (0.40, -8), (0.62, 10), (0.95, 4), (1.30, 0)],
     ahead={0.60: (-0.06, 0.08, 0.80), 0.80: (0.02, -0.36, 0.60)},
     step='Left', stride=0.28, drop=0.11, shift=0.14, lean=7)

# --- Cinderstorm: the heat gathered down by the hip, then the uppercut ---
fire('rise', 1.65,
     [L(0, *GUARD), L(0.40, (-0.24, -0.50, 0.08), (0.4, 0.8, 0.3), (0.0, -0.3, 1.0)), L(0.68, (-0.26, -0.52, 0.04), (0.4, 0.8, 0.3), (0.0, -0.3, 1.0)),
      L(0.90, (-0.17, 0.14, 0.48), (0.9, 0.2, 0.0), (0.0, 0.9, 0.4)), L(1.10, (-0.10, 0.40, 0.30), (0.9, 0.0, 0.2), (0.0, 1.0, 0.2)), L(1.65, *GUARD)],
     [k(0, REST), k(0.60, ((0.24, -0.40, 0.20), (0.25, -0.30, 0.92))), k(0.92, BACK), k(1.14, BACK), k(1.65, REST)],
     (0.80, 0.98), 1.18, [(0, 0), (0.40, -32), (0.68, -38), (0.92, 32), (1.14, 24), (1.65, 0)],
     bend=[(0, 0), (0.40, 20), (0.68, 24), (0.95, -6), (1.20, -4), (1.65, 0)],
     ahead={0.90: (-0.06, 0.10, 0.50), 1.10: (-0.06, 0.60, 0.34)},
     step='Left', stride=0.26, drop=0.10, shift=0.12, lean=2, base=0.09)

# --- Pyroclasm: coiled across the body, then everything in front swept ---
fire('sweep', 1.95,
     [L(0, *GUARD), L(0.50, (0.16, 0.02, 0.28), (0.1, 1.0, 0.1), (0.9, 0.0, 0.4)), L(0.84, (0.18, 0.04, 0.26), (0.1, 1.0, 0.1), (0.9, 0.0, 0.4)),
      L(1.06, (-0.14, 0.06, 0.56), (0.1, 1.0, 0.0), (-0.3, 0.0, 1.0)), L(1.24, (-0.50, 0.04, 0.30), (0.0, 1.0, 0.1), (-1.0, 0.0, 0.2)),
      L(1.40, (-0.52, 0.02, 0.22), (0.0, 1.0, 0.1), (-1.0, 0.0, 0.1)), L(1.95, *GUARD)],
     [k(0, REST), k(0.60, ((0.28, -0.42, 0.04), (0.40, -0.40, 0.82))), k(1.10, REST), k(1.40, BACK), k(1.95, REST)],
     (0.98, 1.20), 1.42, [(0, 0), (0.50, 34), (0.84, 42), (1.20, -36), (1.40, -30), (1.95, 0)],
     ahead={1.06: (0.00, 0.06, 0.80), 1.24: (-0.62, 0.06, 0.50), 1.40: (-0.80, 0.04, 0.12)},
     step='Left', stride=0.24, drop=0.14, shift=0.12, lean=5, base=0.10)

# --- Inferno Cataclysm: drawn up off the ground, held overhead, slammed down ---
fire('cataclysm', 2.90,
     [L(0, *GUARD), L(0.60, (-0.20, -0.58, 0.16), (0.4, 0.8, 0.3), (0.0, -0.5, 0.9)), L(0.95, (-0.22, -0.58, 0.14), (0.4, 0.8, 0.3), (0.0, -0.5, 0.9)),
      L(1.15, (-0.14, 0.05, 0.42), (0.4, 0.8, 0.3), (0.0, 0.6, 0.8)), L(1.45, (-0.16, 0.50, 0.06), (0.8, 0.0, 0.3), (0.0, 1.0, 0.0)), L(1.78, (-0.16, 0.52, 0.02), (0.8, 0.0, 0.3), (0.0, 1.0, 0.0)),
      L(2.00, (-0.15, 0.02, 0.56), (0.9, 0.2, 0.2), DOWN), L(2.14, (-0.14, -0.34, 0.46), (0.9, 0.2, 0.2), (0.0, -0.9, 0.4)),
      L(2.40, (-0.14, -0.36, 0.44), (0.9, 0.2, 0.2), (0.0, -0.9, 0.4)), L(2.90, *GUARD)],
     [k(0, REST), k(0.80, ((0.28, -0.44, 0.10), (0.35, -0.40, 0.85))), k(1.50, ((0.34, -0.30, 0.06), (0.50, -0.30, 0.81))),
      k(2.05, BACK), k(2.40, BACK), k(2.90, REST)],
     (1.90, 2.12), 2.44, [(0, 0), (0.60, -24), (0.95, -28), (1.45, -34), (1.78, -38), (2.06, 34), (2.40, 28), (2.90, 0)],
     bend=[(0, 0), (0.60, 26), (0.95, 30), (1.45, -8), (1.78, -12), (2.10, 22), (2.40, 18), (2.90, 0)],
     ahead={2.00: (-0.06, 0.06, 0.80), 2.14: (-0.04, -0.42, 0.62), 2.40: (-0.04, -0.44, 0.60)},
     step='Left', stride=0.34, drop=0.17, shift=0.16, lean=8, base=0.08)

# ---------------------------------------------------------------------------
# Empty-handed: either fist, or both (a spell on the quick attack needs empty hands or a staff).
# The same times as the one-handed blows they stand in for. The jab and the lash are shared.
# ---------------------------------------------------------------------------
def mirrored(keys):
    """A hand's keys for the other hand."""
    f = lambda v: (-v[0], v[1], v[2])
    return [(t, f(p), f(b), f(e)) for t, p, b, e in keys]


def bare(name, length, left, right, hit, cancel, twist, bend=None, ahead=None, ahead_r=None, **body):
    fire(name, length, left, right, hit, cancel, twist, bend, ahead, **body)
    CLIPS[-1].update(bare=True, edge='keyed', ahead_r=ahead_r or {})


def both(name, length, left, hit, cancel, bend, ahead, right=None, **body):
    """Both fists together, mirrored (right: the left's keys to mirror, where they'd cross)."""
    bare(name, length, left, mirrored(right or left), hit, cancel, [(0, 0)], bend,
         ahead, {t: (-v[0], v[1], v[2]) for t, v in ahead.items()}, **body)


# Ember Spark's second and third: the right cross, then both fists driven out from the hips.
bare('cross', 0.95,
     [L(0, *GUARD), L(0.16, (-0.16, -0.02, 0.36), UP, FWD), L(0.34, (-0.22, -0.16, 0.10), UP, FWD), L(0.95, *GUARD)],
     mirrored([L(0, *GUARD), L(0.16, (-0.24, -0.10, 0.06), UP, FWD), L(0.34, (-0.10, 0.04, 0.60), FLAT_L, FWD),
               L(0.50, (-0.11, 0.02, 0.52), FLAT_L, FWD), L(0.95, *GUARD)]),
     (0.25, 0.40), 0.58, [(0, 0), (0.16, 24), (0.36, -32), (0.54, -20), (0.95, 0)],
     ahead_r={0.34: (0.06, 0.03, 0.84), 0.50: (0.07, 0.01, 0.72)},
     step='Right', stride=0.20, drop=0.09, shift=0.12, lean=6)
both('twin', 1.35,
     [L(0, *GUARD), L(0.34, (-0.26, -0.22, 0.00), UP, FWD), L(0.42, (-0.26, -0.22, -0.01), UP, FWD),
      L(0.60, (-0.12, 0.00, 0.56), FLAT_L, FWD), L(0.84, (-0.12, 0.00, 0.54), FLAT_L, FWD), L(1.35, *GUARD)],
     (0.50, 0.66), 0.92, [(0, 0), (0.40, -8), (0.62, 8), (0.90, 6), (1.35, 0)],
     {0.60: (-0.10, 0.02, 0.90), 0.84: (-0.10, 0.00, 0.84)},
     step='Left', stride=0.34, drop=0.13, shift=0.17, lean=9)
# Cinderstorm: both fists gathered low and driven up.
both('rise2', 1.65,
     [L(0, *GUARD), L(0.40, (-0.20, -0.48, 0.12), (0.4, 0.8, 0.3), (0.0, -0.3, 1.0)), L(0.68, (-0.20, -0.50, 0.10), (0.4, 0.8, 0.3), (0.0, -0.3, 1.0)),
      L(0.90, (-0.14, 0.14, 0.48), (0.9, 0.2, 0.0), (0.0, 0.9, 0.4)), L(1.10, (-0.20, 0.42, 0.28), (0.9, 0.0, 0.2), (0.0, 1.0, 0.2)), L(1.65, *GUARD)],
     (0.80, 0.98), 1.18, [(0, 0), (0.40, 22), (0.68, 28), (0.95, -8), (1.20, -6), (1.65, 0)],
     {0.90: (-0.12, 0.10, 0.50), 1.10: (-0.18, 0.60, 0.32)},
     step='Left', stride=0.26, drop=0.10, shift=0.12, lean=2, base=0.09)
# Pyroclasm: the arms crossed before the chest, then everything in front flung wide.
SWEEP_L = [L(0, *GUARD), L(0.50, (0.06, 0.06, 0.30), (0.1, 1.0, 0.1), (0.9, 0.0, 0.4)), L(0.84, (0.08, 0.08, 0.28), (0.1, 1.0, 0.1), (0.9, 0.0, 0.4)),
           L(1.06, (-0.20, 0.06, 0.52), (0.1, 1.0, 0.0), (-0.3, 0.0, 1.0)), L(1.24, (-0.50, 0.06, 0.30), (0.0, 1.0, 0.1), (-1.0, 0.0, 0.2)),
           L(1.40, (-0.54, 0.02, 0.16), (0.0, 1.0, 0.1), (-1.0, 0.0, 0.1)), L(1.95, *GUARD)]
SWEEP_R = [(t, (p[0], p[1] - 0.14, p[2] + 0.05) if t in (0.50, 0.84) else p, b, e) for t, p, b, e in SWEEP_L]
both('sweep2', 1.95, SWEEP_L, (0.98, 1.20), 1.42, [(0, 0), (0.50, 10), (0.84, 14), (1.12, -4), (1.40, -4), (1.95, 0)],
     {1.06: (-0.28, 0.06, 0.74), 1.24: (-0.80, 0.08, 0.46), 1.40: (-0.90, 0.04, 0.14)}, right=SWEEP_R,
     step='Left', stride=0.24, drop=0.14, shift=0.12, lean=5, base=0.10)
# Inferno Cataclysm: both fists, off the ground, overhead, and down.
both('cataclysm2', 2.90,
     [L(0, *GUARD), L(0.60, (-0.18, -0.50, 0.20), (0.4, 0.8, 0.3), (0.0, -0.5, 0.9)), L(0.95, (-0.18, -0.50, 0.18), (0.4, 0.8, 0.3), (0.0, -0.5, 0.9)),
      L(1.15, (-0.14, 0.05, 0.42), (0.4, 0.8, 0.3), (0.0, 0.6, 0.8)), L(1.45, (-0.12, 0.46, 0.10), (0.8, 0.0, 0.3), (0.0, 1.0, 0.0)),
      L(1.78, (-0.12, 0.48, 0.06), (0.8, 0.0, 0.3), (0.0, 1.0, 0.0)), L(2.00, (-0.12, 0.02, 0.56), (0.9, 0.2, 0.2), DOWN),
      L(2.14, (-0.12, -0.34, 0.46), (0.9, 0.2, 0.2), (0.0, -0.9, 0.4)), L(2.40, (-0.12, -0.36, 0.44), (0.9, 0.2, 0.2), (0.0, -0.9, 0.4)), L(2.90, *GUARD)],
     (1.90, 2.12), 2.44, [(0, 0), (0.60, 26), (0.95, 30), (1.45, -8), (1.78, -14), (2.10, 22), (2.40, 18), (2.90, 0)],
     {2.00: (-0.10, 0.06, 0.80), 2.14: (-0.10, -0.42, 0.62), 2.40: (-0.10, -0.44, 0.60)},
     step='Left', stride=0.34, drop=0.17, shift=0.16, lean=8, base=0.08)

# ---------------------------------------------------------------------------
# Water, wind and earth (29 Nov 2026; they had shared three stock casts). Open hands, not fists. Each has
#   _a, _b, _c   the first spell's combo (_c is the second spell too)
#   _wide        the third and fourth: the biggest of the everyday spells
#   _ult         the ultimate
# with the left hand, the weapon in the right; and for empty hands _b2 (the right hand), _c2, _wide2 and
# _ult2 (both). Same times either way.
# ---------------------------------------------------------------------------
PALM_UP, PALM_DOWN = (-1.0, 0.2, 0.0), FLAT_L          # the left thumb out: palm up; in: palm down
RISING, OVER = (0.0, 0.7, 0.7), (0.0, 1.0, 0.1)
COIL = ((0.28, -0.42, 0.04), (0.35, -0.40, 0.85))      # the weapon kept out of the way

def element(el):
    global ELEMENT
    ELEMENT = el


def pair(name, length, left, hit, cancel, twist, bend, ahead, ahead2, left2=None, weapon=None, **body):
    """One spell twice: the left hand's (the weapon in the right), and both hands' as name + '2'."""
    fire(name, length, left, weapon or [k(0, REST), k(hit[0] * 0.6, COIL), k(hit[1], BACK), k(cancel, BACK), k(length, REST)],
         hit, cancel, twist, bend, ahead, **body)
    both(name + '2', length, left2 or left, hit, cancel, bend, ahead2, **body)


def other(name, length, left, hit, cancel, twist, ahead, **body):
    """A left-hand blow, and its mirror for the right hand (empty hands) as name + '2'."""
    fire(name, length, left, [k(0, REST), k(hit[0] * 0.6, REST), k(hit[1], BACK), k(length, REST)], hit, cancel, twist, None, ahead, **body)
    near = [L(0, *GUARD), L(hit[0] * 0.7, (-0.14, -0.02, 0.36), UP, FWD), L(hit[1], (-0.24, -0.16, 0.10), UP, FWD), L(length, *GUARD)]
    flipped = dict(body, step={'Left': 'Right', 'Right': 'Left'}[body['step']])
    bare(name + '2', length, near, mirrored(left), hit, cancel, [(t, -a) for t, a in twist],
         None, None, {t: (-v[0], v[1], v[2]) for t, v in ahead.items()}, **flipped)


# --- Water: never a straight line. It gives way, gathers, and pours forward; the hands draw long curves. ---
element('water')
fire('a', 1.00,
     [L(0, *GUARD), L(0.18, (-0.24, -0.40, 0.14), PALM_UP, RISING), L(0.36, (-0.08, -0.06, 0.56), PALM_UP, RISING),
      L(0.54, (-0.06, 0.14, 0.48), UP, OVER), L(1.00, *GUARD)],
     [k(0, REST), k(0.18, REST), k(0.38, BACK), k(1.00, REST)],
     (0.28, 0.44), 0.56, [(0, 0), (0.18, -22), (0.40, 24), (0.56, 18), (1.00, 0)],
     bend=[(0, 0), (0.18, 10), (0.42, -2), (1.00, 0)], ahead={0.36: (-0.06, 0.00, 0.78), 0.54: (0.00, 0.26, 0.60)},
     step='Left', stride=0.20, drop=0.10, shift=0.14, lean=3, base=0.05)
other('b', 1.10,
     [L(0, *GUARD), L(0.22, (0.14, -0.16, 0.28), PALM_DOWN, FWD), L(0.42, (-0.12, -0.04, 0.56), PALM_DOWN, FWD),
      L(0.62, (-0.44, 0.02, 0.32), UP, (-0.6, 0.1, 0.8)), L(1.10, *GUARD)],
     (0.34, 0.52), 0.64, [(0, 0), (0.22, 26), (0.50, -24), (0.64, -20), (1.10, 0)],
     {0.42: (-0.06, 0.00, 0.78), 0.62: (-0.60, 0.06, 0.48)},
     step='Right', stride=0.20, drop=0.10, shift=0.13, lean=3, base=0.05)
pair('c', 1.60,
     [L(0, *GUARD), L(0.30, (-0.22, 0.02, 0.30), UP, FWD), L(0.56, (-0.24, -0.34, 0.06), PALM_UP, FWD),
      L(0.80, (-0.12, -0.02, 0.58), UP, FWD), L(1.04, (-0.12, 0.04, 0.54), UP, FWD), L(1.60, *GUARD)],
     (0.70, 0.90), 1.06, [(0, 0), (0.52, -32), (0.84, 30), (1.06, 24), (1.60, 0)],
     [(0, 0), (0.50, -8), (0.82, 8), (1.10, 4), (1.60, 0)],
     {0.80: (-0.06, -0.02, 0.88), 1.04: (-0.06, 0.06, 0.82)}, {0.80: (-0.12, -0.02, 0.88), 1.04: (-0.12, 0.06, 0.82)},
     step='Left', stride=0.32, drop=0.15, shift=0.20, lean=6, base=0.06)
pair('wide', 2.00,
     [L(0, *GUARD), L(0.44, (-0.30, -0.50, 0.12), PALM_UP, RISING), L(0.72, (-0.22, -0.54, 0.20), PALM_UP, RISING),
      L(1.00, (-0.16, 0.06, 0.52), PALM_UP, RISING), L(1.20, (-0.20, 0.44, 0.32), UP, OVER),
      L(1.36, (-0.28, 0.46, 0.26), UP, OVER), L(2.00, *GUARD)],
     (0.94, 1.18), 1.38, [(0, 0), (0.44, -28), (0.72, -32), (1.08, 26), (1.38, 18), (2.00, 0)],
     [(0, 0), (0.44, 22), (0.72, 28), (1.12, -8), (1.40, -6), (2.00, 0)],
     {1.00: (-0.12, 0.00, 0.72), 1.20: (-0.14, 0.60, 0.42)}, {1.00: (-0.16, 0.00, 0.72), 1.20: (-0.26, 0.58, 0.42)},
     step='Left', stride=0.28, drop=0.14, shift=0.16, lean=3, base=0.10)
pair('ult', 3.00,
     [L(0, *GUARD), L(0.50, (-0.34, -0.48, 0.10), PALM_UP, RISING), L(0.90, (-0.16, -0.52, 0.24), PALM_UP, RISING),
      L(1.25, (-0.16, 0.10, 0.40), PALM_UP, RISING), L(1.60, (-0.20, 0.50, 0.10), UP, OVER), L(1.84, (-0.18, 0.52, 0.06), UP, OVER),
      L(2.06, (-0.14, 0.04, 0.58), PALM_DOWN, FWD), L(2.24, (-0.14, -0.22, 0.54), PALM_DOWN, FWD),
      L(2.50, (-0.16, -0.24, 0.52), PALM_DOWN, FWD), L(3.00, *GUARD)],
     (1.96, 2.20), 2.52, [(0, 0), (0.50, -24), (1.25, 20), (1.80, -34), (2.12, 30), (2.50, 24), (3.00, 0)],
     [(0, 0), (0.50, 20), (0.90, 28), (1.60, -10), (1.84, -14), (2.16, 16), (2.50, 12), (3.00, 0)],
     {2.06: (-0.06, 0.06, 0.84), 2.24: (-0.04, -0.28, 0.76)}, {2.06: (-0.14, 0.06, 0.84), 2.24: (-0.16, -0.28, 0.76)},
     step='Left', stride=0.36, drop=0.16, shift=0.20, lean=6, base=0.08)

# --- Wind: quick and upright on light feet, the whole body whipping the arm round. ---
element('wind')
fire('a', 0.85,
     [L(0, *GUARD), L(0.14, (0.16, 0.06, 0.24), PALM_DOWN, (0.8, 0.0, 0.6)), L(0.28, (-0.20, 0.10, 0.54), PALM_DOWN, FWD),
      L(0.42, (-0.52, 0.12, 0.24), PALM_DOWN, (-0.8, 0.0, 0.5)), L(0.85, *GUARD)],
     [k(0, REST), k(0.14, REST), k(0.32, BACK), k(0.85, REST)],
     (0.20, 0.36), 0.44, [(0, 0), (0.14, 28), (0.36, -32), (0.46, -28), (0.85, 0)],
     ahead={0.28: (-0.14, 0.10, 0.80), 0.42: (-0.74, 0.14, 0.40)},
     step='Left', stride=0.22, drop=0.04, shift=0.10, lean=3)
other('b', 0.95,
     [L(0, *GUARD), L(0.18, (-0.36, 0.24, -0.04), UP, (-0.5, 0.6, 0.4)), L(0.34, (-0.18, 0.20, 0.52), PALM_DOWN, FWD),
      L(0.50, (0.12, 0.00, 0.44), PALM_DOWN, (0.6, 0.0, 0.8)), L(0.95, *GUARD)],
     (0.26, 0.42), 0.52, [(0, 0), (0.18, -32), (0.42, 34), (0.54, 28), (0.95, 0)],
     {0.34: (-0.10, 0.14, 0.82), 0.50: (0.30, 0.02, 0.60)},
     step='Left', stride=0.22, drop=0.04, shift=0.10, lean=3)
pair('c', 1.35,
     [L(0, *GUARD), L(0.26, (0.12, 0.10, 0.26), PALM_DOWN, (0.8, 0.0, 0.6)), L(0.46, (-0.34, -0.04, -0.02), UP, FWD),
      L(0.66, (-0.10, 0.06, 0.60), UP, FWD), L(0.86, (-0.10, 0.08, 0.56), UP, FWD), L(1.35, *GUARD)],
     (0.56, 0.74), 0.88, [(0, 0), (0.24, 30), (0.46, -38), (0.70, 40), (0.88, 32), (1.35, 0)],
     [(0, 0), (0.46, -6), (0.68, 6), (1.35, 0)],
     {0.66: (-0.04, 0.08, 0.90), 0.86: (-0.04, 0.10, 0.84)}, {0.66: (-0.10, 0.08, 0.90), 0.86: (-0.10, 0.10, 0.84)},
     left2=[L(0, *GUARD), L(0.26, (-0.28, 0.24, 0.20), UP, OVER), L(0.46, (-0.32, -0.06, 0.00), UP, FWD),
            L(0.66, (-0.12, 0.06, 0.58), UP, FWD), L(0.86, (-0.12, 0.08, 0.55), UP, FWD), L(1.35, *GUARD)],
     step='Left', stride=0.34, drop=0.07, shift=0.18, lean=6)
pair('wide', 1.80,
     [L(0, *GUARD), L(0.40, (0.16, 0.04, 0.28), PALM_DOWN, (0.8, 0.0, 0.6)), L(0.72, (0.18, 0.10, 0.26), PALM_DOWN, (0.8, 0.0, 0.6)),
      L(0.92, (-0.16, 0.16, 0.54), PALM_DOWN, FWD), L(1.06, (-0.50, 0.24, 0.28), PALM_DOWN, (-0.8, 0.2, 0.5)),
      L(1.24, (-0.52, 0.30, 0.12), PALM_DOWN, (-0.9, 0.3, 0.2)), L(1.80, *GUARD)],
     (0.84, 1.04), 1.24, [(0, 0), (0.40, 34), (0.72, 44), (1.04, -44), (1.24, -38), (1.80, 0)],
     [(0, 0), (0.60, 8), (1.00, -8), (1.24, -6), (1.80, 0)],
     {0.92: (-0.06, 0.14, 0.82), 1.06: (-0.66, 0.26, 0.48)}, {0.92: (-0.30, 0.14, 0.72), 1.06: (-0.80, 0.26, 0.42)},
     left2=[L(0, *GUARD), L(0.40, (-0.04, 0.00, 0.30), UP, FWD), L(0.72, (-0.05, 0.02, 0.28), UP, FWD),
            L(0.92, (-0.22, 0.12, 0.52), UP, FWD), L(1.06, (-0.52, 0.24, 0.28), PALM_DOWN, (-0.8, 0.2, 0.5)),
            L(1.24, (-0.54, 0.30, 0.14), PALM_DOWN, (-0.9, 0.3, 0.2)), L(1.80, *GUARD)],
     step='Left', stride=0.30, drop=0.08, shift=0.14, lean=2, base=0.04)
pair('ult', 2.90,
     [L(0, *GUARD), L(0.45, (0.14, -0.20, 0.30), PALM_DOWN, (0.8, 0.0, 0.6)), L(0.85, (-0.46, 0.02, 0.16), PALM_DOWN, (-0.8, 0.2, 0.5)),
      L(1.20, (-0.06, 0.26, 0.38), UP, OVER), L(1.55, (-0.20, 0.52, 0.06), UP, OVER), L(1.80, (-0.22, 0.53, 0.02), UP, OVER),
      L(2.00, (-0.18, 0.20, 0.54), PALM_DOWN, FWD), L(2.14, (-0.40, -0.02, 0.42), PALM_DOWN, (-0.6, -0.2, 0.8)),
      L(2.44, (-0.48, -0.06, 0.34), PALM_DOWN, (-0.7, -0.2, 0.7)), L(2.90, *GUARD)],
     (1.90, 2.12), 2.44, [(0, 0), (0.45, 36), (0.85, -38), (1.25, 34), (1.80, 42), (2.10, -38), (2.44, -32), (2.90, 0)],
     [(0, 0), (0.85, 4), (1.55, -12), (1.80, -14), (2.10, 12), (2.44, 8), (2.90, 0)],
     {2.00: (-0.08, 0.16, 0.84), 2.14: (-0.50, -0.04, 0.62)}, {2.00: (-0.22, 0.16, 0.80), 2.14: (-0.64, -0.04, 0.56)},
     step='Left', stride=0.36, drop=0.10, shift=0.18, lean=5, base=0.04)

# --- Earth: rooted and slow. The stone is heaved up from below, and the foot comes down with the blow. ---
element('earth')
fire('a', 1.15,
     [L(0, *GUARD), L(0.32, (-0.22, 0.32, 0.10), UP, OVER), L(0.50, (-0.14, -0.04, 0.54), UP, FWD),
      L(0.72, (-0.12, -0.16, 0.50), UP, (0.0, -0.3, 1.0)), L(1.15, *GUARD)],
     [k(0, REST), k(0.30, REST), k(0.52, BACK), k(1.15, REST)],
     (0.42, 0.60), 0.74, [(0, 0), (0.32, -20), (0.52, 22), (0.74, 16), (1.15, 0)],
     bend=[(0, 0), (0.32, -6), (0.54, 10), (0.76, 6), (1.15, 0)], ahead={0.50: (-0.06, -0.02, 0.78), 0.72: (-0.05, -0.16, 0.72)},
     step='Left', stride=0.24, drop=0.16, shift=0.12, lean=6, base=0.10, lift=0.20)
other('b', 1.25,
     [L(0, *GUARD), L(0.32, (-0.26, -0.52, 0.12), PALM_UP, RISING), L(0.56, (-0.14, 0.02, 0.50), PALM_UP, RISING),
      L(0.76, (-0.14, 0.16, 0.44), PALM_UP, OVER), L(1.25, *GUARD)],
     (0.46, 0.66), 0.80, [(0, 0), (0.32, -26), (0.60, 24), (0.80, 18), (1.25, 0)],
     {0.56: (-0.08, 0.00, 0.72), 0.76: (-0.06, 0.28, 0.60)},
     step='Left', stride=0.22, drop=0.12, shift=0.12, lean=5, base=0.12, lift=0.16)
pair('c', 1.80,
     [L(0, *GUARD), L(0.34, (-0.22, -0.42, 0.20), (-0.7, 0.6, 0.1), RISING), L(0.50, (-0.26, -0.22, 0.18), (-0.4, 0.9, 0.1), (0.0, 0.2, 1.0)),
      L(0.66, (-0.26, -0.06, 0.12), UP, FWD), L(0.92, (-0.12, -0.06, 0.58), UP, FWD), L(1.20, (-0.12, -0.08, 0.56), UP, FWD), L(1.80, *GUARD)],
     (0.82, 1.04), 1.22, [(0, 0), (0.34, -20), (0.66, -34), (0.96, 34), (1.22, 28), (1.80, 0)],
     [(0, 0), (0.34, 18), (0.66, -4), (0.96, 10), (1.22, 8), (1.80, 0)],
     {0.92: (-0.05, -0.06, 0.86), 1.20: (-0.05, -0.08, 0.82)}, {0.92: (-0.12, -0.06, 0.86), 1.20: (-0.12, -0.08, 0.82)},
     step='Left', stride=0.34, drop=0.20, shift=0.18, lean=8, base=0.12, lift=0.22)
pair('wide', 2.20,
     [L(0, *GUARD), L(0.50, (-0.26, -0.58, 0.16), PALM_UP, RISING), L(0.82, (-0.26, -0.60, 0.16), PALM_UP, RISING),
      L(1.12, (-0.18, -0.04, 0.48), PALM_UP, RISING), L(1.32, (-0.20, 0.30, 0.38), PALM_UP, OVER),
      L(1.52, (-0.20, 0.32, 0.36), PALM_UP, OVER), L(2.20, *GUARD)],
     (1.06, 1.30), 1.54, [(0, 0), (0.50, -22), (0.82, -26), (1.20, 22), (1.54, 16), (2.20, 0)],
     [(0, 0), (0.50, 30), (0.82, 34), (1.24, -8), (1.54, -6), (2.20, 0)],
     {1.12: (-0.12, -0.08, 0.66), 1.32: (-0.12, 0.44, 0.50)}, {1.12: (-0.18, -0.08, 0.66), 1.32: (-0.22, 0.44, 0.50)},
     step='Left', stride=0.26, drop=0.14, shift=0.10, lean=4, base=0.15, lift=0.24)
pair('ult', 3.20,
     [L(0, *GUARD), L(0.60, (-0.26, -0.60, 0.18), PALM_UP, RISING), L(1.05, (-0.26, -0.60, 0.16), PALM_UP, RISING),
      L(1.40, (-0.18, 0.00, 0.40), PALM_UP, RISING), L(1.75, (-0.18, 0.48, 0.10), UP, OVER), L(2.04, (-0.18, 0.50, 0.06), UP, OVER),
      L(2.26, (-0.15, 0.00, 0.56), PALM_DOWN, DOWN), L(2.40, (-0.14, -0.40, 0.46), PALM_DOWN, (0.0, -0.9, 0.4)),
      L(2.70, (-0.14, -0.42, 0.44), PALM_DOWN, (0.0, -0.9, 0.4)), L(3.20, *GUARD)],
     (2.16, 2.40), 2.72, [(0, 0), (0.60, -20), (1.05, -24), (1.75, -32), (2.04, -36), (2.34, 32), (2.70, 26), (3.20, 0)],
     [(0, 0), (0.60, 30), (1.05, 34), (1.75, -10), (2.04, -14), (2.38, 26), (2.70, 22), (3.20, 0)],
     {2.26: (-0.06, 0.02, 0.80), 2.40: (-0.04, -0.46, 0.62)}, {2.26: (-0.12, 0.02, 0.80), 2.40: (-0.12, -0.46, 0.62)},
     step='Left', stride=0.34, drop=0.22, shift=0.16, lean=9, base=0.13, lift=0.28)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('mag_',), sheath=[])
