"""The miner's pick (Simulation::updateMining), in the shared weapon
convention (tools/warden/weapon_convention.py --axe): grip at the origin,
haft along +Y, the striking point along +Z (glTF axes). Sized like
bearded_axe.glb so ax_beard_chop holds it the same way.

Built from primitives with a small painted atlas (wood, leather wrap, iron).
Run: blender -b -P tools/props/pickaxe.py -- app/src/main/assets/models/game/pickaxe.glb
"""
import math
import sys

import bmesh
import bpy
import numpy as np

out = sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)

# --- The atlas: u 0-.5 wood, .5-.7 leather, .7-1 iron --------------------------
N = 128
rng = np.random.default_rng(7)
img = np.zeros((N, N, 4), np.float32)
u = np.linspace(0, 1, N)[None, :].repeat(N, 0)
v = np.linspace(0, 1, N)[:, None].repeat(N, 1)
noise = rng.random((N, N)).astype(np.float32)
grain = 0.5 + 0.5 * np.sin(u * 90.0 + np.sin(v * 7.0) * 2.0)
wood = np.stack([0.33 + 0.08 * grain, 0.21 + 0.05 * grain, 0.12 + 0.03 * grain], -1)
leather = np.stack([0.18 + 0.03 * noise, 0.11 + 0.02 * noise, 0.07 + 0.02 * noise], -1)
iron = np.stack([0.30 + 0.10 * noise, 0.30 + 0.10 * noise, 0.32 + 0.10 * noise], -1)
img[..., :3] = np.where((u < 0.5)[..., None], wood, np.where((u < 0.7)[..., None], leather, iron))
img[..., :3] *= (0.85 + 0.15 * noise)[..., None]
img[..., 3] = 1.0
im = bpy.data.images.new("pickaxe_atlas", N, N)
im.pixels = img.ravel()
im.file_format = "PNG"
im.pack()

mat = bpy.data.materials.new("pickaxe")
mat.use_nodes = True
bsdf = mat.node_tree.nodes["Principled BSDF"]
tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
tex.image = im
mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
bsdf.inputs["Roughness"].default_value = 0.7

bm = bmesh.new()
uvl = bm.loops.layers.uv.new("UVMap")


def ring_tube(z0, z1, r0, r1, u0, u1, sides=8):
    """A tube along Blender Z (glTF Y), UVs wrapped into [u0,u1]."""
    rings = []
    for z, r in ((z0, r0), (z1, r1)):
        rings.append([bm.verts.new((r * math.cos(2 * math.pi * k / sides), r * math.sin(2 * math.pi * k / sides), z))
                      for k in range(sides)])
    for k in range(sides):
        a, b = k, (k + 1) % sides
        f = bm.faces.new((rings[0][a], rings[0][b], rings[1][b], rings[1][a]))
        for loop, (uu, vv) in zip(f.loops, ((k, 0), (k + 1, 0), (k + 1, 1), (k, 1))):
            loop[uvl].uv = (u0 + (u1 - u0) * uu / sides, vv)
    for ring, z in ((rings[0], z0), (rings[1], z1)):   # caps
        f = bm.faces.new(ring if z == z1 else list(reversed(ring)))
        for loop in f.loops:
            loop[uvl].uv = (u0 + 0.02, 0.5)


def iron_box(center, half, uv=(0.85, 0.5)):
    cx, cy, cz = center
    hx, hy, hz = half
    vs = [bm.verts.new((cx + sx * hx, cy + sy * hy, cz + sz * hz)) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    for q in quads:
        f = bm.faces.new([vs[i] for i in q])
        for loop in f.loops:
            loop[uvl].uv = uv


def spike(base_y, length, dir_y, w0, h0, w1, h1, droop, segs=5):
    """A tapered square spike out of the head along +-Y, drooping in Z."""
    zc = 0.535
    rings = []
    for s in range(segs + 1):
        t = s / segs
        y = base_y + dir_y * length * t
        z = zc - droop * t * t
        w = w0 + (w1 - w0) * t
        h = h0 + (h1 - h0) * t
        rings.append([bm.verts.new((sx * w, y, z + sz * h)) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    for s in range(segs):
        for k in range(4):
            a, b = k, (k + 1) % 4
            quad = (rings[s][a], rings[s][b], rings[s + 1][b], rings[s + 1][a])
            f = bm.faces.new(quad if dir_y > 0 else tuple(reversed(quad)))
            for loop in f.loops:
                loop[uvl].uv = (0.75 + 0.2 * (s / segs), 0.2 + 0.6 * (k / 4))
    tip = bm.verts.new((0.0, base_y + dir_y * (length + 0.015), zc - droop))
    for k in range(4):
        tri = (rings[-1][k], rings[-1][(k + 1) % 4], tip)
        f = bm.faces.new(tri if dir_y > 0 else tuple(reversed(tri)))
        for loop in f.loops:
            loop[uvl].uv = (0.97, 0.5)


ring_tube(-0.16, 0.60, 0.018, 0.015, 0.0, 0.5)          # the haft
ring_tube(-0.12, 0.06, 0.0215, 0.0215, 0.5, 0.7)        # the leather wrap
iron_box((0.0, 0.0, 0.535), (0.026, 0.03, 0.045))       # the eye round the haft
spike(-0.028, 0.23, -1.0, 0.016, 0.020, 0.004, 0.005, 0.07)   # the pick (glTF +Z: the edge side)
spike(0.028, 0.12, 1.0, 0.022, 0.016, 0.026, 0.004, 0.03)     # the chisel back

mesh = bpy.data.meshes.new("pickaxe")
bm.normal_update()
bm.to_mesh(mesh)
bm.free()
obj = bpy.data.objects.new("pickaxe", mesh)
bpy.context.scene.collection.objects.link(obj)
mesh.materials.append(mat)
for p in mesh.polygons:
    p.use_smooth = False
bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_yup=True, export_apply=True)
print("pickaxe:", len(mesh.polygons), "faces ->", out)
