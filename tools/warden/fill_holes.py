"""Caps the small see-through gaps left by the scan and by the clean-up
cuts: every open edge loop up to MAX_EDGES long and MAX_PERIM metres round
(so real openings - cloak hem, sleeve cuffs, neck - are left alone) gets
filled and triangulated. The new faces take their UVs, skin weights and
cloth weights from the loop around them so they blend in.
Usage: blender -b -P fill_holes.py -- <in.glb> <out.glb>"""
import bpy, sys, bmesh
from mathutils import Vector
MAX_EDGES, MAX_PERIM = 40, 0.35
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
mw = mesh.matrix_world
bm = bmesh.new(); bm.from_mesh(mesh.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0004)
uv = bm.loops.layers.uv.active
col = bm.loops.layers.color.active or bm.verts.layers.color.active if False else None
before = len(bm.faces)
res = bmesh.ops.holes_fill(bm, edges=bm.edges, sides=MAX_EDGES)
new_faces = res["faces"]
kept = []
for f in new_faces:
    perim = sum(e.calc_length() for e in f.edges) * mw.median_scale
    if perim > MAX_PERIM:
        bm.faces.remove(f); continue
    kept.append(f)
    # UVs: each corner takes the UV the same vertex already has on a
    # neighbouring original face.
    for loop in f.loops:
        for other in loop.vert.link_loops:
            if other.face is not f and other.face not in kept:
                loop[uv].uv = other[uv].uv.copy(); break
tris = bmesh.ops.triangulate(bm, faces=kept)["faces"]
bm.to_mesh(mesh.data); bm.free()
print("filled holes: %d caps (%d triangles)" % (len(kept), len(tris)))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
