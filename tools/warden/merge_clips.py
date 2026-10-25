"""Merges the animations of extra Meshy clip GLBs (same rig) into a base
GLB, optionally adding a left/right-mirrored copy of named clips.
drop:Name removes a clip (e.g. a right-handed source once it is mirrored).
Usage: blender -b -P merge_clips.py -- <base.glb> <out.glb> <clips.glb> [mirror:SrcName=NewName ...] [drop:Name ...]"""
import bpy, sys
argv = sys.argv[sys.argv.index("--") + 1:]
base, out, extra = argv[0], argv[1], argv[2]
mirrors = [a.split(":", 1)[1].split("=") for a in argv[3:] if a.startswith("mirror:")]
drops = [a.split(":", 1)[1] for a in argv[3:] if a.startswith("drop:")]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=base)
sc = bpy.context.scene
arm = [o for o in sc.objects if o.type == 'ARMATURE'][0]
keep = set(sc.objects)
before = set(bpy.data.actions)
bpy.ops.import_scene.gltf(filepath=extra)
new_actions = [a for a in bpy.data.actions if a not in before]
for o in list(sc.objects):
    if o not in keep: bpy.data.objects.remove(o, do_unlink=True)
for a in new_actions: a.use_fake_user = True
print("merged:", [a.name for a in new_actions])

def assign(action):
    arm.animation_data_create(); arm.animation_data.action = action
    try: arm.animation_data.action_slot = action.slots[0]
    except Exception: pass

for src_name, new_name in mirrors:
    src = next(a for a in bpy.data.actions if a.name == src_name)
    f0, f1 = int(src.frame_range[0]), int(src.frame_range[1])
    # Sample the flipped pose of every frame, then key it into a new action.
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode='POSE')
    frames = []
    for f in range(f0, f1 + 1):
        assign(src); sc.frame_set(f)
        bpy.ops.pose.select_all(action='SELECT')
        bpy.ops.pose.copy()
        arm.animation_data.action = None
        bpy.ops.pose.paste(flipped=True)
        frames.append({b.name: (b.location.copy(), b.rotation_quaternion.copy(), b.scale.copy()) for b in arm.pose.bones})
    dst = bpy.data.actions.new(new_name); dst.use_fake_user = True
    assign(dst)
    for i, f in enumerate(range(f0, f1 + 1)):
        for b in arm.pose.bones:
            loc, rot, scl = frames[i][b.name]
            b.location, b.rotation_quaternion, b.scale = loc, rot, scl
            b.keyframe_insert("location", frame=f); b.keyframe_insert("rotation_quaternion", frame=f); b.keyframe_insert("scale", frame=f)
    bpy.ops.object.mode_set(mode='OBJECT')
    arm.animation_data.action = None
    print("mirrored", src_name, "->", new_name, f1 - f0 + 1, "frames")
for name in drops:
    a = bpy.data.actions.get(name)
    if a: bpy.data.actions.remove(a); print("dropped", name)
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("actions out:", sorted(a.name for a in bpy.data.actions))
