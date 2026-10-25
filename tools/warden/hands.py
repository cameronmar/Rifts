"""Makes the hands solid. The scan's hands are a thin open shell (the sword
hand was fused to the grip, so its inside was never captured): wherever
fingers and palm part, the background shows through. This adds a closed
core inside each hand - an ellipsoid fitted (PCA) to the hand's own vertices,
skinned 100% to the hand bone, in a single dark glove colour -
so any gap shows glove, never the ground. The sword hand keeps almost
nothing of its own (its fingers left with the sword: a few broken skin
triangles), so it is replaced outright by a closed fist-sized gauntlet.
Usage: blender -b -P hands.py -- <in.glb> <out.glb> [<with_sword.glb>]
(with_sword.glb: the model before the sword was extracted - the fist is
wrapped around the sword's grip, which only that file still has.)"""
import bpy, sys, bmesh, math
import numpy as np
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[:2]
CORE = 0.8
FIST = (0.055, 0.04, 0.03)  # half-extents (m) of a gauntleted fist, longest axis first
blade = None
if len(argv) > 2:
    # Same armature and rest pose, so world positions carry over between files.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=argv[2])
    m = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
    rh = m.vertex_groups["RightHand"].index
    blade = np.array([tuple(m.matrix_world @ v.co) for v in m.data.vertices
                      if len(v.groups) == 1 and v.groups[0].group == rh and v.groups[0].weight > 0.999])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
mesh = [o for o in sc.objects if o.type == 'MESH'][0]
arm = [o for o in sc.objects if o.type == 'ARMATURE'][0]
mw, aw = mesh.matrix_world, arm.matrix_world
mwi = mw.inverted()
N = {g.index: g.name for g in mesh.vertex_groups}
groups = {g.name: g.index for g in mesh.vertex_groups}
cape = [0.0] * len(mesh.data.vertices)
ca = mesh.data.color_attributes[0] if mesh.data.color_attributes else None
if ca:
    if ca.domain == 'POINT':
        for i, c in enumerate(ca.data): cape[i] = c.color[0]
    else:
        for li, lp in enumerate(mesh.data.loops): cape[lp.vertex_index] = max(cape[lp.vertex_index], ca.data[li].color[0])
def dom(v):
    gs = mesh.data.vertices[v].groups
    return N[max(gs, key=lambda g: g.weight).group] if gs else None
verts_w = [mw @ v.co for v in mesh.data.vertices]
def hand_verts(s):
    return [v for v in range(len(verts_w)) if dom(v) == s + "Hand" and cape[v] < 0.05]
fist_scan = set(hand_verts("Right"))
# Finger slivers the scan weighted to the hips/thigh: in the rest pose the
# sword hand is held well out in front, so nothing this close to it is leg.
grip = aw @ arm.data.bones["RightHand"].head_local
fist_scan |= {v for v in range(len(verts_w)) if cape[v] < 0.05 and (verts_w[v] - grip).length < 0.1
              and dom(v) in ("Hips", "RightUpLeg")}

uv_src = mesh.data.uv_layers.active.data
keep_polys = [p for p in mesh.data.polygons if not any(v in fist_scan for v in p.vertices)]
tex = [n for n in mesh.active_material.node_tree.nodes if n.type == 'TEX_IMAGE'][0].image
TW, TH = tex.size; texels = tex.pixels[:]
def glove_uv(s, centre):
    """One UV for the whole core: a darker-than-typical texel from this
    hand's own glove/cuff. Per-vertex 'nearest surface' UVs would make each
    triangle span unrelated parts of the texture atlas (skin-coloured stripes)."""
    cands = []
    for p in keep_polys:
        v0 = p.vertices[0]
        if (verts_w[v0] - centre).length > 0.15 or not (dom(v0) or "").startswith(s): continue
        for li in p.loop_indices:
            u = uv_src[li].uv
            i = (int(u.y % 1 * TH) * TW + int(u.x % 1 * TW)) * 4
            cands.append((0.3 * texels[i] + 0.59 * texels[i + 1] + 0.11 * texels[i + 2], tuple(u)))
    cands.sort()
    return cands[len(cands) // 4][1] if cands else (0.5, 0.5)
cores = []
for s in ("Left", "Right"):
    pts = np.array([tuple(verts_w[v]) for v in hand_verts(s)])
    # Principal axes of the hand; the core spans the middle 80% of it.
    mid = pts.mean(axis=0)
    _, _, axes = np.linalg.svd(pts - mid, full_matrices=False)
    proj = (pts - mid) @ axes.T
    lo, hi = np.percentile(proj, 10, axis=0), np.percentile(proj, 90, axis=0)
    centre = mid + ((lo + hi) / 2) @ axes
    half = np.maximum((hi - lo) / 2 * CORE, 0.012)
    if s == "Right":
        # The fist starts 2 cm inside the sleeve cuff (no gap at the wrist)
        # and closes around the sword's grip: the point of the blade's axis
        # nearest the wrist. Without the sword it continues the forearm line.
        wrist = np.array(tuple(grip))
        elbow = np.array(tuple(aw @ arm.data.bones["RightForeArm"].head_local))
        a0 = wrist - elbow; a0 /= np.linalg.norm(a0)
        span, a1 = FIST[0] * 2 - 0.02, axes[1]
        if blade is not None and len(blade) > 20:
            bmid = blade.mean(axis=0)
            baxis = np.linalg.svd(blade - bmid, full_matrices=False)[2][0]
            g = bmid + baxis * ((wrist - bmid) @ baxis)
            reach = np.linalg.norm(g - wrist)
            if 0.01 < reach < 0.15:
                a0 = (g - wrist) / reach; a1 = baxis; span = reach + 0.05
            print("fist: grip %.3f m from the wrist" % reach)
        a1 = a1 - a0 * (a1 @ a0); a1 /= np.linalg.norm(a1)
        axes = np.array([a0, a1, np.cross(a0, a1)])
        half = np.array([max(FIST[0], (span + 0.02) / 2), FIST[1], FIST[2]])
        centre = wrist + a0 * (half[0] - 0.02)
    cores.append((s + "Hand", Vector(centre), [Vector(a) for a in axes], half, len(pts), glove_uv(s, Vector(centre))))

bm = bmesh.new(); bm.from_mesh(mesh.data)
bm.verts.ensure_lookup_table()
bmesh.ops.delete(bm, geom=[bm.verts[v] for v in fist_scan], context='VERTS')
uvl = bm.loops.layers.uv.active
# New loops default to white, which the engine reads as full cape (R) and
# sleeve (G) cloth weight - the cloth sim would swing this geometry around.
col = bm.loops.layers.color.active
def rigid(face):
    if col is not None:
        for loop in face.loops: loop[col] = (0.0, 0.0, 0.0, 1.0)
dl = bm.verts.layers.deform.verify()
added = 0
for bone, centre, axes, half, n, uv in cores:
    sph = bmesh.new()
    bmesh.ops.create_uvsphere(sph, u_segments=12, v_segments=8, radius=1.0)
    vmap = {}
    for sv in sph.verts:
        p = centre + axes[0] * (sv.co.x * half[0]) + axes[1] * (sv.co.y * half[1]) + axes[2] * (sv.co.z * half[2])
        nv = bm.verts.new(mwi @ p); nv[dl][groups[bone]] = 1.0
        vmap[sv] = nv
    for f in sph.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        rigid(nf)
        for loop in nf.loops: loop[uvl].uv = uv
        added += 1
    sph.free()
    print("hand core %s: %d hand verts, half-extents %.3f %.3f %.3f" % (bone, n, *half))
bm.to_mesh(mesh.data); bm.free()
mesh.data.update()
print("hands: removed %d sword-hand scan vertices, core faces added %d" % (len(fist_scan), added))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
