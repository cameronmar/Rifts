"""Deletes the vertices listed in a JSON file (indices into the input GLB's
vertex order, as written by extract_weapon.py) and re-exports.
Usage: blender -b -P remove_verts.py -- <in.glb> <verts.json> <out.glb>"""
import bpy, sys, json, bmesh
argv = sys.argv[sys.argv.index("--") + 1:]
src, verts_json, dst = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
# Blender's importer splits/merges vertices differently from the raw glTF
# order, so match by position instead of index.
import struct
b = open(src, 'rb').read(); jl = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + jl])
o = 20 + jl; data = b[o + 8:o + 8 + struct.unpack('<I', b[o:o + 4])[0]]
a = j['accessors'][j['meshes'][0]['primitives'][0]['attributes']['POSITION']]; bv = j['bufferViews'][a['bufferView']]
off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); st = bv.get('byteStride', 12)
pts = [struct.unpack_from('<3f', data, off + k * st) for k in json.load(open(verts_json))]
# glTF Y-up -> Blender Z-up: (x, y, z) -> (x, -z, y)
targets = {(round(x, 4), round(-z, 4), round(y, 4)) for x, y, z in pts}
mw = mesh.matrix_world
bm = bmesh.new(); bm.from_mesh(mesh.data)
rh = mesh.vertex_groups["RightHand"].index
def rigid_hand(i):
    gs = mesh.data.vertices[i].groups
    return len(gs) == 1 and gs[0].group == rh and gs[0].weight > 0.999
doomed = [v for v in bm.verts if tuple(round(c, 4) for c in (mw @ v.co)) in targets or rigid_hand(v.index)]
print("removing", len(doomed), "of", len(pts), "listed verts")
bmesh.ops.delete(bm, geom=doomed, context='VERTS')
bm.to_mesh(mesh.data); bm.free()
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
