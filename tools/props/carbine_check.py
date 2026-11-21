"""Renders the werewolf (bind pose) from behind with the carbine at Renderer's CarbineBack socket, to check where it hangs.
Run: blender -b -P tools/props/carbine_check.py -- werewolf.glb carbine.glb out.png (from the repo root)."""
import bpy, sys, json, math
import numpy as np
from mathutils import Matrix
ww, carb, out = sys.argv[-3:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=ww)
arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE'][0]
for o in bpy.context.scene.objects:
    if o.type == 'ARMATURE': o.data.pose_position = 'REST'
bpy.ops.import_scene.gltf(filepath=carb)
cobjs = [o for o in bpy.context.selected_objects if o.type == 'MESH']
# socket in glTF space: J @ S ; convert glTF (x,y,z) -> Blender (x,-z,y)
bb = json.load(open('app/src/main/assets/models/game/warden_sockets.json'))['BowBack']['matrix']
S = np.array(bb).reshape(4,4).T
S[:3,:3] *= 0.9; S[0,3] *= 1.3; S[1,3] = 28; S[2,3] = -45
import struct
sys.path.insert(0, 'tools/warden')
from glbio import Glb
g = Glb(ww); sk = g.json['skins'][0]; ib = np.array(g.read(sk['inverseBindMatrices'])).reshape(-1,4,4)
names = [g.json['nodes'][j]['name'] for j in sk['joints']]
J = np.linalg.inv(ib[names.index('Spine02')].T)
M = J @ S
C = np.array([[1,0,0,0],[0,0,-1,0],[0,1,0,0],[0,0,0,1]], float)
Mb = C @ M @ np.linalg.inv(C)
for o in cobjs:
    o.matrix_world = Matrix(Mb.tolist()) @ o.matrix_world
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); bpy.context.scene.collection.objects.link(cam)
cam.location = (1.2, 3.2, 2.2); cam.rotation_euler = (math.radians(80), 0, math.radians(160))
bpy.context.scene.camera = cam
l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'SUN')); bpy.context.scene.collection.objects.link(l); l.rotation_euler=(0.6,0.3,2.5)
bpy.context.scene.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
bpy.context.scene.render.resolution_x = 600; bpy.context.scene.render.resolution_y = 600
bpy.context.scene.render.filepath = out
bpy.ops.render.render(write_still=True)
