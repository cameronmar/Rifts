# Item icons, rendered by script:
#   blender -b -P tools/ui/item_icons.py -- [only=name,name] [out=dir]
# -> app/src/main/assets/ui/icons/<name>.png   (256 x 256, transparent)
#
#   stone_common .. stone_legendary     the mana stones, a crystal per grade
#   bar_iron .. bar_mithril, coal       the ingots, and coal
#   sword, greatsword, ... scutum       a weapon or shield of each type, from the game's own models
#   helm, cuirass, bracers, greaves, boots   armour, from the Templar's plate
#   helm_crested, helm_horned           two more helms to choose from (helm is the great helm)
#   technique, properties               the forge's boxes: a hammer on a red-hot bar, and a star
#   smithing, luck                      the smith's own two: an anvil and a horseshoe
#   gold, components, people, time      the settlement's cost boxes
#   pickaxe                             the Mining skill's motif (tools/ui/rank_icons.py)
#
# Weapons are turned to lie along the picture's diagonal, tip up and to the
# right, seen flat-on. The few types with no model in the game yet (crossbow,
# pollaxe, the plain shield, the helm) are built here from simple shapes.
import bpy, bmesh, math, os, sys, random
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
MODELS = os.path.join(ROOT, "app", "src", "main", "assets", "models", "game")
OUT = os.path.join(ROOT, "app", "src", "main", "assets", "ui", "icons")
ONLY = None
for a in sys.argv:
    if a.startswith("only="): ONLY = a[5:].split(",")
    if a.startswith("out="): OUT = a[4:]
os.makedirs(OUT, exist_ok=True)
SIZE = 256

# --- the scene: reset for every icon ------------------------------------------------
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.device = "CPU"
    s.cycles.samples = 64
    s.cycles.use_denoising = True
    s.render.film_transparent = True
    s.render.resolution_x = s.render.resolution_y = SIZE
    s.render.image_settings.file_format = "PNG"
    s.render.image_settings.color_mode = "RGBA"
    try: s.view_settings.view_transform = "Khronos PBR Neutral"
    except Exception: pass
    w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.62, 0.68, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    cd = bpy.data.cameras.new("cam"); cd.type = "ORTHO"; cd.ortho_scale = 1.12
    cam = bpy.data.objects.new("cam", cd); s.collection.objects.link(cam)
    cam.location = (0, -5, 0); cam.rotation_euler = (math.radians(90), 0, 0)
    s.camera = cam
    def light(loc, energy, col, size):
        ld = bpy.data.lights.new("l", "AREA"); ld.energy = energy; ld.color = col; ld.size = size
        o = bpy.data.objects.new("l", ld); o.location = loc; s.collection.objects.link(o)
        c = o.constraints.new("TRACK_TO"); e = bpy.data.objects.new("aim", None); s.collection.objects.link(e)
        c.target = e; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
    light((-1.6, -2.4, 2.0), 260, (1.0, 0.93, 0.82), 2.0)     # key: warm, upper left
    light((2.2, -1.8, -0.4), 60, (0.7, 0.8, 1.0), 2.5)        # fill: cool, low right
    light((1.2, 2.2, 1.6), 240, (0.75, 0.85, 1.0), 1.5)       # rim, from behind
    return s

def meshes(): return [o for o in bpy.context.scene.objects if o.type == "MESH"]

def bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return lo, hi

def transform(objs, m):
    bpy.context.view_layer.update()       # locations set since the last update have to be in matrix_world first
    roots = set()
    for o in objs:
        while o.parent: o = o.parent
        roots.add(o)
    for o in roots: o.matrix_world = m @ o.matrix_world
    bpy.context.view_layer.update()

# Scale and centre what's in the scene to fill the picture.
def fit(objs, fill=0.94):
    bpy.context.view_layer.update()
    lo, hi = bounds(objs)
    c = (lo + hi) / 2
    size = max(hi.x - lo.x, hi.z - lo.z, 1e-6)
    transform(objs, Matrix.Scale(fill / size, 4) @ Matrix.Translation(-c))

# A weapon: its long axis along the diagonal, its thin axis toward the camera.
def lay_out(objs, mode):
    bpy.context.view_layer.update()
    lo, hi = bounds(objs)
    ext = hi - lo
    order = sorted(range(3), key=lambda i: -ext[i])       # long, middle, thin
    L, Mi, T = order
    unit = lambda i: Vector([1.0 if k == i else 0.0 for k in range(3)])
    # The tip is the end further from the model's origin (the grip sits at the hand).
    tip = 1.0 if abs(hi[L]) >= abs(lo[L]) else -1.0
    if mode == "upright" or ext[Mi] / max(ext[L], 1e-6) > 0.45:
        tl, tm = Vector((0, 0, 1)), Vector((1, 0, 0))
    else:
        tl, tm = Vector((1, 0, 1)).normalized(), Vector((-1, 0, 1)).normalized()
    # The face further from the origin (a shield's front, away from the arm) is turned to the camera.
    away = -1.0 if abs(hi[T]) >= abs(lo[T]) else 1.0
    src = Matrix((unit(L) * tip, unit(Mi), unit(T) * away)).transposed()      # columns: the model's axes
    dst = Matrix((tl, tm, tl.cross(tm))).transposed()
    if src.determinant() < 0: src = Matrix((unit(L) * tip, -unit(Mi), unit(T) * away)).transposed()
    rot = (dst @ src.inverted()).to_4x4()
    transform(objs, rot)
    # A little turn out of the flat, so it has some depth.
    transform(objs, Matrix.Rotation(math.radians(-14), 4, "Z") @ Matrix.Rotation(math.radians(8), 4, "X"))

def load(name, tint=None):
    bpy.ops.import_scene.gltf(filepath=os.path.join(MODELS, name + ".glb"))
    for o in list(bpy.context.scene.objects):
        if o.type == "ARMATURE": o.hide_render = True
        elif o.type == "MESH" and o.name.startswith("Icosphere"): bpy.data.objects.remove(o)   # the importer's bone shape
    # Fully metallic textures go black without a room to reflect: ease them back.
    for o in meshes():
        for m in o.data.materials:
            b = m.node_tree.nodes.get("Principled BSDF") if m and m.use_nodes else None
            if b and not b.inputs["Metallic"].is_linked: b.inputs["Metallic"].default_value = min(b.inputs["Metallic"].default_value, 0.55)
    if tint:
        m = mat("tint", *tint)
        for o in meshes(): o.data.materials.clear(); o.data.materials.append(m)
    return meshes()

def render(name):
    bpy.context.scene.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("WROTE", name)

# --- materials and shapes for the made-up ones ----------------------------------------
def mat(name, col, rough=0.5, metal=0.0, emit=None, strength=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = strength
    return m

def add(o, material, smooth=False, bevel=0.0):
    o.data.materials.append(material)
    for p in o.data.polygons: p.use_smooth = smooth
    if bevel:
        m = o.modifiers.new("b", "BEVEL"); m.width = bevel; m.segments = 3; m.limit_method = "ANGLE"
    return o

def box(c, size, material, bevel=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=c, rotation=rot)
    o = bpy.context.active_object; o.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return add(o, material, False, bevel)

def cyl(c, r, h, material, verts=32, rot=(0, 0, 0), r2=None):
    if r2 is None: bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=c, rotation=rot)
    else: bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r, radius2=r2, depth=h, location=c, rotation=rot)
    return add(bpy.context.active_object, material, True)

def prism(outline, depth, material, bevel=0.0):
    # outline: (x, z) points, counter-clockwise; extruded along y.
    bm = bmesh.new()
    front = [bm.verts.new((x, -depth / 2, z)) for x, z in outline]
    back = [bm.verts.new((x, depth / 2, z)) for x, z in outline]
    bm.faces.new(front); bm.faces.new(list(reversed(back)))
    n = len(outline)
    for i in range(n): bm.faces.new((front[i], back[i], back[(i + 1) % n], front[(i + 1) % n]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("prism"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("prism", me); bpy.context.scene.collection.objects.link(o)
    return add(o, material, False, bevel)

# A crystal: a six-sided shaft with a point at each end.
def crystal(c, r, length, material, tilt=(0, 0, 0), top=0.35, bottom=0.2, sides=6):
    bm = bmesh.new()
    rings = []
    for z, rr in ((-length / 2, 0.0), (-length / 2 + length * bottom, r), (length / 2 - length * top, r * 0.9), (length / 2, 0.0)):
        if rr == 0.0: rings.append([bm.verts.new((0, 0, z))])
        else: rings.append([bm.verts.new((rr * math.cos(2 * math.pi * k / sides), rr * math.sin(2 * math.pi * k / sides), z)) for k in range(sides)])
    for a, b in zip(rings, rings[1:]):
        for k in range(sides):
            if len(a) == 1: bm.faces.new((a[0], b[(k + 1) % sides], b[k]))
            elif len(b) == 1: bm.faces.new((a[k], a[(k + 1) % sides], b[0]))
            else: bm.faces.new((a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("crystal"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("crystal", me); bpy.context.scene.collection.objects.link(o)
    o.location = c; o.rotation_euler = tilt
    return add(o, material, False)

def gem(name, col, glow):
    return mat(name, col, 0.06, 0.0, emit=col, strength=glow)

STONES = {   # colour, glow, the crystals (centre, radius, length, tilt in degrees about y)
    "stone_common":    ((0.14, 0.28, 0.48), 0.04, [((0, 0, 0), 0.22, 0.80, 12)]),
    "stone_uncommon":  ((0.02, 0.40, 0.12), 0.08, [((0.05, 0, 0.02), 0.22, 0.90, 8), ((-0.24, 0.05, -0.2), 0.12, 0.45, -24)]),
    "stone_rare":      ((0.10, 0.04, 0.58), 0.16, [((0, 0, 0.04), 0.23, 0.98, 0), ((-0.27, 0.05, -0.16), 0.13, 0.55, -26), ((0.27, 0.05, -0.2), 0.12, 0.48, 28)]),
    "stone_legendary": ((0.85, 0.28, 0.02), 0.40, [((0, 0, 0.06), 0.24, 1.04, 0), ((-0.28, 0.04, -0.12), 0.14, 0.66, -24), ((0.28, 0.04, -0.14), 0.14, 0.62, 26),
                                                   ((-0.14, -0.14, -0.26), 0.10, 0.4, -50), ((0.15, -0.14, -0.28), 0.10, 0.38, 52)]),
}
BARS = {     # colour, roughness, glow
    "bar_iron":       ((0.20, 0.19, 0.19), 0.55, 0.0),
    "bar_steel":      ((0.56, 0.60, 0.66), 0.24, 0.0),
    "bar_orichalcum": ((0.95, 0.46, 0.16), 0.22, 0.12),
    "bar_titanium":   ((0.62, 0.60, 0.74), 0.22, 0.0),
    "bar_adamantium": ((0.03, 0.34, 0.26), 0.18, 0.05),
    "bar_mithril":    ((0.80, 0.92, 1.00), 0.10, 0.18),
}

def make_stone(name):
    col, glow, parts = STONES[name]
    m = gem(name, col, glow)
    for c, r, length, tilt in parts: crystal(c, r, length, m, tilt=(0, math.radians(tilt), math.radians(15)))
    transform(meshes(), Matrix.Rotation(math.radians(-10), 4, "X"))

def make_bar(name):
    col, rough, glow = BARS[name]
    m = mat(name, col, rough, 1.0, emit=col if glow else None, strength=glow)
    # Two bars, one across the other: the classic trapezoid ingot.
    shape = [(-0.5, 0.0), (0.5, 0.0), (0.4, 0.2), (-0.4, 0.2)]
    def bar(loc, yaw):
        bm = bmesh.new()
        lo = [bm.verts.new((x, y, 0.0)) for x, y in ((-0.5, -0.19), (0.5, -0.19), (0.5, 0.19), (-0.5, 0.19))]
        hi = [bm.verts.new((x, y, 0.19)) for x, y in ((-0.43, -0.13), (0.43, -0.13), (0.43, 0.13), (-0.43, 0.13))]
        bm.faces.new(list(reversed(lo))); bm.faces.new(hi)
        for i in range(4): bm.faces.new((lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        me = bpy.data.meshes.new("bar"); bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new("bar", me); bpy.context.scene.collection.objects.link(o)
        o.location = loc; o.rotation_euler = (0, 0, math.radians(yaw))
        return add(o, m, False, 0.012)
    bar((0, 0, 0), 0); bar((0.02, 0.41, 0), 3); bar((0.0, 0.2, 0.195), -6)
    transform(meshes(), Matrix.Rotation(math.radians(-38), 4, "X") @ Matrix.Rotation(math.radians(-38), 4, "Z"))

def make_coal():
    random.seed(4)
    m = mat("coal", (0.012, 0.012, 0.014), 0.35)
    for i in range(9):
        a = random.random() * 6.28; d = 0.3 * math.sqrt(random.random())
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=random.uniform(0.16, 0.26),
            location=(d * math.cos(a), d * math.sin(a) * 0.6, random.uniform(-0.08, 0.14)), rotation=(random.random() * 3, random.random() * 3, 0))
        o = bpy.context.active_object; o.scale = (random.uniform(0.8, 1.3), random.uniform(0.7, 1.1), random.uniform(0.6, 0.9))
        add(o, m, False)

def make_shield():
    wood = mat("wood", (0.16, 0.07, 0.035), 0.7); steel = mat("steel", (0.55, 0.57, 0.6), 0.3, 1.0); red = mat("red", (0.36, 0.03, 0.03), 0.6)
    outline = [(-0.4, 0.5), (0.4, 0.5), (0.4, 0.05), (0.3, -0.25), (0.0, -0.55), (-0.3, -0.25), (-0.4, 0.05)]
    prism([(x * 1.06, z * 1.05) for x, z in outline], 0.05, steel, 0.01)
    prism(outline, 0.07, red, 0.01).location.y = -0.012
    box((0, -0.05, 0.0), (0.09, 0.02, 0.98), steel, 0.004); box((0, -0.05, 0.2), (0.76, 0.02, 0.09), steel, 0.004)
    cyl((0, -0.07, 0.2), 0.11, 0.06, steel, rot=(math.radians(90), 0, 0))
    transform(meshes(), Matrix.Rotation(math.radians(-18), 4, "Z"))

def make_crossbow():
    wood = mat("wood", (0.2, 0.09, 0.04), 0.6); steel = mat("steel", (0.45, 0.47, 0.5), 0.3, 1.0); cord = mat("cord", (0.75, 0.68, 0.5), 0.8)
    box((0, 0, -0.05), (0.09, 0.1, 1.0), wood, 0.015)                               # the tiller
    box((0, 0, -0.5), (0.11, 0.12, 0.2), wood, 0.02)
    n = 14; pts = []
    for i in range(n + 1):                                                         # the prod, a bent steel bow
        t = -1 + 2 * i / n
        pts.append((t * 0.52, 0.36 - 0.2 * t * t))
    for a, b in zip(pts, pts[1:]):
        mid = ((a[0] + b[0]) / 2, 0, (a[1] + b[1]) / 2); ang = math.atan2(b[1] - a[1], b[0] - a[0])
        box(mid, (math.hypot(b[0] - a[0], b[1] - a[1]) * 1.1, 0.06, 0.035), steel, 0.004, rot=(0, -ang, 0))
    for s_ in (-1, 1):                                                              # the string, drawn back to the nut
        a, b = (s_ * 0.52, 0.16), (0.0, -0.12)
        mid = ((a[0] + b[0]) / 2, -0.03, (a[1] + b[1]) / 2); ang = math.atan2(b[1] - a[1], b[0] - a[0])
        box(mid, (math.hypot(b[0] - a[0], b[1] - a[1]), 0.012, 0.012), cord, rot=(0, -ang, 0))
    cyl((0, 0, 0.5), 0.07, 0.02, steel, rot=(math.radians(90), 0, 0))               # the stirrup
    box((0, -0.06, 0.16), (0.02, 0.02, 0.5), steel)                                 # the bolt
    transform(meshes(), Matrix.Rotation(math.radians(-45), 4, "Y"))
    transform(meshes(), Matrix.Rotation(math.radians(-14), 4, "Z"))

def make_pollaxe():
    wood = mat("wood", (0.2, 0.09, 0.04), 0.6); steel = mat("steel", (0.5, 0.52, 0.56), 0.28, 1.0)
    cyl((0, 0, -0.1), 0.022, 1.7, wood, verts=16)
    box((0, 0, 0.62), (0.07, 0.07, 0.3), steel, 0.01)
    prism([(0.03, 0.74), (0.3, 0.84), (0.34, 0.6), (0.3, 0.42), (0.03, 0.5)], 0.03, steel, 0.006)     # the axe blade
    box((-0.11, 0, 0.62), (0.16, 0.09, 0.11), steel, 0.012)                                        # the hammer
    cyl((0, 0, 0.92), 0.03, 0.34, steel, verts=12, r2=0.0)                                          # the spike
    transform(meshes(), Matrix.Rotation(math.radians(-45), 4, "Y"))
    transform(meshes(), Matrix.Rotation(math.radians(-14), 4, "Z") @ Matrix.Rotation(math.radians(8), 4, "X"))

# --- helms ------------------------------------------------------------------------------
def cut(target, cutter):
    m = target.modifiers.new("cut", "BOOLEAN"); m.operation = "DIFFERENCE"; m.object = cutter
    cutter.hide_render = True

def shell(radius, stretch, floor, material, thick=0.03):
    # An egg-shaped bowl, open below `floor`.
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=32, radius=radius)
    o = bpy.context.active_object; o.scale = (1.0, 1.1, stretch)
    bpy.ops.object.transform_apply(scale=True)
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < floor], context="VERTS")
    bm.to_mesh(o.data); bm.free()
    add(o, material, True)
    sd = o.modifiers.new("s", "SOLIDIFY"); sd.thickness = thick; sd.offset = 1.0
    return o

def dark_inside(radius, stretch, floor):
    return shell(radius * 0.93, stretch, floor, mat("inside", (0.004, 0.004, 0.005), 1.0), 0.005)

def horn(side, material):
    # A horn sweeping out and up from the temple: rings along an arc, narrowing to a point.
    rings = []; n = 14
    for i in range(n + 1):
        t = i / n; a = math.radians(-10 + 105 * t)
        cx = side * (0.40 + 0.34 * math.sin(a)); cz = 0.12 + 0.44 * (1 - math.cos(a)) + 0.1 * t
        r = 0.085 * (1 - t) ** 0.8 + 0.004
        tang = Vector((side * math.cos(a), 0, math.sin(a) + 0.1)).normalized()
        u = Vector((0, 1, 0)); v = tang.cross(u).normalized()
        rings.append([Vector((cx, 0, cz)) + r * (math.cos(2 * math.pi * k / 12) * u + math.sin(2 * math.pi * k / 12) * v) for k in range(12)])
    bm = bmesh.new()
    vs = [[bm.verts.new(q) for q in r] for r in rings]
    for a_, b_ in zip(vs, vs[1:]):
        for k in range(12): bm.faces.new((a_[k], a_[(k + 1) % 12], b_[(k + 1) % 12], b_[k]))
    bm.faces.new(vs[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("horn"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("horn", me); bpy.context.scene.collection.objects.link(o)
    return add(o, material, True)

def helm_metals():
    return (mat("steel", (0.46, 0.48, 0.52), 0.26, 1.0), mat("brass", (0.80, 0.52, 0.16), 0.28, 1.0))

def cutter_box(c, size):
    bpy.ops.mesh.primitive_cube_add(size=1, location=c)
    k = bpy.context.active_object; k.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return k

# The crested helm: a deep bowl closed round the face, a T-shaped opening, a red crest.
def make_helm():
    steel, brass = helm_metals()
    h = shell(0.42, 1.32, -0.5, steel)
    cut(h, cutter_box((0, -0.4, 0.0), (0.6, 0.5, 0.13)))                                    # the eyes
    cut(h, cutter_box((0, -0.4, -0.3), (0.15, 0.5, 0.62)))                                  # nose to chin
    dark_inside(0.42, 1.32, -0.48)
    box((0, -0.462, 0.2), (0.05, 0.03, 0.28), brass, 0.008)                                 # the brow ridge
    cyl((0, 0, -0.5), 0.40, 0.06, brass, verts=48).scale = (1.0, 1.1, 1.0)                  # the rim
    crest = prism([(-0.56, 0.36), (-0.5, 0.66), (-0.3, 0.9), (0.0, 1.0), (0.3, 0.96), (0.52, 0.8), (0.62, 0.52), (0.56, 0.3),
                   (0.42, 0.46), (0.22, 0.56), (0.0, 0.58), (-0.24, 0.52), (-0.42, 0.42)],
                  0.11, mat("crest", (0.55, 0.02, 0.02), 0.85), 0.02)
    crest.rotation_euler = (0, 0, math.radians(90))
    transform(meshes(), Matrix.Rotation(math.radians(-32), 4, "Z"))

# The great helm: a flat-topped bucket, eye slits, breaths, brass bands and a brow cross.
def make_helm_great():
    steel, brass = helm_metals()
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=0.40, radius2=0.36, depth=0.9, location=(0, 0, 0))
    h = add(bpy.context.active_object, steel, True); h.scale = (1.0, 1.12, 1.0)
    bpy.ops.object.transform_apply(scale=True)
    bv = h.modifiers.new("b", "BEVEL"); bv.width = 0.03; bv.segments = 3; bv.limit_method = "ANGLE"
    for sx in (-0.17, 0.17): cut(h, cutter_box((sx, -0.4, 0.1), (0.24, 0.3, 0.04)))         # the eye slits
    for i in range(3):                                                                      # the breaths
        for k in range(3):
            bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=0.017, depth=0.3, location=(0.1 + i * 0.07, -0.4, -0.12 - k * 0.07), rotation=(math.radians(90), 0, 0))
            cut(h, bpy.context.active_object)
    bpy.ops.mesh.primitive_cone_add(vertices=32, radius1=0.36, radius2=0.33, depth=0.8, location=(0, 0, 0))
    add(bpy.context.active_object, mat("inside", (0.004, 0.004, 0.005), 1.0), True).scale = (1.0, 1.12, 1.0)
    for z, r in ((-0.44, 0.415), (0.44, 0.372), (0.2, 0.386)):                              # bands at the rim, the crown and the brow
        cyl((0, 0, z), r, 0.045, brass, verts=48).scale = (1.0, 1.12, 1.0)
    box((0, -0.432, -0.02), (0.045, 0.03, 0.86), brass, 0.008)                              # the upright of the cross
    transform(meshes(), Matrix.Rotation(math.radians(-34), 4, "Z") @ Matrix.Rotation(math.radians(6), 4, "X"))

# The horned helm: a banded dome, a nasal, cheek plates and two horns.
def make_helm_horned():
    steel, brass = helm_metals()
    shell(0.42, 1.15, -0.02, steel)
    dark_inside(0.42, 1.15, -0.02)
    cyl((0, 0, 0.0), 0.44, 0.08, brass, verts=48).scale = (1.0, 1.1, 1.0)                   # the brow band
    for yaw in (0, 90):                                                                     # the bands over the dome
        bpy.ops.mesh.primitive_torus_add(major_radius=0.45, minor_radius=0.025, major_segments=48, minor_segments=8,
                                         rotation=(math.radians(90), 0, math.radians(yaw)))
        t = add(bpy.context.active_object, brass, True)
        bpy.ops.object.transform_apply(rotation=True)
        t.scale = (1.0, 1.1, 1.15)
        bpy.ops.object.transform_apply(scale=True)
        bm = bmesh.new(); bm.from_mesh(t.data)
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < 0.0], context="VERTS")
        bm.to_mesh(t.data); bm.free()
    cyl((0, 0, 0.5), 0.05, 0.1, brass, verts=16, r2=0.0)                                    # the knob on top
    box((0, -0.47, -0.2), (0.075, 0.03, 0.44), steel, 0.008)                                # the nasal
    horn_m = mat("horn", (0.62, 0.55, 0.42), 0.45)
    for s_ in (-1, 1):
        ck = prism([(-0.14, 0.0), (0.14, 0.0), (0.12, -0.34), (0.0, -0.46), (-0.14, -0.3)], 0.03, steel, 0.008)
        ck.matrix_world = Matrix.Translation((s_ * 0.41, -0.08, -0.04)) @ Matrix.Rotation(math.radians(90), 4, "Z")
        horn(s_, horn_m)
        cyl((s_ * 0.41, 0, 0.12), 0.1, 0.05, brass, verts=24, rot=(0, math.radians(90), 0))   # the horn's socket
    transform(meshes(), Matrix.Rotation(math.radians(-30), 4, "Z"))

# --- the forge's boxes --------------------------------------------------------------------
def hot_metal():
    # Cold at the ends, white-hot where the hammer lands.
    hot = bpy.data.materials.new("hot"); hot.use_nodes = True
    nt = hot.node_tree; b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord"); sep = nt.nodes.new("ShaderNodeSeparateXYZ"); ramp = nt.nodes.new("ShaderNodeValToRGB")
    nt.links.new(tc.outputs["Generated"], sep.inputs[0]); nt.links.new(sep.outputs["X"], ramp.inputs["Fac"])
    cr = ramp.color_ramp
    cr.elements[0].position = 0.0; cr.elements[0].color = (0.06, 0.01, 0.0, 1)
    cr.elements[1].position = 1.0; cr.elements[1].color = (0.5, 0.03, 0.0, 1)
    for pos, col in ((0.25, (0.9, 0.05, 0.0, 1)), (0.5, (1.0, 0.3, 0.02, 1)), (0.66, (1.0, 0.75, 0.3, 1)), (0.82, (1.0, 0.3, 0.02, 1))):
        e = cr.elements.new(pos); e.color = col
    nt.links.new(ramp.outputs["Color"], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = 1.1
    b.inputs["Base Color"].default_value = (0.02, 0.01, 0.01, 1)
    return hot

# Technique: a hammer coming down on a red-hot bar.
def make_technique():
    head = mat("head", (0.05, 0.055, 0.065), 0.5, 0.0); wood = mat("wood", (0.3, 0.14, 0.06), 0.6)
    box((0, 0, -0.3), (1.3, 0.2, 0.16), hot_metal(), 0.012)                                  # the bar
    HIT = Vector((0.2, 0, -0.22))
    d = Vector((0.62, 0, 0.78)).normalized()                                                # the handle runs up and to the right
    yaw = math.atan2(d.x, d.z)
    box(HIT + Vector((0, 0, 0.26)), (0.34, 0.3, 0.5), head, 0.03)
    box(HIT + Vector((0, 0, 0.01)), (0.36, 0.32, 0.05), mat("hface", (0.22, 0.23, 0.25), 0.4, 0.3), 0.01)
    cyl(HIT + Vector((0, 0, 0.3)) + d * 0.42, 0.05, 0.84, wood, verts=16, rot=(0, yaw, 0))
    spark = mat("spark", (0, 0, 0), emit=(1.0, 0.62, 0.12), strength=6.0)
    random.seed(8)
    for i in range(14):
        side = -1 if i % 2 else 1
        a = math.radians(random.uniform(10, 60)); r = random.uniform(0.3, 0.62)
        box(HIT + Vector((side * (0.2 + math.cos(a) * r), -0.16, math.sin(a) * r)), (random.uniform(0.08, 0.16), 0.02, 0.022), spark,
            rot=(0, -a if side > 0 else a, 0))
    transform(meshes(), Matrix.Rotation(math.radians(-16), 4, "Z") @ Matrix.Rotation(math.radians(-12), 4, "X"))

# Smithing: the anvil.
def make_smithing():
    iron = mat("iron", (0.13, 0.13, 0.15), 0.4, 0.7); face = mat("face", (0.5, 0.52, 0.56), 0.22, 1.0)
    box((0.08, 0, 0.2), (0.86, 0.3, 0.2), iron, 0.02)                                        # the body under the face
    box((0.08, 0, 0.31), (0.9, 0.32, 0.05), face, 0.01)                                      # the face
    cyl((-0.62, 0, 0.24), 0.13, 0.56, iron, verts=24, rot=(0, math.radians(-90), 0), r2=0.0)  # the horn
    prism([(-0.16, 0.1), (0.3, 0.1), (0.2, -0.12), (-0.06, -0.12)], 0.22, iron, 0.02)         # the waist
    box((0.07, 0, -0.2), (0.62, 0.36, 0.16), iron, 0.025)                                    # the foot
    transform(meshes(), Matrix.Rotation(math.radians(-24), 4, "Z") @ Matrix.Rotation(math.radians(-10), 4, "X"))

# Luck: a horseshoe, nailed up points-upward to hold the luck in.
def make_luck():
    gold = mat("gold", (0.95, 0.62, 0.12), 0.24, 1.0, emit=(1.0, 0.6, 0.1), strength=0.06)
    dark = mat("nail", (0.02, 0.02, 0.02), 0.8)
    bm = bmesh.new()
    rings = []; n = 40
    for k in range(n + 1):
        a = math.radians(42 - (264 * k / n))                                              # down one side, round the toe, up the other: open at the top
        w = 0.1 + 0.035 * math.sin(math.pi * k / n)                                         # wider at the toe
        c = Vector((0.36 * math.cos(a), 0, 0.42 * math.sin(a) + 0.06)); out = Vector((math.cos(a), 0, math.sin(a)))
        rings.append([bm.verts.new(c + out * w + Vector((0, -0.05, 0))), bm.verts.new(c + out * w + Vector((0, 0.05, 0))),
                      bm.verts.new(c - out * w + Vector((0, 0.05, 0))), bm.verts.new(c - out * w + Vector((0, -0.05, 0)))])
    for a_, b_ in zip(rings, rings[1:]):
        for k in range(4): bm.faces.new((a_[k], a_[(k + 1) % 4], b_[(k + 1) % 4], b_[k]))
    bm.faces.new(rings[0]); bm.faces.new(list(reversed(rings[-1])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("shoe"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("shoe", me); bpy.context.scene.collection.objects.link(o)
    add(o, gold, False, 0.012)
    for k in (5, 10, 15, 25, 30, 35):                                                       # the nail holes
        a = math.radians(42 - (264 * k / n))
        box((0.36 * math.cos(a), -0.055, 0.42 * math.sin(a) + 0.06), (0.045, 0.02, 0.045), dark, rot=(0, -a, 0))
    transform(meshes(), Matrix.Rotation(math.radians(-18), 4, "Z") @ Matrix.Rotation(math.radians(8), 4, "X"))

# Properties: a gold star, cut like a gem.
def make_properties():
    gold = mat("gold", (0.95, 0.62, 0.12), 0.2, 1.0, emit=(1.0, 0.6, 0.1), strength=0.08)
    bm = bmesh.new()
    ring = []
    for i in range(10):
        a = math.radians(90 + 36 * i); r = 0.5 if i % 2 == 0 else 0.21
        ring.append(bm.verts.new((r * math.cos(a), 0, r * math.sin(a))))
    front = bm.verts.new((0, -0.17, 0)); back = bm.verts.new((0, 0.17, 0))
    for i in range(10):
        bm.faces.new((front, ring[i], ring[(i + 1) % 10])); bm.faces.new((back, ring[(i + 1) % 10], ring[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("star"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("star", me); bpy.context.scene.collection.objects.link(o)
    add(o, gold, False)
    transform(meshes(), Matrix.Rotation(math.radians(-22), 4, "Z") @ Matrix.Rotation(math.radians(10), 4, "X"))

# --- the settlement's boxes ------------------------------------------------------------------
def make_gold():
    gold = mat("gold", (0.95, 0.62, 0.12), 0.22, 1.0, emit=(1.0, 0.6, 0.1), strength=0.05)
    random.seed(2)
    for cx, cy, n in ((-0.3, 0.0, 5), (0.28, 0.08, 8), (0.02, -0.34, 3)):
        for k in range(n):
            cyl((cx + random.uniform(-0.015, 0.015), cy + random.uniform(-0.015, 0.015), k * 0.075), 0.26, 0.06, gold, verts=32)
    transform(meshes(), Matrix.Rotation(math.radians(-22), 4, "X"))

def make_components():
    wood = mat("wood", (0.3, 0.16, 0.07), 0.7); iron = mat("iron", (0.1, 0.1, 0.11), 0.45, 0.8); steel = mat("steel", (0.5, 0.52, 0.56), 0.3, 1.0)
    box((0, 0, 0), (0.9, 0.7, 0.6), wood, 0.02)
    for z in (-0.2, 0.2): box((0, 0, z), (0.93, 0.73, 0.07), iron, 0.008)
    for sx in (-1, 1): box((sx * 0.4, 0, 0), (0.07, 0.74, 0.62), iron, 0.008)
    for i in range(3): cyl((-0.25 + i * 0.25, -0.05, 0.36), 0.11, 0.1, steel, verts=10, rot=(math.radians(90), 0, 0))     # cogs and fittings on top
    box((0.1, 0.18, 0.36), (0.6, 0.06, 0.06), steel, 0.01, rot=(0, 0, 0.3))
    transform(meshes(), Matrix.Rotation(math.radians(-20), 4, "X") @ Matrix.Rotation(math.radians(-32), 4, "Z"))

def make_people():
    for x, y, col, h in ((-0.34, 0.1, (0.45, 0.12, 0.08), 0.9), (0.34, 0.1, (0.12, 0.25, 0.45), 0.9), (0.0, -0.15, (0.6, 0.45, 0.2), 1.0)):
        m = mat("cloak%d" % int(x * 100), col, 0.7)
        cyl((x, y, 0.3 * h), 0.24 * h, 0.6 * h, m, verts=24, r2=0.1 * h)
        bpy.ops.mesh.primitive_uv_sphere_add(radius=0.15 * h, location=(x, y, 0.72 * h))
        add(bpy.context.active_object, mat("skin%d" % int(x * 100), (0.75, 0.55, 0.42), 0.6), True)
    transform(meshes(), Matrix.Rotation(math.radians(-12), 4, "X"))

def make_time():
    brass = mat("brass", (0.80, 0.52, 0.16), 0.28, 1.0); glass = mat("glass", (0.75, 0.85, 0.95), 0.05, 0.0); sand = mat("sand", (0.9, 0.7, 0.3), 0.8)
    for z in (-0.5, 0.5): cyl((0, 0, z), 0.34, 0.07, brass, verts=32)
    cyl((0, 0, 0.24), 0.26, 0.46, glass, verts=32, r2=0.03); cyl((0, 0, -0.24), 0.03, 0.46, glass, verts=32, r2=0.26)
    cyl((0, 0, -0.36), 0.2, 0.2, sand, verts=32, r2=0.02)
    for a in (0, 120, 240): cyl((0.3 * math.cos(math.radians(a)), 0.3 * math.sin(math.radians(a)), 0), 0.022, 1.0, brass, verts=10)
    transform(meshes(), Matrix.Rotation(math.radians(-10), 4, "X"))

# --- the list ---------------------------------------------------------------------------
# name: ("model", glb, mode) | ("pair", glb) | ("made", function)
ICONS = {
    "sword": ("model", "sword", "diag"), "greatsword": ("model", "greatsword", "diag"), "longsword": ("model", "longsword", "diag"),
    "katana": ("model", "katana", "diag"), "fighting_knife": ("model", "dagger", "diag"), "twin_blades": ("pair", "dagger"),
    "spear": ("model", "spear", "diag"), "shod_staff": ("model", "staff", "diag", ((0.24, 0.12, 0.05), 0.6)), "dane_axe": ("model", "dane_axe", "diag"),
    "bearded_axe": ("model", "bearded_axe", "diag"), "flanged_mace": ("model", "mace", "diag"), "great_hammer": ("model", "great_hammer", "diag"),
    "longbow": ("model", "longbow", "diag"), "chakram": ("model", "chakram", "upright", ((0.6, 0.62, 0.66), 0.25, 1.0)), "caestus": ("model", "fst_cestus_r", "upright"),
    "focus_gauntlets": ("model", "fst_focus_r", "upright"), "buckler": ("model", "buckler", "upright"), "scutum": ("model", "scutum", "upright"),
    "cuirass": ("armour", "templar_torso"), "bracers": ("armour", "templar_forearm_r"), "greaves": ("armour", "templar_legs"),
    "boots": ("armour", "templar_boots"),
    "shield": ("made", make_shield), "helm": ("made", make_helm_great), "helm_crested": ("made", make_helm), "helm_horned": ("made", make_helm_horned),
    "technique": ("made", make_technique), "properties": ("made", make_properties),
    "smithing": ("made", make_smithing), "luck": ("made", make_luck),
    "gold": ("made", make_gold), "components": ("made", make_components), "people": ("made", make_people), "time": ("made", make_time), "crossbow": ("made", make_crossbow), "pollaxe": ("made", make_pollaxe),
    "coal": ("made", make_coal),
    "pickaxe": ("model", "pickaxe", "diag"),
}
for n in STONES: ICONS[n] = ("made", lambda n=n: make_stone(n))
for n in BARS: ICONS[n] = ("made", lambda n=n: make_bar(n))

for name, spec in ICONS.items():
    if ONLY and name not in ONLY: continue
    reset()
    if spec[0] == "model":
        objs = load(spec[1], spec[3] if len(spec) > 3 else None); lay_out(objs, spec[2])
    elif spec[0] == "pair":
        a = load(spec[1]); lay_out(a, "diag")
        b = [o for o in load(spec[1]) if o not in a]; lay_out(b, "diag")
        transform(b, Matrix.Translation((0, 0.05, 0)) @ Matrix.Scale(-1, 4, (1, 0, 0)))
    elif spec[0] == "armour":
        objs = load(spec[1]); transform(objs, Matrix.Rotation(math.radians(-24), 4, "Z"))
    else:
        spec[1]()
    fit(meshes())
    render(name)
