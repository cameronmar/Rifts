"""The levy carbine (STORYBOARD.md A1.3b/A1.4b): Meshy model (tools/props/carbine/, image + model,
24 credits) re-expressed in the bow convention so it hangs from the BowBack-style back sockets:
centre at the origin, barrel along +Y, the stock's depth (trigger guard side) along +Z, metres,
1.0 m long. Textures cut to 512.

Run: blender -b -P tools/props/carbine.py -- tools/props/carbine/model.glb app/src/main/assets/models/game/carbine.glb
(model.glb and its textures stay on disk only, ~20 MB; the concept image and Meshy task are committed.)
"""
import sys
import bpy
import numpy as np
from mathutils import Matrix, Vector

src, out = sys.argv[-2], sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
objs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
bpy.context.view_layer.objects.active = objs[0]
for o in objs: o.select_set(True)
if len(objs) > 1: bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
me = ob.data
P = np.array([v.co[:] for v in me.vertices])
c = P.mean(0)
w, V = np.linalg.eigh(np.cov((P - c).T))
a0, a1 = V[:, 2], V[:, 1]                      # length, depth (stock height)
s0 = (P - c) @ a0
# The muzzle end is the thin end: the stock is deep. Make +Y point to the muzzle.
lo, hi = s0.min(), s0.max()
depth = np.abs((P - c) @ a1)
if depth[s0 > lo + 0.8 * (hi - lo)].max() > depth[s0 < lo + 0.2 * (hi - lo)].max():
    a0 = -a0; s0 = -s0; lo, hi = s0.min(), s0.max()
# +Z toward the trigger guard / sling (below the barrel): the side the muzzle-end points sit away from.
s1 = (P - c) @ a1
if s1[s0 > lo + 0.8 * (hi - lo)].mean() > 0: a1 = -a1
a2 = np.cross(a0, a1)
mid = c + a0 * (lo + hi) / 2
scale = 1.0 / (hi - lo)
# Rows are Blender X, Y, Z; the export turns Blender Z into glTF +Y and Blender -Y into glTF +Z.
R = np.array([a2, -a1, a0])
M = Matrix.Identity(4)
for i in range(3):
    for j in range(3): M[i][j] = R[i, j] * scale
t = -(R @ mid) * scale
for i in range(3): M[i][3] = t[i]
me.transform(M)
me.update()
print("CARBINE length (model units)", hi - lo, "->1.0 m")
for im in bpy.data.images:
    if im.size[0] > 512: im.scale(512, 512)
    im.pack()
# glTF is Y-up already in Blender's import (Blender Z-up): export with +Y up converts back.
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', use_selection=False, export_yup=True,
                          export_image_format='JPEG', export_jpeg_quality=85)
