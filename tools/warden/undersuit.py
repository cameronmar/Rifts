"""Adds an 'undersuit': simple dark tubes along the torso, arms and legs,
each skinned 100% to its bone and sized to sit just inside the clothing,
so the scan's small gaps (and the necessary clean-up cuts) show dark cloth
underneath instead of the background. UVs point at the darkest texel of
the character texture so it renders as shadowed fabric.
Usage: blender -b -P undersuit.py -- <in.glb> <out.glb>"""
import bpy, sys, bmesh, math
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
mesh = [o for o in sc.objects if o.type == 'MESH'][0]
arm = [o for o in sc.objects if o.type == 'ARMATURE'][0]
mw, aw = mesh.matrix_world, arm.matrix_world
mwi = mw.inverted()
verts_w = [mw @ v.co for v in mesh.data.vertices]
bvh = BVHTree.FromPolygons(verts_w, [list(p.vertices) for p in mesh.data.polygons])

# Each suit vertex copies the UV of the clothing surface nearest to it, so the
# suit is the same colour as what's over it (hair over the head, cloth over
# the body) instead of a flat black that shows wherever it peeks out.
uv_src = mesh.data.uv_layers.active.data
poly_uv = {}
def nearest_uv(p):
    loc, nrm, idx, dist = bvh.find_nearest(p)
    if idx is None: return (0.5, 0.5)
    poly = mesh.data.polygons[idx]
    best, buv = 9, None
    for li in poly.loop_indices:
        d = (verts_w[mesh.data.loops[li].vertex_index] - loc).length
        if d < best: best, buv = d, uv_src[li].uv.copy()
    return tuple(buv)

def head(b): return aw @ arm.data.bones[b].head_local
def tail(b, scale=1.0):
    bb = arm.data.bones[b]; h = aw @ bb.head_local; t = aw @ bb.tail_local
    return h + (t - h).normalized() * scale
SEGMENTS = [  # bone, from, to
    ("Spine02", head("Hips"), head("Spine01")), ("Spine01", head("Spine01"), head("Spine")), ("Spine", head("Spine"), head("neck")),
    ("neck", head("neck"), head("Head")), ("Head", head("Head"), head("Head") + Vector((0, 0, 0.2))),
    ("LeftArm", head("LeftArm"), head("LeftForeArm")), ("LeftForeArm", head("LeftForeArm"), head("LeftHand")),
    ("RightArm", head("RightArm"), head("RightForeArm")), ("RightForeArm", head("RightForeArm"), head("RightHand")),
    ("LeftUpLeg", head("LeftUpLeg"), head("LeftLeg")), ("LeftLeg", head("LeftLeg"), head("LeftFoot")),
    ("RightUpLeg", head("RightUpLeg"), head("RightLeg")), ("RightLeg", head("RightLeg"), head("RightFoot")),
]
RING, INSET = 12, 0.78
bm = bmesh.new(); bm.from_mesh(mesh.data)
uvl = bm.loops.layers.uv.active
# New loops default to white, which the engine reads as full cape (R) and
# sleeve (G) cloth weight - the cloth sim would swing this geometry around.
col = bm.loops.layers.color.active
def rigid(face):
    if col is not None:
        for loop in face.loops: loop[col] = (0.0, 0.0, 0.0, 1.0)
dl = bm.verts.layers.deform.verify()
groups = {g.name: g.index for g in mesh.vertex_groups}
added = 0
for bone, a, b in SEGMENTS:
    axis = (b - a); L = axis.length
    if L < 1e-4: continue
    axis.normalize()
    side = axis.cross(Vector((0, 0, 1)) if abs(axis.z) < 0.9 else Vector((1, 0, 0))).normalized()
    up = axis.cross(side).normalized()
    rings, ring_uv = [], []
    for t in (0.08, 0.5, 0.92):
        c = a + (b - a) * t
        near = bvh.find_nearest(c)[3] or 0.05
        ring, uvs = [], []
        for k in range(RING):
            ang = 2 * math.pi * k / RING
            d = (side * math.cos(ang) + up * math.sin(ang))
            # Conform to the clothing in this direction: a fraction of the
            # distance to the first surface hit (torsos are flat, not round).
            hit = bvh.ray_cast(c, d, 0.4)
            # Capped relative to the nearest surface, so a ray escaping through
            # a gap can't inflate the tube out past the clothing.
            r = INSET * min(hit[3] if hit[0] is not None else near, 1.5 * near)
            p = c + d * max(0.012, min(r, 0.2))
            v = bm.verts.new(mwi @ p); v[dl][groups[bone]] = 1.0
            ring.append(v); uvs.append(nearest_uv(p))
        rings.append(ring); ring_uv.append(uvs)
    for ri in range(len(rings) - 1):
        r0, r1 = rings[ri], rings[ri + 1]
        for k in range(RING):
            k2 = (k + 1) % RING
            f = bm.faces.new((r0[k], r0[k2], r1[k2], r1[k]))
            rigid(f)
            for loop, uv in zip(f.loops, (ring_uv[ri][k], ring_uv[ri][k2], ring_uv[ri + 1][k2], ring_uv[ri + 1][k])):
                loop[uvl].uv = uv
            added += 1
    # Cap both ends so the tube is closed.
    for ring, uvs in ((rings[0], ring_uv[0]), (rings[-1], ring_uv[-1])):
        f = bm.faces.new(ring)
        rigid(f)
        for loop, uv in zip(f.loops, uvs): loop[uvl].uv = uv
        added += 1
bm.to_mesh(mesh.data); bm.free()
mesh.data.update()
print("undersuit faces added:", added)
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
