# Inside silo seven (the prologue's dungeon), built by script:
#   blender -b -P tools/settlements/silo_inside.py
# -> app/src/main/assets/models/game/settlements/silo_inside.glb
#
# One mesh, one texture atlas (GLBLoader reads a single primitive). Metres,
# not normalised: the Renderer draws it at scale 1 (normalize = false).
# Blender +y is north (the game's -z); the door is on the south wall.
#
# The walls face inward only and the Renderer culls back faces when it draws
# this, so the near wall drops away between the camera and the player (the
# usual cut-away interior) and the far wall stands behind the fight. A black
# skirt round the outside hides the field when the camera is past the wall.
import bpy, bmesh, math, os, random
import numpy as np

R, H = 10.0, 12.0          # inside radius, wall height
CAT_Z, CAT_IN = 6.0, 8.4   # the gantry: height, inner edge
CHUTE = (0.0, 4.5)         # under the roof, north of centre
SEG = 64
random.seed(7)
rng = np.random.default_rng(7)

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                   "app", "src", "main", "assets", "models", "game", "settlements", "silo_inside.glb")

# --- the atlas (UV space, v up) -------------------------------------------
REG = {
    "wall":  (0.0, 0.5, 1.0, 1.0),
    "floor": (0.0, 0.0, 0.5, 0.5),
    "grain": (0.5, 0.25, 0.75, 0.5),
    "grate": (0.75, 0.25, 1.0, 0.5),
    "glow":  (0.75, 0.0, 1.0, 0.25),
    "black": (0.5, 0.0, 0.625, 0.125),
    "steel": (0.625, 0.0, 0.75, 0.125),
    "wood":  (0.5, 0.125, 0.625, 0.25),
    "sack":  (0.625, 0.125, 0.75, 0.25),
}
N = 1024


def region_px(name):
    u0, v0, u1, v1 = REG[name]
    return int(v0 * N), int(v1 * N), int(u0 * N), int(u1 * N)   # rows (bottom up), cols


def noise(h, w, scale, octaves=3):
    out = np.zeros((h, w))
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        s = max(1, int(scale / (2 ** o)))
        g = rng.random((h // s + 2, w // s + 2))
        # bilinear upsample (smooth, not blocky)
        yi = np.arange(h) / s; xi = np.arange(w) / s
        y0 = yi.astype(int); x0 = xi.astype(int); fy = (yi - y0)[:, None]; fx = (xi - x0)[None, :]
        g = (g[y0][:, x0] * (1 - fy) * (1 - fx) + g[y0 + 1][:, x0] * fy * (1 - fx) +
             g[y0][:, x0 + 1] * (1 - fy) * fx + g[y0 + 1][:, x0 + 1] * fy * fx)
        out += g * amp
        tot += amp
        amp *= 0.5
    return out / tot


img = np.zeros((N, N, 4))
img[..., 3] = 1.0

# Wall: galvanised sheet, fine corrugation, panel seams with rivets, rust
# running down from the seams, grain dust low down, a stencilled 7, the ladder
# up to the gantry (north, u = 0.25) and the door (south, u = 0.75).
r0, r1, c0, c1 = region_px("wall")
h, w = r1 - r0, c1 - c0
yy, xx = np.mgrid[0:h, 0:w]
base = np.array([0.46, 0.48, 0.50])
shade = 1.0 + 0.10 * np.sin(xx * 2 * np.pi / 6.0) + 0.10 * (noise(h, w, 32) - 0.5)
wall = base[None, None, :] * shade[..., None]
seam_rows = [int(h * k / 8) for k in range(1, 8)]
rust = np.zeros((h, w))
for sr in seam_rows:
    wall[max(0, sr - 1):sr + 1] *= 0.55
    for cx in range(4, w, 16):
        wall[sr + 2:sr + 4, cx:cx + 2] *= 0.6
    # streaks: random columns, running down (rows decrease) from the seam
    for _ in range(18):
        cx = random.randrange(w); ln = random.randint(10, 60); wd = random.randint(1, 3)
        for k in range(ln):
            rr = sr - k
            if rr < 0: break
            rust[rr, cx:cx + wd] = np.maximum(rust[rr, cx:cx + wd], 1.0 - k / ln)
rustc = np.array([0.45, 0.25, 0.12])
wall = wall * (1 - 0.6 * rust[..., None]) + rustc * 0.6 * rust[..., None]
dust = np.clip(1.0 - yy / (h * 0.14), 0, 1)[..., None]              # grain dust at the foot
wall = wall * (1 - 0.55 * dust) + np.array([0.62, 0.52, 0.30]) * 0.55 * dust
wall *= (0.70 + 0.30 * np.clip(1.0 - (yy - h * 0.6) / (h * 0.4), 0, 1))[..., None] * 1.0  # dimmer up top
wall *= np.clip(0.75 + 0.25 * (yy / h * 3.0), 0.75, 1.0)[..., None]                       # and right at the floor
# stencilled 7, high on the north-west wall
def block(rows, cols, col):
    a0, a1 = rows; b0, b1 = cols
    wall[max(0, a0):min(h, a1), max(0, b0):min(w, b1)] = col
seven = np.array([0.78, 0.74, 0.62]) * 0.85
sx, sy = int(w * 0.17), int(h * 0.62)
block((sy + 80, sy + 96), (sx, sx + 60), seven)                         # the bar
for k in range(80):                                                      # the stroke down
    cc = sx + 60 - int(k * 0.45)
    block((sy + k, sy + k + 2), (cc - 14, cc), seven)
# the ladder: two rails, rungs every ~0.3 m, floor to gantry
lx, top = int(w * 0.25), int(h * CAT_Z / H) + 8
ladder = np.array([0.22, 0.22, 0.24])
block((0, top), (lx - 7, lx - 5), ladder); block((0, top), (lx + 5, lx + 7), ladder)
for rr in range(6, top, 13): block((rr, rr + 2), (lx - 6, lx + 6), ladder)
# the door: a dark frame, ajar, moonlight in the gap
dx0, dx1, dtop = int(w * 0.75) - 22, int(w * 0.75) + 22, int(h * 2.4 / H)
block((0, dtop), (dx0, dx1), np.array([0.20, 0.21, 0.22]))
block((0, dtop - 3), (dx0 + 3, dx1 - 3), np.array([0.30, 0.31, 0.33]))
block((0, dtop - 3), (dx1 - 10, dx1 - 3), np.array([0.55, 0.60, 0.78]))
img[r0:r1, c0:c1, :3] = np.clip(wall, 0, 1)

# Floor: dusty concrete; a pale pool under the roof hatch (the tear's light),
# grain spilled round the heap, moonlight in from the door, dark at the wall.
r0, r1, c0, c1 = region_px("floor")
h, w = r1 - r0, c1 - c0
yy, xx = np.mgrid[0:h, 0:w]
px = (xx + 0.5) / w * 2 * R - R        # metres, Blender x
py = (yy + 0.5) / h * 2 * R - R        # metres, Blender y (north up)
rad = np.hypot(px, py)
floor = np.array([0.40, 0.39, 0.37])[None, None, :] * (0.85 + 0.3 * noise(h, w, 24))[..., None]
cracks = noise(h, w, 6, 2) > 0.80
floor[cracks] *= 0.8
gx, gy = CHUTE
gd = np.hypot(px - gx, py - gy)
spill = np.clip(1.0 - (gd - 3.5) / 4.0, 0, 1) * (noise(h, w, 4, 2) * 0.6 + 0.6)
spill = np.clip(spill, 0, 1)[..., None]
floor = floor * (1 - spill) + np.array([0.70, 0.56, 0.28]) * spill
pool = np.exp(-(rad / 5.5) ** 2)[..., None]
floor = floor * (1 + 0.55 * pool) + np.array([0.10, 0.14, 0.10]) * pool
door = np.clip(1.0 - np.abs(px) / (1.2 + (-py - 7.0) * 0.25), 0, 1) * np.clip((-py - 6.0) / 3.0, 0, 1)
floor = floor * (1 - 0.5 * door[..., None]) + np.array([0.50, 0.56, 0.75]) * 0.5 * door[..., None]
floor *= np.clip(1.15 - np.clip(rad - 8.0, 0, 3) * 0.18, 0, 1.2)[..., None]
img[r0:r1, c0:c1, :3] = np.clip(floor, 0, 1)

def fill(name, fn):
    r0, r1, c0, c1 = region_px(name)
    hh, ww = r1 - r0, c1 - c0
    img[r0:r1, c0:c1, :] = fn(hh, ww)

def grain(hh, ww):
    n = noise(hh, ww, 3, 2)
    c = np.array([0.80, 0.64, 0.32])[None, None, :] * (0.8 + 0.4 * n)[..., None]
    return np.dstack([c, np.ones((hh, ww))])
fill("grain", grain)

def grate(hh, ww):
    yy, xx = np.mgrid[0:hh, 0:ww]
    bar = ((xx % 16) < 4) | ((yy % 16) < 4)
    edge = (xx < 6) | (xx >= ww - 6) | (yy < 6) | (yy >= hh - 6)
    solid = bar | edge
    c = np.array([0.33, 0.34, 0.36])[None, None, :] * (0.85 + 0.3 * noise(hh, ww, 8))[..., None]
    return np.dstack([c, solid.astype(float)])
fill("grate", grate)

def glow(hh, ww):
    yy, xx = np.mgrid[0:hh, 0:ww]
    streak = 0.75 + 0.25 * np.sin(xx * 0.9) * np.sin(xx * 0.37 + 1.0)
    c = np.array([1.0, 0.86, 0.50])[None, None, :] * (streak * (0.9 + 0.2 * noise(hh, ww, 4)))[..., None]
    return np.dstack([np.clip(c, 0, 1), np.ones((hh, ww))])
fill("glow", glow)
fill("black", lambda hh, ww: np.dstack([np.full((hh, ww, 3), 0.01), np.ones((hh, ww))]))
fill("steel", lambda hh, ww: np.dstack([np.array([0.24, 0.25, 0.27])[None, None, :] * (0.9 + 0.2 * noise(hh, ww, 8))[..., None], np.ones((hh, ww))]))

def wood(hh, ww):
    yy, xx = np.mgrid[0:hh, 0:ww]
    grainl = 0.85 + 0.15 * np.sin(yy * 0.6 + 3 * noise(hh, ww, 16))
    c = np.array([0.46, 0.33, 0.20])[None, None, :] * grainl[..., None]
    plank = (yy % 32) < 2
    c[plank] *= 0.5
    c[:6] *= 0.6; c[-6:] *= 0.6; c[:, :6] *= 0.6; c[:, -6:] *= 0.6
    return np.dstack([c, np.ones((hh, ww))])
fill("wood", wood)

def sack(hh, ww):
    yy, xx = np.mgrid[0:hh, 0:ww]
    weave = 0.9 + 0.1 * ((xx + yy) % 4 < 2)
    c = np.array([0.62, 0.55, 0.40])[None, None, :] * (weave * (0.85 + 0.3 * noise(hh, ww, 16)))[..., None]
    return np.dstack([c, np.ones((hh, ww))])
fill("sack", sack)

# --- geometry ---------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
image = bpy.data.images.new("silo_inside", N, N, alpha=True)
image.pixels.foreach_set(img.astype(np.float32).ravel())
image.file_format = "PNG"
image.pack()

bm = bmesh.new()
uvl = bm.loops.layers.uv.new("UVMap")
INSET = 1.5 / N


def ruv(name, u, v):
    """u, v in 0..1 inside the region -> atlas UV (inset against bleeding)."""
    u0, v0, u1, v1 = REG[name]
    return (u0 + INSET + (u1 - u0 - 2 * INSET) * min(max(u, 0), 1),
            v0 + INSET + (v1 - v0 - 2 * INSET) * min(max(v, 0), 1))


def face(pts, uvs):
    vs = [bm.verts.new(p) for p in pts]
    f = bm.faces.new(vs)
    for loop, uv in zip(f.loops, uvs):
        loop[uvl].uv = uv
    return f


def quad2(pts, uvs):   # both sides (the gantry grating, rails)
    face(pts, uvs)
    face(list(reversed(pts)), list(reversed(uvs)))


def ang(i): return 2 * math.pi * i / SEG


# floor (faces up): planar
for i in range(SEG):
    a, b = ang(i), ang(i + 1)
    pts = [(0, 0, 0.02), (R * math.cos(a), R * math.sin(a), 0.02), (R * math.cos(b), R * math.sin(b), 0.02)]
    face(pts, [ruv("floor", (p[0] + R) / (2 * R), (p[1] + R) / (2 * R)) for p in pts])

# black skirt outside the wall (faces up)
for i in range(SEG):
    a, b = ang(i), ang(i + 1)
    r2 = R + 60
    pts = [(R * math.cos(a), R * math.sin(a), 0.03), (r2 * math.cos(a), r2 * math.sin(a), 0.03),
           (r2 * math.cos(b), r2 * math.sin(b), 0.03), (R * math.cos(b), R * math.sin(b), 0.03)]
    face(pts, [ruv("black", 0.5, 0.5)] * 4)

# wall, facing in (seen from inside: counter-clockwise from the centre)
for i in range(SEG):
    a, b = ang(i), ang(i + 1)
    pa, pb = (R * math.cos(a), R * math.sin(a)), (R * math.cos(b), R * math.sin(b))
    ua, ub = i / SEG, (i + 1) / SEG
    pts = [(pa[0], pa[1], -1.0), (pa[0], pa[1], H), (pb[0], pb[1], H), (pb[0], pb[1], -1.0)]
    face(pts, [ruv("wall", ua, 0), ruv("wall", ua, 1), ruv("wall", ub, 1), ruv("wall", ub, 0)])

# roof cone, facing down/in, an open hatch at the top
RT, HT = 1.6, H + 3.5
for i in range(SEG):
    a, b = ang(i), ang(i + 1)
    pts = [(R * math.cos(a), R * math.sin(a), H), (RT * math.cos(a), RT * math.sin(a), HT),
           (RT * math.cos(b), RT * math.sin(b), HT), (R * math.cos(b), R * math.sin(b), H)]
    face(pts, [ruv("wall", i / SEG, 0.95), ruv("wall", i / SEG, 0.99), ruv("wall", (i + 1) / SEG, 0.99), ruv("wall", (i + 1) / SEG, 0.95)])

# the gantry: grating (both sides), a hand rail on its inner edge, posts -
# round the north wall only (the far side from the camera, which looks
# north), so it never hangs between the camera and the fight.
GANTRY = range(SEG * 2 // 24, SEG * 10 // 24)   # 30..150 degrees
for i in GANTRY:
    a, b = ang(i), ang(i + 1)
    ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
    quad2([(CAT_IN * ca, CAT_IN * sa, CAT_Z), (R * ca, R * sa, CAT_Z), (R * cb, R * sb, CAT_Z), (CAT_IN * cb, CAT_IN * sb, CAT_Z)],
          [ruv("grate", 0, 0), ruv("grate", 1, 0), ruv("grate", 1, 1), ruv("grate", 0, 1)])
    # edge band under the grating
    quad2([(CAT_IN * ca, CAT_IN * sa, CAT_Z - 0.18), (CAT_IN * ca, CAT_IN * sa, CAT_Z), (CAT_IN * cb, CAT_IN * sb, CAT_Z), (CAT_IN * cb, CAT_IN * sb, CAT_Z - 0.18)],
          [ruv("steel", 0, 0), ruv("steel", 0, 1), ruv("steel", 1, 1), ruv("steel", 1, 0)])
    for z0 in (CAT_Z + 1.0, CAT_Z + 0.5):   # rail and mid rail
        quad2([(CAT_IN * ca, CAT_IN * sa, z0 - 0.06), (CAT_IN * ca, CAT_IN * sa, z0), (CAT_IN * cb, CAT_IN * sb, z0), (CAT_IN * cb, CAT_IN * sb, z0 - 0.06)],
              [ruv("steel", 0, 0), ruv("steel", 0, 1), ruv("steel", 1, 1), ruv("steel", 1, 0)])


def box(cx, cy, z0, sx, sy, sz, yaw, reg, tiles=1.0):
    c, s = math.cos(yaw), math.sin(yaw)
    def P(x, y, z): return (cx + x * c - y * s, cy + x * s + y * c, z)
    hx, hy = sx / 2, sy / 2
    corners = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    for k in range(4):   # sides, facing out
        (x0, y0), (x1, y1) = corners[k], corners[(k + 1) % 4]
        face([P(x0, y0, z0), P(x1, y1, z0), P(x1, y1, z0 + sz), P(x0, y0, z0 + sz)],
             [ruv(reg, 0, 0), ruv(reg, 1, 0), ruv(reg, 1, 1), ruv(reg, 0, 1)])
    face([P(*corners[k], z0 + sz) for k in range(4)], [ruv(reg, 0, 0), ruv(reg, 1, 0), ruv(reg, 1, 1), ruv(reg, 0, 1)])


for i in range(GANTRY.start, GANTRY.stop + 1, 4):   # posts round the rail
    a = ang(i)
    box(CAT_IN * math.cos(a), CAT_IN * math.sin(a), CAT_Z, 0.07, 0.07, 1.0, a, "steel")
for i in range(GANTRY.start + 2, GANTRY.stop, 6):   # brackets under the gantry
    a = ang(i)
    r = (CAT_IN + R) / 2
    box(r * math.cos(a), r * math.sin(a), CAT_Z - 0.5, R - CAT_IN, 0.08, 0.32, a, "steel")

# the chute: a pipe from the hatch down to a spout over the heap
gx, gy = CHUTE
def tube(cx, cy, r0, r1, z0, z1, reg, out=True, n=16):
    for i in range(n):
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        pts = [(cx + r0 * math.cos(a), cy + r0 * math.sin(a), z0), (cx + r0 * math.cos(b), cy + r0 * math.sin(b), z0),
               (cx + r1 * math.cos(b), cy + r1 * math.sin(b), z1), (cx + r1 * math.cos(a), cy + r1 * math.sin(a), z1)]
        uvs = [ruv(reg, i / n, 0), ruv(reg, (i + 1) / n, 0), ruv(reg, (i + 1) / n, 1), ruv(reg, i / n, 1)]
        if out: face(pts, uvs)
        else: face(list(reversed(pts)), list(reversed(uvs)))
tube(gx * 0.4, gy * 0.4, 0.55, 0.55, 9.0, HT + 0.5, "steel")          # down from the hatch, leaning
tube(gx * 0.4, gy * 0.4, 0.55, 0.55, 9.0, HT + 0.5, "steel", out=False)
# the bend: a slanted run from under the hatch to over the heap
bm.verts.ensure_lookup_table()
for i in range(16):
    a, b = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
    def ring(cx, cy, z, ang_): return (cx + 0.55 * math.cos(ang_), cy + 0.55 * math.sin(ang_), z)
    pts = [ring(gx * 0.4, gy * 0.4, 9.0, a), ring(gx * 0.4, gy * 0.4, 9.0, b), ring(gx, gy, 7.6, b), ring(gx, gy, 7.6, a)]
    face(list(reversed(pts)), [ruv("steel", 0, 0)] * 4)
    face(pts, [ruv("steel", 0, 0)] * 4)
tube(gx, gy, 0.85, 0.55, 7.0, 7.6, "steel")                              # the spout, flared
tube(gx, gy, 0.85, 0.55, 7.0, 7.6, "steel", out=False)
# grain pouring: a glowing column, crossed sheets inside a thin tube
tube(gx, gy, 0.45, 0.35, 0.6, 7.0, "glow")
for k in range(2):
    a = k * math.pi / 2
    c, s = math.cos(a) * 0.4, math.sin(a) * 0.4
    quad2([(gx - c, gy - s, 0.6), (gx + c, gy + s, 0.6), (gx + c, gy + s, 7.0), (gx - c, gy - s, 7.0)],
          [ruv("glow", 0, 0), ruv("glow", 1, 0), ruv("glow", 1, 1), ruv("glow", 0, 1)])

# the grain heap under the spout: a low lumpy cone
HR, HH = 4.2, 1.1
rings = 8
grid = []
for j in range(rings + 1):
    rr = HR * j / rings
    row = []
    for i in range(32):
        a = 2 * math.pi * i / 32
        x, y = gx + rr * math.cos(a), gy + rr * math.sin(a)
        if math.hypot(x, y) > R - 0.3:   # flatten against the wall
            k = (R - 0.3) / math.hypot(x, y); x, y = x * k, y * k
        t = 1 - j / rings
        z = max(0.05, 0.05 + HH * (t ** 1.6) + (0.08 * math.sin(a * 5 + j) * (j > 0 and j < rings)))
        row.append((x, y, z))
    grid.append(row)
for j in range(rings):
    for i in range(32):
        p = [grid[j][i], grid[j + 1][i], grid[j + 1][(i + 1) % 32], grid[j][(i + 1) % 32]]
        face(p, [ruv("grain", (q[0] - gx + HR) / (2 * HR), (q[1] - gy + HR) / (2 * HR)) for q in p])

# crates by the east wall, sacks by the heap
box(7.0, -4.0, 0.0, 1.2, 1.2, 1.2, 0.3, "wood")
box(7.6, -2.6, 0.0, 1.2, 1.2, 1.2, 0.1, "wood")
box(7.2, -3.4, 1.2, 1.1, 1.1, 1.1, 0.5, "wood")
box(-6.8, 3.0, 0.0, 1.3, 0.8, 0.6, 1.0, "sack")
box(-7.2, 2.0, 0.0, 1.3, 0.8, 0.6, 0.6, "sack")
box(-7.0, 2.5, 0.6, 1.3, 0.8, 0.55, 0.8, "sack")
box(-6.0, -6.0, 0.0, 1.0, 1.0, 1.0, 0.7, "wood")

me = bpy.data.meshes.new("silo_inside")
bm.to_mesh(me)
bm.free()
ob = bpy.data.objects.new("silo_inside", me)
bpy.context.scene.collection.objects.link(ob)

mat = bpy.data.materials.new("silo_inside")
mat.use_nodes = True
nt = mat.node_tree
bsdf = nt.nodes.get("Principled BSDF")
tex = nt.nodes.new("ShaderNodeTexImage")
tex.image = image
tex.interpolation = "Linear"
nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
me.materials.append(mat)

os.makedirs(os.path.dirname(OUT), exist_ok=True)
bpy.ops.object.select_all(action="DESELECT")
ob.select_set(True)
bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", use_selection=True, export_yup=True,
                          export_image_format="AUTO", export_materials="EXPORT")
print("WROTE", OUT, len(me.polygons), "faces")
