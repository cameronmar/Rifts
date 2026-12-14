"""The weapons' attacks and the spells, built from whole-body performances (Cameron, 29 Nov 2026: "more movement
and more natural as if a person was using the weapon with how that weapons style is like, more movement in
general for the character and weapon to").

The moves keyed by hand stood on one spot: a cut moved the hips 16 cm and turned them 29 degrees, and the hand
2.7 m. The library's performances (library.py) travel 1-2 m, turn 120-500 degrees and swing the hand 6-20 m,
with real steps. So here the performance is the move - legs, hips, trunk, head and arms - and the weapon is
fitted to it:
  - each move is a stretch of one or two performances (joined over 0.2 s, travel running on), at a speed that
    reaches its cancel point when the old move did (so the damage a second holds), unless it's given one;
  - a two-handed weapon's left hand goes where the old move held it. Where the performed right arm takes the
    weapon out of the left's reach, both hands come in together, smoothly;
  - the weapon's end stays out of the ground;
  - at the end the feet step back under the body, one then the other, into the style's guard (the old move's last pose);
  - the blow is a little quicker than the rest (polish.py's retime);
  - hit windows sit on the performed blows. Every other marker (parry, armour, knockback, grab ...) keeps its
    place between the start, the blow, the cancel and the end.
Clips are 60 frames a second, marked "polished" (the engine plays them as they are) and travel: every one
must be loaded with root motion (Renderer.cpp's kPlayerClips).

Usage: python moves.py <body.glb with the old moves> <out.glb> [--only prefix,...] [--table moves.json]
The body gets the library's clips for the work (feet flattened, feet_flat.py) and none are left on it.
"""
import argparse, copy, json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G
import feet_flat as F
import arms as A
import library
import polish as P

FPS = 60.0
UP = np.array([0.0, 1.0, 0.0])
SIDES = ('Left', 'Right')
JOIN, TAIL = 0.20, 0.50

# The performances, by short names.
WC, WC1, WC2 = 'Lib_Weapon_Combo', 'Lib_Weapon_Combo_1', 'Lib_Weapon_Combo_2'   # sword: passing cuts; spin and leaping slam; three cuts
TRI, DBL = 'Lib_Triple_Combo_Attack', 'Double_Combo_Attack'                     # backhand, forehand lunge, backhand; down, up, down
CHOP, REAP, RISE, TURN = 'Attack', 'Lib_Reaping_Swing', 'Lib_Charged_Upward_Slash', 'Charged_Slash'
HAMMER = 'Heavy_Hammer_Swing'
AXESPIN, LEFTCUT = 'Axe_Spin_Attack', 'Lib_Left_Slash'    # a whirl off one leg; a wide turning cut
PALM = 'Lib_Charged_Spell_Cast_1'          # gathers, then a deep lunging palm strike (right)
BURST = 'Lib_Charged_Spell_Cast'           # both arms down into a crouch, held, then burst up and open
SCOOP, CIRCLE, WHEEL, PUSH2, WHIRL, HEAVE, POINT = ('Lib_mage_soell_cast' + x for x in ('', '_1', '_2', '_3', '_4', '_6', '_7'))
SLAM = 'Lib_Charged_Ground_Slam'           # one arm up, down onto the ground on one knee (right)
FISTS2 = 'Lib_Punch_Forward_with_Both_Fists'
BOX, STRAIGHTS = 'Lib_Punch_Combo', 'Lib_Punch_Combo_1'      # body shots and an uppercut; left, right, left, right
KUNGFU, FLIP, SPINSTEP = 'Lib_Kung_Fu_Punch', 'Lib_360_Power_Spin_Jump', 'Lib_Quick_Step_and_Spin_Dodge'
LEAP = 'Lib_Jumping_Punch'                 # a leap forward, down into a crouching punch at the ground

MOVES = []
def move(name, src, blows, rate=None, mirror=False, two=False, window=0.085, tip=None, after=0.30, guard=None, base=None, bend=None):
    """src: [(performance, from, to)] in its own seconds; blows: when they land, in the LAST stretch's (or
    `(stretch, time)`). rate None: as fast as the old move's cancel point asks, 0.8 to 1.5. after: how long
    after the last blow the move can be cancelled (performed seconds). tip: the weapon's reach along its axis.
    guard: the clip whose first pose it ends in, where the old move's last pose isn't a guard.
    base: for a NEW move (no clip of its name on the body yet), the old clip it takes its markers and guard from.
    bend: (trunk degrees, knee dip m, sword arm degrees) laid over the performance round the blow: the body bows
    forward, sinks on its knees and the arm comes down, so a high cut lands lower."""
    MOVES.append(dict(name=name, src=src, blows=blows, rate=rate, mirror=mirror, two=two, window=window, tip=tip, after=after, guard=guard, base=base, bend=bend))

# --- The starting sword: a fencer's three cuts on passing steps; the held blow leaps. ---
SW = dict(tip=0.82)
move('sw_cut', [(WC2, 0.50, 1.62)], [1.15], rate=1.30, **SW)
move('sw_back', [(WC2, 1.48, 2.55)], [2.00], rate=1.25, **SW)
move('sw_lunge', [(WC2, 2.45, 3.75)], [3.04], rate=1.20, after=0.42, **SW)
move('sw_heavy', [(WC1, 1.66, 3.20)], [2.45], rate=1.10, after=0.45, **SW)
# The fourth tap (Cameron, 14 Dec 2026): after the lunge, a flat cut through the middle, bending a little into it.
move('sw_slice', [(TURN, 0.72, 1.75)], [1.18], rate=1.15, after=0.36, base='sw_cut', bend=(30.0, 0.20, -20.0), **SW)

# --- Greatsword. Montante: big circling diagonals that flow on; zweihander: all the weight, a deep lunge, a
#     wheel; spadone: a measured passing cut and a turn. ---
GS = dict(two=True, tip=1.238)
move('gs_mt_talho', [(DBL, 0.20, 1.02)], [0.63], **GS)
move('gs_mt_reves', [(TRI, 0.40, 1.22)], [0.75], **GS)
move('gs_mt_altibaxo', [(DBL, 0.82, 2.20)], [1.18, 1.75], **GS)
move('gs_zw_overhead', [(CHOP, 0.15, 2.30)], [1.07], after=0.75, window=0.11, **GS)
move('gs_zw_sweep', [(AXESPIN, 0.15, 1.75)], [0.97], after=0.42, window=0.12, **GS)
move('gs_sp_pass_cut', [(TRI, 1.02, 2.10)], [1.52], after=0.40, **GS)
move('gs_sp_feint', [(TURN, 0.30, 1.75)], [1.17], **GS)

# --- Longsword: Liechtenauer's cuts step through; Fiore's fendente. ---
LS = dict(two=True, tip=1.03)
move('ls_lich_zornhau', [(TRI, 1.05, 2.00)], [1.52], **LS)
move('ls_lich_zwerchhau', [(TRI, 1.85, 2.70)], [2.23], **LS)
move('ls_lich_krumphau', [(DBL, 0.22, 1.02)], [0.63], **LS)
move('ls_lich_schielhau', [(WC2, 1.48, 2.50)], [2.00], **LS)
move('ls_lich_scheitelhau', [(CHOP, 0.50, 1.75)], [1.07], **LS)
move('ls_lich_combo', [(TRI, 0.35, 2.80)], [0.75, 1.52, 2.23], **LS)
move('ls_fior_fendente', [(WC2, 0.52, 1.65)], [1.15], **LS)

# --- Katana: straight down, the kesa diagonal, rising kiriage, and the three together. ---
KT = dict(two=True, tip=0.95)
move('kat_iai_kirioroshi', [(WC2, 2.50, 3.60)], [3.04], **KT)
move('kat_ken_kesa_giri', [(DBL, 0.20, 1.02)], [0.63], **KT)
move('kat_ken_kiri_age', [(RISE, 0.50, 1.60)], [1.03], **KT)
move('kat_ken_combo', [(DBL, 0.20, 2.25)], [0.63, 1.18, 1.75], **KT)

# --- Axes, maces and hammers: the head's weight pulls the body after it. ---
move('ax_dane_diagonal', [(REAP, 3.72, 5.05)], [4.08, 4.52], two=True, tip=1.05)
move('ax_dane_overhead', [(CHOP, 0.15, 2.20)], [1.07], two=True, tip=1.05, after=0.60, window=0.11)
move('ax_beard_chop', [(WC2, 0.50, 1.62)], [1.15], tip=0.62)
move('ax_beard_combo', [(WC2, 0.50, 3.80)], [1.15, 2.00, 3.04], tip=0.62)
move('mh_mace_strike', [(WC2, 0.50, 1.62)], [1.15], tip=0.60)
move('mh_mace_backhand', [(TRI, 0.40, 1.22)], [0.75], tip=0.60)
move('mh_mace_stun_blow', [(WC1, 1.66, 3.20)], [2.45], tip=0.60, after=0.42)
move('mh_poll_hammer', [(CHOP, 0.15, 2.20)], [1.07], two=True, tip=1.0, after=0.60, window=0.11)
move('mh_great_swing', [(WC1, 0.15, 1.35)], [0.68], two=True, tip=1.0, after=0.42, window=0.12, guard='mh_great_idle')
move('mh_great_slam', [(HAMMER, 0.35, 1.79)], [1.52], two=True, tip=1.0, after=0.27)

# --- Staff: the quarterstaff's overhead steps in; bojutsu sweeps and turns. ---
ST = dict(two=True, tip=1.20)
move('stf_qs_overhead', [(CHOP, 0.45, 1.80)], [1.07], **ST)
move('stf_qs_back_end', [(TRI, 0.40, 1.22)], [0.75], **ST)
move('stf_bo_sweep', [(LEFTCUT, 0.45, 2.00)], [1.33], after=0.42, **ST)
move('stf_bo_combo', [(TRI, 0.35, 2.80)], [0.75, 1.52, 2.23], **ST)
# The mage's staff: a step and a point; the slam; sinking with the power and bursting open; a wide sweep.
MS = dict(tip=1.413)
move('stf_cast_bolt', [(POINT, 0.40, 1.50)], [0.80], rate=1.25, **MS)
move('stf_cast_ground', [(SLAM, 1.00, 2.75)], [1.66], rate=1.15, after=0.50, **MS)
move('stf_cast_channel', [(BURST, 0.10, 2.50)], [1.74], rate=1.20, after=0.35, **MS)
move('stf_cast_push', [(TURN, 0.35, 1.75)], [1.17], rate=1.15, guard='stf_cast_idle', **MS)
# Each spell its own move from the staff too (Cameron, 14 Dec 2026), the same motions as the empty hands':
# a sweep (Flame Lash, Tidal Slash), a heave up (Cinderstorm), a circle (the fire wave, Maelstrom), a turning
# cut (Wind Blade), a spin (Cyclone Burst), a flurry (Tempest Fury), a thrust (Rockslide), a leap (Tectonic Slam).
SB = dict(base='stf_cast_bolt', guard='stf_cast_idle', **MS)
move('stf_cast_sweep', [(WHIRL, 0.10, 1.20)], [0.52], rate=1.05, after=0.38, **SB)
move('stf_cast_rise', [(HEAVE, 0.25, 1.80)], [0.86], rate=1.00, after=0.40, **SB)
move('stf_cast_circle', [(CIRCLE, 0.45, 2.35)], [1.42], rate=1.10, after=0.45, **SB)
move('stf_cast_cut', [(LEFTCUT, 0.45, 1.90)], [1.15], rate=1.20, after=0.35, **SB)
move('stf_cast_spin', [(AXESPIN, 0.15, 1.75)], [0.97], rate=1.05, after=0.40, **SB)
move('stf_cast_flurry', [(TRI, 0.35, 2.80)], [2.23], rate=1.25, after=0.32, **SB)
move('stf_cast_thrust', [(PALM, 1.00, 3.00)], [1.92], rate=1.05, after=0.40, **SB)
move('stf_cast_leap', [(LEAP, 0.20, 2.25)], [1.65], rate=1.00, after=0.45, **SB)

# --- Fists. ---
move('fst_cae_jab', [(STRAIGHTS, 0.28, 0.88)], [0.54])
move('fst_cae_overhand', [(BOX, 0.75, 1.95)], [1.25])
move('fst_cae_ground_slam', [(SLAM, 1.00, 2.75)], [1.66], after=0.50)
move('fst_pank_strike_combo', [(STRAIGHTS, 0.28, 1.60)], [0.54, 0.77, 1.02], window=0.07, guard='fst_pank_idle')
move('fst_foc_palm_strike', [(PALM, 1.30, 2.75)], [1.92], after=0.35)

# ---------------------------------------------------------------------------
# Spells. The left hand casts (the right holds the weapon), so a right-handed performance is mirrored; with
# empty hands the second of the first spell's three is the right's, and the bigger ones are both hands'.
# ---------------------------------------------------------------------------
def spell(name, src, blow, rate, mirror=False, after=0.28, window=0.07, base=None):
    move('mag_' + name, src, [blow], rate=rate, mirror=mirror, after=after, window=window, base=base and 'mag_' + base)

# Fire attacks: it steps in and strikes.
spell('fire_jab', [(POINT, 0.42, 1.35)], 0.80, 1.35, mirror=True)
spell('fire_cross', [(POINT, 0.42, 1.40)], 0.80, 1.25)
spell('fire_hook', [(BOX, 0.80, 1.85)], 1.25, 1.25, mirror=True)
spell('fire_drive', [(PALM, 1.28, 3.00)], 1.92, 1.25, mirror=True, after=0.40)
spell('fire_twin', [(FISTS2, 0.62, 2.20)], 1.40, 1.30, after=0.35)
spell('fire_lash', [(WHIRL, 0.10, 1.20)], 0.52, 1.00, mirror=True, after=0.40)
spell('fire_rise', [(HEAVE, 0.25, 1.80)], 0.86, 1.00, mirror=True, after=0.40)
spell('fire_rise2', [(BURST, 0.95, 2.55)], 1.76, 1.05, after=0.35)
spell('fire_sweep', [(CIRCLE, 0.45, 2.35)], 1.42, 1.10, mirror=True, after=0.45)
spell('fire_sweep2', [(WHEEL, 0.30, 2.15)], 1.25, 1.00, after=0.50)
spell('fire_cataclysm', [(SLAM, 0.55, 2.85)], 1.66, 1.00, mirror=True, after=0.60)
spell('fire_cataclysm2', [(KUNGFU, 0.90, 4.95)], 4.25, 1.45, after=0.50)

# Water: a jet from the pointing hand, a sweeping slash, the maelstrom stirred in a circle, the surge
# gathered low and heaved up. (Each spell its own move: Cameron, 14 Dec 2026.)
spell('water_a', [(POINT, 0.42, 1.35)], 0.80, 1.35, mirror=True)
spell('water_b', [(POINT, 0.42, 1.40)], 0.80, 1.25, mirror=True)
spell('water_b2', [(POINT, 0.42, 1.40)], 0.80, 1.25)
spell('water_c', [(PUSH2, 0.20, 1.70)], 0.94, 1.10, after=0.35)
spell('water_c2', [(PUSH2, 0.20, 1.70)], 0.94, 1.10, after=0.35)
spell('water_bolt', [(WHIRL, 0.10, 1.20)], 0.52, 1.05, mirror=True, after=0.38, base='water_c')
spell('water_bolt2', [(WHIRL, 0.10, 1.20)], 0.52, 1.05, after=0.38, base='water_c2')
spell('water_wide', [(CIRCLE, 0.45, 2.35)], 1.42, 1.10, mirror=True, after=0.45)
spell('water_wide2', [(CIRCLE, 0.45, 2.35)], 1.42, 1.10, after=0.45)
spell('water_wave', [(BURST, 0.75, 2.55)], 1.76, 1.00, after=0.40, base='water_wide')
spell('water_wave2', [(BURST, 0.75, 2.55)], 1.76, 1.00, after=0.40, base='water_wide2')
spell('water_ult', [(WHEEL, 0.15, 2.40)], 1.25, 0.80, mirror=True, after=0.60)
spell('water_ult2', [(WHEEL, 0.15, 2.40)], 1.25, 0.80, after=0.60)

# Wind: the gusts are three cutting sweeps of the hand, the blade one wide turning cut, the cyclone a
# whirl off one leg, the fury a flurry of strikes.
spell('wind_a', [(TRI, 0.40, 1.22)], 0.75, 1.30, mirror=True, after=0.22)
spell('wind_b', [(TRI, 1.05, 2.00)], 1.52, 1.30, mirror=True, after=0.22)
spell('wind_b2', [(TRI, 1.05, 2.00)], 1.52, 1.30, after=0.22)
spell('wind_c', [(TRI, 1.85, 2.70)], 2.23, 1.25, mirror=True, after=0.30)
spell('wind_c2', [(TRI, 1.85, 2.70)], 2.23, 1.25, after=0.30)
spell('wind_bolt', [(LEFTCUT, 0.45, 1.90)], 1.15, 1.20, mirror=True, after=0.35, base='wind_c')
spell('wind_bolt2', [(LEFTCUT, 0.45, 1.90)], 1.15, 1.20, after=0.35, base='wind_c2')
spell('wind_wide', [(AXESPIN, 0.15, 1.75)], 0.97, 1.05, mirror=True, after=0.40)
spell('wind_wide2', [(AXESPIN, 0.15, 1.75)], 0.97, 1.05, after=0.40)
spell('wind_wave', [(STRAIGHTS, 0.28, 1.60)], 1.02, 1.15, mirror=True, after=0.32, base='wind_wide')
spell('wind_wave2', [(STRAIGHTS, 0.28, 1.60)], 1.02, 1.15, after=0.32, base='wind_wide2')
spell('wind_ult', [(FLIP, 0.30, 2.75)], 1.90, 1.05, after=0.45)
spell('wind_ult2', [(FLIP, 0.30, 2.75)], 1.90, 1.05, after=0.45)

# Earth: stones thrown (a pitch, an over-arm hurl, one scooped off the ground), the rockslide shoved
# forward, the quake fist brought down on the ground, the tectonic slam leapt into.
THROW_PITCH, THROW_OVER = 'Lib_baseball_pitching', 'Lib_Over_Shoulder_Throw'
THROW_PICK, THROW_PULL = 'Lib_Female_Crouch_Pick_Throw_Forward', 'Lib_Crouch_Pull_and_Throw'
SHOVE = 'Lib_Crouch_and_Push_Forward'
spell('earth_a', [(THROW_PITCH, 1.05, 2.30)], 1.60, 1.30, mirror=True, after=0.25)
spell('earth_b', [(THROW_OVER, 2.95, 3.95)], 3.47, 1.25, mirror=True, after=0.25)
spell('earth_b2', [(THROW_OVER, 2.95, 3.95)], 3.47, 1.25, after=0.25)
spell('earth_c', [(THROW_PICK, 1.15, 3.05)], 2.38, 1.25, mirror=True, after=0.35)
spell('earth_c2', [(THROW_PULL, 2.45, 4.10)], 3.48, 1.20, after=0.35)
spell('earth_bolt', [(PALM, 1.00, 3.00)], 1.92, 1.05, mirror=True, after=0.40, base='earth_c')
spell('earth_bolt2', [(SHOVE, 0.90, 2.60)], 1.55, 1.30, after=0.40, base='earth_c2')
spell('earth_wide', [(SLAM, 1.00, 2.75)], 1.66, 1.05, mirror=True, after=0.45)
spell('earth_wide2', [(SLAM, 1.00, 2.75)], 1.66, 1.05, after=0.45)
spell('earth_wave', [(LEAP, 0.20, 2.25)], 1.65, 1.00, mirror=True, after=0.45, base='earth_wide')
spell('earth_wave2', [(LEAP, 0.20, 2.25)], 1.65, 1.00, after=0.45, base='earth_wide2')
spell('earth_ult', [(WC1, 1.30, 3.25)], 2.47, 0.85, after=0.55)
spell('earth_ult2', [(WC1, 1.30, 3.25)], 2.47, 0.85, after=0.55)

# Only the moves Cameron rejected are built (29 Nov 2026): the starting sword, the four greatsword moves on the
# comparison page, the spells and the mage's staff. The rest above are drafts: not asked for, so every other
# weapon keeps its own moves. Build one of them only when it's asked for, by adding it here.
# 30 Nov 2026 (Cameron, the gameplay pass): the 33 drafts for the other weapons are built too.
WANTED = ('sw_', 'gs_mt_talho', 'gs_mt_reves', 'gs_mt_altibaxo', 'gs_zw_overhead', 'mag_', 'stf_cast_',
          'gs_zw_sweep', 'gs_sp_', 'ls_', 'kat_', 'ax_', 'mh_', 'stf_qs_', 'stf_bo_', 'fst_')
MOVES = [m for m in MOVES if m['name'].startswith(WANTED)]


def rot(m): return m / np.linalg.norm(m, axis=0)
def smooth(x): return P.smooth(x)


class Performance:
    """Samples a clip as local poses, mirrored left for right if asked."""
    def __init__(self, rig, bind):
        self.rig, self.bind, self.cache = rig, bind, {}
        self.other = {}
        for n, i in rig.index.items():
            if n and n.startswith('Left') and 'Right' + n[4:] in rig.index:
                self.other[n] = 'Right' + n[4:]; self.other['Right' + n[4:]] = n

    def at(self, name, t, mirror):
        if name not in self.cache:
            c = P.Clip(self.rig, name)
            P.unflip(self.rig, c)
            self.cache[name] = c
        L = self.cache[name].pose(t)
        if not mirror: return L
        rig, B = self.rig, self.bind
        X = np.diag([-1.0, 1.0, 1.0])
        rig.set_local(L)
        turn = {n: X @ rot(rig.W[rig.index[n]][:3, :3]) @ rot(B[n][:3, :3]).T @ X for n in B if n in rig.index}
        hips = rig.pos('Hips') * [-1, 1, 1]
        rig.set_local({i: [rig.base[i][0].copy(), rig.base[i][1].copy(), rig.base[i][2]] for i in rig.order})
        h = rig.index['Hips']
        rig.L[h][0] = (np.linalg.inv(rig.W[rig.parent[h]]) @ np.append(hips, 1))[:3]
        rig.solve()
        for i in rig.order:
            n = rig.nodes[i].get('name')
            if n not in turn: continue
            o = self.other.get(n, n)
            W = rig.W[i].copy()
            W[:3, :3] = turn[o] @ rot(B[n][:3, :3]) * np.linalg.norm(W[:3, :3], axis=0)
            rig.set_world(n, W)
        return {i: [v[0].copy(), v[1].copy(), v[2]] for i, v in rig.L.items()}


def rolled(R, sock, grip, a):
    """Where the left hand goes: as the weapon's held, rolled by `a` round its handle (R: the right hand)."""
    L = R @ grip
    W = R @ sock
    y, o = G.unit(W[:3, 1]), W[:3, 3]
    Q = G.axis_angle(y, a)
    out = L.copy()
    out[:3, :3] = Q @ L[:3, :3]
    out[:3, 3] = o + Q @ (L[:3, 3] - o)
    return out


def blend(a, b, f):
    return {i: [a[i][0] * (1 - f) + b[i][0] * f, G.nlerp(a[i][1], b[i][1], f), a[i][2]] for i in a}


class Frames:
    """Poses as a polish.Clip, for its fixes."""
    def __init__(self, rig, times, poses):
        self.times, self.length = times, float(times[-1])
        self.Q = {j: np.array([p[j][1] for p in poses]) for j in rig.order}
        self.T = {j: np.array([p[j][0] for p in poses]) for j in rig.order}
        self.align()
    align = P.Clip.align

    def poses(self, rig):
        return [{j: [self.T[j][k].copy(), G.unit(self.Q[j][k]), rig.base[j][2]] for j in rig.order} for k in range(len(self.times))]


def steady(rig, times, poses, limit=40.0):
    """Takes out the turns made in a single frame: forearms keep their hands' place; any other joint is eased."""
    f = Frames(rig, times, poses)
    P.unflip(rig, f)
    for j in rig.order:
        if j in rig.joints: P.even(f.Q[j], limit)
    f.align()
    return f.poses(rig)


def bow(rig, times, poses, blow, body_len, trunk, dip, arm):
    """Bends the body into a blow: the trunk bows forward (most in the lower back, the head kept up a little), the
    hips sink by `dip` on bent knees with the feet where they were, and the right arm comes down by `arm` degrees.
    In over the 0.35 s before the blow, out by the end of the performance."""
    out = []
    for t, L in zip(times, poses):
        if t >= body_len: out.append(L); continue
        k = smooth(min(1.0, max(0.0, (t - (blow - 0.35)) / 0.35))) * (1.0 - smooth(min(1.0, max(0.0, (t - blow - 0.10) / max(0.1, body_len - blow - 0.10)))))
        L = {j: [v[0].copy(), v[1].copy(), v[2]] for j, v in L.items()}
        rig.set_local(L)
        if k < 1e-3: out.append(L); continue
        feet = {s: rig.W[rig.index[s + 'Foot']].copy() for s in SIDES}
        side = G.unit(rig.pos('RightUpLeg') - rig.pos('LeftUpLeg'))
        side = G.unit(side - (side @ UP) * UP)
        toes = sum(rig.pos(s + 'ToeBase') - rig.pos(s + 'Foot') for s in SIDES) * [1, 0, 1]
        fwd = G.unit(np.cross(side, UP))
        if fwd @ toes < 0: fwd = -fwd
        def bowed(name, deg):
            # the turn about the body's side axis that takes the joint's top forward (back for a negative one)
            for sgn in (1.0, -1.0):
                R = G.axis_angle(side, sgn * math.radians(abs(deg)))
                if (R @ UP) @ fwd > 0: return R if deg >= 0 else R.T
        h = rig.index['Hips']
        L[h][0] = L[h][0] + np.linalg.inv(rig.W[rig.parent[h]][:3, :3]) @ (-UP * dip * k)
        rig.solve()
        for name, part in (('Spine', 0.45), ('Spine01', 0.35), ('Spine02', 0.20)):
            rig.turn(name, bowed(name, trunk * part * k))
        rig.turn('Head', bowed('Head', -trunk * 0.35 * k))
        # the sword arm down: about the axis across the arm's line and up, so it sinks whichever way it points
        sh = rig.pos('RightArm'); hand = rig.pos('RightHand')
        ax = np.cross(hand - sh, UP)
        if np.linalg.norm(ax) > 1e-3: rig.turn('RightArm', G.axis_angle(G.unit(ax), -math.radians(arm * k)))
        for s in SIDES:
            knee = rig.pos(s + 'Leg').copy()
            mid = (rig.pos(s + 'UpLeg') + feet[s][:3, 3]) / 2
            G.solve_leg(rig, s, feet[s], mid + G.unit((knee - mid) + fwd * 0.02) * 0.6)   # the knee kept in its own plane (no flip)
        out.append({j: [v[0].copy(), v[1].copy(), v[2]] for j, v in rig.L.items()})
    return out


def build(rig, perf, m, old_extras, old_len, grip, sock):
    hips = rig.index['Hips']
    inv_parent = None
    ev = old_extras.get('events', [])
    get = lambda n: sorted(e['t'] for e in ev if e['name'] == n)
    old_open, old_close, old_cancel = get('hit_open'), get('hit_close'), get('cancel_open')
    blows = [b if isinstance(b, tuple) else (len(m['src']) - 1, b) for b in m['blows']]
    span = [b - a for _, a, b in m['src']]
    # Where each stretch starts in performed seconds, the joins overlapping.
    starts = [0.0]
    for s in span[:-1]: starts.append(starts[-1] + s - JOIN)
    perf_len = starts[-1] + span[-1]
    perf_blow = [starts[k] + b - m['src'][k][1] for k, b in blows]
    perf_cancel = min(perf_len, perf_blow[-1] + m['after'])
    rate = m['rate']
    if rate is None:
        want = old_cancel[-1] if old_cancel else old_len * 0.7
        rate = min(1.5, max(0.8, perf_cancel / want))
    body_len = perf_len / rate
    length = body_len + TAIL
    new_blow = [b / rate for b in perf_blow]
    cancel = perf_cancel / rate
    times = np.arange(0.0, length + 1e-6, 1 / FPS)
    read = P.retime(body_len, new_blow, dict(snap=0.15, width=0.09))

    # The performance: its stretches, the hips' travel running on from one to the next.
    def place(L):
        rig.set_local(L)
        return rig.pos('Hips').copy()
    offs = [None] * len(span)
    p0 = place(perf.at(m['src'][0][0], m['src'][0][1], m['mirror']))
    offs[0] = -p0 * [1, 0, 1]
    for k in range(1, len(span)):
        a = place(perf.at(m['src'][k - 1][0], m['src'][k - 1][2] - JOIN / 2, m['mirror'])) + offs[k - 1]
        b = place(perf.at(m['src'][k][0], m['src'][k][1] + JOIN / 2, m['mirror']))
        offs[k] = (a - b) * [1, 0, 1]
    def stretch(k, t):
        L = perf.at(m['src'][k][0], min(m['src'][k][2], m['src'][k][1] + t), m['mirror'])
        rig.set_local(L)
        L[hips][0] = L[hips][0] + np.linalg.inv(rig.W[rig.parent[hips]][:3, :3]) @ offs[k]
        return L
    def performed(pt):
        k = max(i for i in range(len(starts)) if pt >= starts[i] - 1e-9)
        L = stretch(k, pt - starts[k])
        if k and pt - starts[k] < JOIN:
            L = blend(stretch(k - 1, pt - starts[k - 1]), L, smooth((pt - starts[k]) / JOIN))
        return L

    poses = []
    for t in times:
        poses.append(performed(read(min(t, body_len)) * rate if t < body_len else perf_len))
    if m['bend']: poses = bow(rig, times, poses, new_blow[0], body_len, *m['bend'])
    # Into the guard (the idle, for what has none): the trunk and arms ease over, the feet step home one after the other.
    rig.set_local(poses[-1])
    end_hips = rig.pos('Hips').copy()
    foot0 = {s: rig.W[rig.index[s + 'Foot']].copy() for s in SIDES}
    poses = steady(rig, times, poses)
    idle = {i: [v[0].copy(), v[1].copy(), v[2]] for i, v in (rig.local(m['guard'], 0.0) if m['guard'] else rig.local(m['base'] or m['name'], old_len)).items()}      # (the old move's last pose: its style's guard)
    rig.set_local(idle)
    shift = (end_hips - rig.pos('Hips')) * [1, 0, 1]
    idle[hips][0] = idle[hips][0] + np.linalg.inv(rig.W[rig.parent[hips]][:3, :3]) @ shift
    rig.set_local(idle)
    foot1 = {s: rig.W[rig.index[s + 'Foot']].copy() for s in SIDES}
    toe1 = {s: rig.L[rig.index[s + 'ToeBase']][1].copy() for s in SIDES}
    far = {s: np.linalg.norm((foot0[s][:3, 3] - foot1[s][:3, 3])[[0, 2]]) for s in SIDES}
    first = max(SIDES, key=lambda s: far[s])
    tail_from = next((i for i, t in enumerate(times) if t >= body_len), len(times))
    grips = [grip] * len(times)
    if m['two']:
        last = np.linalg.inv(rig.W[rig.index['RightHand']]) @ rig.W[rig.index['LeftHand']]
        size = np.linalg.norm(grip[:3, 0])
        q0, q1 = G.m_to_quat(rot(grip[:3, :3])), G.m_to_quat(rot(last[:3, :3]))
        for i in range(tail_from, len(times)):
            u = smooth((times[i] - body_len) / TAIL)
            M = np.eye(4); M[:3, :3] = G.quat_to_m(G.nlerp(q0, q1, u)) * size
            M[:3, 3] = grip[:3, 3] * (1 - u) + last[:3, 3] * u
            grips[i] = M

    def raised(H):
        """The hand turned so the weapon's far end stays out of the ground, and how far under it was."""
        if not m['tip']: return H, 0.0
        W = H @ sock
        y, o = G.unit(W[:3, 1]), W[:3, 3]
        end = (o + y * m['tip'])[1]
        if end >= 0.03: return H, 0.0
        want_y = min(1.0, max(-1.0, (0.03 - o[1]) / m['tip']))
        # (A weapon near straight down is turned out ahead of the hand, not to whichever side it happens to be.)
        flat = y * [1, 0, 1] + 0.6 * min(1.0, (0.03 - end) / 0.15) * G.unit((o - rig.pos('Hips')) * [1, 0, 1])
        flat = G.unit(flat) if np.linalg.norm(flat) > 1e-4 else np.array([0, 0, 1.0])
        H = H.copy()
        H[:3, :3] = G.rot_between(y, flat * math.sqrt(max(0.0, 1 - want_y ** 2)) + UP * want_y) @ H[:3, :3]
        return H, end

    # The hands, and what they hold.
    hold = [None] * len(times)
    lift = np.zeros(len(times))
    pull = np.zeros((len(times), 3))
    reach_L = 0.0
    for i, t in enumerate(times):
        if i >= tail_from:
            u = (t - body_len) / TAIL
            poses[i] = blend(poses[tail_from - 1], idle, smooth(u))
        rig.set_local(poses[i])
        if i >= tail_from:
            u = (t - body_len) / TAIL
            for s in SIDES:
                v = smooth(min(1.0, max(0.0, (u - (0.0 if s == first else 0.42)) / 0.58)))
                T = foot0[s].copy()
                T[:3, 3] = foot0[s][:3, 3] * (1 - v) + foot1[s][:3, 3] * v + UP * 0.07 * math.sin(math.pi * v) * min(1.0, far[s] / 0.2)
                q = G.nlerp(G.m_to_quat(rot(foot0[s][:3, :3])), G.m_to_quat(rot(foot1[s][:3, :3])), v)
                T[:3, :3] = G.quat_to_m(q) * np.linalg.norm(T[:3, :3], axis=0)
                knee = rig.pos(s + 'Leg').copy()
                mid = (rig.pos(s + 'UpLeg') + T[:3, 3]) / 2
                # the knee kept in its own plane: a fixed bias here flipped knees for a frame (15 Dec 2026)
                toe = G.unit((knee - mid) + np.array([0.0, 0.0, 0.02]))
                G.solve_leg(rig, s, T, mid + toe * 0.6)
            poses[i] = {j: [v[0].copy(), v[1].copy(), v[2]] for j, v in rig.L.items()}
        if m['two']:
            reach_L = reach_L or (np.linalg.norm(rig.pos('LeftForeArm') - rig.pos('LeftArm')) + np.linalg.norm(rig.pos('LeftHand') - rig.pos('LeftForeArm')))
            want = (raised(rig.W[rig.index['RightHand']])[0] @ grips[i])[:3, 3]
            d = want - rig.pos('LeftArm')
            far_by = np.linalg.norm(d) - reach_L * 0.96
            if far_by > 0: pull[i] = -G.unit(d) * far_by
    if m['two']:
        for c in range(3): pull[:, c] = P_blur(pull[:, c], 0.05)
        for _ in range(8):                                      # (the blur lets a little of the reach go: taken back)
            more = np.zeros_like(pull)
            for i in range(len(times)):
                rig.set_local(poses[i])
                R = rig.W[rig.index['RightHand']].copy(); R[:3, 3] += pull[i]
                d = (raised(R)[0] @ grips[i])[:3, 3] - rig.pos('LeftArm')
                far_by = np.linalg.norm(d) - reach_L * 0.985
                if far_by > 0: more[i] = -G.unit(d) * far_by
            if np.abs(more).max() < 0.002: break
            for c in range(3): more[:, c] = P_blur(more[:, c], 0.025) * 1.25
            pull += more

    copy_of = lambda L: {j: [v[0].copy(), v[1].copy(), v[2]] for j, v in L.items()}
    ease = [0.0 if i < tail_from else smooth((t - body_len) / TAIL) for i, t in enumerate(times)]
    low = 0.0
    right = []
    for i in range(len(times)):
        rig.set_local(copy_of(poses[i]))
        R = rig.W[rig.index['RightHand']].copy()
        if m['two']: R[:3, 3] += pull[i] * (1.0 - ease[i])
        if m['tip']:
            R, under = raised(R); low = min(low, under)
        right.append(R)
    if m['two']:
        # Both arms, their elbows chosen over the whole move. The left hand may roll round the handle, as a real
        # one does (unrolled again in the guard).
        hold = [1.0 + 3.0 * u for u in ease]
        turns = np.radians(np.arange(-140, 141, 20))
        left = A.Arm(rig, 'Left', poses)
        def held(i, a): return rolled(right[i], sock, grips[i], a)
        _, which = left.path([np.array([held(i, a) for a in turns]) for i in range(len(times))], hold, 24, turns,
                             [0.6 * np.abs(turns) ** 2 * (1.0 + 60.0 * u) for u in ease])
        rolls = P_blur(turns[which], 0.06) * (1.0 - np.array(ease))
        lefts = [held(i, a) for i, a in enumerate(rolls)]
        left.solve(lefts, hold, FPS)
        rights = A.Arm(rig, 'Right', poses)
        rights.solve(right, hold, FPS)

    out, short, bend, clear = [], 0.0, 0.0, 9.0
    for i, t in enumerate(times):
        rig.set_local(copy_of(poses[i]))
        fade = 1.0 - ease[i]
        if m['two']:
            rights.pose(i, right[i])
            left.pose(i, lefts[i])
            G.unbend(rig, 'Left', fade)
            if fade > 0.99: short = max(short, np.linalg.norm(rig.pos('LeftHand') - lefts[i][:3, 3]))
        elif m['tip']:
            rig.set_world('RightHand', right[i])
        if m['tip'] and t < cancel:
            c, _part = G.clearance(rig, rig.W[rig.index['RightHand']] @ sock)
            clear = min(clear, c)
        if m['two'] and fade > 0.99: bend = max(bend, rig.swing_twist('Left')[0])
        out.append({j: [v[0].copy(), v[1].copy(), v[2]] for j, v in rig.L.items()})
    f = Frames(rig, times, out)
    out = [{j: [v[0], v[1]] for j, v in p.items()} for p in f.poses(rig)]

    # The markers.
    hit = [('hit_open', b - m['window']) for b in new_blow] + [('hit_close', b + m['window']) for b in new_blow]
    if m['tip']: hit += [('trail_on', max(0.0, new_blow[0] - 0.22)), ('trail_off', new_blow[-1] + 0.16)]
    old_mid = [(a + b) / 2 for a, b in zip(old_open, old_close)] or get('cast') or [old_len / 2]
    marks_old = [0.0, old_mid[0], old_mid[-1] + 1e-3, max((old_cancel or [old_len * 0.8])[-1], old_mid[-1] + 2e-3), old_len + 2e-3]
    marks_new = [0.0, new_blow[0], new_blow[-1] + 1e-3, cancel, length]
    keep = [(e['name'], float(np.interp(e['t'], marks_old, marks_new))) for e in ev
            if e['name'] not in ('hit_open', 'hit_close', 'trail_on', 'trail_off', 'cancel_open', 'footstep_l', 'footstep_r')]
    events = keep + hit + [('cancel_open', cancel)]
    feet = {s: [] for s in SIDES}
    for fr in out[::2]:
        rig.set_local({j: [v[0], v[1], rig.base[j][2]] for j, v in fr.items()})
        for s in SIDES: feet[s].append(rig.pos(s + 'Foot').copy())
    for s, name in (('Left', 'footstep_l'), ('Right', 'footstep_r')):
        f = np.array(feet[s]); floor = f[:, 1].min(); moving, last = False, -1.0
        for k in range(1, len(f)):
            v = np.linalg.norm(f[k] - f[k - 1]) * FPS / 2; down = f[k][1] < floor + 0.04
            if v > 0.9 and not down: moving = True
            if moving and down and v < 0.4 and times[2 * k] - last > 0.2:
                events.append((name, float(times[2 * k]))); moving = False; last = times[2 * k]
    events.sort(key=lambda e: e[1])
    extras = {k: v for k, v in old_extras.items() if k not in ('events', 'loop')}
    extras.update(events=[{'name': n, 't': round(float(t), 3)} for n, t in events], polished='performed', feet=1)
    travel = end_hips * [1, 0, 1]
    info = dict(rate=rate, length=length, blows=new_blow, cancel=cancel, short=short, low=low, bend=bend, clear=clear,
                travel=(float(travel[2]), float(-travel[0])), pulled=float(np.linalg.norm(pull, axis=1).max()))
    return times, out, extras, info


def P_blur(v, sigma):
    n = int(3 * sigma * FPS) + 1
    w = np.exp(-0.5 * (np.arange(-n, n + 1) / (sigma * FPS)) ** 2); w /= w.sum()
    return np.convolve(np.pad(v, n, mode='edge'), w, 'valid')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('body'); ap.add_argument('out')
    ap.add_argument('--only'); ap.add_argument('--table'); ap.add_argument('--sockets')
    a = ap.parse_args()
    g = Glb(a.body)
    rig = G.Rig(g)
    had = [x['name'] for x in g.json['animations']]
    for src in library.SOURCES: library.add(g, rig, src)
    # The library's feet, as the rest of the body's clips were done (feet_flat.py).
    rig = G.Rig(g)
    legs = F.Legs(rig)
    legs.rest()
    rest = {}
    for s in SIDES:
        v = legs.pos(s + 'ToeBase') - legs.pos(s + 'Foot')
        rest[s] = (F.pitch(v), float(legs.pos(s + 'ToeBase')[1]), F.turn_of(legs, s + 'ToeBase'), v.copy())
    for anim in g.json['animations']:
        if not anim['name'].startswith('Lib_'): continue
        got = F.plant(rig, legs, rest, anim['name'], [], own_knees=True)
        if got is None: continue
        times, rows = got
        tin = g.append([float(t) for t in times], 5126, 'SCALAR')
        for (j, p), r in rows.items():
            acc = g.append([tuple(float(x) for x in v) for v in r], 5126, 'VEC4' if p == 'rotation' else 'VEC3')
            anim['samplers'].append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
            c = next((c for c in anim['channels'] if c['target'].get('node') == j and c['target']['path'] == p), None)
            if c is None: c = {'target': {'node': j, 'path': p}}; anim['channels'].append(c)
            c['sampler'] = len(anim['samplers']) - 1
    rig = G.Rig(g)
    sj = json.load(open(a.sockets or a.body.replace('.glb', '_sockets.json')))
    sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T
    perf = Performance(rig, library.bind(g, rig))
    only = tuple(a.only.split(',')) if a.only else None
    table, results = {}, []
    print('%-24s %5s %5s %13s %6s | %12s | %5s %5s %5s %5s' % ('move', 'len', 'rate', 'blows', 'cancel', 'travel f,r', 'pull', 'short', 'wrist', 'clear'))
    for m in MOVES:
        if only and not m['name'].startswith(only): continue
        was = m['base'] if m['base'] and m['name'] not in rig.anims else m['name']   # a new move reads its base's
        if was not in rig.anims: print('no old', m['name']); continue
        old = rig.anims[was]
        old_len = rig.channels(was)[1]
        extras = copy.deepcopy(old.get('extras', {}))
        grip = None
        if m['two']:
            # How the old move held it as its first blow landed.
            o = [e['t'] for e in extras['events'] if e['name'] in ('hit_open', 'hit_close')]
            rig.set_local(rig.local(was, sum(sorted(o)[:2]) / 2))
            grip = np.linalg.inv(rig.W[rig.index['RightHand']]) @ rig.W[rig.index['LeftHand']]
        times, out, ex, info = build(rig, perf, m, extras, old_len, grip, sock)
        results.append((m['name'], times, out, ex, was))
        table[m['name']] = dict(blows=[round(b, 3) for b in info['blows']], cancel=round(info['cancel'], 3), length=round(info['length'], 3),
                                old_cancel=next((e['t'] for e in extras['events'][::-1] if e['name'] == 'cancel_open'), None),
                                travel=[round(x, 2) for x in info['travel']])
        print('%-24s %5.2f %5.2f %13s %6.2f | %+5.2f %+5.2f m | %4.0f %5.1f %5.0f %5.2f%s' % (
            m['name'], info['length'], info['rate'], ' '.join('%.2f' % b for b in info['blows']), info['cancel'], *info['travel'],
            info['pulled'] * 100, info['short'] * 100, info['bend'], info['clear'],
            ('  SHORT' if info['short'] > 0.02 else '') + ('  (was %.2f m underground)' % info['low'] if info['low'] < -0.05 else '')), flush=True)
    for name, times, out, ex, was in results:
        c = P.Clip(rig, was)
        c.animated = [j for j in rig.order if j in rig.joints]
        c.moved = [rig.index['Hips']]
        P.put(g, rig, c, times, out, ex, name, name in had)
    built = {r[0] for r in results}
    g.json['animations'] = [x for x in g.json['animations'] if x['name'] in had or x['name'] in built]
    G.compact(g)
    g.save(a.out)
    if a.table: json.dump(table, open(a.table, 'w'), indent=1)
    print('%d moves built' % len(results))


if __name__ == '__main__':
    main()
