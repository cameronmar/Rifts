"""Fist weapons (docs/weapon_styles/07_FIST_WEAPONS.md): caestus boxing,
pankration and the focus gauntlets, plus the shared clips. Nothing is held:
the gauntlets are skinned to the hands (glove_fit.py), so each hand is keyed
like a held item - its "grip" is the middle of the fist, its "blade" the
thumb's axis through the fist and its "edge" the way the knuckles face.
The left hand is keyed as its own item (gs_styles.py `left`).

Fist weapons are never put away, so there's no draw or sheathe.

Usage: python fst_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...]
"""
import numpy as np
import gs_styles as G
from gs_styles import k


def hits(*windows, knock=False):
    ev = []
    for a, b in windows:
        ev += [('hit_open', a)] + ([('knockback', a + 0.01)] if knock else []) + [('hit_close', b)]
    return ev

G.GUARD_Y, G.TIP_Y = 0.0, 0.06

V = lambda *a: np.array(a, float)
def unit(v): return v / np.linalg.norm(v)
def L(t, pos, blade, edge=(0.0, 0.0, 1.0)):
    b = unit(V(*blade)); e = V(*edge)
    if abs(e @ b) > 0.95: e = V(1.0, 0.0, 0.0)
    e = unit(e - (e @ b) * b)
    return (t, tuple(pos), tuple(b), tuple(e))
def R(t, pos, blade, edge=(0.0, 0.0, 1.0)):
    return k(t, (pos, blade), edge=edge)

CLIPS = []
def clip(name, src, length, right, left, **kw):
    kw.setdefault('edge', 'keyed')
    CLIPS.append(dict(name=name, src=src, length=length, keys=right, left=left, **kw))

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
UP = (0.0, 1.0, 0.15)               # a vertical fist: thumb up
FWD = (0.0, 0.15, 1.0)              # knuckles forward
FLAT_R = (-1.0, 0.0, 0.1)           # a turned-over fist (palm down): the right thumb points in
FLAT_L = (1.0, 0.0, 0.1)

# The boxer's guard: rear (right) fist cocked by the jaw, lead (left) arm out.
CAE_R = ((0.12, 0.10, 0.16), UP, (0.0, 0.3, 1.0))
CAE_L = ((-0.10, 0.06, 0.42), UP, FWD)
# Pankration: low, hands open and forward.
PK_R = ((0.15, -0.08, 0.36), (0.0, 1.0, 0.4), FWD)
PK_L = ((-0.15, -0.04, 0.40), (0.0, 1.0, 0.4), FWD)
# Focus: hands working in front of the chest.
FC_R = ((0.10, -0.10, 0.24), (-0.3, 1.0, 0.2), (0.3, 0.0, 1.0))
FC_L = ((-0.10, -0.08, 0.26), (0.3, 1.0, 0.2), (-0.3, 0.0, 1.0))
LOW_R = ((0.22, -0.52, 0.06), (0.0, 0.3, 1.0), (0.0, -1.0, 0.2))
LOW_L = ((-0.22, -0.52, 0.06), (0.0, 0.3, 1.0), (0.0, -1.0, 0.2))

# --- Shared (the fists hang loose, out of a fight) ---
off = dict(wr=[(0, 0.0)], wl=[(0, 0.0)])
clip('fst_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [R(0, *LOW_R), R(9.17, *LOW_R)], [L(0, *LOW_L), L(9.17, *LOW_L)], loop=True, **off)
clip('fst_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [R(0, *LOW_R), R(4.12, *LOW_R)], [L(0, *LOW_L), L(4.12, *LOW_L)], loop=True, **off)
clip('fst_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [R(0, *LOW_R), R(0.79, *LOW_R)], [L(0, *LOW_L), L(0.79, *LOW_L)], loop=True, lean=[(0, 4)], **off)
clip('fst_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [R(0, *CAE_R), R(1.38, *CAE_R)], [L(0, *CAE_L), L(1.38, *CAE_L)])
clip('fst_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [R(0, *CAE_R), R(1.17, *CAE_R)], [L(0, *CAE_L), L(1.17, *CAE_L)])
clip('fst_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [R(0, *CAE_R), R(1.67, *CAE_R)], [L(0, *CAE_L), L(1.67, *CAE_L)],
     lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('fst_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [R(0, *CAE_R), R(1.92, *CAE_R)], [L(0, *CAE_L), L(1.92, *CAE_L)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], wr=[(0, 1.0), (0.2, 0.0), (1.5, 0.0), (1.92, 1.0)], wl=[(0, 1.0), (0.2, 0.0), (1.5, 0.0), (1.92, 1.0)])
clip('fst_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [R(0, *CAE_R), R(2.17, *CAE_R)], [L(0, *CAE_L), L(2.17, *CAE_L)],
     wr=[(0, 1.0), (0.4, 0.0)], wl=[(0, 1.0), (0.4, 0.0)])

# --- Caestus boxing ---
clip('fst_cae_idle', IDLE, 1.83, [R(0, *CAE_R), R(1.83, *CAE_R)], [L(0, *CAE_L), L(1.83, *CAE_L)], loop=True)
clip('fst_cae_jab', IDLE, 0.70, [R(0, *CAE_R), R(0.7, *CAE_R)],
     [L(0, *CAE_L), L(0.18, (-0.05, 0.12, 0.64), FLAT_L, FWD), L(0.42, *CAE_L), L(0.7, *CAE_L)],
     twist=[(0, 0), (0.18, -14), (0.45, 0)], events=hits((0.12, 0.24)) + [('cancel_open', 0.40)])
clip('fst_cae_cross', [('Right_Jab_from_Guard', 0.3, 1.2, 1.0)], 0.95,
     [R(0, *CAE_R), R(0.16, (0.14, 0.08, 0.10), UP, FWD), R(0.32, (0.02, 0.12, 0.68), FLAT_R, FWD), R(0.62, *CAE_R), R(0.95, *CAE_R)],
     [L(0, *CAE_L), L(0.32, (-0.14, 0.10, 0.20), UP, FWD), L(0.95, *CAE_L)],
     twist=[(0, 0), (0.16, -10), (0.34, 34), (0.8, 0)], lean=[(0, 0), (0.34, 8), (0.8, 0)],
     events=hits((0.24, 0.38), knock=True) + [('cancel_open', 0.62)])
clip('fst_cae_overhand', IDLE, 1.15,
     [R(0, *CAE_R), R(0.32, (0.26, 0.42, -0.02), (0.0, 0.5, -0.9), (0.0, 1.0, 0.3)), R(0.56, (0.04, 0.02, 0.56), (-0.6, -0.2, 0.8), (0.0, -0.6, 0.8)),
      R(0.85, *CAE_R), R(1.15, *CAE_R)],
     [L(0, *CAE_L), L(0.56, (-0.14, 0.04, 0.24), UP, FWD), L(1.15, *CAE_L)],
     twist=[(0, 0), (0.32, -22), (0.58, 28), (0.95, 0)], lean=[(0, 0), (0.32, -6), (0.58, 14), (1.0, 0)],
     events=[('armor_open', 0.20)] + hits((0.46, 0.60), knock=True) + [('armor_close', 0.66), ('cancel_open', 0.85)])
SLAM_HI_R = ((0.12, 0.46, 0.14), (-1.0, 0.0, 0.2), (0.0, 1.0, 0.0))
SLAM_HI_L = ((-0.12, 0.46, 0.14), (1.0, 0.0, 0.2), (0.0, 1.0, 0.0))
SLAM_LO_R = ((0.14, -0.78, 0.48), (-1.0, 0.0, 0.2), (0.0, -1.0, 0.0))
SLAM_LO_L = ((-0.14, -0.78, 0.48), (1.0, 0.0, 0.2), (0.0, -1.0, 0.0))
clip('fst_cae_ground_slam', IDLE, 1.70,
     [R(0, *CAE_R), R(0.45, *SLAM_HI_R), R(0.78, *SLAM_LO_R), R(1.15, *SLAM_LO_R), R(1.7, *CAE_R)],
     [L(0, *CAE_L), L(0.45, *SLAM_HI_L), L(0.78, *SLAM_LO_L), L(1.15, *SLAM_LO_L), L(1.7, *CAE_L)],
     lean=[(0, 0), (0.45, -8), (0.78, 40), (1.15, 36), (1.6, 0)],
     events=[('armor_open', 0.30)] + hits((0.72, 0.84), knock=True) + [('area', 0.78), ('armor_close', 0.95), ('cancel_open', 1.25)])

# --- Pankration ---
clip('fst_pank_idle', IDLE, 1.83, [R(0, *PK_R), R(1.83, *PK_R)], [L(0, *PK_L), L(1.83, *PK_L)], lean=[(0, 12)], loop=True)
# Punch, punch, kick: the library's jab and hook, then the roundhouse.
clip('fst_pank_strike_combo', [('Right_Jab_from_Guard', 0.35, 0.65, 1.0), ('Left_Hook_from_Guard', 0.1, 0.8, 1.1), ('Roundhouse_Kick', 0.6, 1.6, 1.15)], 2.10,
     [R(0, *PK_R), R(2.1, *PK_R)], [L(0, *PK_L), L(2.1, *PK_L)],
     wr=[(0, 1.0), (0.12, 0.0), (1.95, 0.0), (2.1, 1.0)], wl=[(0, 1.0), (0.12, 0.0), (1.95, 0.0), (2.1, 1.0)],
     events=hits((0.22, 0.34), (0.82, 0.96), (1.40, 1.62)) + [('cancel_open', 1.75)], root=True)
CL_R = ((0.10, 0.16, 0.50), (-0.6, 0.6, 0.5), (0.0, 0.0, 1.0))
CL_L = ((-0.10, 0.16, 0.50), (0.6, 0.6, 0.5), (0.0, 0.0, 1.0))
CL_IN_R = ((0.09, 0.08, 0.34), (-0.6, 0.6, 0.5), (0.0, 0.0, 1.0))
CL_IN_L = ((-0.09, 0.08, 0.34), (0.6, 0.6, 0.5), (0.0, 0.0, 1.0))
clip('fst_pank_clinch', IDLE, 1.00, [R(0, *PK_R), R(0.32, *CL_R), R(0.62, *CL_IN_R), R(1.0, *CL_IN_R)],
     [L(0, *PK_L), L(0.32, *CL_L), L(0.62, *CL_IN_L), L(1.0, *CL_IN_L)], lean=[(0, 12), (0.32, 16), (0.7, 6)],
     events=[('grab', 0.34), ('cancel_open', 0.70)])
# Knees from the clinch: the roundhouse's chamber (the knee coming up), twice.
clip('fst_pank_knee', [('Roundhouse_Kick', 0.45, 0.55, 1.0), ('Roundhouse_Kick', 0.45, 0.55, 1.0)], 1.20,
     [R(0, *CL_IN_R), R(1.2, *CL_IN_R)], [L(0, *CL_IN_L), L(1.2, *CL_IN_L)], lean=[(0, 6), (0.3, 14), (0.6, 4), (0.9, 14), (1.2, 6)],
     events=hits((0.24, 0.36), (0.84, 0.96)) + [('cancel_open', 1.00)])
clip('fst_pank_hip_throw', [('Stand_Dodge', 0.0, 1.38, 0.85)], 1.40,
     [R(0, *CL_IN_R), R(0.5, (0.18, 0.04, 0.30), (-0.6, 0.6, 0.5)), R(0.9, (0.05, -0.30, 0.40), (-0.6, 0.0, 0.8)), R(1.4, *PK_R)],
     [L(0, *CL_IN_L), L(0.5, (-0.02, 0.10, 0.36), (0.6, 0.6, 0.5)), L(0.9, (-0.20, -0.20, 0.36), (0.6, 0.0, 0.8)), L(1.4, *PK_L)],
     twist=[(0, 0), (0.5, -50), (0.9, 30), (1.3, 0)], lean=[(0, 6), (0.6, 24), (1.0, 30), (1.4, 10)],
     events=[('throw', 0.88)] + hits((0.86, 0.98)) + [('cancel_open', 1.15)])
GP_HI_R = ((0.14, 0.20, 0.20), UP, (0.0, -0.5, 0.8))
GP_LO_R = ((0.08, -0.62, 0.52), (-1.0, 0.0, 0.2), (0.0, -1.0, 0.1))
GP_HI_L = ((-0.14, 0.20, 0.20), UP, (0.0, -0.5, 0.8))
GP_LO_L = ((-0.08, -0.62, 0.52), (1.0, 0.0, 0.2), (0.0, -1.0, 0.1))
clip('fst_pank_ground_pound', IDLE, 1.50,
     [R(0, *GP_HI_R), R(0.28, *GP_LO_R), R(0.55, *GP_HI_R), R(0.95, *GP_HI_R), R(1.18, *GP_LO_R), R(1.5, *GP_HI_R)],
     [L(0, *GP_HI_L), L(0.40, *GP_HI_L), L(0.68, *GP_LO_L), L(0.95, *GP_HI_L), L(1.5, *GP_HI_L)],
     lean=[(0, 34)], events=hits((0.22, 0.32), (0.62, 0.72), (1.12, 1.22)) + [('cancel_open', 1.30)])

# --- Focus gauntlets ---
PALM_R = ((0.04, 0.04, 0.58), (-0.2, 1.0, 0.0), (0.0, 0.2, 1.0))
PALM_L = ((-0.04, 0.04, 0.58), (0.2, 1.0, 0.0), (0.0, 0.2, 1.0))
clip('fst_foc_idle', IDLE, 1.83, [R(0, *FC_R), R(0.9, (0.10, -0.06, 0.26), (-0.3, 1.0, 0.2), (0.3, 0.0, 1.0)), R(1.83, *FC_R)],
     [L(0, *FC_L), L(0.9, (-0.10, -0.12, 0.24), (0.3, 1.0, 0.2), (-0.3, 0.0, 1.0)), L(1.83, *FC_L)], loop=True)
# A quick throw of the spell from the right hand.
clip('fst_foc_cast_bolt', IDLE, 0.90, [R(0, *FC_R), R(0.20, (0.20, 0.10, 0.04), (0.0, 1.0, -0.3), (0.0, 0.3, 1.0)), R(0.36, *PALM_R), R(0.9, *FC_R)],
     [L(0, *FC_L), L(0.9, *FC_L)], twist=[(0, 0), (0.2, -12), (0.38, 16), (0.8, 0)], events=[('cast', 0.34), ('cancel_open', 0.58)])
# Both hands draw the energy in, then push it out: held at `draw_full` while ATK is held.
GATHER_R = ((0.06, -0.20, 0.22), (-1.0, 0.2, 0.0), (0.0, 1.0, 0.2))
GATHER_L = ((-0.06, -0.02, 0.22), (1.0, -0.2, 0.0), (0.0, -1.0, 0.2))
clip('fst_foc_cast_charged', IDLE, 1.60,
     [R(0, *FC_R), R(0.45, *GATHER_R), R(0.70, *GATHER_R), R(1.0, *PALM_R), R(1.6, *FC_R)],
     [L(0, *FC_L), L(0.45, *GATHER_L), L(0.70, *GATHER_L), L(1.0, *PALM_L), L(1.6, *FC_L)],
     lean=[(0, 0), (0.6, -4), (1.0, 8), (1.4, 0)], events=[('draw_full', 0.62), ('cast', 0.98), ('cancel_open', 1.25)])
clip('fst_foc_ward', IDLE, 1.10, [R(0, *FC_R), R(0.20, *PALM_R), R(0.80, *PALM_R), R(1.1, *FC_R)],
     [L(0, *FC_L), L(0.20, *PALM_L), L(0.80, *PALM_L), L(1.1, *FC_L)],
     events=[('block_open', 0.15), ('cast', 0.22), ('block_close', 0.85), ('cancel_open', 0.85)])
clip('fst_foc_palm_strike', [('Right_Jab_from_Guard', 0.3, 1.2, 1.0)], 0.90,
     [R(0, *FC_R), R(0.12, (0.14, -0.02, 0.10), (-0.2, 1.0, 0.0), (0.0, 0.2, 1.0)), R(0.28, (0.03, 0.02, 0.64), (-0.2, 1.0, 0.0), (0.0, 0.2, 1.0)), R(0.62, *FC_R), R(0.9, *FC_R)],
     [L(0, *FC_L), L(0.9, *FC_L)], twist=[(0, 0), (0.12, -10), (0.3, 26), (0.7, 0)],
     events=hits((0.22, 0.34), knock=True) + [('cast', 0.28), ('cancel_open', 0.60)])

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('fst_',), sheath=[])
