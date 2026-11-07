"""The bow (docs/weapon_styles/12_BOW.md): horse-archer (quick, on the move),
longbow (a heavy held draw, volleys) and kyudo (raise, draw down, a still
critical shot), plus the clips they share. The bow is the left hand's item
(longbow.glb: grip at the origin, +Y up the bow, the arrow leaving toward -X);
the right hand's "item" is the arrow on the string - its grip is the drawing
hand, its blade points at the bow - so both hands are solved by IK each frame.
Every shot carries `release` (the arrow leaves) and the held draws `draw_full`.

Usage: python bow_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets BowBack: the bow at rest across the back).
"""
import numpy as np
import gs_styles as G
from gs_styles import hits, trail

G.GUARD_Y, G.TIP_Y = 0.0, 0.75      # (the arrow, for the audit)

CLIPS = []
def clip(name, src, length, right, left, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=right, left=left, edge='keyed', **kw))

V = lambda *a: np.array(a, float)
def unit(v): return v / np.linalg.norm(v)

# The bow's frame: grip, up the bow, and its +Z (the bow's -X looks where it shoots).
def bow(t, pos, aim=(0.0, 0.0, 1.0), up=(0.0, 1.0, 0.0)):
    a, u = unit(V(*aim)), unit(V(*up))
    u = unit(u - (u @ a) * a)
    z = np.cross(u, -a)            # x = y cross z must point back along the aim
    return (t, tuple(pos), tuple(u), tuple(z))
# The drawing hand on the string, the arrow pointing at the bow.
def hand(t, pos, at, up=(0.0, 1.0, 0.0)):
    d = unit(V(*at) - V(*pos))
    return (t, tuple(pos), tuple(d), tuple(up))
def free(t, pos=(0.20, -0.45, 0.10), at=(0.20, -0.45, 0.60)):
    return hand(t, pos, at)

# Poses (right, up, forward from between the shoulders; metres).
BOW_FULL = (-0.10, 0.04, 0.58)          # bow arm out at the target
ANCHOR_LONG = (0.09, 0.12, 0.03)        # at the ear
ANCHOR_KYU = (0.10, 0.07, 0.04)         # at the cheek
ANCHOR_HORSE = (0.05, 0.00, 0.20)       # a short thumb draw to the chest
STRING_REST = (-0.08, 0.04, 0.44)       # the hand on the string at the bow
BOW_LOW = (-0.24, -0.44, 0.20)          # bow down at the left side
BOW_LOW_AIM = (0.05, -0.35, 0.75)
BOW_BACK = ((0.05, 0.10, -0.16), (0.70, 0.70, 0.0), (0.0, 0.2, -1.0))   # across the back (grip, up, +Z)

def full(t, anchor=ANCHOR_LONG, bowp=BOW_FULL, aim=(0, 0, 1)):
    return bow(t, bowp, aim), hand(t, anchor, bowp)
def rest(t, bowp=BOW_FULL, aim=(0, 0, 1)):
    return bow(t, bowp, aim), hand(t, (bowp[0] + 0.02, bowp[1], bowp[2] - 0.14), bowp)
def low(t):
    return bow(t, BOW_LOW, BOW_LOW_AIM, (0.0, 0.6, 0.8)), hand(t, (0.04, -0.40, 0.26), (-0.20, -0.40, 0.30))
def released(t, anchor=ANCHOR_LONG, bowp=BOW_FULL, back=(0.10, 0.02, -0.08)):
    p = (anchor[0] + back[0], anchor[1] + back[1], anchor[2] + back[2])
    return bow(t, bowp), hand(t, p, bowp)

def seq(*pairs):
    """Splits (bow key, hand key) pairs into the right (hand) and left (bow) key lists."""
    return [p[1] for p in pairs], [p[0] for p in pairs]

def shot(name, src, length, pairs, **kw):
    r, l = seq(*pairs)
    clip(name, src, length, r, l, **kw)

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]

# --- Shared ---
shot('bow_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [low(0), low(9.17)], wr=[(0, 0.0)], loop=True)
shot('bow_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [low(0), low(4.12)], wr=[(0, 0.0)], loop=True)
shot('bow_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [low(0), low(0.79)], wr=[(0, 0.0)], lean=[(0, 4)], loop=True)
shot('bow_draw', IDLE, 1.20,
     [(bow(0, *[BOW_BACK[0]]) if False else (0, BOW_BACK[0], BOW_BACK[1], BOW_BACK[2]), hand(0, (0.0, -0.4, 0.2), (0, -0.4, 0.6))),
      ((0.40, BOW_BACK[0], BOW_BACK[1], BOW_BACK[2]), hand(0.40, (0.0, -0.3, 0.2), (0, -0.3, 0.6))),
      (bow(0.75, (-0.20, -0.05, 0.30), (0, 0.3, 1)), hand(0.75, (0.0, -0.3, 0.2), (0, -0.3, 0.6))),
      low(1.05), low(1.20)],
     wl=[(0, 0.0), (0.08, 0.0), (0.38, 1.0)], wr=[(0, 0.0)], events=[('grab', 0.42)], edge_lock=[(0.0, 0.45)])
shot('bow_sheathe', IDLE, 1.20,
     [low(0), low(0.15), (bow(0.45, (-0.20, -0.05, 0.30), (0, 0.3, 1)), hand(0.45, (0.0, -0.3, 0.2), (0, -0.3, 0.6))),
      ((0.80, BOW_BACK[0], BOW_BACK[1], BOW_BACK[2]), hand(0.80, (0.0, -0.3, 0.2), (0, -0.3, 0.6))),
      ((1.20, BOW_BACK[0], BOW_BACK[1], BOW_BACK[2]), hand(1.20, (0.0, -0.4, 0.2), (0, -0.4, 0.6)))],
     wl=[(0, 1.0), (0.82, 1.0), (1.12, 0.0)], wr=[(0, 0.0)], events=[('release', 0.84)], edge_lock=[(0.78, 1.20)])
shot('bow_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [low(0), low(1.38)], wr=[(0, 0.0)])
shot('bow_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [low(0), low(1.17)], wr=[(0, 0.0)])
shot('bow_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [low(0), low(1.67)], wr=[(0, 0.0)],
     lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)])
shot('bow_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [low(0), low(1.92)], wr=[(0, 0.0)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)])
shot('bow_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [low(0), low(2.17)], wr=[(0, 0.0)],
     wl=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], events=[('sword_drop', 0.55)])
shot('bow_draw_arrow', IDLE, 1.10,
     [low(0), (bow(0.20, BOW_LOW, BOW_LOW_AIM, (0, 0.6, 0.8)), hand(0.20, (0.16, 0.22, -0.12), (0.16, 0.6, -0.2))),
      (bow(0.45, BOW_LOW, BOW_LOW_AIM, (0, 0.6, 0.8)), hand(0.45, (0.16, 0.24, -0.10), (0.16, 0.6, -0.2))),
      rest(0.85, (-0.20, -0.20, 0.40)), rest(1.10, (-0.20, -0.20, 0.40))],
     wr=[(0, 0.0), (0.05, 0.0), (0.20, 1.0)], events=[('grab', 0.40), ('nock', 0.85)])
shot('bow_aim_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [full(0), full(4.12)], loop=True, events=[('draw_full', 0.0)])
shot('bow_melee_bash', [('Right_Hand_Sword_Slash', 0.0, 1.5, 1.0)], 1.20,
     [low(0), (bow(0.25, (-0.30, -0.05, 0.25), (0.6, 0.5, -0.6), (1, 0, 0)), hand(0.25, (0.10, -0.40, 0.20), (0.1, -0.4, 0.6))),
      (bow(0.45, (0.05, -0.05, 0.55), (-0.2, 0.2, 1.0), (1, 0, 0)), hand(0.45, (0.10, -0.40, 0.20), (0.1, -0.4, 0.6))),
      low(0.95), low(1.20)],
     wr=[(0, 0.0)], twist=[(0, 0), (0.25, 20), (0.45, -15), (0.95, 0)],
     events=hits((0.38, 0.52)) + [('knockback', 0.45), ('cancel_open', 0.75)], follow=0.3)

# --- Horse-archer: fast, mobile, the short thumb draw ---
shot('bow_horse_idle', IDLE, 1.83, [low(0), low(1.83)], loop=True)
shot('bow_horse_quick_shot', IDLE, 0.95,
     [low(0), rest(0.18), full(0.36, ANCHOR_HORSE), released(0.44, ANCHOR_HORSE), released(0.62, ANCHOR_HORSE), low(0.95)],
     events=[('release', 0.40), ('cancel_open', 0.55)])
RUN2 = [('Run_03', 0.0, 0.79, 1.0), ('Run_03', 0.0, 0.79, 1.0)]
shot('bow_horse_run_shot', RUN2, 1.58,
     [low(0), rest(0.35), full(0.70, ANCHOR_HORSE), released(0.80, ANCHOR_HORSE), low(1.30), low(1.58)],
     lean=[(0, 4)], events=[('release', 0.76), ('cancel_open', 1.0)], root=True, xfade=0.0)
shot('bow_horse_back_shot', [('Casual_Walk', 0.0, 1.40, 1.0)], 1.40,
     [low(0), rest(0.35), full(0.70, ANCHOR_HORSE), released(0.80, ANCHOR_HORSE), low(1.40)],
     twist=[(0, 0), (0.40, -110), (0.95, -110), (1.35, 0)],
     events=[('release', 0.76), ('cancel_open', 1.05)], root=True, travel='walk')
shot('bow_horse_rapid', IDLE, 1.80,
     [rest(0), full(0.24, ANCHOR_HORSE), released(0.30, ANCHOR_HORSE), rest(0.52), full(0.76, ANCHOR_HORSE),
      released(0.82, ANCHOR_HORSE), rest(1.04), full(1.28, ANCHOR_HORSE), released(1.34, ANCHOR_HORSE), low(1.80)],
     events=[('release', 0.27), ('release', 0.79), ('release', 1.31), ('cancel_open', 1.50)])

# --- Longbow: square on, the whole back in the draw ---
LONG_IDLE = rest(0, (-0.20, -0.12, 0.38), (0, 0.1, 1))
shot('bow_long_idle', IDLE, 1.83, [LONG_IDLE, rest(1.83, (-0.20, -0.12, 0.38), (0, 0.1, 1))], loop=True)
shot('bow_long_draw_hold', IDLE, 1.50,
     [LONG_IDLE, rest(0.40), full(1.10), full(1.50)], twist=[(0, 0), (1.1, 12), (1.5, 12)],
     events=[('draw_full', 1.10)])
shot('bow_long_release', IDLE, 0.90,
     [full(0.0), released(0.12), released(0.40), rest(0.90, (-0.20, -0.12, 0.38), (0, 0.1, 1))],
     twist=[(0, 12), (0.4, 8), (0.9, 0)], events=[('release', 0.04), ('cancel_open', 0.40)])
VOLLEY_BOW = (-0.08, 0.32, 0.48)
shot('bow_long_volley', IDLE, 1.60,
     [LONG_IDLE, rest(0.35, VOLLEY_BOW, (0, 0.8, 0.6)), full(1.05, (0.08, 0.20, 0.0), VOLLEY_BOW, (0, 0.8, 0.6)),
      released(1.15, (0.08, 0.20, 0.0), VOLLEY_BOW), rest(1.60, (-0.20, -0.12, 0.38), (0, 0.1, 1))],
     lean=[(0, 0), (1.0, -8), (1.6, 0)], events=[('draw_full', 1.0), ('release', 1.10), ('cancel_open', 1.35)])
shot('bow_long_stake', IDLE, 1.80,
     [low(0), (bow(0.4, BOW_LOW, BOW_LOW_AIM, (0, 0.6, 0.8)), hand(0.4, (0.20, -0.75, 0.45), (0.2, -1.2, 0.6))),
      (bow(1.0, BOW_LOW, BOW_LOW_AIM, (0, 0.6, 0.8)), hand(1.0, (0.20, -0.85, 0.50), (0.2, -1.3, 0.6))), low(1.80)],
     lean=[(0, 0), (0.5, 35), (1.1, 35), (1.6, 0)], events=[('stake', 1.0)])

# --- Kyudo: still, upright; the bow raised above the head and drawn down ---
KYU_REST = (bow(0, (-0.24, -0.40, 0.12), (0, 0.3, 1), (0, 1, 0.1)), hand(0, (0.22, -0.40, 0.06), (-0.24, -0.40, 0.12)))
KYU_RAISED = lambda t: (bow(t, (-0.06, 0.42, 0.34)), hand(t, (0.04, 0.44, 0.22), (-0.06, 0.42, 0.34)))
STILL = [('Idle_02', 0.0, 1.0, 0.0)]
shot('bow_kyu_idle', STILL, 2.0, [KYU_REST, ((2.0,) + KYU_REST[0][1:], (2.0,) + KYU_REST[1][1:])],
     loop=True, lean=[(0, 0), (1.0, 1), (2.0, 0)])
shot('bow_kyu_raise_draw', STILL, 2.20,
     [KYU_REST, KYU_RAISED(0.80), full(1.90, ANCHOR_KYU), full(2.20, ANCHOR_KYU)], events=[('draw_full', 1.90)])
shot('bow_kyu_release', STILL, 1.40,
     [full(0.0, ANCHOR_KYU), released(0.10, ANCHOR_KYU, back=(0.22, 0.0, -0.12)), released(0.90, ANCHOR_KYU, back=(0.22, 0.0, -0.12)),
      ((1.40,) + KYU_REST[0][1:], (1.40,) + KYU_REST[1][1:])],
     events=[('release', 0.04), ('cancel_open', 0.95)])
shot('bow_kyu_aimed_shot', STILL, 3.40,
     [KYU_REST, KYU_RAISED(0.80), full(1.90, ANCHOR_KYU), full(2.55, ANCHOR_KYU),
      released(2.65, ANCHOR_KYU, back=(0.22, 0.0, -0.12)), released(3.0, ANCHOR_KYU, back=(0.22, 0.0, -0.12)),
      ((3.40,) + KYU_REST[0][1:], (3.40,) + KYU_REST[1][1:])],
     events=[('draw_full', 1.90), ('release', 2.60), ('cancel_open', 3.0)])

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('bow_',), sheath=('BowBack', 'Spine02', 'bow_draw', BOW_BACK))
