"""The library moves: Meshy's motion clips (whole-body performances, with real footwork) on the player's
skeleton, for moves.py to build the weapons' attacks from.

Each joint keeps the source's turn away from its own bind pose, in world space (as retarget_clips.py does,
without Blender), so any Meshy rig's clips fit; the hips' travel is scaled by the hips' height.

Sources (tools/warden/library_src/*.glb, meshes stripped): the 29 moves bought for the player on 29 Nov 2026
(92 credits with the rig), and tools/races/enemy_moves.glb (21 Nov, the orc's rig). The player's own
library clips (Attack, Thrust_Slash ...) are already on the body.

Usage: python library.py <body.glb> <out.glb> [--strip <source.glb> <out.glb>]
Writes every clip, as Lib_<name>, onto the body (its own clips stay).
"""
import glob, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = sorted(glob.glob(os.path.join(HERE, 'library_src', '*.glb'))) + [os.path.join(HERE, '..', 'races', 'enemy_moves.glb')]
FPS = 30.0


def rot(m): return m / np.linalg.norm(m, axis=0)


def strip(src, out):
    """A source without its mesh and pictures (the skin stays, for the bind pose)."""
    g = Glb(src)
    J = g.json
    for k in ('meshes', 'materials', 'textures', 'images', 'samplers'): J.pop(k, None)
    for n in J['nodes']: n.pop('mesh', None)
    J['meshes'] = []
    G.compact(g)
    J.pop('meshes', None)
    g.save(out)


def bind(g, rig):
    """Each joint's bind pose in world space (by name): where the mesh was when it was skinned."""
    skin = g.json['skins'][0]
    ib = np.array(g.read(skin['inverseBindMatrices']), float).reshape(-1, 4, 4).transpose(0, 2, 1)
    return {g.json['nodes'][j]['name']: np.linalg.inv(ib[k]) for k, j in enumerate(skin['joints'])}


def upright(B):
    """The turn that takes a bind pose's own axes to the body's: up along hips to head, right along the arms
    (a source may be laid down, or face another way, or be in centimetres)."""
    up = G.unit(B['Head'][:3, 3] - B['Hips'][:3, 3])
    r = B['RightArm'][:3, 3] - B['LeftArm'][:3, 3]
    r = G.unit(r - (r @ up) * up)
    return np.stack([r, up, np.cross(r, up)], 1)


def add(g, rig, src):
    gs = Glb(src)
    rs = G.Rig(gs)
    Bs, Bt = bind(gs, rs), bind(g, rig)
    Us, Ut = upright(Bs), upright(Bt)
    over = Ut @ Us.T                                        # source world -> the player's world
    names = [n for n in (rig.nodes[i].get('name') for i in rig.order) if n in Bt and n in Bs]
    size = np.linalg.norm(Bt['Hips'][:3, 3] - Bt['LeftFoot'][:3, 3]) / np.linalg.norm(Bs['Hips'][:3, 3] - Bs['LeftFoot'][:3, 3])
    hips = rig.index['Hips']
    done = []
    for an in gs.json['animations']:
        name = 'Lib_' + an['name'].split('|')[-2 if an['name'].startswith('Armature|') else -1]
        _, dur = rs.channels(an['name'])
        times = np.arange(0.0, dur + 1e-6, 1 / FPS)
        rows = {rig.index[n]: [] for n in names}
        place = []
        for t in times:
            rs.set_local(rs.local(an['name'], t))
            rig.set_local({i: [rig.base[i][0].copy(), rig.base[i][1].copy(), rig.base[i][2]] for i in rig.order})
            moved = (rs.pos('Hips') - Bs['Hips'][:3, 3]) * size
            W = rig.W[hips].copy(); W[:3, 3] = Bt['Hips'][:3, 3] + over @ moved
            P = rig.W[rig.parent[hips]]
            rig.L[hips][0] = (np.linalg.inv(P) @ np.append(W[:3, 3], 1))[:3]
            rig.solve()
            for n in names:                                 # (parents first: rig.order's order)
                turn = over @ rot(rs.W[rs.index[n]][:3, :3]) @ rot(Bs[n][:3, :3]).T @ over.T
                i = rig.index[n]
                Wn = rig.W[i].copy()
                Wn[:3, :3] = turn @ rot(Bt[n][:3, :3]) * np.linalg.norm(Wn[:3, :3], axis=0)
                rig.set_world(n, Wn)
            for n in names: rows[rig.index[n]].append(rig.L[rig.index[n]][1].copy())
            place.append(rig.L[hips][0].copy())
        J = g.json
        J['animations'] = [x for x in J['animations'] if x['name'] != name]
        tin = g.append([float(t) for t in times], 5126, 'SCALAR')
        J['accessors'][tin]['min'], J['accessors'][tin]['max'] = [0.0], [float(times[-1])]
        samplers, chans = [], []
        for i, qs in rows.items():
            for k in range(1, len(qs)):
                if qs[k] @ qs[k - 1] < 0: qs[k] = -qs[k]
            samplers.append({'input': tin, 'output': g.append([tuple(float(x) for x in q) for q in qs], 5126, 'VEC4'), 'interpolation': 'LINEAR'})
            chans.append({'sampler': len(samplers) - 1, 'target': {'node': i, 'path': 'rotation'}})
        samplers.append({'input': tin, 'output': g.append([tuple(float(x) for x in p) for p in place], 5126, 'VEC3'), 'interpolation': 'LINEAR'})
        chans.append({'sampler': len(samplers) - 1, 'target': {'node': hips, 'path': 'translation'}})
        J['animations'].append({'name': name, 'samplers': samplers, 'channels': chans, 'extras': {}})
        done.append('%s %.1fs' % (name, dur))
    print(os.path.basename(src), 'size x%.3f' % size, '|', ', '.join(done), flush=True)


def main():
    if '--strip' in sys.argv:
        k = sys.argv.index('--strip')
        return strip(sys.argv[k + 1], sys.argv[k + 2])
    g = Glb(sys.argv[1])
    rig = G.Rig(g)
    for src in SOURCES: add(g, rig, src)
    G.compact(g)
    g.save(sys.argv[2])


if __name__ == '__main__':
    main()
