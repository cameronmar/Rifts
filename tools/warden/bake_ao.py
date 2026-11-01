"""Bakes ambient occlusion for a hero model into a PNG in its UV space.

Up close the engine's soft light shows no contact shadow: eye sockets, the
underside of the nose and chin, the collar and the armpits are as bright as
the cheeks, which is most of why a face reads flat. Here Cycles bakes AO
over the model in its rest pose, with the other files it is worn with as
occluders (the body under a shirt, the shirt round a neck). apply_ao.py
then darkens the model's colour texture with it.

Usage: blender -b -P bake_ao.py -- <target.glb> <out ao.png> [size=2048] [samples=48]
           [--occluder <other.glb>]... [--drop-head]
  --drop-head: drop the occluders' own head (vertices weighted to the Head
  joint) - for baking a head preset that replaces the body's head.
"""
import sys, time
import bpy

args = sys.argv[sys.argv.index("--") + 1:]
pos = [a for a in args if not a.startswith("--")]
target, out = pos[0], pos[1]
size = int(pos[2]) if len(pos) > 2 else 2048
samples = int(pos[3]) if len(pos) > 3 else 48
occluders = [args[i + 1] for i, a in enumerate(args) if a == "--occluder"]
drop_head = "--drop-head" in args

bpy.ops.wm.read_factory_settings(use_empty=True)


def import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    for o in new:
        if o.type == 'ARMATURE':
            o.animation_data_clear()
            o.data.pose_position = 'REST'
        if o.type == 'MESH':
            o.animation_data_clear()
    return [o for o in new if o.type == 'MESH']


def drop_head_of(mesh_obj):
    names = {g.index: g.name for g in mesh_obj.vertex_groups}
    me = mesh_obj.data
    doomed = set()
    for v in me.vertices:
        w = sum(g.weight for g in v.groups if names.get(g.group) in ("Head", "head_end", "headfront"))
        if w > 0.5: doomed.add(v.index)
    if not doomed: return
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True); bpy.context.view_layer.objects.active = mesh_obj
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='DESELECT'); bpy.ops.object.mode_set(mode='OBJECT')
    for i in doomed: me.vertices[i].select = True
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.delete(type='VERT'); bpy.ops.object.mode_set(mode='OBJECT')
    print("bake_ao: dropped %d head vertices of %s" % (len(doomed), mesh_obj.name))


targets = import_glb(target)
for p in occluders:
    for o in import_glb(p):
        if drop_head: drop_head_of(o)

scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = samples
scene.cycles.use_denoising = False
scene.render.bake.margin = 3
scene.render.bake.use_selected_to_active = False
if scene.world is None:
    scene.world = bpy.data.worlds.new("World")
scene.world.light_settings.distance = 0.35   # m: contact scale (sockets, collar, armpits), not the whole figure

img = bpy.data.images.new("ao", size, size, alpha=False)
img.generated_color = (1, 1, 1, 1)
bpy.ops.object.select_all(action='DESELECT')
for o in targets:
    # Every material (there is normally one) gets the bake image as its active node.
    if not o.data.materials:
        o.data.materials.append(bpy.data.materials.new("bake"))
    for slot in o.material_slots:
        mat = slot.material
        mat.use_nodes = True
        node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = img
        mat.node_tree.nodes.active = node
    o.select_set(True)
bpy.context.view_layer.objects.active = targets[0]
t0 = time.time()
bpy.ops.object.bake(type='AO', margin=3, use_clear=True)
img.filepath_raw = out
img.file_format = 'PNG'
img.save()
print("bake_ao: %s -> %s (%dx%d, %d samples, %.0f s, %d occluder files)" % (
    target.split("/")[-1], out.split("/")[-1], size, size, samples, time.time() - t0, len(occluders)))
