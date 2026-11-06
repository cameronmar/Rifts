# The forge minigame's smithy, built and rendered by script:
#   blender -b -P tools/forge/smithy.py -- [preview]
# -> app/src/main/assets/ui/forge/
#      smithy.jpg       the room: hearth, anvil on its stump, quench barrel, tools
#      barlight.jpg     only the light a hot bar on the anvil throws (added in
#                       the game, tinted by the steel's heat)
#      hearth.jpg       only the coals' light (added with a flicker)
#      hammer.png       the hammer at the moment of the blow (cut-out)
#      tongs.png        the tongs holding the bar's left end (cut-out)
#      layout.json      where things land in the picture (0..1 of its width and
#                       height): the bar's ends on the anvil, the hammer's head
#                       and grip, the tongs' jaws, the hearth, the barrel's water
#
# Blender z is up; the anvil's long axis is x (horn to -x), the hearth is
# behind it (+y) and the smith (the camera) stands in front (-y).
import bpy, bmesh, math, os, sys, json, random
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

PREVIEW = "preview" in sys.argv
W, H = (1600, 720) if not PREVIEW else (800, 360)
SAMPLES = 96 if not PREVIEW else 24
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "app", "src", "main", "assets", "ui", "forge")
if PREVIEW: OUT = os.path.join(os.environ.get("PREVIEW_DIR", OUT), "")
os.makedirs(OUT, exist_ok=True)
random.seed(11)
COAL = 2.6   # the coals' glow

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# --- materials -----------------------------------------------------------------
def mat(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    for n in list(nt.nodes): nt.nodes.remove(n)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m, nt, bsdf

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

def bump(nt, bsdf, height, strength=0.3, dist=0.01):
    b = node(nt, "ShaderNodeBump", Strength=strength, Distance=dist)
    link(nt, height, b.inputs["Height"])
    link(nt, b.outputs[0], bsdf.inputs["Normal"])

def iron_body():
    m, nt, b = mat("iron")
    tc = node(nt, "ShaderNodeTexCoord")
    n1 = node(nt, "ShaderNodeTexNoise", Scale=34.0, Detail=10.0, Roughness=0.66)
    link(nt, tc.outputs["Object"], n1.inputs["Vector"])
    rust = ramp(nt, n1.outputs["Fac"], [(0.6, (0, 0, 0, 1)), (0.72, (0.8, 0.8, 0.8, 1))])
    col = node(nt, "ShaderNodeMix", _data_type="RGBA")
    col.inputs[6].default_value = (0.045, 0.045, 0.05, 1)
    col.inputs[7].default_value = (0.20, 0.075, 0.03, 1)
    link(nt, rust.outputs[0], col.inputs[0])
    link(nt, col.outputs[2], b.inputs["Base Color"])
    met = node(nt, "ShaderNodeMapRange", **{"From Min": 0.0, "From Max": 1.0, "To Min": 0.9, "To Max": 0.1})
    link(nt, rust.outputs[0], met.inputs[0]); link(nt, met.outputs[0], b.inputs["Metallic"])
    rough = node(nt, "ShaderNodeMapRange", **{"To Min": 0.42, "To Max": 0.9})
    link(nt, rust.outputs[0], rough.inputs[0]); link(nt, rough.outputs[0], b.inputs["Roughness"])
    n2 = node(nt, "ShaderNodeTexNoise", Scale=90.0, Detail=4.0)
    link(nt, tc.outputs["Object"], n2.inputs["Vector"])
    bump(nt, b, n2.outputs["Fac"], 0.25, 0.002)
    return m

def iron_face():
    # The anvil's face: worked bright by years of blows, scratched along its length.
    m, nt, b = mat("face")
    tc = node(nt, "ShaderNodeTexCoord")
    mp = node(nt, "ShaderNodeMapping"); mp.inputs["Scale"].default_value = (6.0, 240.0, 240.0)
    link(nt, tc.outputs["Object"], mp.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=6.0, Detail=10.0, Roughness=0.7)
    link(nt, mp.outputs[0], n.inputs["Vector"])
    r = ramp(nt, n.outputs["Fac"], [(0.35, (0.24, 0.24, 0.24, 1)), (0.7, (0.31, 0.31, 0.31, 1))])
    link(nt, r.outputs[0], b.inputs["Roughness"])
    b.inputs["Base Color"].default_value = (0.30, 0.30, 0.32, 1)
    b.inputs["Metallic"].default_value = 1.0
    n2 = node(nt, "ShaderNodeTexNoise", Scale=40.0, Detail=3.0)
    link(nt, tc.outputs["Object"], n2.inputs["Vector"])
    bump(nt, b, n2.outputs["Fac"], 0.08, 0.001)
    return m

def wood(name, dark=1.0, rings=True):
    m, nt, b = mat(name)
    tc = node(nt, "ShaderNodeTexCoord")
    mp = node(nt, "ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1.0, 1.0, 0.08) if rings else (8, 8, 0.4)
    link(nt, tc.outputs["Object"], mp.inputs["Vector"])
    wv = node(nt, "ShaderNodeTexWave", Scale=3.0, Distortion=6.0, Detail=4.0, _wave_type="RINGS" if rings else "BANDS")
    link(nt, mp.outputs[0], wv.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=30.0, Detail=6.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    mix = node(nt, "ShaderNodeMath", _operation="MULTIPLY")
    link(nt, wv.outputs["Fac"], mix.inputs[0]); link(nt, n.outputs["Fac"], mix.inputs[1])
    r = ramp(nt, mix.outputs[0], [(0.0, (0.05 * dark, 0.028 * dark, 0.014 * dark, 1)), (0.5, (0.17 * dark, 0.095 * dark, 0.045 * dark, 1))])
    link(nt, r.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.78
    bump(nt, b, mix.outputs[0], 0.35, 0.004)
    return m

def bricks(name, scale=3.0, mortar=(0.05, 0.045, 0.04), a=(0.20, 0.10, 0.06), c=(0.12, 0.07, 0.05), soot=0.0):
    m, nt, b = mat(name)
    tc = node(nt, "ShaderNodeTexCoord")
    br = node(nt, "ShaderNodeTexBrick", Scale=scale, **{"Mortar Size": 0.018, "Mortar Smooth": 0.3, "Bias": 0.0,
             "Brick Width": 0.5, "Row Height": 0.25})
    br.inputs["Color1"].default_value = (*a, 1); br.inputs["Color2"].default_value = (*c, 1)
    br.inputs["Mortar"].default_value = (*mortar, 1)
    # Walls stand upright: lay the bricks out along the wall (x + y) and up it (z).
    sxyz = node(nt, "ShaderNodeSeparateXYZ"); link(nt, tc.outputs["Object"], sxyz.inputs[0])
    along = node(nt, "ShaderNodeMath", _operation="ADD")
    link(nt, sxyz.outputs[0], along.inputs[0]); link(nt, sxyz.outputs[1], along.inputs[1])
    cxyz = node(nt, "ShaderNodeCombineXYZ")
    link(nt, along.outputs[0], cxyz.inputs[0]); link(nt, sxyz.outputs[2], cxyz.inputs[1])
    link(nt, cxyz.outputs[0], br.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=8.0, Detail=8.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    dirt = node(nt, "ShaderNodeMix", _data_type="RGBA", _blend_type="MULTIPLY")
    dirt.inputs[0].default_value = 1.0
    link(nt, br.outputs["Color"], dirt.inputs[6])
    sr = ramp(nt, n.outputs["Fac"], [(0.3, (0.35, 0.35, 0.35, 1)), (0.7, (1, 1, 1, 1))])
    link(nt, sr.outputs[0], dirt.inputs[7])
    final = dirt
    if soot > 0:
        # Soot climbs the stone from below (the fire's side): darker toward z up.
        sep = node(nt, "ShaderNodeSeparateXYZ"); link(nt, tc.outputs["Object"], sep.inputs[0])
        sm = node(nt, "ShaderNodeMix", _data_type="RGBA")
        sm.inputs[0].default_value = soot
        link(nt, dirt.outputs[2], sm.inputs[6]); sm.inputs[7].default_value = (0.01, 0.009, 0.008, 1)
        final = sm
    link(nt, final.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.92
    hb = node(nt, "ShaderNodeMath", _operation="ADD")
    link(nt, br.outputs["Fac"], hb.inputs[0]); link(nt, n.outputs["Fac"], hb.inputs[1])
    bump(nt, b, hb.outputs[0], 0.6, 0.02)
    return m

def flags():
    m, nt, b = mat("floor")
    tc = node(nt, "ShaderNodeTexCoord")
    v = node(nt, "ShaderNodeTexVoronoi", Scale=3.4, _feature="DISTANCE_TO_EDGE")
    link(nt, tc.outputs["Object"], v.inputs["Vector"])
    n = node(nt, "ShaderNodeTexNoise", Scale=12.0, Detail=10.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    edge = ramp(nt, v.outputs["Distance"], [(0.0, (0, 0, 0, 1)), (0.04, (1, 1, 1, 1))])
    col = node(nt, "ShaderNodeMix", _data_type="RGBA")
    link(nt, edge.outputs[0], col.inputs[0])
    col.inputs[6].default_value = (0.03, 0.026, 0.022, 1)
    stone = ramp(nt, n.outputs["Fac"], [(0.3, (0.05, 0.045, 0.04, 1)), (0.7, (0.12, 0.105, 0.09, 1))])
    link(nt, stone.outputs[0], col.inputs[7])
    link(nt, col.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.85
    hb = node(nt, "ShaderNodeMath", _operation="MULTIPLY")
    link(nt, edge.outputs[0], hb.inputs[0]); link(nt, n.outputs["Fac"], hb.inputs[1])
    bump(nt, b, hb.outputs[0], 0.5, 0.01)
    return m

def coal(glow):
    # Coal: black, broken. Hot coal glows through its cracks.
    m, nt, b = mat("coal%d" % int(glow * 10))
    tc = node(nt, "ShaderNodeTexCoord")
    b.inputs["Base Color"].default_value = (0.012, 0.011, 0.01, 1)
    b.inputs["Roughness"].default_value = 0.6
    if glow > 0:
        # Glowing faces broken by grey ash, the cracks between hottest.
        v = node(nt, "ShaderNodeTexVoronoi", Scale=110.0, _feature="DISTANCE_TO_EDGE")
        link(nt, tc.outputs["Object"], v.inputs["Vector"])
        n = node(nt, "ShaderNodeTexNoise", Scale=60.0, Detail=6.0)
        link(nt, tc.outputs["Object"], n.inputs["Vector"])
        crack = ramp(nt, v.outputs["Distance"], [(0.0, (1.0, 0.42, 0.06, 1)), (0.08, (0.75, 0.07, 0.0, 1)), (0.22, (0.03, 0.002, 0.0, 1))])
        ash = ramp(nt, n.outputs["Fac"], [(0.5, (0.0, 0.0, 0.0, 1)), (0.62, (1, 1, 1, 1))])
        mx = node(nt, "ShaderNodeMix", _data_type="RGBA", _blend_type="MULTIPLY")
        mx.inputs[0].default_value = 1.0
        link(nt, crack.outputs[0], mx.inputs[6]); link(nt, ash.outputs[0], mx.inputs[7])
        link(nt, mx.outputs[2], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = COAL * glow
        ac = ramp(nt, n.outputs["Fac"], [(0.42, (0.02, 0.019, 0.018, 1)), (0.58, (0.008, 0.007, 0.007, 1))])
        link(nt, ac.outputs[0], b.inputs["Base Color"])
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

def water():
    m, nt, b = mat("water")
    b.inputs["Base Color"].default_value = (0.01, 0.012, 0.012, 1)
    b.inputs["Roughness"].default_value = 0.04
    tc = node(nt, "ShaderNodeTexCoord")
    n = node(nt, "ShaderNodeTexNoise", Scale=6.0, Detail=2.0)
    link(nt, tc.outputs["Object"], n.inputs["Vector"])
    bump(nt, b, n.outputs["Fac"], 0.05, 0.01)
    return m

M = {
    "iron": iron_body(), "face": iron_face(), "stump": wood("stump", 1.0, True), "stave": wood("stave", 0.8, False),
    "beam": wood("beam", 0.7, False), "wall": bricks("wall", 2.2, a=(0.13, 0.11, 0.09), c=(0.09, 0.08, 0.07)),
    "hearth": bricks("hearthbrick", 4.0, a=(0.24, 0.10, 0.06), c=(0.15, 0.07, 0.045), soot=0.25),
    "hood": bricks("hood", 4.0, a=(0.10, 0.06, 0.045), c=(0.07, 0.045, 0.035), soot=0.6),
    "floor": flags(), "band": plain("band", (0.04, 0.04, 0.042), 0.5, 0.9), "water": water(),
    "leather": plain("leather", (0.08, 0.04, 0.022), 0.6), "steelgrey": plain("steelgrey", (0.3, 0.3, 0.32), 0.35, 1.0),
    "handle": wood("handle", 1.3, False), "coalc": coal(0.0), "coalw": coal(0.35), "coalh": coal(1.0),
}

# --- mesh helpers --------------------------------------------------------------
def obj_from_bm(bm, name, material, smooth=True):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    o.data.materials.append(material)
    if smooth:
        for p in o.data.polygons: p.use_smooth = True
    return o

def loft(rings, name, material, cap=True):
    # rings: lists of equal-length points, bridged in order (each ring a loop).
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    if cap:
        bm.faces.new(list(reversed(vs[0])))
        bm.faces.new(vs[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return obj_from_bm(bm, name, material)

def rrect(x0, x1, hy, z, r, seg=3):
    # A rounded rectangle in the xy plane at height z, counter-clockwise.
    pts = []
    cs = [(x1 - r, hy - r, 0), (x0 + r, hy - r, 90), (x0 + r, -hy + r, 180), (x1 - r, -hy + r, 270)]
    for cx, cy, a0 in cs:
        for k in range(seg + 1):
            a = math.radians(a0 + 90 * k / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
    return pts

def mod(o, kind, **kw):
    m = o.modifiers.new(kind, kind)
    for k, v in kw.items(): setattr(m, k, v)
    return m

def box(name, c, size, material, bevel=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=c, rotation=rot)
    o = bpy.context.active_object; o.name = name
    o.scale = size
    bpy.ops.object.transform_apply(scale=True)
    o.data.materials.append(material)
    if bevel: mod(o, "BEVEL", width=bevel, segments=3)
    return o

def cyl(name, c, r, h, material, verts=48, rot=(0, 0, 0), bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=c, rotation=rot)
    o = bpy.context.active_object; o.name = name
    o.data.materials.append(material)
    for p in o.data.polygons: p.use_smooth = True
    if bevel: mod(o, "BEVEL", width=bevel, segments=3, limit_method="ANGLE")
    return o

# --- the anvil on its stump ---------------------------------------------------------
STUMP_H = 0.56
A = STUMP_H                     # the anvil's foot
FACE_Z = A + 0.30               # top of the face
stump = cyl("stump", (0.03, 0, STUMP_H / 2), 0.27, STUMP_H, M["stump"], bevel=0.02)
for zb in (0.08, STUMP_H - 0.07):
    cyl("stumpband", (0.03, 0, zb), 0.274, 0.035, M["band"])

body = loft([
    rrect(-0.20, 0.25, 0.125, A + 0.000, 0.02),
    rrect(-0.195, 0.245, 0.12, A + 0.035, 0.02),
    rrect(-0.12, 0.17, 0.075, A + 0.075, 0.02),
    rrect(-0.085, 0.13, 0.05, A + 0.15, 0.02),
    rrect(-0.15, 0.22, 0.058, A + 0.215, 0.015),
    rrect(-0.20, 0.27, 0.064, A + 0.258, 0.01),
], "anvil", M["iron"])
mod(body, "SUBSURF", levels=2, render_levels=2)
# Feet: the four corners stand proud.
for sx in (-1, 1):
    for sy in (-1, 1):
        box("foot", (0.025 + sx * 0.19, sy * 0.10, A + 0.02), (0.09, 0.07, 0.04), M["iron"], 0.012)

face = box("face", (0.045, 0, FACE_Z - 0.021), (0.50, 0.132, 0.042), M["face"], 0.004)
# The hardy hole and the pritchel hole, cut through the heel.
hardy = box("hardy", (0.25, 0, FACE_Z), (0.026, 0.026, 0.12), M["iron"])
pr = cyl("pritchel", (0.19, 0.0, FACE_Z), 0.009, 0.12, M["iron"], verts=16)
for cutter in (hardy, pr):
    b = face.modifiers.new("cut", "BOOLEAN"); b.object = cutter; b.operation = "DIFFERENCE"
    cutter.hide_render = True; cutter.hide_viewport = True
mod(face, "BEVEL", width=0.003, segments=2)

# The horn: a curving cone out to -x, its top flush with the face.
rings = []
for k in range(13):
    t = k / 12
    x = -0.195 - 0.30 * t
    ry = 0.064 * (1 - t) ** 0.9 + 0.005
    rz = 0.070 * (1 - t) ** 0.95 + 0.005
    cz = FACE_Z - 0.004 - rz + 0.018 * t * t
    ring = []
    for j in range(20):
        a = 2 * math.pi * j / 20
        ring.append((x, ry * math.cos(a), cz + rz * math.sin(a)))
    rings.append(ring)
horn = loft(rings, "horn", M["face"])
mod(horn, "SUBSURF", levels=1, render_levels=2)
# The step under the horn's root, down into the body.
loft([rrect(-0.22, -0.16, 0.055, A + 0.2, 0.01), rrect(-0.23, -0.15, 0.06, FACE_Z - 0.04, 0.01)], "step", M["iron"])

# --- the room ------------------------------------------------------------------------
floor = box("floor", (0, 0.5, -0.05), (9, 8, 0.1), M["floor"])
box("backwall", (0, 2.75, 2.0), (9, 0.3, 4.2), M["wall"])
box("leftwall", (-3.2, 0.5, 2.0), (0.3, 8, 4.2), M["wall"])
box("rightwall", (3.2, 0.5, 2.0), (0.3, 8, 4.2), M["wall"])
for x in (-2.2, -0.6, 1.0, 2.6):
    box("beam", (x, 0.5, 3.4), (0.22, 8, 0.25), M["beam"], 0.01)

# The hearth: a waist-high brick table, the fire in a pot on top, a hood above.
HX, HY = 0.0, 2.05
box("hearth", (HX, HY, 0.42), (1.5, 1.05, 0.84), M["hearth"], 0.02)
box("hearthlip", (HX, HY - 0.5, 0.86), (1.56, 0.12, 0.06), M["hearth"], 0.01)
box("ashpit", (HX, HY - 0.50, 0.30), (0.62, 0.06, 0.42), plain("ashpit", (0.002, 0.002, 0.002), 1.0), 0.01)
cyl("firepot", (HX, HY - 0.05, 0.86), 0.36, 0.06, M["band"], verts=40)
# Coals: a heaped bed, hottest in the middle.
bm = None
for i in range(320):
    a = random.random() * 2 * math.pi
    r = 0.36 * math.sqrt(random.random())
    x, y = HX + r * math.cos(a), HY - 0.05 + r * math.sin(a)
    heap = 0.10 * (1 - (r / 0.36) ** 2)
    z = 0.89 + heap * random.uniform(0.6, 1.0)
    s = random.uniform(0.018, 0.04)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=s, location=(x, y, z),
                                          rotation=(random.random() * 3, random.random() * 3, random.random() * 3))
    o = bpy.context.active_object
    o.scale = (random.uniform(0.7, 1.3), random.uniform(0.7, 1.3), random.uniform(0.5, 0.9))
    hot = r < 0.12 or (r < 0.22 and random.random() < 0.35)
    warm = not hot and (r < 0.28 or random.random() < 0.25)
    o.data.materials.append(M["coalh"] if hot else M["coalw"] if warm else M["coalc"])
    o["coal"] = True
# The hood, sooted, and its chimney.
hood_rings = [rrect(-0.85, 0.85, 0.62, 1.30, 0.02), rrect(-0.32, 0.32, 0.30, 2.15, 0.02)]
for r in hood_rings:
    for i, p in enumerate(r): r[i] = (p[0] + HX, p[1] + HY + 0.05, p[2])
hood = loft(hood_rings, "hood", M["hood"], cap=False)
mod(hood, "SOLIDIFY", thickness=0.06)
box("chimney", (HX, HY + 0.12, 3.0), (0.66, 0.62, 1.8), M["hood"])
box("hoodlip", (HX, HY - 0.57, 1.27), (1.76, 0.1, 0.08), M["band"], 0.01)

# Tools hung on a rail on the back wall, right of the hood.
box("rail", (1.55, 2.57, 1.75), (1.4, 0.06, 0.08), M["beam"], 0.01)
for i, x in enumerate((1.0, 1.25, 1.5, 1.8, 2.05)):
    if i % 2 == 0:   # hammers, head down
        cyl("th", (x, 2.52, 1.42), 0.016, 0.55, M["handle"], verts=12)
        box("thh", (x, 2.52, 1.14), (0.12, 0.05, 0.05), M["band"], 0.006)
    else:            # tongs
        for s in (-1, 1):
            o = cyl("tt", (x + s * 0.02, 2.52, 1.35), 0.008, 0.75, M["band"], verts=8, rot=(0, math.radians(s * 3), 0))
# A rack of bar stock leaning on the left wall and a coal heap by the hearth.
for i in range(7):
    cyl("bar", (-1.75 + i * 0.05, 2.45 + random.uniform(-0.04, 0.04), 0.5), 0.012, 1.0, M["band"], verts=8,
        rot=(math.radians(-12 + random.uniform(-3, 3)), math.radians(random.uniform(-5, 5)), 0))
for i in range(160):
    a = random.random() * 2 * math.pi; r = 0.45 * math.sqrt(random.random())
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=random.uniform(0.02, 0.045),
                                          location=(1.25 + r * math.cos(a), 1.75 + r * math.sin(a) * 0.7, 0.03 + 0.2 * (1 - r / 0.45) * random.random()))
    bpy.context.active_object.data.materials.append(M["coalc"])

# A bucket of water by the hearth.
bk = cyl("bucket", (-0.95, 1.2, 0.17), 0.16, 0.34, M["stave"], verts=32)
cyl("buckethoop", (-0.95, 1.2, 0.28), 0.163, 0.025, M["band"], verts=32)
# The quench barrel, to the right of the anvil.
BX, BY = 0.98, 0.18
WATER_Z = 0.64
bar_rings = []
for k in range(9):
    t = k / 8
    r = 0.30 + 0.03 * math.sin(math.pi * t)   # the bulge
    bar_rings.append([(BX + r * math.cos(2 * math.pi * j / 40), BY + r * math.sin(2 * math.pi * j / 40), 0.72 * t) for j in range(40)])
barrel = loft(bar_rings, "barrel", M["stave"], cap=False)
mod(barrel, "SOLIDIFY", thickness=0.025)
for zb in (0.1, 0.36, 0.62):
    r = 0.30 + 0.03 * math.sin(math.pi * zb / 0.72) + 0.006
    cyl("hoop", (BX, BY, zb), r, 0.035, M["band"], verts=40)
w = cyl("water", (BX, BY, WATER_Z), 0.30, 0.01, M["water"], verts=40)
w["water"] = True

# --- lights and the camera --------------------------------------------------------------
def light(name, kind, loc, energy, col, size=0.2, rot=None, spot=None):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy; ld.color = col
    if kind in ("POINT", "SPOT"): ld.shadow_soft_size = size
    if kind == "AREA": ld.size = size
    if spot: ld.spot_size, ld.spot_blend = spot
    o = bpy.data.objects.new(name, ld)
    o.location = loc
    if rot: o.rotation_euler = rot
    scene.collection.objects.link(o)
    return o

fire = light("fire", "POINT", (HX, HY - 0.10, 1.40), 14, (1.0, 0.42, 0.12), 0.25)
fire2 = light("fireglow", "AREA", (HX, HY - 0.55, 1.05), 40, (1.0, 0.36, 0.10), 1.2, rot=(math.radians(-90), 0, 0))
window = light("window", "SPOT", (2.4, 0.9, 3.3), 700, (0.55, 0.68, 1.0), 0.4, spot=(math.radians(32), 0.5))
rim = light("rim", "AREA", (-1.6, 1.4, 2.2), 70, (0.55, 0.68, 1.0), 1.0)
for o, at in ((window, (0.3, -0.1, 0.0)), (rim, (0.0, 0.0, 0.8))):
    e = bpy.data.objects.new("aim", None); e.location = at; scene.collection.objects.link(e)
    c = o.constraints.new("TRACK_TO"); c.target = e; c.track_axis = "TRACK_NEGATIVE_Z"; c.up_axis = "UP_Y"
fill = light("fill", "AREA", (-0.6, -1.6, 2.2), 8, (0.75, 0.62, 0.55), 2.0, rot=(math.radians(55), 0, math.radians(-20)))
world = bpy.data.worlds.new("w"); scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.006, 0.005, 0.005, 1)

# Haze: a thin volume through the room, so the window and the fire throw beams.
haze_m, nt, _ = mat("haze")
for n in list(nt.nodes):
    if n.type == "BSDF_PRINCIPLED": nt.nodes.remove(n)
vol = nt.nodes.new("ShaderNodeVolumePrincipled")
vol.inputs["Density"].default_value = 0.012
vol.inputs["Anisotropy"].default_value = 0.3
nt.links.new(vol.outputs[0], nt.nodes["Material Output"].inputs["Volume"])
haze = box("haze", (0, 0.5, 1.8), (6.2, 7.8, 3.6), haze_m)

cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 24; cam_d.sensor_width = 36
cam = bpy.data.objects.new("cam", cam_d); scene.collection.objects.link(cam)
cam.location = (0.06, -1.02, 1.50)
target = bpy.data.objects.new("target", None); scene.collection.objects.link(target)
target.location = (0.04, 0.6, 0.80)
tr = cam.constraints.new("TRACK_TO"); tr.target = target; tr.track_axis = "TRACK_NEGATIVE_Z"; tr.up_axis = "UP_Y"
cam_d.dof.use_dof = True
cam_d.dof.focus_distance = (Vector((0.05, 0, FACE_Z)) - cam.location).length
cam_d.dof.aperture_fstop = 2.2
scene.camera = cam

# --- the moving pieces (rendered on their own) -----------------------------------------
BAR_L, BAR_R = -0.17, 0.27        # the hot bar's ends on the face
BAR_T = 0.026                      # its thickness
HIT = Vector((0.06, 0.0, FACE_Z + BAR_T))
# Hammer: the head stands on the bar, face down; the handle runs out of its
# side toward the smith's right hand, nearly level at the blow.
hammer = []
hd = HIT + Vector((0, 0, 0.055))
head = box("hammerhead", hd, (0.05, 0.05, 0.11), M["steelgrey"], 0.006)
hammer.append(head)
peen = box("hammerpeen", hd + Vector((0, 0, 0.062)), (0.05, 0.022, 0.016), M["steelgrey"], 0.004)
hammer.append(peen)
grip_dir = Vector((0.62, -0.62, 0.30)).normalized()
hl = 0.40
hc = hd + Vector((0, 0, 0.02)) + grip_dir * (hl / 2 + 0.02)
handle = cyl("hammerhandle", hc, 0.015, hl, M["handle"], verts=16)
handle.rotation_mode = "QUATERNION"
handle.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(grip_dir)
hammer.append(handle)
GRIP = hd + Vector((0, 0, 0.02)) + grip_dir * (hl + 0.02)

def rod(name, p0, p1, r, material):
    d = Vector(p1) - Vector(p0)
    o = cyl(name, (Vector(p0) + Vector(p1)) / 2, r, d.length, material, verts=12)
    o.rotation_mode = "QUATERNION"
    o.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(d.normalized())
    return o

# Tongs: two jaws closed on the bar's left end, a rivet, and the reins
# spreading a little out to the smith's left hand.
tongs = []
jaw = Vector((BAR_L - 0.005, 0, FACE_Z + BAR_T / 2))
reins_dir = Vector((-0.78, -0.42, 0.46)).normalized()
rivet = jaw + Vector((-0.07, 0, 0))
for s_ in (-1, 1):
    tongs.append(rod("tongjaw", jaw + Vector((0.02, 0, s_ * (BAR_T / 2 + 0.006))), rivet + Vector((0, 0, s_ * 0.008)), 0.0075, M["band"]))
    side = Vector((0, 0, s_ * 0.022)) + Vector((0.0, s_ * 0.012, 0))
    tongs.append(rod("tongrein", rivet + Vector((0, 0, s_ * 0.006)), rivet + reins_dir * 0.55 + side, 0.0085, M["band"]))
tongs.append(cyl("tongrivet", rivet, 0.014, 0.03, M["band"], verts=16, rot=(math.radians(90), 0, 0)))
TONG_HAND = rivet + reins_dir * 0.55
# The hot bar's light: an emitter the camera never sees.
bar_m = plain("barglow", (0, 0, 0), emit=(1.0, 0.86, 0.72), strength=5.0)
barlight = box("barlight", ((BAR_L + BAR_R) / 2, 0, FACE_Z + BAR_T / 2), (BAR_R - BAR_L, 0.03, BAR_T), bar_m)
barlight.visible_camera = False

# --- render -------------------------------------------------------------------------------
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 6
scene.cycles.volume_bounces = 0
scene.cycles.volume_step_rate = 4.0 if not PREVIEW else 8.0
scene.render.resolution_x, scene.render.resolution_y = W, H
scene.render.resolution_percentage = 100
# Khronos PBR Neutral keeps the fire's orange (AgX bleaches it to beige).
try:
    scene.view_settings.view_transform = "Khronos PBR Neutral"
except Exception:
    scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = 0.3

coals = [o for o in scene.objects if o.get("coal")]
lights = [fire, fire2, window, rim, fill]

def render(path, fmt="JPEG", transparent=False):
    scene.render.film_transparent = transparent
    s = scene.render.image_settings
    s.file_format = fmt
    s.color_mode = "RGBA" if fmt == "PNG" else "RGB"
    if fmt == "JPEG": s.quality = 88
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("WROTE", path)

def show(objs, on):
    for o in objs: o.hide_render = not on

only = [a for a in sys.argv if a.startswith("only=")]
only = only[0][5:].split(",") if only else ["smithy", "barlight", "hearth", "hammer", "tongs"]

# 1. The room.
show(hammer + tongs, False); show([barlight], False)
if "smithy" in only: render(os.path.join(OUT, "smithy.jpg"))
# 2. The hot bar's light only.
show(lights, False); show([barlight], True)
world.node_tree.nodes["Background"].inputs[0].default_value = (0, 0, 0, 1)
for m in (M["coalh"], M["coalw"]):
    m.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 0.0
scene.render.resolution_percentage = 50
scene.cycles.samples = max(16, SAMPLES // 2)
if "barlight" in only: render(os.path.join(OUT, "barlight.jpg"))
# 3. The coals' light only.
show([barlight], False); show([fire, fire2], True)
M["coalh"].node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = COAL
M["coalw"].node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = COAL * 0.35
if "hearth" in only: render(os.path.join(OUT, "hearth.jpg"))
# 4/5. The hammer and the tongs, cut out, lit as in the room (the room itself
# hidden from the camera but still lighting and shadowing them).
show(lights, True)
scene.render.resolution_percentage = 100
scene.cycles.samples = max(16, SAMPLES * 2 // 3)
world.node_tree.nodes["Background"].inputs[0].default_value = (0.006, 0.005, 0.005, 1)
room = [o for o in scene.objects if o.type == "MESH" and o not in hammer + tongs + [barlight, haze]]
for o in room: o.visible_camera = False
haze.hide_render = True
show(hammer, True)
if "hammer" in only: render(os.path.join(OUT, "hammer.png"), "PNG", True)
show(hammer, False); show(tongs, True)
if "tongs" in only: render(os.path.join(OUT, "tongs.png"), "PNG", True)

# --- layout -------------------------------------------------------------------------------
bpy.context.view_layer.update()
def px(p):
    v = world_to_camera_view(scene, cam, Vector(p))
    return [round(v.x, 5), round(1.0 - v.y, 5)]
layout = {
    "size": [W, H],
    "barLeft": px((BAR_L, 0, FACE_Z + BAR_T / 2)), "barRight": px((BAR_R, 0, FACE_Z + BAR_T / 2)),
    "barTop": px(((BAR_L + BAR_R) / 2, 0, FACE_Z + BAR_T)), "barBottom": px(((BAR_L + BAR_R) / 2, 0, FACE_Z)),
    "barFront": px(((BAR_L + BAR_R) / 2, -0.015, FACE_Z + BAR_T)), "barBack": px(((BAR_L + BAR_R) / 2, 0.015, FACE_Z + BAR_T)),
    "hit": px(HIT), "grip": px(GRIP), "jaw": px(jaw), "tongHand": px(TONG_HAND),
    "hearth": px((HX, HY - 0.05, 1.0)), "hearthEdge": px((HX + 0.4, HY - 0.05, 1.0)),
    "water": px((BX, BY, WATER_Z)), "waterEdge": px((BX + 0.3, BY, WATER_Z)),
    "face": [px((x, y, FACE_Z)) for x, y in ((-0.2, -0.066), (0.295, -0.066), (0.295, 0.066), (-0.2, 0.066))],
}
with open(os.path.join(OUT, "layout.json"), "w") as f: json.dump(layout, f, indent=1)
print("LAYOUT", json.dumps(layout))
