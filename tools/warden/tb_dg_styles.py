"""Twin blades (docs/weapon_styles/05_TWIN_BLADES.md) and daggers
(06_DAGGERS.md): a weapon in each hand. Twin blades: the double weave
(sword.glb in both hands) and long and short (sword right, dagger left).
Daggers: reverse grip (dagger_rev.glb, the blade leaving the fist on the
little finger's side), Fiore's dagger locks and thrown knives (dagger.glb), the
off hand free (raised, or open to catch). The left hand's weapon is keyed like a
shield (gs_styles.py `left`): its grip, its blade and its edge.

Usage: python tb_dg_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
"""
import numpy as np
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.15, 0.82

V = lambda *a: np.array(a, float)
def unit(v): return v / np.linalg.norm(v)
def L(t, pos, blade, edge=None):
    """A left-hand key: grip, blade direction, edge (made square to the blade)."""
    b = unit(V(*blade))
    e = V(*(edge or (0.0, 1.0, 0.0)))
    if abs(e @ b) > 0.95: e = V(1.0, 0.0, 0.0)
    e = unit(e - (e @ b) * b)
    return (t, tuple(pos), tuple(b), tuple(e))
def R(t, pos, blade, edge=None):
    return k(t, (pos, blade), edge=edge)
def free(t, pos=(-0.16, -0.05, 0.36)):
    """The empty off hand, raised, palm out (keyed as a short 'item' pointing up)."""
    return L(t, pos, (0.0, 1.0, 0.25), (0.0, 0.0, 1.0))

CLIPS = []
def clip(name, src, length, right, left, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=right, left=left, **kw))

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LOWREF = dict(ref='Attack')

def shared(code, rg, lg, rest_r, rest_l):
    """The shared clips: carried low, drawn, dodging, hit, dying."""
    LOWR = ((0.24, -0.55, 0.10), (0.10, -0.30, 0.95))
    LOWL = ((-0.24, -0.55, 0.10), (-0.10, -0.30, 0.95))
    clip(code + '_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [R(0, *LOWR), R(9.17, *LOWR)], [L(0, *LOWL), L(9.17, *LOWL)], loop=True)
    clip(code + '_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [R(0, *LOWR), R(4.12, *LOWR)], [L(0, *LOWL), L(4.12, *LOWL)], loop=True)
    clip(code + '_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [R(0, *LOWR), R(0.79, *LOWR)], [L(0, *LOWL), L(0.79, *LOWL)], lean=[(0, 4)], loop=True)
    clip(code + '_draw', IDLE, 1.00, [R(0, *rest_r), R(0.30, *rest_r), R(0.75, *rg), R(1.0, *rg)], [L(0, *rest_l), L(0.30, *rest_l), L(0.75, *lg), L(1.0, *lg)],
         wr=[(0, 0.0), (0.05, 0.0), (0.28, 1.0)], wl=[(0, 0.0), (0.05, 0.0), (0.28, 1.0)], events=[('grab', 0.32)], edge='keyed0', edge_lock=[(0, 0.34)])
    clip(code + '_sheathe', IDLE, 1.00, [R(0, *rg), R(0.30, *rg), R(0.70, *rest_r), R(1.0, *rest_r)], [L(0, *lg), L(0.30, *lg), L(0.70, *rest_l), L(1.0, *rest_l)],
         wr=[(0, 1.0), (0.74, 1.0), (0.95, 0.0)], wl=[(0, 1.0), (0.74, 1.0), (0.95, 0.0)], events=[('release', 0.72)], edge='keyed0', edge_lock=[(0.68, 1.0)])
    clip(code + '_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [R(0, *rg), R(1.38, *rg)], [L(0, *lg), L(1.38, *lg)])
    clip(code + '_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [R(0, *rg), R(1.17, *rg)], [L(0, *lg), L(1.17, *lg)])
    clip(code + '_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [R(0, *rg), R(1.67, *rg)], [L(0, *lg), L(1.67, *lg)],
         lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
    clip(code + '_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [R(0, *rg), R(0.4, *LOWR), R(1.92, *rg)], [L(0, *lg), L(0.4, *LOWL), L(1.92, *lg)],
         lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)])
    clip(code + '_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [R(0, *rg), R(2.17, *rg)], [L(0, *lg), L(2.17, *lg)],
         wr=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], wl=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], events=[('sword_drop', 0.55)])

# ---- Twin blades ----
TB_R = ((0.18, 0.05, 0.30), (0.20, 0.90, 0.30))
TB_L = ((-0.18, -0.35, 0.30), (-0.30, -0.10, 0.95))
TB_REST_R = ((0.15, 0.20, -0.13), (-0.35, -0.85, -0.30), (0.0, 0.3, -1.0))
TB_REST_L = ((-0.15, 0.20, -0.13), (0.35, -0.85, -0.30), (0.0, 0.3, -1.0))
shared('tb', TB_R, TB_L, TB_REST_R, TB_REST_L)
clip('tb_weave_idle', IDLE, 1.83, [R(0, *TB_R), R(1.83, *TB_R)], [L(0, *TB_L), L(1.83, *TB_L)], loop=True)
# The weave: each hand strikes high and comes back low, half a beat apart.
RW = [((0.20, 0.15, 0.20), (0.40, 0.80, -0.40)), ((0.00, -0.15, 0.50), (-0.40, -0.30, 0.85)),
      ((-0.10, -0.35, 0.35), (-0.50, -0.60, 0.60)), ((0.15, -0.05, 0.35), (0.30, 0.60, 0.70))]
LW = [((-0.15, -0.35, 0.35), (-0.50, -0.60, 0.60)), ((-0.15, -0.05, 0.35), (-0.30, 0.60, 0.70)),
      ((-0.20, 0.15, 0.20), (-0.40, 0.80, -0.40)), ((0.00, -0.15, 0.50), (0.40, -0.30, 0.85))]
clip('tb_weave_cycle', [('Idle_02', 0.0, 1.83, 1.525)], 1.20,
     [R(i * 0.3, *RW[i % 4]) for i in range(5)], [L(i * 0.3, *LW[i % 4]) for i in range(5)],
     twist=[(0, 12), (0.3, -8), (0.6, -12), (0.9, 8), (1.2, 12)], loop=True,
     events=hits((0.22, 0.36), (0.82, 0.96)) + trail(0.0, 1.2) + [('cancel_open', 0.0)])
clip('tb_weave_scissor', IDLE, 1.10,
     [R(0, *TB_R), R(0.25, (0.32, 0.10, 0.25), (0.80, 0.50, 0.20)), R(0.45, (0.05, -0.10, 0.55), (-0.60, -0.20, 0.75)), R(0.85, *TB_R), R(1.1, *TB_R)],
     [L(0, *TB_L), L(0.25, (-0.32, 0.10, 0.25), (-0.80, 0.50, 0.20)), L(0.45, (-0.05, -0.10, 0.55), (0.60, -0.20, 0.75)), L(0.85, *TB_L), L(1.1, *TB_L)],
     events=hits((0.36, 0.44), (0.45, 0.53)) + trail(0.30, 0.56) + [('cancel_open', 0.68)])
clip('tb_weave_spin', [('Axe_Spin_Attack', 0.0, 2.5, 1.0)], 2.40,
     [R(0, *TB_R), R(0.4, (0.35, -0.10, 0.20), (0.95, 0.0, 0.20)), R(1.3, (0.35, -0.10, 0.20), (0.95, 0.0, 0.20)), R(1.9, *TB_R), R(2.4, *TB_R)],
     [L(0, *TB_L), L(0.4, (-0.35, -0.10, 0.20), (-0.95, 0.0, 0.20)), L(1.3, (-0.35, -0.10, 0.20), (-0.95, 0.0, 0.20)), L(1.9, *TB_L), L(2.4, *TB_L)],
     events=hits((0.50, 1.30)) + trail(0.4, 1.35) + [('cancel_open', 1.70)], root=True)
clip('tb_weave_lunge', [('Thrust_Slash', 0.2, 2.0, 1.0)], 2.00,
     [R(0, *TB_R), R(0.4, (0.12, -0.10, 0.20), (0.0, 0.05, 1.0)), R(0.62, (0.08, -0.10, 0.62), (0.0, 0.0, 1.0)), R(1.6, *TB_R), R(2.0, *TB_R)],
     [L(0, *TB_L), L(0.4, (-0.12, -0.20, 0.20), (0.0, 0.05, 1.0)), L(0.66, (-0.08, -0.20, 0.60), (0.0, 0.0, 1.0)), L(1.6, *TB_L), L(2.0, *TB_L)],
     follow=0.2, events=hits((0.54, 0.64), (0.62, 0.72)) + [('cancel_open', 1.10)], root=True)
# Long and short: the sword forward, the dagger guarding the chest.
LS_R = ((0.15, -0.15, 0.45), (-0.10, 0.30, 0.95))
LS_L = ((-0.10, -0.10, 0.25), (0.20, 0.60, 0.75))
clip('tb_ls_idle', IDLE, 1.83, [R(0, *LS_R), R(1.83, *LS_R)], [L(0, *LS_L), L(1.83, *LS_L)], loop=True)
clip('tb_ls_parry_strike', [('Sword_Parry_Backward', 0.0, 0.5, 1.0), ('Right_Hand_Sword_Slash', 0.4, 1.0, 1.0)], 1.30,
     [R(0, *LS_R), R(0.20, (0.18, 0.05, 0.25), (0.20, 0.80, 0.40)), R(0.40, (0.04, -0.12, 0.62), (-0.10, -0.10, 1.0)), R(1.0, *LS_R), R(1.3, *LS_R)],
     [L(0, *LS_L), L(0.12, (-0.05, 0.05, 0.42), (0.60, 0.70, 0.30)), L(0.40, (-0.05, 0.04, 0.40), (0.60, 0.70, 0.30)), L(1.0, *LS_L), L(1.3, *LS_L)],
     follow=0.4, events=[('parry_open', 0.04), ('parry_close', 0.30)] + hits((0.32, 0.46)) + [('cancel_open', 0.70)])
clip('tb_ls_thrust', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.10,
     [R(0, *LS_R), R(0.2, (0.18, -0.15, 0.20), (-0.05, 0.10, 1.0)), R(0.42, (0.08, -0.12, 0.70), (-0.05, 0.05, 1.0)), R(0.9, *LS_R), R(1.1, *LS_R)],
     [L(0, *LS_L), L(1.1, *LS_L)], lean=[(0, 0), (0.42, 12), (0.9, 0)], follow=0.2, events=hits((0.34, 0.50)) + [('cancel_open', 0.62)])
clip('tb_ls_trap', IDLE, 1.40,
     [R(0, *LS_R), R(0.30, (0.05, -0.05, 0.55), (-0.60, 0.20, 0.77)), R(0.60, (0.12, -0.15, 0.35), (0.40, 0.10, 0.91)), R(1.1, *LS_R), R(1.4, *LS_R)],
     [L(0, *LS_L), L(0.30, (-0.05, -0.05, 0.55), (0.60, 0.20, 0.77)), L(0.60, (-0.12, -0.15, 0.35), (-0.40, 0.10, 0.91)), L(1.1, *LS_L), L(1.4, *LS_L)],
     twist=[(0, 0), (0.3, 0), (0.6, 24), (1.1, 0)], events=[('grab', 0.32), ('disarm', 0.58)] + hits((0.55, 0.66)) + [('cancel_open', 0.90)])
clip('tb_ls_close_stab', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.10,
     [R(0, *LS_R), R(0.3, (0.25, -0.20, 0.10), (0.30, 0.50, 0.81)), R(1.1, *LS_R)],
     [L(0, *LS_L), L(0.22, (-0.12, -0.12, 0.20), (0.0, 0.20, 0.98)), L(0.38, (-0.02, -0.15, 0.50), (0.0, 0.0, 1.0)), L(0.9, *LS_L), L(1.1, *LS_L)],
     lean=[(0, 0), (0.38, 12), (0.9, 0)], follow=0.3, events=hits((0.30, 0.44)) + [('cancel_open', 0.62)])

# ---- Daggers ----
# Reverse grip: the hand's "blade" key is its thumb side; dagger_rev.glb's blade runs the other way.
DG_R = ((0.15, -0.30, 0.35), (-0.05, 0.10, 1.0))          # low, the blade down along the forearm
DG_FWD = ((0.15, -0.20, 0.45), (-0.10, 0.20, 0.97))       # the locks: forward, normal grip
DG_REST = ((0.24, -0.50, -0.02), (0.0, -0.95, 0.30), (0.0, 0.3, -1.0))
shared('dg', DG_FWD, ((-0.16, -0.05, 0.36), (0.0, 1.0, 0.25)), DG_REST, ((-0.24, -0.50, 0.10), (0.0, 1.0, 0.1)))
clip('dg_rev_idle', STANCE, 3.0, [R(0, *DG_R), R(3.0, *DG_R)], [free(0), free(3.0)], lean=[(0, 8), (1.5, 10), (3.0, 8)], loop=True, **LOWREF)
SL = [((0.25, -0.10, 0.30), (0.60, 0.20, 0.77)), ((-0.15, -0.20, 0.45), (-0.70, 0.0, 0.71)),
      ((0.20, -0.30, 0.40), (0.60, -0.10, 0.79)), ((-0.10, -0.10, 0.48), (-0.60, 0.20, 0.77))]
clip('dg_rev_slash_combo', STANCE, 1.40, [R(0, *DG_R)] + [R(0.15 + i * 0.25, *SL[i]) for i in range(4)] + [R(1.40, *DG_R)],
     [free(0), free(1.4)], twist=[(0, 0), (0.15, 16), (0.4, -14), (0.65, 14), (0.9, -12), (1.3, 0)], lean=[(0, 8)],
     events=hits((0.18, 0.28), (0.43, 0.53), (0.68, 0.78), (0.93, 1.03)) + [('cancel_open', 1.10)], **LOWREF)
clip('dg_rev_hook', STANCE, 1.20, [R(0, *DG_R), R(0.30, (0.28, 0.05, 0.55), (0.60, 0.10, 0.79)), R(0.60, (0.10, -0.10, 0.25), (0.30, 0.10, 0.95)), R(1.2, *DG_R)],
     [free(0), free(0.3, (-0.10, 0.0, 0.50)), free(1.2)], twist=[(0, 0), (0.3, -10), (0.6, 14), (1.1, 0)], lean=[(0, 8)],
     events=hits((0.28, 0.40)) + [('grab', 0.35), ('cancel_open', 0.80)], **LOWREF)
clip('dg_rev_down_stab', STANCE, 1.00, [R(0, *DG_R), R(0.25, (0.10, 0.30, 0.25), (0.0, 1.0, 0.20)), R(0.42, (0.02, 0.0, 0.50), (0.0, 0.60, 0.80)), R(1.0, *DG_R)],
     [free(0), free(1.0)], lean=[(0, 8), (0.42, 16), (0.9, 8)], events=hits((0.36, 0.48)) + [('cancel_open', 0.65)], **LOWREF)
clip('dg_rev_backstab', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.20, [R(0, *DG_R), R(0.40, (0.10, -0.15, 0.20), (0.0, 0.30, 0.95)), R(0.58, (0.04, -0.15, 0.58), (0.0, 0.10, 1.0)), R(1.2, *DG_R)],
     [free(0), free(1.2)], events=hits((0.50, 0.64)) + [('backstab', 0.05), ('cancel_open', 0.85)])
clip('dg_lock_idle', IDLE, 1.83, [R(0, *DG_FWD), R(1.83, *DG_FWD)], [free(0, (-0.15, -0.10, 0.40)), free(1.83, (-0.15, -0.10, 0.40))], loop=True)
CATCH = (-0.05, 0.0, 0.58)
clip('dg_lock_catch_disarm', [('Sword_Parry_Backward', 0.0, 0.5, 1.0), ('Right_Hand_Sword_Slash', 0.4, 1.0, 1.0)], 1.40,
     [R(0, *DG_FWD), R(0.40, (0.20, -0.10, 0.20), (0.0, 0.30, 0.95)), R(0.62, (0.04, -0.10, 0.55), (0.0, 0.0, 1.0)), R(1.4, *DG_FWD)],
     [free(0, (-0.15, -0.10, 0.40)), free(0.20, CATCH), free(0.45, (-0.20, -0.20, 0.30)), free(1.4, (-0.15, -0.10, 0.40))],
     follow=0.4, events=[('parry_open', 0.04), ('parry_close', 0.30), ('grab', 0.22), ('disarm', 0.45)] + hits((0.56, 0.68)) + [('cancel_open', 0.95)])
clip('dg_lock_arm_break', [('Sword_Parry_Backward', 0.0, 0.5, 1.0), ('Right_Hand_Sword_Slash', 0.4, 1.0, 1.0)], 1.40,
     [R(0, *DG_FWD), R(0.40, (0.05, 0.05, 0.45), (0.30, 0.0, 0.95)), R(0.58, (0.02, -0.15, 0.45), (0.30, 0.0, 0.95)), R(1.4, *DG_FWD)],
     [free(0, (-0.15, -0.10, 0.40)), free(0.20, CATCH), free(0.60, (-0.05, 0.0, 0.50)), free(1.4, (-0.15, -0.10, 0.40))],
     follow=0.4, events=[('parry_open', 0.04), ('parry_close', 0.30), ('grab', 0.22)] + hits((0.50, 0.62)) + [('cancel_open', 0.95)])
clip('dg_lock_throw', [('Sword_Parry_Backward', 0.0, 0.5, 1.0), ('Stand_Dodge', 0.3, 1.0, 1.0)], 1.60,
     [R(0, *DG_FWD), R(1.6, *DG_FWD)],
     [free(0, (-0.15, -0.10, 0.40)), free(0.20, CATCH), free(0.80, (0.20, -0.20, 0.30)), free(1.6, (-0.15, -0.10, 0.40))],
     twist=[(0, 0), (0.4, -10), (0.8, 30), (1.4, 0)],
     events=[('parry_open', 0.04), ('parry_close', 0.30), ('grab', 0.22), ('throw', 0.85), ('cancel_open', 1.20)])
clip('dg_throw_single', IDLE, 0.90, [R(0, *DG_FWD), R(0.18, (0.22, 0.20, 0.0), (0.0, 0.50, -0.86)), R(0.32, (0.15, 0.10, 0.55), (0.0, 0.0, 1.0)), R(0.9, *DG_FWD)],
     [free(0), free(0.9)], twist=[(0, 0), (0.18, 20), (0.35, -8), (0.8, 0)], events=[('release', 0.30), ('cancel_open', 0.50)])
clip('dg_throw_fan', IDLE, 1.20, [R(0, *DG_FWD), R(0.18, (0.22, 0.20, 0.0), (0.0, 0.50, -0.86)), R(0.30, (0.25, 0.10, 0.50), (0.4, 0.0, 0.92)),
                                   R(0.45, (0.10, 0.10, 0.55), (0.0, 0.0, 1.0)), R(0.60, (-0.05, 0.10, 0.50), (-0.4, 0.0, 0.92)), R(1.2, *DG_FWD)],
     [free(0), free(1.2)], twist=[(0, 0), (0.18, 20), (0.6, -12), (1.1, 0)],
     events=[('release', 0.30), ('release', 0.45), ('release', 0.60), ('cancel_open', 0.80)])
clip('dg_throw_draw', IDLE, 0.80, [R(0, *DG_FWD), R(0.28, (0.24, -0.45, 0.05), (0.0, -0.9, 0.4)), R(0.60, *DG_FWD), R(0.8, *DG_FWD)],
     [free(0), free(0.8)], events=[('unsheathe', 0.30)])

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('tb_', 'dg_'), sheath=[('TbBack', 'Spine02', 'tb_draw', TB_REST_R), ('TbBackL', 'Spine02', 'tb_draw', TB_REST_L),
                                                     ('DgHipR', 'Hips', 'dg_draw', DG_REST)])
