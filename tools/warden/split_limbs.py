"""Separates arms from legs. In the scan's rest pose the hands hang against
the thighs, so the auto-rig (and the weight smoothing after it) gave the
hand, sleeve end and nearby coat a mix of arm AND thigh/hip weights; when
the arm moves those vertices are torn between the two and fly off as
shards. Every vertex influenced by both an arm chain and the leg/hip bones
now keeps only the side that dominates it (the cloth simulation and cape
weights are untouched).
Usage: blender -b -P split_limbs.py -- <in.glb> <out.glb>"""
import bpy, sys
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
N = {g.index: g.name for g in mesh.vertex_groups}
ARM = {i for i, n in N.items() if any(n == s + p for s in ("Left", "Right") for p in ("Arm", "ForeArm", "Hand"))}
LEG = {i for i, n in N.items() if n in ("Hips",) or any(n == s + p for s in ("Left", "Right") for p in ("UpLeg", "Leg", "Foot", "ToeBase"))}
to_arm = to_body = 0
for v in mesh.data.vertices:
    a = sum(g.weight for g in v.groups if g.group in ARM)
    l = sum(g.weight for g in v.groups if g.group in LEG)
    if a < 0.02 or l < 0.02: continue
    drop = LEG if a >= l else ARM
    keep = [(g.group, g.weight) for g in v.groups if g.group not in drop]
    tot = sum(w for _, w in keep)
    if tot < 1e-4: continue
    for g in list(v.groups): mesh.vertex_groups[g.group].remove([v.index])
    for gi, w in keep: mesh.vertex_groups[gi].add([v.index], w / tot, 'REPLACE')
    if a >= l: to_arm += 1
    else: to_body += 1
print("split limbs: %d vertices now arm-only, %d body-only" % (to_arm, to_body))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
