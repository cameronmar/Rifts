"""Smooths bone weights where the rig audit finds skin crushed or stretched (tools/rig/rig_audit.py): only those
patches change (and a ring round them). Each vertex there takes a share of its neighbours' weights, a few rounds;
vertices in one place keep one set of weights (no tears); four bones each, adding to one. Then the model is
audited again and kept only if its worst clip is better and no clip is worse by more than a little.

Usage: python tools/rig/rig_fix.py MODEL... [--rounds 6] [--dry]"""
import argparse, os, sys, shutil
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..')); sys.path.insert(0, os.path.join(HERE, '..', 'warden'))
from rig_audit import Glb, Skeleton, arr, skin, area, audit, ASSETS
import model_check as M
from model_fix import put, prims


def parts_of(g):
    seen, parts = {}, []
    for p in prims(g):
        k = p['attributes']['POSITION']
        if k not in seen: seen[k] = len(parts); parts.append(p['attributes'])
    base, at = [], 0
    for a in parts: base.append(at); at += g.json['accessors'][a['POSITION']]['count']
    tris = []
    for p in prims(g):
        b = base[seen[p['attributes']['POSITION']]]
        idx = M.arr(g, p['indices']).astype(np.int64).ravel() if 'indices' in p else np.arange(g.json['accessors'][p['attributes']['POSITION']]['count'])
        tris.append(idx[:len(idx) // 3 * 3].reshape(-1, 3) + b)
    return parts, np.concatenate(tris)


def score(r):
    return max(max(w['crush'], w['stretch']) for _, w in r['clips']), {n: max(w['crush'], w['stretch']) for n, w in r['clips']}


def fix(path, rounds, frames=8, dry=False):
    before = audit(path, frames)
    if before is None: return None, None, 0, 0.0, 0.0, []   # (no clips of its own: nothing to measure by)
    b_worst, b_clip = score(before)
    g = Glb(path)
    parts, T = parts_of(g)
    P = np.concatenate([M.arr(g, a['POSITION']) for a in parts])
    J = np.concatenate([M.arr(g, a['JOINTS_0']).astype(int) for a in parts])
    W = np.concatenate([M.arr(g, a['WEIGHTS_0']) for a in parts])
    s0 = g.json['skins'][0]; joints = s0['joints']; n = len(joints)
    J = np.clip(J, 0, n - 1)
    ibm = arr(g, s0['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    sk = Skeleton(g)
    rest = skin(P, J, W, joints, ibm, sk.world())
    a0 = area(rest, T); ok = a0 > np.percentile(a0, 20)
    bad = np.zeros(len(P), bool)
    for name in sk.anims:
        dur = sk.duration(name)
        for f in np.linspace(0, 1, frames):
            V = skin(P, J, W, joints, ibm, sk.world(name, dur * f))
            r = area(V, T) / np.maximum(a0, 1e-12)
            hit = ok & ((r < 0.25) | (r > 3.0))
            bad[T[hit].ravel()] = True
    # One place, one vertex (seams), and its neighbours.
    _, inv = np.unique(np.round(P / 1e-5).astype(np.int64), axis=0, return_inverse=True); inv = inv.ravel()
    U = inv.max() + 1
    edges = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
    e = np.unique(np.sort(inv[edges], 1), axis=0); e = e[e[:, 0] != e[:, 1]]
    ub = np.zeros(U, bool); ub[inv[bad]] = True
    for _ in range(1):   # a ring round them
        grow = ub.copy(); grow[e[ub[e[:, 0]], 1]] = True; grow[e[ub[e[:, 1]], 0]] = True; ub = grow
    if not ub.any(): return before, before, 0
    F = np.zeros((U, n)); cnt = np.zeros(U)
    for c in range(4): np.add.at(F, (inv, J[:, c]), W[:, c])
    np.add.at(cnt, inv, 1); F /= cnt[:, None]
    deg = np.zeros(U); np.add.at(deg, e[:, 0], 1); np.add.at(deg, e[:, 1], 1)
    for _ in range(rounds):
        S = np.zeros_like(F); np.add.at(S, e[:, 0], F[e[:, 1]]); np.add.at(S, e[:, 1], F[e[:, 0]])
        avg = S / np.maximum(deg, 1)[:, None]
        F[ub] = 0.5 * F[ub] + 0.5 * avg[ub]
    top = np.argsort(-F, 1)[:, :4]
    w = np.take_along_axis(F, top, 1); w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    changed = ub[inv]
    J2, W2 = J.copy(), W.copy()
    J2[changed] = np.where(w[inv[changed]] > 0, top[inv[changed]], 0); W2[changed] = w[inv[changed]]
    if dry: return before, None, int(changed.sum())
    tmp = path + '.fix.glb'
    at = 0
    for a in parts:
        m = g.json['accessors'][a['POSITION']]['count']
        if changed[at:at + m].any():
            put(g, a['JOINTS_0'], J2[at:at + m]); put(g, a['WEIGHTS_0'], W2[at:at + m])
        at += m
    g.save(tmp)
    after = audit(tmp, frames)
    a_worst, a_clip = score(after)
    worse = [c for c in a_clip if a_clip[c] > b_clip.get(c, 0) + 0.002]
    keep = a_worst < b_worst - 0.002 and not worse
    if keep: shutil.move(tmp, path)
    else: os.remove(tmp)
    return before, after if keep else None, int(changed.sum()), b_worst, a_worst, worse


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('models', nargs='+'); ap.add_argument('--rounds', type=int, default=6); ap.add_argument('--dry', action='store_true')
    a = ap.parse_args()
    for m in a.models:
        p = m if os.path.isabs(m) else os.path.join(ASSETS, m)
        try: res = fix(p, a.rounds, dry=a.dry)
        except Exception as e: print(m, '!!', e, flush=True); continue
        if res[0] is None: print(m, ': no clips of its own, left as it is', flush=True); continue
        if a.dry: print(m, 'would change', res[2], 'vertices'); continue
        print(f"{m}: {res[2]} vertices smoothed; worst {100*res[3]:.2f}% -> {100*res[4]:.2f}%; {'KEPT' if res[1] else 'not kept'}" + (f"; worse: {res[5][:4]}" if res[5] else ''), flush=True)
