"""Arms to hands, over a whole move at once (moves.py).

polish.reach and Rig.arm solve a frame on its own, so an elbow could change sides between two frames (29 Nov
2026: 100 degrees in 1/60 s, with the hand hardly moving). Here the elbow's way through the move is chosen
together: near where it was performed, never jumping, out of the chest and not over the shoulder, without
forcing the wrist. A left hand that may roll round a handle is chosen along with it.

The rig's elbows are true hinges about a fixed axis (measured over seven performances: they agree to 1.00), so
with the hands where they were performed this gives the performance back. Half of the hand's twist goes to the
forearm, followed past half a turn.
"""
import math
import numpy as np
import gs_styles as G


def rot(m): return m / np.linalg.norm(m, axis=0)
def units(v): return v / np.maximum(1e-9, np.linalg.norm(v, axis=-1, keepdims=True))


def blur(v, sigma, fps):
    n = int(3 * sigma * fps) + 1
    w = np.exp(-0.5 * (np.arange(-n, n + 1) / (sigma * fps)) ** 2); w /= w.sum()
    v = np.asarray(v, float); flat = v.reshape(len(v), -1)
    return np.stack([np.convolve(np.pad(c, n, mode='edge'), w, 'valid') for c in flat.T], 1).reshape(v.shape)


class Arm:
    """One arm through a move: its frames' shoulders, chest and performed elbows, from `poses`."""
    def __init__(self, rig, side, poses):
        self.rig, self.side = rig, side
        self.j = [rig.index[side + n] for n in ('Arm', 'ForeArm', 'Hand')]
        self.bone = [G.unit(rig.base[self.j[1]][0]), G.unit(rig.base[self.j[2]][0])]
        self.rest = G.quat_to_m(G.unit(rig.base[self.j[2]][1]))
        S, E, X, axes = [], [], [], [[], []]
        for L in poses:
            rig.set_local({j: [v[0].copy(), v[1].copy(), v[2]] for j, v in L.items()})
            s, e, w = (rig.pos(side + n).copy() for n in ('Arm', 'ForeArm', 'Hand'))
            other = rig.pos(('Right' if side == 'Left' else 'Left') + 'Arm').copy()
            out = G.unit(s - other); up = G.unit(rig.pos('Head') - rig.pos('Hips')); up = G.unit(up - (up @ out) * out)
            S.append(s); E.append(e); X.append((out, up, (s + other) / 2))
            x = np.cross(G.unit(e - s), G.unit(w - e)); k = np.linalg.norm(x)
            if k > 0.3:
                for a, n in zip(axes, ('Arm', 'ForeArm')): a.append(rot(rig.W[rig.index[side + n]][:3, :3]).T @ x / k)
        self.S, self.E, self.X = np.array(S), np.array(E), X
        self.L1, self.L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
        self.hinge = []
        for a, b in zip(axes, self.bone):
            h = np.mean(a, 0) if a else np.array([1.0, 0, 0])
            self.hinge.append(G.unit(h - (h @ b) * b))

    def circle(self, i, w):
        """The elbows that put the wrist at w (...,3): their centre, their radius, the way to the wrist, the wrist."""
        d = w - self.S[i]
        dl = np.clip(np.linalg.norm(d, axis=-1, keepdims=True), abs(self.L1 - self.L2) + 1e-4, (self.L1 + self.L2) * 0.999)
        n = units(d)
        a = (self.L1 ** 2 - self.L2 ** 2 + dl ** 2) / (2 * dl)
        return self.S[i] + n * a, np.sqrt(np.maximum(0.0, self.L1 ** 2 - a ** 2)), n, self.S[i] + n * dl

    def twist(self, e, w, n, u, H):
        """The wrist's bend, and the hand's signed roll on the forearm (degrees), the elbow at e bending toward u."""
        f, nn = units(w - e), np.cross(u, n)
        M = H @ self.rest.T
        hv, v = M @ self.bone[1], M @ self.hinge[1]
        c = np.clip((hv * f).sum(-1), -1, 1)
        k = np.cross(hv, f); s2 = np.maximum(1e-12, (k * k).sum(-1))
        # v carried by the least turn that takes hv to f
        t = v * c[..., None] + np.cross(k, v) + k * ((k * v).sum(-1) * (1 - c) / s2)[..., None]
        roll = np.degrees(np.arctan2((np.cross(nn, t) * f).sum(-1), (nn * t).sum(-1)))
        return np.degrees(np.arccos(c)), roll

    def costs(self, i, H, count, hold):
        """Elbows round the circle for each hand in H (m,4,4): positions (m,count,3) and what each costs."""
        c, h, n, w = self.circle(i, H[:, :3, 3])
        ref = np.where(np.abs(n[:, 1:2]) < 0.9, np.array([[0.0, 1.0, 0.0]]), np.array([[0.0, 0.0, 1.0]]))
        p = units(ref - (ref * n).sum(-1, keepdims=True) * n); q = np.cross(n, p)
        a = np.arange(count) * 2 * np.pi / count
        u = p[:, None] * np.cos(a)[None, :, None] + q[:, None] * np.sin(a)[None, :, None]
        e = c[:, None] + u * h[:, None]
        R = H[:, :3, :3] / np.linalg.norm(H[:, :3, :3], axis=1, keepdims=True)
        bend, roll = np.zeros(e.shape[:2]), np.zeros(e.shape[:2])
        for k in range(len(H)):
            bend[k], roll[k] = self.twist(e[k], w[k], np.broadcast_to(n[k], u[k].shape), u[k], R[k])
        out, up, mid = self.X[i]
        far = np.linalg.norm(e - self.E[i], axis=-1) / 0.16
        high = np.maximum(0.0, (e - self.S[i]) @ up - 0.05) / 0.10
        across = np.maximum(0.0, 0.14 - (e - mid) @ out) / 0.06
        cost = hold * far ** 2 + high ** 2 + across ** 2 + (bend / 60.0) ** 2 + (np.maximum(0.0, bend - 75.0) / 10.0) ** 2 \
            + (np.maximum(0.0, np.abs(roll) - 95.0) / 25.0) ** 2
        return e, u, cost

    def path(self, hands, hold, count, rolls=None, roll_cost=None, slide=0.030):
        """The cheapest way through. hands[i]: (m,4,4), one for each of `rolls` (or just one). Returns the ways
        the elbow bends and which hand each frame uses."""
        best, back, prev, pu, U = None, [], None, None, []
        rr = np.repeat(np.asarray(rolls if rolls is not None else [0.0]), count)
        between = ((rr[:, None] - rr[None, :]) / 0.10) ** 2
        for i, H in enumerate(hands):
            e, u, cost = self.costs(i, H, count, hold[i])
            if roll_cost is not None: cost = cost + roll_cost[i][:, None]
            e, u, cost = e.reshape(-1, 3), u.reshape(-1, 3), cost.ravel()
            U.append(u)
            rel = e - self.S[i]
            if best is None: best = cost
            else:
                d2 = (rel * rel).sum(1)[:, None] + (prev * prev).sum(1)[None, :] - 2 * rel @ prev.T
                # (A nearly straight arm's elbow hardly moves however it's turned: the way it bends counts as well.)
                c = best[None, :] + np.maximum(0.0, d2) / slide ** 2 + (2 - 2 * u @ pu.T) / 0.20 ** 2 + between
                back.append(c.argmin(1)); best = c.min(1) + cost
            prev, pu = rel, u
        k = int(best.argmin()); ks = [k]
        for b in back[::-1]: k = int(b[k]); ks.append(k)
        ks = ks[::-1]
        return np.array([U[i][k] for i, k in enumerate(ks)]), np.array([k // count for k in ks])

    def solve(self, hands, hold, fps):
        """Elbows and the forearm's share of the twist, for one hand a frame."""
        ways, _ = self.path([h[None] for h in hands], hold, 72)
        ways = blur(ways, 0.03, fps)
        self.e, self.w, self.u, self.n, rolls = [], [], [], [], []
        for i, H in enumerate(hands):
            c, h, n, w = self.circle(i, H[:3, 3])
            u = G.unit(ways[i] - (ways[i] @ n) * n)
            self.e.append(c + u * h); self.w.append(w); self.u.append(u); self.n.append(n)
            rolls.append(float(self.twist(self.e[-1], w, n, u, rot(H[:3, :3]))[1]))
        r = np.degrees(np.unwrap(np.radians(rolls)))
        self.roll = r - 360.0 * np.round(r.mean() / 360.0)

    def pose(self, i, H):
        """Lays frame i's arm onto the rig, the hand at H."""
        rig = self.rig
        nn = np.cross(self.u[i], self.n[i])
        for k, (a, b) in enumerate(((self.S[i], self.e[i]), (self.e[i], self.w[i]))):
            d = G.unit(b - a)
            z = G.unit(nn - (nn @ d) * d)
            M = np.stack([d, z, np.cross(d, z)], 1) @ np.stack([self.bone[k], self.hinge[k], np.cross(self.bone[k], self.hinge[k])], 1).T
            if k: M = G.axis_angle(d, math.radians(0.5 * self.roll[i])) @ M
            W = rig.W[self.j[k]].copy()
            W[:3, :3] = M * np.linalg.norm(W[:3, :3], axis=0)
            rig.set_world(self.side + ('ForeArm' if k else 'Arm'), W)
        W = rig.W[self.j[2]].copy()
        W[:3, :3] = rot(H[:3, :3]) * np.linalg.norm(W[:3, :3], axis=0)
        rig.set_world(self.side + 'Hand', W)
