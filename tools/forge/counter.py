# The smithy's shop counter, built and rendered by script:
#   blender -b -P tools/forge/counter.py -- [preview]
# -> app/src/main/assets/ui/forge/counter.jpg
#
# The view across the counter to the shop's open door and the daylight on
# the steppe outside. CounterScreen.kt lays BUY, SELL and TRADE over it.
#
# The materials and mesh helpers come from smithy.py (everything above its
# "the room" section), so the forge's pictures match.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "smithy.py"), encoding="utf-8").read()
src = src[:src.index("# --- the room")]
exec(compile(src, "smithy.py", "exec"))

OUT = os.path.join(HERE, "..", "..", "app", "src", "main", "assets", "ui", "forge")
if PREVIEW: OUT = os.path.join(os.environ.get("PREVIEW_DIR", OUT), "")
os.makedirs(OUT, exist_ok=True)
random.seed(31)

# smithy.py's anvil isn't in this picture.
for o in list(scene.objects):
    if o.type == "MESH": bpy.data.objects.remove(o, do_unlink=True)

steel = M["steelgrey"]
gold = plain("gold", (0.75, 0.52, 0.16), 0.3, 1.0)
blue = plain("orichalcum", (0.16, 0.34, 0.5), 0.3, 1.0)
cloth = plain("cloth", (0.22, 0.03, 0.03), 0.9)

# --- the room: the door wall is at +y, the camera behind the counter at -y -------
WX, DY, TOP = 3.4, 4.2, 3.3          # half width, the door wall, the ceiling
DW, DH = 0.75, 2.35                  # the doorway: half width, height
box("floor", (0, 1.0, -0.05), (2 * WX + 0.6, 9.0, 0.1), M["floor"])
box("ceiling", (0, 1.0, TOP + 0.1), (2 * WX + 0.6, 9.0, 0.2), M["beam"])
box("leftwall", (-WX - 0.15, 1.0, TOP / 2), (0.3, 9.0, TOP), M["wall"])
box("rightwall", (WX + 0.15, 1.0, TOP / 2), (0.3, 9.0, TOP), M["wall"])
box("backwall", (0, -3.4, TOP / 2), (2 * WX + 0.6, 0.3, TOP), M["wall"])
box("doorwallL", (-(WX + DW) / 2, DY + 0.15, TOP / 2), (WX - DW, 0.3, TOP), M["wall"])
box("doorwallR", ((WX + DW) / 2, DY + 0.15, TOP / 2), (WX - DW, 0.3, TOP), M["wall"])
box("doorwallT", (0, DY + 0.15, (TOP + DH) / 2), (2 * DW, 0.3, TOP - DH), M["wall"])
# The frame, and the door swung in against the wall on its hinges.
for s in (-1, 1): box("jamb", (s * (DW + 0.06), DY - 0.02, DH / 2), (0.14, 0.4, DH), M["beam"], 0.01)
box("lintel", (0, DY - 0.02, DH + 0.08), (2 * DW + 0.4, 0.4, 0.16), M["beam"], 0.01)
box("sill", (0, DY, 0.02), (2 * DW, 0.4, 0.05), M["stump"], 0.005)
HINGE = (-DW - 0.02, DY - 0.2)
ang = math.radians(-100)             # open, a little off the wall
LEAF = 2 * DW
lx, ly = HINGE[0] + math.cos(ang) * LEAF / 2, HINGE[1] + math.sin(ang) * LEAF / 2
box("door", (lx, ly, DH / 2), (LEAF, 0.07, DH - 0.06), M["stave"], 0.01, rot=(0, 0, ang))
for z in (0.45, DH - 0.5):
    box("doorstrap", (lx + 0.05, ly, z), (LEAF * 0.9, 0.09, 0.08), M["band"], 0.005, rot=(0, 0, ang))
for y in (-1.5, 0.6, 2.7):
    box("beam", (0, y, TOP - 0.14), (2 * WX, 0.24, 0.28), M["beam"], 0.01)

# --- outside the door: the steppe in daylight ----------------------------------------
def meadow(name, a, b, scale=6.0):
    """Grass that isn't one flat colour: two greens broken up by noise, with a little bump."""
    m, nt, bsdf = mat(name)
    tc = node(nt, "ShaderNodeTexCoord")
    n1 = node(nt, "ShaderNodeTexNoise", Scale=scale, Detail=8.0, Roughness=0.62)
    link(nt, tc.outputs["Object"], n1.inputs["Vector"])
    r = node(nt, "ShaderNodeValToRGB")
    r.color_ramp.elements[0].position = 0.38; r.color_ramp.elements[0].color = (*a, 1)
    r.color_ramp.elements[1].position = 0.68; r.color_ramp.elements[1].color = (*b, 1)
    link(nt, n1.outputs["Fac"], r.inputs["Fac"])
    link(nt, r.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.95
    n2 = node(nt, "ShaderNodeTexNoise", Scale=scale * 40.0, Detail=4.0)
    link(nt, tc.outputs["Object"], n2.inputs["Vector"])
    bm = node(nt, "ShaderNodeBump", Strength=0.35, Distance=0.02)
    link(nt, n2.outputs["Fac"], bm.inputs["Height"])
    link(nt, bm.outputs["Normal"], bsdf.inputs["Normal"])
    return m

grass = meadow("grass", (0.10, 0.14, 0.03), (0.24, 0.27, 0.08), 0.35)
box("ground", (0, 40, -0.08), (160, 70, 0.1), grass)
box("path", (0, 9, -0.03), (1.6, 10, 0.02), plain("path", (0.30, 0.24, 0.15), 0.95))
bpy.ops.mesh.primitive_uv_sphere_add(radius=1, location=(-14, 62, -5))
hill = bpy.context.active_object; hill.scale = (38, 16, 11); hill.data.materials.append(meadow("hill", (0.12, 0.17, 0.05), (0.27, 0.29, 0.12), 2.5))
bpy.ops.mesh.primitive_uv_sphere_add(radius=1, location=(26, 70, -6))
hill = bpy.context.active_object; hill.scale = (30, 14, 13); hill.data.materials.append(meadow("hill2", (0.16, 0.20, 0.07), (0.33, 0.33, 0.16), 2.5))
for x in (-2.6, -1.3, 1.3, 2.6):       # a hitching rail by the path
    cyl("post", (x, 8.5, 0.5), 0.06, 1.0, M["handle"], verts=10)
for s in (-1, 1): box("rail", (s * 1.95, 8.5, 0.85), (1.4, 0.07, 0.07), M["handle"], 0.01)
# A felt tent a way off, so the door looks out on the settlement.
felt = plain("felt", (0.62, 0.56, 0.44), 0.9)
cyl("yurt", (3.2, 19, 0.9), 2.2, 1.8, felt, verts=28)
yr = [[(3.2 + r * math.cos(2 * math.pi * j / 28), 19 + r * math.sin(2 * math.pi * j / 28), z) for j in range(28)]
      for r, z in ((2.25, 1.8), (1.3, 2.5), (0.25, 2.9))]
loft(yr, "yurtroof", plain("feltroof", (0.5, 0.42, 0.3), 0.9))

# --- the counter, across the foreground ------------------------------------------------
CY = 0.0
box("counter", (0, CY, 0.5), (5.2, 0.7, 1.0), M["stave"], 0.02)
box("countertop", (0, CY, 1.03), (5.4, 0.9, 0.07), M["beam"], 0.015)
T = 1.07
box("cloth", (-1.0, CY - 0.05, T), (0.8, 0.5, 0.008), cloth)
box("daggerblade", (-1.08, CY - 0.05, T + 0.015), (0.34, 0.05, 0.008), steel, rot=(0, 0, math.radians(18)))
box("daggergrip", (-0.87, CY + 0.02, T + 0.017), (0.13, 0.03, 0.022), M["leather"], 0.004, rot=(0, 0, math.radians(18)))
box("shortblade", (-1.0, CY + 0.12, T + 0.015), (0.5, 0.055, 0.008), steel, rot=(0, 0, math.radians(-8)))
box("shortguard", (-0.74, CY + 0.085, T + 0.017), (0.03, 0.16, 0.022), gold, 0.004, rot=(0, 0, math.radians(-8)))
for i in range(16):
    cyl("coin", (0.15 + random.uniform(-0.16, 0.16), CY - 0.14 + random.uniform(-0.1, 0.1), T + 0.006 * (i % 4)), 0.024, 0.006, gold, verts=16)
for k in range(6): cyl("coinstack", (0.42, CY - 0.02, T + 0.007 * k), 0.024, 0.006, gold, verts=16)
cyl("scalepost", (1.15, CY + 0.08, T + 0.2), 0.013, 0.4, gold, verts=12)
cyl("scalefoot", (1.15, CY + 0.08, T + 0.012), 0.08, 0.024, gold, verts=24)
box("scalebeam", (1.15, CY + 0.08, T + 0.39), (0.5, 0.016, 0.016), gold)
for s in (-1, 1):
    cyl("scalepan", (1.15 + s * 0.24, CY + 0.08, T + 0.14), 0.085, 0.012, gold, verts=24)
    cyl("scalecord", (1.15 + s * 0.24, CY + 0.08, T + 0.265), 0.003, 0.25, gold, verts=6)
for i, m in enumerate((M["band"], steel, blue)):
    box("bar", (1.75 + i * 0.03, CY + 0.12, T + 0.02 + i * 0.038), (0.26, 0.09, 0.036), m, 0.006, rot=(0, 0, math.radians(8 * i)))
box("ledger", (-0.2, CY + 0.18, T + 0.02), (0.36, 0.26, 0.035), M["leather"], 0.006, rot=(0, 0, math.radians(-6)))
box("ledgerpage", (-0.2, CY + 0.18, T + 0.04), (0.32, 0.22, 0.006), plain("page", (0.72, 0.66, 0.5), 0.9), rot=(0, 0, math.radians(-6)))
# A mana stone on a little stand.
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.07, location=(-1.9, CY + 0.05, T + 0.11))
st = bpy.context.active_object; st.scale = (0.7, 0.7, 1.4)
st.data.materials.append(plain("stone", (0.1, 0.3, 0.6), 0.15, 0.0, emit=(0.25, 0.55, 1.0), strength=1.2))
cyl("stonestand", (-1.9, CY + 0.05, T + 0.012), 0.06, 0.024, M["band"], verts=20)

# --- the walls: stock on show --------------------------------------------------------
def shelf_run(side, y0, zs, mats):
    x = side * (WX - 0.22)
    for row, z in enumerate(zs):
        box("shelf", (x, y0, z), (0.4, 1.9, 0.05), M["beam"], 0.006)
        for k in range(9):
            m = mats[(row + k // 3) % len(mats)]
            box("stock", (x, y0 - 0.78 + k * 0.195, z + 0.065), (0.28, 0.12, 0.055), m, 0.006)
shelf_run(-1, 2.6, (0.5, 1.0, 1.5), (M["band"], steel, blue))
shelf_run(1, 0.9, (0.5, 1.0), (steel, gold, M["band"]))
# Right wall: a board of blades, point down. Left wall: shields.
box("board", (WX - 0.04, 2.9, 1.75), (0.06, 1.9, 1.7), M["beam"], 0.01)
for i, y in enumerate((2.2, 2.6, 3.0, 3.4)):
    L = 1.1 - 0.1 * (i % 3)
    box("blade", (WX - 0.1, y, 1.8), (0.012, 0.06, L), steel)
    box("guard", (WX - 0.1, y, 1.8 + L / 2), (0.03, 0.24, 0.035), gold if i % 2 == 0 else M["band"], 0.005)
    cyl("grip", (WX - 0.1, y, 1.8 + L / 2 + 0.11), 0.017, 0.2, M["leather"], verts=12)
for i, y in enumerate((0.3, 1.25)):
    cyl("shield", (-WX + 0.07, y, 2.3), 0.4, 0.04, M["stave"], verts=40, rot=(0, math.radians(90), 0))
    cyl("shieldrim", (-WX + 0.075, y, 2.3), 0.41, 0.03, M["band"], verts=40, rot=(0, math.radians(90), 0))
    cyl("boss", (-WX + 0.11, y, 2.3), 0.1, 0.06, steel, verts=24, rot=(0, math.radians(90), 0))
# Barrels and crates either side of the door, spear shafts in one.
def barrel(x, y, h=0.8, r=0.3):
    rings = []
    for k in range(9):
        t = k / 8
        rr = r + 0.035 * math.sin(math.pi * t)
        rings.append([(x + rr * math.cos(2 * math.pi * j / 32), y + rr * math.sin(2 * math.pi * j / 32), h * t) for j in range(32)])
    loft(rings, "barrel", M["stave"])
    for zb in (0.12 * h, 0.5 * h, 0.88 * h):
        cyl("hoop", (x, y, zb), r + 0.035 * math.sin(math.pi * zb / h) + 0.006, 0.035, M["band"], verts=32)
barrel(2.2, 3.6); barrel(2.85, 3.2, 0.7, 0.27)
for k in range(5):
    a = k * 1.3
    cyl("shaft", (2.2 + 0.1 * math.cos(a), 3.6 + 0.1 * math.sin(a), 1.25), 0.016, 1.9, M["handle"], verts=8, rot=(0.05 * math.cos(a), 0.05 * math.sin(a), 0))
    box("spearhead", (2.2 + 0.14 * math.cos(a), 3.6 + 0.14 * math.sin(a), 2.28), (0.05, 0.012, 0.22), steel)
box("crate", (-2.3, 3.5, 0.3), (0.8, 0.7, 0.6), M["stave"], 0.015)
box("crate2", (-2.25, 3.45, 0.82), (0.6, 0.55, 0.44), M["stump"], 0.015, rot=(0, 0, 0.3))
box("crate3", (-1.5, 3.7, 0.22), (0.55, 0.5, 0.44), M["stave"], 0.015, rot=(0, 0, -0.2))
# Lanterns on the beams.
LAMPS = ((-1.9, 0.6), (1.9, 0.6))
for lx_, ly_ in LAMPS:
    cyl("lanternchain", (lx_, ly_, 2.9), 0.006, 0.5, M["band"], verts=8)
    box("lanterncage", (lx_, ly_, 2.55), (0.2, 0.2, 0.28), M["band"], 0.01)
    bpy.context.active_object.modifiers.new("w", "WIREFRAME").thickness = 0.014
    box("lanternflame", (lx_, ly_, 2.55), (0.09, 0.09, 0.14), plain("flame%d" % int(lx_ * 10), (0, 0, 0), emit=(1.0, 0.72, 0.36), strength=14.0), 0.03)

# --- lights and the camera ---------------------------------------------------------------
def light(name, kind, loc, energy, col, size=0.2, spot=None, aim=None):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy; ld.color = col
    if kind in ("POINT", "SPOT"): ld.shadow_soft_size = size
    if kind == "AREA": ld.size = size
    if kind == "SUN": ld.angle = size
    if spot: ld.spot_size, ld.spot_blend = spot
    o = bpy.data.objects.new(name, ld)
    o.location = loc
    scene.collection.objects.link(o)
    if aim:
        e = bpy.data.objects.new("aim", None); e.location = aim; scene.collection.objects.link(e)
        c = o.constraints.new("TRACK_TO"); c.target = e; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
    return o

# The sun comes in through the door and lies across the floor toward the counter.
light("sun", "SUN", (0.9, 14, 4.6), 7.0, (1.0, 0.88, 0.7), math.radians(1.2), aim=(-0.2, 0.0, 1.0))
light("doorsky", "AREA", (0, DY + 0.6, 1.3), 200, (0.62, 0.76, 1.0), 1.6, aim=(0, 0, 1.0))
for lx_, ly_ in LAMPS: light("lantern", "POINT", (lx_, ly_, 2.3), 110, (1.0, 0.74, 0.44), 0.12)
light("counterlight", "SPOT", (0, -0.6, 3.0), 170, (1.0, 0.8, 0.56), 0.3, spot=(math.radians(75), 0.7), aim=(0, 0.1, 1.0))
light("fill", "AREA", (0, -2.8, 2.4), 40, (0.8, 0.66, 0.56), 3.0, aim=(0, 1.5, 1.0))
world = bpy.data.worlds.new("w"); scene.world = world
world.use_nodes = True
bg = world.node_tree.nodes["Background"]
# A physical sky through the door: the sun a little to the left of it, high afternoon, a touch of haze.
try:
    sky = world.node_tree.nodes.new("ShaderNodeTexSky")
    sky.sky_type = "NISHITA"
    sky.sun_elevation = math.radians(32); sky.sun_rotation = math.radians(100)
    sky.air_density = 1.0; sky.dust_density = 2.5; sky.ozone_density = 1.0
    sky.sun_intensity = 0.25
    world.node_tree.links.new(sky.outputs["Color"], bg.inputs[0])
    bg.inputs[1].default_value = 0.35
except Exception:
    bg.inputs[0].default_value = (0.42, 0.62, 0.95, 1)
    bg.inputs[1].default_value = 1.1

haze_m, nt, _ = mat("haze")
for n in list(nt.nodes):
    if n.type == "BSDF_PRINCIPLED": nt.nodes.remove(n)
vol = nt.nodes.new("ShaderNodeVolumePrincipled")
vol.inputs["Density"].default_value = 0.012
vol.inputs["Anisotropy"].default_value = 0.35
nt.links.new(vol.outputs[0], nt.nodes["Material Output"].inputs["Volume"])
box("haze", (0, 0.45, TOP / 2), (2 * WX - 0.1, 7.3, TOP - 0.1), haze_m)

cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 21; cam_d.sensor_width = 36
cam = bpy.data.objects.new("cam", cam_d); scene.collection.objects.link(cam)
cam.location = (0.0, -1.9, 1.72)
target = bpy.data.objects.new("target", None); scene.collection.objects.link(target)
target.location = (0.0, DY, 1.22)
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
scene.view_settings.exposure = 0.2
s = scene.render.image_settings
s.file_format = "JPEG"; s.color_mode = "RGB"; s.quality = 88
scene.render.filepath = os.path.join(OUT, "counter.jpg")
bpy.ops.render.render(write_still=True)
print("WROTE", scene.render.filepath)
