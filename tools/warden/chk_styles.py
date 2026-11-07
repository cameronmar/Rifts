"""The chakram (docs/weapon_styles/08_CHAKRAM.md): Nihang throws and the
hand-held ring, plus the shared clips. chakram.glb (simple_props.py): a flat
steel ring 30 cm across, held at its rim (the grip at the origin), its centre
up +Y, the ring's face along +Z - so a key's "blade" points from the hand
through the ring and its "edge" is the ring's face (up, for a flat throw).
The second ring of the double throw leaves the left hand, keyed on its own.

Usage: python chk_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets ChkBelt: a ring at rest on the right hip.)
"""
import numpy as np
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.0, 0.29

V = lambda *a: np.array(a, float)
def unit(v): return v / np.linalg.norm(v)
def L(t, pos, blade, edge=(0.0, 1.0, 0.0)):
    b = unit(V(*blade)); e = V(*edge)
    if abs(e @ b) > 0.95: e = V(1.0, 0.0, 0.0)
    e = unit(e - (e @ b) * b)
    return (t, tuple(pos), tuple(b), tuple(e))

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')
FLAT = (0.0, 1.0, 0.0)            # the ring's face up: it flies flat

SIDE = ((0.26, -0.40, 0.08), (0.10, -0.30, 0.95), (1.0, 0.0, 0.0))        # held at the side, upright
BELT = ((0.24, -0.52, -0.02), (0.0, -0.95, 0.30), (1.0, 0.0, 0.0))
HELD = ((0.16, -0.22, 0.36), (0.30, 0.25, 0.92), (0.0, 1.0, 0.0))         # in the hand, edge outward
CATCH = ((0.14, 0.12, 0.46), (0.0, 0.40, 0.92), FLAT)

# --- Shared ---
one = dict(wl=[(0, 0.0)])
clip('chk_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, SIDE), k(9.17, SIDE)], loop=True, **one)
clip('chk_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SIDE), k(4.12, SIDE)], loop=True, **one)
clip('chk_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SIDE), k(0.79, SIDE)], lean=[(0, 4)], loop=True, **one)
clip('chk_draw', IDLE, 0.80, [k(0, BELT), k(0.25, BELT), k(0.55, SIDE), k(0.8, SIDE)], wr=[(0, 0.0), (0.05, 0.0), (0.25, 1.0)],
     events=[('grab', 0.28)], edge='keyed0', edge_lock=[(0, 0.3)], **one)
clip('chk_sheathe', IDLE, 0.80, [k(0, SIDE), k(0.30, SIDE), k(0.55, BELT), k(0.8, BELT)], wr=[(0, 1.0), (0.58, 1.0), (0.78, 0.0)],
     events=[('release', 0.56)], edge='keyed0', edge_lock=[(0.5, 0.8)], **one)
clip('chk_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, SIDE), k(1.38, SIDE)], **one)
clip('chk_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, SIDE), k(1.17, SIDE)], **one)
clip('chk_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, SIDE), k(1.67, SIDE)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)], **one)
clip('chk_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, SIDE), k(1.92, SIDE)], lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], **one)
clip('chk_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, SIDE), k(2.17, SIDE)],
     wr=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], events=[('sword_drop', 0.55)], **one)

# --- Nihang throws ---
clip('chk_nih_idle', IDLE, 1.83, [k(0, SIDE), k(1.83, SIDE)], left=[L(0, (-0.22, -0.30, 0.20), (0.0, 1.0, 0.3), (0.0, 0.0, 1.0)),
                                                              L(1.83, (-0.22, -0.30, 0.20), (0.0, 1.0, 0.3), (0.0, 0.0, 1.0))], loop=True)
# The finger spin: the ring turned on the raised finger overhead, held to charge, snapped out.
SPIN_UP = ((0.16, 0.42, 0.06), (0.0, 0.15, 0.99), FLAT)
clip('chk_nih_finger_spin', IDLE, 1.40,
     [k(0, SIDE), k(0.35, SPIN_UP), k(0.50, ((0.17, 0.43, 0.04), (0.6, 0.10, 0.79), FLAT)), k(0.65, ((0.15, 0.42, 0.07), (-0.6, 0.10, 0.79), FLAT)),
      k(0.85, SPIN_UP), k(1.00, ((0.10, 0.22, 0.46), (0.0, 0.05, 1.0), FLAT)), k(1.4, SIDE)],
     twist=[(0, 0), (0.85, 18), (1.02, -10), (1.3, 0)], edge='keyed', **one,
     events=[('draw_full', 0.66), ('release', 0.98), ('cancel_open', 1.10)])
FLAT_BACK = ((0.42, -0.12, -0.14), (-0.20, 0.0, 0.98), FLAT)
FLAT_OUT = ((0.02, -0.06, 0.48), (-0.40, 0.0, 0.92), FLAT)
clip('chk_nih_flat_throw', IDLE, 0.90, [k(0, SIDE), k(0.22, FLAT_BACK), k(0.38, FLAT_OUT), k(0.9, SIDE)], edge='keyed',
     twist=[(0, 0), (0.22, 30), (0.40, -16), (0.8, 0)], events=[('release', 0.36), ('cancel_open', 0.55)], **one)
clip('chk_nih_double', IDLE, 1.20, [k(0, SIDE), k(0.22, FLAT_BACK), k(0.38, FLAT_OUT), k(1.2, SIDE)],
     left=[L(0, (-0.22, -0.30, 0.20), (0.0, 1.0, 0.3), (0.0, 0.0, 1.0)), L(0.40, (-0.40, -0.12, -0.12), (0.2, 0.0, 0.98)),
           L(0.66, (-0.02, -0.06, 0.48), (0.4, 0.0, 0.92)), L(1.2, (-0.22, -0.30, 0.20), (0.0, 1.0, 0.3), (0.0, 0.0, 1.0))],
     edge='keyed', twist=[(0, 0), (0.22, 30), (0.40, -16), (0.50, -28), (0.68, 16), (1.1, 0)],
     events=[('release', 0.36), ('release', 0.64), ('cancel_open', 0.85)])
clip('chk_nih_catch', IDLE, 0.90, [k(0, CATCH), k(0.12, CATCH), k(0.35, ((0.16, 0.20, 0.30), (0.6, 0.2, 0.77), FLAT)), k(0.9, SIDE)],
     edge='keyed', events=[('catch', 0.10), ('cancel_open', 0.50)], **one)

# --- The hand-held ring: tight spinning slashes ---
clip('chk_held_idle', STANCE, 3.0, [k(0, HELD), k(1.5, ((0.16, -0.23, 0.37), (0.32, 0.24, 0.92), (0.0, 1.0, 0.0))), k(3.0, HELD)],
     lean=[(0, 8)], loop=True, **one, **LONG)
SL = [((0.30, -0.10, 0.20), (0.80, 0.10, 0.59), FLAT), ((-0.10, -0.20, 0.40), (-0.70, 0.0, 0.71), FLAT),
      ((0.28, -0.30, 0.30), (0.75, -0.20, 0.63), FLAT)]
clip('chk_held_slash_combo', STANCE, 1.60, [k(0, HELD), k(0.25, SL[0]), k(0.55, SL[1]), k(0.95, SL[2]), k(1.6, HELD)],
     twist=[(0, 0), (0.25, 30), (0.55, -34), (0.95, 30), (1.5, 0)], lean=[(0, 8)], edge='keyed', **one,
     events=hits((0.18, 0.32), (0.45, 0.60), (0.85, 1.00)) + trail(0.15, 1.02) + [('cancel_open', 1.20)], **LONG)
clip('chk_held_parry', STANCE, 0.90, [k(0, HELD), k(0.15, ((0.08, 0.06, 0.46), (0.0, 1.0, 0.15), (0.0, 0.0, 1.0))),
                                      k(0.40, ((0.20, 0.0, 0.40), (0.6, 0.8, 0.0), (0.0, 0.0, 1.0))), k(0.9, HELD)],
     lean=[(0, 8)], edge='keyed', **one, events=[('parry_open', 0.08), ('parry_close', 0.45), ('cancel_open', 0.55)], **LONG)
clip('chk_held_throw_close', STANCE, 1.00, [k(0, HELD), k(0.20, SL[0]), k(0.40, FLAT_OUT), k(1.0, HELD)], edge='keyed',
     twist=[(0, 0), (0.2, 26), (0.42, -18), (0.9, 0)], lean=[(0, 8)], **one, events=[('release', 0.40), ('cancel_open', 0.60)], **LONG)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('chk_',), sheath=('ChkBelt', 'Hips', 'chk_draw', BELT))
