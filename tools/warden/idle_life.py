"""A livelier idle: Idle_02 (a 1.8 s breathing loop) with weight shifts.

Over five loops of Idle_02 the hips drift onto one leg and back and onto the
other, tilting and turning a little, the spine leaning back against the tilt
so the head stays level; the legs keep the feet planted (two-bone IK, knee
toward where it was), the free foot lifts its heel at the far end of a shift
(the toes bending to stay flat), a foot that Idle_02 turns far out comes
round toward the front, the wrists sway and the head looks about a little.
Idle_02 holds the arms well out from the body (the rig's A-pose) with the
wrists bent back - stiff, and the hands read as claws: the upper arms are
brought in to hang ARM_HANG from vertical (swaying a little), each elbow
eased to ELBOW_BEND, and each wrist straightened by WRIST_EASE toward its
forearm. Its feet stand wide: they're planted FEET_IN closer to the middle.
And it stands with bent knees and the hips low: the hips are raised until
the legs reach LEG_REACH of their length (never past what either can reach),
and the head, bowed toward the ground, is lifted to HEAD_LEAN. Idle_02 also
leans the trunk back (hips to neck 7 deg behind vertical, hips behind the
ankles) with one foot 24 cm behind the other, which reads as leaning
backwards: the feet are brought level to within STAGGER, the hips moved
HIPS_AHEAD of the ankles, the trunk pitched so hips-to-neck leans SPINE_LEAN
forward and the head so neck-to-crown leans HEAD_LEAN.
Everything is periodic in the clip's length, so it loops seamlessly.

Writes the clip as a new animation (Idle_Life) in the same file.
Usage: python idle_life.py <body.glb> <out.glb>
"""
import math, sys
import numpy as np
from glbio import Glb

SRC = "Idle_02"
NAME = "Idle_Life"
LOOPS = 5
FPS = 30
SHIFT = 0.04          # m the hips move toward the standing leg
SINK = 0.015          # m the hips settle (leaves the legs slack for the shift)
HIP_ROLL = 3.0        # deg the free side's hip drops
HIP_YAW = 2.5
HEEL = 9.0            # deg the free heel lifts at the far end of a shift
SPLAY = 22.0          # deg a foot may turn out from straight ahead
WRIST = 4.0
HEAD = 4.0
ARM_HANG = 10.0       # deg an upper arm hangs out from vertical (seen from the front)
ARM_SWAY = 1.5        # deg it sways about that
WRIST_EASE = 0.6      # fraction of the wrist's bend away from the forearm taken out
ELBOW_BEND = 15.0     # deg the elbows bend at most
FEET_IN = 0.3         # fraction of each foot's distance from the middle taken in
LEG_REACH = 0.993     # hip-to-ankle distance as a fraction of the leg's length (0.97 still bends a knee ~28 deg)
SPINE_LEAN = 3.0      # deg the hips-to-neck line leans forward of vertical (Idle_02 leans it 7 deg back)
HEAD_LEAN = 7.0       # deg the neck-to-crown line leans forward (Idle_02 bows it 24 deg)
HIPS_AHEAD = 0.02     # m the hips stand ahead of the ankles' midpoint (the body's weight over the balls of the feet)
STAGGER = 0.06        # m at most one foot stands ahead of the other (Idle_02 has 24 cm)
UP, FWD = np.array([0, 1.0, 0]), np.array([0, 0, 1.0])


def q_to_m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def m_to_q(m):
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m))); j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1 + m[i, i] - m[j, j] - m[k, k]) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[k] = (m[k, i] + m[i, k]) / s
    q = np.array(q); return q / np.linalg.norm(q)


def axis_angle(axis, deg):
    a = axis / np.linalg.norm(axis); t = math.radians(deg)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(t) * K + (1 - math.cos(t)) * K @ K


def rot_between(a, b):
    a = a / np.linalg.norm(a); b = b / np.linalg.norm(b)
    v = np.cross(a, b); s = np.linalg.norm(v)
    if s < 1e-9: return np.eye(3)
    return axis_angle(v, math.degrees(math.atan2(s, float(a @ b))))


def unit(v): return v / np.linalg.norm(v)


class Pose:
    """Local TRS per node and world matrices for the whole node tree."""
    def __init__(self, nodes, parent, local):
        self.nodes, self.parent, self.local = nodes, parent, local
        self.update()

    def update(self):
        self.W = {}
        for i in range(len(self.nodes)): self.world(i)

    def world(self, i):
        if i not in self.W:
            t, q, s = self.local[i]
            m = np.eye(4); m[:3, :3] = q_to_m(q) * np.array(s); m[:3, 3] = t
            self.W[i] = self.world(self.parent[i]) @ m if i in self.parent else m
        return self.W[i]

    def pos(self, i): return self.W[i][:3, 3]

    def rot(self, i):
        R = self.W[i][:3, :3]; return R / np.linalg.norm(R, axis=0)

    def set_world_rot(self, i, R):
        """Turns node i so its world rotation is R (local translation kept)."""
        P = self.W[self.parent[i]]
        Pr = P[:3, :3] / np.linalg.norm(P[:3, :3], axis=0)
        self.local[i][1] = m_to_q(Pr.T @ R)
        self.update()

    def move_world(self, i, delta):
        """Moves node i by a world-space offset."""
        P = self.W[self.parent[i]]
        self.local[i][0] = list(np.array(self.local[i][0]) + np.linalg.solve(P[:3, :3], delta))
        self.update()


_cache = {}


def sample(g, anim, t):
    """{node: {path: value}} of anim at time t (LINEAR quats nlerped, STEP held)."""
    out = {}
    read = lambda i: _cache[i] if i in _cache else _cache.setdefault(i, g.read(i))
    for c in anim["channels"]:
        s = anim["samplers"][c["sampler"]]
        ts = read(s["input"]); vs = read(s["output"])
        k = int(np.searchsorted(ts, t, side="right")) - 1
        k = max(0, min(k, len(ts) - 1))
        v = np.array(vs[k], float)
        if s.get("interpolation", "LINEAR") == "LINEAR" and k + 1 < len(ts):
            f = (t - ts[k]) / max(ts[k + 1] - ts[k], 1e-9)
            v2 = np.array(vs[k + 1], float)
            if c["target"]["path"] == "rotation":
                if v @ v2 < 0: v2 = -v2
                v = v + (v2 - v) * f; v /= np.linalg.norm(v)
            else:
                v = v + (v2 - v) * f
        out.setdefault(c["target"]["node"], {})[c["target"]["path"]] = v
    return out


def leg_ik(P, up, lo, foot, target_pos, pole):
    s, e, w = P.pos(up), P.pos(lo), P.pos(foot)
    L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
    d = target_pos - s; dl = min(np.linalg.norm(d), (L1 + L2) * 0.999); n = unit(d)
    a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl); h = math.sqrt(max(0.0, L1 * L1 - a * a))
    u = unit((pole - s) - ((pole - s) @ n) * n)
    e2 = s + n * a + u * h
    P.set_world_rot(up, rot_between(e - s, e2 - s) @ P.rot(up))
    e, w = P.pos(lo), P.pos(foot)
    P.set_world_rot(lo, rot_between(w - e, s + n * dl - e) @ P.rot(lo))
    return np.linalg.norm(P.pos(foot) - target_pos)


def main():
    src, dst = sys.argv[1:3]
    g = Glb(src); J = g.json
    nodes = J["nodes"]
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    idx = {n.get("name"): i for i, n in enumerate(nodes)}
    anim = next(a for a in J["animations"] if a["name"] == SRC)
    dur = max(g.read(s["input"])[-1] for s in anim["samplers"])
    D = dur * LOOPS
    frames = int(round(D * FPS)) + 1
    times = np.linspace(0, D, frames)
    rest = {i: [list(n.get("translation", [0, 0, 0])), list(n.get("rotation", [0, 0, 0, 1])), list(n.get("scale", [1, 1, 1]))]
            for i, n in enumerate(nodes)}
    # Each foot's pitch (ankle to ball, degrees below level) as the model stands at rest: flat on the floor.
    R0 = Pose(nodes, parent, {i: [list(v) for v in rest[i]] for i in rest})
    rest_pitch, rest_toe = {}, {}
    for side in ("Left", "Right"):
        d = R0.pos(idx[side + "ToeBase"]) - R0.pos(idx[side + "Foot"])
        rest_pitch[side] = math.degrees(math.atan2(d[1], math.hypot(d[0], d[2])))
        rest_toe[side] = float(R0.pos(idx[side + "ToeBase"])[1])
    out = {}   # node -> path -> [values per frame]
    worst = 0.0
    for t in times:
        smp = sample(g, anim, t % dur if t < D - 1e-6 else 0.0)
        local = {i: [list(v) for v in rest[i]] for i in rest}
        for i, paths in smp.items():
            for p, v in paths.items(): local[i][{"translation": 0, "rotation": 1, "scale": 2}[p]] = list(v)
        P = Pose(nodes, parent, local)
        ph = 2 * math.pi * t / D
        shift = math.sin(ph)                        # +1: on the left leg, -1: on the right
        # The planted feet, as Idle_02 has them (turned in if splayed far out).
        feet = {}
        feet_z = {}
        flat = {}
        hips_i = idx["Hips"]
        for side, sgn in (("Left", 1), ("Right", -1)):
            f, toe = idx[side + "Foot"], idx[side + "ToeBase"]
            R, ap, tp = P.rot(f), P.pos(f).copy(), P.pos(toe).copy()
            fwd = tp - ap; fwd[1] = 0; fwd = unit(fwd)
            out_deg = math.degrees(math.atan2(fwd[0], fwd[2])) * sgn      # + = turned out
            if out_deg > SPLAY:
                Y = axis_angle(UP, -(out_deg - SPLAY) * sgn)
                R = Y @ R; tp = ap + Y @ (tp - ap)
            # Flat on the floor: Idle_02 tips each foot about 26 deg toe-up from the model's own
            # stance (toes 4-6 cm off the ground, Cameron 22 Nov: "the feet are not standing flat").
            # Turn the foot about the ankle back to its rest pitch; the toes go with it.
            fd = tp - ap
            pitch_now = math.degrees(math.atan2(fd[1], math.hypot(fd[0], fd[2])))
            lat0 = unit(np.cross(UP, fd))
            best = None
            for sgnp in (1.0, -1.0):
                Xf = axis_angle(lat0, sgnp * (rest_pitch[side] - pitch_now))
                d2 = Xf @ fd
                err = abs(math.degrees(math.atan2(d2[1], math.hypot(d2[0], d2[2]))) - rest_pitch[side])
                if best is None or err < best[0]: best = (err, Xf)
            Xf = best[1]
            R = Xf @ R; tp = ap + Xf @ fd
            flat[side] = Xf
            # And on the floor: Idle_02 stands one foot ~2 cm higher than the other. Ball of the foot
            # down to where it sits at rest (the soles at y 0).
            dy = rest_toe[side] - tp[1]
            ap = ap + UP * dy; tp = tp + UP * dy
            # The free heel lifts about the toes at the far end of a shift.
            free = max(0.0, -shift * sgn) ** 2
            if free > 0:
                lat = unit(np.cross(UP, tp - ap))
                X = axis_angle(lat, -HEEL * free)
                ap2 = tp + X @ (ap - tp)
                if ap2[1] < ap[1]: X = axis_angle(lat, HEEL * free); ap2 = tp + X @ (ap - tp)
                R, ap = X @ R, ap2
            mid = P.pos(hips_i)
            shift_in = np.array([(mid[0] - ap[0]) * FEET_IN, 0.0, 0.0])
            ap, tp = ap + shift_in, tp + shift_in
            feet_z[side] = ap[2]
            feet[side] = (ap, R, flat[side] @ (P.rot(toe) if out_deg <= SPLAY else axis_angle(UP, -(out_deg - SPLAY) * sgn) @ P.rot(toe)),
                          P.pos(idx[side + "Leg"]) + FWD * 0.3)
        # Feet level with each other (to within STAGGER, about their mean).
        zm = (feet_z["Left"] + feet_z["Right"]) / 2
        for side in ("Left", "Right"):
            ap, R, toeR, pole = feet[side]
            z = zm + max(-STAGGER / 2, min(STAGGER / 2, feet_z[side] - zm))
            dz = FWD * (z - ap[2])
            feet[side] = (ap + dz, R, toeR, pole + dz)
        # Hips: over the standing leg, settled, tilted and turned a little,
        # and a little ahead of the ankles.
        hips = idx["Hips"]
        lr = feet["Left"][0] - feet["Right"][0]; lr[1] = 0; lr = unit(lr)
        ahead = (feet["Left"][0][2] + feet["Right"][0][2]) / 2 + HIPS_AHEAD - P.pos(hips)[2]
        P.move_world(hips, lr * SHIFT * shift - UP * (SINK + 0.004 * shift * shift) + FWD * ahead)
        # The trunk upright: the hips-to-neck line pitched to SPINE_LEAN, in
        # three equal parts up the spine.
        for _ in range(4):   # the bones pivot above the hips, so each pass closes most of the gap
            d = P.pos(idx["neck"]) - P.pos(hips)
            pitch = SPINE_LEAN - math.degrees(math.atan2(d[2], d[1]))
            for b in ("Spine02", "Spine01", "Spine"):
                P.set_world_rot(idx[b], axis_angle(np.array([1.0, 0, 0]), pitch / 3) @ P.rot(idx[b]))
        # The standing leg's hip rises (left is +X when lr points that way).
        roll = HIP_ROLL * shift * (1 if lr[0] > 0 else -1)
        P.set_world_rot(hips, axis_angle(FWD, roll) @ axis_angle(UP, HIP_YAW * math.sin(ph + 1.2)) @ P.rot(hips))
        sp = idx["Spine01"]
        P.set_world_rot(sp, axis_angle(FWD, -roll * 0.8) @ P.rot(sp))
        # Up onto straighter legs (the lower of the two raises decides).
        raise_ = None
        for side in ("Left", "Right"):
            ul, lo, ft = idx[side + "UpLeg"], idx[side + "Leg"], idx[side + "Foot"]
            L = np.linalg.norm(P.pos(lo) - P.pos(ul)) + np.linalg.norm(P.pos(ft) - P.pos(lo))
            d = feet[side][0] - P.pos(ul)
            h2 = d[0] ** 2 + d[2] ** 2
            want = math.sqrt(max((L * LEG_REACH) ** 2 - h2, 0.0))
            r = want - (-d[1])
            raise_ = r if raise_ is None else min(raise_, r)
        if raise_ and raise_ > 0: P.move_world(hips, UP * raise_)
        # Legs back onto the planted feet.
        for side in ("Left", "Right"):
            ap, R, toeR, pole = feet[side]
            worst = max(worst, leg_ik(P, idx[side + "UpLeg"], idx[side + "Leg"], idx[side + "Foot"], ap, pole))
            P.set_world_rot(idx[side + "Foot"], R)
            P.set_world_rot(idx[side + "ToeBase"], toeR)
        # Arms down to the sides, wrists eased straight.
        for side, off in (("Left", 0.7), ("Right", 3.1)):
            a, fa, hd = idx[side + "Arm"], idx[side + "ForeArm"], idx[side + "Hand"]
            v = P.pos(fa) - P.pos(a)
            r = math.hypot(v[0], v[1])
            th = math.radians(ARM_HANG + ARM_SWAY * math.sin(ph + off))
            want = np.array([math.copysign(math.sin(th) * r, v[0]), -math.cos(th) * r, v[2]])
            P.set_world_rot(a, rot_between(v, want) @ P.rot(a))
            up_dir, fore = unit(P.pos(fa) - P.pos(a)), unit(P.pos(hd) - P.pos(fa))
            ax = np.cross(fore, up_dir)
            bend = math.degrees(math.atan2(np.linalg.norm(ax), float(fore @ up_dir)))
            if bend > ELBOW_BEND and np.linalg.norm(ax) > 1e-6:
                P.set_world_rot(fa, axis_angle(ax, bend - ELBOW_BEND) @ P.rot(fa))
            fore = unit(P.pos(hd) - P.pos(fa))
            hand = unit(P.pos(idx[side + "Middle1"]) - P.pos(hd))
            ax = np.cross(hand, fore)
            if np.linalg.norm(ax) > 1e-6:
                bend = math.degrees(math.atan2(np.linalg.norm(ax), float(hand @ fore)))
                P.set_world_rot(hd, axis_angle(ax, bend * WRIST_EASE) @ P.rot(hd))
        # Wrists sway, the head looks about.
        for side, off in (("Left", 0.0), ("Right", 2.4)):
            hd = idx[side + "Hand"]
            P.set_world_rot(hd, axis_angle(FWD, WRIST * math.sin(2 * ph + off)) @ axis_angle(np.array([1.0, 0, 0]), WRIST * 0.7 * math.sin(3 * ph + off * 1.3)) @ P.rot(hd))
        head = idx["Head"]
        for _ in range(4):
            d = P.pos(idx["head_end"]) - P.pos(idx["neck"])
            P.set_world_rot(head, axis_angle(np.array([1.0, 0, 0]), HEAD_LEAN - math.degrees(math.atan2(d[2], d[1]))) @ P.rot(head))
        P.set_world_rot(head, axis_angle(UP, HEAD * math.sin(2 * ph + 0.5)) @ axis_angle(np.array([1.0, 0, 0]), HEAD * 0.4 * math.sin(3 * ph + 2.0)) @ P.rot(head))
        for i in smp:
            for p, k in (("translation", 0), ("rotation", 1), ("scale", 2)):
                out.setdefault(i, {}).setdefault(p, []).append(tuple(float(x) for x in P.local[i][k]))
    # Store: one shared time accessor, a sampler per node and path.
    ta = g.append([float(t) for t in times], 5126, "SCALAR")
    J["accessors"][ta]["min"], J["accessors"][ta]["max"] = [0.0], [float(D)]
    new = {"name": NAME, "channels": [], "samplers": []}
    for i, paths in out.items():
        for p, vals in paths.items():
            o = g.append(vals, 5126, "VEC4" if p == "rotation" else "VEC3")
            new["samplers"].append({"input": ta, "output": o, "interpolation": "LINEAR"})
            new["channels"].append({"sampler": len(new["samplers"]) - 1, "target": {"node": i, "path": p}})
    J["animations"] = [a for a in J["animations"] if a["name"] != NAME] + [new]
    g.save(dst)
    print("idle_life: %s %.2f s, %d frames, worst foot drift %.1f mm -> %s" % (NAME, D, frames, worst * 1000, dst))


if __name__ == "__main__":
    main()
