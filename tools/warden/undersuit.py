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

# Darkest texel -> UV for the suit.
img = [i for i in bpy.data.images if i.size[0] > 0][0]
W, H = img.size; px = [0.0] * (W * H * 4); img.pixels.foreach_get(px)
best, buv = 9, (0.5, 0.5)
for y in range(0, H, 8):
    for x in range(0, W, 8):
        k = (y * W + x) * 4; l = px[k] + px[k + 1] + px[k + 2]
        if px[k + 3] > 0.99 and l < best: best, buv = l, ((x + 0.5) / W, (y + 0.5) / H)
print("suit texel luminance %.3f at uv %s" % (best / 3, buv))

def head(b): return aw @ arm.data.bones[b].head_local
SEGMENTS = [  # bone, from, to
    ("Spine02", "Hips", "Spine01"), ("Spine01", "Spine01", "Spine"), ("Spine", "Spine", "neck"),
    ("LeftArm", "LeftArm", "LeftForeArm"), ("LeftForeArm", "LeftForeArm", "LeftHand"),
    ("RightArm", "RightArm", "RightForeArm"), ("RightForeArm", "RightForeArm", "RightHand"),
    ("LeftUpLeg", "LeftUpLeg", "LeftLeg"), ("LeftLeg", "LeftLeg", "LeftFoot"),
    ("RightUpLeg", "RightUpLeg", "RightLeg"), ("RightLeg", "RightLeg", "RightFoot"),
]
RING = 10
bm = bmesh.new(); bm.from_mesh(mesh.data)
uvl = bm.loops.layers.uv.active
dl = bm.verts.layers.deform.verify()
groups = {g.name: g.index for g in mesh.vertex_groups}
added = 0
for bone, a_name, b_name in SEGMENTS:
    a, b = head(a_name), head(b_name)
    axis = (b - a); L = axis.length
    if L < 1e-4: continue
    axis.normalize()
    side = axis.cross(Vector((0, 0, 1)) if abs(axis.z) < 0.9 else Vector((1, 0, 0))).normalized()
    up = axis.cross(side).normalized()
    rings = []
    for t in (0.0, 0.5, 1.0):
        c = a + (b - a) * t
        # Radius: 85% of the nearest clothing surface around this point.
        dists = []
        for k in range(8):
            ang = 2 * math.pi * k / 8
            d = (side * math.cos(ang) + up * math.sin(ang))
            hit = bvh.ray_cast(c, d, 0.5)
            if hit[0] is not None: dists.append(hit[3])
        r = 0.85 * (sorted(dists)[len(dists) // 2] if dists else 0.05)
        r = max(0.02, min(r, 0.16))
        ring = []
        for k in range(RING):
            ang = 2 * math.pi * k / RING
            p = c + (side * math.cos(ang) + up * math.sin(ang)) * r
            v = bm.verts.new(mwi @ p); v[dl][groups[bone]] = 1.0; ring.append(v)
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        for k in range(RING):
            f = bm.faces.new((r0[k], r0[(k + 1) % RING], r1[(k + 1) % RING], r1[k]))
            for loop in f.loops: loop[uvl].uv = buv
            added += 1
bm.to_mesh(mesh.data); bm.free()
mesh.data.update()
print("undersuit faces added:", added)
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
