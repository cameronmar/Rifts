"""The mage's staff (WeaponKind::MAGE_STAFF, for casting only): staff.glb's oak pole, its top iron cap
swapped for a gold collar and four prongs round a crystal. Same grip and length along +Y as staff.glb,
so the caster's clips fit it; the crystal's point is the tip that spells are aimed with.

The engine takes one texture a model, so the wood, gold and crystal share an atlas: the
pole's wood on the left half, a strip of gold and one of crystal on the right.

Usage: blender -b -P tools/props/mage_staff.py
Writes assets/models/game/mage_staff.glb, mage_staff_back.glb (as it hangs on the back) and assets/icons/items/mage_staff.png.
"""
import bpy, bmesh, math, os
from mathutils import Vector

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
GAME = os.path.join(ROOT, 'app', 'src', 'main', 'assets', 'models', 'game')
ICON = os.path.join(ROOT, 'app', 'src', 'main', 'assets', 'icons', 'items', 'mage_staff.png')

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(GAME, 'staff.glb'))
pole = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
bpy.context.view_layer.objects.active = pole
pole.select_set(True)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
TOP = max(v.co.z for v in pole.data.vertices)            # Blender's Z is the engine's +Y

# --- The atlas: the pole | gold above, crystal below. ---
W, H = 512, 512
px = [0.0] * (W * H * 4)
for y in range(H):
    for x in range(W):
        o = (y * W + x) * 4
        if x < W // 2:
            # Dark wood, the grain along the pole. (Not staff.glb's picture: its wood is a thin band on a
            # pale ground and its UVs reach past it, so the Oak Staff's pole is drawn mostly white.)
            g = 0.5 + 0.22 * math.sin(y * 0.55 + 2.2 * math.sin(x * 0.030)) + 0.14 * math.sin(y * 1.7 + x * 0.06)
            px[o:o + 4] = [0.20 + 0.16 * g, 0.115 + 0.10 * g, 0.06 + 0.055 * g, 1.0]
            continue
        u, v = (x - W / 2) / (W / 2), (y % (H // 2)) / (H / 2)
        if y >= H // 2:                                  # gold, dark at the foot
            k = 0.45 + 0.55 * v + 0.06 * math.sin(u * 40.0)
            px[o:o + 4] = [0.86 * k, 0.62 * k, 0.24 * k, 1.0]
        else:                                            # crystal, deep blue to near white at the point
            k = min(1.0, max(0.0, v))
            px[o:o + 4] = [0.10 + 0.75 * k * k, 0.35 + 0.60 * k, 0.85 + 0.15 * k, 1.0]
atlas = bpy.data.images.new('mage_staff', W, H)
atlas.pixels = px
atlas.pack()

mat = bpy.data.materials.new('mage_staff')
mat.use_nodes = True
nt = mat.node_tree
bsdf = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
bsdf.inputs['Roughness'].default_value = 0.5
tex = nt.nodes.new('ShaderNodeTexImage'); tex.image = atlas
nt.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])

uv = pole.data.uv_layers.active.data
for d in uv: d.uv = (min(max(d.uv[0], 0.0), 1.0) * 0.49 + 0.004, d.uv[1])
pole.data.materials.clear()
pole.data.materials.append(mat)
pole.data.materials[0] = mat


def piece(name, rings, sides, part, at=(0, 0), tilt=None, smooth=False):
    """A turned shape: rings of (radius, z) about `at`; part 0 gold, 1 crystal (the strip's v runs up it)."""
    bm = bmesh.new()
    layer = bm.loops.layers.uv.new('UVMap')
    z0, z1 = rings[0][1], rings[-1][1]
    made = []
    for r, z in rings:
        made.append([bm.verts.new((r * math.cos(2 * math.pi * k / sides), r * math.sin(2 * math.pi * k / sides), z)) for k in range(sides)])
    faces = []
    for a, b in zip(made[:-1], made[1:]):
        for k in range(sides):
            faces.append(bm.faces.new((a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k])))
    faces.append(bm.faces.new(list(reversed(made[0]))))
    faces.append(bm.faces.new(made[-1]))
    for f in faces:
        f.smooth = smooth
        # Crystal facets a shade apart, so it reads as cut.
        shade = 0.08 * (f.index % 3) if part else 0.0
        for l in f.loops:
            v = (l.vert.co.z - z0) / max(1e-6, z1 - z0)
            v = min(0.97, max(0.03, v * 0.85 + 0.05 + shade))
            l[layer].uv = (0.75, v * 0.5 + (0.0 if part else 0.5))
    me = bpy.data.meshes.new(name)
    bm.normal_update()
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


base = TOP - 0.06
parts = [piece('collar', [(0.018, base), (0.027, base + 0.012), (0.024, base + 0.03), (0.031, base + 0.055), (0.026, base + 0.075)], 16, 0, smooth=True)]
# The crystal: long, six-sided, held clear of the collar.
parts.append(piece('crystal', [(0.004, base + 0.07), (0.034, base + 0.125), (0.037, base + 0.165), (0.001, base + 0.27)], 6, 1))
# Four prongs curving up round it: each a run of short tapering links.
for k in range(4):
    a = math.pi / 4 + k * math.pi / 2
    path = [(0.022, 0.055), (0.050, 0.085), (0.062, 0.125), (0.056, 0.165), (0.043, 0.195)]
    bm = bmesh.new()
    layer = bm.loops.layers.uv.new('UVMap')
    rows = []
    for i, (r, z) in enumerate(path):
        w = 0.0085 * (1.0 - i / len(path)) + 0.0015
        c = Vector((math.cos(a) * r, math.sin(a) * r, base + z))
        out = Vector((math.cos(a), math.sin(a), 0.0)); side = Vector((-math.sin(a), math.cos(a), 0.0))
        rows.append([bm.verts.new(c + out * w * x + side * w * y) for x, y in ((1, 1), (1, -1), (-1, -1), (-1, 1))])
    fs = []
    for p, q in zip(rows[:-1], rows[1:]):
        for j in range(4): fs.append(bm.faces.new((p[j], p[(j + 1) % 4], q[(j + 1) % 4], q[j])))
    fs.append(bm.faces.new(rows[-1])); fs.append(bm.faces.new(list(reversed(rows[0]))))
    bmesh.ops.recalc_face_normals(bm, faces=fs)
    for f in fs:
        for l in f.loops: l[layer].uv = (0.75, 0.55 + 0.4 * (l.vert.co.z - base) / 0.2)
    me = bpy.data.meshes.new('prong'); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new('prong', me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(mat)
    parts.append(o)

bpy.ops.object.select_all(action='DESELECT')
names = pole.data.uv_layers.active.name
for o in parts:
    o.data.uv_layers[0].name = names                     # one UV layer once joined
    o.select_set(True)
pole.select_set(True)
bpy.context.view_layer.objects.active = pole
bpy.ops.object.join()
pole.name = 'mage_staff'
lo = [min(v.co[i] for v in pole.data.vertices) for i in range(3)]
hi = [max(v.co[i] for v in pole.data.vertices) for i in range(3)]
print('MAGE_STAFF verts', len(pole.data.vertices), 'z', round(lo[2], 3), round(hi[2], 3), 'uv layers', len(pole.data.uv_layers), 'materials', len({s.material.name for s in pole.material_slots}))
bpy.ops.export_scene.gltf(filepath=os.path.join(GAME, 'mage_staff.glb'), export_format='GLB', use_selection=True,
                          export_yup=True, export_image_format='JPEG')

# --- On the back: the same staff end for end, in the same space. The body's StaffBack socket hangs a
# staff head down, which an even pole doesn't show; this one's crystal belongs up by the shoulder.
back = pole.copy(); back.data = pole.data.copy()
scene_col = bpy.context.scene.collection; scene_col.objects.link(back)
for v in back.data.vertices:                             # half a turn about Blender's Y, through its middle
    v.co.x, v.co.z = -v.co.x, (lo[2] + hi[2]) - v.co.z
back.data.update()
bpy.ops.object.select_all(action='DESELECT')
back.select_set(True)
bpy.context.view_layer.objects.active = back
bpy.ops.export_scene.gltf(filepath=os.path.join(GAME, 'mage_staff_back.glb'), export_format='GLB', use_selection=True,
                          export_yup=True, export_image_format='JPEG')
bpy.data.objects.remove(back)

# --- The icon: the head, close, on the diagonal. ---
scene = bpy.context.scene
scene.render.engine = next(e for e in ('BLENDER_EEVEE_NEXT', 'BLENDER_EEVEE', 'CYCLES')
                           if e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items.keys() or e == 'CYCLES')
scene.render.resolution_x = scene.render.resolution_y = 128
scene.render.film_transparent = False
scene.view_settings.view_transform = 'Standard'
world = bpy.data.worlds.new('w'); scene.world = world; world.use_nodes = True
bg = world.node_tree.nodes['Background']
bg.inputs[0].default_value = (0.035, 0.04, 0.055, 1); bg.inputs[1].default_value = 1.0
for loc, e in (((1.5, -2.0, 3.0), 120), ((-2.0, -1.5, 1.5), 60)):
    l = bpy.data.lights.new('l', 'AREA'); l.energy = e; l.size = 1.5
    ob = bpy.data.objects.new('l', l); ob.location = loc
    ob.rotation_euler = (Vector((0, 0, TOP)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scene.collection.objects.link(ob)
cam = bpy.data.cameras.new('c'); cam.type = 'ORTHO'; cam.ortho_scale = 0.46
co = bpy.data.objects.new('c', cam); co.location = (0, -3, TOP + 0.04)
co.rotation_euler = (math.radians(90), math.radians(-45), 0)
scene.collection.objects.link(co); scene.camera = co
scene.render.image_settings.file_format = 'PNG'
scene.render.image_settings.color_mode = 'RGB'
scene.render.filepath = ICON
bpy.ops.render.render(write_still=True)
print('icon written')
