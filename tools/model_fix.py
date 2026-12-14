"""Mends what model_check.py finds, in place, and leaves everything else in the file as it was:
  tears  vertices in one place with different bone weights all get the same (their average), so the
         seam can't pull apart
  holes  each small opening that shows (model_check.shows) is closed with a few triangles. They use
         copies of the ring's own vertices, added at the end (so anything that refers to a vertex by
         number still does), all with one vertex's texture place: the patch takes the colour beside it.

Usage: python tools/model_fix.py <model.glb>... | --all   [--dry]
Then run model_check.py again, and look at what changed.
"""
import argparse, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import model_check as M
from glbio import Glb, _FMT, _N

WIDEST = 0.04            # of the model's size, as model_check's small openings
NARROWEST = 0.0005


def raw(g, i):
    """An accessor's rows as stored (a normalised byte stays a byte)."""
    a = dict(g.json['accessors'][i]); norm = a.pop('normalized', None)
    keep = g.json['accessors'][i]; g.json['accessors'][i] = a
    out = M.arr(g, i)
    g.json['accessors'][i] = keep
    return out, norm


def append(g, rows, like, target):
    """A new accessor holding `rows`, stored the way accessor `like` is (aligned to four bytes a row)."""
    old = g.json['accessors'][like]
    dt, n = np.dtype(M.CT[old['componentType']]), _N[old['type']]
    data = np.asarray(rows).reshape(-1, n)
    if dt.kind != 'f': data = np.round(data)
    data = data.astype(dt)
    row = dt.itemsize * n
    stride = row if target == 34963 else (row + 3) // 4 * 4
    buf = np.zeros((len(data), stride), np.uint8)
    buf[:, :row] = np.frombuffer(data.tobytes(), np.uint8).reshape(len(data), row)
    while len(g.bin) % 4: g.bin += b'\0'
    bv = {'buffer': 0, 'byteOffset': len(g.bin), 'byteLength': buf.size, 'target': target}
    if target == 34962 and stride != row: bv['byteStride'] = stride
    g.bin += buf.tobytes()
    g.json['bufferViews'].append(bv)
    acc = {'bufferView': len(g.json['bufferViews']) - 1, 'componentType': old['componentType'], 'count': len(data), 'type': old['type']}
    if old.get('normalized'): acc['normalized'] = True
    if 'min' in old:
        acc['min'] = [float(x) for x in data.min(0)]; acc['max'] = [float(x) for x in data.max(0)]
        if dt.kind != 'f': acc['min'] = [int(x) for x in acc['min']]; acc['max'] = [int(x) for x in acc['max']]
    g.json['accessors'].append(acc)
    return len(g.json['accessors']) - 1


def put(g, i, rows):
    """Writes an accessor's rows back where they were."""
    a = g.json['accessors'][i]; bv = g.json['bufferViews'][a['bufferView']]
    dt, n = np.dtype(M.CT[a['componentType']]), _N[a['type']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    stride = bv.get('byteStride', 0) or dt.itemsize * n
    data = np.asarray(rows, float)
    if dt.kind != 'f': data = np.round(data * ({1: 255, 2: 65535}[dt.itemsize] if a.get('normalized') else 1))
    data = data.astype(dt)
    for k in range(len(data)): g.bin[off + k * stride:off + k * stride + dt.itemsize * n] = data[k].tobytes()


def prims(g):
    return [p for m in g.json.get('meshes', []) for p in m['primitives'] if p.get('mode', 4) == 4]


def mend_seams(g):
    """Same place, same weights. Returns how many vertices changed."""
    ps = prims(g)
    if not g.json.get('skins') or not all('JOINTS_0' in p['attributes'] for p in ps): return 0
    n = len(g.json['skins'][0]['joints'])
    # A vertex buffer can be shared by several primitives: once each.
    seen, parts = set(), []
    for p in ps:
        k = p['attributes']['POSITION']
        if k not in seen: seen.add(k); parts.append(p['attributes'])
    P = np.concatenate([M.arr(g, a['POSITION']) for a in parts])
    J = np.concatenate([M.arr(g, a['JOINTS_0']).astype(int) for a in parts])
    W = np.concatenate([M.arr(g, a['WEIGHTS_0']) for a in parts])
    _, inv, cnt = np.unique(np.round(P / 1e-5).astype(np.int64), axis=0, return_inverse=True, return_counts=True)
    inv = inv.ravel()
    order = np.argsort(inv, kind='stable')
    changed = np.zeros(len(P), bool)
    start = 0
    for c in cnt:
        ids = order[start:start + c]; start += c
        if c < 2: continue
        full = np.zeros((c, n))
        for s in range(4): np.add.at(full, (np.arange(c), J[ids, s]), W[ids, s])
        if np.abs(full - full[0]).sum(1).max() <= 0.02: continue
        mean = full.mean(0)
        top = np.argsort(-mean)[:4]
        w = mean[top] / mean[top].sum()
        for v in ids: J[v] = np.where(w > 0, top, 0); W[v] = w
        changed[ids] = True
    if not changed.any(): return 0
    at = 0
    for a in parts:
        m = g.json['accessors'][a['POSITION']]['count']
        if changed[at:at + m].any():
            for name, all_ in (('JOINTS_0', J), ('WEIGHTS_0', W)): put(g, a[name], all_[at:at + m])
        at += m
    return int(changed.sum())


def caps(P, loop):
    """Triangles closing a ring (its edges run the way the faces beside it do, so these run back), cut
    from its sharpest corner each time and kept as even as they come."""
    ring, out = list(loop)[::-1], []
    while len(ring) > 3:
        best, pick = None, 0
        for i in range(len(ring)):
            a, b, c = P[ring[i - 1]], P[ring[i]], P[ring[(i + 1) % len(ring)]]
            cost = np.linalg.norm(c - a)                          # the shortest new edge
            if best is None or cost < best: best, pick = cost, i
        out.append((ring[pick - 1], ring[pick], ring[(pick + 1) % len(ring)]))
        ring.pop(pick)
    out.append(tuple(ring))
    return out


def fill(g):
    """Closes the openings that show. Returns how many."""
    ps = prims(g)
    P, T, _, _ = M.surface(g)
    size = float(np.linalg.norm(P.max(0) - P.min(0)))
    _, weld = np.unique(np.round(P / (size * 1e-6)).astype(np.int64), axis=0, return_inverse=True); weld = weld.ravel()
    Pw = np.zeros((weld.max() + 1, 3)); Pw[weld] = P
    t = weld[T]
    ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
    _, loops = M.rings(Pw, t[ok])
    todo = [x for x in loops if x[0] < WIDEST * size and x[1] > NARROWEST * size and M.shows(Pw, t[ok], x[3], size)]
    if not todo: return 0
    # Which primitive each vertex is in, and a vertex that stands for each place in the ring.
    base = np.cumsum([0] + [g.json['accessors'][p['attributes']['POSITION']]['count'] for p in ps])
    used = np.unique(T)
    new = {k: ([], []) for k in range(len(ps))}                  # primitive: (vertices copied, (u, v) taken from), triangles
    for _size, _width, _c, loop in todo:
        pick = {w: used[weld[used] == w] for w in set(loop)}
        prim = int(np.bincount([int(np.searchsorted(base, v, 'right') - 1) for w in loop for v in pick[w]], minlength=len(ps)).argmax())
        verts, tris = new[prim]
        mine = {}
        for w in loop:
            here = [v for v in pick[w] if base[prim] <= v < base[prim + 1]]
            mine[w] = int(here[0] if here else pick[w][0])
        colour = next(v for v in mine.values() if base[prim] <= v < base[prim + 1])
        number = {}
        for w in loop:
            if w not in number:
                number[w] = len(verts)
                v = mine[w] if base[prim] <= mine[w] < base[prim + 1] else colour
                verts.append((v - base[prim], colour - base[prim], Pw[w]))
        tris += [tuple(number[w] for w in tri) for tri in caps(Pw, loop)]
    for k, (verts, tris) in new.items():
        if not tris: continue
        p = ps[k]; a = p['attributes']
        count = g.json['accessors'][a['POSITION']]['count']
        src, col = np.array([v[0] for v in verts]), np.array([v[1] for v in verts])
        fresh = {}
        for name, i in a.items():
            rows, _ = raw(g, i)
            extra = rows[col] if name.startswith(('TEXCOORD', 'COLOR')) else rows[src].copy()
            if name == 'POSITION': extra = np.array([v[2] for v in verts])
            fresh[name] = append(g, np.concatenate([rows, extra]), i, 34962)
        idx, _ = raw(g, p['indices'])
        rows = np.concatenate([idx.ravel(), np.array(tris).ravel() + count])
        like = p['indices']
        limit = {5121: 255, 5123: 65535, 5125: 2 ** 32 - 1}[g.json['accessors'][like]['componentType']]
        if rows.max() > limit:
            g.json['accessors'].append(dict(g.json['accessors'][like], componentType=5125))
            like = len(g.json['accessors']) - 1
        p['indices'] = append(g, rows, like, 34963)
        p['attributes'] = dict(a, **fresh)
    return len(todo)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('models', nargs='*'); ap.add_argument('--all', action='store_true'); ap.add_argument('--dry', action='store_true')
    ap.add_argument('--skip', default='')
    a = ap.parse_args()
    files = a.models or (sorted(os.path.join(d, f) for d, _, fs in os.walk(M.ASSETS) for f in fs if f.endswith('.glb')) if a.all else [])
    skip = [s for s in a.skip.split(',') if s]
    import gs_styles as G
    total = [0, 0, 0]
    for f in files:
        short = os.path.relpath(f, M.ASSETS).replace('\\', '/')
        if any(short.endswith(s) for s in skip): continue
        g = Glb(f)
        if not prims(g): continue
        seams = mend_seams(g)
        holes = 0
        for _ in range(0 if M.meant(f) else 4):                                       # (closing one can free another beside it)
            n = fill(g)
            holes += n
            if not n: break
        if not seams and not holes: continue
        total[0] += 1; total[1] += seams; total[2] += holes
        print('%-50s seam vertices %3d  holes closed %2d' % (short, seams, holes), flush=True)
        if not a.dry:
            if holes: G.compact(g)
            g.save(f)
    print('%d models%s: %d seam vertices given one set of weights, %d holes closed' % (total[0], ' would change' if a.dry else ' changed', total[1], total[2]))


if __name__ == '__main__':
    main()
