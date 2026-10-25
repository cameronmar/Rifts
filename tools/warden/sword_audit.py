"""Does the held weapon pass through its wielder? Samples every clip of a
rigged character, poses the skeleton exactly as the engine does (node TRS
hierarchy, linear keys), places the weapon through the hand socket and
measures how deep the blade goes into body capsules (torso, head, legs,
off-hand arm) sized from the mesh itself.

Usage: python sword_audit.py <character.glb> <sockets.json> <weapon.glb> [--adjust adjust.json]
adjust.json: {"clip name": [rx, ry, rz] degrees} - per-clip wrist corrections
to try (same meaning as in the sockets file's "clipAdjust").
"""
import json, math, sys
from glbio import Glb, mat_mul, mat_point

CAPSULES = [  # name, from joint, to joint, vertex-joint set used to size it
    ("torso", "Hips", "neck", {"Hips", "Spine", "Spine01", "Spine02"}),
    ("head", "neck", "head_end", {"Head", "neck", "head_end", "headfront"}),
    ("thigh_l", "LeftUpLeg", "LeftLeg", {"LeftUpLeg"}), ("thigh_r", "RightUpLeg", "RightLeg", {"RightUpLeg"}),
    ("shin_l", "LeftLeg", "LeftFoot", {"LeftLeg"}), ("shin_r", "RightLeg", "RightFoot", {"RightLeg"}),
    ("arm_l", "LeftArm", "LeftForeArm", {"LeftArm"}), ("forearm_l", "LeftForeArm", "LeftHand", {"LeftForeArm"}),
]


def quat_mat(q, t, s):
    x, y, z, w = q
    return [(1 - 2 * (y * y + z * z)) * s[0], (2 * (x * y + w * z)) * s[0], (2 * (x * z - w * y)) * s[0], 0,
            (2 * (x * y - w * z)) * s[1], (1 - 2 * (x * x + z * z)) * s[1], (2 * (y * z + w * x)) * s[1], 0,
            (2 * (x * z + w * y)) * s[2], (2 * (y * z - w * x)) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0,
            t[0], t[1], t[2], 1]


def nlerp(a, b, f):
    if sum(x * y for x, y in zip(a, b)) < 0: b = [-x for x in b]
    q = [x + (y - x) * f for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in q)) or 1
    return [x / n for x in q]


def rot_xyz(deg):
    rx, ry, rz = (math.radians(d) for d in deg)
    def m3(a, b):
        return [sum(a[r + 3 * k] * b[k + 3 * c] for k in range(3)) for c in range(3) for r in range(3)]
    X = [1, 0, 0, 0, math.cos(rx), math.sin(rx), 0, -math.sin(rx), math.cos(rx)]
    Y = [math.cos(ry), 0, -math.sin(ry), 0, 1, 0, math.sin(ry), 0, math.cos(ry)]
    Z = [math.cos(rz), math.sin(rz), 0, -math.sin(rz), math.cos(rz), 0, 0, 0, 1]
    m = m3(Z, m3(Y, X))
    return [m[0], m[1], m[2], 0, m[3], m[4], m[5], 0, m[6], m[7], m[8], 0, 0, 0, 0, 1]


class Rig:
    def __init__(self, g):
        J = g.json
        self.g, self.nodes = g, J["nodes"]
        self.parent = {}
        for i, n in enumerate(self.nodes):
            for c in n.get("children", []): self.parent[c] = i
        self.name_to_node = {n.get("name"): i for i, n in enumerate(self.nodes)}
        self.anims = {}
        for a in J.get("animations", []):
            ch = []
            for c in a["channels"]:
                s = a["samplers"][c["sampler"]]
                ch.append((c["target"]["node"], c["target"]["path"], g.read(s["input"]), g.read(s["output"])))
            self.anims[a["name"]] = ch

    def duration(self, clip):
        return max(t[-1] for _, _, t, _ in self.anims[clip])

    def world(self, clip, time):
        trs = {i: [list(n.get("translation", [0, 0, 0])), list(n.get("rotation", [0, 0, 0, 1])), list(n.get("scale", [1, 1, 1]))]
               for i, n in enumerate(self.nodes)}
        for node, path, times, vals in self.anims.get(clip, []):
            k = 0
            while k + 1 < len(times) and times[k + 1] < time: k += 1
            if k + 1 < len(times) and times[k + 1] > times[k]:
                f = max(0.0, min(1.0, (time - times[k]) / (times[k + 1] - times[k])))
            else:
                f = 0.0
            a, b = vals[k], vals[min(k + 1, len(vals) - 1)]
            v = nlerp(a, b, f) if path == "rotation" else [x + (y - x) * f for x, y in zip(a, b)]
            trs[node][{"translation": 0, "rotation": 1, "scale": 2}[path]] = list(v)
        out = {}
        def get(i):
            if i in out: return out[i]
            t, q, s = trs[i]
            m = quat_mat(q, t, s)
            out[i] = mat_mul(get(self.parent[i]), m) if i in self.parent else m
            return out[i]
        return lambda name: get(self.name_to_node[name])


def seg_dist(p, a, b):
    ab = [b[k] - a[k] for k in range(3)]
    t = sum((p[k] - a[k]) * ab[k] for k in range(3)) / (sum(x * x for x in ab) or 1e-9)
    t = max(0.0, min(1.0, t))
    return math.sqrt(sum((p[k] - a[k] - ab[k] * t) ** 2 for k in range(3)))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    adjust = {}
    if "--adjust" in sys.argv: adjust = json.load(open(sys.argv[sys.argv.index("--adjust") + 1]))
    g = Glb(args[0]); rig = Rig(g)
    sock = json.load(open(args[1]))["RightHand"]
    weapon = Glb(args[2])
    wp = weapon.read(weapon.json["meshes"][0]["primitives"][0]["attributes"]["POSITION"])
    ys = [p[1] for p in wp]
    blade = [(0.0, y, 0.0) for y in [min(ys) + (max(ys) - min(ys)) * k / 24 for k in range(25)]]
    # Capsule radii from the bind-pose mesh: 60th percentile distance of the
    # capsule's own vertices from its bone segment.
    J = g.json; prim = J["meshes"][0]["primitives"][0]["attributes"]
    P = g.read(prim["POSITION"]); Jn = g.read(prim["JOINTS_0"]); W = g.read(prim["WEIGHTS_0"])
    names = [J["nodes"][i]["name"] for i in J["skins"][0]["joints"]]
    rest = rig.world("", 0.0)
    radius = {}
    for name, ja, jb, verts in CAPSULES:
        a, b = rest(ja)[12:15], rest(jb)[12:15]
        d = sorted(seg_dist(P[i], a, b) for i in range(len(P)) if names[Jn[i][max(range(4), key=lambda c: W[i][c])]] in verts)
        radius[name] = d[int(len(d) * 0.6)] if d else 0.08
    print("capsule radii (m):", {k: round(v, 3) for k, v in radius.items()})
    worst = {}
    for clip in rig.anims:
        dur = rig.duration(clip)
        for step in range(31):
            t = dur * step / 30
            w = rig.world(clip, t)
            m = mat_mul(w(sock["joint"]), sock["matrix"])
            if clip in adjust: m = mat_mul(m, rot_xyz(adjust[clip]))
            for name, ja, jb, _ in CAPSULES:
                a, b = w(ja)[12:15], w(jb)[12:15]
                for p in blade:
                    depth = radius[name] - seg_dist(mat_point(m, p), a, b)
                    if depth > worst.get(clip, (0,))[0]:
                        worst[clip] = (depth, round(t, 2), name, round(p[1], 2))
    for clip in rig.anims:
        d = worst.get(clip)
        print("%-30s %s" % (clip, "clear" if not d else "%.1f cm into %s at %.2fs (blade y=%.2f m)" % (d[0] * 100, d[2], d[1], d[3])))


if __name__ == "__main__":
    main()
