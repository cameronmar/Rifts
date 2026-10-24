import bpy, sys, bmesh
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
mw = mesh.matrix_world
bm = bmesh.new(); bm.from_mesh(mesh.data)
def sliver(f):
    es = [e.calc_length() * 1.0 for e in f.edges]
    longest = max(es); area = f.calc_area()
    if longest < 1e-6: return False
    height = 2 * area / longest          # thinness of the triangle
    return longest > 0.04 and height < longest / 10
removed = 0
# Repeatedly peel slivers that sit on an open edge below the knees (the
# ragged hem): interior slivers are left alone so no holes open up.
for _ in range(0):   # peeling slivers opened gaps in the layered hem - disabled
    doomed = [f for f in bm.faces if (mw @ f.calc_center_median()).z < 0.55 and sliver(f)
              and any(e.is_boundary for e in f.edges)]
    if not doomed: break
    bmesh.ops.delete(bm, geom=doomed, context='FACES_ONLY'); removed += len(doomed)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# Tiny loose scraps anywhere below the knees.
bm.verts.ensure_lookup_table(); seen = set(); scraps = []
for v in bm.verts:
    if v.index in seen: continue
    comp = [v]; seen.add(v.index); st = [v]
    while st:
        c = st.pop()
        for e in c.link_edges:
            o = e.other_vert(c)
            if o.index not in seen: seen.add(o.index); comp.append(o); st.append(o)
    if len(comp) < 15 and all((mw @ x.co).z < 0.55 for x in comp): scraps += comp
bmesh.ops.delete(bm, geom=scraps, context='VERTS')
bm.to_mesh(mesh.data); bm.free()
print("hem slivers removed", removed, "scrap verts removed", len(scraps))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
