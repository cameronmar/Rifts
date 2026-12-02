"""Plants the feet in a body's clips (Cameron, 22 Nov: "the feet are not standing flat"; 29 Nov: fix the
sword, staff and casting animations).

The clip library tips every foot about 20 degrees toe-up of this rig's own flat foot and bends its toes
about 20 back down: soles 6-15 degrees toe-up, and each clip at its own height (Attack floats 4 cm,
Hit_Reaction_1 sinks 3). idle_life.py levelled the foot but left the toes bent, so Idle_Life and what's
built on it stood with the toes 3 cm under the ground. Measure the SOLE (the mesh), not the toe joint:
the joint was at the right height all along. For each clip:
  - a foot tipped toe-up of flat loses the clip's own standing tilt, and all of it while it's planted
    (low and still); a raised heel (toe-down of flat) is never touched;
  - the body moves up or down so the lower foot's ball is at its rest height, not while it's in the air;
  - the toes keep their own lie as the foot above them levels, and on a planted foot (its heel up or
    down) are flat on the ground;
  - then each planted foot is put on the ground itself (two-bone IK, the knee keeping its direction).
Only the hips' height, the legs and the feet change. A clip done is marked (extras "feet") and never done
twice (a second pass would tip a walk's feet again). gs_styles.py marks a clip built wholly from marked
ones, so after rebuilding a weapon's clips a rerun only touches what's new.

Usage: python feet_flat.py <body.glb> <out.glb> [--only name or prefix,...] [--report]
"""
import argparse, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G

SIDES = ('Left', 'Right')
UP = np.array([0.0, 1.0, 0.0])
# Feet that belong off the ground or on their heels: lying down, rolling.
SKIP_PARTS = ('death', 'dying', 'Roll', 'vault')
# Walking on the spot: the foot on the ground slides back, so none reads as planted; they lose the standing
# tilt only (a heel still strikes first).
STEPPING = ('Walk', 'walk', 'Run_', '_run', 'advance', 'retreat', 'hold_ward')
LEAST = math.radians(3.0)      # a clip whose feet are nearer flat than this, and
LEAST_UP = 0.008               # nearer the ground than this (m), is left alone


def ramp(x, a, b):
    """0 at a .. 1 at b, smoothly."""
    f = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return f * f * (3 - 2 * f)


def blur(v, sigma):
    n = int(3 * sigma * G.FPS) + 1
    w = np.exp(-0.5 * (np.arange(-n, n + 1) / (sigma * G.FPS)) ** 2); w /= w.sum()
    return np.convolve(np.pad(v, n, mode='edge'), w, 'valid')


class Legs:
    """The hips' chain and both legs of a G.Rig, solved on their own (the whole rig is slow)."""
    def __init__(self, rig):
        self.rig = rig
        need, i = [], rig.index['Hips']
        while i is not None:
            need.append(i); i = rig.parent.get(i)
        self.order = need[::-1]
        for s in SIDES:
            for n in ('UpLeg', 'Leg', 'Foot', 'ToeBase'): self.order.append(rig.index[s + n])

    def load(self, name, t):
        ch, dur = self.rig.channels(name)
        self.L = {}
        for i in self.order:
            T, R, S = self.rig.base[i]
            if (i, 'translation') in ch and len(ch[(i, 'translation')][0]) > 1: T = G.sample(*ch[(i, 'translation')], t)
            if (i, 'rotation') in ch and len(ch[(i, 'rotation')][0]) > 1: R = G.unit(G.sample(*ch[(i, 'rotation')], t))
            self.L[i] = [T.copy(), R.copy(), S]
        self.solve()

    def rest(self):
        self.L = {i: [self.rig.base[i][0].copy(), self.rig.base[i][1].copy(), self.rig.base[i][2]] for i in self.order}
        self.solve()

    def solve(self):
        self.W = {}
        for i in self.order:
            m = G.trs(*self.L[i])
            p = self.rig.parent.get(i)
            self.W[i] = self.W[p] @ m if p in self.W else m

    # What G.solve_leg asks of a rig.
    @property
    def index(self): return self.rig.index
    def pos(self, n): return self.W[self.rig.index[n]][:3, 3]
    def set_world(self, n, Wn):
        i = self.rig.index[n]
        R = (np.linalg.inv(self.W[self.rig.parent[i]]) @ Wn)[:3, :3]
        self.L[i][1] = G.m_to_quat(R / np.linalg.norm(R, axis=0))
        self.solve()


def turn_of(legs, name):
    R = legs.W[legs.index[name]][:3, :3]
    return R / np.linalg.norm(R, axis=0)


def pitch(d):
    return math.atan2(d[1], math.hypot(d[0], d[2]))


def level(d, ang):
    """The turn that tips a foot (ankle to ball `d`) toe-down by `ang` about its own side axis."""
    side = G.unit(np.cross(UP, d))
    a, b = G.axis_angle(side, ang), G.axis_angle(side, -ang)
    return a if pitch(a @ d) < pitch(b @ d) else b


def plant(rig, legs, rest, name, report, own_knees=False):
    """The clip's new channels {(node, path): rows} and their times, or None if its feet are right.
    own_knees: each knee stays bent the way it was performed (a spinning, pointed foot's toes flip about, and
    a knee sent after them shook the foot by 20 cm; moves.py), not toward the toes."""
    ch, dur = rig.channels(name)
    joints = [rig.index['Hips']] + [rig.index[s + n] for s in SIDES for n in ('UpLeg', 'Leg', 'Foot')]
    keys = [ch[(j, p)][0] for j in joints for p in ('rotation', 'translation') if (j, p) in ch]
    if not keys: return None
    times = max(keys, key=len)
    if len(times) < 2: return None
    n = len(times)
    dt = np.gradient(times)

    frames = []
    toe_w = {s: [] for s in SIDES}
    ank, d = {s: np.zeros((n, 3)) for s in SIDES}, {s: np.zeros((n, 3)) for s in SIDES}
    for k, t in enumerate(times):
        legs.load(name, t)
        frames.append({i: [v[0].copy(), v[1].copy(), v[2]] for i, v in legs.L.items()})
        for s in SIDES:
            ank[s][k] = legs.pos(s + 'Foot'); d[s][k] = legs.pos(s + 'ToeBase') - ank[s][k]
            toe_w[s].append(turn_of(legs, s + 'ToeBase'))

    # How far each foot tips toe-up of flat, and how much of it goes.
    low_ank = min(ank[s][:, 1].min() for s in SIDES)
    over, cut, still = {}, {}, {}
    for s in SIDES:
        over[s] = np.array([max(0.0, pitch(v) - rest[s][0]) for v in d[s]])
        ball = ank[s] + d[s]
        speed = np.linalg.norm(np.gradient(ball, axis=0) / dt[:, None], axis=1)
        still[s] = (1 - ramp(speed, 0.25, 0.9)) * (1 - ramp(ank[s][:, 1] - low_ank, 0.06, 0.16))
        if any(p in name for p in STEPPING): still[s] = np.zeros(n)
        stood = over[s][still[s] > 0.6]
        lean = float(np.median(stood)) if len(stood) >= 3 else math.radians(20.0)
        base = np.minimum(over[s], lean)
        cut[s] = np.minimum(over[s], blur(base + (over[s] - base) * still[s], 0.04))

    # The balls of the feet once they're level, and the ground the clip stands on.
    ball_y = {s: np.array([(ank[s][k] + level(d[s][k], cut[s][k]) @ d[s][k])[1] if cut[s][k] > 1e-5 else ank[s][k][1] + d[s][k][1]
                           for k in range(n)]) - rest[s][1] for s in SIDES}
    lower = np.minimum(ball_y['Left'], ball_y['Right'])
    win = max(1, int(0.35 / max(1e-4, float(np.median(dt)))))
    ground = np.array([lower[max(0, k - win):k + win + 1].min() for k in range(n)])
    lift = blur(-ground * (1 - ramp(np.abs(ground), 0.07, 0.13)), 0.10)     # (0 in the air)
    own, flat = {}, {}
    for s in SIDES:
        h = ball_y[s] + lift
        flat[s] = blur((1 - ramp(h, 0.025, 0.09)) * still[s], 0.04)
        on = (1 - ramp(h, 0.025, 0.09)) * still[s]          # (a foot mid-step keeps its step)
        own[s] = np.maximum(blur(-h * on, 0.05), -h - 0.004)               # ... and never under the ground
    loop = bool(rig.anims[name].get('extras', {}).get('loop')) or name in ('Casual_Walk', 'Run_03', 'Idle_02', 'Idle_Life')
    if loop:                                   # its last frame stays its first
        for v in [lift] + [x[s] for x in (own, cut, flat) for s in SIDES]: v[-1] = v[0]

    most = max(max(cut[s].max() for s in SIDES), 0.0)
    move = max(np.abs(lift).max(), max(np.abs(own[s]).max() for s in SIDES))
    # The toes: their own lie in the clip, flat on the ground on a planted foot.
    toes, bent = {s: [] for s in SIDES}, 0.0
    for s in SIDES:
        for k in range(n):
            v, v0 = d[s][k], rest[s][3]
            yaw = math.atan2(v[0], v[2]) - math.atan2(v0[0], v0[2])
            level_toe = G.axis_angle(UP, yaw) @ rest[s][2]
            q = G.nlerp(G.m_to_quat(toe_w[s][k]), G.m_to_quat(level_toe), float(flat[s][k]))
            toes[s].append(G.quat_to_m(G.unit(q)))
            c = (np.trace(toe_w[s][k].T @ toes[s][k]) - 1) / 2
            bent = max(bent, math.acos(max(-1.0, min(1.0, c))))
    if most < LEAST and bent < LEAST and move < LEAST_UP: return None

    # A near-straight leg can't reach a foot put further down: the hips come down by what it's short.
    down = np.zeros(n)
    hips = joints[0]
    for k in range(n):
        legs.L = frames[k]
        legs.solve()
        for s in SIDES:
            hip, knee = legs.pos(s + 'UpLeg'), legs.pos(s + 'Leg')
            reach = (np.linalg.norm(knee - hip) + np.linalg.norm(ank[s][k] - knee)) * 0.998
            v = ank[s][k] + UP * own[s][k] - hip            # (the lift moves both)
            flat2 = v[0] ** 2 + v[2] ** 2
            if v @ v > reach ** 2 and flat2 < reach ** 2:
                down[k] = max(down[k], -v[1] - math.sqrt(reach ** 2 - flat2))
    if down.max() > 0.0005:
        w = max(1, int(0.12 / max(1e-4, float(np.median(dt)))))
        down = blur(np.array([down[max(0, k - w):k + w + 1].max() for k in range(n)]), 0.05)
        if loop: down[-1] = down[0]

    toe_j = [rig.index[s + 'ToeBase'] for s in SIDES]
    rows = {(j, 'rotation'): [] for j in joints + toe_j}
    rows[(joints[0], 'translation')] = []
    miss = 0.0
    for k in range(n):
        legs.L = frames[k]
        legs.solve()
        target = {}
        for s in SIDES:
            T = legs.W[rig.index[s + 'Foot']].copy()
            if cut[s][k] > 1e-5: T[:3, :3] = level(d[s][k], cut[s][k]) @ T[:3, :3]
            T[1, 3] += lift[k] + own[s][k]
            knee = legs.pos(s + 'Leg').copy()
            out = G.unit(np.array([d[s][k][0], 0.0, d[s][k][2]]))
            target[s] = (T, knee + out * (0.01 if own_knees else 0.25) + UP * lift[k])
        Wp = legs.W[rig.parent[hips]][:3, :3]
        legs.L[hips][0] = legs.L[hips][0] + np.linalg.inv(Wp) @ (UP * (lift[k] - down[k]))
        legs.solve()
        for s in SIDES: miss = max(miss, G.solve_leg(legs, s, *target[s]))
        for s in SIDES:
            W = legs.W[rig.index[s + 'ToeBase']].copy()
            W[:3, :3] = toes[s][k]
            legs.set_world(s + 'ToeBase', W)
        for j in joints + toe_j:
            q = legs.L[j][1].copy()
            r = rows[(j, 'rotation')]
            r.append(-q if r and q @ r[-1] < 0 else q)
        rows[(hips, 'translation')].append(legs.L[hips][0].copy())
    report.append((name, math.degrees(max(most, bent)), (lift - down).min() * 100, (lift - down).max() * 100, max(np.abs(own[s]).max() for s in SIDES) * 100, miss * 100))
    return times, rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('body'); ap.add_argument('out')
    ap.add_argument('--only'); ap.add_argument('--report', action='store_true')
    a = ap.parse_args()
    g = Glb(a.body)
    rig = G.Rig(g)
    legs = Legs(rig)
    legs.rest()
    rest = {}
    for s in SIDES:
        v = legs.pos(s + 'ToeBase') - legs.pos(s + 'Foot')
        rest[s] = (pitch(v), float(legs.pos(s + 'ToeBase')[1]), turn_of(legs, s + 'ToeBase'), v.copy())
    only = tuple(a.only.split(',')) if a.only else None
    report, same = [], 0
    for anim in g.json['animations']:
        name = anim['name']
        if any(p in name for p in SKIP_PARTS) or anim.get('extras', {}).get('feet'): continue
        if only and not name.startswith(only): continue
        got = plant(rig, legs, rest, name, report)
        anim.setdefault('extras', {})['feet'] = 1
        if got is None: same += 1; continue
        times, rows = got
        tin = g.append([float(t) for t in times], 5126, 'SCALAR')
        g.json['accessors'][tin]['min'] = [float(times[0])]
        g.json['accessors'][tin]['max'] = [float(times[-1])]
        for (j, p), r in rows.items():
            acc = g.append([tuple(float(x) for x in v) for v in r], 5126, 'VEC4' if p == 'rotation' else 'VEC3')
            anim['samplers'].append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
            c = next((c for c in anim['channels'] if c['target'].get('node') == j and c['target']['path'] == p), None)
            if c is None:
                c = {'target': {'node': j, 'path': p}}
                anim['channels'].append(c)
            c['sampler'] = len(anim['samplers']) - 1
        # Drop the samplers nothing uses now.
        used = sorted({c['sampler'] for c in anim['channels']})
        anim['samplers'] = [anim['samplers'][i] for i in used]
        for c in anim['channels']: c['sampler'] = used.index(c['sampler'])
    if a.report:
        print('%-28s %8s %14s %9s %9s' % ('clip', 'tip deg', 'body up/down', 'foot cm', 'short cm'))
        for r in report: print('%-28s %8.0f %6.1f .. %4.1f %9.1f %9.1f%s' % (*r, '  SHORT' if r[5] > 1.0 else ''))
    print('%d clips planted, %d left as they were, %d short of the ground by over 1 cm' % (len(report), same, sum(r[5] > 1.0 for r in report)))
    G.compact(g)
    g.save(a.out)


if __name__ == '__main__':
    main()
