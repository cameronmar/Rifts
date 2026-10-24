import bpy, sys
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst, radius = argv[0], argv[1], float(argv[2])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
mw = mesh.matrix_world
pts = [mw @ v.co for v in mesh.data.vertices]

# Seed: unmistakable blade vertices - right side, well in front of the legs, low.
seed = [p for p in pts if p.x < -0.2 and p.y < -0.18 and p.z < 0.6]
c = sum(seed, Vector()) / len(seed)
# principal axis by power iteration on the covariance
cov = [[sum((p[i]-c[i])*(p[j]-c[j]) for p in seed) for j in range(3)] for i in range(3)]
d = Vector((0, -0.4, -0.9))
for _ in range(50):
    d = Vector([sum(cov[i][j]*d[j] for j in range(3)) for i in range(3)]).normalized()
if d.z < 0: d = -d   # point up toward the hand
print("seed", len(seed), "centroid", tuple(round(x,3) for x in c), "axis", tuple(round(x,3) for x in d))

hand_top_z = 1.05
# Texture brightness under each vertex: the blade is grey steel, the cloth
# around it near-black - used to tell them apart where the blade passes the
# thigh and cape.
img = [im for im in bpy.data.images if im.size[0] > 0][0]
W, H = img.size
px = [0.0] * (W * H * 4); img.pixels.foreach_get(px)
uvl = mesh.data.uv_layers.active.data
vuv = {}
for poly in mesh.data.polygons:
    for li in poly.loop_indices:
        vuv.setdefault(mesh.data.loops[li].vertex_index, uvl[li].uv.copy())
def lum(vi):
    u, v = vuv.get(vi, (0, 0)); x = min(W-1, max(0, int(u * W))); y = min(H-1, max(0, int(v * H)))
    k = (y * W + x) * 4; return 0.3 * px[k] + 0.59 * px[k+1] + 0.11 * px[k+2]
sel = []
for i, p in enumerate(pts):
    if p.x > -0.12 or p.z > hand_top_z: continue
    t = (p - c).dot(d)
    dist = ((p - c) - d * t).length
    if t < 0.3:
        ok = dist < radius          # lower blade hangs clear of everything
    else:
        ok = dist < 0.03 or (dist < 0.06 and lum(i) > 0.18)
    if ok: sel.append(i)
zs = [pts[i].z for i in sel]
print("selected", len(sel), "z range %.2f..%.2f" % (min(zs), max(zs)))

rh = mesh.vertex_groups["RightHand"]
for i in sel:
    v = mesh.data.vertices[i]
    for g in list(v.groups):
        mesh.vertex_groups[g.group].remove([i])
    rh.add([i], 1.0, 'REPLACE')

bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("EXPORTED")
