"""Axes (docs/weapon_styles/09_AXES.md): the Dane axe (two-handed,
dane_axe.glb: the grip 35 cm up from the butt, the left hand riding the haft
at `gap`), the bearded axe and shield (bearded_axe.glb in the right hand, the
round shield keyed for the left) and the thrown axe, plus the shared clips.
The shared clips carry the axe in the right hand alone (on the shoulder when
walking), so they serve the two-handed and the one-handed axe alike.

Usage: python ax_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets AxBack).
"""
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.40, 1.10

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))
def s(t, pos, bar=(0.0, 1.0, 0.1), face=(0.1, 0.0, 1.0)):
    return (t, pos, bar, face)

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')
GAP = -0.50                      # the hands spread on the Dane axe's haft
CLOSE = -0.12                    # slid down to the end for reach and power

# --- Poses (right, up, forward from between the shoulders, metres) ---
DANE = ((0.18, -0.36, 0.06), (-0.55, 0.65, 0.52))                 # across the body
DANE_HIGH = ((0.22, 0.32, -0.10), (0.15, 0.60, -0.78))
DANE_LOW = ((0.04, -0.34, 0.46), (0.0, -0.55, 0.84))
SHOULDER = ((0.15, -0.22, 0.25), (0.16, 0.55, -0.82))
UPRIGHT = ((0.24, -0.50, 0.12), (0.05, 1.0, 0.10))
BACK = ((0.18, 0.20, -0.14), (-0.30, -0.90, -0.30), (0.0, 0.3, -1.0))
BEARD = ((0.22, 0.08, 0.06), (0.20, 0.72, -0.62))                 # cocked high behind the shield
RS_GUARD = ((-0.16, -0.18, 0.42), (0.0, 1.0, 0.15), (0.15, 0.0, 1.0))
RS_SIDE = ((-0.30, -0.45, 0.10), (0.0, 1.0, 0.25), (-0.65, 0.0, 0.75))
right_only = dict(wl=[(0, 0.0)])

# --- Shared (the right hand alone) ---
clip('ax_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, UPRIGHT), k(9.17, UPRIGHT)], loop=True, **right_only)
clip('ax_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SHOULDER), k(4.12, SHOULDER)], loop=True, **right_only)
clip('ax_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SHOULDER), k(0.79, SHOULDER)], lean=[(0, 4)], loop=True, **right_only)
clip('ax_draw', IDLE, 1.10, [k(0, BACK), k(0.32, BACK), k(0.38, BACK), k(0.70, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                             k(1.10, SHOULDER)],
     wr=[(0, 0.0), (0.06, 0.0), (0.32, 1.0)], events=[('grab', 0.36)], edge='keyed0', edge_lock=[(0.0, 0.42)], **right_only)
clip('ax_sheathe', IDLE, 1.10, [k(0, SHOULDER), k(0.40, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))), k(0.75, BACK), k(1.10, BACK)],
     wr=[(0, 1.0), (0.78, 1.0), (1.05, 0.0)], events=[('release', 0.76)], edge='keyed0', edge_lock=[(0.72, 1.10)], **right_only)
clip('ax_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, SHOULDER), k(1.38, SHOULDER)], **right_only)
clip('ax_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, SHOULDER), k(1.17, SHOULDER)], **right_only)
clip('ax_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, SHOULDER), k(1.67, SHOULDER)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)], **right_only)
clip('ax_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, SHOULDER), k(0.4, UPRIGHT), k(1.92, SHOULDER)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], **right_only)
clip('ax_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, SHOULDER), k(2.17, SHOULDER)],
     wr=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], events=[('sword_drop', 0.55)], **right_only)

# --- Dane axe: huge arcs, the hands sliding on the haft; the beard hooks ---
clip('ax_dane_idle', STANCE, 3.0, [k(0, DANE), k(1.5, ((0.18, -0.37, 0.07), (-0.53, 0.66, 0.53))), k(3.0, DANE)],
     gap=[(0, GAP)], lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True, **LONG)
clip('ax_dane_overhead', STANCE, 1.80,
     [k(0, DANE), k(0.55, DANE_HIGH), k(0.85, ((0.10, 0.10, 0.40), (0.0, 0.40, 0.92))), k(1.00, DANE_LOW), k(1.20, DANE_LOW), k(1.8, DANE)],
     gap=[(0, GAP), (0.55, -0.32), (0.95, CLOSE), (1.35, CLOSE), (1.8, GAP)], lean=[(0, 6), (0.55, -6), (1.0, 22), (1.4, 6)],
     events=[('armor_open', 0.40)] + hits((0.82, 1.02)) + [('knockback', 0.90), ('armor_close', 1.10)] + trail(0.75, 1.05) + [('cancel_open', 1.40)], **LONG)
DIAG_A0 = ((0.24, 0.20, 0.00), (0.50, 0.60, -0.62))
DIAG_A1 = ((-0.04, -0.34, 0.40), (-0.60, -0.45, 0.66))
DIAG_B0 = ((-0.02, 0.18, 0.02), (-0.50, 0.60, -0.62))
DIAG_B1 = ((0.20, -0.34, 0.40), (0.60, -0.45, 0.66))
clip('ax_dane_diagonal', STANCE, 1.90,
     [k(0, DANE), k(0.40, DIAG_A0), k(0.70, DIAG_A1), k(0.95, DIAG_B0), k(1.25, DIAG_B1), k(1.9, DANE)],
     gap=[(0, GAP), (0.4, CLOSE), (1.45, CLOSE), (1.9, GAP)], twist=[(0, 0), (0.4, -24), (0.72, 26), (0.95, 22), (1.27, -24), (1.8, 0)],
     events=hits((0.55, 0.72), (1.10, 1.27)) + trail(0.5, 1.3) + [('cancel_open', 1.50)], **LONG)
clip('ax_dane_hook_pull', STANCE, 1.60,
     [k(0, DANE), k(0.40, ((0.06, -0.30, 0.56), (0.0, 0.05, 1.0), (0.0, -1.0, 0.0))), k(0.55, ((0.06, -0.32, 0.58), (0.0, 0.0, 1.0), (0.0, -1.0, 0.0))),
      k(0.95, ((0.18, -0.30, 0.10), (0.0, 0.20, 0.98), (0.0, -1.0, 0.0))), k(1.6, DANE)],
     gap=[(0, GAP), (0.4, -0.20), (1.0, -0.20), (1.4, GAP)], lean=[(0, 6), (0.5, 16), (0.95, -6), (1.4, 6)], edge='keyed',
     events=[('grab', 0.55)] + hits((0.80, 0.98)) + [('cancel_open', 1.25)], **LONG)
clip('ax_dane_spin', [('Axe_Spin_Attack', 0.0, 2.5, 1.0)], 2.40,
     [k(0, DANE), k(0.40, ((0.20, -0.30, 0.05), (0.85, 0.05, 0.50))), k(0.80, ((0.05, -0.30, 0.20), (0.0, 0.05, 1.0))),
      k(1.20, ((-0.05, -0.30, 0.10), (-0.85, 0.05, 0.50))), k(1.90, DANE), k(2.40, DANE)],
     gap=[(0, -0.30)], events=[('armor_open', 0.30)] + hits((0.45, 1.30)) + trail(0.40, 1.35) + [('armor_close', 1.35), ('cancel_open', 1.70)], root=True)
clip('ax_dane_haft_jab', IDLE, 1.00,
     [k(0, DANE), k(0.22, ((0.18, -0.10, 0.05), (0.45, 0.30, -0.84))), k(0.40, ((0.10, -0.15, 0.32), (0.45, 0.30, -0.84))), k(1.0, DANE)],
     gap=[(0, GAP), (0.2, -0.30), (0.6, -0.30), (0.9, GAP)], twist=[(0, 0), (0.22, 14), (0.42, -16), (0.9, 0)],
     events=hits((0.32, 0.46)) + [('knockback', 0.38), ('cancel_open', 0.62)])

# --- Bearded axe and shield: hook the shield away, then strike ---
clip('ax_beard_idle', IDLE, 1.83, [k(0, BEARD), k(1.83, BEARD)], left=[s(0, *RS_GUARD), s(1.83, *RS_GUARD)], loop=True)
clip('ax_beard_chop', IDLE, 1.10, [k(0, BEARD), k(0.26, ((0.22, 0.24, -0.04), (0.10, 0.85, -0.52))), k(0.48, ((0.06, -0.06, 0.56), (0.0, -0.35, 0.94))),
                                   k(0.90, BEARD), k(1.1, BEARD)],
     left=[s(0, *RS_GUARD), s(1.1, *RS_GUARD)], lean=[(0, 0), (0.48, 10), (0.9, 0)],
     events=hits((0.38, 0.52)) + trail(0.32, 0.54) + [('cancel_open', 0.70)])
HOOK_OUT = ((0.02, -0.10, 0.60), (0.0, 0.90, 0.40), (0.0, -0.3, -1.0))
HOOK_IN = ((0.22, -0.20, 0.18), (0.0, 0.85, 0.50), (0.0, -0.3, -1.0))
clip('ax_beard_shield_hook', IDLE, 1.10, [k(0, BEARD), k(0.30, HOOK_OUT), k(0.42, HOOK_OUT), k(0.75, HOOK_IN), k(1.1, BEARD)],
     left=[s(0, *RS_GUARD), s(1.1, *RS_GUARD)], lean=[(0, 0), (0.35, 12), (0.75, -4), (1.0, 0)], twist=[(0, 0), (0.75, 20), (1.0, 0)],
     events=[('grab', 0.42), ('cancel_open', 0.80)], edge='keyed')
clip('ax_beard_hook_chop', IDLE, 1.60, [k(0, BEARD), k(0.30, HOOK_OUT), k(0.42, HOOK_OUT), k(0.70, HOOK_IN), k(0.88, ((0.22, 0.24, -0.04), (0.10, 0.85, -0.52))),
                                        k(1.08, ((0.06, -0.06, 0.56), (0.0, -0.35, 0.94))), k(1.6, BEARD)],
     left=[s(0, *RS_GUARD), s(1.6, *RS_GUARD)], lean=[(0, 0), (0.35, 12), (0.7, -4), (1.08, 10), (1.5, 0)],
     events=[('grab', 0.42)] + hits((0.98, 1.12)) + trail(0.92, 1.14) + [('cancel_open', 1.30)])
clip('ax_beard_combo', IDLE, 2.00,
     [k(0, BEARD), k(0.22, ((0.22, 0.24, -0.04), (0.10, 0.85, -0.52))), k(0.42, ((0.06, -0.06, 0.56), (0.0, -0.35, 0.94))), k(0.70, BEARD),
      k(1.20, BEARD), k(1.45, ((0.24, 0.20, -0.02), (0.30, 0.80, -0.52))), k(1.65, ((0.0, -0.10, 0.55), (-0.30, -0.35, 0.89))), k(2.0, BEARD)],
     left=[s(0, *RS_GUARD), s(0.70, *RS_GUARD), s(0.90, (-0.08, -0.12, 0.66)), s(1.15, *RS_GUARD), s(2.0, *RS_GUARD)],
     lean=[(0, 0), (0.42, 10), (0.9, 12), (1.65, 10), (2.0, 0)],
     events=hits((0.34, 0.46), (0.84, 0.96), (1.56, 1.70)) + [('knockback', 0.88), ('cancel_open', 1.80)])

# --- The thrown axe ---
clip('ax_throw', IDLE, 1.10, [k(0, SHOULDER), k(0.40, ((0.26, 0.24, -0.20), (0.0, 0.60, -0.80))), k(0.58, ((0.16, 0.14, 0.42), (0.0, 0.10, 0.99))),
                              k(1.1, SHOULDER)],
     twist=[(0, 0), (0.4, 26), (0.6, -10), (1.0, 0)], events=[('release', 0.56), ('cancel_open', 0.80)], **right_only)
clip('ax_throw_charge', [('Casual_Walk', 0.0, 1.40, 1.0)], 1.40,
     [k(0, SHOULDER), k(0.40, ((0.26, 0.24, -0.20), (0.0, 0.60, -0.80))), k(0.58, ((0.16, 0.14, 0.42), (0.0, 0.10, 0.99))),
      k(0.95, ((0.24, -0.45, 0.05), (0.0, -0.6, 0.8))), k(1.40, SHOULDER)],
     twist=[(0, 0), (0.4, 26), (0.6, -10), (1.0, 0)], events=[('release', 0.56), ('unsheathe', 1.0), ('cancel_open', 1.15)],
     root=True, travel='walk', **right_only)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('ax_',), sheath=('AxBack', 'Spine02', 'ax_draw', BACK))
