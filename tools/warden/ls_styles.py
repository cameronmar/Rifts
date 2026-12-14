"""The longsword (docs/weapon_styles/01_LONGSWORD.md): Liechtenauer's master
cuts, Fiore's guards and plays (the cross, the disarm, the throw), and the
armoured half-sword (a grip mode, like the zweihander's), plus the shared clips.
longsword.glb (weapon_convention.py): grip at the origin, blade +Y to 1.03 m,
guard 0.11-0.20 m, pommel at -0.18. Both hands on the handle (the left a hand
lower), or for the half-sword the left on the blade (gap -0.55).

Usage: python ls_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets LsHipL: the sword at rest on the left hip).
"""
import gs_styles as G
from gs_styles import k, hits, trail, path, mirror

G.GUARD_Y, G.TIP_Y = 0.20, 1.03
HALF = -0.40

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))

GUARD = ((0.04, -0.28, 0.36), (-0.10, 0.95, 0.70))            # a middle guard
VOM_TAG = ((0.16, 0.02, 0.18), (0.12, 0.95, -0.25))           # up by the right shoulder, point up
DONNA = ((0.16, 0.06, 0.10), (0.35, 0.55, -0.76))             # back over the right shoulder
FINESTRA = ((0.12, 0.12, 0.30), (-0.30, 0.10, 0.95))          # by the head, point at the face
BOAR = ((-0.10, -0.40, 0.28), (0.40, 0.20, 0.89))             # low by the left knee
HARN = ((0.12, -0.38, -0.04), (-0.12, 0.30, 0.95))             # half-sword: hilt at the hip, point at the face
LOW = ((0.24, -0.55, 0.10), (0.10, -0.30, 0.95))
HIP = ((-0.22, -0.52, 0.06), (0.22, -0.82, -0.52), (0.0, 0.5, -0.86))
IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')
# The wrath cut's path (Zornhau) and its mirror for the crosswise return.
ZORN = [((0.18, 0.18, 0.10), (0.45, 0.70, -0.55)), ((0.12, 0.08, 0.40), (0.40, 0.80, 0.45)),
        ((0.00, -0.14, 0.52), (-0.32, -0.20, 0.93)), ((-0.20, -0.38, 0.32), (-0.75, -0.55, 0.30))]

# --- Shared ---
clip('ls_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, LOW), k(9.17, LOW)], wl=[(0, 0.0)], loop=True)
clip('ls_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, LOW), k(4.12, LOW)], wl=[(0, 0.0)], loop=True)
clip('ls_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, LOW), k(0.79, LOW)], wl=[(0, 0.0)], lean=[(0, 4)], loop=True)
clip('ls_draw', IDLE, 1.10, [k(0, HIP), k(0.32, HIP), k(0.36, HIP), k(0.62, ((0.06, -0.20, 0.30), (0.45, 0.60, 0.66))), k(0.92, GUARD), k(1.10, GUARD)],
     wr=[(0, 0.0), (0.05, 0.0), (0.32, 1.0)], wl=[(0, 0.0), (0.75, 0.0), (0.95, 1.0)], events=[('grab', 0.34)], edge='keyed0', edge_lock=[(0, 0.38)])
clip('ls_sheathe', IDLE, 1.10, [k(0, GUARD), k(0.15, GUARD), k(0.46, ((0.06, -0.20, 0.30), (0.45, 0.60, 0.66))), k(0.74, HIP), k(1.10, HIP)],
     wr=[(0, 1.0), (0.78, 1.0), (1.05, 0.0)], wl=[(0, 1.0), (0.14, 1.0), (0.36, 0.0)], events=[('release', 0.76)], edge='keyed0', edge_lock=[(0.72, 1.10)])
clip('ls_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, GUARD), k(0.35, ((0.24, -0.28, 0.22), (0.75, 0.45, 0.48))), k(1.38, GUARD)])
clip('ls_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, GUARD), k(0.2, ((0.04, -0.38, 0.28), (-0.12, 0.70, 0.62))), k(1.17, GUARD)])
clip('ls_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, GUARD), k(0.3, ((0.06, -0.52, 0.24), (-0.28, 0.05, 0.95))), k(1.67, GUARD)],
     lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('ls_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, GUARD), k(0.35, ((0.10, -0.60, 0.26), (-0.32, -0.45, 0.83))), k(1.92, GUARD)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)])
clip('ls_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, GUARD), k(0.4, ((0.05, -0.36, 0.30), (-0.20, 0.55, 0.80))), k(2.17, ((0.10, -0.30, 0.10), (0.10, 0.40, -0.90)))],
     wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.40, 1.0), (0.60, 0.0)], events=[('sword_drop', 0.58)])

# --- Liechtenauer: strike first and keep it ---
clip('ls_lich_idle', IDLE, 1.83, [k(0, VOM_TAG), k(0.9, ((0.16, 0.03, 0.19), (0.13, 0.95, -0.24))), k(1.83, VOM_TAG)], loop=True)
clip('ls_lich_zornhau', IDLE, 1.10, [k(0, VOM_TAG)] + path(0.18, 0.56, ZORN) + [k(0.90, GUARD), k(1.10, VOM_TAG)],
     twist=[(0, 10), (0.18, 22), (0.42, 0), (0.56, -18), (1.0, 0)],
     events=hits((0.36, 0.50)) + trail(0.28, 0.58) + [('cancel_open', 0.60)], body=dict(step='Left', stride=0.30))
clip('ls_lich_zwerchhau', IDLE, 1.00,
     [k(0, VOM_TAG), k(0.16, ((0.20, 0.20, 0.10), (0.85, 0.30, -0.42))), k(0.34, ((0.06, 0.12, 0.48), (-0.10, 0.05, 0.99)), edge=(-1, 0, 0)),
      k(0.48, ((-0.18, 0.14, 0.34), (-0.88, 0.05, 0.46))), k(0.80, VOM_TAG), k(1.0, VOM_TAG)],
     twist=[(0, 10), (0.16, 26), (0.34, 0), (0.48, -20), (0.9, 0)],
     events=hits((0.28, 0.44)) + trail(0.22, 0.50) + [('cancel_open', 0.56)], body=dict(step='Left', stride=0.26, drop=0.09, hips=0.15))
clip('ls_lich_krumphau', IDLE, 1.00,
     [k(0, VOM_TAG), k(0.18, ((0.22, 0.10, 0.10), (0.30, 0.80, -0.50))), k(0.36, ((-0.10, -0.15, 0.48), (-0.70, -0.10, 0.70))),
      k(0.48, ((-0.16, -0.25, 0.40), (-0.80, -0.30, 0.52))), k(0.85, VOM_TAG), k(1.0, VOM_TAG)],
     twist=[(0, 10), (0.36, -14), (0.9, 0)], events=hits((0.30, 0.44)) + [('disarm', 0.40), ('cancel_open', 0.58)],
     body=dict(step='Right', stride=0.28, drop=0.08))
clip('ls_lich_schielhau', IDLE, 1.00,
     [k(0, VOM_TAG), k(0.18, ((0.16, 0.20, 0.10), (0.10, 0.90, -0.40))), k(0.36, ((0.12, 0.10, 0.46), (0.20, -0.10, 0.97)), edge=(0, 1, 0)),
      k(0.48, ((0.12, 0.08, 0.48), (0.18, -0.15, 0.97)), edge=(0, 1, 0)), k(0.85, VOM_TAG), k(1.0, VOM_TAG)],
     twist=[(0, 6), (0.18, 12), (0.36, -4), (0.8, 0)],
     events=hits((0.30, 0.46)) + [('cancel_open', 0.58)], body=dict(step='Left', stride=0.28, drop=0.08, hips=0.4))
clip('ls_lich_scheitelhau', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.20,
     [k(0, VOM_TAG), k(0.25, ((0.04, 0.30, 0.12), (0.0, 0.90, -0.40))), k(0.45, ((0.0, 0.0, 0.62), (0.0, 0.25, 0.97))),
      k(0.56, ((0.0, -0.18, 0.64), (0.0, -0.45, 0.89))), k(0.95, VOM_TAG), k(1.20, VOM_TAG)],
     lean=[(0, 0), (0.5, 12), (1.0, 0)], follow=0.3, events=hits((0.42, 0.58)) + trail(0.36, 0.62) + [('cancel_open', 0.72)])
clip('ls_lich_combo', IDLE, 2.00, [k(0, VOM_TAG)] + path(0.18, 0.56, ZORN) +
     [k(0.80, ((0.20, 0.20, 0.10), (0.85, 0.30, -0.42))), k(0.98, ((0.06, 0.12, 0.48), (-0.10, 0.05, 0.99)), edge=(-1, 0, 0)),
      k(1.12, ((-0.18, 0.14, 0.34), (-0.88, 0.05, 0.46))), k(1.36, ((0.10, -0.20, 0.20), (0.0, 0.10, 0.99))),
      k(1.50, ((0.04, -0.16, 0.62), (0.0, 0.08, 1.0))), k(1.80, GUARD), k(2.0, VOM_TAG)],
     twist=[(0, 10), (0.18, 22), (0.56, -18), (0.80, 26), (1.12, -20), (1.5, 6), (1.9, 0)],
     events=hits((0.36, 0.50), (0.92, 1.08), (1.44, 1.58)) + trail(0.28, 1.60) + [('cancel_open', 1.70)],
     body=dict(step='Left', stride=0.30, drop=0.10, shift=0.14))

# --- Fiore: guards, the cross, the grapple ---
clip('ls_fior_idle', IDLE, 1.83, [k(0, DONNA), k(1.83, DONNA)], loop=True)
clip('ls_fior_guard_window', IDLE, 0.60, [k(0, DONNA), k(0.45, FINESTRA), k(0.60, FINESTRA)], guard='window')
clip('ls_fior_fendente', IDLE, 1.20, [k(0, DONNA)] + path(0.16, 0.52, ZORN) + [k(0.70, BOAR), k(1.0, BOAR), k(1.20, DONNA)],
     twist=[(0, 18), (0.40, 0), (0.6, -14), (1.1, 0)], events=hits((0.34, 0.48)) + trail(0.26, 0.56) + [('cancel_open', 0.70)],
     body=dict(step='Left', stride=0.32, drop=0.12))
clip('ls_fior_boar_thrust', [('Thrust_Slash', 0.2, 1.4, 1.0)], 1.40,
     [k(0, BOAR), k(0.25, BOAR), k(0.55, ((0.04, -0.02, 0.62), (0.10, 0.45, 0.89))), k(0.70, ((0.04, 0.0, 0.60), (0.10, 0.50, 0.86))),
      k(1.15, DONNA), k(1.40, DONNA)],
     follow=0.3, events=[('parry_open', 0.20), ('parry_close', 0.50)] + hits((0.48, 0.66)) + [('cancel_open', 0.90)])
clip('ls_fior_cross_disarm', [('Sword_Parry_Backward', 0.0, 0.6, 1.0), ('Right_Hand_Sword_Slash', 0.4, 1.1, 1.0)], 1.60,
     [k(0, DONNA), k(0.15, ((0.06, 0.0, 0.45), (-0.30, 0.80, 0.52))), k(0.40, ((0.06, -0.02, 0.44), (-0.30, 0.80, 0.52))),
      k(0.70, ((0.20, -0.20, 0.30), (0.40, 0.50, 0.77))), k(0.92, ((0.02, -0.12, 0.54), (-0.20, -0.20, 0.96))),
      k(1.35, DONNA), k(1.60, DONNA)],
     wl=[(0, 1.0), (0.45, 1.0), (0.55, 0.0), (0.78, 0.0), (0.90, 1.0)], follow=0.4,
     events=[('parry_open', 0.04), ('parry_close', 0.40), ('grab', 0.55), ('disarm', 0.70)] + hits((0.86, 1.00)) + [('cancel_open', 1.15)])
clip('ls_fior_pommel_throw', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.80,
     [k(0, DONNA), k(0.30, ((0.10, -0.10, 0.40), (0.20, 0.40, -0.89))), k(0.50, ((0.04, 0.0, 0.58), (0.20, 0.45, -0.87))),
      k(0.90, ((0.16, -0.30, 0.20), (0.30, 0.50, -0.81))), k(1.50, DONNA), k(1.80, DONNA)],
     wl=[(0, 1.0), (0.35, 1.0), (0.55, 0.0), (1.30, 0.0), (1.55, 1.0)], twist=[(0, 0), (0.5, -10), (1.0, 24), (1.5, 0)], follow=0.3,
     events=[('grab', 0.50)] + hits((0.44, 0.58)) + [('throw', 1.05), ('cancel_open', 1.30)])

# --- The armoured half-sword: a grip mode ---
clip('ls_harn_grip_switch', STANCE, 0.85, [k(0, GUARD), k(0.35, ((0.12, -0.26, 0.24), (0.0, 0.50, 0.86))), k(0.65, HARN), k(0.85, HARN)],
     gap=[(0, G.GRIP_OFF), (0.35, G.GRIP_OFF), (0.58, HALF)], wl=[(0, 1), (0.35, 1), (0.46, 0.35), (0.58, 1)],
     events=[('grip_switch', 0.46)], **LONG)
clip('ls_harn_idle', STANCE, 3.0, [k(0, HARN), k(1.5, ((0.12, -0.39, -0.03), (-0.11, 0.29, 0.95))), k(3.0, HARN)],
     gap=[(0, HALF)], lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True, **LONG)
clip('ls_harn_thrust', STANCE, 1.10, [k(0, HARN), k(0.22, ((0.20, -0.36, -0.04), (-0.10, 0.28, 0.95))), k(0.40, ((0.04, -0.30, 0.30), (-0.06, 0.20, 0.98))),
                                      k(0.52, ((0.04, -0.31, 0.29), (-0.06, 0.20, 0.98))), k(0.85, HARN), k(1.10, HARN)],
     gap=[(0, HALF)], lean=[(0, 6), (0.4, 16), (0.85, 6)], events=hits((0.34, 0.50)) + [('armor_open', 0.15), ('armor_close', 0.55), ('cancel_open', 0.62)],
     body=dict(step='Right', stride=0.30, drop=0.05, lean=4), **LONG)
clip('ls_harn_mordhau', [('Attack', 0.0, 2.79, 1.0)], 2.20,
     [k(0, HARN), k(0.40, ((0.10, -0.10, 0.20), (0.10, -0.40, -0.91))), k(0.80, ((0.06, 0.30, 0.10), (0.05, -0.60, -0.80))),
      k(1.02, ((0.0, -0.20, 0.50), (0.0, -0.10, -0.99))), k(1.30, ((0.0, -0.40, 0.40), (0.0, 0.10, -0.99))),
      k(1.90, HARN), k(2.20, HARN)],
     gap=[(0, HALF), (0.30, -0.45), (1.70, -0.45), (1.95, HALF)],
     events=hits((0.94, 1.12)) + [('armor_open', 0.40), ('armor_close', 1.20), ('knockback', 1.04), ('cancel_open', 1.60)], **LONG)
clip('ls_harn_bind_throw', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.60,
     [k(0, HARN), k(0.30, ((0.06, -0.24, 0.30), (-0.80, 0.10, 0.59))), k(0.60, ((0.04, -0.22, 0.30), (-0.82, 0.10, 0.56))),
      k(0.95, ((0.20, -0.30, 0.16), (0.60, 0.0, 0.80))), k(1.40, HARN), k(1.60, HARN)],
     gap=[(0, HALF), (0.25, -0.25), (1.20, -0.25), (1.45, HALF)], twist=[(0, 0), (0.3, -10), (0.95, 30), (1.4, 0)],
     events=[('grab', 0.35), ('throw', 0.95), ('cancel_open', 1.20)], **LONG)
clip('ls_harn_grip_return', STANCE, 0.85, [k(0, HARN), k(0.30, ((0.12, -0.26, 0.24), (0.0, 0.50, 0.86))), k(0.65, GUARD), k(0.85, GUARD)],
     gap=[(0, HALF), (0.16, HALF), (0.42, G.GRIP_OFF)], wl=[(0, 1), (0.16, 1), (0.30, 0.35), (0.42, 1)],
     events=[('grip_switch', 0.30)], **LONG)

# Twists and leans keep their sign (29 Nov 2026; see build()).
for c in CLIPS: c['signed'] = True

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('ls_',), sheath=('LsHipL', 'Hips', 'ls_draw', HIP))
