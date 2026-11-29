"""The katana (docs/weapon_styles/04_KATANA.md): iaijutsu (the draw) and
kenjutsu (the stances), plus the shared clips. katana.glb: 1.0 m, the grip
at the middle of the hilt, the edge along +Z (the curve's outer side). The
left hand rides the hilt toward the pommel (`gap` positive).

The scabbard (saya.glb, saya.py) is its own object: on the left hip (the
KatSaya socket, the sheathed sword on KatHipL just behind its mouth), and in
the iai clips it's keyed as the left hand's item - the left hand holds its
mouth and pulls it back as the right hand draws, and holds it for the return.
Those clips start and end with it at its rest on the hip, so the game can
hand it between the hand and the hip without a jump.

Usage: python kat_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
"""
import numpy as np
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.17, 0.85

V = lambda *a: np.array(a, float)
def unit(v): return v / np.linalg.norm(v)

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')
GAP = 0.13                         # the left hand toward the pommel

# The sheathed katana: worn edge-up through the belt on the left hip, the hilt forward.
D = unit(V(0.22, -0.40, -0.89))
E = unit(V(0.0, 0.91, -0.41)); E = unit(E - (E @ D) * D)
P0 = V(-0.20, -0.48, 0.16)
HIP = (tuple(P0), tuple(D), tuple(E))
MOUTH = 0.17                       # the scabbard's mouth, up the blade from the grip
SAYA_REST = (tuple(P0 + D * MOUTH), tuple(D), tuple(E))
def saya(t, back=0.0):
    """The scabbard in the left hand, pulled back along itself by `back` metres."""
    return (t, tuple(P0 + D * (MOUTH + back)), tuple(D), tuple(E))
def drawn(t, along):
    """The right hand on the hilt, the blade `along` metres out of the scabbard (edge up)."""
    return k(t, (tuple(P0 - D * along), tuple(D), tuple(E)))

KEN = ((0.06, -0.30, 0.34), (-0.05, 0.55, 0.83))                 # chudan: the point at the throat
JODAN = ((0.06, 0.30, 0.10), (0.0, 0.85, -0.52))
RIGHT_OUT = ((0.30, -0.22, 0.32), (0.75, 0.15, 0.64))            # after the draw-cut, one hand
LOW = ((0.24, -0.55, 0.10), (0.10, -0.30, 0.95))

# --- Shared ---
# Out of a fight the katana is in its scabbard: the arms are free.
free = dict(wr=[(0, 0.0)], wl=[(0, 0.0)])
clip('kat_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, LOW), k(9.17, LOW)], loop=True, **free)
clip('kat_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, KEN), k(4.12, KEN)], gap=[(0, GAP)], loop=True)
clip('kat_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, LOW), k(0.79, LOW)], lean=[(0, 4)], loop=True, wl=[(0, 0.0)])
clip('kat_draw', IDLE, 1.10, [drawn(0, 0.0), drawn(0.30, 0.0), drawn(0.55, 0.70), k(0.80, ((0.10, -0.24, 0.30), (0.40, 0.55, 0.73))), k(1.10, KEN)],
     gap=[(0, GAP)], wr=[(0, 0.0), (0.05, 0.0), (0.30, 1.0)], wl=[(0, 0.0), (0.80, 0.0), (1.02, 1.0)],
     events=[('grab', 0.34)], edge='keyed0', edge_lock=[(0, 0.56)])
clip('kat_sheathe', IDLE, 1.30, [k(0, KEN), k(0.20, KEN), drawn(0.62, 0.85), drawn(1.0, 0.0), drawn(1.30, 0.0)],
     gap=[(0, GAP)], wr=[(0, 1.0), (1.02, 1.0), (1.25, 0.0)], wl=[(0, 1.0), (0.15, 1.0), (0.35, 0.0)],
     events=[('release', 1.0)], edge='keyed0', edge_lock=[(0.55, 1.30)])
clip('kat_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, KEN), k(0.4, ((0.22, -0.30, 0.20), (0.6, 0.4, 0.69))), k(1.38, KEN)], gap=[(0, GAP)])
clip('kat_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, KEN), k(0.2, ((0.04, -0.38, 0.28), (-0.12, 0.70, 0.62))), k(1.17, KEN)], gap=[(0, GAP)])
clip('kat_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, KEN), k(0.3, ((0.06, -0.52, 0.24), (-0.28, 0.05, 0.95))), k(1.67, KEN)],
     gap=[(0, GAP)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
clip('kat_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, KEN), k(0.4, ((0.20, -0.55, 0.10), (-0.2, -0.4, 0.89))), k(1.92, KEN)],
     gap=[(0, GAP)], lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)])
clip('kat_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, KEN), k(0.5, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86))), k(2.17, ((0.18, -0.40, 0.0), (0.0, 0.5, 0.86)))],
     gap=[(0, GAP)], wr=[(0, 1.0), (0.55, 1.0), (0.80, 0.0)], wl=[(0, 1.0), (0.40, 1.0), (0.60, 0.0)], events=[('sword_drop', 0.58)])

# --- Iaijutsu: the fight decided in the draw ---
clip('kat_iai_ready', STANCE, 1.00, [drawn(0, 0.0), drawn(1.0, 0.0)], left=[saya(0), saya(0.35, 0.03), saya(1.0, 0.03)],
     lean=[(0, 6), (0.35, 14), (1.0, 14)], events=[('draw_full', 0.40)], edge='keyed', edge_lock=[(0, 1.0)], loop=True, **LONG)
clip('kat_iai_nukitsuke', STANCE, 1.20,
     [drawn(0, 0.0), drawn(0.10, 0.30), drawn(0.17, 0.62),
      k(0.24, ((-0.02, -0.26, 0.42), (-0.70, 0.02, 0.71))), k(0.38, ((0.24, -0.24, 0.44), (0.78, 0.05, 0.62))), k(0.55, RIGHT_OUT), k(1.2, RIGHT_OUT)],
     left=[saya(0), saya(0.10, 0.12), saya(0.20, 0.22), saya(0.55, 0.10), saya(0.90), saya(1.2)],
     twist=[(0, 0), (0.17, -10), (0.40, 26), (0.80, 12), (1.20, 8)], lean=[(0, 14), (0.3, 18), (0.8, 10)],
     edge_lock=[(0, 0.18)], events=[('unsheathe', 0.18)] + hits((0.22, 0.40)) + trail(0.20, 0.42) + [('cancel_open', 0.70)], **LONG)
clip('kat_iai_kirioroshi', STANCE, 1.10, [k(0, RIGHT_OUT), k(0.30, ((0.08, 0.30, 0.02), (0.0, 0.72, -0.70))), k(0.52, ((0.02, -0.26, 0.46), (0.0, -0.32, 0.95))),
                                          k(0.62, ((0.02, -0.28, 0.46), (0.0, -0.36, 0.93))), k(1.1, KEN)],
     gap=[(0, GAP)], wl=[(0, 0.0), (0.22, 1.0)], lean=[(0, 10), (0.3, 4), (0.55, 16), (1.0, 8)],
     events=hits((0.42, 0.60)) + trail(0.38, 0.62) + [('cancel_open', 0.80)], **LONG)
clip('kat_iai_chiburi', STANCE, 0.80, [k(0, KEN), k(0.18, ((0.26, -0.10, 0.30), (0.55, 0.55, 0.63))), k(0.30, ((0.34, -0.40, 0.30), (0.55, -0.60, 0.58))),
                                       k(0.80, ((0.34, -0.42, 0.30), (0.55, -0.62, 0.56)))],
     wl=[(0, 1.0), (0.12, 0.0)], gap=[(0, GAP)], **LONG)
clip('kat_iai_noto', STANCE, 1.60,
     [k(0, ((0.34, -0.42, 0.30), (0.55, -0.62, 0.56))), k(0.40, ((0.10, -0.30, 0.42), (-0.30, -0.10, 0.95))),
      drawn(0.75, 0.86), drawn(1.30, 0.0), drawn(1.60, 0.0)],
     left=[saya(0), saya(0.40, 0.04), saya(0.75, 0.04), saya(1.30), saya(1.6)],
     lean=[(0, 10), (0.75, 12), (1.6, 8)], edge_lock=[(0.70, 1.60)], edge='keyed0',
     events=[('sheathe', 1.30), ('cancel_open', 1.40)], **LONG)

# --- Kenjutsu: the stances and the cuts ---
clip('kat_ken_idle', IDLE, 1.83, [k(0, KEN), k(0.9, ((0.06, -0.31, 0.35), (-0.04, 0.56, 0.83))), k(1.83, KEN)], gap=[(0, GAP)], loop=True)
clip('kat_ken_stance_jodan', IDLE, 0.70, [k(0, KEN), k(0.45, JODAN), k(0.70, JODAN)], gap=[(0, GAP)], guard='high')
KESA0 = ((0.22, 0.18, 0.06), (0.40, 0.70, -0.60))
KESA1 = ((-0.08, -0.38, 0.42), (-0.60, -0.45, 0.66))
AGE0 = ((-0.05, -0.45, 0.30), (-0.50, -0.60, 0.62))
AGE1 = ((0.20, 0.12, 0.42), (0.55, 0.60, 0.58))
TSUKI = ((0.04, -0.20, 0.62), (0.0, 0.10, 0.99))
clip('kat_ken_kesa_giri', IDLE, 1.10, [k(0, KEN), k(0.28, KESA0), k(0.50, KESA1), k(0.60, KESA1), k(1.1, KEN)], gap=[(0, GAP)],
     twist=[(0, 0), (0.28, 18), (0.52, -22), (1.0, 0)], lean=[(0, 0), (0.5, 12), (1.0, 0)],
     events=hits((0.38, 0.56)) + trail(0.32, 0.58) + [('cancel_open', 0.74)])
clip('kat_ken_kiri_age', IDLE, 1.10, [k(0, KEN), k(0.26, AGE0), k(0.50, AGE1), k(0.60, AGE1), k(1.1, KEN)], gap=[(0, GAP)],
     twist=[(0, 0), (0.26, -16), (0.52, 20), (1.0, 0)], events=hits((0.36, 0.54)) + trail(0.30, 0.56) + [('cancel_open', 0.74)])
clip('kat_ken_tsuki', STANCE, 1.00, [k(0, KEN), k(0.16, ((0.08, -0.30, 0.24), (-0.05, 0.30, 0.95))), k(0.36, TSUKI), k(0.46, TSUKI), k(1.0, KEN)],
     gap=[(0, GAP)], lean=[(0, 4), (0.36, 16), (0.9, 4)], events=hits((0.28, 0.46)) + [('cancel_open', 0.62)], root=True, **LONG)
clip('kat_ken_combo', IDLE, 2.10,
     [k(0, KEN), k(0.24, KESA0), k(0.44, KESA1), k(0.70, AGE0), k(0.92, AGE1), k(1.20, ((0.08, -0.30, 0.24), (-0.05, 0.30, 0.95))), k(1.42, TSUKI), k(2.1, KEN)],
     gap=[(0, GAP)], twist=[(0, 0), (0.24, 18), (0.46, -22), (0.70, -18), (0.94, 20), (1.42, 0)], lean=[(0, 0), (0.44, 12), (1.42, 16), (2.0, 0)],
     events=hits((0.34, 0.48), (0.82, 0.96), (1.34, 1.50)) + trail(0.3, 1.0) + [('cancel_open', 1.70)])

# Twists and leans keep their sign (29 Nov 2026; see build()). Four blows had been keyed
# backwards by eye while the sign was lost; they're the right way round now.
for c in CLIPS: c['signed'] = True

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('kat_',), sheath=[('KatHipL', 'Hips', 'kat_iai_ready', HIP), ('KatSaya', 'Hips', 'kat_iai_ready', SAYA_REST)])
