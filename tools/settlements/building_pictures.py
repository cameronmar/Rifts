# The settlement's building pictures, built and rendered by script:
#   blender -b -P tools/settlements/building_pictures.py -- [preview] [only=hall,farm] [out=dir]
# -> app/src/main/assets/ui/buildings/<key>.jpg   (1600 x 720)
#
# One picture for each building of the player's settlement (TownSystem.h's
# BuildingType, in order): hall, houses, farm, mine, blacksmith, trader,
# storehouse, healer, war_room, training_yard, collar_wall. BuildingScreen.kt
# shows the one for the plot the player is at, behind its panels.
#
# They are set up from the host's camp set (models/game/settlements), the same
# stand-ins the plots use in the world, with a few simple shapes added where
# the set has nothing (crop rows, the mine's adit, training dummies).
import bpy, bmesh, math, os, sys, random
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
MODELS = os.path.join(ROOT, "app", "src", "main", "assets", "models", "game", "settlements")
OUT = os.path.join(ROOT, "app", "src", "main", "assets", "ui", "buildings")
PREVIEW = "preview" in sys.argv
ONLY = None
for a in sys.argv:
    if a.startswith("only="): ONLY = a[5:].split(",")
    if a.startswith("out="): OUT = a[4:]
os.makedirs(OUT, exist_ok=True)
W, H = (1600, 720) if not PREVIEW else (640, 288)

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"; s.cycles.device = "CPU"
    s.cycles.samples = 64 if not PREVIEW else 12
    s.cycles.use_denoising = True
    s.render.resolution_x, s.render.resolution_y = W, H
    s.render.image_settings.file_format = "JPEG"; s.render.image_settings.quality = 88
    try: s.view_settings.view_transform = "Khronos PBR Neutral"
    except Exception: pass
    s.view_settings.exposure = 0.2
    w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    nt = w.node_tree; bg = nt.nodes["Background"]
    # The steppe's evening sky: warm at the horizon, deep blue overhead.
    tc = nt.nodes.new("ShaderNodeTexCoord"); sep = nt.nodes.new("ShaderNodeSeparateXYZ"); ramp = nt.nodes.new("ShaderNodeValToRGB")
    nt.links.new(tc.outputs["Generated"], sep.inputs[0]); nt.links.new(sep.outputs["Z"], ramp.inputs["Fac"])
    cr = ramp.color_ramp
    cr.elements[0].position = 0.5; cr.elements[0].color = (1.0, 0.66, 0.36, 1)
    cr.elements[1].position = 0.62; cr.elements[1].color = (0.20, 0.34, 0.66, 1)
    nt.links.new(ramp.outputs["Color"], bg.inputs[0]); bg.inputs[1].default_value = 0.9
    sun = bpy.data.lights.new("sun", "SUN"); sun.energy = 4.2; sun.color = (1.0, 0.86, 0.68); sun.angle = math.radians(3)
    so = bpy.data.objects.new("sun", sun); so.rotation_euler = (math.radians(58), 0, math.radians(-42)); s.collection.objects.link(so)
    cd = bpy.data.cameras.new("cam"); cd.lens = 38
    cam = bpy.data.objects.new("cam", cd); s.collection.objects.link(cam)
    cam.location = (0, -21, 4.4)
    t = bpy.data.objects.new("aim", None); t.location = (0, 1.5, 2.4); s.collection.objects.link(t)
    c = cam.constraints.new("TRACK_TO"); c.target = t; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
    s.camera = cam
    # The downs: grass, dry at this end of the year.
    bpy.ops.mesh.primitive_plane_add(size=400)
    g = bpy.context.active_object
    m = bpy.data.materials.new("grass"); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Roughness"].default_value = 0.95
    n = m.node_tree.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 2.5; n.inputs["Detail"].default_value = 8.0
    r = m.node_tree.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position = 0.35; r.color_ramp.elements[0].color = (0.10, 0.14, 0.035, 1)
    r.color_ramp.elements[1].position = 0.7; r.color_ramp.elements[1].color = (0.30, 0.27, 0.09, 1)
    m.node_tree.links.new(n.outputs["Fac"], r.inputs["Fac"]); m.node_tree.links.new(r.outputs["Color"], b.inputs["Base Color"])
    g.data.materials.append(m)
    return s

def mat(name, col, rough=0.8, metal=0.0, emit=None, strength=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1); b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1); b.inputs["Emission Strength"].default_value = strength
    return m

def box(c, size, material, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=c, rotation=rot)
    o = bpy.context.active_object; o.scale = size
    bpy.ops.object.transform_apply(scale=True)
    o.data.materials.append(material)
    return o

def cyl(c, r, h, material, verts=16, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=c, rotation=rot)
    o = bpy.context.active_object; o.data.materials.append(material)
    for p in o.data.polygons: p.use_smooth = True
    return o

def heap(c, r, n, material, lo=0.12, hi=0.3, tall=0.8):
    for i in range(n):
        a = random.random() * 6.283; d = r * math.sqrt(random.random())
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=random.uniform(lo, hi),
            location=(c[0] + d * math.cos(a), c[1] + d * math.sin(a), 0.1 + tall * (1 - d / r) * random.random()), rotation=(random.random() * 3, random.random() * 3, 0))
        bpy.context.active_object.data.materials.append(material)

# A piece of the camp set: `height` metres tall, standing on the ground at (x, y), turned `yaw` degrees.
def put(name, x, y, yaw, height):
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(MODELS, name + ".glb"))
    new = [o for o in bpy.context.scene.objects if o not in before]
    bpy.context.view_layer.update()
    pts = [o.matrix_world @ Vector(c) for o in new if o.type == "MESH" for c in o.bound_box]
    lo = min(p.z for p in pts); hi = max(p.z for p in pts)
    k = height / max(hi - lo, 1e-6)
    for o in new:
        if o.parent is None:
            o.scale = (o.scale[0] * k, o.scale[1] * k, o.scale[2] * k)
            o.rotation_mode = "XYZ"; o.rotation_euler = (o.rotation_euler[0], o.rotation_euler[1], math.radians(yaw))
            o.location = (x, y, -lo * k)

def fire(x, y):
    l = bpy.data.lights.new("fire", "POINT"); l.energy = 900; l.color = (1.0, 0.45, 0.12); l.shadow_soft_size = 0.3
    o = bpy.data.objects.new("fire", l); o.location = (x, y, 1.0); bpy.context.scene.collection.objects.link(o)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.22, location=(x, y, 0.5))
    f = bpy.context.active_object; f.scale = (1, 1, 1.7)
    f.data.materials.append(mat("flame", (0, 0, 0), emit=(1.0, 0.42, 0.06), strength=5.0))

def dummy(x, y, yaw):
    wood = mat("post", (0.2, 0.1, 0.05), 0.8); straw = mat("straw", (0.55, 0.42, 0.18), 0.9)
    cyl((x, y, 1.0), 0.07, 2.0, wood)
    box((x, y, 1.45), (1.3, 0.09, 0.09), wood, rot=(0, 0, math.radians(yaw)))
    cyl((x, y, 1.25), 0.3, 0.8, straw)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.24, location=(x, y, 1.95)); bpy.context.active_object.data.materials.append(straw)

# --- the pictures -----------------------------------------------------------------
def hall():
    put("war_tent", 0, 3, 0, 7.5)
    for sx in (-7.5, 7.5): put("war_totem", sx, -0.5, 0, 5.5)
    put("firepit", 0, -4.5, 0, 1.6); fire(0, -4.5)
    put("crates", -9.5, 3, 30, 1.6); put("sacks", 9.5, 2.5, -20, 1.0); put("tally_table", 4.5, -3, 15, 1.4)

def houses():
    put("yurt", -6.5, 3, 20, 4.2); put("yurt", 1.5, 5.5, -10, 4.0); put("yurt", 7.5, 0.5, 40, 3.8)
    put("hide_rack", -1.5, -1.5, 10, 2.4); put("firepit", 2.5, -3.5, 0, 1.4); fire(2.5, -3.5)
    put("sacks", -8.5, -2.5, 0, 1.0); put("crates", 10.5, -3, 20, 1.3)

def farm():
    green = mat("crop", (0.16, 0.30, 0.05), 0.9); gold = mat("wheat", (0.62, 0.46, 0.12), 0.9); soil = mat("soil", (0.08, 0.05, 0.03), 1.0)
    for i in range(7):                                   # rows of crop on turned earth, running away from us
        x = -11 + i * 1.5
        box((x, 3, 0.04), (1.0, 16, 0.1), soil)
        for k in range(26):
            box((x + random.uniform(-0.2, 0.2), -4.5 + k * 0.6, 0.45), (0.5, 0.35, random.uniform(0.6, 0.9)), gold if i > 3 else green, rot=(0, 0, random.random()))
    put("supply_cart", 5.5, 0, 25, 2.3); put("sacks", 3, -3, 0, 1.0); put("sacks", 8.5, -2.5, 60, 1.0); put("hide_tent", 8, 5.5, -20, 3.2)
    for i in range(5): put("pen_fence", -9 + i * 3.4, -6, 0, 1.2)

def mine():
    rock = mat("rock", (0.11, 0.10, 0.09), 0.95); wood = mat("timber", (0.2, 0.1, 0.05), 0.8); dark = mat("adit", (0.003, 0.003, 0.003), 1.0)
    ore = mat("ore", (0.22, 0.11, 0.06), 0.85, 0.3); coal = mat("coal", (0.01, 0.01, 0.012), 0.5)
    random.seed(5)
    for i in range(60):                                  # the spur of the downs the adit goes into
        a = random.random() * 6.283; d = 6.5 * math.sqrt(random.random())
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=random.uniform(1.4, 3.2), location=(-1 + d * math.cos(a), 8 + d * math.sin(a) * 0.6, random.uniform(0, 2.5)))
        o = bpy.context.active_object; o.scale = (1, 1, 0.8); o.data.materials.append(rock)
    box((-1, 3.2, 1.4), (2.6, 3.0, 2.8), dark)           # the way in
    for sx in (-2.5, 0.5): box((sx, 1.6, 1.6), (0.35, 0.35, 3.2), wood)
    box((-1, 1.6, 3.3), (3.9, 0.4, 0.4), wood)
    for k in range(7): box((-1, 0.6 - k * 0.9, 0.06), (1.9, 0.18, 0.12), wood)     # sleepers down to the tip
    for sx in (-1.75, -0.25): box((sx, -2.2, 0.16), (0.1, 6.2, 0.1), mat("rail", (0.2, 0.2, 0.22), 0.5, 1.0))
    put("supply_cart", -1, -3.5, 90, 2.0)
    heap((5.5, -1.5), 2.2, 70, ore); heap((-7.5, -2), 2.0, 60, coal)
    put("crates", 8.5, 2.5, 20, 1.6); put("crates", 6.5, 3.5, -30, 1.4); put("watchtower", 10.5, 6, 0, 7.5)

def blacksmith():
    iron = mat("iron", (0.07, 0.07, 0.08), 0.45, 0.8); wood = mat("stump", (0.2, 0.1, 0.05), 0.8)
    put("hide_tent", -1, 4.5, 0, 4.8)
    put("firepit", 3.5, -1, 0, 1.8); fire(3.5, -1)
    cyl((-1.5, -2, 0.4), 0.45, 0.8, wood)                # the anvil on its stump
    box((-1.5, -2, 1.0), (1.2, 0.4, 0.3), iron); box((-1.5, -2, 0.85), (0.5, 0.3, 0.2), iron)
    cyl((-2.4, -2, 1.05), 0.14, 0.7, iron, rot=(0, math.radians(90), 0))
    put("crates", -7, 1, 20, 1.6); put("hide_rack", 7.5, 3, -20, 2.4); put("sacks", -5, -3.5, 0, 1.0)
    for i in range(5): box((6.5 + (i % 2) * 0.1, -3.5, 0.09 + i * 0.17), (1.1, 0.3, 0.16), mat("bar%d" % i, (0.5, 0.52, 0.56), 0.3, 1.0), rot=(0, 0, 0.3 * (i % 2)))

def trader():
    put("hide_tent", -3.5, 5, 10, 4.4)
    put("tally_table", 0, -1, 0, 1.5); put("supply_cart", 6, 2, -25, 2.3)
    put("crates", -6.5, -1, 20, 1.6); put("crates", -8, 1.5, -10, 1.3); put("sacks", 3.5, -3, 0, 1.0); put("sacks", -3.5, -3.5, 40, 1.0); put("hide_rack", 9.5, -2, 30, 2.2)

def storehouse():
    put("hide_tent", -3, 5, 10, 5.2); put("hide_tent", 4, 6, -15, 4.4)
    for x, y, yaw, h in ((-7, 0, 20, 1.8), (-5.2, -2.2, -15, 1.4), (-8.6, -2.6, 50, 1.3), (7, 0.5, -20, 1.8), (8.8, -1.8, 10, 1.4)): put("crates", x, y, yaw, h)
    for x, y in ((4.5, -3), (2.8, -3.8), (-2.5, -3.5), (6.2, -4)): put("sacks", x, y, random.uniform(0, 90), 1.0)

def healer():
    put("hide_tent", 0, 4, 0, 5.0)
    put("hide_rack", 6, 0.5, -25, 2.4); put("firepit", -4.5, -2, 0, 1.5); fire(-4.5, -2)
    put("sacks", 3, -3, 0, 1.0); put("crates", -8, 2, 15, 1.3)
    herb = mat("herb", (0.10, 0.32, 0.10), 0.9)
    for i in range(14): box((7 + (i % 7) * 0.5, -3.5 - (i // 7) * 0.7, 0.2), (0.3, 0.3, 0.4), herb, rot=(0, 0, random.random()))

def war_room():
    put("war_tent", 0, 4.5, 0, 6.5)
    put("tally_table", 0, -2.5, 0, 1.5); put("war_totem", 6.5, 0, 0, 5.5); put("war_totem", -6.5, 0, 0, 5.5)
    put("levy_post", -10, 4, 20, 3.2); put("hide_rack", 10, 3, -20, 2.4)

def training_yard():
    for k in range(12):                                  # the ring of fence
        a = k * math.pi / 6
        if 1 <= k <= 2: continue                          # the way in, toward us
        put("pen_fence", 7.5 * math.sin(a), 1.5 - 5.5 * math.cos(a), math.degrees(a), 1.3)
    dummy(-3, 2, 20); dummy(0.5, 3.5, -10); dummy(3.5, 1, 35)
    put("hide_rack", -9.5, 0, 25, 2.4); put("crates", 9.5, -1, -15, 1.4)
    box((0, 1.5, 0.02), (11, 8, 0.05), mat("sand", (0.36, 0.28, 0.16), 1.0))

def collar_wall():
    for i in range(7):
        if i == 3: continue
        put("palisade", -18 + i * 6, 5, 0, 3.6)
    put("palisade_gate", 0, 5, 0, 6.2); put("watchtower", -12.5, 2, 0, 8.0); put("watchtower", 12.5, 2, 0, 8.0)
    put("crates", -5.5, -2, 20, 1.4); put("sacks", 5, -2.5, 0, 1.0); put("firepit", 0, -3.5, 0, 1.4); fire(0, -3.5)

PICTURES = [("hall", hall), ("houses", houses), ("farm", farm), ("mine", mine), ("blacksmith", blacksmith), ("trader", trader),
            ("storehouse", storehouse), ("healer", healer), ("war_room", war_room), ("training_yard", training_yard), ("collar_wall", collar_wall)]
for key, build in PICTURES:
    if ONLY and key not in ONLY: continue
    reset(); random.seed(3)
    build()
    bpy.context.scene.render.filepath = os.path.join(OUT, key + ".jpg")
    bpy.ops.render.render(write_still=True)
    print("WROTE", key)
