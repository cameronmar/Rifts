"""The starting sword's own walk and run (Cameron, 15 Dec 2026: "hold his sword more outwards and natural, and
let him bend forward a bit like he is streamlining"). The stock Casual_Walk / Run_03 legs and free arm, the
trunk leaning forward over the three spine joints (the hips stay level, so the feet are untouched; the neck turns
most of it back, so he looks ahead), the right
hand carrying the blade out from the hip, point forward and away from the leg. The hand is held at WR of the
pose, so a little of the stock arm swing still shows through.

Usage: python sw_walk.py <body.glb> <sockets.json> <out.glb>   (the engine plays them for the plain sword:
Simulation, playerAnim_.walkClip / runClip)
"""
import gs_styles as G
from gs_styles import k

G.GUARD_Y, G.TIP_Y = 0.15, 0.82      # sword.glb

WALK_LEAN, RUN_LEAN = 11.0, 10.0     # degrees forward (on top of each clip's own: the run already leans into it)
HEAD_UP = 0.6                        # the neck turns back this share of it, so he looks ahead, not at the ground
WR = 0.85
# (grip: right, up, forward from between the shoulders; blade way)
WALK = ((0.30, -0.44, 0.18), (0.42, -0.34, 0.84))    # out from the right hip, point forward, out and a little down
RUN = ((0.30, -0.40, 0.06), (0.55, -0.50, 0.67))     # a little further back, the point lower and wider

CLIPS = [
    dict(name='sw_walk', src=[('Casual_Walk', 0.0, 4.12, 1.0)], length=4.12, keys=[k(0, WALK), k(4.12, WALK)],
         wr=[(0, WR)], wl=[(0, 0.0)], lean=[(0, WALK_LEAN)], signed=True, loop=True, no_match=True, lean_head=HEAD_UP),
    dict(name='sw_run', src=[('Run_03', 0.0, 0.79, 1.0)], length=0.79, keys=[k(0, RUN), k(0.79, RUN)],
         wr=[(0, WR)], wl=[(0, 0.0)], lean=[(0, RUN_LEAN)], signed=True, loop=True, no_match=True, lean_head=HEAD_UP),
]

if __name__ == '__main__':
    G.main(clips=CLIPS, prefix=('sw_walk', 'sw_run'), sheath=[])
