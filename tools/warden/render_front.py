"""Textured renders of a character in its rest pose (Eevee, soft studio light, plain grey ground):
for concept images (image-to-image from the body as the game has it) and before/after sheets.

Usage: blender -b -P render_front.py -- <out.png> <a.glb> [b.glb ...] [--views front,side,back,three]
           [--size 1024] [--hide-covered] [--zoom Head|top]
  Every glb is imported in its rest pose (armatures set to REST). With --hide-covered, faces of the
  first file (the body) whose vertices are all covered by a later piece (gear_fit.py's COLOR_0 blue /
  COLOR_1 bits are not read: just anything within 6 mm inside a later piece) are hidden.
  Several views are laid side by side in one image.
"""
import sys, math, os
import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
def opt(name, default=None):
    if name in argv:
        i = argv.index(name); v = argv[i + 1]; del argv[i:i + 2]; return v
    return default
views = opt("--views", "front").split(",")
size = int(opt("--size", "1024"))
zoom = opt("--zoom")
out, files = argv[0], argv[1:]

bpy.ops.wm.read_factory_settings(use_empty=True)
for f in files:
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(f))
for o in bpy.data.objects:
    if o.type == 'ARMATURE': o.data.pose_position = 'REST'
# glTF's metal factor defaults to 1: pieces without a metal map would render as black mirrors.
for m in bpy.data.materials:
    for n in (m.node_tree.nodes if m.node_tree else []):
        if n.type == 'BSDF_PRINCIPLED' and not n.inputs['Metallic'].is_linked:
            n.inputs['Metallic'].default_value = 0.0
    # COLOR_0/COLOR_1 carry data here (cover masks, cloth weights), not colour: the importer multiplies
    # them into the base colour - wire the image straight in instead.
    nodes = m.node_tree.nodes if m.node_tree else []
    for n in nodes:
        if n.type == 'BSDF_PRINCIPLED' and n.inputs['Base Color'].is_linked:
            mix = n.inputs['Base Color'].links[0].from_node
            if mix.type in ('MIX', 'MIX_RGB'):
                ins = [i for i in mix.inputs if i.is_linked]
                img = [i.links[0].from_socket for i in ins if i.links[0].from_node.type == 'TEX_IMAGE']
                if img: m.node_tree.links.new(img[0], n.inputs['Base Color'])
bpy.context.view_layer.update()

meshes = [o for o in bpy.data.objects if o.type == 'MESH']
pts = []
for o in meshes:
    dg = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = dg.to_mesh()
    pts += [o.matrix_world @ me.vertices[i].co for i in range(0, len(me.vertices), 7)]
    dg.to_mesh_clear()
lo = Vector([min(p[k] for p in pts) for k in range(3)]); hi = Vector([max(p[k] for p in pts) for k in range(3)])
centre, height = (lo + hi) / 2, hi.z - lo.z
if zoom == "top":   # the head, by the mesh alone (rigs whose bones sit in another space)
    centre = Vector((centre.x, centre.y, hi.z - 0.09 * height)); height = 0.22 * height
elif zoom:
    arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
    b = arm.data.bones[zoom]
    centre = arm.matrix_world @ ((b.head_local + b.tail_local) / 2); height = 0.45

sc = bpy.context.scene
sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
sc.render.resolution_x = int(size * 0.75); sc.render.resolution_y = size
sc.render.film_transparent = False
sc.view_settings.view_transform = 'Standard'
world = bpy.data.worlds.new("w"); sc.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.63, 0.65, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.55

def light(name, rot, energy, col=(1, 1, 1)):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy; l.color = col; l.angle = math.radians(12)
    o = bpy.data.objects.new(name, l); bpy.context.collection.objects.link(o)
    o.rotation_euler = [math.radians(a) for a in rot]
light("key", (55, 0, -35), 3.2, (1.0, 0.96, 0.9))
light("fill", (70, 0, 120), 1.0, (0.8, 0.86, 1.0))
light("rim", (60, 0, 180), 2.0)

cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); bpy.context.collection.objects.link(cam)
cam.data.type = 'ORTHO'; cam.data.ortho_scale = height * 1.08
sc.camera = cam
YAW = {"front": 0, "three": 35, "side": 90, "back": 180}
frames = []
for i, v in enumerate(views):
    a = math.radians(YAW[v])
    # glTF +Z (where Meshy characters face) is Blender -Y.
    d = Vector((math.sin(a), -math.cos(a), 0))
    cam.location = centre + d * 10
    cam.rotation_euler = (math.radians(90), 0, a)
    path = out if len(views) == 1 else out + ".%d.png" % i
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    frames.append(path)
if len(frames) > 1:
    # (Blender's Python has no PIL: stitched by the system Python.)
    import subprocess
    code = ("import sys; from PIL import Image; o = sys.argv[1]; ims = [Image.open(f) for f in sys.argv[2:]]; "
            "s = Image.new('RGB', (sum(i.width for i in ims), ims[0].height)); "
            "[s.paste(im, (sum(i.width for i in ims[:k]), 0)) for k, im in enumerate(ims)]; s.save(o)")
    subprocess.run(["python", "-c", code, os.path.abspath(out)] + [os.path.abspath(f) for f in frames], check=True)
    for f in frames: os.remove(f)
print("render_front: wrote", out)
