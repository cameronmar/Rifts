"""Checks every model, one at a time, for faults that show: docs/MODEL_CHECK.md is its report.

For each .glb:
  broken   positions or indices that aren't valid; triangles with no area (harmless, but counted)
  weights  a skinned vertex with no bones, bones that aren't there, or weights that don't add up to 1
  tears    vertices in the same place with different bone weights: sealed at rest, they pull apart as
           the model moves. `open cm` is the widest any such pair comes apart in a spread of poses
           from the file's own clips (or, for a piece with none, the clips of the body it's worn on).
  holes    closed rings of open edges small for the model (under 4% of its size): a hole where a
           surface should be, not a neck, cuff or hem. `gap` is the ring's average width, and only
           rings wider than 0.15% of the model's size count (about 3 mm on a person).
           Rays through each say whether it shows: `seen` is how many open onto the model's inside or
           right through it, with nothing just in front (an eye's socket has the eye behind it).
Characters are drawn two-sided, so a face turned the wrong way is no hole.

Usage: python tools/model_check.py [--md docs/MODEL_CHECK.md] [--only substring]
"""
import argparse, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'warden'))
from glbio import Glb

ASSETS = os.path.normpath(os.path.join(HERE, '..', 'app', 'src', 'main', 'assets'))
# Openings that are meant to be there, looked at close up (29 Nov 2026): never filled, not counted.
MEANT = {
    'settlements/silo_inside.glb': 'the roof hatch',
    'game/warden.glb': 'inside the neck, under the head', 'game/warden_f.glb': 'inside the neck, under the head',
    'game/warden_lod.glb': 'inside the neck, under the head', 'game/warden_f_lod.glb': 'inside the neck, under the head',
    'game/warden_body_grip.glb': 'inside the neck, under the head',
    'hero/warden.glb': 'inside the neck, under the head', 'hero/warden_f.glb': 'inside the neck, under the head',
    'game/lizardman.glb': 'the backs of the eyes, inside the head', 'game/lizardman_lod.glb': 'the backs of the eyes, inside the head',
}


def meant(path):
    f = path.replace('\\', '/')
    return next((why for k, why in MEANT.items() if f.endswith('/' + k)), None)


CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def arr(g, i):
    a = g.json['accessors'][i]
    bv = g.json['bufferViews'][a['bufferView']]
    dt, n = np.dtype(CT[a['componentType']]), NC[a['type']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    stride = bv.get('byteStride', 0) or dt.itemsize * n
    raw = np.frombuffer(bytes(g.bin[off:off + stride * (a['count'] - 1) + dt.itemsize * n]), np.uint8)
    out = np.lib.stride_tricks.as_strided(raw, (a['count'], dt.itemsize * n), (stride, 1)).copy().view(dt).reshape(a['count'], n).astype(float)
    if a.get('normalized'): out /= {5121: 255.0, 5123: 65535.0}[a['componentType']]
    return out


def surface(g):
    """Every triangle primitive joined: positions, triangles, joints, weights (or None)."""
    P, T, J, W, base, skinned = [], [], [], [], 0, True
    for m in g.json.get('meshes', []):
        for p in m['primitives']:
            if p.get('mode', 4) != 4: continue
            a = p['attributes']
            pos = arr(g, a['POSITION'])
            idx = arr(g, p['indices']).astype(np.int64).ravel() if 'indices' in p else np.arange(len(pos))
            P.append(pos); T.append(idx[:len(idx) // 3 * 3].reshape(-1, 3) + base); base += len(pos)
            if 'JOINTS_0' in a and 'WEIGHTS_0' in a:
                J.append(arr(g, a['JOINTS_0']).astype(int)); W.append(arr(g, a['WEIGHTS_0']))
            else: skinned = False
    if not P: return None
    return np.concatenate(P), np.concatenate(T), np.concatenate(J) if skinned and J else None, np.concatenate(W) if skinned and W else None


def rings(P, t):
    """Closed rings of edges used by one triangle: (size, average width, middle) of each."""
    e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
    und = np.sort(e, axis=1)
    _, inv, cnt = np.unique(und, axis=0, return_inverse=True, return_counts=True)
    open_ = e[cnt[inv.ravel()] == 1]
    nxt = {}
    for x, y in open_: nxt.setdefault(int(x), []).append(int(y))
    out = []
    # Walk the open edges the way they run, cutting off each ring as the walk comes back to a place it's
    # been (so two holes that share a corner are two rings).
    for s in list(nxt):
        while nxt.get(s):
            path, at = [s], {s: 0}
            while nxt.get(path[-1]):
                v = nxt[path[-1]].pop()
                if v not in at:
                    at[v] = len(path); path.append(v); continue
                loop = path[at[v]:]
                for w in loop[1:]: del at[w]
                path = path[:at[v] + 1]
                if len(loop) < 3: continue
                Q = P[loop]
                c = Q.mean(0)
                area = 0.5 * np.linalg.norm(np.cross(Q - c, np.roll(Q, -1, 0) - c).sum(0))
                around = np.linalg.norm(np.roll(Q, -1, 0) - Q, axis=1).sum()
                out.append((float(np.linalg.norm(Q.max(0) - Q.min(0))), float(2 * area / max(around, 1e-9)), c, loop))
    return len(open_), out


def cast(P, t, o, d):
    """Distances along a ray to the triangles it meets, and whether each shows its front."""
    a, e1, e2 = P[t[:, 0]], P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]
    h = np.cross(d, e2)
    det = (e1 * h).sum(1)
    ok = np.abs(det) > 1e-15
    f = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
    v = o - a
    u = f * (v * h).sum(1)
    q = np.cross(v, e1)
    w = f * (q @ d)
    dist = f * (e2 * q).sum(1)
    k = ok & (u >= 0) & (w >= 0) & (u + w <= 1)
    return dist[k], det[k] > 0


def shows(P, t, loop, size):
    """Does an opening show the model's inside (or right through it)?"""
    Q = P[loop]
    c = Q.mean(0)
    n = -np.cross(Q - c, np.roll(Q, -1, 0) - c).sum(0)       # a hole's ring runs the other way round to a face's
    if np.linalg.norm(n) < 1e-15: return False
    # Which way is out: the side the faces round the ring look to.
    near = np.isin(t, loop).any(1)
    fn = np.cross(P[t[near, 1]] - P[t[near, 0]], P[t[near, 2]] - P[t[near, 0]]).sum(0)
    n = n / np.linalg.norm(n)
    if n @ fn < -0.3 * np.linalg.norm(fn): return False      # a panel's own outer edge, not a hole in it
    if n @ fn < 0: n = -n
    open_ = 0
    pts = [c] + [c + (q - c) * 0.45 for q in Q[::max(1, len(Q) // 6)]]
    for o in pts:
        ahead, _ = cast(P, t, o + n * size * 2e-4, n)
        if ((ahead > 0) & (ahead < 0.02 * size)).any(): continue             # something lies over it
        d, front = cast(P, t, o - n * size * 2e-4, -n)
        k = d > 0
        if not k.any(): open_ += 1; continue
        i = d[k].argmin()
        if not front[k][i] or d[k][i] > 0.03 * size: open_ += 1              # the inside, or far off
    return open_ * 2 > len(pts)


class Poses:
    """Skin matrices for a spread of poses, from one file's clips, by joint name."""
    def __init__(self, path, want=26):
        import gs_styles as G
        self.g = Glb(path)
        self.rig = G.Rig(self.g)
        names = sorted(self.rig.anims)
        pick = names if len(names) <= want else [names[int(i)] for i in np.linspace(0, len(names) - 1, want)]
        self.poses = []
        for n in pick:
            _, dur = self.rig.channels(n)
            for f in (0.35, 0.65):
                self.rig.set_local(self.rig.local(n, dur * f))
                self.poses.append({nm: self.rig.W[i].copy() for nm, i in self.rig.index.items() if i in self.rig.W})


_bodies = {}
def poses_for(path, g, names):
    if g.json.get('animations'):
        key = path
    else:
        f = os.path.basename(path)[:-4]
        female = f.endswith('_f') or '_f_' in f or f.startswith(('head_f', 'bust_f'))
        key = os.path.join(ASSETS, 'models', 'game', 'warden_f.glb' if female else 'warden.glb')
    if key not in _bodies:
        if len(_bodies) > 3: _bodies.clear()
        _bodies[key] = Poses(key)
    p = _bodies[key].poses
    return p if p and all(n in p[0] for n in names) else None


def tears(path, g, P, J, W):
    """(pairs at one place with different weights, the furthest any comes apart, where)."""
    skin = g.json['skins'][0]
    names = [g.json['nodes'][j].get('name') for j in skin['joints']]
    n = len(names)
    key = np.round(P / 1e-5).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    mate = first[inv.ravel()]
    a = np.nonzero(mate != np.arange(len(P)))[0]
    if not len(a): return 0, 0.0, None
    full = np.zeros((len(a), n)); other = np.zeros((len(a), n))
    for c in range(4):
        np.add.at(full, (np.arange(len(a)), np.clip(J[a, c], 0, n - 1)), W[a, c])
        np.add.at(other, (np.arange(len(a)), np.clip(J[mate[a], c], 0, n - 1)), W[mate[a], c])
    diff = np.abs(full - other).sum(1)
    k = diff > 0.02
    if not k.any(): return 0, 0.0, None
    poses = poses_for(path, g, names)
    if poses is None: return int(k.sum()), -1.0, None
    ibm = arr(g, skin['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    d = full[k] - other[k]
    Ph = np.c_[P[a[k]], np.ones(k.sum())]
    worst, at = 0.0, None
    for pose in poses:
        M = np.array([pose[nm] @ ibm[i] for i, nm in enumerate(names)])
        gap = np.einsum('vj,jab,vb->va', d, M[:, :3, :], Ph)
        dist = np.linalg.norm(gap, axis=1)
        i = int(dist.argmax())
        if dist[i] > worst: worst, at = float(dist[i]), P[a[k]][i]
    return int(k.sum()), worst * 100, at


def check(path):
    g = Glb(path)
    s = surface(g)
    r = dict(tris=0, flaws=[], notes=[])
    if s is None: r['notes'].append('no mesh (clips only)'); return r
    P, T, J, W = s
    r['tris'] = len(T)
    if not np.isfinite(P).all(): r['flaws'].append('%d positions not numbers' % (~np.isfinite(P).all(1)).sum())
    if T.max() >= len(P): r['flaws'].append('indices past the end')
    size = float(np.linalg.norm(P.max(0) - P.min(0)))
    r['size'] = size
    _, weld = np.unique(np.round(P / (size * 1e-6)).astype(np.int64), axis=0, return_inverse=True)
    weld = weld.ravel()
    Pw = np.zeros((weld.max() + 1, 3)); Pw[weld] = P
    t = weld[T]
    flat = (t[:, 0] == t[:, 1]) | (t[:, 1] == t[:, 2]) | (t[:, 0] == t[:, 2])
    if flat.sum(): r['notes'].append('%d empty triangles' % flat.sum())
    r['open'], loops = rings(Pw, t[~flat])
    small = [x for x in loops if x[0] < 0.04 * size and x[1] > 0.0015 * size]
    r['holes'] = len(small)
    r['seen_loops'] = [x for x in small if shows(Pw, t[~flat], x[3], size)]
    why = meant(path)
    if why and r['seen_loops']: r['notes'].append('%d left open: %s' % (len(r['seen_loops']), why)); r['seen_loops'] = []
    r['seen'] = len(r['seen_loops'])
    r['hole_at'] = sorted(small, key=lambda x: -x[1])[:4]
    r['hole_mm'] = max((x[1] for x in small), default=0.0) / size * 100      # % of the model's size
    r['tear_n'], r['tear_cm'] = 0, 0.0
    if J is not None and g.json.get('skins'):
        n = len(g.json['skins'][0]['joints'])
        total = W.sum(1)
        if (total < 0.01).any(): r['flaws'].append('%d vertices with no bones' % (total < 0.01).sum())
        off = (np.abs(total - 1) > 0.02) & (total >= 0.01)
        if off.any(): r['flaws'].append('%d vertices whose weights add to %.2f..%.2f' % (off.sum(), total[off].min(), total[off].max()))
        bad = ((J >= n) & (W > 0)).any(1)
        if bad.any(): r['flaws'].append('%d vertices on bones that are not there' % bad.sum())
        r['tear_n'], r['tear_cm'], r['tear_at'] = tears(path, g, P, J, W)
    return r


def verdict(r):
    if r['flaws']: return 'FAULT'
    if r['tear_cm'] > 0.5: return 'TEARS'
    if r['tear_cm'] < 0: return 'tears unmeasured'
    if r.get('seen'): return 'HOLES'
    if r.get('holes'): return 'ok (covered)'
    return 'ok'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--md'); ap.add_argument('--only')
    a = ap.parse_args()
    files = sorted(os.path.join(d, f) for d, _, fs in os.walk(ASSETS) for f in fs if f.endswith('.glb'))
    if a.only: files = [f for f in files if a.only in f.replace('\\', '/')]
    rows = []
    for f in files:
        name = os.path.relpath(f, ASSETS).replace('\\', '/').replace('models/', '')
        try: r = check(f)
        except Exception as e: r = dict(tris=0, flaws=['could not be checked: %s' % e], notes=[], tear_cm=0.0, tear_n=0)
        r.setdefault('tear_cm', 0.0); r.setdefault('tear_n', 0)
        rows.append((name, verdict(r), r))
        print('%-46s %-16s tris %6d  holes %3d, seen %3d (%.2f%%)  tears %5d, open %.1f cm  %s' % (
            name, rows[-1][1], r['tris'], r.get('holes', 0), r.get('seen', 0), max((x[1] for x in r.get('seen_loops', [])), default=0.0) / max(r.get('size', 1), 1e-9) * 100,
            r['tear_n'], r['tear_cm'], '; '.join(r['flaws'] + r['notes'])), flush=True)
    from collections import Counter
    print(len(rows), 'models:', dict(Counter(v for _, v, _ in rows)))
    if a.md:
        with open(a.md, 'w', encoding='utf-8', newline='\n') as o:
            o.write('| Model | Result | Triangles | Small openings | That show | Widest (% of size) | Split-weight seams | Widest tear, cm | Notes |\n|---|---|---|---|---|---|---|---|---|\n')
            for n, v, r in rows:
                o.write('| %s | %s | %d | %d | %d | %.2f | %d | %.1f | %s |\n' % (n, v, r['tris'], r.get('holes', 0), r.get('seen', 0), r.get('hole_mm', 0.0), r['tear_n'], r['tear_cm'], '; '.join(r['flaws'] + r['notes'])))


if __name__ == '__main__':
    main()
