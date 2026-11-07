"""Maces and hammers (docs/weapon_styles/10_MACES_AND_HAMMERS.md): the mace and
shield (mace.glb in the right hand, the round shield keyed for the left), the
pollaxe (pollaxe.glb: the grip 45 cm up from the butt, the left hand on the haft
at `gap`) and the great hammer (great_hammer.glb, 1.4 m, the grip 30 cm up),
plus the shared clips, which carry the weapon in the right hand alone.

Usage: python mh_styles.py <body.glb> <sockets.json> <out.glb> [--preview dir] [--only ...] [--sockets-out sockets.json]
(the sockets file gets MhBack).
"""
import gs_styles as G
from gs_styles import k, hits, trail

G.GUARD_Y, G.TIP_Y = 0.40, 1.00

CLIPS = []
def clip(name, src, length, keys, **kw):
    CLIPS.append(dict(name=name, src=src, length=length, keys=keys, **kw))
def s(t, pos, bar=(0.0, 1.0, 0.1), face=(0.1, 0.0, 1.0)):
    return (t, pos, bar, face)

IDLE = [('Idle_02', 0.0, 1.83, 1.0)]
STANCE = [('Attack', 0.0, 3.0, 0.0)]
LONG = dict(ref='Attack')

SHOULDER = ((0.15, -0.22, 0.25), (0.16, 0.55, -0.82))
UPRIGHT = ((0.24, -0.50, 0.12), (0.05, 1.0, 0.10))
BACK = ((0.18, 0.20, -0.14), (-0.30, -0.90, -0.30), (0.0, 0.3, -1.0))
right_only = dict(wl=[(0, 0.0)])
# The mace behind the round shield.
MACE = ((0.22, 0.04, 0.06), (0.15, 0.80, -0.58))
MACE_UP = ((0.22, 0.24, -0.04), (0.10, 0.85, -0.52))
MACE_DOWN = ((0.06, -0.06, 0.52), (0.0, -0.35, 0.94))
RS_GUARD = ((-0.16, -0.18, 0.42), (0.0, 1.0, 0.15), (0.15, 0.0, 1.0))
# The pollaxe: hands spread, head high.
POLL = ((0.18, -0.32, 0.04), (-0.35, 0.75, 0.56))
PGAP = -0.42
# The great hammer: the head resting on the ground.
GREAT = ((0.16, -0.46, 0.22), (0.05, -0.62, 0.78))
GREAT_UP = ((0.10, 0.34, -0.06), (0.0, 0.55, -0.83))
HGAP = -0.24

# --- Shared (the right hand alone) ---
clip('mh_idle_relaxed', [('Idle_Life', 0.0, 9.17, 1.0)], 9.17, [k(0, UPRIGHT), k(9.17, UPRIGHT)], loop=True, **right_only)
clip('mh_walk', [('Casual_Walk', 0.0, 4.12, 1.0)], 4.12, [k(0, SHOULDER), k(4.12, SHOULDER)], loop=True, **right_only)
clip('mh_run', [('Run_03', 0.0, 0.79, 1.0)], 0.79, [k(0, SHOULDER), k(0.79, SHOULDER)], lean=[(0, 4)], loop=True, **right_only)
clip('mh_draw', IDLE, 1.10, [k(0, BACK), k(0.32, BACK), k(0.38, BACK), k(0.70, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))),
                             k(1.10, SHOULDER)],
     wr=[(0, 0.0), (0.06, 0.0), (0.32, 1.0)], events=[('grab', 0.36)], edge='keyed0', edge_lock=[(0.0, 0.42)], **right_only)
clip('mh_sheathe', IDLE, 1.10, [k(0, SHOULDER), k(0.40, ((0.24, 0.30, 0.10), (0.0, 0.6, 0.8), (0.0, 0.8, -0.6))), k(0.75, BACK), k(1.10, BACK)],
     wr=[(0, 1.0), (0.78, 1.0), (1.05, 0.0)], events=[('release', 0.76)], edge='keyed0', edge_lock=[(0.72, 1.10)], **right_only)
clip('mh_dodge', [('Stand_Dodge', 0.0, 1.38, 1.0)], 1.38, [k(0, SHOULDER), k(1.38, SHOULDER)], **right_only)
clip('mh_hit_light', [('Hit_Reaction_1', 0.0, 1.17, 1.0)], 1.17, [k(0, SHOULDER), k(1.17, SHOULDER)], **right_only)
clip('mh_hit_heavy', [('Hit_Reaction_1', 0.0, 1.17, 0.7)], 1.67, [k(0, SHOULDER), k(1.67, SHOULDER)], lean=[(0, 0), (0.25, -12), (0.8, -6), (1.4, 0)], **right_only)
clip('mh_stagger', [('Stand_Dodge', 0.0, 1.38, 0.72)], 1.92, [k(0, SHOULDER), k(0.4, UPRIGHT), k(1.92, SHOULDER)],
     lean=[(0, 0), (0.3, 14), (0.9, 10), (1.6, 0)], **right_only)
clip('mh_death', [('dying_backwards', 0.0, 2.17, 1.0)], 2.17, [k(0, SHOULDER), k(2.17, SHOULDER)],
     wr=[(0, 1.0), (0.5, 1.0), (0.75, 0.0)], events=[('sword_drop', 0.55)], **right_only)

# --- Mace and shield: short heavy blows that stun ---
shield = lambda length: [s(0, *RS_GUARD), s(length, *RS_GUARD)]
clip('mh_mace_idle', IDLE, 1.83, [k(0, MACE), k(1.83, MACE)], left=shield(1.83), loop=True)
clip('mh_mace_strike', IDLE, 1.00, [k(0, MACE), k(0.24, MACE_UP), k(0.44, MACE_DOWN), k(0.85, MACE), k(1.0, MACE)], left=shield(1.0),
     lean=[(0, 0), (0.44, 10), (0.85, 0)], events=hits((0.34, 0.48)) + [('cancel_open', 0.64)])
clip('mh_mace_backhand', IDLE, 1.00, [k(0, MACE), k(0.24, ((-0.06, 0.12, 0.20), (-0.60, 0.70, -0.38))), k(0.46, ((0.30, 0.05, 0.42), (0.70, 0.25, 0.67))),
                                      k(0.85, MACE), k(1.0, MACE)], left=shield(1.0),
     twist=[(0, 0), (0.24, -24), (0.48, 26), (0.85, 0)], events=hits((0.36, 0.50)) + [('cancel_open', 0.66)])
clip('mh_mace_stun_blow', IDLE, 1.50, [k(0, MACE), k(0.50, ((0.26, 0.36, -0.12), (0.10, 0.70, -0.70))), k(0.78, MACE_DOWN), k(0.90, MACE_DOWN), k(1.5, MACE)],
     left=shield(1.5), lean=[(0, 0), (0.5, -6), (0.8, 14), (1.3, 0)],
     events=[('armor_open', 0.30)] + hits((0.66, 0.82)) + [('stun', 0.84), ('armor_close', 0.90), ('cancel_open', 1.10)])

# --- Pollaxe (Le Jeu de la Hache): hammer, top spike, hook, butt, haft ---
clip('mh_poll_idle', STANCE, 3.0, [k(0, POLL), k(1.5, ((0.18, -0.33, 0.05), (-0.33, 0.76, 0.56))), k(3.0, POLL)], gap=[(0, PGAP)],
     lean=[(0, 6), (1.5, 8), (3.0, 6)], loop=True, **LONG)
clip('mh_poll_hammer', [('Attack', 0.0, 0.05, 0.0), ('Heavy_Hammer_Swing', 0.0, 1.40, 1.0), ('Attack', 0.0, 0.6, 0.0)], 1.80,
     [k(0, POLL), k(0.45, ((0.20, 0.32, -0.08), (0.10, 0.60, -0.80))), k(0.85, ((0.06, -0.20, 0.46), (0.0, -0.45, 0.89))), k(1.05, ((0.06, -0.22, 0.46), (0.0, -0.50, 0.87))),
      k(1.8, POLL)], gap=[(0, PGAP), (0.45, -0.30), (0.9, -0.15), (1.2, -0.15), (1.7, PGAP)],
     events=[('armor_open', 0.30)] + hits((0.70, 0.90)) + [('knockback', 0.80), ('armor_close', 1.0)] + trail(0.65, 0.92) + [('cancel_open', 1.30)],
     xfade=0.3, **LONG)
clip('mh_poll_top_thrust', STANCE, 1.10, [k(0, POLL), k(0.18, ((0.22, -0.34, -0.10), (-0.10, 0.25, 0.96))), k(0.40, ((0.05, -0.24, 0.48), (-0.05, 0.10, 0.99))),
                                          k(0.52, ((0.05, -0.24, 0.48), (-0.05, 0.10, 0.99))), k(0.9, POLL), k(1.1, POLL)],
     gap=[(0, PGAP), (0.18, PGAP), (0.40, -0.12), (0.52, -0.12), (0.9, PGAP)], lean=[(0, 6), (0.4, 14), (0.9, 6)],
     events=hits((0.32, 0.50)) + [('cancel_open', 0.66)], **LONG)
clip('mh_poll_hook', STANCE, 1.50, [k(0, POLL), k(0.40, ((0.06, -0.28, 0.54), (0.0, 0.10, 0.99), (0.0, 0.0, -1.0))), k(0.55, ((0.06, -0.30, 0.56), (0.0, 0.05, 1.0), (0.0, 0.0, -1.0))),
                                    k(0.95, ((0.18, -0.30, 0.10), (0.0, 0.20, 0.98), (0.0, 0.0, -1.0))), k(1.5, POLL)],
     gap=[(0, PGAP), (0.4, -0.20), (1.0, -0.20), (1.4, PGAP)], lean=[(0, 6), (0.5, 16), (0.95, -6), (1.3, 6)], edge='keyed',
     events=[('grab', 0.55)] + hits((0.80, 0.98)) + [('cancel_open', 1.20)], **LONG)
clip('mh_poll_butt_jab', IDLE, 1.00, [k(0, POLL), k(0.22, ((0.18, -0.10, 0.05), (0.45, 0.30, -0.84))), k(0.40, ((0.10, -0.15, 0.32), (0.45, 0.30, -0.84))), k(1.0, POLL)],
     gap=[(0, PGAP), (0.2, -0.25), (0.6, -0.25), (0.9, PGAP)], twist=[(0, 0), (0.22, 14), (0.42, -16), (0.9, 0)],
     events=hits((0.32, 0.46)) + [('cancel_open', 0.62)])
clip('mh_poll_haft_block', IDLE, 1.00, [k(0, POLL), k(0.18, ((0.24, 0.06, 0.30), (-0.98, 0.15, 0.05), (0.0, 1.0, 0.0))),
                                        k(0.75, ((0.24, 0.06, 0.30), (-0.98, 0.15, 0.05), (0.0, 1.0, 0.0))), k(1.0, POLL)],
     gap=[(0, PGAP), (0.18, -0.50), (0.75, -0.50), (1.0, PGAP)], events=[('block_open', 0.12), ('block_close', 0.80), ('cancel_open', 0.80)], edge='keyed0')

# --- The great hammer: every swing a commitment ---
clip('mh_great_idle', STANCE, 3.0, [k(0, GREAT), k(1.5, ((0.16, -0.47, 0.23), (0.05, -0.63, 0.77))), k(3.0, GREAT)], gap=[(0, HGAP)],
     lean=[(0, 8), (1.5, 10), (3.0, 8)], loop=True, **LONG)
clip('mh_great_swing', [('Attack', 0.0, 0.05, 0.0), ('Heavy_Hammer_Swing', 0.0, 1.79, 0.85), ('Attack', 0.0, 0.6, 0.0)], 2.40,
     [k(0, GREAT), k(0.60, ((0.28, -0.20, -0.10), (0.85, -0.10, -0.50))), k(1.10, ((0.10, -0.25, 0.35), (0.20, -0.15, 0.97))),
      k(1.40, ((-0.10, -0.25, 0.20), (-0.85, -0.10, 0.50))), k(2.4, GREAT)],
     gap=[(0, HGAP), (0.6, -0.22), (1.5, -0.22), (2.2, HGAP)], twist=[(0, 0), (0.6, 30), (1.1, -10), (1.45, -34), (2.2, 0)],
     events=[('armor_open', 0.40)] + hits((0.95, 1.40)) + [('knockback', 1.05), ('armor_close', 1.5)] + trail(0.9, 1.45) + [('cancel_open', 1.90)],
     xfade=0.3, **LONG)
clip('mh_great_slam', STANCE, 2.20, [k(0, GREAT), k(0.70, GREAT_UP), k(1.05, ((0.06, -0.30, 0.48), (0.0, -0.70, 0.71))), k(1.40, ((0.06, -0.32, 0.48), (0.0, -0.72, 0.69))),
                                     k(2.2, GREAT)],
     gap=[(0, HGAP), (0.7, -0.22), (1.1, -0.12), (1.5, -0.12), (2.0, HGAP)], lean=[(0, 8), (0.7, -8), (1.05, 26), (1.5, 20), (2.1, 8)],
     events=[('armor_open', 0.50)] + hits((0.95, 1.10)) + [('knockback', 1.0), ('area', 1.05), ('armor_close', 1.3)] + trail(0.85, 1.08) + [('cancel_open', 1.70)],
     **LONG)
clip('mh_great_spin', [('Axe_Spin_Attack', 0.0, 2.5, 0.9)], 2.70,
     [k(0, GREAT), k(0.45, ((0.25, -0.30, 0.05), (0.90, -0.10, 0.42))), k(0.90, ((0.05, -0.30, 0.25), (0.0, -0.10, 1.0))),
      k(1.35, ((-0.08, -0.30, 0.10), (-0.90, -0.10, 0.42))), k(2.1, GREAT), k(2.7, GREAT)],
     gap=[(0, -0.22)], events=[('armor_open', 0.30)] + hits((0.50, 1.45)) + [('area', 0.95)] + trail(0.45, 1.5) + [('armor_close', 1.5), ('cancel_open', 1.95)],
     root=True)

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('mh_',), sheath=('MhBack', 'Spine02', 'mh_draw', BACK))
