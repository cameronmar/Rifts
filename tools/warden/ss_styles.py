"""Sword and shield (docs/weapon_styles/02_SWORD_AND_SHIELD.md): the one-handed
sword in the right hand and a centre-gripped shield in the left, three styles
by the shield carried - sword and buckler (I.33), the shield wall (gladius and
scutum) and the round shield (Viking age) - plus the shield on its own (a
defender), and the clips they share. Built by gs_styles.py's machinery: the
sword's path keyed for the right hand, the shield's (grip, up, face) for the
left, both solved by IK every frame.

Usage: python ss_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets HipSheathL: the sword at rest on the left hip).
"""
import sys
import gs_styles as G
from gs_styles import k, hits, trail

# The one-handed sword (sword.glb): guard top and tip, metres from the grip.
G.GUARD_Y, G.TIP_Y = 0.15, 0.82

CLIPS = []
def clip(name, src, length, keys, left, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, left=left, **kw))

def s(t, pos, bar=(0.0, 1.0, 0.1), face=(0.1, 0.0, 1.0)):
    """A key for the shield: its grip, its up (the grip's axis) and its face."""
    return (t, pos, bar, face)

# --- Poses (right, up, forward from between the shoulders, metres) ---
SW_GUARD = ((0.20, -0.30, 0.32), (0.05, 0.62, 0.78))
SW_LOW = ((0.24, -0.55, 0.10), (0.10, -0.30, 0.95))
SW_HIP_REST = ((-0.22, -0.52, 0.06), (0.22, -0.82, -0.52), (0.0, 0.5, -0.86))   # in the sheath on the left hip
SW_ROUND_HIGH = ((0.22, 0.06, 0.08), (0.20, 0.70, -0.66))
SW_WALL_HIP = ((0.26, -0.48, 0.08), (0.00, 0.08, 1.00))
SW_BUCK_FIRST = ((-0.02, -0.30, 0.25), (-0.50, -0.20, -0.84))
RS_GUARD = ((-0.16, -0.18, 0.42), (0.0, 1.0, 0.15), (0.15, 0.0, 1.0))
RS_SIDE = ((-0.30, -0.45, 0.10), (0.0, 1.0, 0.25), (-0.65, 0.0, 0.75))
SC_GUARD = ((-0.08, -0.38, 0.40), (0.0, 1.0, 0.05), (0.05, 0.0, 1.0))
BK_GUARD = ((-0.02, -0.24, 0.46), (0.2, 1.0, 0.1), (0.2, 0.1, 1.0))

def sh(t, pose):
    return s(t, *pose)

STANCE_WALL = [('Attack', 0.0, 3.0, 0.0)]
STANCE_BUCK = [('Right_Hand_Sword_Slash', 0.0, 3.0, 0.0)]
WALL_REF = dict(ref='Attack')
BUCK_REF = dict(ref='Right_Hand_Sword_Slash')

# --- Shared ---
clip('ss_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17,
     [k(0, SW_LOW), k(4.5, ((0.24, -0.56, 0.11), (0.12, -0.32, 0.94))), k(9.17, SW_LOW)],
     [sh(0, RS_SIDE), sh(9.17, RS_SIDE)], loop=True)
clip('ss_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SW_LOW), k(4.12, SW_LOW)],
     [sh(0, RS_SIDE), sh(4.12, RS_SIDE)], loop=True)
clip('ss_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SW_LOW), k(0.79, SW_LOW)],
     [sh(0, RS_SIDE), sh(0.79, RS_SIDE)], lean=[(0, 4)], loop=True)
clip('ss_draw', [('Idle_02', 0.0, 1.10, 1.0)], 1.10,
     [k(0.0, SW_HIP_REST), k(0.32, SW_HIP_REST), k(0.36, SW_HIP_REST),
      k(0.60, ((0.05, -0.25, 0.28), (0.45, 0.55, 0.70))), k(0.90, SW_GUARD), k(1.10, SW_GUARD)],
     [sh(0, RS_SIDE), sh(0.5, RS_SIDE), sh(0.95, RS_GUARD), sh(1.10, RS_GUARD)],
     wr=[(0.0, 0.0), (0.05, 0.0), (0.32, 1.0)], events=[('grab', 0.34)], edge='keyed0', edge_lock=[(0.0, 0.38)])
clip('ss_sheathe', [('Idle_02', 0.0, 1.10, 1.0)], 1.10,
     [k(0.0, SW_GUARD), k(0.15, SW_GUARD), k(0.45, ((0.05, -0.25, 0.28), (0.45, 0.55, 0.70))),
      k(0.74, SW_HIP_REST), k(1.10, SW_HIP_REST)],
     [sh(0, RS_GUARD), sh(0.4, RS_GUARD), sh(0.9, RS_SIDE), sh(1.10, RS_SIDE)],
     wr=[(0.0, 1.0), (0.78, 1.0), (1.05, 0.0)], events=[('release', 0.76)], edge='keyed0', edge_lock=[(0.72, 1.10)])
clip('ss_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38,
     [k(0, SW_GUARD), k(0.35, ((0.28, -0.32, 0.18), (0.6, 0.4, 0.7))), k(1.1, SW_GUARD), k(1.38, SW_GUARD)],
     [sh(0, RS_GUARD), sh(0.35, ((-0.10, -0.12, 0.30), (0, 1, 0.1), (0.4, 0, 0.9))), sh(1.1, RS_GUARD), sh(1.38, RS_GUARD)])
clip('ss_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17,
     [k(0, SW_GUARD), k(0.2, ((0.20, -0.42, 0.26), (0.05, 0.45, 0.89))), k(1.17, SW_GUARD)],
     [sh(0, RS_GUARD), sh(0.2, ((-0.16, -0.28, 0.34), (0, 1, 0.2), (0.2, -0.1, 1))), sh(1.17, RS_GUARD)])
clip('ss_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67,
     [k(0, SW_GUARD), k(0.3, ((0.22, -0.55, 0.22), (0.2, -0.1, 0.97))), k(1.5, SW_GUARD), k(1.67, SW_GUARD)],
     [sh(0, RS_GUARD), sh(0.3, ((-0.20, -0.42, 0.28), (0, 1, 0.3), (0.3, -0.3, 0.9))), sh(1.5, RS_GUARD), sh(1.67, RS_GUARD)],
     lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('ss_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92,
     [k(0, SW_GUARD), k(0.4, ((0.24, -0.62, 0.20), (0.2, -0.6, 0.77))), k(1.75, SW_GUARD), k(1.92, SW_GUARD)],
     [sh(0, RS_GUARD), sh(0.4, RS_SIDE), sh(1.75, RS_GUARD), sh(1.92, RS_GUARD)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], twist=[(0, 0), (0.4, -10), (1.0, 6), (1.6, 0)])
clip('ss_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17,
     [k(0, SW_GUARD), k(0.4, ((0.20, -0.40, 0.25), (0.2, 0.3, 0.93))), k(0.7, ((0.26, -0.40, 0.10), (0.3, 0.2, -0.93))),
      k(2.17, ((0.26, -0.40, 0.10), (0.3, 0.2, -0.93)))],
     [sh(0, RS_GUARD), sh(0.6, RS_SIDE), sh(2.17, RS_SIDE)],
     wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.9, 1.0), (1.3, 0.0)], events=[('sword_drop', 0.58)])

# --- Sword and buckler (I.33): low, a little side-on, the buckler guarding the sword hand ---
def bk_near(t, grip, dx=-0.13, dy=0.04, dz=0.06):
    """The buckler held just inside the sword hand."""
    g = grip
    return s(t, (g[0] + dx, g[1] + dy, g[2] + dz), (0.2, 1.0, 0.1), (0.25, 0.05, 1.0))
clip('ss_buck_idle', STANCE_BUCK, 3.0,
     [k(0, SW_BUCK_FIRST), k(1.5, ((-0.02, -0.31, 0.26), (-0.52, -0.21, -0.83))), k(3.0, SW_BUCK_FIRST)],
     [s(0, (-0.08, -0.22, 0.34)), s(3.0, (-0.08, -0.22, 0.34))],
     lean=[(0, 4), (1.5, 6), (3.0, 4)], loop=True, guard='first', **BUCK_REF)
clip('ss_buck_cut', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.30,
     [k(0, SW_BUCK_FIRST), k(0.22, ((-0.06, -0.08, 0.30), (-0.55, 0.55, -0.40))),
      k(0.40, ((0.05, -0.12, 0.50), (0.20, -0.08, 0.98))), k(0.56, ((0.24, -0.30, 0.36), (0.80, -0.40, 0.30))),
      k(1.0, SW_BUCK_FIRST), k(1.30, SW_BUCK_FIRST)],
     [s(0, (-0.08, -0.22, 0.34)), bk_near(0.22, (-0.06, -0.08, 0.30)), bk_near(0.40, (0.05, -0.12, 0.50)),
      bk_near(0.56, (0.10, -0.25, 0.40)), s(1.0, (-0.08, -0.22, 0.34)), s(1.30, (-0.08, -0.22, 0.34))],
     events=hits((0.34, 0.50)) + trail(0.28, 0.58) + [('cancel_open', 0.70)], follow=0.4, **BUCK_REF)
clip('ss_buck_bind', [('Sword_Parry_Backward', 0.0, 1.29, 1.0)], 1.00,
     [k(0, SW_BUCK_FIRST), k(0.16, ((0.04, -0.02, 0.44), (-0.30, 0.80, 0.52))), k(0.55, ((0.04, -0.03, 0.43), (-0.30, 0.80, 0.52))),
      k(1.0, SW_BUCK_FIRST)],
     [s(0, (-0.08, -0.22, 0.34)), bk_near(0.16, (0.04, -0.02, 0.44)), bk_near(0.55, (0.04, -0.03, 0.43)), s(1.0, (-0.08, -0.22, 0.34))],
     events=[('parry_open', 0.04), ('parry_close', 0.50)], **BUCK_REF)
clip('ss_buck_shield_strike', [('Sword_Parry_Backward', 0.0, 0.5, 1.0), ('Right_Hand_Sword_Slash', 0.4, 1.1, 1.0)], 1.60,
     [k(0, ((0.04, -0.02, 0.44), (-0.30, 0.80, 0.52))), k(0.30, ((0.10, 0.10, 0.30), (0.10, 0.85, -0.50))),
      k(0.62, ((0.10, 0.12, 0.28), (0.15, 0.85, -0.50))), k(0.80, ((0.02, -0.12, 0.52), (0.10, -0.30, 0.95))),
      k(0.96, ((0.20, -0.36, 0.36), (0.60, -0.70, 0.40))), k(1.40, SW_BUCK_FIRST), k(1.60, SW_BUCK_FIRST)],
     [bk_near(0, (0.04, -0.02, 0.44)), s(0.30, (-0.04, -0.10, 0.62), (0.1, 1, 0.1), (0.1, 0.1, 1)),
      s(0.62, (-0.04, -0.10, 0.62), (0.1, 1, 0.1), (0.1, 0.1, 1)), s(0.96, (-0.10, -0.20, 0.42)),
      s(1.40, (-0.08, -0.22, 0.34)), s(1.60, (-0.08, -0.22, 0.34))],
     events=[('grab', 0.30)] + hits((0.74, 0.90)) + trail(0.68, 0.98) + [('cancel_open', 1.10)], follow=0.5, **BUCK_REF)
clip('ss_buck_thrust', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.2)], 1.10,
     [k(0, SW_BUCK_FIRST), k(0.20, ((0.10, -0.30, 0.14), (0.0, 0.05, 1.0))), k(0.38, ((0.02, -0.26, 0.66), (0.0, 0.06, 1.0))),
      k(0.50, ((0.02, -0.27, 0.64), (0.0, 0.06, 1.0))), k(0.85, SW_BUCK_FIRST), k(1.10, SW_BUCK_FIRST)],
     [s(0, (-0.08, -0.22, 0.34)), s(0.38, (-0.04, -0.10, 0.52)), s(0.50, (-0.04, -0.10, 0.52)), s(1.10, (-0.08, -0.22, 0.34))],
     lean=[(0, 4), (0.38, 14), (0.85, 4)], events=hits((0.32, 0.46)) + [('cancel_open', 0.62)], follow=0.2, **BUCK_REF)

# --- Shield wall (gladius and scutum): crouched behind the shield, the sword at the hip ---
clip('ss_wall_idle', STANCE_WALL, 3.0, [k(0, SW_WALL_HIP), k(3.0, SW_WALL_HIP)],
     [sh(0, SC_GUARD), sh(1.5, ((-0.08, -0.39, 0.41), (0, 1, 0.05), (0.05, 0, 1))), sh(3.0, SC_GUARD)],
     lean=[(0, 14), (1.5, 16), (3.0, 14)], loop=True, events=[('block_open', 0.0)], **WALL_REF)
clip('ss_wall_stab', STANCE_WALL, 1.10,
     [k(0, SW_WALL_HIP), k(0.18, ((0.30, -0.47, -0.02), (0.0, 0.08, 1.0))), k(0.36, ((0.16, -0.40, 0.72), (-0.05, 0.06, 1.0))),
      k(0.48, ((0.16, -0.41, 0.70), (-0.05, 0.06, 1.0))), k(0.85, SW_WALL_HIP), k(1.10, SW_WALL_HIP)],
     [sh(0, SC_GUARD), sh(1.10, SC_GUARD)], lean=[(0, 14), (0.36, 20), (0.85, 14)],
     events=[('block_open', 0.0)] + hits((0.30, 0.46)) + [('cancel_open', 0.62)], **WALL_REF)
clip('ss_wall_boss_punch', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.25,
     [k(0, SW_WALL_HIP), k(1.25, SW_WALL_HIP)],
     [sh(0, SC_GUARD), sh(0.25, ((-0.08, -0.36, 0.30), (0, 1, 0.05), (0.05, 0, 1))),
      sh(0.45, ((-0.04, -0.32, 0.72), (0, 1, 0.05), (0.05, 0, 1))), sh(0.62, ((-0.04, -0.32, 0.70), (0, 1, 0.05), (0.05, 0, 1))),
      sh(1.0, SC_GUARD), sh(1.25, SC_GUARD)],
     lean=[(0, 14), (0.45, 22), (1.0, 14)], twist=[(0, 0), (0.25, -10), (0.5, 8), (1.0, 0)],
     events=hits((0.40, 0.56)) + [('knockback', 0.48), ('block_open', 0.0), ('cancel_open', 0.80)], follow=0.2, **WALL_REF)
clip('ss_wall_brace', STANCE_WALL, 1.60, [k(0, SW_WALL_HIP), k(1.60, SW_WALL_HIP)],
     [sh(0, SC_GUARD), sh(0.3, ((-0.06, -0.42, 0.34), (0, 1, 0.1), (0.05, 0.1, 1))), sh(1.60, ((-0.06, -0.42, 0.34), (0, 1, 0.1), (0.05, 0.1, 1)))],
     lean=[(0, 14), (0.3, 24), (1.6, 24)], loop=True,
     events=[('block_open', 0.0), ('armor_open', 0.0)], **WALL_REF)
clip('ss_wall_advance', [('Casual_Walk', 0.0, 1.40, 0.8)], 1.75, [k(0, SW_WALL_HIP), k(1.75, SW_WALL_HIP)],
     [sh(0, SC_GUARD), sh(1.75, SC_GUARD)], lean=[(0, 16)], loop=True, travel='walk', root=True,
     events=[('block_open', 0.0)])

# --- Round shield (Viking age): shield out front, the sword raised behind it ---
clip('ss_round_idle', [('Idle_02', 0.0, 1.83, 0.5)], 3.66,
     [k(0, SW_ROUND_HIGH), k(1.83, ((0.22, 0.05, 0.09), (0.22, 0.69, -0.66))), k(3.66, SW_ROUND_HIGH)],
     [sh(0, RS_GUARD), sh(3.66, RS_GUARD)], loop=True)
ROUND_CUT = [k(0.0, SW_ROUND_HIGH), k(0.22, ((0.20, 0.20, 0.02), (0.15, 0.85, -0.50))),
             k(0.40, ((0.08, 0.06, 0.48), (0.0, 0.40, 0.92))), k(0.50, ((0.02, -0.10, 0.56), (-0.05, -0.30, 0.95))),
             k(0.66, ((0.02, -0.38, 0.42), (-0.05, -0.90, 0.40))), k(1.05, SW_ROUND_HIGH)]
clip('ss_round_cut', [('Idle_02', 0.0, 1.83, 1.0)], 1.25, ROUND_CUT + [k(1.25, SW_ROUND_HIGH)],
     [sh(0, RS_GUARD), sh(0.45, ((-0.16, -0.28, 0.42), (0, 1, 0.15), (0.15, 0, 1))), sh(1.25, RS_GUARD)],
     twist=[(0, 10), (0.22, 18), (0.5, -8), (1.0, 0)], lean=[(0, 0), (0.5, 10), (1.0, 0)],
     events=hits((0.44, 0.60)) + trail(0.36, 0.68) + [('cancel_open', 0.80)])
RIM = ((-0.02, 0.05, 0.66), (0.0, 1.0, 0.1), (-1.0, 0.0, 0.2))
clip('ss_round_rim_strike', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.20,
     [k(0, SW_ROUND_HIGH), k(1.20, SW_ROUND_HIGH)],
     [sh(0, RS_GUARD), sh(0.25, ((-0.24, -0.10, 0.30), (0, 1, 0.2), (-0.6, 0, 0.8))), sh(0.45, RIM), sh(0.58, RIM),
      sh(0.95, RS_GUARD), sh(1.20, RS_GUARD)],
     twist=[(0, 0), (0.25, -16), (0.45, 12), (0.95, 0)],
     events=hits((0.40, 0.54)) + [('knockback', 0.46), ('cancel_open', 0.75)], follow=0.3)
clip('ss_round_hook_pull', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.60,
     [k(0, SW_ROUND_HIGH), k(0.62, SW_ROUND_HIGH), k(0.86, ((0.08, 0.06, 0.48), (0.0, 0.40, 0.92))),
      k(0.96, ((0.02, -0.10, 0.56), (-0.05, -0.30, 0.95))), k(1.12, ((0.02, -0.38, 0.42), (-0.05, -0.90, 0.40))),
      k(1.60, SW_ROUND_HIGH)],
     [sh(0, RS_GUARD), sh(0.25, ((0.00, -0.12, 0.62), (0, 1, 0.1), (0.1, 0, 1))),
      sh(0.55, ((-0.36, -0.22, 0.26), (0, 1, 0.2), (-0.7, 0, 0.7))), sh(1.0, ((-0.20, -0.25, 0.36), (0, 1, 0.15), (0.0, 0, 1))),
      sh(1.60, RS_GUARD)],
     events=[('grab', 0.30)] + hits((0.90, 1.06)) + trail(0.82, 1.14) + [('cancel_open', 1.25)])
clip('ss_round_combo', [('Idle_02', 0.0, 1.83, 1.0), ('Idle_02', 0.0, 1.83, 1.0)], 2.60,
     ROUND_CUT[:-1] + [k(0.80, ((0.05, -0.20, 0.40), (0.0, 0.5, 0.86)))] +
     [k(1.20, ((0.06, -0.22, 0.38), (0.0, 0.5, 0.86))), k(1.45, ((0.20, 0.18, 0.04), (0.15, 0.85, -0.50))),
      k(1.62, ((0.02, -0.10, 0.56), (-0.05, -0.30, 0.95))), k(1.78, ((0.02, -0.38, 0.42), (-0.05, -0.90, 0.40))),
      k(2.30, SW_ROUND_HIGH), k(2.60, SW_ROUND_HIGH)],
     [sh(0, RS_GUARD), sh(0.5, RS_GUARD), sh(0.85, ((-0.24, -0.10, 0.30), (0, 1, 0.2), (-0.6, 0, 0.8))), sh(1.05, RIM), sh(1.15, RIM),
      sh(1.45, RS_GUARD), sh(2.60, RS_GUARD)],
     twist=[(0, 10), (0.5, -8), (0.85, -14), (1.05, 12), (1.45, 16), (1.65, -6), (2.3, 0)],
     events=hits((0.44, 0.58), (1.00, 1.12), (1.56, 1.72)) + [('knockback', 1.05)] + trail(0.36, 1.80) + [('cancel_open', 2.0)])

# --- The shield alone (a defender: Rook) ---
clip('ss_shield_raise', [('Idle_02', 0.0, 1.83, 0.5)], 3.66, [k(0, SW_LOW), k(3.66, SW_LOW)],
     [sh(0, ((-0.10, -0.08, 0.40), (0, 1, 0.1), (0.1, 0, 1))), sh(3.66, ((-0.10, -0.08, 0.40), (0, 1, 0.1), (0.1, 0, 1)))],
     loop=True, events=[('block_open', 0.0)])
clip('ss_shield_cover_ally', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, SW_LOW), k(1.38, SW_LOW)],
     [sh(0, RS_GUARD), sh(0.4, ((0.10, -0.12, 0.40), (0, 1, 0.1), (0.4, 0, 0.9))), sh(1.38, RS_GUARD)],
     events=[('block_open', 0.2), ('block_close', 1.2)], root=True)
clip('ss_shield_bash', [('Thrust_Slash', 0.2, 1.6, 1.0)], 1.60, [k(0, SW_LOW), k(1.60, SW_LOW)],
     [sh(0, RS_GUARD), sh(0.35, ((-0.06, -0.14, 0.30), (0, 1, 0.1), (0.05, 0, 1))),
      sh(0.62, ((-0.02, -0.12, 0.70), (0, 1, 0.1), (0.05, 0, 1))), sh(0.9, ((-0.02, -0.12, 0.68), (0, 1, 0.1), (0.05, 0, 1))),
      sh(1.4, RS_GUARD), sh(1.60, RS_GUARD)],
     lean=[(0, 0), (0.6, 18), (1.2, 0)], follow=0.2, root=True,
     events=hits((0.55, 0.72)) + [('knockback', 0.62), ('armor_open', 0.2), ('armor_close', 0.9), ('cancel_open', 1.1)])
clip('ss_shield_hold_ward', [('Casual_Walk', 1.4, 1.4, -0.5)], 2.80, [k(0, SW_LOW), k(2.80, SW_LOW)],
     [sh(0, ((-0.10, -0.08, 0.40), (0, 1, 0.1), (0.1, 0, 1))), sh(2.80, ((-0.10, -0.08, 0.40), (0, 1, 0.1), (0.1, 0, 1)))],
     lean=[(0, 12)], travel='walk-back', root=True,
     events=[('block_open', 0.0), ('armor_open', 0.0), ('cast', 0.4)])

# Twists and leans keep their sign (29 Nov 2026; see build()).
for c in CLIPS: c['signed'] = True

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('ss_',), sheath=('HipSheathL', 'Hips', 'ss_draw', SW_HIP_REST))
