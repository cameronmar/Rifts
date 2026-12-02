"""Quick strips of a body's clips, to look at motion: the light body, a line for the weapon with the tip's
path, and the ground. The camera doesn't follow, so travel shows. --peaks lists when the weapon's tip (or a
hand, --hand Left) is fastest, where it's going, and how far the body has travelled by then.

Usage: python strips.py <body.glb> <out.jpg> clip[:from-to],... [--weapon sword|greatsword|staff|none] [--frames 12] [--hand Right] [--peaks] [--yaw 60]
"""
import json, math, os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G

GAME = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'app', 'src', 'main', 'assets', 'models', 'game')
WEAPONS = {'sword': (-0.12, 0.82), 'greatsword': (-0.27, 1.238), 'staff': (-0.65, 1.41), 'none': (0.0, 0.0)}


def opt(name, default):
    if name not in sys.argv: return default
    k = sys.argv.index(name); v = sys.argv[k + 1]; del sys.argv[k:k + 2]; return v


def main():
    weapon, nf, hand, yaw = opt('--weapon', 'sword'), int(opt('--frames', 12)), opt('--hand', 'Right'), math.radians(float(opt('--yaw', 60)))
    peaks = '--peaks' in sys.argv
    if peaks: sys.argv.remove('--peaks')
    body, out, names = sys.argv[1], sys.argv[2], sys.argv[3].split(',')
    g = Glb(body); rig = G.Rig(g)
    sj = json.load(open(os.path.join(GAME, 'warden_sockets.json')))
    sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T
    sock[:3, :3] /= np.linalg.norm(sock[:3, 0])
    lod = Glb(os.path.join(GAME, 'warden_lod.glb'))
    skin = lod.json['skins'][0]
    sn = [lod.json['nodes'][j]['name'] for j in skin['joints']]
    ib = np.array(lod.read(skin['inverseBindMatrices']), float).reshape(-1, 4, 4).transpose(0, 2, 1)
    P, Jt, Wt, I = [], [], [], []
    for m in lod.json['meshes']:
        for p in m['primitives']:
            a = p['attributes']; b = sum(len(x) for x in P)
            P.append(np.array(lod.read(a['POSITION']), float)); Jt.append(np.array(lod.read(a['JOINTS_0']), int)); Wt.append(np.array(lod.read(a['WEIGHTS_0']), float))
            I.append(np.array(lod.read(p['indices']), int).reshape(-1, 3) + b)
    P, Jt, Wt, I = map(np.concatenate, (P, Jt, Wt, I))
    Ph = np.c_[P, np.ones(len(P))]
    butt, tipy = WEAPONS[weapon]
    cy, sy = math.cos(yaw), math.sin(yaw)
    V = np.array([[cy, 0, -sy], [0, 1, 0], [sy, 0, cy]]); tilt = math.radians(8)
    V = np.array([[1, 0, 0], [0, math.cos(tilt), -math.sin(tilt)], [0, math.sin(tilt), math.cos(tilt)]]) @ V
    H = 150
    rows = []

    def points(name, t):
        rig.set_local(rig.local(name, t))
        if weapon == 'none':
            c = rig.pos(hand + 'Hand').copy(); return c, c
        W = rig.W[rig.index['RightHand']]
        W = W.copy(); s = np.linalg.norm(W[:3, 0])
        M = np.array(W); M[:3, :3] /= s
        o = (W @ np.array(json_sock) )[:3, 3]
        y = (W @ json_sock)[:3, 1]; y = y / np.linalg.norm(y)
        return o + y * butt, o + y * tipy
    json_sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T

    for spec in names:
        name, _, span = spec.partition(':')
        if name not in rig.anims: print('no', name); continue
        _, dur = rig.channels(name)
        t0, t1 = (float(x) for x in span.split('-')) if span else (0.0, dur)
        if peaks:
            ts = np.arange(t0, t1, 1 / 60)
            tip = []; hips = []
            for t in ts:
                tip.append(points(name, t)[1]); hips.append(rig.pos('Hips').copy())
            tip, hips = np.array(tip), np.array(hips)
            rel = tip - hips
            sp = np.linalg.norm(np.gradient(rel, axis=0), axis=1) * 60
            sp = np.convolve(sp, [.25, .5, .25], 'same')
            found = [i for i in range(3, len(ts) - 3) if sp[i] == sp[max(0, i - 9):i + 10].max() and sp[i] > 0.42 * sp.max()]
            print('%-26s %.2f s' % (name, dur))
            for i in found:
                v = np.gradient(rel, axis=0)[i]; v = v / max(1e-9, np.linalg.norm(v))
                d = hips[i] - hips[0]
                print('    fastest %.2f s %5.1f m/s | going right %+.1f up %+.1f forward %+.1f | tip at right %+.2f up %.2f forward %+.2f of the hips | body has moved forward %+.2f right %+.2f m' % (
                    ts[i], sp[i], -v[0], v[1], v[2], -rel[i][0], tip[i][1], rel[i][2], d[2], -d[0]))
        x0 = None
        W_ = 118
        im = Image.new('RGB', (W_ * nf, H), (28, 31, 38)); dr = ImageDraw.Draw(im)
        scale = H / 2.75
        for k in range(nf):
            t = t0 + (t1 - t0) * k / max(1, nf - 1)
            rig.set_local(rig.local(name, t))
            Mx = np.array([rig.W[rig.index[n]] @ ib[i] if n in rig.index else np.eye(4) for i, n in enumerate(sn)])
            X = np.zeros((len(P), 3))
            for c in range(4): X += Wt[:, c:c + 1] * np.einsum('nij,nj->ni', Mx[Jt[:, c]], Ph)[:, :3]
            if x0 is None: x0 = rig.pos('Hips').copy() * [1, 0, 1]
            # Each picture is centred on the body, with a mark for where it started.
            here = rig.pos('Hips').copy() * [1, 0, 1]
            def scr(q): q = (np.asarray(q) - here) @ V.T; return np.stack([W_ * k + W_ / 2 + q[..., 0] * scale, H - 20 - q[..., 1] * scale], -1)
            Xv = (X - here) @ V.T
            T = X[I]; n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= np.maximum(1e-9, np.linalg.norm(n, axis=1, keepdims=True))
            depth = Xv[I][:, :, 2].mean(1)
            Sx = scr(X)
            s0 = scr(x0); s1 = scr(here)
            dr.line([tuple(s0), tuple(s1)], fill=(90, 160, 255), width=2)
            butt_, tip_ = points(name, t)
            for i in np.argsort(depth):
                sh = 0.35 + 0.65 * abs(float(n[i] @ np.array([0.3, 0.75, 0.6])))
                dr.polygon([tuple(q) for q in Sx[I[i]]], fill=tuple(int(c * sh) for c in (196, 178, 156)))
            path = [tuple(scr(points(name, max(t0, t - 0.16 * (1 - j / 7)))[1])) for j in range(8)]
            dr.line(path, fill=(255, 190, 90), width=1)
            if weapon != 'none': dr.line([tuple(scr(butt_)), tuple(scr(tip_))], fill=(235, 240, 255), width=2)
            dr.text((W_ * k + 3, H - 12), '%.2f' % t, fill=(170, 170, 180))
        dr.text((4, 2), name + (' ' + span if span else ''), fill=(255, 255, 255))
        rows.append(im)
    sheet = Image.new('RGB', (max(r.size[0] for r in rows), sum(r.size[1] + 2 for r in rows)))
    y = 0
    for r in rows: sheet.paste(r, (0, y)); y += r.size[1] + 2
    sheet.save(out, quality=90)
    print('wrote', out, sheet.size)


if __name__ == '__main__':
    main()
