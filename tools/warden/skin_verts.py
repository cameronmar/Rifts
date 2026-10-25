"""Lists the texture coordinates of skin-textured faces (texel colour test on every face) so
extract_weapon.py can leave them out of the sword: the scan fused the sword
hand's fingers to the grip, and fix_sword made them rigid to the hand, so
without this they ship as broken skin shards inside sword.glb.
Usage: blender -b -P skin_verts.py -- <in.glb> <skin_uvs.json>"""
import bpy, sys, json
argv = sys.argv[sys.argv.index("--") + 1:]
src, out = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
tex = [n for n in mesh.active_material.node_tree.nodes if n.type == 'TEX_IMAGE'][0].image
TW, TH = tex.size; texels = tex.pixels[:]
uv = mesh.data.uv_layers.active.data
skin, skin_uv = set(), set()
for p in mesh.data.polygons:
    r = g = b = 0.0
    for li in p.loop_indices:
        u = uv[li].uv
        i = (int(u.y % 1 * TH) * TW + int(u.x % 1 * TW)) * 4
        r += texels[i]; g += texels[i + 1]; b += texels[i + 2]
    if r > 0.25 * len(p.loop_indices) and r > g * 1.12 and g > b * 1.02:
        skin.update(p.vertices)
        skin_uv.update((round(uv[li].uv.x, 4), round(1 - uv[li].uv.y, 4)) for li in p.loop_indices)
# Blender re-orders and re-scales vertices on import, so the skin texels are
# written as glTF UVs (V flipped), which survive the round trip unchanged.
json.dump(sorted(skin_uv), open(out, "w"))
print("skin vertices:", len(skin))
