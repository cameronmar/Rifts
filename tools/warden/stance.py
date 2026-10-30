"""Weapon stances: how the arms hold each weapon type while standing, walking
and running (attacks play their own clips). Writes <body>_stances.json:
  {"<stance>": {"weight": w, "joints": {"<joint>": [x, y, z, w quaternion], ...}}}
- the arm joints' local rotations, which the engine blends over the
locomotion clips' own (SkeletalModel::PoseOverlay) while that weapon is held.

The pose is solved against the rig at the idle clip's first frame. Each
stance places its weapon (grip point, blade direction, edge direction) in
front of the body; the right hand takes the grip through the RightHand
socket, the left hand (two-handed) a hand's width lower on the grip through
the mirrored socket the engine builds; two-bone IK puts each wrist there
with the elbow toward a pole, and the hand turns to hold the weapon exactly.

Run in Blender (numpy; renders a preview of the pose with the weapon):
  blender -b -P stance.py -- <body.glb> <sockets.json> <models dir> <out stances.json> [preview.png]
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from glbio import Glb

argv = sys.argv[sys.argv.index("--") + 1:]
BODY, SOCKETS, MODELS, OUT = argv[:4]
PREVIEW = argv[4] if len(argv) > 4 else None
IDLE = "Idle_02"


def quat_to_m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def m_to_quat(m):
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1 + m[i, i] - m[j, j] - m[k, k]) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[k] = (m[k, i] + m[i, k]) / s
    q = np.array(q); return (q / np.linalg.norm(q)).tolist()


def trs(t, q, s):
    m = np.eye(4); m[:3, :3] = quat_to_m(q) * np.array(s); m[:3, 3] = t
    return m


def rot_between(a, b):
    a = a / np.linalg.norm(a); b = b / np.linalg.norm(b)
    v = np.cross(a, b); c = float(a @ b); s = np.linalg.norm(v)
    if s < 1e-9: return np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]) / s
    th = math.atan2(s, c)
    return np.eye(3) + math.sin(th) * K + (1 - math.cos(th)) * K @ K


def unit(v): return v / np.linalg.norm(v)


# --- The rig at the idle clip's first frame.
g = Glb(BODY)
J = g.json
nodes = J["nodes"]
parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
name_to = {n.get("name"): i for i, n in enumerate(nodes)}
local = {i: [list(n.get("translation", [0, 0, 0])), list(n.get("rotation", [0, 0, 0, 1])), list(n.get("scale", [1, 1, 1]))]
         for i, n in enumerate(nodes)}
anim = next(a for a in J["animations"] if a["name"] == IDLE)
for c in anim["channels"]:
    s = anim["samplers"][c["sampler"]]
    local[c["target"]["node"]][{"translation": 0, "rotation": 1, "scale": 2}[c["target"]["path"]]] = list(g.read(s["output"])[0])
LM = {i: trs(*local[i]) for i in local}


def worlds(LM):
    W = {}
    def get(i):
        if i not in W: W[i] = get(parent[i]) @ LM[i] if i in parent else LM[i]
        return W[i]
    for i in LM: get(i)
    return W


W = worlds(LM)
pos = lambda n: W[name_to[n]][:3, 3]


def socket(name):
    s = json.load(open(SOCKETS))["RightHand"]
    m = np.array(s["matrix"], dtype=float).reshape(4, 4).T   # column-major
    if name == "LeftHand":   # as the engine mirrors it (Renderer: loadPlayerBody)
        F = np.diag([-1.0, 1, 1, 1]); m = F @ m @ F
    return m


# Body frame: up +Y, forward +Z, the character's right is -X.
UP, FWD, RIGHT = np.array([0, 1.0, 0]), np.array([0, 0, 1.0]), np.array([-1.0, 0, 0])


def weapon_frame(grip, blade, edge):
    """4x4 placing the weapon convention (grip at origin, blade +Y, edge +Z)."""
    y = unit(blade); z = unit(edge - (edge @ y) * y); x = np.cross(y, z)
    m = np.eye(4); m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, z, grip
    return m


def solve_arm(side, hand_world, pole):
    """Turns <side>Arm and <side>ForeArm so the wrist reaches hand_world's
    origin (elbow toward pole), then sets the hand to hand_world."""
    ua, fa, hd = (side + n for n in ("Arm", "ForeArm", "Hand"))
    global W
    s, e, w = pos(ua), pos(fa), pos(hd)
    L1, L2 = np.linalg.norm(e - s), np.linalg.norm(w - e)
    t = hand_world[:3, 3]
    d = t - s; dl = min(np.linalg.norm(d), (L1 + L2) * 0.999); n = unit(d)
    a = (L1 * L1 - L2 * L2 + dl * dl) / (2 * dl); h = math.sqrt(max(0.0, L1 * L1 - a * a))
    u = (pole - s) - ((pole - s) @ n) * n; u = unit(u)
    e2 = s + n * a + u * h; w2 = s + n * dl
    # Upper arm: swing its bone onto the new elbow, about the shoulder.
    R1 = rot_between(e - s, e2 - s)
    Wua = W[name_to[ua]].copy(); Wua[:3, :3] = R1 @ Wua[:3, :3]
    set_world(ua, Wua)
    # Forearm: swing onto the wrist.
    e, w = pos(fa), pos(hd)
    R2 = rot_between(w - e, w2 - e)
    Wfa = W[name_to[fa]].copy(); Wfa[:3, :3] = R2 @ Wfa[:3, :3]
    set_world(fa, Wfa)
    Whd = W[name_to[hd]].copy(); Whd[:3, :3] = hand_world[:3, :3]
    set_world(hd, Whd)
    return np.linalg.norm(pos(hd) - t)


def set_world(name, Wn):
    """Sets a joint's local transform so its world is Wn (rotation part;
    the bone keeps its local translation), and re-solves the hierarchy."""
    global W
    i = name_to[name]
    Lm = np.linalg.inv(W[parent[i]]) @ Wn
    R = Lm[:3, :3]; sc = np.linalg.norm(R, axis=0)
    local[i][1] = m_to_quat(R / sc)
    LM[i] = trs(*local[i])
    W = worlds(LM)


def joint_quats(names):
    return {n: [round(x, 6) for x in local[name_to[n]][1]] for n in names}


rest = {i: [list(v) for v in local[i]] for i in local}
def reset():
    global W
    for i in rest: local[i] = [list(v) for v in rest[i]]; LM[i] = trs(*local[i])
    W = worlds(LM)


def reachable(G, holds, slack=0.95):
    """Pulls the weapon frame G toward the shoulders until every holding hand's
    wrist ((side, offset down the grip) in holds) is within slack of its reach."""
    G = G.copy()
    home = np.mean([pos(sd + "Arm") for sd, _ in holds], 0)
    for it in range(60):
        ok = True
        for sd, down in holds:
            Gh = G.copy(); Gh[:3, 3] = G[:3, 3] - G[:3, 1] * down
            wrist = (Gh @ np.linalg.inv(socket(sd + "Hand")))[:3, 3]
            reach = np.linalg.norm(pos(sd + "ForeArm") - pos(sd + "Arm")) + np.linalg.norm(pos(sd + "Hand") - pos(sd + "ForeArm"))
            ok &= np.linalg.norm(wrist - pos(sd + "Arm")) < reach * slack
        if ok: break
        G[:3, 3] = home + (G[:3, 3] - home) * 0.97
    return G


ARM_JOINTS = lambda side: [side + n for n in ("Shoulder", "Arm", "ForeArm", "Hand")]
stances, previews = {}, {}

# --- Two-handed (greatsword): a raised guard - the grip in front of the
# stomach, both hands on it, the blade up and forward, edge to the front.
# (Placed from the shoulders: an arm reaches about half a metre.)
reset()
mid = (pos("RightArm") + pos("LeftArm")) / 2
grip = mid + FWD * 0.36 + UP * -0.30 + RIGHT * 0.02
blade = unit(UP * 1.0 + FWD * 0.75 + RIGHT * -0.12)
G = reachable(weapon_frame(grip, blade, FWD - UP * 0.5), [("Right", 0.0), ("Left", 0.11)])
grip = G[:3, 3]
errR = solve_arm("Right", G @ np.linalg.inv(socket("RightHand")), pos("RightArm") + RIGHT * 0.25 - UP * 0.6 - FWD * 0.1)
# The left hand a hand's width lower on the grip (the convention's grip runs down -Y).
GL = G.copy(); GL[:3, 3] = grip - blade * 0.11
errL = solve_arm("Left", GL @ np.linalg.inv(socket("LeftHand")), pos("LeftArm") - RIGHT * 0.25 - UP * 0.6 - FWD * 0.1)
print("stance: two_handed wrist error R %.1f mm, L %.1f mm" % (errR * 1000, errL * 1000))
stances["two_handed"] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Right") + ARM_JOINTS("Left"))}
previews["two_handed"] = ({k: [list(v) for v in local[k]] for k in local}, "greatsword.glb", "RightHand")

# --- One-handed: the sword held low and forward at the right side, the
# wrist straight along the forearm, the blade angled up and ahead.
reset()
grip = pos("RightArm") + UP * -0.44 + FWD * 0.30 + RIGHT * 0.02
blade = unit(FWD * 1.0 + UP * 0.55 + RIGHT * 0.12)
G = reachable(weapon_frame(grip, blade, FWD * -0.2 - UP), [("Right", 0.0)])
err = solve_arm("Right", G @ np.linalg.inv(socket("RightHand")), pos("RightArm") + RIGHT * 0.08 - UP * 0.6 - FWD * 0.25)
print("stance: one_handed wrist error %.1f mm" % (err * 1000))
stances["one_handed"] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Right"))}
previews["one_handed"] = ({k: [list(v) for v in local[k]] for k in local}, "sword.glb", "RightHand")

# --- Reaches for drawing and sheathing (the character creator draws the
# kit's weapon): the hand on the weapon where it's carried. The engine blends
# from the reach to the weapon's stance, so the blade swings out from there.
# A greatsword over the right shoulder, the blade down the back toward the
# left hip; the edge to the rear.
reset()
grip = pos("RightArm") + UP * 0.17 - FWD * 0.12 - RIGHT * 0.06
blade = unit(-UP * 1.0 - RIGHT * 0.55 - FWD * 0.15)
G = reachable(weapon_frame(grip, blade, -FWD), [("Right", 0.0)])
err = solve_arm("Right", G @ np.linalg.inv(socket("RightHand")), pos("RightArm") + UP * 0.5 + RIGHT * 0.35 + FWD * 0.1)
print("stance: reach_back wrist error %.1f mm" % (err * 1000))
stances["reach_back"] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Right"))}
previews["reach_back"] = ({k: [list(v) for v in local[k]] for k in local}, "greatsword.glb", "RightHand")

# Between the back and the guard (a straight blend would swing the blade
# through the head): pulled up out of the back, the blade still hanging
# behind; then over the shoulder, the blade pointing back.
for name, grip_off, blade_dir, pole_off in (
        ("draw_lift", UP * 0.42 - FWD * 0.06 - RIGHT * 0.02, -UP * 0.8 - FWD * 0.5 - RIGHT * 0.25, UP * 0.3 + RIGHT * 0.45),
        ("draw_over", UP * 0.36 + FWD * 0.14 - RIGHT * 0.06, -FWD * 1.0 + UP * 0.45, UP * 0.1 + RIGHT * 0.45 + FWD * 0.2)):
    reset()
    G = reachable(weapon_frame(pos("RightArm") + grip_off, unit(blade_dir), -FWD + UP * 0.3), [("Right", 0.0)])
    err = solve_arm("Right", G @ np.linalg.inv(socket("RightHand")), pos("RightArm") + pole_off)
    print("stance: %s wrist error %.1f mm" % (name, err * 1000))
    stances[name] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Right"))}
    previews[name] = ({k: [list(v) for v in local[k]] for k in local}, "greatsword.glb", "RightHand")

# A sword at the left hip, the hilt forward and the blade back and down.
reset()
grip = pos("Hips") - RIGHT * 0.14 + FWD * 0.14 + UP * 0.04
blade = unit(-FWD * 0.75 - UP * 0.6 - RIGHT * 0.15)
G = reachable(weapon_frame(grip, blade, UP + FWD * 0.3), [("Right", 0.0)])
err = solve_arm("Right", G @ np.linalg.inv(socket("RightHand")), pos("RightArm") + RIGHT * 0.25 + FWD * 0.35 - UP * 0.3)
print("stance: reach_hip wrist error %.1f mm" % (err * 1000))
stances["reach_hip"] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Right"))}
previews["reach_hip"] = ({k: [list(v) for v in local[k]] for k in local}, "sword.glb", "RightHand")

# A bow over the left shoulder for the left hand, slung down the back.
reset()
grip = pos("LeftArm") + UP * 0.17 - FWD * 0.12 + RIGHT * 0.06
blade = unit(-UP * 1.0 + RIGHT * 0.55 - FWD * 0.15)
G = reachable(weapon_frame(grip, blade, -FWD), [("Left", 0.0)])
err = solve_arm("Left", G @ np.linalg.inv(socket("LeftHand")), pos("LeftArm") + UP * 0.5 - RIGHT * 0.35 + FWD * 0.1)
print("stance: reach_back_l wrist error %.1f mm" % (err * 1000))
stances["reach_back_l"] = {"weight": 1.0, "joints": joint_quats(ARM_JOINTS("Left"))}
previews["reach_back_l"] = ({k: [list(v) for v in local[k]] for k in local}, "longbow.glb", "LeftHand")

json.dump(stances, open(OUT, "w"), indent=1)
print("stance: wrote", OUT)


# --- Preview: the skinned body and the weapon, front / side / three-quarter.
def preview(path):
    import bpy, tempfile
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    toB = lambda p: np.stack([p[:, 0], -p[:, 2], p[:, 1]], 1)   # glTF Y-up -> Blender Z-up
    tmp = tempfile.mkdtemp()

    def material(gl, name):
        mat = gl.json["materials"][gl.json["meshes"][0]["primitives"][0].get("material", 0)]
        bct = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        m = bpy.data.materials.new(name); m.use_nodes = True
        nt = m.node_tree; nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial"); em = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(em.outputs[0], out.inputs[0])
        lw = nt.nodes.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.35
        mr = nt.nodes.new("ShaderNodeMapRange"); mr.inputs["To Min"].default_value = 1.0; mr.inputs["To Max"].default_value = 0.45
        nt.links.new(lw.outputs["Facing"], mr.inputs["Value"])
        mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"; mix.blend_type = "MULTIPLY"; mix.inputs["Factor"].default_value = 1
        nt.links.new(mr.outputs["Result"], mix.inputs[7]); nt.links.new(mix.outputs[2], em.inputs[0])
        if bct is not None:
            img_i = gl.json["textures"][bct["index"]]["source"]
            bv = gl.json["bufferViews"][gl.json["images"][img_i]["bufferView"]]
            f = os.path.join(tmp, name + ".img")
            open(f, "wb").write(bytes(gl.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]))
            tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = bpy.data.images.load(f)
            nt.links.new(tex.outputs[0], mix.inputs[6])
        else:
            mix.inputs[6].default_value = (0.7, 0.7, 0.72, 1)
        return m

    def add_mesh(name, P, uv, idx, mat):
        me = bpy.data.meshes.new(name)
        me.from_pydata(toB(P).tolist(), [], [idx[k:k + 3] for k in range(0, len(idx), 3)])
        lay = me.uv_layers.new()
        for poly in me.polygons:
            for li in poly.loop_indices:
                u, v = uv[me.loops[li].vertex_index]; lay.data[li].uv = (u, 1 - v)
        me.materials.append(mat)
        ob = bpy.data.objects.new(name, me); sc.collection.objects.link(ob)
        return ob

    skin = J["skins"][0]
    IBM = np.array(g.read(skin["inverseBindMatrices"])).reshape(-1, 4, 4).transpose(0, 2, 1)
    prim = J["meshes"][0]["primitives"][0]
    BP = np.array(g.read(prim["attributes"]["POSITION"]))
    BJ = np.array(g.read(prim["attributes"]["JOINTS_0"]), dtype=int)
    BW = np.array(g.read(prim["attributes"]["WEIGHTS_0"]))
    BUV = g.read(prim["attributes"]["TEXCOORD_0"]); BI = g.read(prim["indices"])
    body_mat = material(g, "body")
    wg = {}
    shots = []
    for k, (key, (loc, wfile, hand)) in enumerate(previews.items()):
        for i in loc: local[i] = loc[i]; LM[i] = trs(*loc[i])
        Wk = worlds(LM)
        S = np.array([Wk[j] @ IBM[n] for n, j in enumerate(skin["joints"])])
        hom = np.c_[BP, np.ones(len(BP))]
        P = np.zeros((len(BP), 3))
        for c in range(4):
            P += BW[:, c:c + 1] * np.einsum("nij,nj->ni", S[BJ[:, c]], hom)[:, :3]
        off = np.zeros(3)
        obs = [add_mesh("body_" + key, P + off, BUV, BI, body_mat)]
        wgl = wg.setdefault(wfile, Glb(os.path.join(MODELS, wfile)))
        wp = wgl.json["meshes"][0]["primitives"][0]
        WP = np.array(wgl.read(wp["attributes"]["POSITION"]))
        M = Wk[name_to[hand]] @ socket(hand)
        WPw = (np.c_[WP, np.ones(len(WP))] @ M.T)[:, :3]
        obs.append(add_mesh("weapon_" + key, WPw + off, wgl.read(wp["attributes"]["TEXCOORD_0"]), wgl.read(wp["indices"]),
                            material(wgl, "w_" + key)))
        shots.append((key, obs))
    sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.8, 0.8, 0.82, 1)
    sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [i.identifier for i in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
    sc.view_settings.view_transform = 'Standard'
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam)
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = 2.4
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = 900, 760
    for key, obs in shots:
        for k2, o2 in shots:
            for o in o2: o.hide_render = k2 != key
        for k, ang in enumerate((0, 90, 35)):
            a = math.radians(ang)
            cam.location = (8 * math.sin(a), -8 * math.cos(a), 1.15)
            cam.rotation_euler = (math.radians(90), 0, a)
            sc.render.filepath = path.replace(".png", "_%s_%d.png" % (key, k))
            bpy.ops.render.render(write_still=True)


if PREVIEW: preview(PREVIEW)
