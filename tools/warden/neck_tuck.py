"""Keeps one neck surface at every height. Above a head's hem the body's neck sits
just inside the head's (every preset's, at each height and angle), so the two can't
cross in patches; below the hem the front of the throat eases in to meet the hem
ring. Nothing moves at or below the shirt's collar, which has to stay closed round
the neck. Only ever pulls vertices inward, so it's safe to rerun.

Usage: python neck_tuck.py <body.glb> <out.glb> <hem y> <shirt.glb> <head.glb>...
"""
import sys
import numpy as np
from glbio import Glb
from neck_patch import load, open_edge_points

INSIDE = 0.005      # metres inside the head
FUNNEL = 0.05       # metres below the hem where the throat starts to come in
CLEAR = 0.012       # metres above the collar before anything moves
THROAT = 0.9        # radians either side of the front that ease in (the sides keep the shirt closed)
SHOULDER = 0.03     # metres above the hem the sides stay put, closing the shirt's neck hole
ANGLES = 36
LAYER = 0.01


def polar(P, cx, cz):
    return np.hypot(P[:, 0] - cx, P[:, 2] - cz), np.arctan2(P[:, 0] - cx, P[:, 2] - cz)


def bin_of(a):
    return np.minimum(((a + np.pi) / (2 * np.pi) * ANGLES).astype(int), ANGLES - 1)


def main():
    body, out = sys.argv[1:3]
    hem = float(sys.argv[3])
    g, prim, P, _ = load(body)
    at = prim['attributes']
    names = [g.json['nodes'][j].get('name') for j in g.json['skins'][0]['joints']]
    ibm = g.read(g.json['skins'][0]['inverseBindMatrices'])
    head_at = np.linalg.inv(np.array(ibm[names.index('Head')]).reshape(4, 4).T)[:3, 3]
    cx, cz = head_at[0], head_at[2] - 0.05

    # The collar's height round the neck.
    edge = open_edge_points(*load(sys.argv[4])[2:])
    edge = edge[(edge[:, 1] > head_at[1] - 0.33) & (np.abs(edge[:, 0] - cx) < 0.16)]
    _, ea = polar(edge, cx, cz)
    collar = np.full(ANGLES, np.nan)
    for k in range(ANGLES):
        here = edge[bin_of(ea) == k, 1]
        if len(here): collar[k] = np.percentile(here, 85)
    ok = ~np.isnan(collar)
    collar = np.interp(np.arange(ANGLES), np.where(ok)[0], collar[ok], period=ANGLES)

    top = head_at[1] + 0.12
    layers = int((top - hem) / LAYER) + 1
    # The narrowest head at each height and angle.
    ring = np.full((layers, ANGLES), np.inf)
    for f in sys.argv[5:]:
        hp = load(f)[2]
        hp = hp[(hp[:, 1] >= hem) & (hp[:, 1] < top)]
        r, a = polar(hp, cx, cz)
        y = ((hp[:, 1] - hem) / LAYER).astype(int)
        mine = np.zeros((layers, ANGLES))
        np.maximum.at(mine, (y, bin_of(a)), r)
        # A preset's own gaps (few vertices in a cell) borrow the row's mean.
        for k in range(layers):
            row = mine[k]
            if (row > 0).any(): row[row == 0] = row[row > 0].mean()
        ring = np.minimum(ring, mine)
    # Never wider going up: a jaw overhangs the neck, and a throat that followed
    # it would poke out under the chin.
    ring[ring == 0] = np.inf
    ring = np.minimum.accumulate(ring, axis=0)
    ring[~np.isfinite(ring)] = np.nan

    r, a = polar(P, cx, cz)
    b = bin_of(a)
    y = P[:, 1]
    close = np.abs(P[:, 0] - cx) < 0.13
    floor = collar[b] + CLEAR
    new_r = r.copy()
    # Below the hem: the throat eases towards the hem ring.
    start = np.maximum(hem - FUNNEL, floor)
    s = np.where((y > start) & (y <= hem) & (start < hem - 0.01) & close & (np.abs(a) < THROAT))[0]
    t = (y[s] - start[s]) / (hem - start[s])
    t = t * t * (3 - 2 * t)
    want = ring[0, b[s]] - INSIDE
    fine = ~np.isnan(want)
    new_r[s[fine]] = np.minimum(r[s[fine]], r[s[fine]] + (want[fine] - r[s[fine]]) * t[fine])
    # Above it: inside the head.
    s = np.where((y > hem) & (y > floor) & (y < top) & close & ((np.abs(a) < THROAT) | (y > hem + SHOULDER)))[0]
    want = ring[((y[s] - hem) / LAYER).astype(int), b[s]] - INSIDE
    fine = ~np.isnan(want)
    new_r[s[fine]] = np.minimum(r[s[fine]], want[fine])

    moved = new_r < r - 1e-6
    k = new_r[moved] / np.maximum(r[moved], 1e-6)
    P[moved, 0] = cx + (P[moved, 0] - cx) * k
    P[moved, 2] = cz + (P[moved, 2] - cz) * k
    g.write(at['POSITION'], [tuple(v) for v in P.tolist()])
    g.save(out)
    print("neck_tuck: collar %.3f..%.3f, %d vertices pulled in (most %.3f m) -> %s"
          % (collar.min(), collar.max(), moved.sum(), (r - new_r).max(), out))


main()
