import bpy, sys, bmesh
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
mw = mesh.matrix_world
names = {g.index: g.name for g in mesh.vertex_groups}
deform = mesh.data.vertices
bm = bmesh.new(); bm.from_mesh(mesh.data)
dl = bm.verts.layers.deform.active
rh = mesh.vertex_groups["RightHand"].index
before = len(bm.verts)
# 1. Weld the seam duplicates (UVs live on face corners, so they survive).
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0004)
print("welded", before - len(bm.verts), "duplicate verts")
def is_sword(v):
    d = v[dl]; return len(d) == 1 and rh in d and d[rh] > 0.99
# 2. Cut every face that mixes sword and non-sword vertices.
bridges = [f for f in bm.faces if len({is_sword(v) for v in f.verts}) > 1]
bmesh.ops.delete(bm, geom=bridges, context='FACES_ONLY')
print("cut", len(bridges), "sword bridge faces")
# 3. Drop tiny floating islands around the hands (shards left by the cuts) -
# only there: the scan is legitimately made of many small separate pieces
# (cloak layers, trim, hair) elsewhere.
arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE'][0]
hands = [arm.matrix_world @ arm.data.bones[b].head_local for b in ("RightHand", "LeftHand")]
bm.verts.ensure_lookup_table()
seen = set(); small = []
for v in bm.verts:
    if v.index in seen: continue
    comp = [v]; seen.add(v.index); stack = [v]
    while stack:
        cur = stack.pop()
        for e in cur.link_edges:
            o = e.other_vert(cur)
            if o.index not in seen: seen.add(o.index); comp.append(o); stack.append(o)
    if len(comp) < 12 and any((mw @ v.co - h).length < 0.12 for v in comp for h in hands): small.append(comp)
doomed = [v for comp in small for v in comp]
print("removed", len(small), "small islands,", len(doomed), "verts")
bmesh.ops.delete(bm, geom=doomed, context='VERTS')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
bm.to_mesh(mesh.data); bm.free()
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("EXPORTED")
