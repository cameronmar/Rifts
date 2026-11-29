"""The plain-shaped weapons, built here rather than bought from Meshy: the
buckler (a domed steel disc), the chakram (a flat steel ring) and the
quarterstaff (an oak pole with iron caps). Each takes its look from its cut-out
on the concept sheet (3D Assets/Weapons/concepts/crops/), projected flat onto
the shape, and is written in the weapon conventions:
  buckler   grip at the origin behind the boss, up +Y, face +Z (shield_convention.py)
  chakram   held at its rim (the grip at the origin), the ring's centre along +Y, flat in the YZ plane
  staff     grip at the origin a third of the way along, +Y along the pole

Usage: blender -b -P tools/warden/simple_props.py -- <crops dir> <out dir>
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:]
crops, out = argv[0], argv[1]


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, image_path, rough=0.5, metal=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes['Principled BSDF']
    tex = m.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image = bpy.data.images.load(image_path)
    m.node_tree.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    return m


def planar_uv(obj, axis_u, axis_v, centre, half):
    """UVs from a flat projection: (u, v) = point on the axes, centre at 0.5."""
    me = obj.data
    uv = me.uv_layers.new(name='UVMap')
    for loop in me.loops:
        p = me.vertices[loop.vertex_index].co
        d = p - centre
        uv.data[loop.index].uv = (0.5 + d.dot(axis_u) / (2 * half), 0.5 + d.dot(axis_v) / (2 * half))


def export(obj, path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True,
                              export_image_format='JPEG', export_normals=True, export_apply=True)
    print('wrote', path)


def lathe(profile, segments=48):
    """A surface of revolution about +Z from (radius, z) points."""
    bm = bmesh.new()
    rings = []
    for r, z in profile:
        ring = [bm.verts.new((r * math.cos(a), r * math.sin(a), z))
                for a in (2 * math.pi * k / segments for k in range(segments))]
        rings.append(ring)
    for a, b in zip(rings[:-1], rings[1:]):
        for k in range(segments):
            k2 = (k + 1) % segments
            bm.faces.new((a[k], a[k2], b[k2], b[k]))
    me = bpy.data.meshes.new('lathe')
    bm.to_mesh(me)
    obj = bpy.data.objects.new('obj', me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


# --- Buckler: 32 cm, a domed boss; the face looks along +Z (glTF), Blender -Y... built in Blender's Z-up and turned on export.
reset()
R = 0.16
prof = [(0.0, 0.075), (0.03, 0.074), (0.055, 0.066), (0.07, 0.05), (0.075, 0.035), (0.09, 0.03), (0.14, 0.022),
        (R, 0.016), (R + 0.004, 0.008), (R, 0.0), (0.14, 0.004), (0.08, 0.006), (0.0, 0.006)]
b = lathe(prof)
# Blender Z-up: the face along +Z here becomes glTF +Y; turn it so the face is glTF +Z (Blender -Y) and up is glTF +Y (Blender +Z).
b.rotation_euler = (math.radians(-90), 0, 0)
bpy.context.view_layer.update()
bpy.context.view_layer.objects.active = b
bpy.ops.object.transform_apply(rotation=True)
planar_uv(b, Vector((1, 0, 0)), Vector((0, 0, 1)), Vector((0, 0, 0)), R * 1.16)
b.data.materials.append(material('buckler', os.path.join(crops, 'buckler.png'), rough=0.35, metal=0.0))
b.location = (0, 0.035, 0)   # the grip a little behind the board
bpy.ops.object.shade_smooth()
export(b, os.path.join(out, 'buckler.glb'))

# --- Chakram: 30 cm ring, a 2.5 cm band, sharpened outer edge; the grip on the rim.
reset()
Ro, Ri = 0.15, 0.125
prof = [(Ri, 0.004), (Ri + 0.006, 0.006), (Ro - 0.006, 0.005), (Ro, 0.0), (Ro - 0.006, -0.005), (Ri + 0.006, -0.006),
        (Ri, -0.004), (Ri, 0.004)]
c = lathe(prof, 64)
planar_uv(c, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 0)), Ro * 1.1)
for d in c.data.uv_layers.active.data:        # onto the picture's band of metal (0.33-0.415 from its middle)
    x, y = d.uv[0] - 0.5, d.uv[1] - 0.5
    q = math.hypot(x, y)
    to = 0.33 + (q * 2.2 * Ro - Ri) / (Ro - Ri) * 0.085
    d.uv = (0.498 + x / q * to, 0.502 + y / q * to)
c.data.materials.append(material('chakram', os.path.join(crops, 'chakram.png'), rough=0.3, metal=0.0))
# Flat in Blender's XY -> glTF XZ; hold it at the rim: the ring's plane holds +Y (glTF) and the blade-like edge.
c.rotation_euler = (0, math.radians(90), 0)
bpy.context.view_layer.update()
bpy.context.view_layer.objects.active = c
bpy.ops.object.transform_apply(rotation=True)
c.location = (0, 0, Ri + 0.012)   # the grip on the near rim; the centre up along +Y (glTF)
bpy.ops.object.transform_apply(location=True)
c.rotation_euler = (math.radians(90), 0, 0)
export(c, os.path.join(out, 'chakram.glb'))

# --- Staff: 1.85 m, 3.2 cm oak, iron caps; the grip a third of the way up.
reset()
L, r = 1.85, 0.016
prof = [(0.0, 0.0), (r + 0.002, 0.0), (r + 0.002, 0.05), (r, 0.052), (r, L - 0.052), (r + 0.002, L - 0.05),
        (r + 0.002, L), (0.0, L)]
s = lathe(prof, 16)
me = s.data
uv = me.uv_layers.new(name='UVMap')
for loop in me.loops:
    p = me.vertices[loop.vertex_index].co
    # The pole is a thin band across its picture: past its edges is the photo's pale ground.
    uv.data[loop.index].uv = (0.074 + 0.852 * p.z / L, 0.4995 + 0.01 * math.atan2(p.y, p.x) / math.pi)
s.data.materials.append(material('staff', os.path.join(crops, 'staff.png'), rough=0.7))
s.location = (0, 0, -L * 0.35)
bpy.context.view_layer.update()
bpy.context.view_layer.objects.active = s
bpy.ops.object.transform_apply(location=True)
export(s, os.path.join(out, 'staff.glb'))

# --- Arrow: 76 cm, ash shaft, iron bodkin head, grey fletching; the nock at the origin, +Y (glTF) toward the head.
reset()
L = 0.76
prof = [(0.0, 0.0), (0.0045, 0.004), (0.0045, L - 0.06), (0.006, L - 0.06), (0.0055, L - 0.04), (0.0, L)]
a = lathe(prof, 8)
for k in range(3):   # three vanes near the nock
    bm = bmesh.new()
    ang = 2 * math.pi * k / 3
    dx, dy = math.cos(ang), math.sin(ang)
    v = [bm.verts.new((dx * 0.004, dy * 0.004, 0.02)), bm.verts.new((dx * 0.016, dy * 0.016, 0.04)),
         bm.verts.new((dx * 0.016, dy * 0.016, 0.13)), bm.verts.new((dx * 0.004, dy * 0.004, 0.14))]
    bm.faces.new(v)
    me = bpy.data.meshes.new('vane'); bm.to_mesh(me)
    o = bpy.data.objects.new('vane', me); bpy.context.scene.collection.objects.link(o)
bpy.ops.object.select_all(action='SELECT')
bpy.context.view_layer.objects.active = a
bpy.ops.object.join()
me = a.data
uv = me.uv_layers.new(name='UVMap')
for loop in me.loops:
    p = me.vertices[loop.vertex_index].co
    uv.data[loop.index].uv = (0.15 + 0.7 * min(1.0, p.z / L), 0.5)
a.data.materials.append(material('arrow', os.path.join(crops, 'spear.png'), rough=0.6))
a.rotation_euler = (math.radians(-90), 0, 0)   # Blender +Z -> glTF +Y stays: export_yup turns Z up into +Y
a.rotation_euler = (0, 0, 0)
export(a, os.path.join(out, 'arrow.glb'))
