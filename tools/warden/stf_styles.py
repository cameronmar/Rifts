"""The staff (docs/weapon_styles/11_STAFF.md): quarterstaff, bojutsu and the
caster's staff, plus the shared clips. staff.glb (simple_props.py): 1.85 m,
the right hand's grip at the origin a third of the way up from the butt, +Y
toward the head (the cast point). The left hand rides the pole at `gap`
(negative: toward the head), as on the spear.

Usage: python stf_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets StaffBack).
"""
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.70, 1.20      # the upper end

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))

QS = ((0.18, -0.30, 0.00), (-0.12, 0.30, 0.95))          # the front end at the enemy's face
QS_HIGH = ((0.18, 0.22, -0.06), (0.0, 0.90, -0.42))
QS_DOWN = ((0.10, -0.12, 0.32), (0.0, -0.25, 0.97))
QS_OUT = ((0.05, -0.20, 0.50), (-0.06, 0.10, 0.99))
ACROSS = ((0.24, 0.06, 0.30), (-0.98, 0.15, 0.05), (0.0, 1.0, 0.0))
BO = ((0.20, -0.36, 0.06), (0.10, 0.85, 0.50))
CAST = ((0.28, -0.24, 0.12), (0.0, 1.0, 0.06))            # planted beside the caster
POINT = ((0.20, 0.00, 0.30), (0.0, 0.20, 0.98))
RAISED = ((0.14, 0.30, 0.16), (-0.20, 1.0, 0.10))
UPRIGHT = ((0.26, -0.48, 0.16), (0.02, 1.0, 0.06))
SHOULDER = ((0.15, -0.22, 0.25), (0.16, 0.55, -0.82))
BACK = ((0.18, 0.20, -0.14), (-0.30, -0.90, -0.30), (0.0, 0.3, -1.0))
GAP = -0.42            # the hands apart on the pole (a third of it is 0.6 m: out of reach in most poses)
IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')

# --- Shared ---
clip('stf_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, UPRIGHT), k(9.17, UPRIGHT)], wl=[(0, 0.0)], loop=True)
clip('stf_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SHOULDER), k(4.12, SHOULDER)], wl=[(0, 0.0)], loop=True)
clip('stf_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SHOULDER), k(0.79, SHOULDER)], wl=[(0, 0.0)], lean=[(0, 4)], loop=True)
clip('stf_draw', IDLE, 1.30, [k(0, BACK), k(0.36, BACK), k(0.42, BACK), k(0.70, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                              k(1.05, QS), k(1.30, QS)],
     gap=[(0, GAP)], wr=[(0, 0.0), (0.06, 0.0), (0.36, 1.0)], wl=[(0, 0.0), (0.85, 0.0), (1.10, 1.0)],
     events=[('grab', 0.40)], edge='keyed0', edge_lock=[(0.0, 0.46)])
clip('stf_sheathe', IDLE, 1.30, [k(0, QS), k(0.20, QS), k(0.55, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                                 k(0.88, BACK), k(1.30, BACK)],
     gap=[(0, GAP)], wr=[(0, 1.0), (0.92, 1.0), (1.24, 0.0)], wl=[(0, 1.0), (0.16, 1.0), (0.40, 0.0)],
     events=[('release', 0.90)], edge='keyed0', edge_lock=[(0.84, 1.30)])
clip('stf_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, QS), k(0.4, ((0.22, -0.30, 0.0), (0.4, 0.3, 0.86))), k(1.38, QS)], gap=[(0, GAP)])
clip('stf_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, QS), k(0.2, ((0.18, -0.48, -0.12), (-0.2, 0.05, 0.98))), k(1.17, QS)], gap=[(0, GAP)])
clip('stf_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, QS), k(0.3, ((0.18, -0.55, -0.15), (-0.2, -0.3, 0.93))), k(1.67, QS)],
     gap=[(0, GAP)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('stf_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, QS), k(0.4, ((0.20, -0.60, -0.10), (-0.2, -0.6, 0.77))), k(1.92, QS)],
     gap=[(0, GAP)], lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], wl=[(0, 1.0), (0.25, 0.0), (1.5, 0.0), (1.92, 1.0)])
clip('stf_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, QS), k(0.5, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86))), k(2.17, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86)))],
     gap=[(0, GAP)], wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.40, 1.0), (0.60, 0.0)], events=[('sword_drop', 0.58)])

# --- Quarterstaff (George Silver): hard blows with either end, long reach ---
clip('stf_qs_idle', IDLE, 1.83, [k(0, QS), k(0.9, ((0.18, -0.31, 0.01), (-0.10, 0.32, 0.94))), k(1.83, QS)], gap=[(0, GAP)], loop=True)
clip('stf_qs_overhead', IDLE, 1.20, [k(0, QS), k(0.30, QS_HIGH), k(0.52, QS_DOWN), k(0.62, QS_DOWN), k(1.0, QS), k(1.2, QS)],
     gap=[(0, GAP)], lean=[(0, 0), (0.3, -4), (0.55, 12), (1.0, 0)], events=hits((0.42, 0.60)) + trail(0.36, 0.62) + [('cancel_open', 0.78)])
clip('stf_qs_thrust', STANCE, 1.10, [k(0, QS), k(0.18, ((0.22, -0.32, -0.12), (-0.12, 0.25, 0.96))), k(0.40, QS_OUT), k(0.52, QS_OUT), k(0.9, QS), k(1.1, QS)],
     gap=[(0, GAP), (0.18, GAP), (0.40, -0.20), (0.52, -0.20), (0.9, GAP)], lean=[(0, 4), (0.4, 14), (0.9, 4)],
     events=hits((0.32, 0.50)) + [('knockback', 0.40), ('cancel_open', 0.66)], **LONG)
# The rear end comes round: the butt strikes from the other side.
clip('stf_qs_back_end', IDLE, 1.20, [k(0, QS), k(0.28, ((0.20, -0.10, 0.10), (-0.60, 0.70, 0.40))), k(0.52, ((0.02, -0.15, 0.30), (0.70, 0.40, -0.60))),
                                     k(0.62, ((0.0, -0.15, 0.30), (0.75, 0.35, -0.55))), k(1.0, QS), k(1.2, QS)],
     gap=[(0, GAP), (0.28, -0.32), (0.62, -0.32), (1.0, GAP)], twist=[(0, 0), (0.28, 20), (0.55, -26), (1.0, 0)], events=hits((0.42, 0.62)) + trail(0.36, 0.64) + [('cancel_open', 0.80)])
clip('stf_qs_block', IDLE, 1.00, [k(0, QS), k(0.18, ACROSS), k(0.75, ACROSS), k(1.0, QS)], gap=[(0, GAP), (0.18, -0.55), (0.75, -0.55), (1.0, GAP)],
     events=[('block_open', 0.12), ('block_close', 0.80), ('cancel_open', 0.80)], edge='keyed0')

# --- Bojutsu: spins, sweeps, both ends ---
clip('stf_bo_idle', STANCE, 3.0, [k(0, BO), k(1.5, ((0.20, -0.37, 0.07), (0.12, 0.84, 0.52))), k(3.0, BO)], gap=[(0, -0.35)],
     lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True, **LONG)
# The figure-eight: the pole turns in front of the body, held to keep going.
SPIN = [((0.10, -0.15, 0.30), (0.95, 0.25, 0.20)), ((0.05, -0.05, 0.32), (0.25, 0.95, 0.20)),
        ((0.00, -0.15, 0.30), (-0.95, 0.25, 0.20)), ((0.05, -0.25, 0.32), (-0.25, -0.95, 0.20))]
clip('stf_bo_spin', [('Idle_02', 0.0, 1.83, 1.525)], 1.20, [k(i * 0.3, SPIN[i % 4]) for i in range(5)],
     gap=[(0, -0.30)], loop=True, twist=[(0, 10), (0.6, -10), (1.2, 10)],
     events=[('parry_open', 0.0)] + hits((0.10, 0.50), (0.70, 1.10)) + trail(0.0, 1.2) + [('cancel_open', 0.0)])
clip('stf_bo_sweep', [('Attack', 0.0, 0.05, 0.0), ('GS_Sweep', 0.0, 1.37, 1.0), ('Attack', 0.0, 0.6, 0.0)], 1.80,
     [k(0, BO), k(0.40, ((0.25, -0.42, -0.05), (0.75, -0.40, 0.52))), k(0.80, ((0.10, -0.48, 0.22), (0.10, -0.50, 0.86))),
      k(1.05, ((-0.05, -0.46, 0.20), (-0.75, -0.40, 0.52))), k(1.50, BO), k(1.80, BO)],
     gap=[(0, -0.35), (0.3, -0.22), (1.4, -0.22), (1.6, -0.35)], events=hits((0.70, 1.10)) + trail(0.6, 1.15) + [('knockback', 0.85), ('cancel_open', 1.30)],
     root=True, xfade=0.3, **LONG)
clip('stf_bo_combo', STANCE, 1.80,
     [k(0, BO), k(0.20, ((0.22, 0.10, 0.10), (-0.40, 0.80, -0.40))), k(0.40, ((0.08, -0.15, 0.40), (0.30, -0.40, 0.86))),
      k(0.70, ((0.08, -0.10, 0.20), (0.80, 0.40, -0.45))), k(0.90, ((0.0, -0.20, 0.35), (-0.30, -0.45, 0.84))),
      k(1.15, ((0.20, -0.30, -0.05), (-0.10, 0.20, 0.97))), k(1.35, ((0.05, -0.22, 0.50), (-0.05, 0.10, 0.99))), k(1.8, BO)],
     gap=[(0, -0.25), (1.15, -0.25), (1.35, -0.12), (1.6, -0.25)], twist=[(0, 0), (0.4, 18), (0.9, -18), (1.4, 6), (1.8, 0)],
     events=hits((0.30, 0.44), (0.80, 0.94), (1.28, 1.42)) + trail(0.24, 1.0) + [('cancel_open', 1.55)], **LONG)
clip('stf_bo_vault', [('Roll_Dodge_1', 0.0, 1.25, 1.0)], 1.25,
     [k(0, BO), k(0.20, ((0.10, -0.20, 0.40), (0.0, -0.95, 0.30))), k(0.50, ((0.10, 0.30, 0.10), (0.0, -0.95, -0.20))),
      k(1.0, BO), k(1.25, BO)], gap=[(0, -0.30)], events=hits((0.62, 0.80)) + [('knockback', 0.66), ('cancel_open', 0.95)], root=True)

# --- The caster's staff: magic from its head; melee to make space ---
clip('stf_cast_idle', IDLE, 1.83, [k(0, CAST), k(1.83, CAST)], wl=[(0, 0.0)], loop=True)
clip('stf_cast_bolt', IDLE, 1.00, [k(0, CAST), k(0.22, ((0.22, 0.10, 0.14), (0.0, 0.70, 0.70))), k(0.38, POINT), k(0.62, POINT), k(1.0, CAST)],
     wl=[(0, 0.0)], lean=[(0, 0), (0.38, 6), (0.8, 0)], events=[('cast', 0.40), ('cancel_open', 0.66)])
clip('stf_cast_channel', IDLE, 1.80, [k(0, CAST), k(0.45, RAISED), k(1.05, RAISED), k(1.30, POINT), k(1.8, CAST)],
     gap=[(0, -0.30)], wl=[(0, 0.0), (0.2, 1.0), (1.35, 1.0), (1.6, 0.0)], lean=[(0, 0), (0.6, -6), (1.3, 8), (1.7, 0)],
     events=[('draw_full', 0.70), ('cast', 1.30), ('cancel_open', 1.50)])
clip('stf_cast_ground', IDLE, 1.40, [k(0, CAST), k(0.40, ((0.22, 0.06, 0.28), (0.0, 1.0, 0.05))), k(0.62, ((0.22, -0.42, 0.30), (0.0, 1.0, 0.05))),
                                     k(0.90, ((0.22, -0.42, 0.30), (0.0, 1.0, 0.05))), k(1.4, CAST)],
     gap=[(0, -0.30)], wl=[(0, 0.0), (0.2, 1.0), (1.0, 1.0), (1.3, 0.0)], lean=[(0, 0), (0.62, 10), (1.2, 0)],
     events=[('cast', 0.62), ('cancel_open', 1.05)])
clip('stf_cast_push', [('Attack', 0.0, 0.05, 0.0), ('GS_Sweep', 0.0, 1.37, 1.0)], 1.40,
     [k(0, CAST), k(0.30, ((0.25, -0.20, 0.0), (0.80, 0.30, 0.50))), k(0.70, ((0.0, -0.20, 0.35), (-0.70, 0.30, 0.65))), k(1.4, CAST)],
     gap=[(0, -0.30)], events=hits((0.45, 0.75)) + [('knockback', 0.55), ('cancel_open', 1.0)], xfade=0.3)

# Twists and leans keep their sign (29 Nov 2026; see build()).
for c in CLIPS: c['signed'] = True; c['slide'] = 0.24      # (the left hand may slide this far along the pole)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('stf_',), sheath=('StaffBack', 'Spine02', 'stf_draw', BACK))
