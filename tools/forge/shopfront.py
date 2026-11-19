# The smithy's shopfront, built and rendered by script:
#   blender -b -P tools/forge/shopfront.py -- [preview]
# -> app/src/main/assets/ui/forge/shopfront.jpg
#
# The view from the door: the smelter in the left bay, the shop counter in
# the middle and the forge (hearth, anvil, quench barrel) in the right bay.
# SmithyScreen.kt lays its three tap zones over the picture's thirds.
#
# The materials, mesh helpers and the anvil come from smithy.py (everything
# above its "the room" section), so the two pictures match.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "smithy.py"), encoding="utf-8").read()
src = src[:src.index("# --- the room")]
exec(compile(src, "smithy.py", "exec"))

OUT = os.path.join(HERE, "..", "..", "app", "src", "main", "assets", "ui", "forge")
if PREVIEW: OUT = os.path.join(os.environ.get("PREVIEW_DIR", OUT), "")
os.makedirs(OUT, exist_ok=True)
random.seed(23)

# The anvil smithy.py built stands at the origin: move it into the forge bay.
FORGE_X, COUNTER_X, SMELT_X = 2.75, 0.0, -2.75
for o in list(scene.objects):
    if o.type == "MESH": o.location.x += FORGE_X - 0.55; o.location.y += 0.55

def heap(name, c, r, n, material, lo=0.02, hi=0.05, tall=0.25):
    for i in range(n):
        a = random.random() * 2 * math.pi; d = r * math.sqrt(random.random())
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=random.uniform(lo, hi),
            location=(c[0] + d * math.cos(a), c[1] + d * math.sin(a) * 0.8, c[2] + 0.03 + tall * (1 - d / r) * random.random()),
            rotation=(random.random() * 3, random.random() * 3, random.random() * 3))
        o = bpy.context.active_object; o.name = name
        o.scale = (random.uniform(0.7, 1.3), random.uniform(0.7, 1.3), random.uniform(0.6, 1.0))
        o.data.materials.append(material)

# --- the room -------------------------------------------------------------------
box("floor", (0, 0, -0.05), (11, 10, 0.1), M["floor"])
box("backwall", (0, 2.75, 2.2), (11, 0.3, 4.6), M["wall"])
box("leftwall", (-4.6, 0, 2.2), (0.3, 10, 4.6), M["wall"])
box("rightwall", (4.6, 0, 2.2), (0.3, 10, 4.6), M["wall"])
for y in (-1.6, 0.2, 2.0):
    box("beam", (0, y, 3.75), (9.4, 0.24, 0.26), M["beam"], 0.01)
# Timber posts and a lintel frame the three bays.
for x in (-1.4, 1.4):
    box("post", (x, 1.35, 1.85), (0.24, 0.24, 3.7), M["beam"], 0.015)
    for s in (-1, 1):
        box("brace", (x + s * 0.34, 1.35, 3.2), (0.12, 0.16, 0.9), M["beam"], 0.01, rot=(0, math.radians(s * 42), 0))
box("lintel", (0, 1.35, 3.55), (9.2, 0.26, 0.24), M["beam"], 0.015)

# --- the smelter (left bay) -----------------------------------------------------
SY = 1.95
box("smeltbase", (SMELT_X, SY, 0.5), (1.7, 1.3, 1.0), M["hearth"], 0.03)
stack = loft([rrect(-0.75, 0.75, 0.58, 1.0, 0.06), rrect(-0.6, 0.6, 0.5, 1.9, 0.06), rrect(-0.36, 0.36, 0.32, 3.1, 0.05),
              rrect(-0.33, 0.33, 0.3, 4.3, 0.05)], "stack", M["hood"])
stack.location = (SMELT_X, SY, 0)
for z in (1.25, 2.0, 2.75):
    w = 1.56 - (z - 1.0) * 0.42
    box("stackband", (SMELT_X, SY, z), (w, w * 0.8, 0.07), M["band"], 0.01)
# The mouth: a dark arch with the melt glowing inside it.
glow = plain("melt", (0, 0, 0), emit=(1.0, 0.34, 0.05), strength=6.0)
glow2 = plain("pour", (0, 0, 0), emit=(1.0, 0.42, 0.08), strength=4.0)
box("mouthdark", (SMELT_X, SY - 0.6, 1.42), (0.62, 0.2, 0.6), plain("mouthdark", (0.003, 0.002, 0.002), 1.0), 0.02)
cyl("moutharch", (SMELT_X, SY - 0.62, 1.7), 0.31, 0.2, plain("archdark", (0.003, 0.002, 0.002), 1.0), verts=32, rot=(math.radians(90), 0, 0))
box("melt", (SMELT_X, SY - 0.705, 1.34), (0.5, 0.02, 0.4), glow)
cyl("meltarch", (SMELT_X, SY - 0.725, 1.56), 0.25, 0.02, glow, verts=32, rot=(math.radians(90), 0, 0))
box("mouthsill", (SMELT_X, SY - 0.68, 1.08), (0.9, 0.2, 0.08), M["band"], 0.01)
# The tap: a channel from the base down to a row of ingot moulds.
box("tap", (SMELT_X + 0.1, SY - 0.9, 0.62), (0.1, 0.62, 0.05), M["band"], 0.005, rot=(math.radians(-24), 0, 0))
box("tapmetal", (SMELT_X + 0.1, SY - 0.9, 0.65), (0.05, 0.6, 0.02), glow2, rot=(math.radians(-24), 0, 0))
for i in range(4):
    x = SMELT_X - 0.35 + i * 0.3
    box("mould", (x, SY - 1.3, 0.06), (0.24, 0.42, 0.12), M["band"], 0.01)
    if i < 3: box("ingothot", (x, SY - 1.3, 0.115), (0.17, 0.34, 0.03), glow2 if i == 1 else plain("ingotwarm%d" % i, (0, 0, 0), emit=(1.0, 0.3, 0.05), strength=1.6 - 0.5 * i))
# Bellows on the left, ore and coal heaps, a barrow of ore.
box("bellows", (SMELT_X - 1.25, SY - 0.2, 0.75), (0.5, 0.9, 0.2), M["leather"], 0.04, rot=(math.radians(-10), 0, 0))
box("bellowstop", (SMELT_X - 1.25, SY - 0.2, 0.9), (0.56, 0.96, 0.05), M["stave"], 0.01, rot=(math.radians(-18), 0, 0))
box("bellowsstand", (SMELT_X - 1.25, SY - 0.15, 0.32), (0.4, 0.5, 0.64), M["beam"], 0.01)
ore = plain("ore", (0.16, 0.085, 0.05), 0.85, 0.3)
heap("ore", (SMELT_X + 1.0, SY - 0.9, 0), 0.5, 170, ore, 0.03, 0.07, 0.35)
heap("coalheap", (SMELT_X - 1.0, SY - 1.25, 0), 0.42, 150, M["coalc"], 0.02, 0.05, 0.28)
cyl("crucible", (SMELT_X + 0.62, SY - 1.55, 0.14), 0.13, 0.28, M["band"], verts=24)
cyl("cruciblemetal", (SMELT_X + 0.62, SY - 1.55, 0.275), 0.11, 0.01, glow2, verts=24)

# --- the shop counter (middle bay) ----------------------------------------------
CY = 0.75
box("counter", (COUNTER_X, CY, 0.5), (2.3, 0.62, 1.0), M["stave"], 0.02)
box("countertop", (COUNTER_X, CY, 1.03), (2.5, 0.78, 0.07), M["stump"], 0.015)
for x in (-1.0, -0.33, 0.33, 1.0):
    box("counterrib", (COUNTER_X + x, CY - 0.32, 0.5), (0.07, 0.03, 0.96), M["beam"], 0.005)
steel = M["steelgrey"]
gold = plain("gold", (0.75, 0.52, 0.16), 0.3, 1.0)
blue = plain("orichalcum", (0.16, 0.34, 0.5), 0.3, 1.0)
# On the counter: a dagger on cloth, coins, a set of scales, a few bars.
box("cloth", (COUNTER_X - 0.6, CY - 0.05, 1.07), (0.6, 0.4, 0.008), plain("cloth", (0.22, 0.03, 0.03), 0.9))
box("daggerblade", (COUNTER_X - 0.66, CY - 0.05, 1.085), (0.3, 0.045, 0.008), steel, rot=(0, 0, math.radians(18)))
box("daggergrip", (COUNTER_X - 0.47, CY + 0.012, 1.087), (0.12, 0.028, 0.02), M["leather"], 0.004, rot=(0, 0, math.radians(18)))
for i in range(9):
    cyl("coin", (COUNTER_X + 0.1 + random.uniform(-0.12, 0.12), CY - 0.12 + random.uniform(-0.08, 0.08), 1.07 + 0.006 * (i % 3)), 0.022, 0.006, gold, verts=16)
cyl("scalepost", (COUNTER_X + 0.75, CY + 0.05, 1.24), 0.012, 0.36, gold, verts=12)
box("scalebeam", (COUNTER_X + 0.75, CY + 0.05, 1.41), (0.42, 0.014, 0.014), gold)
for s in (-1, 1): cyl("scalepan", (COUNTER_X + 0.75 + s * 0.2, CY + 0.05, 1.2), 0.075, 0.012, gold, verts=24)
for i, m in enumerate((M["band"], steel, blue)):
    box("bar", (COUNTER_X + 0.35 + i * 0.03, CY + 0.2, 1.085 + i * 0.036), (0.24, 0.085, 0.034), m, 0.006, rot=(0, 0, math.radians(8 * i)))
# Behind it, on the back wall: a board of weapons, shields, and shelves of bar stock.
box("board", (COUNTER_X, 2.56, 2.0), (2.5, 0.06, 1.7), M["beam"], 0.01)
for i, x in enumerate((-0.95, -0.6, -0.25)):       # swords, point down
    L = 1.05 - 0.14 * i
    box("blade", (COUNTER_X + x, 2.5, 2.05 - 0.05 * i), (0.06, 0.012, L), steel)
    box("guard", (COUNTER_X + x, 2.5, 2.05 - 0.05 * i + L / 2), (0.24, 0.03, 0.035), gold if i == 0 else M["band"], 0.005)
    cyl("grip", (COUNTER_X + x, 2.5, 2.05 - 0.05 * i + L / 2 + 0.11), 0.017, 0.2, M["leather"], verts=12)
cyl("shield", (COUNTER_X + 0.3, 2.49, 2.2), 0.36, 0.04, M["stave"], verts=40, rot=(math.radians(90), 0, 0))
cyl("shieldrim", (COUNTER_X + 0.3, 2.485, 2.2), 0.37, 0.03, M["band"], verts=40, rot=(math.radians(90), 0, 0))
cyl("boss", (COUNTER_X + 0.3, 2.45, 2.2), 0.09, 0.06, steel, verts=24, rot=(math.radians(90), 0, 0))
cyl("axehaft", (COUNTER_X + 0.95, 2.5, 2.0), 0.02, 1.3, M["handle"], verts=12)        # a war axe
box("axehead", (COUNTER_X + 0.84, 2.5, 2.5), (0.26, 0.022, 0.3), steel, 0.004)
for s, mats in ((-1, (M["band"], steel)), (1, (blue, gold))):
    for row, z in enumerate((0.25, 0.62)):
        box("shelf", (COUNTER_X + s * 0.75, 2.42, z), (0.9, 0.3, 0.04), M["beam"], 0.006)
        for k in range(5):
            box("stock", (COUNTER_X + s * 0.75 - 0.32 + k * 0.16, 2.42, z + 0.06), (0.11, 0.24, 0.05), mats[row], 0.006)
# A lantern over the counter.
LZ = 2.75
cyl("lanternchain", (COUNTER_X, CY + 0.1, (3.6 + LZ) / 2 + 0.1), 0.006, 3.6 - LZ - 0.2, M["band"], verts=8)
box("lanterncage", (COUNTER_X, CY + 0.1, LZ), (0.2, 0.2, 0.28), M["band"], 0.01).display_type = "WIRE"
bpy.context.active_object.modifiers.new("w", "WIREFRAME").thickness = 0.014
box("lanternflame", (COUNTER_X, CY + 0.1, LZ), (0.09, 0.09, 0.14), plain("flame", (0, 0, 0), emit=(1.0, 0.72, 0.36), strength=16.0), 0.03)

# --- the forge (right bay) ------------------------------------------------------
HX, HY = FORGE_X, 2.05
box("hearth", (HX, HY, 0.42), (1.5, 1.05, 0.84), M["hearth"], 0.02)
box("hearthlip", (HX, HY - 0.5, 0.86), (1.56, 0.12, 0.06), M["hearth"], 0.01)
box("ashpit", (HX, HY - 0.50, 0.30), (0.62, 0.06, 0.42), plain("ashpit", (0.002, 0.002, 0.002), 1.0), 0.01)
cyl("firepot", (HX, HY - 0.05, 0.86), 0.36, 0.06, M["band"], verts=40)
for i in range(300):
    a = random.random() * 2 * math.pi
    r = 0.36 * math.sqrt(random.random())
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=random.uniform(0.018, 0.04),
        location=(HX + r * math.cos(a), HY - 0.05 + r * math.sin(a), 0.89 + 0.10 * (1 - (r / 0.36) ** 2) * random.uniform(0.6, 1.0)),
        rotation=(random.random() * 3, random.random() * 3, random.random() * 3))
    hot = r < 0.14 or (r < 0.24 and random.random() < 0.4)
    bpy.context.active_object.data.materials.append(M["coalh"] if hot else M["coalw"] if r < 0.3 else M["coalc"])
hood_rings = [rrect(-0.85, 0.85, 0.62, 1.45, 0.02), rrect(-0.32, 0.32, 0.30, 2.3, 0.02)]
hood = loft(hood_rings, "hood", M["hood"], cap=False)
hood.location = (HX, HY + 0.05, 0)
mod(hood, "SOLIDIFY", thickness=0.06)
box("chimney", (HX, HY + 0.12, 3.3), (0.66, 0.62, 2.1), M["hood"])
box("hoodlip", (HX, HY - 0.57, 1.42), (1.76, 0.1, 0.08), M["band"], 0.01)
# Tools on a rail, and the quench barrel by the anvil.
box("rail", (HX + 1.15, 2.57, 1.75), (0.9, 0.06, 0.08), M["beam"], 0.01)
for i, x in enumerate((0.8, 1.05, 1.3, 1.5)):
    if i % 2 == 0:
        cyl("th", (HX + x, 2.52, 1.42), 0.016, 0.55, M["handle"], verts=12)
        box("thh", (HX + x, 2.52, 1.14), (0.12, 0.05, 0.05), M["band"], 0.006)
    else:
        for s in (-1, 1): cyl("tt", (HX + x + s * 0.02, 2.52, 1.35), 0.008, 0.75, M["band"], verts=8, rot=(0, math.radians(s * 3), 0))
BX, BY = FORGE_X + 0.75, 0.75
rings = []
for k in range(9):
    t = k / 8
    r = 0.30 + 0.03 * math.sin(math.pi * t)
    rings.append([(BX + r * math.cos(2 * math.pi * j / 40), BY + r * math.sin(2 * math.pi * j / 40), 0.72 * t) for j in range(40)])
mod(loft(rings, "barrel", M["stave"], cap=False), "SOLIDIFY", thickness=0.025)
for zb in (0.1, 0.36, 0.62):
    cyl("hoop", (BX, BY, zb), 0.30 + 0.03 * math.sin(math.pi * zb / 0.72) + 0.006, 0.035, M["band"], verts=40)
cyl("water", (BX, BY, 0.64), 0.30, 0.01, M["water"], verts=40)
# A bar glowing on the anvil.
box("hotbar", (FORGE_X - 0.5, 0.55, FACE_Z + 0.014), (0.36, 0.03, 0.026), plain("hotbar", (0, 0, 0), emit=(1.0, 0.45, 0.1), strength=12.0))

# --- lights and the camera ------------------------------------------------------
def light(name, kind, loc, energy, col, size=0.2, rot=None, spot=None, aim=None):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy; ld.color = col
    if kind in ("POINT", "SPOT"): ld.shadow_soft_size = size
    if kind == "AREA": ld.size = size
    if spot: ld.spot_size, ld.spot_blend = spot
    o = bpy.data.objects.new(name, ld)
    o.location = loc
    if rot: o.rotation_euler = rot
    scene.collection.objects.link(o)
    if aim:
        e = bpy.data.objects.new("aim", None); e.location = aim; scene.collection.objects.link(e)
        c = o.constraints.new("TRACK_TO"); c.target = e; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
    return o

light("fire", "POINT", (HX, HY - 0.15, 1.25), 90, (1.0, 0.42, 0.12), 0.25)
light("fireglow", "AREA", (HX, HY - 0.7, 1.1), 320, (1.0, 0.36, 0.10), 1.2, rot=(math.radians(-90), 0, 0))
light("smelt", "POINT", (SMELT_X, SY - 0.95, 1.35), 110, (1.0, 0.36, 0.08), 0.3)
light("pour", "POINT", (SMELT_X, SY - 1.3, 0.45), 22, (1.0, 0.5, 0.14), 0.15)
light("lantern", "POINT", (COUNTER_X, CY - 0.05, LZ - 0.25), 90, (1.0, 0.76, 0.46), 0.12)
light("boardlight", "SPOT", (COUNTER_X, 0.9, 3.4), 320, (1.0, 0.8, 0.55), 0.3, spot=(math.radians(60), 0.6), aim=(COUNTER_X, 2.5, 1.9))
light("window", "SPOT", (3.6, -2.2, 3.5), 1500, (0.55, 0.68, 1.0), 0.5, spot=(math.radians(40), 0.5), aim=(0.6, 0.4, 0.0))
light("rim", "AREA", (-3.6, -1.5, 3.0), 160, (0.55, 0.68, 1.0), 1.5, aim=(-1.5, 1.0, 0.8))
light("fill", "AREA", (0, -3.6, 2.6), 60, (0.75, 0.62, 0.55), 3.0, aim=(0, 1.0, 1.0))
world = bpy.data.worlds.new("w"); scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.006, 0.005, 0.005, 1)

haze_m, nt, _ = mat("haze")
for n in list(nt.nodes):
    if n.type == "BSDF_PRINCIPLED": nt.nodes.remove(n)
vol = nt.nodes.new("ShaderNodeVolumePrincipled")
vol.inputs["Density"].default_value = 0.008
vol.inputs["Anisotropy"].default_value = 0.3
nt.links.new(vol.outputs[0], nt.nodes["Material Output"].inputs["Volume"])
box("haze", (0, 0, 1.9), (8.8, 9.4, 3.8), haze_m)

cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 22; cam_d.sensor_width = 36
cam = bpy.data.objects.new("cam", cam_d); scene.collection.objects.link(cam)
cam.location = (0.0, -4.0, 1.75)
target = bpy.data.objects.new("target", None); scene.collection.objects.link(target)
target.location = (0.0, 1.6, 1.25)
tr = cam.constraints.new("TRACK_TO"); tr.target = target; tr.track_axis = "TRACK_NEGATIVE_Z"; tr.up_axis = "UP_Y"
scene.camera = cam

# --- render ---------------------------------------------------------------------
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 6
scene.cycles.volume_bounces = 0
scene.cycles.volume_step_rate = 4.0 if not PREVIEW else 8.0
scene.render.resolution_x, scene.render.resolution_y = W, H
scene.render.resolution_percentage = 100
try:
    scene.view_settings.view_transform = "Khronos PBR Neutral"
except Exception:
    scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = 0.6
s = scene.render.image_settings
s.file_format = "JPEG"; s.color_mode = "RGB"; s.quality = 88
scene.render.filepath = os.path.join(OUT, "shopfront.jpg")
bpy.ops.render.render(write_still=True)
print("WROTE", scene.render.filepath)
