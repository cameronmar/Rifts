"""Decimates a static (unskinned) Meshy piece for the phone, keeping its textures:
the farm pieces repeat many times over (fence sections, ewes, floodlights) and the
phone's GPU is vertex-bound. Run the result through tools/warden/strip_textures.py
as usual (tools/settlements/build_farm.sh does both).

Usage: blender -b -P decimate_static.py -- <ratio> <in.glb> <out.glb>
"""
import bpy, sys

argv = sys.argv[sys.argv.index("--") + 1:]
ratio, src, dst = float(argv[0]), argv[1], argv[2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
before = after = 0
for ob in [o for o in bpy.context.scene.objects if o.type == 'MESH']:
    before += len(ob.data.polygons)
    if ratio < 0.999:
        m = ob.modifiers.new("dec", 'DECIMATE')
        m.decimate_type = 'COLLAPSE'
        m.ratio = ratio
        m.use_collapse_triangulate = True
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.modifier_apply(modifier=m.name)
    after += len(ob.data.polygons)
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_yup=True)
print("DECIMATE %s: %d -> %d faces" % (src, before, after))
