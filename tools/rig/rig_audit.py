"""Rig audit (Cameron, 18 Dec 2026: "fixing the current rigging on the current characters").

Every rigged character is posed through every clip it has, and the skinned mesh is measured against its rest:
  crush    triangles squashed to under a quarter of their rest area (a joint folding in on itself: elbows, knees,
           a wrist twisting into a candy wrapper), as a share of the model's surface, and the joint they hang on
  stretch  triangles pulled to over three times their rest area
  feet     in the clips that stand (idle, walk, run, strafes, back): the lowest point under the feet's level at
           rest (sinking) or how far it stays off the ground (floating)
Clips borrowed from other rigs (SkeletalModel::learn) are retargeted in the engine and aren't checked here.

Usage: python tools/rig/rig_audit.py [--only name] [--md out.md] [--frames 8]
"""
import argparse, glob, json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'warden'))
sys.path.insert(0, os.path.join(HERE, '..'))
from glbio import Glb
from gs_styles import trs, sample, unit
from model_check import arr, surface

ASSETS = os.path.normpath(os.path.join(HERE, '..', '..', 'app', 'src', 'main', 'assets', 'models'))
STANDS = ('idle', 'walk', 'run', 'strafeL', 'strafeR', 'back')


class Skeleton:
    def __init__(self, g):
        self.g, self.nodes = g, g.json['nodes']
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get('children', [])}
        self.base = {i: (np.array(n.get('translation', [0, 0, 0]), float), np.array(n.get('rotation', [0, 0, 0, 1]), float),
                         np.array(n.get('scale', [1, 1, 1]), float)) for i, n in enumerate(self.nodes)}
        self.order = []
        def visit(i):
            if i in self.order: return
            if i in self.parent: visit(self.parent[i])
            self.order.append(i)
        for i in range(len(self.nodes)): visit(i)
        self.anims = {a.get('name', str(k)): a for k, a in enumerate(g.json.get('animations', []))}

    def world(self, name=None, t=0.0):
        ch = {}
        if name:
            a = self.anims[name]
            for c in a['channels']:
                s = a['samplers'][c['sampler']]
                ch[(c['target']['node'], c['target']['path'])] = (np.array(self.g.read(s['input']), float), np.array(self.g.read(s['output']), float))
        W = {}
        for i in self.order:
            T, R, S = self.base[i]
            if (i, 'translation') in ch: T = sample(*ch[(i, 'translation')], t)
            if (i, 'rotation') in ch: R = unit(sample(*ch[(i, 'rotation')], t))
            if (i, 'scale') in ch: S = sample(*ch[(i, 'scale')], t)
            m = trs(T, R, S)
            W[i] = W[self.parent[i]] @ m if i in self.parent else m
        return W

    def duration(self, name):
        a = self.anims[name]
        return max(float(np.max(self.g.read(s['input']))) for s in a['samplers'])


def skin(P, J, W, joints, ibm, Wd):
    M = np.array([Wd[j] @ ibm[k] for k, j in enumerate(joints)])
    Ph = np.c_[P, np.ones(len(P))]
    out = np.zeros((len(P), 3))
    for c in range(4):
        out += W[:, c:c + 1] * np.einsum('vab,vb->va', M[J[:, c], :3, :], Ph)
    return out


def area(V, T):
    return 0.5 * np.linalg.norm(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]), axis=1)


def audit(path, frames):
    g = Glb(path)
    if not g.json.get('skins') or not g.json.get('animations'): return None
    s = surface(g)
    if s is None: return None
    P, T, J, W = s[:4]
    if J is None: return None
    sk = Skeleton(g)
    skin0 = g.json['skins'][0]
    joints = skin0['joints']
    names = [g.json['nodes'][j].get('name', str(j)) for j in joints]
    ibm = arr(g, skin0['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    J = np.clip(J, 0, len(joints) - 1)
    rest = skin(P, J, W, joints, ibm, sk.world())
    a0 = area(rest, T)
    ok = a0 > np.percentile(a0, 20)          # (slivers left out: they swing wildly and show nothing)
    total = a0[ok].sum()
    dom = J[np.arange(len(J)), W.argmax(1)]  # each vertex's main joint
    tdom = dom[T[:, 0]]
    floor0 = rest[:, 1].min()
    clips = []
    for name in sorted(sk.anims):
        dur = sk.duration(name)
        worst = {'crush': 0.0, 'stretch': 0.0, 't': 0.0, 'cj': '', 'sj': '', 'sink': 0.0, 'float': 0.0}
        for f in np.linspace(0.0, 1.0, frames):
            V = skin(P, J, W, joints, ibm, sk.world(name, dur * f))
            r = np.where(ok, area(V, T) / np.maximum(a0, 1e-12), 1.0)
            cr, st = (r < 0.25) & ok, (r > 3.0) & ok
            c, s_ = a0[cr].sum() / total, a0[st].sum() / total
            if c > worst['crush']:
                worst['crush'], worst['t'] = c, dur * f
                if cr.any(): worst['cj'] = names[np.bincount(tdom[cr], weights=a0[cr]).argmax()]
            if s_ > worst['stretch']:
                worst['stretch'] = s_
                if st.any(): worst['sj'] = names[np.bincount(tdom[st], weights=a0[st]).argmax()]
            if any(name.startswith(x) for x in STANDS):
                low = V[:, 1].min() - floor0
                worst['sink'] = min(worst['sink'], low); worst['float'] = max(worst['float'], low)
        clips.append((name, worst))
    return {'tris': int(len(T)), 'clips': clips, 'height': float(rest[:, 1].max() - floor0)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only'); ap.add_argument('--md'); ap.add_argument('--frames', type=int, default=8)
    ap.add_argument('--json')
    a = ap.parse_args()
    files = sorted(set(glob.glob(os.path.join(ASSETS, 'game', '*.glb')) + glob.glob(os.path.join(ASSETS, 'hero', '*.glb'))))
    files = [f for f in files if '_lod' not in f and 'shadow' not in f and (not a.only or a.only in f)]
    out = {}
    for f in files:
        try: r = audit(f, a.frames)
        except Exception as e: print('!!', os.path.basename(f), e, flush=True); continue
        if not r: continue
        rel = os.path.relpath(f, ASSETS).replace('\\', '/')
        out[rel] = r
        bad = [(n, w) for n, w in r['clips'] if w['crush'] > 0.004 or w['stretch'] > 0.004 or w['sink'] < -0.04 or w['float'] > 0.08]
        print(f"{rel}: {len(r['clips'])} clips, {len(bad)} to look at", flush=True)
        for n, w in sorted(bad, key=lambda x: -max(x[1]['crush'], x[1]['stretch']))[:6]:
            print(f"   {n:22s} crush {100*w['crush']:.2f}% ({w['cj']}) stretch {100*w['stretch']:.2f}% ({w['sj']}) at {w['t']:.2f}s  feet {100*w['sink']:.0f}..{100*w['float']:.0f} cm", flush=True)
    if a.json: json.dump(out, open(a.json, 'w'), indent=1)


if __name__ == '__main__':
    main()
