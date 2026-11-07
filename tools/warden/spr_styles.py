"""The spear (docs/weapon_styles/03_SPEAR.md): qiang, Fiore's spear plays, and
spear and shield, plus the throw, the vault and the shared clips. spear.glb
(pole_convention.py): the rear (right) hand's grip at the origin 35 cm up from
the butt, +Y to the head. The front (left) hand rides the shaft at `gap`
(negative: toward the head), keyed, so a thrust slides the shaft through it.
Spear and shield: the spear overhand in the right hand, the shield on the left.

Usage: python spr_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets SpearBack).
"""
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 1.62, 1.85      # the head

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))
def s(t, pos, bar=(0.0, 1.0, 0.15), face=(0.15, 0.0, 1.0)):
    return (t, pos, bar, face)

FWD_EYES = (-0.12, 0.16, 0.98)
QI_IDLE = ((0.20, -0.42, -0.10), FWD_EYES)
QI_OUT = ((0.04, -0.32, 0.45), (-0.06, 0.10, 0.99))
HIGH = ((0.18, 0.24, -0.06), (-0.05, -0.36, 0.93))
LOW = ((0.15, -0.08, -0.06), (-0.05, -0.56, 0.83))
SHOULDER = ((0.15, -0.22, 0.25), (0.16, 0.55, -0.82))
UPRIGHT = ((0.26, -0.48, 0.16), (0.02, 1.0, 0.06))
BACK = ((0.18, 0.20, -0.14), (-0.30, -0.90, -0.30), (0.0, 0.3, -1.0))
OVERHAND = ((0.22, 0.10, 0.10), (0.0, -0.15, 0.99))
SH_GUARD = ((-0.12, -0.25, 0.40), (0.0, 1.0, 0.15), (0.15, 0.0, 1.0))
GAP = -0.45          # the front hand on the shaft
IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')

# --- Shared ---
clip('spr_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, UPRIGHT), k(9.17, UPRIGHT)], wl=[(0, 0.0)], loop=True)
clip('spr_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SHOULDER), k(4.12, SHOULDER)], wl=[(0, 0.0)], loop=True)
clip('spr_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SHOULDER), k(0.79, SHOULDER)], wl=[(0, 0.0)], lean=[(0, 4)], loop=True)
clip('spr_draw', IDLE, 1.30, [k(0, BACK), k(0.36, BACK), k(0.42, BACK), k(0.70, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                              k(1.05, QI_IDLE), k(1.30, QI_IDLE)],
     gap=[(0, GAP)], wr=[(0, 0.0), (0.06, 0.0), (0.36, 1.0)], wl=[(0, 0.0), (0.85, 0.0), (1.10, 1.0)],
     events=[('grab', 0.40)], edge='keyed0', edge_lock=[(0.0, 0.46)])
clip('spr_sheathe', IDLE, 1.30, [k(0, QI_IDLE), k(0.20, QI_IDLE), k(0.55, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                                 k(0.88, BACK), k(1.30, BACK)],
     gap=[(0, GAP)], wr=[(0, 1.0), (0.92, 1.0), (1.24, 0.0)], wl=[(0, 1.0), (0.16, 1.0), (0.40, 0.0)],
     events=[('release', 0.90)], edge='keyed0', edge_lock=[(0.84, 1.30)])
clip('spr_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, QI_IDLE), k(0.4, ((0.22, -0.30, 0.0), (0.4, 0.3, 0.86))), k(1.38, QI_IDLE)], gap=[(0, GAP)])
clip('spr_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, QI_IDLE), k(0.2, ((0.18, -0.48, -0.12), (-0.2, 0.05, 0.98))), k(1.17, QI_IDLE)], gap=[(0, GAP)])
clip('spr_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, QI_IDLE), k(0.3, ((0.18, -0.55, -0.15), (-0.2, -0.3, 0.93))), k(1.67, QI_IDLE)],
     gap=[(0, GAP)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('spr_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, QI_IDLE), k(0.4, ((0.20, -0.60, -0.10), (-0.2, -0.6, 0.77))), k(1.92, QI_IDLE)],
     gap=[(0, GAP)], lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)])
clip('spr_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, QI_IDLE), k(0.5, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86))), k(2.17, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86)))],
     gap=[(0, GAP)], wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.40, 1.0), (0.60, 0.0)], events=[('sword_drop', 0.58)])
clip('spr_throw', [('Casual_Walk', 0.0, 1.40, 1.0)], 1.40,
     [k(0, SHOULDER), k(0.40, ((0.28, 0.20, -0.30), (0.0, 0.15, 0.99))), k(0.80, ((0.30, 0.22, -0.36), (0.0, 0.20, 0.98))),
      k(1.00, ((0.18, 0.12, 0.42), (0.0, -0.05, 1.0))), k(1.40, ((0.20, -0.20, 0.20), (0.0, -0.4, 0.9)))],
     wl=[(0, 0.0)], twist=[(0, 0), (0.8, 30), (1.0, -10), (1.4, 0)], events=[('release', 0.96), ('cancel_open', 1.15)],
     root=True, travel='walk')
clip('spr_vault', [('Roll_Dodge_1', 0.0, 1.25, 1.0)], 1.25,
     [k(0, QI_IDLE), k(0.20, ((0.10, -0.20, 0.40), (0.0, -0.95, 0.30))), k(0.50, ((0.10, 0.30, 0.10), (0.0, -0.95, -0.20))),
      k(1.0, QI_IDLE), k(1.25, QI_IDLE)], gap=[(0, -0.30)], root=True)

# --- Qiang: low and long, the tip circling ---
clip('spr_qiang_idle', STANCE, 3.0, [k(0, QI_IDLE), k(1.5, ((0.20, -0.43, -0.09), (-0.14, 0.18, 0.97))), k(3.0, QI_IDLE)],
     gap=[(0, GAP)], lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True, **LONG)
clip('spr_qiang_thrust', STANCE, 1.10,
     [k(0, QI_IDLE), k(0.16, ((0.22, -0.43, -0.16), FWD_EYES)), k(0.38, QI_OUT), k(0.50, QI_OUT), k(0.90, QI_IDLE), k(1.10, QI_IDLE)],
     gap=[(0, GAP), (0.16, GAP), (0.38, -0.08), (0.50, -0.08), (0.90, GAP)], lean=[(0, 6), (0.38, 14), (0.9, 6)],
     events=hits((0.30, 0.48)) + [('cancel_open', 0.62)], **LONG)
clip('spr_qiang_lan_na_zha', STANCE, 1.30,
     [k(0, QI_IDLE), k(0.16, ((0.20, -0.42, -0.08), (0.16, 0.28, 0.95))), k(0.30, ((0.20, -0.42, -0.08), (-0.32, 0.10, 0.94))),
      k(0.44, ((0.20, -0.43, -0.10), (0.04, -0.04, 1.0))), k(0.60, QI_OUT), k(0.72, QI_OUT), k(1.10, QI_IDLE), k(1.30, QI_IDLE)],
     gap=[(0, GAP), (0.44, GAP), (0.60, -0.08), (0.72, -0.08), (1.10, GAP)], lean=[(0, 6), (0.6, 14), (1.1, 6)],
     events=[('parry_open', 0.06), ('parry_close', 0.42)] + hits((0.52, 0.70)) + [('cancel_open', 0.85)], **LONG)
clip('spr_qiang_sweep', [('Attack', 0.0, 0.05, 0.0), ('Heavy_Hammer_Swing', 0.0, 1.40, 1.0), ('Attack', 0.0, 1.0, 0.0)], 2.10,
     [k(0, QI_IDLE), k(0.45, ((0.25, -0.40, -0.05), (0.70, -0.25, 0.66))), k(0.95, ((0.10, -0.45, 0.20), (0.10, -0.40, 0.91))),
      k(1.20, ((-0.05, -0.45, 0.20), (-0.75, -0.35, 0.56))), k(1.80, QI_IDLE), k(2.10, QI_IDLE)],
     gap=[(0, GAP), (0.3, -0.30), (1.6, -0.30), (1.9, GAP)], events=hits((0.85, 1.25)) + trail(0.75, 1.30) + [('knockback', 1.05), ('cancel_open', 1.55)],
     root=True, xfade=0.35, **LONG)
clip('spr_qiang_spin', [('Axe_Spin_Attack', 0.0, 2.5, 1.0)], 2.40,
     [k(0, QI_IDLE), k(0.40, ((0.20, -0.30, 0.05), (0.85, 0.05, 0.50))), k(0.80, ((0.05, -0.30, 0.20), (0.0, 0.05, 1.0))),
      k(1.20, ((-0.05, -0.30, 0.10), (-0.85, 0.05, 0.50))), k(1.90, QI_IDLE), k(2.40, QI_IDLE)],
     gap=[(0, -0.30)], events=hits((0.45, 1.30)) + trail(0.40, 1.35) + [('cancel_open', 1.70)], root=True)

# --- Fiore: clean guards, cover and thrust ---
clip('spr_fior_idle_high', IDLE, 1.83, [k(0, HIGH), k(1.83, HIGH)], gap=[(0, -0.60)], loop=True)
clip('spr_fior_idle_low', IDLE, 1.83, [k(0, LOW), k(1.83, LOW)], gap=[(0, -0.60)], loop=True, guard='low')
clip('spr_fior_cover_thrust', [('Sword_Parry_Backward', 0.0, 0.6, 1.0), ('Right_Hand_Sword_Slash', 0.45, 1.0, 1.0)], 1.50,
     [k(0, LOW), k(0.16, ((0.16, -0.06, 0.0), (-0.45, -0.20, 0.87))), k(0.40, ((0.16, -0.06, 0.0), (-0.40, -0.18, 0.90))),
      k(0.70, ((0.04, -0.12, 0.48), (-0.05, -0.15, 0.99))), k(0.84, ((0.04, -0.12, 0.47), (-0.05, -0.15, 0.99))),
      k(1.25, LOW), k(1.50, LOW)],
     gap=[(0, -0.60), (0.40, -0.60), (0.70, -0.15), (0.84, -0.15), (1.25, -0.60)], follow=0.4,
     events=[('parry_open', 0.04), ('parry_close', 0.40)] + hits((0.62, 0.80)) + [('cancel_open', 1.0)], guard='low')
clip('spr_fior_overhead_thrust', IDLE, 1.20,
     [k(0, HIGH), k(0.20, ((0.20, 0.28, -0.12), (-0.05, -0.36, 0.93))), k(0.42, ((0.06, 0.12, 0.42), (0.0, -0.45, 0.89))),
      k(0.54, ((0.06, 0.11, 0.41), (0.0, -0.45, 0.89))), k(0.95, HIGH), k(1.20, HIGH)],
     gap=[(0, -0.60), (0.20, -0.60), (0.42, -0.20), (0.54, -0.20), (0.95, -0.60)], lean=[(0, 0), (0.42, 12), (0.95, 0)],
     events=hits((0.34, 0.52)) + [('cancel_open', 0.68)], guard='high')
clip('spr_fior_butt_strike', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.30,
     [k(0, HIGH), k(0.25, ((0.10, -0.10, 0.10), (0.20, 0.30, -0.93))), k(0.45, ((0.04, -0.12, 0.38), (0.10, 0.30, -0.95))),
      k(0.60, ((0.04, -0.12, 0.37), (0.10, 0.30, -0.95))), k(1.05, HIGH), k(1.30, HIGH)],
     gap=[(0, -0.60), (0.25, -0.40)], follow=0.3, events=hits((0.38, 0.56)) + [('knockback', 0.45), ('cancel_open', 0.80)], guard='high')

# --- Spear and shield: close, behind the shield, the spear overhand ---
clip('spr_shld_idle', STANCE, 3.0, [k(0, OVERHAND), k(3.0, OVERHAND)], left=[s(0, *SH_GUARD), s(3.0, *SH_GUARD)],
     lean=[(0, 10), (1.5, 12), (3.0, 10)], loop=True, events=[('block_open', 0.0)], **LONG)
clip('spr_shld_overhand_stab', STANCE, 1.00,
     [k(0, OVERHAND), k(0.15, ((0.24, 0.14, -0.04), (0.0, -0.15, 0.99))), k(0.34, ((0.12, 0.02, 0.62), (0.0, -0.30, 0.95))),
      k(0.46, ((0.12, 0.02, 0.61), (0.0, -0.30, 0.95))), k(0.80, OVERHAND), k(1.0, OVERHAND)],
     left=[s(0, *SH_GUARD), s(1.0, *SH_GUARD)], lean=[(0, 10), (0.34, 18), (0.8, 10)],
     events=[('block_open', 0.0)] + hits((0.28, 0.44)) + [('cancel_open', 0.58)], **LONG)
clip('spr_shld_hook_stab', STANCE, 1.40,
     [k(0, OVERHAND), k(0.40, ((0.22, -0.32, 0.08), (0.0, 0.10, 0.99))), k(0.70, ((0.08, -0.28, 0.60), (0.0, 0.12, 0.99))),
      k(0.82, ((0.08, -0.28, 0.59), (0.0, 0.12, 0.99))), k(1.20, OVERHAND), k(1.40, OVERHAND)],
     left=[s(0, *SH_GUARD), s(0.25, (0.00, -0.15, 0.62)), s(0.50, (-0.36, -0.22, 0.26), (0, 1, 0.2), (-0.7, 0, 0.7)),
           s(1.0, *SH_GUARD), s(1.40, *SH_GUARD)],
     lean=[(0, 10), (0.7, 18), (1.2, 10)], events=[('grab', 0.28)] + hits((0.62, 0.80)) + [('cancel_open', 0.95)], **LONG)
clip('spr_shld_brace', STANCE, 1.60, [k(0, OVERHAND), k(0.35, ((0.22, -0.52, 0.12), (0.0, 0.55, 0.83))), k(1.60, ((0.22, -0.52, 0.12), (0.0, 0.55, 0.83)))],
     left=[s(0, *SH_GUARD), s(0.35, (-0.08, -0.35, 0.36)), s(1.60, (-0.08, -0.35, 0.36))],
     lean=[(0, 10), (0.35, 20), (1.6, 20)], loop=True,
     events=[('block_open', 0.0), ('armor_open', 0.0), ('hit_open', 0.35), ('hit_close', 1.55)], **LONG)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('spr_',), sheath=('SpearBack', 'Spine02', 'spr_draw', BACK))
