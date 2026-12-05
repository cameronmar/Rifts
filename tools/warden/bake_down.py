"""A lighter copy of a rigged character with clean UVs of its own, every map baked from the full model.

Why (2026-12-04, the detailed orc): Meshy's remeshed models come with UV atlases in thousands of
tiny islands (the orc: 11,775). meshoptimizer can't collapse across them (gltfpack stops at ~34k of
60k triangles, make_lod.py barely moves it), and at small mips the islands bleed into each other.
Here the mesh is welded and simplified on its own (no UVs to keep), unwrapped afresh in large
islands, and its colour, normal, roughness and metal are baked from the full model (selected to
active, so the full model's normal map and silhouette detail land in the new normal map), plus
ambient occlusion of the new mesh itself. Skin weights come from the full mesh's nearest surface;
the armature and every clip are kept. add_orm.py then packs occlusion/roughness/metal.

Usage: blender -b -P bake_down.py -- <full.glb> <out.glb> <triangles> [px=2048] [--ao-samples 32]
Writes <out>.color.png / .normal.png / .rough.png / .metal.png / .ao.png beside out.glb, and out.glb
with the colour and normal maps (run add_orm.py on it with the other three).
"""
import sys, os, math, time
import bpy, bmesh

argv = sys.argv[sys.argv.index("--") + 1:]
def opt(name, default=None):
    if name in argv:
        i = argv.index(name); v = argv[i + 1]; del argv[i:i + 2]; return v
    return default
ao_samples = int(opt("--ao-samples", "32"))
src, out, tris = argv[0], argv[1], int(argv[2])
px = int(argv[3]) if len(argv) > 3 else 2048
stem = os.path.splitext(out)[0]
t0 = time.time()

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.abspath(src))
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
hero = [o for o in bpy.data.objects if o.type == 'MESH'][0]
arm.data.pose_position = 'REST'
for o in bpy.data.objects: o.select_set(False)
bpy.context.view_layer.update()

# --- The low mesh: a copy, welded (Meshy's UV seams split it), simplified, unwrapped afresh.
low = hero.copy(); low.data = hero.data.copy(); low.name = "low"
bpy.context.collection.objects.link(low)
for m in list(low.modifiers): low.modifiers.remove(m)
low.vertex_groups.clear()
bm = bmesh.new(); bm.from_mesh(low.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0002)
bm.to_mesh(low.data); bm.free()
while low.data.uv_layers: low.data.uv_layers.remove(low.data.uv_layers[0])
n0 = sum(len(p.vertices) - 2 for p in low.data.polygons)
# Simplify and unwrap in the system Python (lowpoly_unwrap.py), then rebuild the mesh.
import numpy as np, subprocess
low.data.calc_loop_triangles()
P = np.array([v.co[:] for v in low.data.vertices], np.float32)
F = np.array([t.vertices[:] for t in low.data.loop_triangles], np.int64)
F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
tmp = os.path.dirname(os.path.abspath(out))
np.savez(os.path.join(tmp, "in.npz"), positions=P, faces=F)
r = subprocess.run(["python", os.path.join(os.path.dirname(os.path.abspath(__file__)), "lowpoly_unwrap.py"),
                    os.path.join(tmp, "in.npz"), os.path.join(tmp, "out.npz"), str(tris), str(px)],
                   capture_output=True, text=True)
print(r.stdout.strip(), r.stderr.strip()[-600:])
x = np.load(os.path.join(tmp, "out.npz"))
LP, LF, LU = x["positions"], x["faces"], x["uvs"]
me = bpy.data.meshes.new("low")
me.from_pydata([tuple(map(float, p)) for p in LP], [], [tuple(int(k) for k in f) for f in LF])
me.uv_layers.new(name="UVMap").data.foreach_set("uv", LU.astype(np.float32).ravel())
old_me = low.data; low.data = me; bpy.data.meshes.remove(old_me)
n1 = len(LF)
for p in low.data.polygons: p.use_smooth = True
print("bake_down: %d -> %d triangles (welded and simplified), unwrapped in %.0f s" % (n0, n1, time.time() - t0))

# --- Bake targets.
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = 1
sc.render.bake.margin = max(16, px // 32)   # (fills the gutters: small mips then average charts with their own colour)
sc.render.bake.margin_type = 'EXTEND'
mat = bpy.data.materials.new("baked"); low.data.materials.clear(); low.data.materials.append(mat)
nt = mat.node_tree
tex_node = nt.nodes.new("ShaderNodeTexImage")
nt.nodes.active = tex_node

def new_image(name, colour):
    im = bpy.data.images.new(name, px, px, alpha=False, float_buffer=False)
    im.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
    return im

def save(im, suffix):
    path = os.path.abspath("%s.%s.png" % (stem, suffix))
    im.filepath_raw = path; im.file_format = 'PNG'; im.save()
    return path

def bake(kind, suffix, colour=False, selected=True, **kw):
    t = time.time()
    im = new_image(suffix, colour); tex_node.image = im
    for o in bpy.data.objects: o.select_set(False)
    if selected: hero.select_set(True)
    low.select_set(True); bpy.context.view_layer.objects.active = low
    hero.hide_render = not selected
    b = sc.render.bake
    b.use_selected_to_active = selected
    b.cage_extrusion = 0.015; b.max_ray_distance = 0.06
    bpy.ops.object.bake(type=kind, **kw)
    path = save(im, suffix)
    print("bake_down: %s baked in %.0f s" % (suffix, time.time() - t))
    return path

# The full model's material: Meshy's import wires roughness and metal out of one image's channels.
hmat = hero.active_material
principled = [n for n in hmat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'][0]

bake('DIFFUSE', "color", colour=True, pass_filter={'COLOR'})
bake('NORMAL', "normal", normal_space='TANGENT')
bake('ROUGHNESS', "rough")
# Metal: no bake type of its own - show it as emission for one bake.
links = hmat.node_tree.links
metal_src = principled.inputs['Metallic'].links[0].from_socket if principled.inputs['Metallic'].is_linked else None
if metal_src is not None:
    links.new(metal_src, principled.inputs['Emission Color'])
    principled.inputs['Emission Strength'].default_value = 1.0
    bake('EMIT', "metal")
else:
    v = principled.inputs['Metallic'].default_value
    im = new_image("metal", False); im.generated_color = (v, v, v, 1); save(im, "metal")
sc.cycles.samples = ao_samples
bake('AO', "ao", selected=False)

# --- Skin weights from the full mesh's nearest surface, at most four per vertex.
hero.hide_render = False
dt = low.modifiers.new("weights", 'DATA_TRANSFER')
dt.object = hero
dt.use_vert_data = True
dt.data_types_verts = {'VGROUP_WEIGHTS'}
dt.vert_mapping = 'POLYINTERP_NEAREST'
dt.layers_vgroup_select_src = 'ALL'
dt.layers_vgroup_select_dst = 'NAME'
for o in bpy.data.objects: o.select_set(False)
low.select_set(True); bpy.context.view_layer.objects.active = low
bpy.ops.object.datalayout_transfer(modifier="weights")
bpy.ops.object.modifier_apply(modifier="weights")
bpy.ops.object.vertex_group_limit_total(limit=4)
bpy.ops.object.vertex_group_normalize_all(lock_active=False)
low.parent = arm
am = low.modifiers.new("Armature", 'ARMATURE'); am.object = arm

# --- The exported material: the baked colour and normal map (add_orm.py adds the rest).
nt.nodes.clear()
bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); outn = nt.nodes.new("ShaderNodeOutputMaterial")
nt.links.new(bsdf.outputs[0], outn.inputs[0])
ct = nt.nodes.new("ShaderNodeTexImage"); ct.image = bpy.data.images.load("%s.color.png" % os.path.abspath(stem))
nt.links.new(ct.outputs[0], bsdf.inputs['Base Color'])
ntex = nt.nodes.new("ShaderNodeTexImage"); ntex.image = bpy.data.images.load("%s.normal.png" % os.path.abspath(stem))
ntex.image.colorspace_settings.name = 'Non-Color'
nm = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(ntex.outputs[0], nm.inputs['Color'])
nt.links.new(nm.outputs[0], bsdf.inputs['Normal'])
bsdf.inputs['Metallic'].default_value = 0.0
bsdf.inputs['Roughness'].default_value = 1.0
mat.use_backface_culling = False

bpy.data.objects.remove(hero, do_unlink=True)
for o in bpy.data.objects: o.select_set(o in (arm, low))
arm.data.pose_position = 'POSE'
bpy.ops.export_scene.gltf(filepath=os.path.abspath(out), export_format='GLB', export_image_format='JPEG',
                          export_jpeg_quality=92, export_animations=True, export_animation_mode='ACTIONS',
                          export_skins=True, export_yup=True, export_draco_mesh_compression_enable=False,
                          use_selection=True)
print("bake_down: wrote %s (%d triangles, %d px) in %.0f s" % (out, n1, px, time.time() - t0))
