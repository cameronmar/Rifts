"""The greatsword's own moves, both hands on the hilt. No clip library has a real
two-handed set (Meshy's "axe" and "hammer" swings part the hands by up to a metre,
so a greatsword read as one-handed), so these are authored: each move takes a
source clip's legs and trunk (its footwork and weight), the blade's path is keyed
here in the chest's frame, and two-bone IK puts both hands on the grip every frame.

Each move starts where the combo's last one ended, and returns to the two-handed
guard (stance.py) if no next hit comes. Times are seconds in the new clip.

Usage: python gs_clips.py <body.glb> <sockets.json> <out.glb> [preview.png]
"""
import json, math, sys
import numpy as np
from glbio import Glb

GRIP_GAP = 0.11     # the left hand a hand's width down the grip
FPS = 30.0
BLADE = 1.15        # (preview only)

# Keys: time, grip (right, up, forward from between the shoulders, metres),
# blade direction, edge direction (both right, up, forward).
GUARD = ((0.02, -0.30, 0.36), (-0.12, 1.0, 0.75), (0.0, -0.5, 1.0))
CLEAVE_END = ((-0.05, -0.38, 0.34), (-0.10, -0.70, 0.70), (0.0, -0.7, -0.7))
SWEEP_END = ((-0.30, -0.20, 0.28), (-0.90, 0.0, 0.35), (-0.35, 0.0, -0.9))
MOVES = [
    # Overhead cleave: up over the head, straight down.
    ("GS_Cleave", "Charged_Axe_Chop", 3.35, 1.85, [
        (0.00, *GUARD),
        (0.45, (0.05, 0.22, 0.10), (0.10, 0.60, -0.80), (0.0, 0.9, 0.4)),
        (0.85, (0.02, 0.28, 0.22), (0.00, 0.95, 0.10), (0.0, 0.1, 1.0)),
        (1.06, (0.00, -0.25, 0.42), (0.00, -0.25, 0.95), (0.0, -0.95, -0.25)),
        (1.30, *CLEAVE_END),
        (1.80, *GUARD)]),
    # Flat sweep: coil to the right, cut across the body to the left.
    ("GS_Sweep", "Heavy_Hammer_Swing", 0.40, 1.39, [
        (0.00, *CLEAVE_END),
        (0.50, (0.30, -0.05, 0.20), (0.80, 0.35, -0.45), (0.45, 0.0, 0.9)),
        (0.85, (0.22, -0.12, 0.38), (0.90, 0.15, 0.35), (-0.35, 0.0, 0.9)),
        (1.11, (-0.05, -0.15, 0.45), (0.0, 0.05, 1.0), (-1.0, 0.0, 0.0)),
        (1.39, *SWEEP_END)]),
    # Finisher: the blade held out through the clip's spin.
    ("GS_Spin", "Axe_Spin_Attack", 0.0, 2.45, [
        (0.00, *SWEEP_END),
        (0.50, (0.25, -0.10, 0.20), (0.90, 0.20, -0.35), (0.35, 0.0, 0.9)),
        (0.90, (0.05, -0.12, 0.45), (0.0, 0.02, 1.0), (-1.0, 0.0, 0.0)),
        (1.30, (-0.25, -0.15, 0.30), (-0.85, 0.0, 0.45), (-0.45, 0.0, -0.85)),
        (1.90, *GUARD),
        (2.45, *GUARD)]),
    # Charged cut: high over the right shoulder, down across to the left hip.
    ("GS_Heavy", "Charged_Slash", 0.0, 2.15, [
        (0.00, *GUARD),
        (0.60, (0.25, 0.25, 0.05), (0.55, 0.50, -0.65), (0.2, 0.75, 0.6)),
        (0.95, (0.20, 0.20, 0.25), (0.45, 0.85, 0.25), (-0.1, -0.2, 0.95)),
        (1.14, (-0.10, -0.20, 0.42), (-0.45, -0.40, 0.80), (-0.75, -0.6, -0.15)),
        (1.40, (-0.30, -0.35, 0.25), (-0.75, -0.55, 0.35), (-0.45, -0.3, -0.85)),
        (2.10, *GUARD)]),
]


def quat_to_m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def m_to_quat(m):
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1 + m[i, i] - m[j, j] - m[k, k]) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[k] = (m[k, i] + m[i, k]) / s
    q = np.array(q)
    return q / np.linalg.norm(q)


def trs(t, q, s):
    m = np.eye(4)
    m[:3, :3] = quat_to_m(q) * np.array(s)
    m[:3, 3] = t
    return m


def unit(v):
    return v / np.linalg.norm(v)


def rot_between(a, b):
    a, b = unit(a), unit(b)
    v = np.cross(a, b); c = float(a @ b); s = np.linalg.norm(v)
    if s < 1e-9: return np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]) / s
    th = math.atan2(s, c)
    return np.eye(3) + math.sin(th) * K + (1 - math.cos(th)) * K @ K


def catmull(keys, t, column):
    """Catmull-Rom through the keys' column, with times (uneven spacing)."""
    ts = [k[0] for k in keys]
    i = int(np.clip(np.searchsorted(ts, t, side='right') - 1, 0, len(keys) - 2))
    p1, p2 = np.array(keys[i][column], float), np.array(keys[i + 1][column], float)
    t1, t2 = ts[i], ts[i + 1]
    p0, t0 = (np.array(keys[i - 1][column], float), ts[i - 1]) if i > 0 else (p1, t1 - (t2 - t1))
    p3, t3 = (np.array(keys[i + 2][column], float), ts[i + 2]) if i + 2 < len(keys) else (p2, t2 + (t2 - t1))
    m1 = (p2 - p0) / (t2 - t0) * (t2 - t1)
    m2 = (p3 - p1) / (t3 - t1) * (t2 - t1)
    u = np.clip((t - t1) / (t2 - t1), 0, 1)
    return (2 * u ** 3 - 3 * u ** 2 + 1) * p1 + (u ** 3 - 2 * u ** 2 + u) * m1 + (-2 * u ** 3 + 3 * u ** 2) * p2 + (u ** 3 - u ** 2) * m2


class Rig:
    def __init__(self, g):
        self.nodes = g.json['nodes']
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get('children', [])}
        self.index = {n.get('name'): i for i, n in enumerate(self.nodes)}
        self.base = {i: (np.array(n.get('translation', [0, 0, 0]), float), np.array(n.get('rotation', [0, 0, 0, 1]), float),
                         np.array(n.get('scale', [1, 1, 1]), float)) for i, n in enumerate(self.nodes)}
        # Only what matters to the arms' world positions.
        keep = set()
        for name in ('LeftHand', 'RightHand', 'Head', 'LeftFoot', 'RightFoot', 'LeftToeBase', 'RightToeBase'):
            i = self.index[name]
            while i is not None:
                keep.add(i); i = self.parent.get(i)
        self.order = []
        def visit(i):
            if i in self.order: return
            if i in self.parent: visit(self.parent[i])
            self.order.append(i)
        for i in sorted(keep): visit(i)

    def pose(self, channels, t):
        self.L = {}
        for i in self.order:
            T, R, S = self.base[i]
            if (i, 'translation') in channels: T = sample(*channels[(i, 'translation')], t)
            if (i, 'rotation') in channels: R = unit(sample(*channels[(i, 'rotation')], t))
            self.L[i] = [T, R, S]
        self.solve()

    def solve(self):
        self.W = {}
        for i in self.order:
            m = trs(*self.L[i])
            self.W[i] = self.W[self.parent[i]] @ m if i in self.parent else m

    def pos(self, name):
        return self.W[self.index[name]][:3, 3]

    def set_world(self, name, Wn):
        i = self.index[name]
        Lm = np.linalg.inv(self.W[self.parent[i]]) @ Wn
        R = Lm[:3, :3]
        self.L[i][1] = m_to_quat(R / np.linalg.norm(R, axis=0))
        self.solve()

    def arm(self, side, hand_world, pole):
        ua, fa, hd = (side + n for n in ('Arm', 'ForeArm', 'Hand'))
        s, e, w = self.pos(ua), self.pos(fa), self.pos(hd)
        L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
        t = hand_world[:3, 3]
        d = t - s
        dl = min(np.linalg.norm(d), (L1 + L2) * 0.999)
        n = unit(d)
        a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl)
        h = math.sqrt(max(0.0, L1 * L1 - a * a))
        u = unit((pole - s) - ((pole - s) @ n) * n)
        e2, w2 = s + n * a + u * h, s + n * dl
        Wua = self.W[self.index[ua]].copy()
        Wua[:3, :3] = rot_between(e - s, e2 - s) @ Wua[:3, :3]
        self.set_world(ua, Wua)
        e, w = self.pos(fa), self.pos(hd)
        Wfa = self.W[self.index[fa]].copy()
        Wfa[:3, :3] = rot_between(w - e, w2 - e) @ Wfa[:3, :3]
        self.set_world(fa, Wfa)
        Whd = self.W[self.index[hd]].copy()
        Whd[:3, :3] = hand_world[:3, :3]
        self.set_world(hd, Whd)
        return np.linalg.norm(self.pos(hd) - t)


def sample(times, vals, t):
    k = int(np.clip(np.searchsorted(times, t) - 1, 0, len(times) - 2))
    f = np.clip((t - times[k]) / max(times[k + 1] - times[k], 1e-6), 0, 1)
    a, b = vals[k], vals[k + 1]
    if a.shape[0] == 4 and a @ b < 0: b = -b
    return a * (1 - f) + b * f


def weapon_frame(grip, blade, edge):
    y = unit(blade); z = unit(edge - (edge @ y) * y); x = np.cross(y, z)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, z, grip
    return m


def main():
    body, sockets, out = sys.argv[1:4]
    preview = sys.argv[4] if len(sys.argv) > 4 else None
    g = Glb(body)
    rig = Rig(g)
    sock = np.array(json.load(open(sockets))['RightHand']['matrix'], float).reshape(4, 4).T
    F = np.diag([-1.0, 1, 1, 1])
    sock_l = F @ sock @ F
    sheet = []
    J = g.json
    J['animations'] = [a for a in J['animations'] if not a['name'].startswith('GS_')]
    for name, src, start, length, keys in MOVES:
        anim = next(a for a in J['animations'] if a['name'] == src)
        channels = {}
        for c in anim['channels']:
            s = anim['samplers'][c['sampler']]
            channels[(c['target']['node'], c['target']['path'])] = (np.array(g.read(s['input']), float), np.array(g.read(s['output']), float))
        times = np.arange(0.0, length + 1e-4, 1.0 / FPS)
        arms = ['RightArm', 'RightForeArm', 'RightHand', 'LeftArm', 'LeftForeArm', 'LeftHand']
        out_r = {n: [] for n in arms}
        worst = 0.0
        pulled = 0
        frames = []
        for t in times:
            rig.pose(channels, start + t)
            ls, rs = rig.pos('LeftArm'), rig.pos('RightArm')
            UP = np.array([0, 1.0, 0])
            RIGHT = rs - ls; RIGHT[1] = 0; RIGHT = unit(RIGHT)
            FWD = np.cross(UP, RIGHT)
            mid = (ls + rs) / 2
            frame = np.stack([RIGHT, UP, FWD], 1)
            grip = mid + frame @ catmull(keys, t, 1)
            blade, edge = frame @ catmull(keys, t, 2), frame @ catmull(keys, t, 3)
            G = weapon_frame(grip, blade, edge)
            # Pull in until both wrists are in reach (a key can ask too much of the arms).
            for _ in range(40):
                ok = True
                for sd, down, sk in (('Right', 0.0, sock), ('Left', GRIP_GAP, sock_l)):
                    Gh = G.copy(); Gh[:3, 3] = G[:3, 3] - G[:3, 1] * down
                    wrist = (Gh @ np.linalg.inv(sk))[:3, 3]
                    reach = np.linalg.norm(rig.pos(sd + 'ForeArm') - rig.pos(sd + 'Arm')) + np.linalg.norm(rig.pos(sd + 'Hand') - rig.pos(sd + 'ForeArm'))
                    ok = ok and np.linalg.norm(wrist - rig.pos(sd + 'Arm')) < reach * 0.96
                if ok: break
                G[:3, 3] = mid + (G[:3, 3] - mid) * 0.97
                pulled += 1
            GL = G.copy(); GL[:3, 3] = G[:3, 3] - G[:3, 1] * GRIP_GAP
            e1 = rig.arm('Right', G @ np.linalg.inv(sock), rig.pos('RightArm') + RIGHT * 0.35 - UP * 0.6 - FWD * 0.1)
            e2 = rig.arm('Left', GL @ np.linalg.inv(sock_l), rig.pos('LeftArm') - RIGHT * 0.35 - UP * 0.6 - FWD * 0.1)
            worst = max(worst, e1, e2)
            for n in arms:
                q = rig.L[rig.index[n]][1].copy()
                if out_r[n] and np.dot(q, out_r[n][-1]) < 0: q = -q
                out_r[n].append(q)
            if preview:
                frames.append({k: rig.pos(k).copy() for k in ('Hips', 'Head', 'LeftArm', 'RightArm', 'LeftForeArm', 'RightForeArm', 'LeftHand', 'RightHand',
                                                              'LeftUpLeg', 'RightUpLeg', 'LeftLeg', 'RightLeg', 'LeftFoot', 'RightFoot')} | {
                    'tip': G[:3, 3] + G[:3, 1] * BLADE, 'grip': G[:3, 3].copy()})
        # The new clip: the source's trunk and legs from `start`, these arms.
        samplers, chans = [], []
        tin = g.append([float(t) for t in times], 5126, 'SCALAR')
        J['accessors'][tin]['min'] = [0.0]
        J['accessors'][tin]['max'] = [float(times[-1])]
        def channel(node, path, rows):
            kind = 'VEC4' if path == 'rotation' else 'VEC3'
            acc = g.append([tuple(float(x) for x in r) for r in rows], 5126, kind)
            samplers.append({'input': tin, 'output': acc, 'interpolation': 'LINEAR'})
            chans.append({'sampler': len(samplers) - 1, 'target': {'node': node, 'path': path}})
        solved = {rig.index[n] for n in arms}
        for (node, path), (kt, kv) in channels.items():
            if path == 'scale' or node in solved: continue
            channel(node, path, [sample(kt, kv, start + t) for t in times])
        for n in arms:
            channel(rig.index[n], 'rotation', out_r[n])
        J['animations'].append({'name': name, 'samplers': samplers, 'channels': chans})
        print("gs_clips: %s %.2fs from %s, wrist error %.1f mm, %d pull-ins" % (name, length, src, worst * 1000, pulled))
        sheet.append((name, frames))
    g.save(out)
    if preview: draw(sheet, preview)


def draw(sheet, path):
    from PIL import Image, ImageDraw
    N, H = 11, 190
    im = Image.new('RGB', (N * H, H * 2 * len(sheet)), (24, 26, 32))
    d = ImageDraw.Draw(im)
    bones = [('Hips', 'Head'), ('LeftArm', 'RightArm'), ('LeftArm', 'LeftForeArm'), ('LeftForeArm', 'LeftHand'), ('RightArm', 'RightForeArm'), ('RightForeArm', 'RightHand'),
             ('Hips', 'LeftLeg'), ('LeftLeg', 'LeftFoot'), ('Hips', 'RightLeg'), ('RightLeg', 'RightFoot')]
    for r, (name, frames) in enumerate(sheet):
        for view in range(2):
            for k in range(N):
                f = frames[int(k * (len(frames) - 1) / (N - 1))]
                ox, oy = k * H + H / 2, (r * 2 + view) * H + H - 12
                c = f['Hips']
                def to(p):
                    # front view looks along -Z at the body; side view looks along +X.
                    x = (p[0] - c[0]) if view == 0 else (p[2] - c[2])
                    return (ox + x * 62, oy - p[1] * 62)
                for a, b in bones:
                    d.line([to(f[a]), to(f[b])], fill=(200, 205, 215), width=2)
                d.line([to(f['LeftHand']), to(f['grip'])], fill=(90, 200, 255), width=2)
                d.line([to(f['RightHand']), to(f['grip'])], fill=(255, 150, 90), width=2)
                d.line([to(f['grip']), to(f['tip'])], fill=(255, 225, 120), width=3)
        d.text((4, r * 2 * H + 2), name + ' (front, side)', fill=(255, 255, 255))
    im.save(path, quality=90)


main()
