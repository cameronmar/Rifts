"""Contact sheets of any skinned glb's clips (a beast's, say): N frames a clip, side and
three-quarter views, flat shaded - for checking clips without the phone.

Usage: python clip_render.py <model.glb> <out dir> [clip,clip,...] [--frames N]
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'warden'))
from glbio import Glb


def quat_m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    nframes = 8
    if '--frames' in sys.argv:
        nframes = int(sys.argv[sys.argv.index('--frames') + 1]); args.remove(str(nframes))
    path, outdir = args[:2]
    only = args[2].split(',') if len(args) > 2 else None
    os.makedirs(outdir, exist_ok=True)
    g = Glb(path); J = g.json
    nodes = J['nodes']
    parent = {c: i for i, n in enumerate(nodes) for c in n.get('children', [])}
    order = []
    def visit(i):
        if i in order: return
        if i in parent: visit(parent[i])
        order.append(i)
    for i in range(len(nodes)): visit(i)
    skin = J['skins'][0]; joints = skin['joints']
    ibm = np.array(g.read(skin['inverseBindMatrices']), float).reshape(-1, 4, 4).transpose(0, 2, 1)
    prims = []
    for m in J['meshes']:
        for p in m['primitives']:
            a = p['attributes']
            prims.append((np.array(g.read(a['POSITION']), float), np.array(g.read(a['JOINTS_0']), int),
                          np.array(g.read(a['WEIGHTS_0']), float), np.array(g.read(p['indices']), int).reshape(-1, 3)))
    def views(yaw, pitch):
        yaw, pitch = math.radians(yaw), math.radians(pitch)
        R = np.array([[math.cos(yaw), 0, -math.sin(yaw)], [0, 1, 0], [math.sin(yaw), 0, math.cos(yaw)]])
        Rp = np.array([[1, 0, 0], [0, math.cos(pitch), math.sin(pitch)], [0, -math.sin(pitch), math.cos(pitch)]])
        return Rp @ R
    VIEWS = [views(270, 5), views(215, 15)]
    Ld = np.array([0.4, 0.8, 0.6]); Ld /= np.linalg.norm(Ld)
    for an in J['animations']:
        name = an['name']
        if only and name not in only: continue
        ch = {}
        for c in an['channels']:
            s = an['samplers'][c['sampler']]
            ch[(c['target']['node'], c['target']['path'])] = (np.array(g.read(s['input']), float), np.array(g.read(s['output']), float))
        dur = max(v[0][-1] for v in ch.values())
        S = 300
        im = Image.new('RGB', (S * nframes, (S + 20) * len(VIEWS)), (30, 32, 38))
        for k in range(nframes):
            t = dur * k / max(1, nframes - 1)
            W = {}
            for i in order:
                n = nodes[i]
                T = np.array(n.get('translation', [0, 0, 0]), float); R = np.array(n.get('rotation', [0, 0, 0, 1]), float)
                Sc = np.array(n.get('scale', [1, 1, 1]), float)
                for pth in ('translation', 'rotation', 'scale'):
                    if (i, pth) in ch:
                        ts, vs = ch[(i, pth)]
                        kk = int(np.clip(np.searchsorted(ts, t) - 1, 0, len(ts) - 2))
                        f = np.clip((t - ts[kk]) / max(ts[kk + 1] - ts[kk], 1e-6), 0, 1)
                        v = vs[kk] * (1 - f) + vs[kk + 1] * f
                        if pth == 'translation': T = v
                        elif pth == 'rotation': R = v / np.linalg.norm(v)
                        else: Sc = v
                M = np.eye(4); M[:3, :3] = quat_m(R) * Sc; M[:3, 3] = T
                if 'matrix' in n: M = np.array(n['matrix'], float).reshape(4, 4).T
                W[i] = W[parent[i]] @ M if i in parent else M
            Wj = np.array([W[j] for j in joints]) @ ibm
            tris = []
            for P, Jt, Wt, I in prims:
                Ph = np.c_[P, np.ones(len(P))]
                X = np.zeros((len(P), 3))
                for c in range(4):
                    X += Wt[:, c:c + 1] * np.einsum('nij,nj->ni', Wj[Jt[:, c]], Ph)[:, :3]
                tris.append(X[I])
            T = np.concatenate(tris)
            nrm = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
            nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
            shade = np.abs(nrm @ Ld) * 0.75 + 0.25
            fr = Image.new('RGB', (S, (S + 20) * len(VIEWS)), (30, 32, 38)); dd = ImageDraw.Draw(fr)
            sc = S / 2.2
            for vi, V in enumerate(VIEWS):
                Tv = T @ V.T
                oy = vi * (S + 20)
                dd.line([(0, oy + S - 10), (S, oy + S - 10)], fill=(70, 74, 82))
                for i in np.argsort(-Tv[:, :, 2].mean(1)):
                    q = Tv[i]
                    dd.polygon([(S / 2 + p[0] * sc, oy + S - 10 - p[1] * sc) for p in q],
                               fill=tuple(int(c * shade[i]) for c in (190, 180, 165)))
                if '--bones' in sys.argv:
                    for j in joints:
                        if j in parent and parent[j] in joints:
                            a = W[parent[j]][:3, 3] @ V.T; b = W[j][:3, 3] @ V.T
                            dd.line([(S / 2 + a[0] * sc, oy + S - 10 - a[1] * sc), (S / 2 + b[0] * sc, oy + S - 10 - b[1] * sc)], fill=(255, 60, 60), width=2)
                dd.text((4, oy + S + 4), '%.2f' % t, fill=(200, 200, 200))
            im.paste(fr, (k * S, 0))
        ImageDraw.Draw(im).text((4, 4), name, fill=(255, 255, 255))
        im.save(os.path.join(outdir, name + '.jpg'), quality=85)
        print('rendered', name)


main()
