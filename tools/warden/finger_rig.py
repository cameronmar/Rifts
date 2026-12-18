"""Gives a character's hands finger bones and weights hands and gloves to them.

Meshy's rig stops at the wrist. Here each hand gets two bones per finger and
two for the thumb (20 joints, appended after the rig's own in a fixed order,
so every file shares the indices), found in the open A-pose hand
(uncurl_hand.py first for a hand grip_hand.py closed):
  - the hand's frame is grip_hand's (finger direction F, palm normal N,
    knuckle axis A = F x N) from the bare hand;
  - past the knuckle line the four fingers are the four clusters across A of
    the vertices near the fingertips, index finger on the thumb's side; each
    bends at the knuckle line and at 45% of the way to its tip;
  - the thumb is what sticks out past the index finger before the knuckles,
    bending at 25% and 60% along its own long axis.
Every mesh is measured on its own: gloves sit a centimetre or more off the
bare hand, so a glove's fingers get joints at the glove's own knuckles (the
engine poses each glove's finger joints from its own bind positions with the
body's finger rotations). A mesh with no fingers of its own (a cuff) gets
the bare hand's joints.

Writes the curl axes, in the hand's local space (finger joints keep the hand's
orientation), to <fingers.json>: a joint bends its finger toward the palm by
rotating about its axis; the thumb's axis swings it across the palm.

Usage: python finger_rig.py <body.glb> <out body.glb> <fingers.json> [<piece.glb> <out.glb> ...]
"""
import json, math, sys
import numpy as np
from glbio import Glb, mat_inv, mat_mul, mat_point, mat_dir
import grip_hand as gh

FINGERS = ("Index", "Middle", "Ring", "Pinky")
NAMES = [side + f + k for side in ("Right", "Left") for f in ("Thumb",) + FINGERS for k in "12"]
PIP = 0.45                 # second finger joint, as a fraction of knuckle-to-tip
THUMB_JOINTS = (0.25, 0.6) # along the thumb's own length


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def mesh_data(g):
    a = g.json["meshes"][0]["primitives"][0]["attributes"]
    names = [g.json["nodes"][i]["name"] for i in g.json["skins"][0]["joints"]]
    return (np.array(g.read(a["POSITION"])), np.array(g.read(a["JOINTS_0"]), int),
            np.array(g.read(a["WEIGHTS_0"])), names)


def frame(body, hand):
    gh.HAND = hand
    fr = gh.hand_frame(body)
    fr = {k: np.array(v) if isinstance(v, (list, tuple)) else v for k, v in fr.items()}
    return fr


def detect(P, hw, fr, side):
    """Finger and thumb geometry of one hand of one mesh, in its frame."""
    d = P - fr["wrist"]
    u, a, n = d @ fr["F"], d @ fr["A"], d @ fr["N"]
    on = hw > 0.5
    if on.sum() < 60: return None
    L = np.percentile(u[on], 97)
    uk = gh.KNUCKLE * L
    tip = on & (u > uk + 0.55 * (L - uk))
    if tip.sum() < 20: return None
    # 1D k-means across the knuckle axis.
    c = np.percentile(a[tip], [12.5, 37.5, 62.5, 87.5])
    for _ in range(30):
        lab = np.abs(a[tip][:, None] - c[None]).argmin(1)
        c = np.array([a[tip][lab == k].mean() if (lab == k).any() else c[k] for k in range(4)])
    c = c[np.argsort(-side * c)]                     # index finger first
    fingers = []
    reg = on & (u > uk - 0.005)
    lab = np.abs(a[reg][:, None] - c[None]).argmin(1)
    for k in range(4):
        uu, aa, nn = u[reg][lab == k], a[reg][lab == k], n[reg][lab == k]
        if len(uu) < 8: return None
        slope, icept = np.polyfit(uu, aa, 1)
        tip_u = np.percentile(uu, 97)
        fingers.append(dict(slope=slope, icept=icept, n=np.median(nn), u1=uk, u2=uk + PIP * (tip_u - uk)))
    idx_a = lambda uu: fingers[0]["icept"] + fingers[0]["slope"] * uu
    # The thumb: what stands out past the index finger's line. A thumb held close along the index (the
    # female body types, 19 Dec 2026) stands out less: try a tighter gap before giving up.
    for gap, least in ((0.012, 20), (0.006, 14), (0.003, 10)):
        th = on & (u > 0.12 * L) & (u < uk + 0.015) & (side * (a - idx_a(u)) > gap)
        if th.sum() >= least: break
    thumb = None
    if th.sum() >= least:
        T = P[th]
        cen = T.mean(0)
        _, _, vt = np.linalg.svd(T - cen)
        ax = vt[0]
        far = T[np.argmax(np.linalg.norm(T - fr["wrist"], axis=1))]
        if (far - cen) @ ax < 0: ax = -ax
        pr = (T - cen) @ ax
        lo, hi = pr.min(), pr.max()
        thumb = dict(cen=cen, ax=ax, p=[lo + f * (hi - lo) for f in THUMB_JOINTS])
    return dict(u=u, a=a, n=n, uk=uk, L=L, side=side, fingers=fingers, thumb=thumb, idx_a=idx_a)


def pivots(fr, det):
    """Bind-space joint origins: thumb 1, 2, then each finger's 1, 2."""
    W, F, A, N = fr["wrist"], fr["F"], fr["A"], fr["N"]
    out = []
    t = det["thumb"]
    out += [t["cen"] + p * t["ax"] for p in t["p"]]
    for f in det["fingers"]:
        for uu in (f["u1"], f["u2"]):
            out.append(W + uu * F + (f["icept"] + f["slope"] * uu) * A + f["n"] * N)
    return out


def hand_weights(P, hw, fr, det, base):
    """Per vertex {joint index: weight} splitting its hand weight hw."""
    u, a = det["u"], det["a"]
    out = [dict() for _ in range(len(P))]
    t = det["thumb"]
    if t:
        ts = det["side"] * (a - det["idx_a"](u))
        mt = smooth(0.004, 0.016, ts) * smooth(det["uk"] + 0.02, det["uk"] + 0.005, u) * smooth(0.08 * det["L"], 0.14 * det["L"], u)
        tp = (P - t["cen"]) @ t["ax"]
        g1 = smooth(t["p"][0] - 0.01, t["p"][0] + 0.01, tp)
        g2 = smooth(t["p"][1] - 0.007, t["p"][1] + 0.007, tp)
    else:
        mt = np.zeros(len(P))
    nearest = np.abs(a[:, None] - np.stack([f["icept"] + f["slope"] * u for f in det["fingers"]], 1)).argmin(1)
    for i in np.nonzero(hw > 0)[0]:
        rest = 1.0
        if mt[i] > 0:
            out[i][base + 0] = hw[i] * mt[i] * g1[i] * (1 - g2[i])
            out[i][base + 1] = hw[i] * mt[i] * g1[i] * g2[i]
            rest -= mt[i] * g1[i]
        f = det["fingers"][nearest[i]]
        s1 = smooth(f["u1"] - 0.008, f["u1"] + 0.008, u[i])
        s2 = smooth(f["u2"] - 0.006, f["u2"] + 0.006, u[i])
        j = base + 2 + 2 * nearest[i]
        if s1 > 0:
            out[i][j] = out[i].get(j, 0) + hw[i] * rest * s1 * (1 - s2)
            out[i][j + 1] = out[i].get(j + 1, 0) + hw[i] * rest * s1 * s2
            rest *= 1 - s1
        out[i]["hand"] = hw[i] * rest
    return out


def rig(g, frames, body_dets, body_pivots):
    """Adds the 20 joints to g and re-weights its hands; returns pivots used."""
    P, J, Wt, names = mesh_data(g)
    assert len(names) == 24 and names[15] == "LeftHand" and names[23] == "RightHand", names
    skin = g.json["skins"][0]
    ibm = [list(m) for m in g.read(skin["inverseBindMatrices"])]
    new = {}
    used = {}
    for s, hand in enumerate(("RightHand", "LeftHand")):
        h = names.index(hand)
        hw = (Wt * (J == h)).sum(1)
        # With N the palm normal, a right thumb is on +A (A = F x N), a left one on -A.
        det = detect(P, hw, frames[hand], 1.0 if hand == "RightHand" else -1.0)
        if det and not det["thumb"] and body_dets:
            # No thumb stands out (plated gauntlets): the bare hand's, moved
            # with this mesh's fingers.
            fr, bd = frames[hand], body_dets[hand]
            at = lambda d: np.mean([f["icept"] + f["slope"] * d["uk"] for f in d["fingers"]]) * fr["A"]                 + np.mean([f["n"] for f in d["fingers"]]) * fr["N"] + d["uk"] * fr["F"]
            det["thumb"] = dict(bd["thumb"], cen=bd["thumb"]["cen"] + at(det) - at(bd))
        if det and det["thumb"]:
            piv = pivots(frames[hand], det)
        elif body_dets:
            det, piv = None, body_pivots[hand]
        else:
            raise SystemExit("finger_rig: no fingers found on the body's " + hand)
        used[hand] = (det, piv)
        if det is not None:
            hwts = hand_weights(P, hw, frames[hand], det, 24 + 10 * s)
            for i, w in enumerate(hwts):
                if not w: continue
                w = dict(w)
                w[h] = w.pop("hand")
                new.setdefault(i, {}).update(w)
    # Joint nodes: children of the hand (then of the first bone), no rotation.
    for s, hand in enumerate(("RightHand", "LeftHand")):
        h = names.index(hand)
        piv = used[hand][1]
        hand_node = skin["joints"][h]
        for f in range(5):
            prev, prev_t = hand_node, [0.0, 0.0, 0.0]
            for k in range(2):
                p = piv[2 * f + k]
                local = list(mat_point(ibm[h], p))
                t = [local[c] - prev_t[c] for c in range(3)]
                node = {"name": NAMES[10 * s + 2 * f + k], "translation": t}
                g.json["nodes"].append(node)
                ni = len(g.json["nodes"]) - 1
                g.json["nodes"][prev].setdefault("children", []).append(ni)
                skin["joints"].append(ni)
                ibm.append(mat_mul([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -local[0], -local[1], -local[2], 1], ibm[h]))
                prev, prev_t = ni, local
    skin["inverseBindMatrices"] = g.append(ibm, 5126, "MAT4")
    # Weights: keep the four largest of the old (hand weight split) and new.
    rows_j, rows_w = [], []
    for i in range(len(P)):
        w = {}
        for c in range(4):
            if Wt[i][c] > 0: w[int(J[i][c])] = w.get(int(J[i][c]), 0) + Wt[i][c]
        if i in new:
            for jj in (names.index("RightHand"), names.index("LeftHand")):
                if jj in new[i]: w.pop(jj, None)
            for jj, x in new[i].items():
                if x > 1e-4: w[jj] = w.get(jj, 0) + x
        top = sorted(w.items(), key=lambda kv: -kv[1])[:4]
        tot = sum(x for _, x in top) or 1.0
        top += [(0, 0.0)] * (4 - len(top))
        rows_j.append(tuple(j for j, _ in top)); rows_w.append(tuple(x / tot for _, x in top))
    a = g.json["meshes"][0]["primitives"][0]["attributes"]
    a["JOINTS_0"] = g.append(rows_j, 5121, "VEC4", 34962)
    a["WEIGHTS_0"] = g.append(rows_w, 5126, "VEC4", 34962)
    return used


def main():
    body_in, body_out, axes_out = sys.argv[1:4]
    body = Glb(body_in)
    frames = {hand: frame(body, hand) for hand in ("RightHand", "LeftHand")}
    used = rig(body, frames, None, None)
    dets = {hand: used[hand][0] for hand in used}
    piv = {hand: used[hand][1] for hand in used}
    body.save(body_out)
    print("finger_rig: %s" % body_in)
    # Curl axes in the hand's local space.
    names = [body.json["nodes"][i]["name"] for i in body.json["skins"][0]["joints"]]
    ibm = body.read(body.json["skins"][0]["inverseBindMatrices"])
    axes = {}
    for s, hand in enumerate(("RightHand", "LeftHand")):
        fr, det = frames[hand], dets[hand]
        m = list(ibm[names.index(hand)])
        loc = lambda v: (lambda x: [c / math.sqrt(sum(y * y for y in x)) for c in x])(list(mat_dir(m, v)))
        t = det["thumb"]
        target = fr["N"] - 0.6 * det["side"] * fr["A"]
        thumb_axis = np.cross(t["ax"], target / np.linalg.norm(target))
        for k in range(10):
            ax = thumb_axis if k < 2 else fr["A"]
            axes[NAMES[10 * s + k]] = {"axis": [round(c, 6) for c in loc(ax / np.linalg.norm(ax))]}
    json.dump({"_comment": "finger_rig.py: per finger joint, its curl axis in the hand's local space "
                           "(positive angles close the hand).", "joints": axes}, open(axes_out, "w"), indent=1)
    for src, dst in zip(sys.argv[4::2], sys.argv[5::2]):
        g = Glb(src)
        u = rig(g, frames, dets, piv)
        g.save(dst)
        print("finger_rig: %s - own fingers: right %s, left %s" % (src, u["RightHand"][0] is not None, u["LeftHand"][0] is not None))


if __name__ == "__main__":
    main()
