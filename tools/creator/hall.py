# The character creator's backdrop: a stone hall at night, built and
# rendered by script:
#   blender -b -P tools/creator/hall.py -- [preview]
# -> app/src/main/assets/ui/creator/hall.jpg (+ hall.json: where the floor
#    under the character's feet lands in the picture)
#
# Seen through the creator's own camera (Renderer.cpp: kCreatorCameraDistance
# 3.9 m back, 0.75 m left of the character, eye 0.35 m over a focus at 0.9 m,
# 45 degree vertical field of view), so the floor in the picture is the floor
# the character stands on. The character isn't in it: the game draws them in
# front, lit by the creator's portrait light (warm key from the camera's
# upper left, cool fill from the right) - the hall's light agrees with it.
# Focus is on the character: the hall behind falls out of focus.
#
# Blender z is up; the character stands at the origin facing -y (the camera).
import bpy, math, os, sys, json, random
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

PREVIEW = "preview" in sys.argv
W, H = (1600, 720) if not PREVIEW else (800, 360)
SAMPLES = 96 if not PREVIEW else 20
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "app", "src", "main", "assets", "ui", "creator")
if PREVIEW: OUT = os.environ.get("PREVIEW_DIR", OUT)
os.makedirs(OUT, exist_ok=True)
random.seed(3)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

def mat(name):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree
    for n in list(nt.nodes): nt.nodes.remove(n)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(b.outputs[0], out.inputs[0])
    return m, nt, b

def node(nt, kind, **inputs):
    n = nt.nodes.new(kind)
    for k, v in inputs.items():
        if k.startswith("_"): setattr(n, k[1:], v)
        else: n.inputs[k].default_value = v
    return n

def link(nt, a, b): nt.links.new(a, b)

def ramp(nt, fac, stops):
    r = nt.nodes.new("ShaderNodeValToRGB")
    els = r.color_ramp.elements
    els[0].position, els[0].color = stops[0]
    els[1].position, els[1].color = stops[-1]
    for pos, col in stops[1:-1]:
        e = els.new(pos); e.color = col
    link(nt, fac, r.inputs[0])
    return r

def bump(nt, b, height, strength=0.3, dist=0.01):
    bp = node(nt, "ShaderNodeBump", Strength=strength, Distance=dist)
    link(nt, height, bp.inputs["Height"]); link(nt, bp.outputs[0], b.inputs["Normal"])

def stone(name, scale=1.6, a=(0.16, 0.15, 0.14), c=(0.11, 0.105, 0.10)):
    # Ashlar: big blocks laid along the wall (x + y) and up it (z).
    m, nt, b = mat(name)
    tc = node(nt, "ShaderNodeTexCoord")
    sx = node(nt, "ShaderNodeSeparateXYZ"); link(nt, tc.outputs["Object"], sx.inputs[0])
    al = node(nt, "ShaderNodeMath", _operation="ADD"); link(nt, sx.outputs[0], al.inputs[0]); link(nt, sx.outputs[1], al.inputs[1])
    cx = node(nt, "ShaderNodeCombineXYZ"); link(nt, al.outputs[0], cx.inputs[0]); link(nt, sx.outputs[2], cx.inputs[1])
    br = node(nt, "ShaderNodeTexBrick", Scale=scale * 0.6, **{"Mortar Size": 0.008, "Mortar Smooth": 0.8, "Brick Width": 0.9, "Row Height": 0.45})
    br.inputs["Color1"].default_value = (*a, 1); br.inputs["Color2"].default_value = (*c, 1)
    br.inputs["Mortar"].default_value = (0.07, 0.066, 0.06, 1)
    link(nt, cx.outputs[0], br.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=6.0, Detail=10.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    mul = node(nt, "ShaderNodeMix", _data_type="RGBA", _blend_type="MULTIPLY"); mul.inputs[0].default_value = 1.0
    link(nt, br.outputs["Color"], mul.inputs[6])
    nr = ramp(nt, n.outputs["Fac"], [(0.3, (0.55, 0.55, 0.55, 1)), (0.7, (1, 1, 1, 1))])
    link(nt, nr.outputs[0], mul.inputs[7])
    link(nt, mul.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.88
    hb = node(nt, "ShaderNodeMath", _operation="ADD"); link(nt, br.outputs["Fac"], hb.inputs[0]); link(nt, n.outputs["Fac"], hb.inputs[1])
    bump(nt, b, hb.outputs[0], 0.5, 0.02)
    return m

def floor_mat():
    # Worn flagstones, a little polished where feet go.
    m, nt, b = mat("floor")
    tc = node(nt, "ShaderNodeTexCoord")
    br = node(nt, "ShaderNodeTexBrick", Scale=0.9, **{"Mortar Size": 0.01, "Brick Width": 1.0, "Row Height": 1.0})
    br.inputs["Color1"].default_value = (0.13, 0.12, 0.11, 1); br.inputs["Color2"].default_value = (0.10, 0.095, 0.09, 1)
    br.inputs["Mortar"].default_value = (0.03, 0.028, 0.026, 1)
    link(nt, tc.outputs["Object"], br.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=4.0, Detail=12.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    mul = node(nt, "ShaderNodeMix", _data_type="RGBA", _blend_type="MULTIPLY"); mul.inputs[0].default_value = 1.0
    link(nt, br.outputs["Color"], mul.inputs[6])
    nr = ramp(nt, n.outputs["Fac"], [(0.3, (0.6, 0.6, 0.6, 1)), (0.7, (1, 1, 1, 1))])
    link(nt, nr.outputs[0], mul.inputs[7])
    link(nt, mul.outputs[2], b.inputs["Base Color"])
    r = ramp(nt, n.outputs["Fac"], [(0.35, (0.32, 0.32, 0.32, 1)), (0.65, (0.62, 0.62, 0.62, 1))])
    link(nt, r.outputs[0], b.inputs["Roughness"])
    bump(nt, b, br.outputs["Fac"], 0.4, 0.01)
    return m

def plain(name, col, rough=0.8, metal=0.0, emit=None, strength=0.0):
    m, nt, b = mat(name)
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = strength
    return m

def cloth(name, col):
    m, nt, b = mat(name)
    tc = node(nt, "ShaderNodeTexCoord")
    wv = node(nt, "ShaderNodeTexWave", Scale=40.0, Distortion=1.0, _wave_type="BANDS")
    link(nt, tc.outputs["Object"], wv.inputs["Vector"])
    r = ramp(nt, wv.outputs["Fac"], [(0.0, (col[0] * 0.7, col[1] * 0.7, col[2] * 0.7, 1)), (1.0, (*col, 1))])
    link(nt, r.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.9
    b.inputs["Sheen Weight"].default_value = 0.4
    return m

M = {"wall": stone("wall", 1.6, (0.11, 0.105, 0.10), (0.085, 0.08, 0.075)), "pillar": stone("pillar", 2.4, (0.13, 0.125, 0.115), (0.10, 0.095, 0.09)), "floor": floor_mat(),
     "iron": plain("iron", (0.05, 0.05, 0.052), 0.45, 0.9), "wood": plain("wood", (0.07, 0.04, 0.022), 0.7),
     "banner": cloth("banner", (0.18, 0.03, 0.03)), "banner2": cloth("banner2", (0.04, 0.07, 0.15)), "banner3": cloth("banner3", (0.06, 0.10, 0.05)),
     "gold": plain("gold", (0.8, 0.55, 0.2), 0.35, 1.0), "flame": plain("flame", (0, 0, 0), emit=(1.0, 0.55, 0.2), strength=90.0),
     "glass": plain("glass", (0, 0, 0), emit=(0.30, 0.40, 0.66), strength=0.55), "candle": plain("candle", (0.75, 0.70, 0.6), 0.6)}

def box(name, c, size, material, bevel=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=c, rotation=rot)
    o = bpy.context.active_object; o.name = name
    o.scale = size; bpy.ops.object.transform_apply(scale=True)
    o.data.materials.append(material)
    if bevel:
        mo = o.modifiers.new("b", "BEVEL"); mo.width = bevel; mo.segments = 2
    return o

def cyl(name, c, r, h, material, verts=32, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=c, rotation=rot)
    o = bpy.context.active_object; o.name = name
    o.data.materials.append(material)
    for p in o.data.polygons: p.use_smooth = True
    return o

def light(name, kind, loc, energy, col, size=0.2, spot=None, aim=None):
    ld = bpy.data.lights.new(name, kind); ld.energy = energy; ld.color = col
    if kind in ("POINT", "SPOT"): ld.shadow_soft_size = size
    if kind == "AREA": ld.size = size
    if spot: ld.spot_size, ld.spot_blend = spot
    o = bpy.data.objects.new(name, ld); o.location = loc
    scene.collection.objects.link(o)
    if aim:
        e = bpy.data.objects.new(name + "_aim", None); e.location = aim; scene.collection.objects.link(e)
        c = o.constraints.new("TRACK_TO"); c.target = e; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
    return o

# --- the hall: a nave running away from the camera (+y), the character on
# the floor near its front; pillars both sides, tall windows in the far wall
# and down the left, lanterns on the pillars, banners hanging.
box("floor", (0, 8, -0.05), (16, 30, 0.1), M["floor"])
box("farwall", (0, 15.5, 5), (16, 0.6, 10.5), M["wall"])
box("leftwall", (-6.5, 8, 5), (0.6, 30, 10.5), M["wall"])
box("rightwall", (6.5, 8, 5), (0.6, 30, 10.5), M["wall"])
box("ceiling", (0, 8, 10), (16, 30, 0.4), M["wall"])
# Windows: tall lancets glowing with moonlight (cut as bright panes into the walls).
for x in (-2.2, 2.2):
    box("farwin", (x, 15.15, 4.2), (1.0, 0.1, 4.4), M["glass"])
    cyl("farwinarch", (x, 15.15, 6.4), 0.5, 0.1, M["glass"], verts=24, rot=(math.radians(90), 0, 0))
for y in (3.5, 8.0, 12.5):
    box("leftwin", (-6.15, y, 4.0), (0.1, 1.0, 3.8), M["glass"])
    cyl("leftwinarch", (-6.15, y, 5.9), 0.5, 0.1, M["glass"], verts=24, rot=(0, math.radians(90), 0))
# Pillars down both sides, lanterns on the inner faces.
lanterns = []
for y in (1.5, 5.5, 9.5, 13.5):
    for x in (-3.8, 3.8):
        box("pillar", (x, y, 4.8), (0.9, 0.9, 9.6), M["pillar"], 0.04)
        box("pillarbase", (x, y, 0.25), (1.2, 1.2, 0.5), M["pillar"], 0.04)
        if y < 12:
            lx = x - math.copysign(0.62, x)
            box("bracket", (lx + math.copysign(0.12, x), y, 2.6), (0.25, 0.06, 0.06), M["iron"])
            # An open cage: caps top and bottom, four bars, the flame inside seen through it.
            cyl("lanterntop", (lx, y, 2.59), 0.1, 0.03, M["iron"], verts=12)
            cyl("lanternbot", (lx, y, 2.31), 0.09, 0.03, M["iron"], verts=12)
            for k in range(4):
                a_ = k * math.pi / 2 + 0.4
                cyl("lanternbar", (lx + 0.085 * math.cos(a_), y + 0.085 * math.sin(a_), 2.45), 0.008, 0.28, M["iron"], verts=6)
            fl = cyl("flame", (lx, y, 2.45), 0.05, 0.12, M["flame"], verts=12)
            lanterns.append((lx, y, 2.45))
# Banners between the pillars on the right, a candle stand on the left.
for y, bm in ((3.5, "banner"), (7.5, "banner2"), (11.5, "banner3")):
    box("banner", (5.9, y, 5.0), (0.05, 1.3, 4.2), M[bm])
    box("bannerrod", (5.9, y, 7.15), (0.08, 1.5, 0.06), M["gold"])
    box("bannertrim", (5.88, y, 2.85), (0.06, 1.3, 0.12), M["gold"])
for i in range(9):
    a = i / 9 * math.pi * 2
    x, y = -2.6 + 0.25 * math.cos(a), 6.6 + 0.25 * math.sin(a)
    h = random.uniform(0.15, 0.35)
    cyl("candle", (x, y, 1.0 + h / 2), 0.025, h, M["candle"], verts=10)
    cyl("cflame", (x, y, 1.0 + h + 0.03), 0.012, 0.05, M["flame"], verts=8)
cyl("candlestand", (-2.6, 6.6, 0.5), 0.35, 1.0, M["iron"], verts=24)
# A weapons rack and a chest on the left, near (out of focus, catching light).
box("rack", (-4.6, 0.8, 1.0), (0.12, 1.6, 2.0), M["wood"], 0.01)
for k in range(4):
    cyl("spear", (-4.45, 0.3 + k * 0.32, 1.25), 0.02, 2.4, M["wood"], verts=8, rot=(math.radians(-8), 0, 0))
    box("spearhead", (-4.45, 0.3 + k * 0.32 - 0.17, 2.45), (0.01, 0.05, 0.22), M["iron"])
box("chest", (4.3, 0.2, 0.3), (1.0, 0.6, 0.6), M["wood"], 0.02)
box("chestband", (4.3, 0.2, 0.3), (1.02, 0.62, 0.06), M["iron"])

# --- light: moonlight through the windows (cool beams in the haze), the
# lanterns, a warm key from the upper left as the portrait light has, a
# faint cool fill from the right.
for y in (3.5, 8.0, 12.5):   # each window throws a beam down across the floor
    light("moon", "SPOT", (-5.8, y - 0.6, 5.6), 900, (0.55, 0.66, 1.0), 0.25, (math.radians(16), 0.35), (0.8, y + 1.4, 0.0))
for x in (-2.2, 2.2):
    light("moonfarwin", "SPOT", (x, 14.8, 5.0), 500, (0.55, 0.66, 1.0), 0.25, (math.radians(18), 0.35), (x * 0.4, 6.0, 0.0))
light("moonfar", "AREA", (0, 14.5, 6.0), 120, (0.55, 0.66, 1.0), 4.0, aim=(0, 5, 1.0))
for (x, y, z) in lanterns:
    light("lantern", "POINT", (x, y, z), 140, (1.0, 0.58, 0.26), 0.06)
light("candles", "POINT", (-2.6, 6.6, 1.5), 25, (1.0, 0.65, 0.35), 0.2)
light("key", "AREA", (-3.0, -3.0, 3.6), 70, (1.0, 0.86, 0.72), 2.0, aim=(0, 0, 1.0))
light("fill", "AREA", (3.5, -1.5, 1.6), 50, (0.55, 0.65, 0.9), 2.0, aim=(0, 0, 1.0))
w = bpy.data.worlds.new("w"); scene.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.004, 0.004, 0.006, 1)
hm, nt, _ = mat("haze")
for n in list(nt.nodes):
    if n.type == "BSDF_PRINCIPLED": nt.nodes.remove(n)
vol = nt.nodes.new("ShaderNodeVolumePrincipled")
vol.inputs["Density"].default_value = 0.035
vol.inputs["Anisotropy"].default_value = 0.45
nt.links.new(vol.outputs[0], nt.nodes["Material Output"].inputs["Volume"])
box("haze", (0, 7, 5), (12.5, 22, 9.8), hm)

# --- the creator's camera ---------------------------------------------------------------
cam_d = bpy.data.cameras.new("cam")
cam_d.sensor_fit = "VERTICAL"; cam_d.sensor_height = 24.0
cam_d.lens = 12.0 / math.tan(math.radians(22.5))   # 45 degrees vertical
cam = bpy.data.objects.new("cam", cam_d); scene.collection.objects.link(cam)
FOCUS = Vector((-0.75, 0.0, 0.9))
cam.location = FOCUS + Vector((0, -3.9, 0.35))
t = bpy.data.objects.new("t", None); t.location = FOCUS; scene.collection.objects.link(t)
c = cam.constraints.new("TRACK_TO"); c.target = t; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
cam_d.dof.use_dof = True
cam_d.dof.focus_distance = 3.9
cam_d.dof.aperture_fstop = 0.45   # wider than any real lens: the hall melts behind the character
scene.camera = cam

scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.volume_bounces = 0
scene.cycles.volume_step_rate = 4.0 if not PREVIEW else 8.0
scene.render.resolution_x, scene.render.resolution_y = W, H
try: scene.view_settings.view_transform = "Khronos PBR Neutral"
except Exception: scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = 0.2
s = scene.render.image_settings; s.file_format = "JPEG"; s.quality = 90
scene.render.filepath = os.path.join(OUT, "hall.jpg")
bpy.ops.render.render(write_still=True)
bpy.context.view_layer.update()

def px(p):
    v = world_to_camera_view(scene, cam, Vector(p))
    return [round(v.x, 5), round(1.0 - v.y, 5)]
info = {"size": [W, H], "feet": px((0, 0, 0)), "focus": px(FOCUS), "far": 12.0}
with open(os.path.join(OUT, "hall.json"), "w") as f: json.dump(info, f, indent=1)
print("HALL", json.dumps(info))
