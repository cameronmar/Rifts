"""Contact sheets of a body's clips on the real mesh, with the greatsword in
the hand (or on the back), skinned the way the engine does it - for checking
gs_styles.py's clips without the phone.

Usage: python gs_render.py <body.glb> <sockets.json> <greatsword.glb> <out dir> [clip,clip,...] [--frames N]
Writes <out dir>/<clip>.jpg (a strip of N frames, three-quarter front view,
hit windows tinted red).
"""
import json, math, os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G


def mesh_of(g):
    """Every skinned primitive: positions, joints, weights, triangles."""
    out = []
    for m in g.json['meshes']:
        for p in m['primitives']:
            a = p['attributes']
            if 'JOINTS_0' not in a: continue
            P = np.array(g.read(a['POSITION']), float)
            Jt = np.array(g.read(a['JOINTS_0']), int)
            Wt = np.array(g.read(a['WEIGHTS_0']), float)
            I = np.array(g.read(p['indices']), int).reshape(-1, 3)
            out.append((P, Jt, Wt, I))
    return out


def main():
    args = [x for x in sys.argv[1:] if not x.startswith('--')]
    nframes = 8
    if '--frames' in sys.argv: nframes = int(sys.argv[sys.argv.index('--frames') + 1]); args.remove(str(nframes))
    # --left a.glb: an item in the left hand too (a shield); several as clip-prefix=file,...
    lefts = {}
    if '--left' in sys.argv:
        spec = sys.argv[sys.argv.index('--left') + 1]; args.remove(spec)
        for part in spec.split(','):
            pre, _, f = part.rpartition('=')
            lefts[pre] = f
    clipset = None
    if '--clips' in sys.argv:
        mod = sys.argv[sys.argv.index('--clips') + 1]; args.remove(mod)
        clipset = __import__(mod).CLIPS
    body, sockets, sword, outdir = args[:4]
    only = args[4].split(',') if len(args) > 4 else None
    os.makedirs(outdir, exist_ok=True)
    g = Glb(body)
    rig = G.Rig(g)
    skin = g.json['skins'][0]
    joints = skin['joints']
    ibm = np.array(g.read(skin['inverseBindMatrices']), float).reshape(-1, 4, 4).transpose(0, 2, 1)
    prims = mesh_of(g)
    sj = json.load(open(sockets))
    sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T
    back = np.array(sj['BackSheath']['matrix'], float).reshape(4, 4).T if 'BackSheath' in sj else None
    sw = Glb(sword)
    sp = sw.json['meshes'][0]['primitives'][0]
    SP = np.array(sw.read(sp['attributes']['POSITION']), float)
    SI = np.array(sw.read(sp['indices']), int).reshape(-1, 3)
    anims = {a['name']: a for a in g.json['animations']}
    # Two views: three-quarter front (the camera to the front-right, a little
    # above) and the left side (the character facing right).
    def view(yaw, pitch):
        yaw, pitch = math.radians(yaw), math.radians(pitch)
        R = np.array([[math.cos(yaw), 0, -math.sin(yaw)], [0, 1, 0], [math.sin(yaw), 0, math.cos(yaw)]])
        Rp = np.array([[1, 0, 0], [0, math.cos(pitch), math.sin(pitch)], [0, -math.sin(pitch), math.cos(pitch)]])
        return Rp @ R
    VIEWS = [view(215, 12), view(270, 5)]
    L = G.unit(np.array([0.4, 0.8, 0.6]))
    names = [c['name'] for c in (clipset or G.CLIPS)] if not only else only
    def mesh_item(path):
        if not path: return None
        gg = Glb(path); pp = gg.json['meshes'][0]['primitives'][0]
        return (np.array(gg.read(pp['attributes']['POSITION']), float), np.array(gg.read(pp['indices']), int).reshape(-1, 3))
    left_items = {pre: mesh_item(f) for pre, f in lefts.items()}
    F = np.diag([-1.0, 1, 1, 1]); sock_l = F @ sock @ F
    for name in names:
        if name not in anims: print('no', name); continue
        ev = anims[name].get('extras', {}).get('events', [])
        wins = list(zip([e['t'] for e in ev if e['name'] == 'hit_open'], [e['t'] for e in ev if e['name'] == 'hit_close']))
        grab = next((e['t'] for e in ev if e['name'] in ('grab', 'release')), None)
        _, dur = rig.channels(name)
        S = 300
        im = Image.new('RGB', (S * nframes, (S + 20) * len(VIEWS)), (30, 32, 38))
        d = ImageDraw.Draw(im)
        hip0 = None
        for k in range(nframes):
            t = dur * k / (nframes - 1)
            rig.set_local(rig.local(name, t))
            Wj = np.array([rig.W[j] for j in joints]) @ ibm
            tris, cols = [], []
            for P, Jt, Wt, I in prims:
                Ph = np.c_[P, np.ones(len(P))]
                X = np.zeros((len(P), 3))
                for c in range(4):
                    M = Wj[Jt[:, c]]
                    X += Wt[:, c:c + 1] * np.einsum('nij,nj->ni', M, Ph)[:, :3]
                tris.append(X[I]); cols.append(np.full(len(I), 0))
            onback = name in ('gs_draw',) and grab is not None and t < grab or name == 'gs_sheathe' and grab is not None and t >= grab
            if name == 'gs_death':
                drop = next((e['t'] for e in ev if e['name'] == 'sword_drop'), 99)
                onback = None if t >= drop else False
            if onback is not None:
                Wg = (rig.W[rig.index['Spine02']] @ back) if (onback and back is not None) else (rig.W[rig.index['RightHand']] @ sock)
                X = (Wg @ np.c_[SP, np.ones(len(SP))].T).T[:, :3]
                tris.append(X[SI]); live = any(a <= t <= b for a, b in wins)
                cols.append(np.full(len(SI), 2 if live else 1))
            li = next((v for pre, v in sorted(left_items.items(), key=lambda x: -len(x[0])) if name.startswith(pre)), None)
            if li is not None:
                Wl = rig.W[rig.index['LeftHand']] @ sock_l
                X = (Wl @ np.c_[li[0], np.ones(len(li[0]))].T).T[:, :3]
                tris.append(X[li[1]]); cols.append(np.full(len(li[1]), 1))
            T = np.concatenate(tris); C = np.concatenate(cols)
            if hip0 is None: hip0 = rig.pos('Hips').copy()
            n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
            nl = np.linalg.norm(n, axis=1, keepdims=True); n = n / np.maximum(nl, 1e-9)
            shade = np.abs(n @ L) * 0.75 + 0.25
            sc = S / 2.6
            for vi, V in enumerate(VIEWS):
                Tv = (T - hip0 * [1, 0, 1]) @ V.T
                order = np.argsort(-Tv[:, :, 2].mean(1))
                oy = vi * (S + 20)
                for i in order:
                    q = Tv[i]
                    pts = [(k * S + S / 2 + p[0] * sc, oy + S - 10 - p[1] * sc) for p in q]
                    base = ((176, 160, 140), (215, 215, 225), (255, 90, 80))[C[i]]
                    col = tuple(int(c * shade[i]) for c in base)
                    d.polygon(pts, fill=col)
                d.text((k * S + 4, oy + S + 4), '%.2f' % t, fill=(200, 200, 200))
        d.text((4, 4), name, fill=(255, 255, 255))
        im.save(os.path.join(outdir, name + '.jpg'), quality=85)
        print('rendered', name)


main()
