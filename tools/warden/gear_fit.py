"""Cuts equippable gear pieces out of the geared character and fits them to
the base body (same A-pose and framing - both generated from matching
concept images, both normalized the same way by Meshy).

  body.glb    rigged base body with its animations (the player)
  geared.glb  unrigged geared model straight from Meshy (raw, 0.95 tall)
  ref.glb     the unrigged base body straight from Meshy - only used to
              find the raw -> rigged transform that is then applied to geared

Every geared vertex near the body's head (face, hair, beard) is dropped -
the body supplies those. The rest is split by nearest body bone into
pieces; the cloak (and hood) is whatever hangs well clear of the back.
Each piece takes skin weights from the nearest body surface (the cloak
only from the torso, plus a cape weight for ClothSim in COLOR_0 red).
Each body vertex records which pieces cover it (bit k of COLOR_0 blue =
piece k), so the engine can skip drawing body that gear hides.

Writes <out_dir>/<character>_body.glb, <character>_<piece>.glb and gear.json.
Usage: blender -b -P gear_fit.py -- <body.glb> <geared.glb> <ref.glb> <out_dir> [character]
"""
import bpy, bmesh, sys, os, json, math
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

argv = sys.argv[sys.argv.index("--") + 1:]
body_path, geared_path, ref_path, out_dir = argv[:4]
character = argv[4] if len(argv) > 4 else "warden"
os.makedirs(out_dir, exist_ok=True)

# Piece order = bit in the body's cover mask. Slots are Item.h Slot names.
PIECES = ["torso", "forearm_l", "forearm_r", "legs", "boots", "cloak"]
SLOTS = {"torso": "TORSO", "forearm_l": "FOREARM_L", "forearm_r": "FOREARM_R",
         "legs": "LEG_L", "boots": "FOOT_R", "cloak": "CLOAK"}
HEAD_JOINTS = {"Head", "neck", "head_end", "headfront"}
TORSO_JOINTS = {"Hips", "Spine", "Spine01", "Spine02", "neck", "Head", "LeftShoulder", "RightShoulder"}
SPINE_JOINTS = {"Hips", "Spine", "Spine01", "Spine02", "neck"}
CLOAK_CLEAR = 0.007     # behind the back, anything this far off the body is cloak
BOOT_TOP = 0.46         # boots end below this height (m)


def import_mesh(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    return [o for o in new if o.type == 'MESH'][0], [o for o in new if o.type == 'ARMATURE']


bpy.ops.wm.read_factory_settings(use_empty=True)
body, arms = import_mesh(body_path)
arm = arms[0]
arm.data.pose_position = 'REST'
ref, _ = import_mesh(ref_path)
geared, _ = import_mesh(geared_path)
bpy.context.view_layer.update()


def world_verts(o):
    return [o.matrix_world @ v.co for v in o.data.vertices]


def bbox(pts):
    return Vector([min(p[k] for p in pts) for k in range(3)]), Vector([max(p[k] for p in pts) for k in range(3)])


# raw -> rigged: uniform scale + offset taken from the base body pair.
BW = world_verts(body)
blo, bhi = bbox(BW)
rlo, rhi = bbox(world_verts(ref))
scale = (bhi.z - blo.z) / (rhi.z - rlo.z)
rc, bc = (rlo + rhi) / 2, (blo + bhi) / 2
GW = [bc + (p - rc) * scale for p in world_verts(geared)]
print("gear: raw->rigged scale %.4f" % scale)

# Body lookup structures.
bvh = BVHTree.FromPolygons(BW, [list(p.vertices) for p in body.data.polygons])

# Meshy centres each model on its own bounds, and the cloak behind the
# geared one shifts the wearer forward a little - so register on the face
# and hair, which both models share: nudge the geared mesh by the mean
# offset of its head points to the body surface, a few times (ICP,
# translation only).
neck_top = (arm.matrix_world @ arm.data.bones["Head"].head_local).z
for it in range(12):
    offs = []
    for p in GW:
        if p.z < neck_top: continue
        loc, nrm, face, dist = bvh.find_nearest(p)
        if dist < 0.03: offs.append(loc - p)
    if not offs: break
    shift = sum(offs, Vector()) / len(offs)
    GW = [p + shift for p in GW]
    if shift.length < 1e-4: break
print("gear: head registration over %d points, last shift %.4f" % (len(offs), shift.length))
VG = {g.index: g.name for g in body.vertex_groups}
def dominant(v):
    gs = body.data.vertices[v].groups
    return VG[max(gs, key=lambda g: g.weight).group] if gs else "Hips"
body_dom = [dominant(i) for i in range(len(BW))]
forward = Vector((0, -1, 0))   # glTF +Z (where Meshy characters face) is Blender -Y


def nearest(p):
    loc, nrm, face, dist = bvh.find_nearest(p)
    poly = body.data.polygons[face]
    vid = min(poly.vertices, key=lambda v: (BW[v] - loc).length)
    return loc, nrm, face, dist, vid


ARM_JOINTS = {"LeftArm", "RightArm", "LeftForeArm", "RightForeArm", "LeftHand", "RightHand"}
neck_z = (arm.matrix_world @ arm.data.bones["neck"].head_local).z
piece_of, alt_of, dist_of = [], [], []
for p in GW:
    loc, nrm, face, dist, vid = nearest(p)
    j = body_dom[vid]
    behind = (p - loc).dot(forward) < -0.005
    dist_of.append(dist)
    alt_of.append("forearm_l" if j in ("LeftForeArm", "LeftHand") else "forearm_r" if j in ("RightForeArm", "RightHand")
                  else "boots" if p.z < blo.z + BOOT_TOP and j not in TORSO_JOINTS
                  else "legs" if j in ("LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg", "LeftFoot", "RightFoot",
                                       "LeftToeBase", "RightToeBase")
                  else None if j in HEAD_JOINTS else "torso")
    if j in HEAD_JOINTS:
        # Around the head only the lowered hood is gear: it sits behind the
        # head or rings the neck. Face, hair and beard come from the body.
        hood = (behind and (dist > 0.03 or p.z < neck_z + 0.03)) or (p.z < neck_z + 0.03 and dist > 0.01)
        piece_of.append("cloak" if hood else None)
    elif dist > CLOAK_CLEAR and behind and j not in ARM_JOINTS:
        piece_of.append("cloak")                   # the cape, down the back
    elif j in ("LeftForeArm", "LeftHand"):
        piece_of.append("forearm_l")
    elif j in ("RightForeArm", "RightHand"):
        piece_of.append("forearm_r")
    elif p.z < blo.z + BOOT_TOP and j not in TORSO_JOINTS:
        piece_of.append("boots")
    elif j in ("LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg", "LeftFoot", "RightFoot", "LeftToeBase", "RightToeBase"):
        piece_of.append("legs")
    else:
        piece_of.append("torso")

# Faces go to their vertices' majority piece; then small islands of a piece
# inside another are absorbed by their neighbours (a few passes).
# (alt_of: each vertex's piece if it weren't cloak - see the colour pass.)
gm = geared.data
face_piece = []
for poly in gm.polygons:
    votes = {}
    for v in poly.vertices:
        votes[piece_of[v]] = votes.get(piece_of[v], 0) + 1
    face_piece.append(max(votes, key=votes.get))
bm = bmesh.new(); bm.from_mesh(gm); bm.faces.ensure_lookup_table()
for _ in range(4):
    changed = 0
    for f in bm.faces:
        nb = [face_piece[l.link_loop_radial_next.face.index] for l in f.loops if l.link_loop_radial_next.face != f]
        if nb and face_piece[f.index] not in nb:
            face_piece[f.index] = max(set(nb), key=nb.count); changed += 1
    if not changed: break

# Where the cloak lies flush on the armour (shoulders, calves) the distance
# test flips face to face and the cut comes out saw-toothed. If the cloak's
# colour sets it apart from the armour (a crimson cloak over steel - not the
# all-black Warden set), relabel that ambiguous band by colour: faces
# sample the base-colour texture under their UVs and a nearest-neighbour
# vote against confidently-placed faces decides cloak or not.
def face_colours():
    img = None
    for m in geared.data.materials:
        for n in (m.node_tree.nodes if m and m.use_nodes else []):
            if n.type == 'BSDF_PRINCIPLED' and n.inputs['Base Color'].is_linked:
                src = n.inputs['Base Color'].links[0].from_node
                if src.type == 'TEX_IMAGE' and src.image: img = src.image
    if not img: return None
    w, h = img.size
    px = img.pixels[:]
    uv = gm.uv_layers.active.data
    out = []
    for poly in gm.polygons:
        acc = [0.0, 0.0, 0.0]
        for li in poly.loop_indices:
            u, v = uv[li].uv
            x = min(w - 1, max(0, int(u % 1.0 * w))); y = min(h - 1, max(0, int(v % 1.0 * h)))
            o = 4 * (y * w + x)
            for c in range(3): acc[c] += px[o + c]
        n = len(poly.loop_indices)
        r, g, b = (a / n for a in acc)
        # Hue tells cloth from armour better than brightness (shadowed folds).
        out.append([r - g, r - b, g - b, 0.3 * (r + g + b) / 3])
    return out


cols = face_colours()
if cols:
    fdist = [max(dist_of[v] for v in poly.vertices) for poly in gm.polygons]
    sure_cloak = [i for i, fp in enumerate(face_piece) if fp == "cloak" and fdist[i] > 0.03]
    sure_rest = [i for i, fp in enumerate(face_piece) if fp not in ("cloak", None) and fdist[i] < 0.004]
    # One direction in colour space from the armour's mean to the cloak's,
    # split halfway between the two medians along it - medians, because
    # the "sure" samples include some of the very faces being fixed.
    def mean(ids): return [sum(cols[i][k] for i in ids) / len(ids) for k in range(4)]
    mc, mr = mean(sure_cloak), mean(sure_rest)
    axis = [a - b for a, b in zip(mc, mr)]
    proj = lambda c: sum(a * b for a, b in zip(c, axis))
    pc = sorted(proj(cols[i]) for i in sure_cloak); pr = sorted(proj(cols[i]) for i in sure_rest)
    thr = (pc[len(pc) // 2] + pr[len(pr) // 2]) / 2
    is_cloak = lambda c: proj(c) > thr
    # The armour side must be clean; the "cloak" side may hold some armour
    # (steel backs sitting clear of the body), which is what this fixes.
    rest_ok = sum(1 for v in pr if v <= thr) / len(pr)
    cloak_ok = sum(1 for v in pc if v > thr) / len(pc)
    acc = rest_ok if cloak_ok > 0.5 else 0.0
    print("gear: cloak colour separation %.2f (cloak side %.2f)" % (acc, cloak_ok))
    if acc > 0.95:
        moved = 0
        for i, poly in enumerate(gm.polygons):
            fp = face_piece[i]
            if fp is None or fp in ("forearm_l", "forearm_r"): continue
            c = is_cloak(cols[i])
            if c and fp != "cloak" and fdist[i] <= 0.06:
                face_piece[i] = "cloak"; moved += 1
            elif not c and fp == "cloak":
                votes = {}
                for v in poly.vertices: votes[alt_of[v]] = votes.get(alt_of[v], 0) + 1
                face_piece[i] = max(votes, key=votes.get); moved += 1
        # Smooth the new edge: a face takes its neighbours' majority.
        for _ in range(3):
            nxt = list(face_piece)
            for f in bm.faces:
                nb = [face_piece[l.link_loop_radial_next.face.index] for l in f.loops if l.link_loop_radial_next.face != f]
                if not nb: continue
                best = max(set(nb), key=nb.count)
                if nb.count(best) >= 2 and best != face_piece[f.index] and (best == "cloak" or face_piece[f.index] == "cloak"):
                    nxt[f.index] = best
            face_piece = nxt
        print("gear: %d faces relabelled by colour" % moved)
bm.free()
counts = {k: face_piece.count(k) for k in PIECES + [None]}
print("gear: faces per piece", counts)

# Move the geared object into rigged space for good, so pieces export there.
gm_world = geared.matrix_world.inverted()
for v, p in zip(gm.vertices, GW):
    v.co = gm_world @ p
gm.update()


def body_weights_at(p, allowed=None):
    """Interpolated body weights at the surface point nearest p."""
    loc, nrm, face, dist = bvh.find_nearest(p)
    poly = body.data.polygons[face]
    vs = list(poly.vertices)
    ws = [1.0 / max(1e-5, (BW[v] - loc).length) for v in vs]
    out = {}
    for v, w in zip(vs, ws):
        for g in body.data.vertices[v].groups:
            name = VG[g.group]
            if allowed and name not in allowed: continue
            out[name] = out.get(name, 0) + g.weight * w
    tot = sum(out.values())
    if not out: return {"Spine02": 1.0}
    top = sorted(out.items(), key=lambda kv: -kv[1])[:4]
    t = sum(w for _, w in top)
    return {k: w / t for k, w in top}


# Cover mask for the body: a body vertex is covered by a piece if a ray out
# along its normal meets that piece within 6 cm (the gear sits over it).
cover = [0] * len(BW)
piece_bvh = {}
for k, name in enumerate(PIECES):
    faces = [list(gm.polygons[f].vertices) for f in range(len(gm.polygons)) if face_piece[f] == name]
    if faces: piece_bvh[name] = BVHTree.FromPolygons(GW, faces)
for i, v in enumerate(body.data.vertices):
    n = (body.matrix_world.to_3x3() @ v.normal).normalized()
    for k, name in enumerate(PIECES):
        t = piece_bvh.get(name)
        if not t: continue
        # Over it (outward ray hits the piece) or right on it (gear that sits
        # on, or a little inside, the skin - gloves, tight sleeves).
        if t.ray_cast(BW[i] + n * 0.001, n, 0.06)[0] is not None or t.find_nearest(BW[i], 0.012)[0] is not None:
            cover[i] |= 1 << k
# Gloves come with the bracers: a gloved hand hides the whole bare hand
# (the glove's fingers never line up exactly with the body's).
for i in range(len(BW)):
    side = {"LeftHand": "forearm_l", "RightHand": "forearm_r"}.get(body_dom[i])
    if side: cover[i] |= 1 << PIECES.index(side)
print("gear: covered body vertices", {n: sum(1 for c in cover if c >> k & 1) for k, n in enumerate(PIECES)})


def export_selected(path, objs, animations):
    # Measured in the rest pose, but the exporter samples the posed rig for
    # every animation frame - left at REST, every clip comes out as the A-pose.
    arm.data.pose_position = 'POSE'
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs: o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True,
                              export_image_format='JPEG', export_jpeg_quality=88,
                              export_animations=animations, export_animation_mode='ACTIONS',
                              export_skins=True, export_vertex_color='ACTIVE',
                              export_active_vertex_color_when_no_material=True,
                              export_yup=True, export_draco_mesh_compression_enable=False)


def set_colors(obj, fn):
    """Point colour attribute from fn(vertex index) -> (r, g, b, a), linear floats."""
    me = obj.data
    for a in list(me.color_attributes): me.color_attributes.remove(a)
    attr = me.color_attributes.new("Col", 'FLOAT_COLOR', 'POINT')
    for i in range(len(me.vertices)): attr.data[i].color = fn(i)
    me.color_attributes.active_color = attr


# The engine samples base colour only (normal maps come later), so don't
# ship the normal / metallic-roughness images in every piece.
for mat in gm.materials:
    if not mat or not mat.use_nodes: continue
    for link in list(mat.node_tree.links):
        if link.to_socket.name in ("Normal", "Metallic", "Roughness"):
            mat.node_tree.links.remove(link)

# Pieces: one object each, skinned to the body's armature.
manifest = {"character": character, "body": "%s_body.glb" % character, "pieces": {}}
for k, name in enumerate(PIECES):
    keep = {f for f in range(len(gm.polygons)) if face_piece[f] == name}
    if not keep: continue
    obj = geared.copy(); obj.data = gm.copy(); obj.name = "%s_%s" % (character, name)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new(); bm.from_mesh(obj.data); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in keep], context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bm.to_mesh(obj.data); bm.free()
    mw = obj.matrix_world
    pts = [mw @ v.co for v in obj.data.vertices]
    for g in body.vertex_groups: obj.vertex_groups.new(name=g.name)
    for i, p in enumerate(pts):
        # A cloak hangs from the neck and spine; the shoulder bones swing
        # hard whenever an arm lifts and would drag its drapes across the chest.
        w = body_weights_at(p, SPINE_JOINTS if name == "cloak" else None)
        for gname, gw in w.items(): obj.vertex_groups[gname].add([i], gw, 'REPLACE')
    if name == "cloak":
        # Cape weight: pinned at the shoulders, free toward the hem - and only
        # behind the body: the side drapes in front ride the body instead of
        # being swung across it by the strands fanned around the back.
        sh = blo.z + (bhi.z - blo.z) * 0.80
        def cape(i):
            down = max(0.0, min(1.0, (sh - pts[i].z) / 0.9))
            front = (pts[i] - bc).dot(forward)            # > 0: in front of the body's centre
            return down * max(0.0, min(1.0, 1.0 - front / 0.06))
        set_colors(obj, lambda i: (cape(i), 0, 0, 1))
    else:
        set_colors(obj, lambda i: (0, 0, 0, 1))
    obj.parent = arm
    obj.matrix_world = mw
    mod = obj.modifiers.new("Armature", 'ARMATURE'); mod.object = arm
    path = os.path.join(out_dir, "%s_%s.glb" % (character, name))
    export_selected(path, [obj, arm], False)
    manifest["pieces"][name] = {"file": os.path.basename(path), "slot": SLOTS[name], "coverBit": k,
                                "vertices": len(obj.data.vertices), "triangles": sum(len(p.vertices) - 2 for p in obj.data.polygons)}
    print("gear: wrote %s (%d verts)" % (path, len(obj.data.vertices)))

# Body with its cover mask in COLOR_0 blue (red/green stay 0: no cloth on the body).
set_colors(body, lambda i: (0, 0, cover[i] / 255.0, 1))
export_selected(os.path.join(out_dir, "%s_body.glb" % character), [body, arm], True)
json.dump(manifest, open(os.path.join(out_dir, "gear.json"), "w"), indent=1)
print("gear: manifest", json.dumps(manifest))
