"""The greatsword's three fighting styles (docs/WEAPON_STYLES_GREATSWORD.md):
the montante, the zweihander and the spadone, plus the clips all three share.
Clips follow docs/weapon_styles/00_README.md's scheme: gs_<style>_<move>
(gs_mt_talho, gs_zw_overhead, gs_sp_thrust) and gs_<move> for the shared ones.

No clip library has a real two-handed sword set, so every clip is authored here,
the way gs_clips.py began it:
  - the legs and trunk come from one or more source clips already in the body
    (their footwork and weight), crossfaded where one hands over to the next;
  - the trunk can be twisted and leaned on top (keyed), so the hips and
    shoulders drive the cuts;
  - the blade's path is keyed in the chest's frame (grip position and blade
    direction; the edge follows the cut unless it's keyed), and two-bone IK puts
    both hands on the sword every frame. The left hand's place on the sword is
    keyed too: on the grip (grip_off) or above the guard on the ricasso
    (grip_ricasso, the zweihander's half-sword);
  - each hand's IK can be eased off (weight 0 = the source clip's arm), for the
    draw, the sheathe, the shoulder carry and the death.

Each clip carries its combat events in the glTF animation's extras
({"events": [{"name": "hit_open", "t": 0.42}, ...]}), which the engine reads
(SkeletalModel::clipEvents). Footsteps are found from the feet.

Usage:
  python gs_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only name,...]
      [--sockets-out sockets.json] [--sword-sockets out.json]
Run on both game bodies (warden.glb, warden_f.glb). Safe to rerun: the clips it
wrote before are replaced. The audit it prints flags bent wrists (> 75 deg),
hands that couldn't reach, and the blade passing through the body.
"""
import argparse, json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

FPS = 30.0
# The sword (greatsword.glb, grip origin, blade +Y, metres; see sword_sockets()).
GUARD_Y = 0.19      # top of the crossguard
TIP_Y = 1.238
GRIP_OFF = 0.11     # the left hand a hand's width down the grip, toward the pommel
RICASSO = -0.27     # ... or above the guard, on the ricasso (negative: toward the tip)
PREFIX = ('gs_', 'mt_', 'zw_', 'sp_')

V = lambda *a: np.array(a, float)


# ---------------------------------------------------------------------------
# Poses: (grip, blade[, edge]) in the chest frame: right, up, forward from
# between the shoulders, metres. The blade is the direction from grip to tip.
# ---------------------------------------------------------------------------
GS_GUARD = ((0.02, -0.30, 0.36), (-0.12, 1.0, 0.75))
# Montante: high, angled back over the right shoulder; cocked right / left at
# the top of each loop of the figure-eight.
MT_HIGH = ((0.14, -0.02, 0.26), (0.30, 0.80, -0.52))
MT_COCK_R = ((0.20, 0.06, 0.12), (0.50, 0.42, -0.76))
MT_COCK_L = ((-0.16, 0.06, 0.14), (-0.50, 0.42, -0.76))
# The forehand (talho) from cocked right: down the diagonal to the left hip,
# then the backhand loop up the left side to cocked left. Mirror for the revés.
TALHO = [((0.14, 0.06, 0.36), (0.42, 0.86, 0.30)),
         ((0.00, -0.18, 0.52), (-0.32, -0.22, 0.92)),
         ((-0.22, -0.42, 0.32), (-0.80, -0.55, 0.20)),
         ((-0.26, -0.20, 0.12), (-0.58, -0.12, -0.80))]
def mirror(p):
    g, b = p[:2]
    out = ((-g[0], g[1], g[2]), (-b[0], b[1], b[2]))
    return out + ((tuple(-x if i == 0 else x for i, x in enumerate(p[2])),) if len(p) > 2 else ())
REVES = [mirror(p) for p in TALHO]
# Zweihander: hilt by the right ear, blade up and back; half-sword: the rear
# hand by the right hip, the front hand on the ricasso, point at chest height.
ZW_HIGH = ((0.20, 0.04, 0.14), (0.24, 0.78, -0.58))
ZW_HALF = ((0.14, -0.36, 0.06), (-0.12, 0.26, 0.96))
# Spadone: guardia di testa (hands before the brow, the blade slanting up
# across the head) and porta di ferro alta (arms out from the shoulder, the
# point at the opponent's face).
SP_HEAD = ((0.10, 0.16, 0.36), (-0.55, 0.48, 0.68))
SP_IRON = ((0.12, -0.14, 0.46), (-0.08, 0.14, 0.99))
# Carried on the right shoulder, the blade lying back over it.
SHOULDER = ((0.15, -0.22, 0.25), (0.16, 0.55, -0.82))
# On the back (gs_draw/gs_sheathe; the body's BackSheath socket): the hilt
# over the right shoulder, the blade down across the back to the left hip.
BACK = ((0.18, 0.22, -0.13), (-0.36, -0.88, -0.30), (0.0, 0.25, -1.0))


def style_of(name):
    """'mt_', 'zw_' or 'sp_' for a style's clip (gs_mt_talho), else 'gs_' (the shared ones)."""
    return name[3:6] if name.startswith('gs_') and name[3:6] in ('mt_', 'zw_', 'sp_') else 'gs_'


def k(t, pose, gap=None, edge=None):
    """A key: time, grip, blade (edge optional)."""
    g, b = pose[:2]
    e = edge if edge is not None else (pose[2] if len(pose) > 2 else None)
    return (t, g, b, e)


def path(t0, t1, poses):
    """Keys spread evenly over [t0, t1] through `poses`."""
    n = len(poses)
    return [k(t0 + (t1 - t0) * i / max(1, n - 1), p) for i, p in enumerate(poses)]


def hits(*windows):
    ev = []
    for a, b in windows:
        ev += [('hit_open', a), ('hit_close', b)]
    return ev


def trail(a, b):
    return [('trail_on', a), ('trail_off', b)]


# ---------------------------------------------------------------------------
# The clips. src: [(source clip, from, seconds, rate)] played in turn and
# crossfaded (0.15 s); rate 0 holds a frame. Times below are in the new clip.
#   keys     grip/blade path (catmull-rom), edges auto unless keyed
#   twist    trunk twist (deg, + turns the right shoulder back), lean (deg, + forward)
#   gap      the left hand's place on the sword (GRIP_OFF / RICASSO), keyed
#   wr, wl   each hand's IK weight, keyed (1 on the sword, 0 the source's arm)
#   travel   added root motion, metres per second forward (+) or back (-)
#   loop     the clip loops: its end blends into its start
#   root     the engine extracts root motion (EmbeddedClip flag; recorded only)
#   body     the whole body drives the cut (Cameron, 22 Nov: "the body does not move with them... look at
#            Skyrim, Final Fantasy: swinging a sword involves moving the whole body"), for clips whose
#            source stands still: dict(step='Left'|'Right'|None, stride, drop, shift, lean, hips, spine, lift).
#            The hips turn ahead of the shoulders (hips x the keyed twist, 0.06 s early), the weight
#            sinks and drives forward into each blow and comes back, the lead foot steps in before the
#            blow and back out after it, the rear foot pivots, and leg IK keeps both feet planted.
# ---------------------------------------------------------------------------
CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))


# ---- Shared ----------------------------------------------------------------
clip('gs_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12,
     [k(0, SHOULDER), k(4.12, SHOULDER)], wl=[(0, 0.0)], loop=True)
clip('gs_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79,
     [k(0, SHOULDER), k(0.79, SHOULDER)], wl=[(0, 0.0)], lean=[(0, 4)], loop=True)
clip('gs_draw', [('Idle_02', 0.0, 1.30, 1.0)], 1.30,
     [k(0.00, BACK), k(0.36, BACK), k(0.42, BACK),
      k(0.58, ((0.22, 0.42, 0.02), (-0.18, -0.78, -0.60), (0.0, 0.6, -0.8))),
      k(0.76, ((0.24, 0.40, 0.20), (0.05, 0.25, -0.97), (0.0, 0.97, 0.25))),
      k(0.92, ((0.16, 0.20, 0.36), (0.00, 0.95, 0.30))),
      k(1.10, GS_GUARD), k(1.30, GS_GUARD)],
     wr=[(0.0, 0.0), (0.06, 0.0), (0.36, 1.0)], wl=[(0.0, 0.0), (0.86, 0.0), (1.08, 1.0)],
     twist=[(0, 0), (0.4, 10), (0.8, 4), (1.1, 0)],
     events=[('grab', 0.40)], edge='keyed0', edge_lock=[(0.0, 0.46)])
clip('gs_sheathe', [('Idle_02', 0.0, 1.30, 1.0)], 1.30,
     [k(0.00, GS_GUARD), k(0.18, GS_GUARD),
      k(0.38, ((0.16, 0.20, 0.36), (0.00, 0.95, 0.30))),
      k(0.54, ((0.24, 0.40, 0.20), (0.05, 0.25, -0.97), (0.0, 0.97, 0.25))),
      k(0.72, ((0.22, 0.42, 0.02), (-0.18, -0.78, -0.60), (0.0, 0.6, -0.8))),
      k(0.88, BACK), k(1.30, BACK)],
     wr=[(0.0, 1.0), (0.92, 1.0), (1.24, 0.0)], wl=[(0.0, 1.0), (0.16, 1.0), (0.40, 0.0)],
     twist=[(0, 0), (0.6, 8), (1.0, 4), (1.3, 0)],
     events=[('release', 0.90)], edge='keyed0', edge_lock=[(0.84, 1.30)])
clip('gs_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38,
     [k(0.00, GS_GUARD),
      k(0.30, ((0.24, -0.28, 0.24), (0.80, 0.42, 0.42))),
      k(0.55, ((0.28, -0.32, 0.18), (0.88, 0.20, 0.30))),
      k(0.95, ((0.10, -0.30, 0.32), (0.30, 0.80, 0.55))),
      k(1.30, GS_GUARD), k(1.38, GS_GUARD)])
clip('gs_block', [('Sword_Parry_Backward', 0.0, 1.29, 1.0)], 1.29,
     [k(0.00, GS_GUARD),
      k(0.18, ((-0.16, -0.04, 0.38), (0.92, 0.32, 0.18), (0.0, 0.30, 0.95))),
      k(0.70, ((-0.14, -0.06, 0.36), (0.90, 0.36, 0.20), (0.0, 0.30, 0.95))),
      k(1.05, GS_GUARD), k(1.29, GS_GUARD)],
     events=[('parry_open', 0.10), ('parry_close', 0.70)], edge='keyed0')
clip('gs_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17,
     [k(0.00, GS_GUARD), k(0.20, ((0.04, -0.40, 0.28), (-0.12, 0.70, 0.62))),
      k(0.60, ((0.03, -0.34, 0.33), (-0.12, 0.88, 0.70))), k(1.10, GS_GUARD), k(1.17, GS_GUARD)])
clip('gs_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67,
     [k(0.00, GS_GUARD), k(0.28, ((0.06, -0.55, 0.24), (-0.28, 0.05, 0.95))),
      k(0.80, ((0.05, -0.50, 0.28), (-0.22, 0.25, 0.94))), k(1.50, GS_GUARD), k(1.67, GS_GUARD)],
     lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('gs_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92,
     [k(0.00, GS_GUARD), k(0.35, ((0.10, -0.62, 0.26), (-0.32, -0.45, 0.83))),
      k(1.05, ((0.08, -0.60, 0.28), (-0.30, -0.40, 0.86))), k(1.75, GS_GUARD), k(1.92, GS_GUARD)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], twist=[(0, 0), (0.4, -10), (1.0, 6), (1.6, 0)])
clip('gs_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17,
     [k(0.00, GS_GUARD), k(0.40, ((0.05, -0.36, 0.30), (-0.20, 0.55, 0.80))),
      k(0.70, ((0.10, -0.30, 0.10), (0.10, 0.40, -0.90))), k(2.17, ((0.10, -0.30, 0.10), (0.10, 0.40, -0.90)))],
     wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.40, 1.0), (0.60, 0.0)],
     events=[('sword_drop', 0.58)])

# ---- Montante: the circling storm -----------------------------------------
clip('gs_mt_idle', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17,
     [k(0.0, MT_HIGH), k(3.0, ((0.14, -0.03, 0.27), (0.33, 0.78, -0.53))),
      k(6.0, ((0.13, -0.01, 0.25), (0.27, 0.81, -0.52))), k(9.17, MT_HIGH)],
     twist=[(0, 0), (2.3, 3), (4.6, -2), (6.9, 2), (9.17, 0)], loop=True)
clip('gs_mt_talho', [('Idle_02', 0.0, 1.83, 1.0)], 1.45,
     [k(0.00, MT_HIGH), k(0.28, MT_COCK_R)] + path(0.40, 0.82, TALHO) +
     [k(0.98, MT_COCK_L), k(1.15, ((0.0, 0.16, 0.22), (0.0, 0.92, -0.40))), k(1.40, MT_HIGH), k(1.45, MT_HIGH)],
     twist=[(0, 0), (0.28, 26), (0.50, 0), (0.70, -24), (0.98, -26), (1.4, 0)],
     events=hits((0.44, 0.60)) + trail(0.36, 0.72) + [('cancel_open', 0.86)], body=dict(step='Left'))
clip('gs_mt_reves', [('Idle_02', 0.3, 1.5, 1.0)], 1.05,
     [k(0.00, MT_COCK_L)] + path(0.10, 0.52, REVES) +
     [k(0.68, MT_COCK_R), k(0.95, MT_HIGH), k(1.05, MT_HIGH)],
     twist=[(0, -26), (0.22, 0), (0.42, 24), (0.68, 26), (1.0, 0)],
     events=hits((0.14, 0.30)) + trail(0.08, 0.42) + [('cancel_open', 0.56)], body=dict(step='Right', stride=0.26))
clip('gs_mt_altibaxo', [('Idle_02', 0.0, 1.83, 1.0)], 1.75,
     [k(0.00, MT_COCK_R),
      k(0.20, ((0.22, -0.36, 0.14), (0.35, -0.55, -0.76))),
      k(0.36, ((0.04, -0.30, 0.46), (0.08, -0.15, 0.99))),
      k(0.50, ((0.00, 0.08, 0.44), (0.00, 0.95, 0.30))),
      k(0.66, ((0.00, 0.24, 0.24), (0.00, 0.55, -0.83))),
      k(0.82, ((0.00, -0.04, 0.50), (0.00, 0.30, 0.95))),
      k(0.94, ((0.00, -0.30, 0.46), (0.00, -0.60, 0.80))),
      k(1.08, ((0.00, -0.46, 0.34), (0.00, -0.95, 0.30))),
      k(1.40, ((0.08, -0.10, 0.34), (0.20, 0.85, 0.10))),
      k(1.68, MT_HIGH), k(1.75, MT_HIGH)],
     twist=[(0, 26), (0.3, 10), (0.6, 0), (1.2, 0), (1.6, 0)],
     lean=[(0, 0), (0.6, -6), (0.95, 16), (1.3, 6), (1.7, 0)],
     events=hits((0.36, 0.52), (0.88, 1.02)) + trail(0.30, 1.08) + [('cancel_open', 1.20)],
     body=dict(step='Left', stride=0.30, drop=0.12, shift=0.13))
CYCLE = [k(0.00, MT_COCK_R)] + path(0.12, 0.62, TALHO) + [k(0.75, MT_COCK_L)] + path(0.87, 1.37, REVES) + [k(1.50, MT_COCK_R)]
CYCLE_TWIST = [(0, 26), (0.33, 0), (0.60, -24), (0.75, -26), (1.08, 0), (1.35, 24), (1.50, 26)]
CYCLE_EVENTS = hits((0.24, 0.40), (0.99, 1.15)) + trail(0.0, 1.5) + [('cancel_open', 0.0)]
clip('gs_mt_cycle', [('Idle_02', 0.0, 1.83, 1.22)], 1.50, CYCLE, twist=CYCLE_TWIST, loop=True, events=CYCLE_EVENTS,
     body=dict(step=None, drop=0.07, shift=0.07, base=0.05))
clip('gs_mt_cycle_advance', [('Casual_Walk', 0.0, 1.40, 0.933)], 1.50, CYCLE, twist=CYCLE_TWIST, loop=True,
     travel='walk', root=True, events=CYCLE_EVENTS)
clip('gs_mt_cycle_retreat', [('Casual_Walk', 1.40, 1.40, -0.933)], 1.50, CYCLE, twist=CYCLE_TWIST, loop=True,
     travel='walk-back', root=True, events=CYCLE_EVENTS)
clip('gs_mt_spin_clear', [('Axe_Spin_Attack', 0.0, 2.50, 1.0)], 2.45,
     [k(0.00, MT_COCK_R),
      k(0.30, ((0.26, -0.08, 0.16), (0.90, 0.12, -0.40))),
      k(0.50, ((0.10, -0.20, 0.44), (0.40, -0.04, 0.92))),
      k(0.85, ((0.00, -0.22, 0.50), (-0.30, -0.06, 0.95))),
      k(1.20, ((-0.10, -0.24, 0.46), (-0.55, -0.08, 0.83))),
      k(1.45, ((-0.24, -0.40, 0.30), (-0.80, -0.50, 0.30))),
      k(1.95, ((0.06, -0.10, 0.34), (0.20, 0.85, 0.10))),
      k(2.35, MT_HIGH), k(2.45, MT_HIGH)],
     events=hits((0.50, 1.30)) + trail(0.40, 1.45) + [('cancel_open', 1.75)], root=True)

# ---- Zweihander: the formation breaker --------------------------------------
STANCE = [('Attack', 0.0, 3.0, 0.0)]     # the wide low stance, held
clip('gs_zw_idle', STANCE, 3.0,
     [k(0, ZW_HIGH), k(1.5, ((0.20, 0.03, 0.15), (0.25, 0.77, -0.59))), k(3.0, ZW_HIGH)],
     lean=[(0, 0), (1.5, 2), (3.0, 0)], twist=[(0, 0), (1.5, -2), (3.0, 0)], loop=True)
clip('gs_zw_overhead', [('Attack', 0.0, 2.79, 1.0)], 2.79,
     [k(0.00, ZW_HIGH),
      k(0.55, ((0.12, 0.26, 0.00), (0.35, 0.55, -0.76))),
      k(0.84, ((0.08, 0.24, 0.26), (0.20, 0.92, 0.10))),
      k(1.02, ((-0.02, -0.20, 0.50), (-0.25, -0.40, 0.88))),
      k(1.24, ((-0.22, -0.48, 0.34), (-0.55, -0.80, 0.15))),
      k(1.75, ((-0.20, -0.46, 0.33), (-0.50, -0.82, 0.20))),
      k(2.15, ((0.10, 0.00, 0.30), (0.20, 0.90, 0.20))),
      k(2.60, ZW_HIGH), k(2.79, ZW_HIGH)],
     twist=[(0, 0), (0.55, 18), (0.9, 10), (1.1, -16), (1.6, -18), (2.4, 0)],
     events=hits((0.94, 1.14)) + trail(0.84, 1.30) + [('armor_open', 0.45), ('armor_close', 1.30),
                                                       ('knockback', 1.04), ('cancel_open', 1.90)])
clip('gs_zw_sweep', [('Attack', 0.0, 0.05, 0.0), ('Heavy_Hammer_Swing', 0.0, 1.40, 1.0), ('Attack', 0.0, 1.0, 0.0)], 2.35,
     [k(0.00, ZW_HIGH),
      k(0.45, ((0.30, -0.05, 0.15), (0.85, 0.30, -0.45))),
      k(0.80, ((0.22, -0.15, 0.38), (0.90, 0.00, 0.42))),
      k(1.00, ((0.00, -0.18, 0.50), (0.00, -0.05, 1.00))),
      k(1.20, ((-0.25, -0.20, 0.35), (-0.90, -0.05, 0.30))),
      k(1.45, ((-0.28, -0.18, 0.15), (-0.85, 0.00, -0.50))),
      k(1.95, ((0.05, 0.00, 0.30), (0.10, 0.90, 0.20))),
      k(2.30, ZW_HIGH), k(2.35, ZW_HIGH)],
     events=hits((1.12, 1.50)) + trail(0.95, 1.60) + [('knockback', 1.32), ('cancel_open', 1.85)], root=True, xfade=0.35)
clip('gs_zw_grip_switch', STANCE, 0.95,
     [k(0.00, ZW_HIGH),
      k(0.35, ((0.14, -0.26, 0.26), (0.00, 0.50, 0.86))),
      k(0.70, ZW_HALF), k(0.95, ZW_HALF)],
     gap=[(0, GRIP_OFF), (0.35, GRIP_OFF), (0.62, RICASSO)], wl=[(0, 1), (0.35, 1), (0.48, 0.35), (0.62, 1)],
     lean=[(0, 0), (0.7, 6)], events=[('grip_switch', 0.50)])
clip('gs_zw_half_idle', STANCE, 3.0,
     [k(0, ZW_HALF), k(1.5, ((0.14, -0.37, 0.07), (-0.11, 0.25, 0.96))), k(3.0, ZW_HALF)],
     gap=[(0, RICASSO)], lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True)
clip('gs_zw_half_thrust', STANCE, 1.30,
     [k(0.00, ZW_HALF),
      k(0.28, ((0.18, -0.36, -0.06), (-0.12, 0.26, 0.96))),
      k(0.46, ((0.04, -0.30, 0.40), (-0.06, 0.18, 0.98))),
      k(0.62, ((0.04, -0.31, 0.38), (-0.06, 0.18, 0.98))),
      k(1.00, ZW_HALF), k(1.30, ZW_HALF)],
     gap=[(0, RICASSO)], lean=[(0, 6), (0.28, 2), (0.46, 16), (0.62, 15), (1.0, 6)],
     twist=[(0, 0), (0.28, 10), (0.46, -6), (1.0, 0)],
     events=hits((0.40, 0.56)) + [('cancel_open', 0.72)], body=dict(step='Right', stride=0.30, drop=0.05, lean=4))
clip('gs_zw_pommel', STANCE, 1.40,
     [k(0.00, ZW_HALF),
      k(0.22, ((0.08, -0.30, 0.30), (-0.90, 0.05, 0.42))),
      k(0.40, ((0.12, -0.20, 0.24), (-0.80, 0.12, -0.58))),
      k(0.56, ((0.06, -0.12, 0.50), (-0.74, 0.14, -0.66))),
      k(0.72, ((0.07, -0.13, 0.48), (-0.75, 0.13, -0.65))),
      k(0.98, ((0.08, -0.30, 0.30), (-0.90, 0.05, 0.42))),
      k(1.25, ZW_HALF), k(1.40, ZW_HALF)],
     gap=[(0, RICASSO)], lean=[(0, 6), (0.40, 4), (0.56, 14), (1.1, 6)],
     twist=[(0, 0), (0.40, -14), (0.56, 10), (1.0, 0)],
     events=hits((0.48, 0.62)) + [('knockback', 0.55), ('cancel_open', 0.85)], body=dict(step='Right', stride=0.24, drop=0.05, lean=4))
clip('gs_zw_hook_pull', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38,
     [k(0.00, ZW_HALF, edge=(0, 1, 0)),
      k(0.25, ((0.04, -0.30, 0.34), (-0.15, 0.25, 0.95)), edge=(0, 1, 0)),
      k(0.42, ((0.03, -0.30, 0.36), (-0.15, 0.25, 0.95)), edge=(1, 0, 0.16)),
      k(0.75, ((-0.02, -0.36, 0.08), (-0.65, 0.02, 0.76)), edge=(0.76, 0, 0.65)),
      k(1.10, ZW_HALF, edge=(0, 1, 0)), k(1.38, ZW_HALF, edge=(0, 1, 0))],
     gap=[(0, RICASSO)], edge='keyed0',
     events=hits((0.36, 0.50)) + [('disarm', 0.72), ('cancel_open', 0.95)])
clip('gs_zw_grip_return', STANCE, 0.95,
     [k(0.00, ZW_HALF),
      k(0.30, ((0.14, -0.26, 0.26), (0.00, 0.50, 0.86))),
      k(0.70, ZW_HIGH), k(0.95, ZW_HIGH)],
     gap=[(0, RICASSO), (0.18, RICASSO), (0.45, GRIP_OFF)], wl=[(0, 1), (0.18, 1), (0.32, 0.35), (0.45, 1)],
     lean=[(0, 6), (0.7, 0)], events=[('grip_switch', 0.32)])

# ---- Spadone: the duellist's greatsword -------------------------------------
SP_STANCE = [('Right_Hand_Sword_Slash', 0.0, 3.66, 0.0)]    # a fencer's forward stance, held
clip('gs_sp_guard_head', SP_STANCE, 3.66,
     [k(0, SP_HEAD), k(1.83, ((0.10, 0.15, 0.37), (-0.56, 0.47, 0.68))), k(3.66, SP_HEAD)],
     lean=[(0, 0), (1.83, 2), (3.66, 0)], twist=[(0, 0), (1.83, 2), (3.66, 0)], loop=True)
clip('gs_sp_guard_iron', SP_STANCE, 3.66,
     [k(0, SP_IRON), k(1.83, ((0.12, -0.15, 0.47), (-0.08, 0.13, 0.99))), k(3.66, SP_IRON)],
     lean=[(0, 0), (1.83, 2), (3.66, 0)], loop=True, guard='iron')
clip('gs_sp_guard_change', [('Sword_Parry_Backward', 0.0, 1.29, 1.0)], 1.00,
     [k(0.00, SP_HEAD), k(0.30, ((0.12, 0.02, 0.42), (-0.35, 0.40, 0.85))), k(0.62, SP_IRON), k(1.00, SP_IRON)],
     guard='iron')
clip('gs_sp_guard_change_back', [('Sword_Parry_Backward', 0.0, 1.29, 1.0)], 1.00,
     [k(0.00, SP_IRON), k(0.32, ((0.12, 0.02, 0.42), (-0.35, 0.40, 0.85))), k(0.62, SP_HEAD), k(1.00, SP_HEAD)],
     guard='head')
clip('gs_sp_pass_cut', [('Thrust_Slash', 0.2, 2.55, 1.0)], 2.55,
     [k(0.00, SP_HEAD),
      k(0.18, ((0.12, 0.26, 0.20), (0.30, 0.76, -0.58))),
      k(0.40, ((0.06, 0.06, 0.44), (0.05, 0.80, 0.60))),
      k(0.52, ((0.00, -0.15, 0.52), (-0.20, -0.20, 0.96))),
      k(0.70, ((-0.15, -0.36, 0.40), (-0.55, -0.55, 0.62))),
      k(1.40, ((0.02, 0.02, 0.40), (-0.30, 0.62, 0.72))),
      k(2.05, SP_HEAD), k(2.55, SP_HEAD)],
     events=hits((0.44, 0.58)) + trail(0.36, 0.72) + [('cancel_open', 1.20)], root=True, guard='head', follow=0.3)
clip('gs_sp_feint', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.50,
     [k(0.00, SP_HEAD),
      k(0.24, ((0.15, 0.20, 0.30), (0.40, 0.80, 0.12))),
      k(0.40, ((0.10, 0.00, 0.45), (0.35, 0.50, 0.80))),
      k(0.48, ((0.09, 0.00, 0.45), (0.33, 0.52, 0.79))),
      k(0.62, ((-0.12, 0.15, 0.35), (-0.45, 0.75, 0.30))),
      k(0.78, ((0.00, -0.15, 0.50), (0.30, -0.20, 0.93))),
      k(0.95, ((0.15, -0.38, 0.35), (0.55, -0.60, 0.55))),
      k(1.40, SP_HEAD), k(1.50, SP_HEAD)],
     twist=[(0, 0), (0.3, 10), (0.5, 8), (0.65, -12), (0.85, 10), (1.3, 0)],
     events=hits((0.72, 0.86)) + trail(0.66, 0.92) + [('feint', 0.40), ('cancel_open', 1.05)], guard='head', follow=0.5,
     body=dict(step='Left', stride=0.26, drop=0.06, hips=0.4))
clip('gs_sp_thrust', [('Right_Hand_Sword_Slash', 0.0, 1.5, 0.8)], 1.875,
     [k(0.00, SP_IRON),
      k(0.30, ((0.13, -0.12, 0.20), (-0.05, 0.12, 0.99))),
      k(0.62, ((0.05, -0.08, 0.66), (-0.04, 0.08, 1.00))),
      k(0.95, ((0.05, -0.09, 0.64), (-0.04, 0.08, 1.00))),
      k(1.50, SP_IRON), k(1.875, SP_IRON)],
     gap=[(0, GRIP_OFF), (0.30, GRIP_OFF), (0.62, 0.20), (0.95, 0.20), (1.50, GRIP_OFF)],
     lean=[(0, 0), (0.30, -4), (0.62, 14), (0.95, 13), (1.5, 0)],
     events=hits((0.52, 0.70)) + [('cancel_open', 1.05)], guard='iron', follow=0.15,
     body=dict(step='Left', stride=0.34, drop=0.07, lean=4, hips=0.3))
clip('gs_sp_parry_riposte', [('Sword_Parry_Backward', 0.0, 0.70, 1.0), ('Right_Hand_Sword_Slash', 0.40, 1.10, 1.0)], 1.70,
     [k(0.00, SP_HEAD),
      k(0.14, ((0.16, 0.05, 0.38), (-0.75, 0.55, 0.36))),
      k(0.40, ((0.15, 0.06, 0.36), (-0.74, 0.56, 0.36))),
      k(0.58, ((0.12, 0.24, 0.24), (0.30, 0.80, -0.50))),
      k(0.76, ((0.00, -0.12, 0.52), (-0.25, -0.20, 0.95))),
      k(0.92, ((-0.14, -0.36, 0.40), (-0.55, -0.55, 0.62))),
      k(1.40, SP_HEAD), k(1.70, SP_HEAD)],
     events=[('parry_open', 0.02), ('parry_close', 0.42)] + hits((0.68, 0.82)) + trail(0.60, 0.94) + [('cancel_open', 1.10)],
     guard='head', follow=0.5)


# ---------------------------------------------------------------------------
# Maths
# ---------------------------------------------------------------------------
def quat_to_m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def m_to_quat(m):
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, kk = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1 + m[i, i] - m[j, j] - m[kk, kk]) * 2
        q = [0, 0, 0, (m[kk, j] - m[j, kk]) / s]
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[kk] = (m[kk, i] + m[i, kk]) / s
    q = np.array(q)
    return q / np.linalg.norm(q)


def trs(t, q, s):
    m = np.eye(4)
    m[:3, :3] = quat_to_m(q) * np.array(s)
    m[:3, 3] = t
    return m


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-12 else v


def nlerp(a, b, f):
    if a @ b < 0: b = -b
    return unit(a * (1 - f) + b * f)


def rot_between(a, b):
    a, b = unit(a), unit(b)
    v = np.cross(a, b); c = float(a @ b); s = np.linalg.norm(v)
    if s < 1e-9: return np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]) / s
    th = math.atan2(s, c)
    return np.eye(3) + math.sin(th) * K + (1 - math.cos(th)) * K @ K


def axis_angle(axis, ang):
    a = unit(np.array(axis, float))
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(ang) * K + (1 - math.cos(ang)) * K @ K


def catmull(keys, t):
    """Catmull-Rom through (time, value) keys (uneven spacing); clamps outside."""
    ts = [kk[0] for kk in keys]
    if len(keys) == 1: return np.array(keys[0][1], float)
    if t <= ts[0]: return np.array(keys[0][1], float)
    if t >= ts[-1]: return np.array(keys[-1][1], float)
    i = int(np.clip(np.searchsorted(ts, t, side='right') - 1, 0, len(keys) - 2))
    p1, p2 = np.array(keys[i][1], float), np.array(keys[i + 1][1], float)
    t1, t2 = ts[i], ts[i + 1]
    p0, t0 = (np.array(keys[i - 1][1], float), ts[i - 1]) if i > 0 else (p1, t1 - (t2 - t1))
    p3, t3 = (np.array(keys[i + 2][1], float), ts[i + 2]) if i + 2 < len(keys) else (p2, t2 + (t2 - t1))
    m1 = (p2 - p0) / (t2 - t0) * (t2 - t1)
    m2 = (p3 - p1) / (t3 - t1) * (t2 - t1)
    u = np.clip((t - t1) / (t2 - t1), 0, 1)
    return (2 * u ** 3 - 3 * u ** 2 + 1) * p1 + (u ** 3 - 2 * u ** 2 + u) * m1 + (-2 * u ** 3 + 3 * u ** 2) * p2 + (u ** 3 - u ** 2) * m2


def smooth_keys(keys, t, default):
    """Smoothstep between scalar keys (no overshoot): weights, gaps, angles."""
    if not keys: return default
    ts = [kk[0] for kk in keys]
    if t <= ts[0]: return keys[0][1]
    if t >= ts[-1]: return keys[-1][1]
    i = int(np.searchsorted(ts, t, side='right') - 1)
    a, b = keys[i], keys[i + 1]
    u = (t - a[0]) / max(1e-6, b[0] - a[0])
    u = u * u * (3 - 2 * u)
    return a[1] + (b[1] - a[1]) * u


def sample(times, vals, t):
    kk = int(np.clip(np.searchsorted(times, t) - 1, 0, len(times) - 2))
    f = np.clip((t - times[kk]) / max(times[kk + 1] - times[kk], 1e-6), 0, 1)
    a, b = vals[kk], vals[kk + 1]
    if a.shape[0] == 4 and a @ b < 0: b = -b
    return a * (1 - f) + b * f


# ---------------------------------------------------------------------------
# The rig
# ---------------------------------------------------------------------------
class Rig:
    def __init__(self, g):
        self.g = g
        self.nodes = g.json['nodes']
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get('children', [])}
        self.index = {n.get('name'): i for i, n in enumerate(self.nodes)}
        self.base = {i: (np.array(n.get('translation', [0, 0, 0]), float), np.array(n.get('rotation', [0, 0, 0, 1]), float),
                         np.array(n.get('scale', [1, 1, 1]), float)) for i, n in enumerate(self.nodes)}
        joints = set(g.json['skins'][0]['joints'])
        keep = set()
        for j in joints:
            i = j
            while i is not None:
                keep.add(i); i = self.parent.get(i)
        self.joints = sorted(joints)
        self.order = []
        def visit(i):
            if i in self.order: return
            if i in self.parent: visit(self.parent[i])
            self.order.append(i)
        for i in sorted(keep): visit(i)
        self.anims = {a['name']: a for a in g.json['animations']}
        self.cache = {}
        # Rest arm lengths, and each hand's own axis along its forearm (hand space).
        self.L = {i: [self.base[i][0].copy(), self.base[i][1].copy(), self.base[i][2]] for i in self.order}
        self.solve()
        self.arm_len, self.hand_axis = {}, {}
        for side in ('Right', 'Left'):
            self.arm_len[side] = (np.linalg.norm(self.pos(side + 'ForeArm') - self.pos(side + 'Arm')),
                                  np.linalg.norm(self.pos(side + 'Hand') - self.pos(side + 'ForeArm')))
            j = self.index[side + 'Hand']
            self.hand_axis[side] = quat_to_m(unit(self.base[j][1])).T @ unit(self.base[j][0])

    def channels(self, name):
        if name not in self.cache:
            anim = self.anims[name]
            ch = {}
            for c in anim['channels']:
                s = anim['samplers'][c['sampler']]
                ch[(c['target']['node'], c['target']['path'])] = (np.array(self.g.read(s['input']), float),
                                                                  np.array(self.g.read(s['output']), float))
            dur = max(v[0][-1] for v in ch.values())
            self.cache[name] = (ch, dur)
        return self.cache[name]

    def local(self, name, t):
        ch, dur = self.channels(name)
        t = min(max(t, 0.0), dur)
        L = {}
        for i in self.order:
            T, R, S = self.base[i]
            if (i, 'translation') in ch: T = sample(*ch[(i, 'translation')], t)
            if (i, 'rotation') in ch: R = unit(sample(*ch[(i, 'rotation')], t))
            L[i] = [T.copy(), R.copy(), S]
        return L

    def animated(self, name):
        ch, _ = self.channels(name)
        return {i for (i, p) in ch if p != 'scale'}

    def set_local(self, L):
        self.L = L
        self.solve()

    def solve(self):
        self.W = {}
        for i in self.order:
            m = trs(*self.L[i])
            self.W[i] = self.W[self.parent[i]] @ m if i in self.parent else m

    def pos(self, name):
        return self.W[self.index[name]][:3, 3]

    def set_world(self, name, Wn):
        i = self.index[name]
        Lm = np.linalg.inv(self.W[self.parent[i]]) @ Wn
        R = Lm[:3, :3]
        self.L[i][1] = m_to_quat(R / np.linalg.norm(R, axis=0))
        self.solve()

    def turn(self, name, R3):
        """Rotates joint `name` (and so its subtree) by world rotation R3 about its own origin."""
        i = self.index[name]
        W = self.W[i].copy()
        W[:3, :3] = R3 @ W[:3, :3]
        self.set_world(name, W)

    def arm(self, side, hand_world, pole, up=None, prev=None):
        """Two-bone IK. With `up` given, the elbow goes round the shoulder-wrist
        line to wherever the forearm best lines up with the hand (the wrist
        bending least), kept below the shoulder and near last frame's choice
        (`prev`, a dict per side); `pole` is the default it leans toward."""
        ua, fa, hd = (side + n for n in ('Arm', 'ForeArm', 'Hand'))
        s, e, w = self.pos(ua), self.pos(fa), self.pos(hd)
        L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
        t = hand_world[:3, 3]
        d = t - s
        dl = min(np.linalg.norm(d), (L1 + L2) * 0.999)
        n = unit(d)
        a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl)
        h = math.sqrt(max(0.0, L1 * L1 - a * a))
        u = unit((pole - s) - ((pole - s) @ n) * n)
        w2 = s + n * dl
        if up is not None:
            j = self.index[hd]
            axis = unit(self.base[j][0])
            a_w = unit(hand_world[:3, :3] / np.linalg.norm(hand_world[:3, :3], axis=0) @ (quat_to_m(unit(self.base[j][1])).T @ axis))
            v0 = np.cross(n, u)
            best, pick = 1e9, 0.0
            last = prev.get(side) if prev is not None else None
            for kk in range(36):
                phi = math.radians(kk * 10 - 180)
                c = s + n * a + (u * math.cos(phi) + v0 * math.sin(phi)) * h
                swing = math.degrees(math.acos(np.clip(unit(w2 - c) @ a_w, -1, 1)))
                cost = swing + abs(kk * 10 - 180) * 0.12
                rise = (c - s) @ up
                if rise > 0.02: cost += (rise - 0.02) * 400
                if last is not None:
                    dphi = abs((math.degrees(phi) - last + 540) % 360 - 180)
                    cost += dphi * 0.6
                if cost < best: best, pick = cost, phi
            if prev is not None: prev[side] = math.degrees(pick)
            u = unit(u * math.cos(pick) + v0 * math.sin(pick))
        e2 = s + n * a + u * h
        Wua = self.W[self.index[ua]].copy()
        hax = getattr(self, 'hinge_axes', {}).get(side) if getattr(self, 'hinge_on', False) else None
        nb = np.cross(e2 - s, w2 - e2)
        if hax is not None and np.linalg.norm(nb) > 1e-4:
            # `hinge`: the upper arm turned about its own line so the elbow bends about its natural axis (the one
            # the stock walk's elbow bends about), never sideways or backwards (Cameron, 15 Dec: "the arm, it's
            # bending backwards unnaturally"). Without it only the swing is set and the twist is whatever it was.
            norms = np.linalg.norm(Wua[:3, :3], axis=0)
            R0 = Wua[:3, :3] / norms
            a_l = unit(R0.T @ (e - s))
            h_l = unit(hax - (hax @ a_l) * a_l)
            a_w = unit(e2 - s)
            h_w = unit(nb - (nb @ a_w) * a_w)
            Bl = np.stack([a_l, h_l, np.cross(a_l, h_l)], 1)
            Bw = np.stack([a_w, h_w, np.cross(a_w, h_w)], 1)
            Wua[:3, :3] = (Bw @ Bl.T) * norms
        else:
            Wua[:3, :3] = rot_between(e - s, e2 - s) @ Wua[:3, :3]
        self.set_world(ua, Wua)
        e, w = self.pos(fa), self.pos(hd)
        Wfa = self.W[self.index[fa]].copy()
        Wfa[:3, :3] = rot_between(w - e, w2 - e) @ Wfa[:3, :3]
        self.set_world(fa, Wfa)
        # The forearm takes half the hand's roll about its own axis (as the
        # radius turns about the ulna), so the wrist doesn't wring.
        Whd = self.W[self.index[hd]].copy()
        Whd[:3, :3] = hand_world[:3, :3]
        self.set_world(hd, Whd)
        _, roll = self.swing_twist(side, signed=True)
        if prev is not None:
            # Followed round past half a turn: wrapped from 180 to -180, half of it spun the forearm
            # half a turn in one frame (29 Nov 2026; polish.py takes those out of clips already made).
            last = prev.get(side + ' roll')
            if last is not None: roll += 360.0 * round((last - roll) / 360.0)
            prev[side + ' roll'] = roll
        axis = unit(self.pos(hd) - self.pos(fa))
        Wfa = self.W[self.index[fa]].copy()
        Wfa[:3, :3] = axis_angle(axis, math.radians(roll) * 0.5) @ Wfa[:3, :3]
        self.set_world(fa, Wfa)
        Whd = self.W[self.index[hd]].copy()
        Whd[:3, :3] = hand_world[:3, :3]
        self.set_world(hd, Whd)
        return np.linalg.norm(self.pos(hd) - t)

    def swing_twist(self, side, signed=False):
        """The hand's turn from its rest pose against the forearm: swing (the
        wrist bending) and twist (roll about the forearm), degrees."""
        j = self.index[side + 'Hand']
        axis = unit(self.base[j][0])
        d = quat_to_m(unit(self.L[j][1])) @ quat_to_m(unit(self.base[j][1])).T
        dq = m_to_quat(d)
        p = (dq[:3] @ axis) * axis
        tw = unit(np.array([p[0], p[1], p[2], dq[3]]))
        if tw[3] < 0: tw = -tw
        twist = math.degrees(2 * math.atan2(np.linalg.norm(tw[:3]), tw[3]))
        if signed and tw[:3] @ axis < 0: twist = -twist
        sw = d @ quat_to_m(tw).T
        swing = math.degrees(math.acos(np.clip((np.trace(sw) - 1) / 2, -1, 1)))
        return swing, twist


WRIST_EASE, WRIST_MOST = 60.0, 85.0      # deg: a wrist bends freely to the first, and never past the second


def unbend(rig, side, share=1.0):
    """Eases a wrist bent too far back toward its forearm (29 Nov 2026: keyed blades had forced wrists
    to 100-160 deg). Returns True if it moved."""
    swing, _ = rig.swing_twist(side)
    ease, most = getattr(rig, 'wrist_limits', None) or (WRIST_EASE, WRIST_MOST)   # (a clip's own: spec 'wrist')
    if swing <= ease: return False
    span = most - ease
    want = ease + span * (1.0 - math.exp(-(swing - ease) / span))
    h = rig.index[side + 'Hand']
    axis = unit(rig.base[h][0])
    P = rig.W[rig.parent[h]][:3, :3]; P = P / np.linalg.norm(P, axis=0)
    d = quat_to_m(unit(rig.L[h][1])) @ quat_to_m(unit(rig.base[h][1])).T
    turn = rot_between(d @ axis, axis)
    w = np.array([turn[2, 1] - turn[1, 2], turn[0, 2] - turn[2, 0], turn[1, 0] - turn[0, 1]])
    if np.linalg.norm(w) < 1e-6: return False
    W = rig.W[h].copy()
    W[:3, :3] = P @ axis_angle(w, math.radians((swing - want) * share)) @ P.T @ W[:3, :3]
    rig.set_world(side + 'Hand', W)
    return True


def body_drive(spec, t):
    """The whole-body drive at clip time t (spec['body']): hip yaw (deg, the sign of the twist),
    weight forward (m), sink (m), extra lean (deg), and the stepping foot's offset (forward, up)."""
    b = spec.get('body')
    if b is None: return None
    E = spec['length']
    ev = spec.get('events', [])
    opens = sorted(x for n, x in ev if n == 'hit_open')
    closes = sorted(x for n, x in ev if n == 'hit_close')
    if not opens: return None
    canc = next((x for n, x in ev if n == 'cancel_open' and x > opens[0]), None)
    loop = spec.get('loop')
    drop, shift, lean = b.get('drop', 0.12), b.get('shift', 0.18), b.get('lean', 9.0)
    base = b.get('base', 0.03)
    # Sink and weight: a coil back before each blow, the drive through it, then back up.
    sink = fwd = ln = 0.0
    for k, (h0, h1) in enumerate(zip(opens, closes)):
        hm = (h0 + h1) / 2
        w0 = max(0.0, h0 - 0.32)
        # Only the first blow coils back (later ones flow on from the one before; a stepped foot stays reachable).
        coil = smooth_keys([(w0, 0.0), (h0 - 0.06, 1.0), (h0 + 0.02, 0.0)], t, 0.0) if k == 0 and w0 <= t < h0 + 0.02 else 0.0
        drive = smooth_keys([(h0 - 0.08, 0.0), (hm, 1.0), (h1 + 0.06, 0.85), (h1 + 0.30, 0.0)], t, 0.0) if h0 - 0.08 <= t <= h1 + 0.30 else 0.0
        sink = max(sink, drop * drive + 0.025 * coil)
        fwd += shift * drive - 0.05 * coil
        ln += lean * drive - 3.0 * coil
    fwd = min(fwd, shift * 1.1)        # (overlapping blows don't stack past one drive)
    sink = min(sink, drop * 1.1)
    # A held athletic crouch through the move, none at its ends (so it meets the guard clips).
    if loop:
        held = 1.0
    else:
        held = smooth_keys([(0.0, 0.0), (max(0.05, opens[0] - 0.3), 1.0), (canc or closes[-1] + 0.3, 1.0), (E, 0.0)], t, 0.0)
    sink += base * held
    hips = b.get('hips', 0.5)
    yaw = hips * smooth_keys(spec.get('twist'), t + 0.06, 0.0)
    step = None
    if b.get('step') and not loop:
        stride = b.get('stride', 0.34)
        a0, a1 = opens[0] - 0.18, opens[0] + 0.02
        r1 = canc if canc else closes[-1] + 0.3
        r1 = min(r1, E - 0.04)
        r0 = min(closes[-1] + 0.04, r1 - 0.12)
        f = smooth_keys([(a0, 0.0), (a1, 1.0), (r0, 1.0), (r1, 0.0)], t, 0.0)
        lift = 0.0
        if a0 < t < a1: lift = b.get('lift', 0.07) * math.sin(math.pi * (t - a0) / (a1 - a0))
        if r0 < t < r1: lift = 0.05 * math.sin(math.pi * (t - r0) / (r1 - r0))
        step = (b['step'], stride * f, lift, 0.05 * f)
        # While a foot is out in front, the weight stays over it (between blows too).
        sink = max(sink, drop * 0.75 * f)
        fwd = max(fwd, shift * 0.65 * f)
    return dict(yaw=yaw, fwd=fwd, sink=sink, lean=ln, step=step, spine=b.get('spine', 0.75))


def solve_leg(rig, side, foot_W, pole):
    """Two-bone IK for a leg: the foot to foot_W (position and turn), the knee toward `pole`.
    Returns how far the foot fell short (m)."""
    ul, lg, ft = side + 'UpLeg', side + 'Leg', side + 'Foot'
    s, e, w = rig.pos(ul), rig.pos(lg), rig.pos(ft)
    L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
    t = foot_W[:3, 3]
    d = t - s
    dl = min(np.linalg.norm(d), (L1 + L2) * 0.999)
    n = unit(d)
    a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl)
    h = math.sqrt(max(0.0, L1 * L1 - a * a))
    u = unit((pole - s) - ((pole - s) @ n) * n)
    e2, w2 = s + n * a + u * h, s + n * dl
    W = rig.W[rig.index[ul]].copy(); W[:3, :3] = rot_between(e - s, e2 - s) @ W[:3, :3]; rig.set_world(ul, W)
    e, w = rig.pos(lg), rig.pos(ft)
    W = rig.W[rig.index[lg]].copy(); W[:3, :3] = rot_between(w - e, w2 - e) @ W[:3, :3]; rig.set_world(lg, W)
    W = rig.W[rig.index[ft]].copy(); W[:3, :3] = foot_W[:3, :3]; rig.set_world(ft, W)
    return float(np.linalg.norm(rig.pos(ft) - t))


def apply_body(rig, spec, t, report=None):
    """Lays the whole-body drive over the source pose now in `rig` (see body_drive)."""
    drv = body_drive(spec, t)
    if drv is None: return None
    hips = rig.index['Hips']
    src = {}
    for sd in ('Left', 'Right'):
        src[sd] = (rig.W[rig.index[sd + 'Foot']].copy(), rig.pos(sd + 'Leg').copy(), rig.pos(sd + 'ToeBase').copy())
    ls, rs = rig.pos('LeftArm'), rig.pos('RightArm')
    RIGHT = rs - ls; RIGHT[1] = 0; RIGHT = unit(RIGHT)
    FWD = np.cross(UP, RIGHT)
    sgn = 1 if (axis_angle(UP, 0.3) @ RIGHT) @ FWD < 0 else -1      # + : the right shoulder back
    yaw = math.radians(drv['yaw'])
    face = V(0.0, 0.0, 1.0)                                          # the character's facing
    rig.turn('Hips', axis_angle(UP, sgn * yaw))
    Wp = rig.W[rig.parent[hips]]
    rig.L[hips][0] = rig.L[hips][0] + np.linalg.inv(Wp[:3, :3]) @ (face * drv['fwd'] - UP * drv['sink'])
    rig.solve()
    # Lean (forward into the blow) over the spine; the head stays on the target.
    if drv['lean']:
        lsgn = 1 if (axis_angle(RIGHT, 0.3) @ UP) @ FWD > 0 else -1
        for name, share in (('Spine', 0.4), ('Spine01', 0.35), ('Spine02', 0.25)):
            rig.turn(name, axis_angle(RIGHT, lsgn * math.radians(drv['lean'] * share)))
    rig.turn('neck', axis_angle(UP, -sgn * yaw * 0.5))
    miss = 0.0
    for sd in ('Left', 'Right'):
        Wf, knee, toe = src[sd]
        T = Wf.copy()
        side_out = RIGHT * (1 if sd == 'Right' else -1)
        if drv['step'] and drv['step'][0] == sd:
            _, f, lift, out = drv['step']
            off = face * f + UP * lift + side_out * out
            T[:3, 3] = T[:3, 3] + off
            toe = toe + off
        elif drv['step'] or abs(yaw) > 0.05:
            # The planted (rear) foot pivots on its ball with the hips.
            R = axis_angle(UP, sgn * yaw * 0.6)
            T[:3, :3] = R @ T[:3, :3]
            T[:3, 3] = toe + R @ (T[:3, 3] - toe)
        tdir = toe - T[:3, 3]; tdir[1] = 0; tdir = unit(tdir)
        pole = knee + tdir * 0.5 + side_out * 0.08 + UP * 0.1
        miss = max(miss, solve_leg(rig, sd, T, pole))
    if report is not None and miss > report.get('leg_miss', 0.0):
        report['leg_miss'], report['leg_miss_t'] = miss, t
    return drv


def weapon_frame(grip, blade, edge):
    y = unit(blade); z = unit(edge - (edge @ y) * y); x = np.cross(y, z)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, z, grip
    return m


# ---------------------------------------------------------------------------
# Building one clip
# ---------------------------------------------------------------------------
UP = V(0, 1, 0)
XFADE = 0.15


def source_pose(rig, src, t, xfade=XFADE):
    """The legs and trunk at clip time t: segments in turn, crossfaded."""
    start = 0.0
    segs = []
    for (name, at, dur, rate) in src:
        segs.append((start, name, at, dur, rate))
        start += dur if rate == 0 else dur / abs(rate)
    idx = 0
    for i, (s0, *_rest) in enumerate(segs):
        if t >= s0: idx = i
    def at_seg(i, tt):
        s0, name, at, dur, rate = segs[i]
        u = max(0.0, tt - s0)
        span = dur if rate == 0 else dur / abs(rate)
        u = min(u, span)
        return rig.local(name, at + rate * u if rate != 0 else at)
    L = at_seg(idx, t)
    s0 = segs[idx][0]
    if idx > 0 and t - s0 < xfade:
        prev = at_seg(idx - 1, t)
        f = (t - s0) / xfade; f = f * f * (3 - 2 * f)
        for i in L:
            L[i][0] = prev[i][0] * (1 - f) + L[i][0] * f
            L[i][1] = nlerp(prev[i][1], L[i][1], f)
    return L


NE = 24          # candidate rolls of the blade per frame


def arm_cost(rig, side, s, hand_rot, wrist, pole, up):
    """Least wrist bend (deg) over every elbow placement, plus the elbow's
    penalties (above the shoulder; far from its default) - vectorised."""
    L1, L2 = rig.arm_len[side]
    d = wrist - s
    dl = min(np.linalg.norm(d), (L1 + L2) * 0.999)
    n = unit(d)
    a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl)
    h = math.sqrt(max(0.0, L1 * L1 - a * a))
    u = unit((pole - s) - ((pole - s) @ n) * n)
    v0 = np.cross(n, u)
    phi = np.radians(np.arange(36) * 10 - 180.0)
    c = s + n * a + (np.outer(np.cos(phi), u) + np.outer(np.sin(phi), v0)) * h
    w2 = s + n * dl
    f = w2 - c
    f = f / np.linalg.norm(f, axis=1, keepdims=True)
    a_w = unit(hand_rot @ rig.hand_axis[side])
    swing = np.degrees(np.arccos(np.clip(f @ a_w, -1, 1)))
    cost = swing + np.abs(np.degrees(phi)) * 0.12
    rise = (c - s) @ up
    cost += np.where(rise > 0.02, (rise - 0.02) * 400, 0.0)
    over = max(0.0, np.linalg.norm(d) - (L1 + L2) * 0.97)
    return float(cost.min()) + over * 300


def choose_edges(rig, spec, frames, vel, keyed_edge, sock, sock_l, mode):
    """The blade's roll each frame: the one that lets both forearms come from
    their own shoulders with the least wrist bend, with the edge leading the cut
    (auto) or near the keyed edge, chosen as one smooth path over the clip
    (dynamic programming: turning the blade costs)."""
    n = len(frames)
    th = np.radians(np.arange(NE) * (360.0 / NE))
    unary = np.zeros((n, NE))
    bases = []
    for i, f in enumerate(frames):
        b = f['blade']
        p = unit(np.cross(b, V(0, 1, 0)) if abs(b[1]) < 0.95 else np.cross(b, V(1, 0, 0)))
        q = np.cross(b, p)
        bases.append((p, q))
        cand = np.outer(np.cos(th), p) + np.outer(np.sin(th), q)
        t = f['t']
        gap = smooth_keys(spec.get('gap'), t, GRIP_OFF)
        wr = smooth_keys(spec.get('wr'), t, 1.0)
        wl = smooth_keys(spec.get('wl'), t, 1.0)
        v = vel[i] - (vel[i] @ b) * b
        sp = np.linalg.norm(v)
        lead = np.clip((sp - 1.0) / 3.0, 0, 1)
        ke = keyed_edge(i); ke = unit(ke - (ke @ b) * b)
        locked = any(a0 <= t <= a1 for a0, a1 in spec.get('edge_lock', []))
        for c in range(NE):
            e = cand[c]
            if locked:
                unary[i, c] = math.degrees(math.acos(np.clip(e @ ke, -1, 1))) * 50
                continue
            G = weapon_frame(f['grip'], b, e)
            cost = 0.0
            for side, sk, down, w in (('Right', sock, 0.0, wr), ('Left', sock_l, gap, wl)):
                if w < 0.5 or (side == 'Left' and spec.get('left')): continue
                Gh = G.copy(); Gh[:3, 3] -= G[:3, 1] * down
                H = Gh @ np.linalg.inv(sk)
                R = H[:3, :3] / np.linalg.norm(H[:3, :3], axis=0)
                sgn = 1 if side == 'Right' else -1
                pole = f['sh'][side] + f['RIGHT'] * 0.35 * sgn - UP * 0.6 - f['FWD'] * 0.1
                cost += arm_cost(rig, side, f['sh'][side], R, H[:3, 3], pole, UP)
            if mode == 'keyed' or (mode == 'keyed0'):
                cost += math.degrees(math.acos(np.clip(e @ ke, -1, 1))) * (0.5 if mode == 'keyed' else 0.15)
            if sp > 1e-6:
                cost += math.degrees(math.acos(min(1.0, abs(e @ (v / sp))))) * 0.35 * lead
            unary[i, c] = cost
    # Viterbi over the rolls: each 15 deg step between frames costs.
    step = np.abs(((np.arange(NE)[:, None] - np.arange(NE)[None, :]) + NE // 2) % NE - NE // 2) * (360.0 / NE)
    trans = step * 0.9
    def viterbi(un):
        acc = un[0].copy()
        back = np.zeros((n, NE), int)
        for i in range(1, n):
            tot = acc[:, None] + trans
            back[i] = np.argmin(tot, axis=0)
            acc = tot[back[i], np.arange(NE)] + un[i]
        path = [int(np.argmin(acc))]
        for i in range(n - 1, 0, -1):
            path.append(back[i][path[-1]])
        return path[::-1]
    path = viterbi(unary)
    if spec.get('loop'):
        # A loop ends on the roll it starts with.
        un = unary.copy()
        un[0] += np.where(np.arange(NE) == path[0], 0, 1e6)
        un[-1] += np.where(np.arange(NE) == path[0], 0, 1e6)
        path = viterbi(un)
    # Smooth the chosen angle a little (unwrapped), then build the edges.
    ang = np.unwrap(th[path])
    if n > 4:
        k = np.array([1, 2, 3, 2, 1], float); k /= k.sum()
        pad = np.concatenate([ang[:1].repeat(2), ang, ang[-1:].repeat(2)])
        ang = np.convolve(pad, k, mode='valid')
    out = []
    for i in range(n):
        p, q = bases[i]
        out.append(unit(math.cos(ang[i]) * p + math.sin(ang[i]) * q))
    # The bases change with the blade; keep each edge continuous with the last.
    return out


def hinge_axes(rig, clip='Casual_Walk', length=4.12):
    """Each elbow's bend axis in its upper arm's own frame, as the stock walk bends it (the mean over a loop)."""
    out = {}
    for side in ('Right', 'Left'):
        acc = np.zeros(3)
        for t in np.linspace(0, length, 16, endpoint=False):
            rig.set_local(rig.local(clip, t)); rig.solve()
            s_, e_, w_ = rig.pos(side + 'Arm'), rig.pos(side + 'ForeArm'), rig.pos(side + 'Hand')
            R = rig.W[rig.index[side + 'Arm']][:3, :3]; R = R / np.linalg.norm(R, axis=0)
            acc += R.T @ np.cross(e_ - s_, w_ - e_)
        out[side] = unit(acc)
    return out


def build(rig, spec, sock, sock_l):

    rig.hinge_on = bool(spec.get('hinge'))
    rig.wrist_limits = spec.get('wrist')   # (ease, most) deg: a relaxed carry keeps its wrist near straight
    if rig.hinge_on and not hasattr(rig, 'hinge_axes'):
        rig.hinge_axes = hinge_axes(rig)
    length = spec['length']
    times = np.arange(0.0, length + 1e-4, 1.0 / FPS)
    if times[-1] < length - 1e-4: times = np.append(times, length)
    keys = spec['keys']
    gk = [(kk[0], kk[1]) for kk in keys]
    bk = [(kk[0], unit(np.array(kk[2], float))) for kk in keys]
    ek = [(kk[0], np.array(kk[3], float)) for kk in keys if kk[3] is not None]
    # An item of its own in the left hand (a shield, a second blade): its grip,
    # its grip's axis (+Y) and its face/edge (+Z), keyed like the right's.
    lkeys = spec.get('left')
    lgk = [(kk[0], kk[1]) for kk in lkeys] if lkeys else None
    lbk = [(kk[0], unit(np.array(kk[2], float))) for kk in lkeys] if lkeys else None
    lfk = [(kk[0], unit(np.array(kk[3], float))) for kk in lkeys] if lkeys else None
    edge_mode = spec.get('edge', 'auto')
    hips = rig.index['Hips']
    srcs = set()
    for s in spec['src']: srcs |= rig.animated(s[0])

    # Walking root motion: how fast the planted foot slides back in the
    # source (an in-place walk), so the hips can carry the body that fast.
    travel = 0.0
    if spec.get('travel'):
        speeds = []
        for t in times[:-1]:
            a = source_pose(rig, spec['src'], t, spec.get('xfade', XFADE)); rig.set_local(a)
            f0 = {s: rig.pos(s + 'Foot').copy() for s in ('Left', 'Right')}
            b = source_pose(rig, spec['src'], t + 1 / FPS, spec.get('xfade', XFADE)); rig.set_local(b)
            f1 = {s: rig.pos(s + 'Foot').copy() for s in ('Left', 'Right')}
            low = min(('Left', 'Right'), key=lambda s: f0[s][1])
            speeds.append(abs(f1[low][2] - f0[low][2]) * FPS)
        travel = float(np.median(speeds)) * (1 if spec['travel'] == 'walk' else -1)

    def src_yaw(t):
        rig.set_local(source_pose(rig, spec['src'], t, spec.get('xfade', XFADE)))
        r = rig.pos('RightArm') - rig.pos('LeftArm')
        return math.degrees(math.atan2(r[2], r[0]))
    ref = spec.get('ref')
    if ref is None:
        ref = {'zw_': 'Attack', 'sp_': 'Right_Hand_Sword_Slash'}.get(style_of(spec['name']), 'Idle_02')
    rig.set_local(rig.local(ref, 0.0))
    r = rig.pos('RightArm') - rig.pos('LeftArm')
    ref_yaw = math.degrees(math.atan2(r[2], r[0]))
    wrap = lambda d: (d + 180.0) % 360.0 - 180.0
    face_fix = wrap(ref_yaw - 180.0)          # the stance's chest against the facing (+Z)
    d0, d1 = wrap(ref_yaw - src_yaw(0.0)), wrap(ref_yaw - src_yaw(length))
    if spec.get('src')[0][0] in ('Axe_Spin_Attack',): d1 = d0      # a whole turn: same facing at both ends
    def match_yaw(t):
        if spec.get('no_match'): return 0.0
        u = t / max(length, 1e-6)
        ws = 1.0 - min(1.0, u / 0.4); ws = ws * ws * (3 - 2 * ws)
        we = max(0.0, (u - 0.6) / 0.4); we = we * we * (3 - 2 * we)
        # The sign: positive turns RIGHT toward the reference's.
        return -(d0 * ws + d1 * we)
    spec['_match'] = (round(d0), round(d1))

    body_report = {}

    def pose_at(t, edge_prev):
        L = source_pose(rig, spec['src'], t, spec.get('xfade', XFADE))
        if travel:
            rig.set_local(L)
            Wp = rig.W[rig.parent[hips]]
            d = np.linalg.inv(Wp[:3, :3]) @ V(0, 0, travel * t)
            L[hips][0] = L[hips][0] + d
        rig.set_local(L)
        drv = apply_body(rig, spec, t, body_report)
        ls, rs = rig.pos('LeftArm'), rig.pos('RightArm')
        RIGHT = rs - ls; RIGHT[1] = 0; RIGHT = unit(RIGHT)
        FWD = np.cross(UP, RIGHT)
        yaw0 = math.degrees(math.atan2(RIGHT[2], RIGHT[0]))
        # Lean (about the chest's right axis) then twist (about up): over the
        # three spine joints, the neck turning a little back so the head
        # keeps to the front.
        yaw_fix = math.radians(match_yaw(t))
        lean = math.radians(smooth_keys(spec.get('lean'), t, 0.0))
        twist = math.radians(smooth_keys(spec.get('twist'), t, 0.0))
        if drv: twist *= drv['spine']     # the hips carry the rest of the turn
        if lean:
            # `signed`: the sign is probed with a fixed turn. Without it it's probed with the keyed angle,
            # whose own sign cancels: -20 leans forward exactly as +20 does, and a twist of -30 turns the
            # trunk the same way as +30 (against the hips, which `body` turns the right way). The spells,
            # every sword and the staff are signed (29 Nov 2026); the other weapons aren't yet, so that
            # rebuilding one doesn't change it. Before signing one, check each turn against its blow
            # (a blade going left wants the twist falling): some were keyed backwards by eye.
            R = axis_angle(RIGHT, 0.3 if spec.get('signed') else lean)
            sgn = 1 if (R @ UP) @ FWD > 0 else -1
            for name, share in (('Spine', 0.4), ('Spine01', 0.35), ('Spine02', 0.25)):
                rig.turn(name, axis_angle(RIGHT, sgn * lean * share))
            if spec.get('lean_head'): rig.turn('neck', axis_angle(RIGHT, -sgn * lean * spec['lean_head']))   # the eyes kept up
        if twist:
            R = axis_angle(UP, 0.3 if spec.get('signed') else twist)
            sgn = 1 if (R @ RIGHT) @ FWD < 0 else -1    # + : right shoulder back
            for name, share in (('Spine', 0.3), ('Spine01', 0.35), ('Spine02', 0.35)):
                rig.turn(name, axis_angle(UP, sgn * twist * share))
            rig.turn('neck', axis_angle(UP, -sgn * twist * 0.55))
        ls, rs = rig.pos('LeftArm'), rig.pos('RightArm')
        RIGHT = rs - ls; RIGHT[1] = 0; RIGHT = unit(RIGHT)
        twist_eff = wrap(math.degrees(math.atan2(RIGHT[2], RIGHT[0])) - yaw0)
        # Keys face where the character faces (the point goes at the enemy,
        # whichever way a bladed stance turns the chest). They turn with the
        # keyed twist, and with `follow` of the source chest's own turn away
        # from its stance - less that turn at the start and end, so each move
        # begins and ends on its style's guard.
        turn = wrap(yaw0 - math.degrees(yaw_fix) - ref_yaw)
        yaw_key = math.radians(180.0 + spec.get('follow', 1.0) * turn + twist_eff)
        RIGHT = V(math.cos(yaw_key), 0.0, math.sin(yaw_key))
        FWD = np.cross(UP, RIGHT)
        mid = (ls + rs) / 2
        frame = np.stack([RIGHT, UP, FWD], 1)
        grip = mid + frame @ catmull(gk, t)
        blade = unit(frame @ unit(catmull(bk, t)))
        return L, mid, frame, grip, blade, RIGHT, FWD

    # Pass 1: grip and blade per frame; then the edge (the blade's roll).
    frames = []
    for t in times:
        L, mid, frame, grip, blade, RIGHT, FWD = pose_at(t, None)
        frames.append(dict(t=t, mid=mid, frame=frame, grip=grip, blade=blade, RIGHT=RIGHT, FWD=FWD,
                           sh={'Right': rig.pos('RightArm').copy(), 'Left': rig.pos('LeftArm').copy()}))
    tips = np.array([f['grip'] + f['blade'] * TIP_Y for f in frames])
    vel = np.gradient(tips, 1.0 / FPS, axis=0)
    def keyed_edge(i):
        f = frames[i]
        return f['frame'] @ unit(catmull(ek, f['t'])) if ek else f['frame'] @ V(0.0, -0.5, 1.0)
    E = choose_edges(rig, spec, frames, vel, keyed_edge, sock, sock_l, edge_mode)

    # Pass 2: solve the arms.
    out_L = []
    report = dict(miss=0.0, pulls=0, bend=0.0, bend_t=0.0, twist=0.0, twist_t=0.0, clear=9.0, clear_t=0.0, clear_part='')
    report['body'] = body_report
    feet = []
    elbows = {}
    for i, t in enumerate(times):
        L, mid, frame, grip, blade, RIGHT, FWD = pose_at(t, None)
        report.setdefault('frames', []).append((mid.copy(), frame.copy()))   # what the keys are laid out in
        G = weapon_frame(grip, blade, E[i])
        GLi = None
        if lkeys:
            lb = unit(frame @ unit(catmull(lbk, t)))
            GLi = weapon_frame(mid + frame @ catmull(lgk, t), lb, frame @ unit(catmull(lfk, t)))
        gap = smooth_keys(spec.get('gap'), t, GRIP_OFF)
        wr = smooth_keys(spec.get('wr'), t, 1.0)
        wl = smooth_keys(spec.get('wl'), t, 1.0)
        src_rot = {n: rig.L[rig.index[n]][1].copy() for n in ('RightArm', 'RightForeArm', 'RightHand', 'LeftArm', 'LeftForeArm', 'LeftHand')}
        # Pull in until both wrists are in reach (a key can ask too much of the arms).
        for _ in range(40):
            ok = True
            okr = okl = True
            for sd, down, sk, w in (('Right', 0.0, sock, wr), ('Left', gap, sock_l, wl)):
                if w < 0.5: continue
                if sd == 'Left' and GLi is not None:
                    Gh = GLi
                else:
                    Gh = G.copy(); Gh[:3, 3] = G[:3, 3] - G[:3, 1] * down
                wrist = (Gh @ np.linalg.inv(sk))[:3, 3]
                reach = np.linalg.norm(rig.pos(sd + 'ForeArm') - rig.pos(sd + 'Arm')) + np.linalg.norm(rig.pos(sd + 'Hand') - rig.pos(sd + 'ForeArm'))
                inside = np.linalg.norm(wrist - rig.pos(sd + 'Arm')) < reach * 0.97
                if sd == 'Left' and GLi is not None: okl = inside
                else: okr = okr and inside
            if okr and okl: break
            if not okr: G[:3, 3] = mid + (G[:3, 3] - mid) * 0.97
            if not okl: GLi[:3, 3] = mid + (GLi[:3, 3] - mid) * 0.97
            report['pulls'] += 1
        # Elbows: out and down; the left elbow tucks in when the hand is on the ricasso.
        if spec.get('hinge'):
            # The elbow where a relaxed arm's goes - back and out from the shoulder-wrist line - not wherever the
            # wrist bends least: that search put it in front of the arm in sw_walk/sw_run (+6..+16 cm forward,
            # the stock walk -1..-3, the run -9..-17), which reads as the elbow bent the wrong way (15 Dec).
            e1 = rig.arm('Right', G @ np.linalg.inv(sock), rig.pos('RightArm') + RIGHT * 0.30 - FWD * 0.70 - UP * 0.15)
        else:
            e1 = rig.arm('Right', G @ np.linalg.inv(sock), rig.pos('RightArm') + RIGHT * 0.35 - UP * 0.6 - FWD * 0.1, UP, elbows)
        # Signed clips' wrists have a limit: past it the weapon follows the hand, and the left hand the
        # weapon. (Not a draw or a sheathe: the weapon must meet its sheath.)
        limit = spec.get('signed') and not spec.get('edge_lock') and not spec.get('ahead')
        if limit and wr > 0.5:
            hand0 = rig.W[rig.index['RightHand']].copy()
            def eased(share):
                """The weapon with the wrist eased by `share`, and how far short of it the left hand falls
                (sliding it along a shaft if that helps), and where it slides to."""
                rig.set_world('RightHand', hand0)
                if not unbend(rig, 'Right', share): return None
                Wg = rig.W[rig.index['RightHand']] @ sock
                E2 = np.eye(4); E2[:3, :3] = Wg[:3, :3] / np.linalg.norm(Wg[:3, :3], axis=0); E2[:3, 3] = Wg[:3, 3]
                if GLi is not None or wl < 0.05: return E2, 0.0, gap
                arm = np.linalg.norm(rig.pos('LeftForeArm') - rig.pos('LeftArm')) + np.linalg.norm(rig.pos('LeftHand') - rig.pos('LeftForeArm'))
                best = None
                room = spec.get('slide', 0.0)
                for g2 in ([gap] if not room else [gap + d for d in np.linspace(-room, room, 25)]):
                    if g2 * gap <= 0 or abs(g2) < 0.14 and abs(gap) > 0.14: continue      # (never across the right hand)
                    Gh = E2.copy(); Gh[:3, 3] = E2[:3, 3] - E2[:3, 1] * g2
                    short = max(0.0, np.linalg.norm((Gh @ np.linalg.inv(sock_l))[:3, 3] - rig.pos('LeftArm')) - arm * 0.985)
                    cost = short + abs(g2 - gap) * 0.02
                    if best is None or cost < best[0]: best = (cost, short, g2)
                return E2, best[1], best[2]
            got = eased(1.0)
            if got is not None:
                if got[1] > 0.004:
                    lo, hi = 0.0, 1.0              # as far as the left hand can follow
                    for _ in range(7):
                        m = (lo + hi) / 2
                        if eased(m)[1] > 0.004: hi = m
                        else: lo = m
                    got = eased(lo)
                G, gap = got[0], got[2]
        if GLi is not None:
            GL = GLi
        else:
            GL = G.copy(); GL[:3, 3] = G[:3, 3] - G[:3, 1] * gap
        e2 = rig.arm('Left', GL @ np.linalg.inv(sock_l), rig.pos('LeftArm') - RIGHT * 0.35 - UP * 0.6 - FWD * 0.1, UP, elbows)
        if limit and wl > 0.5: unbend(rig, 'Left')
        for side, w_, e_ in (('R', wr, e1), ('L', wl, e2)):
            if w_ > 0.5 and e_ > report['miss']: report['miss'], report['miss_at'] = e_, '%s@%.2f' % (side, t)
        # Ease each arm back toward the source clip where its weight drops.
        for side, w in (('Right', wr), ('Left', wl)):
            if w >= 0.999: continue
            for n in ('Arm', 'ForeArm', 'Hand'):
                j = rig.index[side + n]
                rig.L[j][1] = nlerp(src_rot[side + n], rig.L[j][1], w)
            rig.solve()
        # Audit: wrist bend and the blade against the body.
        det = [round(t, 2)]
        for side, w in (('Right', wr), ('Left', wl)):
            if w < 0.5: det += [None, None]; continue
            sw, tw = rig.swing_twist(side)
            det += [round(sw), round(tw)]
            if sw > report['bend']: report['bend'], report['bend_t'] = sw, t
            if tw > report['twist']: report['twist'], report['twist_t'] = tw, t
        report.setdefault('detail', []).append(det)
        if wr > 0.5:
            Wg = rig.W[rig.index['RightHand']] @ sock
            c, part = clearance(rig, Wg)
            if c < report['clear']: report['clear'], report['clear_t'], report['clear_part'] = c, t, part
        out_L.append({j: [rig.L[j][0].copy(), rig.L[j][1].copy()] for j in rig.order})
        feet.append({s: rig.pos(s + 'Foot').copy() for s in ('Left', 'Right')})

    # Loops: blend the last stretch into the first frame.
    if spec.get('loop'):
        n = len(out_L)
        tail = max(2, int(0.25 * FPS))
        for i in range(n - tail, n):
            f = (i - (n - tail)) / (tail - 1)
            f = f * f * (3 - 2 * f)
            for j in out_L[i]:
                out_L[i][j][1] = nlerp(out_L[i][j][1], out_L[0][j][1], f)
                if j == hips and not spec.get('travel'):
                    out_L[i][j][0] = out_L[i][j][0] * (1 - f) + out_L[0][j][0] * f

    # Footsteps: a foot comes down (low, nearly still) after moving.
    events = list(spec.get('events', []))
    for s, ev in (('Left', 'footstep_l'), ('Right', 'footstep_r')):
        ys = np.array([f[s][1] for f in feet])
        floor = ys.min()
        moving = False
        last = -1.0
        for i in range(1, len(times)):
            d = np.linalg.norm(feet[i][s] - feet[i - 1][s]) * FPS
            down = ys[i] < floor + 0.035
            if d > 0.9 and not down: moving = True
            if moving and down and d < 0.35 and times[i] - last > 0.2:
                events.append((ev, round(float(times[i]), 3)))
                moving = False; last = times[i]
    events.sort(key=lambda e: e[1])
    return times, out_L, events, report, srcs


def clearance(rig, Wg):
    """Closest the blade (guard to tip) comes to the trunk, head and legs (m, minus the part's radius)."""
    y = Wg[:3, 1] / np.linalg.norm(Wg[:3, 1])
    o = Wg[:3, 3]
    pts = [o + y * (GUARD_Y + (TIP_Y - GUARD_Y) * s) for s in np.linspace(0, 1, 14)]   # (GUARD_Y/TIP_Y: the weapon's, set by its script)
    head = rig.pos('Head') + V(0, 0.09, 0)
    parts = [('trunk', rig.pos('Hips') + V(0, 0.05, 0), rig.pos('Spine02'), 0.14),
             ('head', head, head, 0.11),
             ('left leg', rig.pos('LeftUpLeg'), rig.pos('LeftLeg'), 0.08), ('left shin', rig.pos('LeftLeg'), rig.pos('LeftFoot'), 0.06),
             ('right leg', rig.pos('RightUpLeg'), rig.pos('RightLeg'), 0.08), ('right shin', rig.pos('RightLeg'), rig.pos('RightFoot'), 0.06)]
    best, which = 9.0, ''
    for name, a, b, r in parts:
        ab = b - a
        for p in pts:
            u = np.clip(((p - a) @ ab) / max(ab @ ab, 1e-9), 0, 1)
            d = np.linalg.norm(p - (a + ab * u)) - r
            if d < best: best, which = d, name
    return best, which


def write(g, rig, spec, times, out_L, events, srcs):
    J = g.json
    samplers, chans = [], []
    tin = g.append([float(t) for t in times], 5126, 'SCALAR')
    J['accessors'][tin]['min'] = [0.0]
    J['accessors'][tin]['max'] = [float(times[-1])]
    def channel(node, p, rows):
        kind = 'VEC4' if p == 'rotation' else 'VEC3'
        acc = g.append([tuple(float(x) for x in r) for r in rows], 5126, kind)
        samplers.append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
        chans.append({'sampler': len(samplers) - 1, 'target': {'node': node, 'path': p}})
    hips = rig.index['Hips']
    solved = {rig.index[n] for n in ('RightArm', 'RightForeArm', 'RightHand', 'LeftArm', 'LeftForeArm', 'LeftHand',
                                     'Spine', 'Spine01', 'Spine02', 'neck')}
    if spec.get('body') is not None:
        solved |= {rig.index[n] for n in ('Hips', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'RightUpLeg', 'RightLeg', 'RightFoot')}
    for j in rig.joints:
        if j not in srcs and j not in solved: continue
        rows = []
        prev = None
        for fr in out_L:
            q = fr[j][1].copy()
            if prev is not None and q @ prev < 0: q = -q
            rows.append(q); prev = q
        channel(j, 'rotation', rows)
        if j == hips:
            channel(j, 'translation', [fr[j][0] for fr in out_L])
    extras = {'events': [{'name': n, 't': round(float(t), 3)} for n, t in events]}
    if spec.get('guard'): extras['guard'] = spec['guard']
    if spec.get('loop'): extras['loop'] = True
    # Built on clips whose feet are planted (feet_flat.py): so are this one's.
    if all(rig.anims[s[0]].get('extras', {}).get('feet') for s in spec['src']): extras['feet'] = 1
    J['animations'].append({'name': spec['name'], 'samplers': samplers, 'channels': chans, 'extras': extras})


def draw(sheet, path):
    from PIL import Image, ImageDraw
    N, H = 12, 170
    im = Image.new('RGB', (N * H, H * 2 * len(sheet) + 4), (24, 26, 32))
    d = ImageDraw.Draw(im)
    bones = [('Hips', 'Spine02'), ('Spine02', 'Head'), ('LeftArm', 'RightArm'), ('LeftArm', 'LeftForeArm'), ('LeftForeArm', 'LeftHand'),
             ('RightArm', 'RightForeArm'), ('RightForeArm', 'RightHand'),
             ('Hips', 'LeftUpLeg'), ('Hips', 'RightUpLeg'), ('LeftUpLeg', 'LeftLeg'), ('LeftLeg', 'LeftFoot'), ('RightUpLeg', 'RightLeg'), ('RightLeg', 'RightFoot')]
    for r, (name, frames, events) in enumerate(sheet):
        hit = [(a, b) for (n1, a), (n2, b) in zip([e for e in events if e[0] == 'hit_open'], [e for e in events if e[0] == 'hit_close'])]
        for view in range(2):
            for kk in range(N):
                f = frames[int(kk * (len(frames) - 1) / (N - 1))]
                ox, oy = kk * H + H / 2, (r * 2 + view) * H + H - 10
                c = frames[0]['Hips']
                def to(p):
                    x = (p[0] - c[0]) if view == 0 else (p[2] - c[2])
                    return (ox + x * 55, oy - p[1] * 55)
                live = any(a <= f['t'] <= b for a, b in hit)
                d.line([(ox - H / 2 + 4, oy), (ox + H / 2 - 4, oy)], fill=(50, 54, 62))
                for a, b in bones:
                    d.line([to(f[a]), to(f[b])], fill=(200, 205, 215), width=2)
                d.ellipse([to(f['Head'])[0] - 6, to(f['Head'])[1] - 6, to(f['Head'])[0] + 6, to(f['Head'])[1] + 6], outline=(200, 205, 215))
                d.line([to(f['guard']), to(f['tip'])], fill=(255, 90, 80) if live else (255, 225, 120), width=3)
                d.line([to(f['pommel']), to(f['guard'])], fill=(150, 110, 70), width=3)
                d.text((ox - H / 2 + 4, oy - H + 14), '%.2f' % f['t'], fill=(140, 140, 150))
        d.text((4, r * 2 * H + 2), name + '  (front, side)', fill=(255, 255, 255))
    im.save(path, quality=88)


def sword_sockets(path):
    """The greatsword's sockets (sword space: grip origin, blade +Y, metres)."""
    json.dump({'grip_main': [0, 0, 0], 'grip_off': [0, -GRIP_OFF, 0], 'grip_ricasso': [0, -RICASSO, 0],
               'guard': [0, GUARD_Y, 0], 'tip': [0, TIP_Y, 0]}, open(path, 'w'), indent=1)


def compact(g):
    """Drops buffer data nothing refers to any more (the clips a rerun
    replaced), so rerunning on the shipped file doesn't grow it."""
    J = g.json
    used_acc = set()
    for m in J.get('meshes', []):
        for pr in m['primitives']:
            used_acc |= set(pr['attributes'].values())
            if 'indices' in pr: used_acc.add(pr['indices'])
            for t in pr.get('targets', []): used_acc |= set(t.values())
    for sk in J.get('skins', []):
        if 'inverseBindMatrices' in sk: used_acc.add(sk['inverseBindMatrices'])
    for an in J.get('animations', []):
        for sm in an['samplers']: used_acc |= {sm['input'], sm['output']}
    used_bv = {J['accessors'][a]['bufferView'] for a in used_acc if 'bufferView' in J['accessors'][a]}
    used_bv |= {im['bufferView'] for im in J.get('images', []) if 'bufferView' in im}
    bv_map, new_bvs, new_bin = {}, [], bytearray()
    for i, bv in enumerate(J['bufferViews']):
        if i not in used_bv: continue
        while len(new_bin) % 4: new_bin += b'\0'
        o, l = bv.get('byteOffset', 0), bv['byteLength']
        nb = dict(bv); nb['byteOffset'] = len(new_bin)
        new_bin += g.bin[o:o + l]
        bv_map[i] = len(new_bvs); new_bvs.append(nb)
    acc_map, new_accs = {}, []
    for i, a in enumerate(J['accessors']):
        if i not in used_acc: continue
        na = dict(a)
        if 'bufferView' in na: na['bufferView'] = bv_map[na['bufferView']]
        acc_map[i] = len(new_accs); new_accs.append(na)
    for m in J.get('meshes', []):
        for pr in m['primitives']:
            pr['attributes'] = {k: acc_map[v] for k, v in pr['attributes'].items()}
            if 'indices' in pr: pr['indices'] = acc_map[pr['indices']]
            pr['targets'] = [{k: acc_map[v] for k, v in t.items()} for t in pr.get('targets', [])] or pr.pop('targets', None) or []
            if not pr['targets']: pr.pop('targets')
    for sk in J.get('skins', []):
        if 'inverseBindMatrices' in sk: sk['inverseBindMatrices'] = acc_map[sk['inverseBindMatrices']]
    for an in J.get('animations', []):
        for sm in an['samplers']: sm['input'], sm['output'] = acc_map[sm['input']], acc_map[sm['output']]
    for im in J.get('images', []):
        if 'bufferView' in im: im['bufferView'] = bv_map[im['bufferView']]
    J['bufferViews'], J['accessors'] = new_bvs, new_accs
    g.bin = new_bin


# The whole body in every cut (GAMEPLAY_UPGRADE_1 step 2): an attack clip that
# stands on a still source (an idle, a held stance frame) and keys no body of
# its own gets a default drive scaled to the weapon's weight - daggers and fists
# a short quick step, one-handers a lunge, the heavy weapons a deep sink with the
# hips carrying the swing. body=False opts a clip out.
STILL_SOURCES = ('Idle_02', 'Idle_Life', 'Idle')
WEIGHT_OF = [   # clip-name prefix -> weight class (the longest prefix wins)
    ('tb_dg_', 'light'), ('dg_', 'light'), ('fst_', 'light'), ('chk_', 'light'),
    ('ss_', 'one'), ('tb_', 'one'), ('kat_', 'one'), ('ls_', 'one'), ('bow_', 'one'),
    ('spr_', 'heavy'), ('stf_', 'heavy'), ('ax_', 'heavy'), ('mh_', 'heavy'), ('gs_', 'heavy'),
]
AUTO_BODY = {
    'light': dict(step='Left', stride=0.20, drop=0.05, shift=0.09, lean=6.0, hips=0.35),
    'one': dict(step='Left', stride=0.28, drop=0.08, shift=0.13, lean=8.0, hips=0.45),
    'heavy': dict(step='Left', stride=0.34, drop=0.12, shift=0.17, lean=10.0, hips=0.55),
}


def auto_body(spec):
    """The default drive for a still-standing attack clip, or None (see AUTO_BODY)."""
    if os.environ.get('NO_AUTO_BODY') or 'body' in spec or spec.get('loop'): return None
    if not any(n == 'hit_open' for n, _ in spec.get('events', [])): return None
    if not all(s[3] == 0 or s[0] in STILL_SOURCES for s in spec['src']): return None
    w = next((c for p, c in sorted(WEIGHT_OF, key=lambda x: -len(x[0])) if spec['name'].startswith(p)), 'one')
    return dict(AUTO_BODY[w])


def main(clips=None, prefix=None, sheath=None):
    """clips/prefix: a weapon's clip list and the prefixes its clips own (a
    rerun replaces those); sheath: (socket name, joint, the draw clip whose
    first key's right-hand pose is the weapon at rest there, (grip, dir, edge))."""
    global CLIPS, PREFIX
    if clips is not None: CLIPS = clips
    else:
        for c in CLIPS: c['signed'] = True      # the greatsword's own (29 Nov 2026)
    if prefix is not None: PREFIX = prefix
    if sheath is None: sheath = ('BackSheath', 'Spine02', 'gs_draw', BACK)
    ap = argparse.ArgumentParser()
    ap.add_argument('body'); ap.add_argument('sockets'); ap.add_argument('out')
    ap.add_argument('--preview'); ap.add_argument('--only')
    ap.add_argument('--sockets-out'); ap.add_argument('--sword-sockets'); ap.add_argument('--detail', action='store_true')
    a = ap.parse_args()
    g = Glb(a.body)
    rig = Rig(g)
    sj = json.load(open(a.sockets))
    sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T
    F = np.diag([-1.0, 1, 1, 1])
    sock_l = F @ sock @ F
    only = set(a.only.split(',')) if a.only else None
    J = g.json
    J['animations'] = [an for an in J['animations'] if not (an['name'].startswith(PREFIX) and (only is None or an['name'] in only))]
    rig.anims = {an['name']: an for an in J['animations']}
    sheets = {}
    bad = 0
    print('%-22s %5s %7s %5s %10s %10s %16s  events' % ('clip', 'len', 'miss mm', 'pulls', 'swing', 'twist', 'blade clear m'))
    for spec in CLIPS:
        if only and spec['name'] not in only: continue
        ab = auto_body(spec)
        if ab is not None: spec['body'] = ab; spec['_auto'] = True
        if spec.get('body') is False: spec.pop('body')
        times, out_L, events, rep, srcs = build(rig, spec, sock, sock_l)
        write(g, rig, spec, times, out_L, events, srcs)
        flag = ''
        if rep['bend'] > 80: flag += ' BENT'
        if rep['twist'] > 100: flag += ' WRUNG'
        if rep['miss'] > 0.02: flag += ' REACH(%s)' % rep.get('miss_at', '')
        if rep['clear'] < -0.02: flag += ' THROUGH(%s)' % rep['clear_part']
        if rep['body'].get('leg_miss', 0.0) > 0.015: flag += ' LEG(%.0fmm@%.2f)' % (rep['body']['leg_miss'] * 1000, rep['body']['leg_miss_t'])
        if spec.get('_auto'): flag += ' (auto body)'
        bad += bool(flag.replace(' (auto body)', ''))
        print('%-22s %5.2f %7.1f %5d %4.0f @%.2f %4.0f @%.2f %6.2f @%.2f %-6s %s%s' % (
            spec['name'], spec['length'], rep['miss'] * 1000, rep['pulls'], rep['bend'], rep['bend_t'], rep['twist'], rep['twist_t'], rep['clear'], rep['clear_t'],
            rep['clear_part'][:6] + ' yaw%s' % (spec['_match'],), ' '.join('%s@%.2f' % e for e in events if not e[0].startswith('foot')), flag))
        if a.detail:
            for row in rep['detail'][::3]: print('    t %.2f  R swing %s twist %s   L swing %s twist %s' % tuple(row))
        if a.preview:
            frames = []
            for i, t in enumerate(times):
                rig.L = {j: [out_L[i][j][0], out_L[i][j][1], rig.base[j][2]] for j in out_L[i]}
                rig.solve()
                Wg = rig.W[rig.index['RightHand']] @ sock
                y = Wg[:3, 1] / np.linalg.norm(Wg[:3, 1]); o = Wg[:3, 3]
                fr = {n: rig.pos(n).copy() for n in ('Hips', 'Spine02', 'Head', 'LeftArm', 'RightArm', 'LeftForeArm', 'RightForeArm', 'LeftHand', 'RightHand',
                                                    'LeftUpLeg', 'RightUpLeg', 'LeftLeg', 'RightLeg', 'LeftFoot', 'RightFoot')}
                fr.update(t=t, guard=o + y * GUARD_Y, tip=o + y * TIP_Y, pommel=o - y * 0.27)
                frames.append(fr)
            style = style_of(spec['name']).rstrip('_')
            sheets.setdefault(style, []).append((spec['name'], frames, events))
    compact(g)
    g.save(a.out)
    print('%d clips written, %d flagged' % (sum(1 for s in CLIPS if not only or s['name'] in only), bad))
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for style, sheet in sheets.items():
            draw(sheet, os.path.join(a.preview, 'gs_%s.jpg' % style))
    if a.sockets_out:
        # The weapon's place at rest (its draw clip's first key), on its joint.
        for sock_name, sock_joint, draw_clip, rest in (sheath if isinstance(sheath, list) else [sheath]):
            spec = next(s for s in CLIPS if s['name'] == draw_clip)
            L = source_pose(rig, spec['src'], 0.0)
            rig.set_local(L)
            ls, rs = rig.pos('LeftArm'), rig.pos('RightArm')
            RIGHT = rs - ls; RIGHT[1] = 0; RIGHT = unit(RIGHT)
            FWD = np.cross(UP, RIGHT)
            frame = np.stack([RIGHT, UP, FWD], 1)
            mid = (ls + rs) / 2
            G = weapon_frame(mid + frame @ V(*rest[0]), frame @ unit(V(*rest[1])), frame @ V(*rest[2]))
            Wsp = rig.W[rig.index[sock_joint]]
            # The socket keeps the hand socket's scale (the joints' space is the armature's units).
            scale = np.linalg.norm(sock[:3, 0])
            Gs = G.copy(); Gs[:3, :3] *= 1.0
            M = np.linalg.inv(Wsp) @ Gs
            M[:3, :3] = M[:3, :3] / np.linalg.norm(M[:3, :3], axis=0) * scale
            sj[sock_name] = {'joint': sock_joint, 'matrix': [float(x) for x in M.T.reshape(-1)]}
            print(sock_name, 'socket written to', a.sockets_out)
        json.dump(sj, open(a.sockets_out, 'w'), indent=1)
    if a.sword_sockets:
        sword_sockets(a.sword_sockets)


if __name__ == '__main__':
    main()
