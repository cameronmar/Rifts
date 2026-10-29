"""Low-detail copies of skinned pieces (gear, head presets) for figures seen
small and many at once - the camp's people. Each mesh is decimated (edge
collapse, keeping UVs, skin weights and vertex colours) and written next to
the original as <name>_lod.glb without images: the engine draws a LOD with
the full piece's textures (SkeletalModel::shareTextures).

Usage: blender -b -P make_lod.py -- <ratio> <piece.glb>...
"""
import bpy, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

argv = sys.argv[sys.argv.index("--") + 1:]
ratio = float(argv[0])


def strip_images(path):
    g = Glb(path)
    J = g.json
    for m in J.get("materials", []):
        for k in ("normalTexture", "occlusionTexture", "emissiveTexture"): m.pop(k, None)
        pbr = m.get("pbrMetallicRoughness", {})
        pbr.pop("baseColorTexture", None); pbr.pop("metallicRoughnessTexture", None)
    used = sorted({a["bufferView"] for a in J["accessors"] if "bufferView" in a})
    new_bin, vmap, views = bytearray(), {}, []
    for old in used:
        bv = dict(J["bufferViews"][old])
        data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
        while len(new_bin) % 4: new_bin += b"\0"
        bv["byteOffset"] = len(new_bin); new_bin += data
        vmap[old] = len(views); views.append(bv)
    for a in J["accessors"]:
        if "bufferView" in a: a["bufferView"] = vmap[a["bufferView"]]
    for k in ("images", "textures", "samplers"): J.pop(k, None)
    J["bufferViews"] = views
    g.bin = new_bin
    g.save(path)


for src in argv[1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=src)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    before = sum(len(o.data.vertices) for o in meshes)
    for o in meshes:
        bpy.context.view_layer.objects.active = o
        mod = o.modifiers.new("lod", 'DECIMATE')
        mod.decimate_type = 'COLLAPSE'
        mod.ratio = ratio
        mod.use_collapse_triangulate = True
        # Decimate must run before the armature deforms it.
        while o.modifiers[0] != mod:
            bpy.ops.object.modifier_move_up(modifier="lod")
        bpy.ops.object.modifier_apply(modifier="lod")
    after = sum(len(o.data.vertices) for o in meshes)
    out = src[:-4] + "_lod.glb"
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', use_selection=True, export_animations=False,
                              export_skins=True, export_yup=True, export_vertex_color='ACTIVE',
                              export_active_vertex_color_when_no_material=True, export_image_format='NONE')
    strip_images(out)
    print("lod: %s %d -> %d verts" % (os.path.basename(out), before, after))
