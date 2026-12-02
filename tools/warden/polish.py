"""Takes the stiffness out of finished clips (Cameron, 29 Nov 2026: "make the sword animations more sharper
and less stiff to make it look natural ... sharpen up the spell animations").

What was measured on them (docs/CINEMATIC.md section L):
  - the forearm spun half a turn in one frame in a third of the weapon clips and most of the spells: it
    takes half the hand's roll, and that roll wraps from 180 to -180 (unflip() mends clips already made;
    gs_styles.py follows the roll round now);
  - every joint was fastest in the same frame, so the body moved as one piece;
  - the engine's cinematic timing was fastest just before the blow and ordinary through it;
  - the wind-ups stood dead still for up to half a second;
  - clips are 30 frames a second, five or six for a whole cut.
So each move is laid out again at 60 frames a second, with
  timing    quickest as the blow lands (its moment doesn't shift), slower before and after;
  overlap   the hips lead, then the spine, the chest, the arm, the forearm, the hand;
  coil      the trunk goes on winding up until the blow, then carries past it and comes back;
  weight    the hips sink into the blow and rebound; the feet stay exactly where they were (leg IK);
  springs   the head, the free arm and the wrists overshoot and settle.
Both hands stay on a two-handed weapon. Starts and ends are unchanged, so moves still meet their guards;
so are all the markers. A polished clip carries extras "polished": the engine plays it as it is.

Three styles (STYLES): crisp, flowing, heavy. Run on a body whose clips are NOT polished (marked ones are
refused: polishing twice doubles everything).

Usage: python polish.py <body.glb> <out.glb> --clips sw_,mag_ [--style crisp] [--keep-as @B]
  --style S          rewrites each clip in style S
  --keep-as SUFFIX   leaves the clip and adds the polished one beside it, as name+SUFFIX (to compare)
  --unflip-only      only mends the forearms (every weapon's clips can have this)
"""
import argparse, copy, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G

FPS = 60.0
UP = np.array([0.0, 1.0, 0.0])
SIDES = ('Left', 'Right')
TWO_HANDED = ('gs_', 'ls_', 'kat_', 'stf_', 'spr_', 'ax_dane', 'mh_great', 'mh_poll')

STYLES = {
    # snap, width: how much quicker than the rest the blow is, and for how long (s). lead: how far ahead of
    # the arm each joint runs (s; the forearm and hand behind it). coil, over: degrees the trunk winds up and
    # carries past. sink, bounce: metres. spring: how quick (rad/s) and how damped (1: no overshoot).
    'crisp':   dict(snap=1.5, width=0.075, lead=(0.055, 0.038, 0.020, -0.014, -0.030), coil=6, over=5, lean=3, sink=0.016, bounce=0.006, spring=(24, 0.72)),
    'flowing': dict(snap=0.7, width=0.120, lead=(0.095, 0.066, 0.034, -0.026, -0.056), coil=9, over=10, lean=4, sink=0.026, bounce=0.010, spring=(13, 0.52)),
    'heavy':   dict(snap=2.3, width=0.065, lead=(0.075, 0.052, 0.026, -0.020, -0.044), coil=13, over=7, lean=7, sink=0.045, bounce=0.016, spring=(17, 0.62)),
}


def smooth(x): x = min(1.0, max(0.0, x)); return x * x * (3 - 2 * x)
def rot(m): return m / np.linalg.norm(m, axis=0)


def turn_about(R, axis):
    """How far a rotation turns about an axis (degrees, signed)."""
    q = G.m_to_quat(R)
    if q[3] < 0: q = -q
    return math.degrees(2 * math.atan2(float(q[:3] @ axis), float(q[3])))


def angle(R): return math.degrees(math.acos(max(-1.0, min(1.0, (np.trace(R) - 1) / 2))))


class Clip:
    """Every joint's local turns through a clip, sampled smoothly between its frames."""
    def __init__(self, rig, name):
        self.rig, self.name = rig, name
        ch, self.length = rig.channels(name)
        self.times = max((v[0] for v in ch.values()), key=len)
        self.animated = sorted({j for j, p in ch if p == 'rotation' and j in rig.base and j in rig.order})
        self.moved = sorted({j for j, p in ch if p == 'translation' and j in rig.order})
        frames = [rig.local(name, t) for t in self.times]
        self.Q = {j: np.array([f[j][1] for f in frames]) for j in rig.order}
        self.T = {j: np.array([f[j][0] for f in frames]) for j in rig.order}
        self.align()

    def align(self):
        for j, q in self.Q.items():
            for k in range(1, len(q)):
                if q[k] @ q[k - 1] < 0: q[k] = -q[k]

    def _at(self, V, t):
        ts = self.times
        t = min(max(t, ts[0]), ts[-1])
        i = int(np.clip(np.searchsorted(ts, t, side='right') - 1, 0, len(ts) - 2))
        h = ts[i + 1] - ts[i]
        u = (t - ts[i]) / max(h, 1e-9)
        p1, p2 = V[i], V[i + 1]
        p0, p3 = V[max(0, i - 1)], V[min(len(V) - 1, i + 2)]
        m1 = (p2 - p0) * 0.5; m2 = (p3 - p1) * 0.5
        return (2*u**3 - 3*u**2 + 1) * p1 + (u**3 - 2*u**2 + u) * m1 + (-2*u**3 + 3*u**2) * p2 + (u**3 - u**2) * m2

    def pose(self, t, shift=None):
        """Local pose at clip time t; shift: {joint: seconds later (+) or earlier it's read}."""
        out = {}
        for j in self.rig.order:
            tj = t + (shift.get(j, 0.0) if shift else 0.0)
            out[j] = [self._at(self.T[j], tj), G.unit(self._at(self.Q[j], tj)), self.rig.base[j][2]]
        return out


def unflip(rig, clip):
    """Takes out the half turns a forearm makes in one frame (the hand keeps its place and turn exactly).
    Returns how many there were."""
    n = 0
    for side in SIDES:
        f, h = rig.index[side + 'ForeArm'], rig.index[side + 'Hand']
        owed, prev = 0.0, None
        fixed = []
        for k in range(len(clip.times)):
            L = {j: [clip.T[j][k].copy(), clip.Q[j][k].copy(), rig.base[j][2]] for j in rig.order}
            rig.set_local(L)
            F, H = rig.W[f].copy(), rig.W[h].copy()
            axis = G.unit(rig.pos(side + 'Hand') - rig.pos(side + 'ForeArm'))
            R = rot(F[:3, :3])
            if prev is not None:
                # Carry last frame's forearm to this frame's direction, then see how it has rolled.
                carried = G.rot_between(prev[1], axis) @ prev[0]
                rolled = turn_about(R @ carried.T, axis)
                if abs(rolled) > 100.0:
                    owed -= 180.0 * (1 if rolled > 0 else -1)
                    n += 1
            prev = (R, axis)
            fixed.append((owed, F, H, axis))
        if not any(abs(o) > 1 for o, *_ in fixed): continue
        # The first frame stays as it was, and so must the last (the next move's blend would spin it): what's
        # still owed at the end, whole turns aside, rolls back over the recovery.
        end = (fixed[-1][0] + 180.0) % 360.0 - 180.0
        if abs(end) < 1e-6 or abs(fixed[-1][0] % 360.0) < 1e-6: end = 0.0
        back = clip.length - min(0.6, 0.45 * clip.length)
        for k, (o, F, H, axis) in enumerate(fixed):
            o -= end * smooth((clip.times[k] - back) / (clip.length - back))
            if abs(o % 360.0) < 1e-6: continue
            L = {j: [clip.T[j][k].copy(), clip.Q[j][k].copy(), rig.base[j][2]] for j in rig.order}
            rig.set_local(L)
            W = F.copy(); W[:3, :3] = G.axis_angle(axis, math.radians(o)) @ F[:3, :3]
            rig.set_world(side + 'ForeArm', W)
            rig.set_world(side + 'Hand', H)
            clip.Q[f][k] = rig.L[f][1]; clip.Q[h][k] = rig.L[h][1]
    clip.align()
    return n


def even(q, limit, stands_out=2.0):
    """Eases the jumps in a run of turns: a step over `limit` degrees, more than `stands_out` times as far as the steps
    two either side (a fast cut is fast for several frames). Returns which frames changed."""
    changed = np.zeros(len(q), bool)
    for _ in range(4):
        for i in range(1, len(q)):
            if q[i] @ q[i - 1] < 0: q[i] = -q[i]
        step = np.array([2 * math.degrees(math.acos(min(1.0, abs(float(x @ y))))) for x, y in zip(q[:-1], q[1:])])
        near = np.array([max([step[i] for i in (k - 2, k + 2) if 0 <= i < len(step)] or [0]) for k in range(len(step))])
        bad = np.nonzero((step > limit) & (step > stands_out * near))[0]
        if not len(bad): break
        for k in bad:
            lo, hi = max(0, k - 2), min(len(q) - 1, k + 3)
            for i in range(lo + 1, hi):
                u = smooth((i - lo) / (hi - lo))
                q[i] = G.nlerp(q[lo], q[hi], u)
                changed[i] = True
    return changed


def calm(rig, clip, limit=48.0):
    """Eases what still jumps once the half turns are out, the hands' paths kept exactly (a first go
    eased the arms' joints freely, and hands left the weapon, up to half a metre through a blow):
      - a hand's own turn, where it jumps (on a two-handed weapon the left goes round with the right)
      - the shoulder and elbow behind a hand that doesn't
    The first and last frames stay as they are. Returns how many frames changed."""
    n = len(clip.times)
    two = clip.name.startswith(TWO_HANDED)
    frames = [{j: [clip.T[j][k].copy(), clip.Q[j][k].copy(), rig.base[j][2]] for j in rig.order} for k in range(n)]
    hands = {s: [] for s in SIDES}
    for L in frames:
        rig.set_local({j: [v[0].copy(), v[1].copy(), v[2]] for j, v in L.items()})
        for s in SIDES: hands[s].append(rig.W[rig.index[s + 'Hand']].copy())
    redo = {s: np.zeros(n, bool) for s in SIDES}
    def turns(s): return np.array([G.m_to_quat(rot(H[:3, :3])) for H in hands[s]])
    def set_turn(s, k, q): hands[s][k][:3, :3] = G.quat_to_m(G.unit(q)) * np.linalg.norm(hands[s][k][:3, :3], axis=0)
    q = turns('Right')
    moved = even(q, limit)
    for k in np.nonzero(moved)[0]:
        if two:      # the left hand holds the weapon the right one turns
            grip = np.linalg.inv(hands['Right'][k]) @ hands['Left'][k]
            set_turn('Right', k, q[k])
            hands['Left'][k] = hands['Right'][k] @ grip
            redo['Left'][k] = True
        else: set_turn('Right', k, q[k])
        redo['Right'][k] = True
    q = turns('Left')
    for k in np.nonzero(even(q, limit))[0]:
        set_turn('Left', k, q[k]); redo['Left'][k] = True
    for s in SIDES:
        for part in ('Arm', 'ForeArm'):
            j = rig.index[s + part]
            redo[s] |= even(clip.Q[j], limit)
        redo[s][0] = redo[s][-1] = False
    count = 0
    for k in range(n):
        if not any(redo[s][k] for s in SIDES): continue
        count += 1
        rig.set_local({j: [clip.T[j][k].copy(), clip.Q[j][k].copy(), rig.base[j][2]] for j in rig.order})
        for s in SIDES:
            if not redo[s][k]: continue
            reach(rig, s, hands[s][k])
            for part in ('Arm', 'ForeArm', 'Hand'): clip.Q[rig.index[s + part]][k] = rig.L[rig.index[s + part]][1]
    clip.align()
    return count


def empty_hands(name):
    """The hands with nothing in them: no weapon or grip to keep to."""
    if name.startswith('sw_'): return ['Left']
    if name.startswith('mag_'):                  # (the left casts, the right holds the weapon; both for empty hands)
        return list(SIDES) if name.endswith('2') or name in ('mag_fire_cross', 'mag_fire_twin') else ['Left']
    return []


def loosen(rig, clip, limit=34.0):
    """Eases an empty hand's whole arm, joint by joint, its path too."""
    n = 0
    for s in empty_hands(clip.name):
        for part in ('Arm', 'ForeArm', 'Hand'): n += int(even(clip.Q[rig.index[s + part]], limit, 1.25).sum())
    clip.align()
    return n


def reach(rig, side, hand):
    """Puts a hand at `hand` (its place and turn) by bending the arm as little as it can, the elbow kept
    the way it points. (Not Rig.arm: that rolls the forearm afresh, either way round.)"""
    ua, fa, hd = (side + n for n in ('Arm', 'ForeArm', 'Hand'))
    s, e, w = rig.pos(ua).copy(), rig.pos(fa).copy(), rig.pos(hd).copy()
    L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
    d = hand[:3, 3] - s
    dl = min(max(np.linalg.norm(d), abs(L1 - L2) + 1e-4), (L1 + L2) * 0.999)
    n = G.unit(d)
    a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl)
    h = math.sqrt(max(0.0, L1 * L1 - a * a))
    # The elbow, carried round with the turn from where the hand was to where it goes.
    out = G.rot_between(w - s, d) @ (e - s)
    u = out - (out @ n) * n
    e2 = s + n * a + (G.unit(u) if np.linalg.norm(u) > 1e-6 else UP) * h
    W = rig.W[rig.index[ua]].copy(); W[:3, :3] = G.rot_between(e - s, e2 - s) @ W[:3, :3]; rig.set_world(ua, W)
    e, w = rig.pos(fa).copy(), rig.pos(hd).copy()
    W = rig.W[rig.index[fa]].copy(); W[:3, :3] = G.rot_between(w - e, s + n * dl - e) @ W[:3, :3]; rig.set_world(fa, W)
    W = rig.W[rig.index[hd]].copy(); W[:3, :3] = hand[:3, :3]; rig.set_world(hd, W)


def retime(length, blows, st):
    """clip time -> the time its pose is read at: quickest at each blow, whose own moment stays put."""
    fine = np.linspace(0, length, max(8, int(length * 480)))
    speed = np.ones_like(fine)
    for b in blows: speed += st['snap'] * np.exp(-((fine - b) / st['width']) ** 2)
    total = np.concatenate([[0], np.cumsum((speed[1:] + speed[:-1]) / 2 * np.diff(fine))])
    marks = [0.0] + [b for b in blows if 0.05 < b < length - 0.05] + [length]
    at = np.interp(marks, fine, total)
    out = np.zeros_like(fine)
    for k in range(len(marks) - 1):
        m = (fine >= marks[k] - 1e-9) & (fine <= marks[k + 1] + 1e-9)
        out[m] = marks[k] + (total[m] - at[k]) / max(1e-9, at[k + 1] - at[k]) * (marks[k + 1] - marks[k])
    return lambda t: float(np.interp(t, fine, out))


def spring(qs, w, z, mix):
    """Follows a joint's turns on a damped spring (read ahead by the spring's own lag, so it isn't late)."""
    steps, dt = 4, 1.0 / (FPS * 4)
    lag = int(round(2 * z / w * FPS * 0.75))
    q, v = qs[0].copy(), np.zeros(3)
    out = [q.copy()]
    for k in range(1, len(qs)):
        goal = qs[min(len(qs) - 1, k + lag)]
        for _ in range(steps):
            R = G.quat_to_m(goal) @ G.quat_to_m(q).T
            d = G.m_to_quat(R)
            if d[3] < 0: d = -d
            s = np.linalg.norm(d[:3])
            pull = d[:3] / s * 2 * math.atan2(s, d[3]) if s > 1e-9 else np.zeros(3)
            v = v + (pull * w * w - 2 * z * w * v) * dt
            a = np.linalg.norm(v) * dt
            if a > 1e-9: q = G.unit(G.m_to_quat(G.axis_angle(v, a) @ G.quat_to_m(q)))
        out.append(q.copy())
    return [G.nlerp(a, b, m) for a, b, m in zip(qs, out, mix)]


def polish(rig, clip, extras, st):
    """The clip's poses at 60 frames a second, in style `st`: times, [local pose]."""
    ev = extras.get('events', [])
    opens = sorted(e['t'] for e in ev if e['name'] == 'hit_open')
    closes = sorted(e['t'] for e in ev if e['name'] == 'hit_close')
    blows = [(a + b) / 2 for a, b in zip(opens, closes)]
    if not blows: blows = [e['t'] for e in ev if e['name'] in ('cast', 'release')]
    L = clip.length
    if not blows: return None
    read = retime(L, blows, st)
    times = np.arange(0.0, L + 1e-6, 1 / FPS)
    if times[-1] < L - 1e-4: times = np.append(times, L)
    ix = rig.index
    ends = np.array([smooth(t / 0.14) * smooth((L - t) / 0.22) for t in times])
    h, s1, s2, fa, hd = st['lead']
    ahead = {ix['Hips']: h, ix['Spine']: s1, ix['Spine01']: s1 * 0.8, ix['Spine02']: s2}
    for side in SIDES: ahead[ix[side + 'ForeArm']] = fa; ahead[ix[side + 'Hand']] = hd

    # Which way the trunk goes through the first blow (degrees of yaw).
    def yaw_at(t):
        rig.set_local(clip.pose(t))
        r = rig.pos('RightArm') - rig.pos('LeftArm')
        return math.degrees(math.atan2(r[2], r[0]))
    def way(b):
        d = (yaw_at(min(L, b + 0.10)) - yaw_at(max(0.0, b - 0.16)) + 540) % 360 - 180
        return max(-1.0, min(1.0, d / 30.0))
    ways = [way(b) for b in blows]
    def winding(t):
        """-1 wound right up, +1 carried right past; and the share that's lean."""
        v = lean = 0.0
        for k, b in enumerate(blows):
            before = blows[k - 1] + 0.22 if k else 0.0
            after = blows[k + 1] - 0.14 if k + 1 < len(blows) else L
            a = G.smooth_keys([(before, 0.0), (max(before + 0.02, b - 0.11), -1.0), (b + 0.10, st['over'] / st['coil']),
                               (min(after, b + 0.42), 0.0)], t, 0.0) if before <= t <= min(after, b + 0.42) else 0.0
            v += a * ways[k]; lean += a
        return v, lean
    def weight(t):
        y = 0.0
        for b in blows:
            u = t - b
            y -= st['sink'] * math.exp(-((u - 0.045) / 0.085) ** 2)
            y += st['bounce'] * math.exp(-((u - 0.26) / 0.10) ** 2)
            y += st['bounce'] * 0.8 * math.exp(-((u + 0.24) / 0.10) ** 2)
        return y

    two = clip.name.startswith(TWO_HANDED) and not clip.name.startswith('stf_cast_bolt')
    free = [] if two else [s for s in SIDES if not (s == 'Right' and clip.name.startswith(('sw_', 'ss_')))]
    poses = []
    grip = []                                           # the left hand against the right, where both hold
    feet = []
    for i, t in enumerate(times):
        tau = read(t)
        plain = clip.pose(tau)
        rig.set_local(plain)
        feet.append({s: (rig.W[ix[s + 'Foot']].copy(), rig.pos(s + 'Leg').copy()) for s in SIDES})
        grip.append(np.linalg.inv(rig.W[ix['RightHand']]) @ rig.W[ix['LeftHand']])
        e = ends[i]
        poses.append(clip.pose(tau, {j: v * e for j, v in ahead.items()}))
        poses[-1][ix['Hips']][0] = plain[ix['Hips']][0]          # (its place stays with the feet)

    # Springs: the head, the free arm, and less of one in the hand that holds the weapon.
    w, z = st['spring']
    chain = [('neck', 0.8, 1.0), ('Head', 0.6, 1.0)]
    for s in SIDES:
        if s in free: chain += [(s + 'Arm', 0.45, 1.25), (s + 'ForeArm', 0.6, 1.1), (s + 'Hand', 0.7, 1.0)]
        elif not two: chain += [(s + 'ForeArm', 0.2, 1.6), (s + 'Hand', 0.3, 1.5)]
    for name, mix, quick in chain:
        if name not in ix: continue
        j = ix[name]
        qs = [p[j][1] for p in poses]
        for k in range(1, len(qs)):
            if qs[k] @ qs[k - 1] < 0: qs[k] = -qs[k]
        for p, q in zip(poses, spring(qs, w * quick, z, mix * ends)): p[j][1] = q

    short = 0.0
    out = []
    for i, t in enumerate(times):
        e = ends[i]
        rig.set_local(poses[i])
        Wp = rig.W[rig.parent[ix['Hips']]][:3, :3]
        rig.L[ix['Hips']][0] = rig.L[ix['Hips']][0] + np.linalg.inv(Wp) @ (UP * weight(t) * e)
        rig.solve()
        v, lean = winding(t)
        RIGHT = rig.pos('RightArm') - rig.pos('LeftArm'); RIGHT[1] = 0; RIGHT = G.unit(RIGHT)
        FWD = np.cross(UP, RIGHT)
        sgn = 1 if (G.axis_angle(RIGHT, 0.3) @ UP) @ FWD > 0 else -1
        # (a turn about UP by +a takes atan2(z, x) down: yaw_at's other way)
        yaw, tip = math.radians(-v * st['coil'] * e), math.radians(lean * st['lean'] * e) * sgn
        for name, share in (('Spine', 0.3), ('Spine01', 0.35), ('Spine02', 0.35)):
            rig.turn(name, G.axis_angle(RIGHT, tip * share) @ G.axis_angle(UP, yaw * share))
        rig.turn('neck', G.axis_angle(UP, -yaw * 0.6) @ G.axis_angle(RIGHT, -tip * 0.5))
        for s in SIDES:
            F, knee = feet[i][s]
            toe = F[:3, 3] + rot(F[:3, :3]) @ np.zeros(3)
            fwd = knee - (toe + rig.pos(s + 'UpLeg')) / 2
            short = max(short, G.solve_leg(rig, s, F, knee + fwd * 0.5))
        if two:
            Wh = rig.W[ix['RightHand']] @ grip[i]
            reach(rig, 'Left', Wh)
        out.append({j: [rig.L[j][0].copy(), rig.L[j][1].copy()] for j in rig.order})
    return times, out, short


def put(g, rig, clip, times, poses, extras, name, replace):
    J = g.json
    samplers, chans = [], []
    tin = g.append([float(t) for t in times], 5126, 'SCALAR')
    J['accessors'][tin]['min'], J['accessors'][tin]['max'] = [float(times[0])], [float(times[-1])]
    need = {rig.index[n] for n in ('Hips', 'Spine', 'Spine01', 'Spine02', 'neck', 'Head') if n in rig.index}
    need |= {rig.index[s + n] for s in SIDES for n in ('Arm', 'ForeArm', 'Hand', 'UpLeg', 'Leg', 'Foot')}
    for j in sorted(set(clip.animated) | need):
        rows, prev = [], None
        for p in poses:
            q = p[j][1]
            if prev is not None and q @ prev < 0: q = -q
            rows.append(tuple(float(x) for x in q)); prev = q
        acc = g.append(rows, 5126, 'VEC4')
        samplers.append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
        chans.append({'sampler': len(samplers) - 1, 'target': {'node': j, 'path': 'rotation'}})
    for j in sorted(set(clip.moved) | {rig.index['Hips']}):
        acc = g.append([tuple(float(x) for x in p[j][0]) for p in poses], 5126, 'VEC3')
        samplers.append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
        chans.append({'sampler': len(samplers) - 1, 'target': {'node': j, 'path': 'translation'}})
    anim = {'name': name, 'samplers': samplers, 'channels': chans, 'extras': extras}
    if replace: J['animations'] = [anim if a['name'] == name else a for a in J['animations']]
    else: J['animations'] = [a for a in J['animations'] if a['name'] != name] + [anim]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('body'); ap.add_argument('out')
    ap.add_argument('--clips', default='sw_,mag_'); ap.add_argument('--style', default='crisp', choices=sorted(STYLES))
    ap.add_argument('--keep-as', default=''); ap.add_argument('--unflip-only', action='store_true')
    a = ap.parse_args()
    g = Glb(a.body)
    rig = G.Rig(g)
    pre = tuple(a.clips.split(','))
    flips = eased = done = 0
    for anim in list(g.json['animations']):
        name = anim['name']
        if not name.startswith(pre) or '@' in name: continue
        extras = copy.deepcopy(anim.get('extras', {}))
        if extras.get('polished'): print('%-24s already polished: left alone' % name); continue
        clip = Clip(rig, name)
        n = unflip(rig, clip)
        # (easing can move a hand on a two-handed weapon: only for clips being restyled, which get looked at)
        m = 0 if a.unflip_only or extras.get('loop') else loosen(rig, clip) + calm(rig, clip) + loosen(rig, clip)
        flips += n; eased += m
        if a.unflip_only or extras.get('loop'):       # (a loop retimed wouldn't meet itself)
            if not n and not m: continue
            poses = [{j: [clip.T[j][k], clip.Q[j][k]] for j in rig.order} for k in range(len(clip.times))]
            if a.keep_as: continue
            put(g, rig, clip, clip.times, poses, extras, name, True)
            done += 1
            continue
        got = polish(rig, clip, extras, STYLES[a.style])
        if got is None: print('%-24s has no blow: left alone' % name); continue
        times, poses, short = got
        extras['polished'] = a.style
        put(g, rig, clip, times, poses, extras, name + a.keep_as, not a.keep_as)
        done += 1
        print('%-24s %-8s half turns out %d, frames eased %d, feet short by %.1f cm' % (name + a.keep_as, a.style, n, m, short * 100), flush=True)
    print('%d clips, %d half turns taken out, %d frames eased' % (done, flips, eased))
    G.compact(g)
    g.save(a.out)


if __name__ == '__main__':
    main()
