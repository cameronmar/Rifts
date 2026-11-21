# The dungeons' halls (docs/DUNGEON_HALLS.md), built by script:
#   blender -b -P tools/dungeons/build_hall.py -- silo|vault
# -> app/src/main/assets/models/game/settlements/dungeon_<theme>.glb
#
# The layout is DungeonHall.h's kFloor (keep the two in step): rooms joined by corridors, ore alcoves,
# the boss's arena at the north end. One mesh, one atlas (GLBLoader reads a single primitive), metres,
# drawn at scale 1. Game x east / z south; Blender x east / y north (y = -z).
#
# Walls face inward only and the Renderer culls back faces, so the wall between the camera and the
# player drops away (the cut-away the silo uses). A black skirt at floor level hides everything outside.
#   silo:  concrete and steel under silo seven, grain spilled from the floors above
#   vault: rough-cut stone, flagstones, timber props and the host's crates
import bpy, bmesh, math, os, random, sys
import numpy as np

THEME = sys.argv[-1] if sys.argv[-1] in ("silo", "vault") else "silo"
random.seed(11 if THEME == "silo" else 23)
rng = np.random.default_rng(11 if THEME == "silo" else 23)
H = 3.6                                   # wall height
CELL = 0.5                                # the boundary grid
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                   "app", "src", "main", "assets", "models", "game", "settlements", "dungeon_%s.glb" % THEME)

FLOOR = [(-7, 37, 7, 51), (-2, 29, 2, 37), (-7, 15, 7, 29), (7, 19, 10, 25), (-2, 7, 2, 15), (-7, -7, 7, 7),
         (7, -3, 10, 3), (-2, -15, 2, -7), (-7, -29, 7, -15), (-10, -25, -7, -19), (-2.5, -35, 2.5, -29),
         (-11, -57, 11, -35)]
ROOMS = [FLOOR[0], FLOOR[2], FLOOR[5], FLOOR[8], FLOOR[11]]

REG = {"wall": (0.0, 0.5, 0.5, 1.0), "floor": (0.0, 0.0, 0.5, 0.5), "glow": (0.75, 0.0, 1.0, 0.25),
       "black": (0.5, 0.0, 0.625, 0.125), "steel": (0.625, 0.0, 0.75, 0.125), "wood": (0.5, 0.125, 0.625, 0.25),
       "sack": (0.625, 0.125, 0.75, 0.25), "trim": (0.5, 0.5, 1.0, 1.0), "grain": (0.5, 0.25, 0.75, 0.5),
       "ore": (0.75, 0.25, 1.0, 0.5)}
N = 1024


def region_px(name):
    u0, v0, u1, v1 = REG[name]
    return int(v0 * N), int(v1 * N), int(u0 * N), int(u1 * N)


def noise(h, w, scale, octaves=3):
    out = np.zeros((h, w)); amp = 1.0; tot = 0.0
    for o in range(octaves):
        s = max(1, int(scale / (2 ** o)))
        g = rng.random((h // s + 2, w // s + 2))
        yi = np.arange(h) / s; xi = np.arange(w) / s
        y0 = yi.astype(int); x0 = xi.astype(int); fy = (yi - y0)[:, None]; fx = (xi - x0)[None, :]
        g = (g[y0][:, x0] * (1 - fy) * (1 - fx) + g[y0 + 1][:, x0] * fy * (1 - fx) +
             g[y0][:, x0 + 1] * (1 - fy) * fx + g[y0 + 1][:, x0 + 1] * fy * fx)
        out += g * amp; tot += amp; amp *= 0.5
    return out / tot


img = np.zeros((N, N, 4)); img[..., 3] = 1.0


def fill(name, fn):
    r0, r1, c0, c1 = region_px(name)
    img[r0:r1, c0:c1, :3] = np.clip(fn(r1 - r0, c1 - c0), 0, 1)


def blocks(h, w, rows, cols, base, jitter, mortar, rough):
    """Stone blocks in courses (or concrete panels): each block its own shade, dark joints, a bevel."""
    yy, xx = np.mgrid[0:h, 0:w]
    bh = h / rows; bw = w / cols
    row = (yy / bh).astype(int)
    off = (row % 2) * bw * 0.5
    col = ((xx + off) / bw).astype(int)
    tone = rng.random((rows + 2, cols + 3))[row, col]
    c = np.array(base)[None, None, :] * (1 - jitter / 2 + jitter * tone)[..., None]
    c *= (0.85 + 0.3 * noise(h, w, 8 if rough else 24))[..., None]
    fy = (yy % bh) / bh; fx = ((xx + off) % bw) / bw
    edge = np.minimum(np.minimum(fy, 1 - fy) * bh, np.minimum(fx, 1 - fx) * bw)
    c *= np.clip(0.55 + edge / 6.0, 0.55, 1.0)[..., None]                    # bevelled edges
    c[fy * bh > bh - 3] *= 1.15                                              # lit top lip
    joint = edge < mortar
    c[joint] = np.array(base) * 0.25
    return c


if THEME == "silo":
    def wall(h, w):
        c = blocks(h, w, 4, 2, (0.50, 0.50, 0.49), 0.12, 2, False)        # poured concrete panels
        yy = np.mgrid[0:h, 0:w][0]
        band = (yy > h * 0.48) & (yy < h * 0.53)                            # a steel band
        c[band] = np.array([0.30, 0.31, 0.33]) * (0.9 + 0.2 * noise(h, w, 4))[band][..., None]
        rust = np.clip(noise(h, w, 16) - 0.55, 0, 1)[..., None] * 2.0 * (yy < h * 0.48)[..., None]
        c = c * (1 - 0.5 * rust) + np.array([0.42, 0.24, 0.12]) * 0.5 * rust
        dust = np.clip(1.0 - yy / (h * 0.12), 0, 1)[..., None]
        return c * (1 - 0.5 * dust) + np.array([0.60, 0.50, 0.30]) * 0.5 * dust
    def floor(h, w):
        c = blocks(h, w, 2, 2, (0.40, 0.39, 0.37), 0.10, 1, False)
        spill = np.clip(noise(h, w, 32) - 0.58, 0, 1)[..., None] * 3.0
        return c * (1 - spill) + np.array([0.70, 0.56, 0.28]) * spill
    TRIM = (0.26, 0.27, 0.29)
else:
    def wall(h, w):
        c = blocks(h, w, 6, 3, (0.42, 0.38, 0.33), 0.35, 3, True)          # rough-cut stone courses
        yy = np.mgrid[0:h, 0:w][0]
        damp = np.clip(1.0 - yy / (h * 0.25), 0, 1)[..., None] * 0.4
        return c * (1 - damp) + np.array([0.18, 0.20, 0.16]) * damp
    def floor(h, w):
        return blocks(h, w, 3, 3, (0.36, 0.33, 0.30), 0.30, 3, True)       # flagstones
    TRIM = (0.30, 0.21, 0.13)

fill("wall", wall)
fill("floor", floor)
fill("trim", lambda h, w: np.array(TRIM)[None, None, :] * (0.8 + 0.4 * noise(h, w, 16))[..., None])
fill("black", lambda h, w: np.full((h, w, 3), 0.01))
fill("steel", lambda h, w: np.array([0.24, 0.25, 0.27])[None, None, :] * (0.85 + 0.3 * noise(h, w, 8))[..., None])
fill("grain", lambda h, w: np.array([0.78, 0.62, 0.30])[None, None, :] * (0.8 + 0.4 * noise(h, w, 3, 2))[..., None])


def wood(h, w):
    yy, xx = np.mgrid[0:h, 0:w]
    c = np.array([0.44, 0.31, 0.19])[None, None, :] * (0.85 + 0.15 * np.sin(yy * 0.6 + 3 * noise(h, w, 16)))[..., None]
    c[(yy % 32) < 2] *= 0.5
    c[:5] *= 0.6; c[-5:] *= 0.6; c[:, :5] *= 0.6; c[:, -5:] *= 0.6
    return c
fill("wood", wood)
fill("sack", lambda h, w: np.array([0.60, 0.53, 0.38])[None, None, :] * (0.85 + 0.3 * noise(h, w, 16))[..., None])


def glow(h, w):
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.hypot((xx - w / 2) / (w / 2), (yy - h / 2) / (h / 2))
    return np.array([1.0, 0.72, 0.32])[None, None, :] * np.clip(1.3 - d, 0.3, 1.0)[..., None]
fill("glow", glow)

# --- geometry -------------------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
image = bpy.data.images.new("dungeon_" + THEME, N, N, alpha=True)
image.pixels.foreach_set(img.astype(np.float32).ravel())
image.file_format = "PNG"; image.pack()
bm = bmesh.new()
uvl = bm.loops.layers.uv.new("UVMap")
INSET = 1.5 / N


def ruv(name, u, v):
    u0, v0, u1, v1 = REG[name]
    return (u0 + INSET + (u1 - u0 - 2 * INSET) * min(max(u, 0), 1), v0 + INSET + (v1 - v0 - 2 * INSET) * min(max(v, 0), 1))


def face(pts, uvs):
    f = bm.faces.new([bm.verts.new(p) for p in pts])
    for loop, uv in zip(f.loops, uvs): loop[uvl].uv = uv


def B(x, z, y=0.0): return (x, -z, y)          # game (x, z) at height y -> Blender


def inside(x, z):
    return any(r[0] <= x <= r[2] and r[1] <= z <= r[3] for r in FLOOR)


# Floor: 4 m tiles so the atlas repeats (faces up).
T = 4.0
for (x0, z0, x1, z1) in FLOOR:
    x = x0
    while x < x1 - 1e-6:
        xe = min(x1, (math.floor(x / T) + 1) * T)
        z = z0
        while z < z1 - 1e-6:
            ze = min(z1, (math.floor(z / T) + 1) * T)
            us = [((x % T) / T), ((xe - 1e-4) % T) / T + 1e-4]
            vs = [((z % T) / T), ((ze - 1e-4) % T) / T + 1e-4]
            face([B(x, z, 0.02), B(x, ze, 0.02), B(xe, ze, 0.02), B(xe, z, 0.02)],
                 [ruv("floor", us[0], vs[0]), ruv("floor", us[0], vs[1]), ruv("floor", us[1], vs[1]), ruv("floor", us[1], vs[0])])
            z = ze
        x = xe

# The black skirt round it all, at floor height.
face([B(-80, -80, 0.0), B(-80, 90, 0.0), B(80, 90, 0.0), B(80, -80, 0.0)], [ruv("black", 0.5, 0.5)] * 4)

# Walls: every edge of the floor's boundary on a half-metre grid, facing in. u runs 2 m to the texture.
xs = np.arange(-12, 12.01, CELL); zs = np.arange(-58, 52.01, CELL)
def cell_in(cx, cz): return inside(cx + CELL / 2, cz + CELL / 2)
walls = []
for cx in xs:
    for cz in zs:
        if not cell_in(cx, cz): continue
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            if cell_in(cx + dx * CELL, cz + dz * CELL): continue
            if dx == 1:  a, b = (cx + CELL, cz), (cx + CELL, cz + CELL)
            if dx == -1: a, b = (cx, cz + CELL), (cx, cz)
            if dz == 1:  a, b = (cx + CELL, cz + CELL), (cx, cz + CELL)
            if dz == -1: a, b = (cx, cz), (cx + CELL, cz)
            walls.append((a, b))
for a, b in walls:
    s = (a[0] + a[1]) * 0.25 % 1.0
    u0, u1 = s, s + CELL * 0.25
    # seen from inside: a, b run with the floor on the left; this order faces the quad inward
    face([B(a[0], a[1], -0.5), B(b[0], b[1], -0.5), B(b[0], b[1], H), B(a[0], a[1], H)],
         [ruv("wall", u0, 0), ruv("wall", u1, 0), ruv("wall", u1, 1), ruv("wall", u0, 1)])
    # a dark lip along the top so the cut-away edge reads as thickness
    face([B(a[0], a[1], H - 0.25), B(b[0], b[1], H - 0.25), B(b[0], b[1], H), B(a[0], a[1], H)],
         [ruv("trim", 0, 0), ruv("trim", 1, 0), ruv("trim", 1, 1), ruv("trim", 0, 1)])


def box(cx, cz, y0, sx, sz, sy, yaw, reg):
    c, s = math.cos(yaw), math.sin(yaw)
    def P(x, z, y): return B(cx + x * c - z * s, cz + x * s + z * c, y)
    hx, hz = sx / 2, sz / 2
    cs = [(-hx, -hz), (-hx, hz), (hx, hz), (hx, -hz)]
    for k in range(4):
        (x0, z0), (x1, z1) = cs[k], cs[(k + 1) % 4]
        face([P(x0, z0, y0), P(x1, z1, y0), P(x1, z1, y0 + sy), P(x0, z0, y0 + sy)],
             [ruv(reg, 0, 0), ruv(reg, 1, 0), ruv(reg, 1, 1), ruv(reg, 0, 1)])
    face([P(*cs[k], y0 + sy) for k in range(4)], [ruv(reg, 0, 0), ruv(reg, 1, 0), ruv(reg, 1, 1), ruv(reg, 0, 1)])


# Pillars in each room's corners, and torches (the Renderer lights them: DungeonHall kTorches).
for (x0, z0, x1, z1) in ROOMS:
    for px, pz in ((x0 + 1.2, z0 + 1.2), (x1 - 1.2, z0 + 1.2), (x0 + 1.2, z1 - 1.2), (x1 - 1.2, z1 - 1.2)):
        box(px, pz, 0.0, 1.0, 1.0, H + 0.4, 0.0, "trim" if THEME == "vault" else "steel")
    for tx, tz in (((x0 + x1) / 2, z0 + 0.15), ((x0 + x1) / 2, z1 - 0.15)):
        box(tx, tz, 1.9, 0.18, 0.18, 0.55, 0.0, "steel")       # the bracket
        box(tx, tz, 2.45, 0.32, 0.32, 0.32, 0.785, "glow")     # the flame

# Each theme's clutter along the walls.
if THEME == "silo":
    for (x0, z0, x1, z1) in ROOMS[:4]:
        box(x0 + 2.6, (z0 + z1) / 2, 0.0, 1.2, 1.2, 1.2, 0.3, "wood")
        box(x0 + 2.4, (z0 + z1) / 2 + 1.5, 0.0, 1.3, 0.8, 0.6, 1.0, "sack")
        box(x0 + 2.4, (z0 + z1) / 2 + 1.5, 0.6, 1.3, 0.8, 0.55, 0.8, "sack")
        box(x1 - 0.45, (z0 + z1) / 2, 0.0, 0.5, z1 - z0 - 4.0, 0.5, 0.0, "steel")   # a pipe run on the east wall
        box(x0 + 3.5, z0 + 3.0, 0.0, 1.6, 1.0, 0.25, 0.4, "grain")                  # a spill
else:
    for (x0, z0, x1, z1) in ROOMS[:4]:
        box(x0 + 2.6, (z0 + z1) / 2, 0.0, 1.2, 1.2, 1.2, 0.3, "wood")
        box(x0 + 2.4, (z0 + z1) / 2 + 1.6, 0.0, 1.0, 1.0, 1.0, 0.9, "wood")
        box(x1 - 2.4, z0 + 2.6, 0.0, 0.8, 0.8, 1.1, 0.0, "wood")                     # a barrel-ish cask
        for zz in (z0 + 0.6, z1 - 0.6):                                               # roof props, either end
            box((x0 + x1) / 2, zz, H - 0.4, x1 - x0, 0.35, 0.35, 0.0, "trim")
# The arena: a raised dais at the far end where the boss waits.
ax0, az0, ax1, az1 = ROOMS[4]
box(0.0, az0 + 3.0, 0.0, 8.0, 3.0, 0.25, 0.0, "trim")

bm.normal_update()
ups = sum(1 for f in bm.faces if f.normal.z > 0.9); downs = sum(1 for f in bm.faces if f.normal.z < -0.9)
print("NORMALS up", ups, "down", downs)
me = bpy.data.meshes.new("dungeon_" + THEME)
bm.to_mesh(me); bm.free()
ob = bpy.data.objects.new("dungeon_" + THEME, me)
bpy.context.scene.collection.objects.link(ob)
mat = bpy.data.materials.new("dungeon_" + THEME); mat.use_nodes = True
nt = mat.node_tree; bsdf = nt.nodes.get("Principled BSDF")
tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = image; tex.interpolation = "Linear"
nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
me.materials.append(mat)
os.makedirs(os.path.dirname(OUT), exist_ok=True)
bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", use_selection=True, export_yup=True,
                          export_image_format="AUTO", export_materials="EXPORT")
print("WROTE", OUT, len(me.polygons), "faces")
