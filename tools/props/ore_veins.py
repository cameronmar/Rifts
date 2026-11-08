"""The ore veins (StoryData::veins): a weathered rock with ore in it, one
model per kind, plus the spent rock a worked-out vein leaves.

  ore_iron.glb   rust-red iron nodules bursting out of grey-brown rock
  ore_steel.glb  blue-grey metallic seams in dark rock
  ore_mana.glb   pale blue crystals growing out of a low rock
  ore_spent.glb  the broken stump, ore chipped out

Each has a small painted atlas: u 0-.55 rock, .55-.8 ore, .8-1 the ore's
bright face. GLBLoader normalises size and base, so only proportions matter.
Run: blender -b -P tools/props/ore_veins.py -- app/src/main/assets/models/game
"""
import math
import os
import random
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise

out_dir = sys.argv[-1]

KINDS = {
    #          rock colour          ore colour            ore highlight
    "iron":  ((0.36, 0.33, 0.29), (0.45, 0.20, 0.09), (0.70, 0.36, 0.14)),
    "steel": ((0.24, 0.24, 0.26), (0.36, 0.43, 0.55), (0.62, 0.74, 0.90)),
    "mana":  ((0.30, 0.30, 0.33), (0.25, 0.62, 0.85), (0.70, 0.93, 1.00)),
    "spent": ((0.34, 0.31, 0.28), (0.26, 0.22, 0.19), (0.40, 0.33, 0.27)),
}


def atlas(name, rock, ore, hi, seed):
    N = 256
    rng = np.random.default_rng(seed)
    u = np.linspace(0, 1, N)[None, :].repeat(N, 0)
    v = np.linspace(0, 1, N)[:, None].repeat(N, 1)
    n1 = rng.random((N, N)).astype(np.float32)
    # Blotchy rock: smoothed noise by a few box blurs.
    blot = rng.random((N // 8, N // 8)).astype(np.float32).repeat(8, 0).repeat(8, 1)
    for _ in range(3):
        blot = (blot + np.roll(blot, 3, 0) + np.roll(blot, -3, 0) + np.roll(blot, 3, 1) + np.roll(blot, -3, 1)) / 5
    shade = 0.75 + 0.35 * blot + 0.12 * n1
    img = np.zeros((N, N, 4), np.float32)
    rock_c = np.array(rock)[None, None, :] * shade[..., None]
    ore_c = np.array(ore)[None, None, :] * (0.8 + 0.4 * n1)[..., None]
    t = np.clip((u - 0.8) / 0.2, 0, 1)[..., None]
    hi_c = np.array(ore)[None, None, :] * (1 - t) + np.array(hi)[None, None, :] * t
    img[..., :3] = np.where((u < 0.55)[..., None], rock_c, np.where((u < 0.8)[..., None], ore_c, hi_c))
    img[..., 3] = 1.0
    im = bpy.data.images.new(name, N, N)
    im.pixels = np.clip(img, 0, 1).ravel()
    im.file_format = "PNG"
    im.pack()
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = im
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.9
    return mat


def rock(bm, uvl, size, seed, flat=0.0, subdiv=4):
    """A lumpy rock sitting on z=0, UVs in the rock band."""
    geom = bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    verts = geom["verts"]
    off = Vector((seed * 3.1, seed * 1.7, seed * 2.3))
    for vt in verts:
        p = vt.co.copy()
        d = 1.0 + 0.34 * noise.noise(p * 1.3 + off) + 0.14 * noise.noise(p * 3.7 + off)
        p = p * d
        p.x *= size[0]; p.y *= size[1]; p.z *= size[2]
        if p.z < -0.15 * size[2]:
            p.z = -0.15 * size[2] - (p.z + 0.15 * size[2]) * 0.1   # a flat foot
        if flat and p.z > size[2] * (1 - flat):
            p.z = size[2] * (1 - flat) + (p.z - size[2] * (1 - flat)) * 0.25   # sheared off (spent)
        vt.co = p
    faces = list({f for vt in verts for f in vt.link_faces})
    for f in faces:
        for loop in f.loops:
            c = loop.vert.co
            # Side-on projection along the face's main axis (no pinch at the top).
            nx, ny = abs(f.normal.x), abs(f.normal.y)
            a, b = (c.y, c.z) if nx > ny else (c.x, c.z)
            if abs(f.normal.z) > 0.8: a, b = c.x, c.y
            loop[uvl].uv = (0.02 + 0.5 * (0.5 + 0.5 * math.sin(a * 1.1)), 0.5 + 0.45 * math.sin(b * 1.3))
    return faces


def surface_points(bm, n, rnd, zmin):
    """Points on the rock (and their normals) from random faces above zmin."""
    faces = [f for f in bm.faces if f.calc_center_median().z > zmin and f.normal.z > -0.2]
    pts = []
    for _ in range(n):
        f = rnd.choice(faces)
        pts.append((f.calc_center_median(), f.normal.copy()))
    return pts


def nodule(bm, uvl, at, normal, r, seed):
    """A half-buried lump of ore, its bright side out."""
    geom = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=r)
    off = Vector((seed, seed * 0.7, seed * 1.3))
    for vt in geom["verts"]:
        p = vt.co * (1.0 + 0.35 * noise.noise(vt.co * 6.0 + off))
        vt.co = at + p - normal * r * 0.35
    for f in {f for vt in geom["verts"] for f in vt.link_faces}:
        out = f.normal.dot(normal)
        for loop in f.loops:
            loop[uvl].uv = (0.6 + 0.35 * max(0.0, out), 0.5)


def crystal(bm, uvl, base, direction, length, r):
    """A six-sided crystal with a pointed tip."""
    d = direction.normalized()
    side = d.orthogonal().normalized()
    other = d.cross(side)
    ring0, ring1 = [], []
    for k in range(6):
        a = 2 * math.pi * k / 6
        o = side * math.cos(a) * r + other * math.sin(a) * r
        ring0.append(bm.verts.new(base + o - d * r))
        ring1.append(bm.verts.new(base + o * 0.85 + d * length * 0.78))
    tip = bm.verts.new(base + d * length)
    for k in range(6):
        a, b = k, (k + 1) % 6
        f = bm.faces.new((ring0[a], ring0[b], ring1[b], ring1[a]))
        for i, loop in enumerate(f.loops):
            loop[uvl].uv = (0.6 + 0.15 * (k % 2), 0.3 + 0.4 * (i // 2))
        f = bm.faces.new((ring1[a], ring1[b], tip))
        for loop in f.loops:
            loop[uvl].uv = (0.95, 0.5)


def build(kind):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rnd = random.Random(hash(kind) & 0xffff)
    seed = {"iron": 1, "steel": 2, "mana": 3, "spent": 4}[kind]
    mat = atlas("ore_" + kind, *KINDS[kind], seed)
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    if kind == "mana":
        rock(bm, uvl, (1.0, 0.9, 0.45), seed)
        bm.normal_update()
        for i in range(9):
            a = 2 * math.pi * i / 9 + rnd.uniform(-0.3, 0.3)
            tilt = 0.25 + 0.45 * (i % 3) / 2
            dirv = Vector((math.cos(a) * tilt, math.sin(a) * tilt, 1.0))
            base = Vector((math.cos(a) * 0.3 * (i % 3), math.sin(a) * 0.3 * (i % 3), 0.25))
            crystal(bm, uvl, base, dirv, rnd.uniform(0.7, 1.5) * (1.2 if i % 3 == 0 else 0.9), rnd.uniform(0.09, 0.15))
    elif kind == "spent":
        rock(bm, uvl, (1.1, 0.95, 0.55), seed, flat=0.45)
        bm.normal_update()
        for at, nrm in surface_points(bm, 5, rnd, 0.0):
            nodule(bm, uvl, at, nrm, rnd.uniform(0.05, 0.09), rnd.random() * 10)
    else:
        rock(bm, uvl, (1.2, 1.0, 1.05), seed)
        bm.normal_update()
        n = 16 if kind == "iron" else 12
        for at, nrm in surface_points(bm, n, rnd, 0.05):
            r = rnd.uniform(0.11, 0.21) if kind == "iron" else rnd.uniform(0.12, 0.2)
            nodule(bm, uvl, at, nrm, r, rnd.random() * 10)
        if kind == "steel":   # seams: long thin lumps along the face
            for at, nrm in surface_points(bm, 6, rnd, 0.2):
                for s in range(4):
                    nodule(bm, uvl, at + Vector((0.13 * s, 0.05 * s, -0.05 * s)), nrm, 0.1, rnd.random() * 10)
    mesh = bpy.data.meshes.new("ore_" + kind)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("ore_" + kind, mesh)
    bpy.context.scene.collection.objects.link(obj)
    mesh.materials.append(mat)
    for p in mesh.polygons:
        p.use_smooth = kind != "mana"
    path = os.path.join(out_dir, "ore_" + kind + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True)
    print("ore_" + kind, len(mesh.polygons), "faces ->", path)


for k in KINDS:
    build(k)
