"""Copies every clip of one rig onto another rig with the same joint names
(Meshy auto-rigs all share one 24-joint skeleton) but different
proportions and rest pose - the female body takes the male Warden's clips.

Each joint keeps the source's rotation away from its rest pose, measured in
armature space, so rolls and rest-angle differences between the two rigs
cancel; bone lengths stay the target's. The hips' travel is scaled by the
ratio of hip heights so root motion (rolls, lunges) covers proportionally
the same ground.

Usage: blender -b -P retarget_clips.py -- <source_with_clips.glb> <target_rigged.glb> <out.glb>
The target's own Meshy clip is dropped; the output holds the target mesh,
its skin and every source clip under the source's names.
"""
import bpy, sys
from mathutils import Matrix

argv = sys.argv[sys.argv.index("--") + 1:]
src_path, dst_path, out = argv[0], argv[1], argv[2]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


def import_rig(path):
    before = set(sc.objects)
    acts = set(bpy.data.actions)
    bpy.ops.import_scene.gltf(filepath=path)
    objs = [o for o in sc.objects if o not in before]
    arm = next(o for o in objs if o.type == 'ARMATURE')
    return arm, objs, [a for a in bpy.data.actions if a not in acts]


src, src_objs, src_actions = import_rig(src_path)
dst, dst_objs, dst_actions = import_rig(dst_path)
for a in dst_actions: bpy.data.actions.remove(a)
for o in src_objs:
    if o.type == 'MESH': bpy.data.objects.remove(o, do_unlink=True)
print("retarget: source", src.name, tuple(src.matrix_world.to_scale()), "target", dst.name, tuple(dst.matrix_world.to_scale()))


def assign(arm, action):
    arm.animation_data_create(); arm.animation_data.action = action
    try: arm.animation_data.action_slot = action.slots[0]
    except Exception: pass


order = []   # parents before children
def walk(b):
    order.append(b.name)
    for c in b.children: walk(c)
for b in dst.data.bones:
    if b.parent is None: walk(b)
names = [n for n in order if n in src.data.bones]
root = order[0]
R_src = {n: src.data.bones[n].matrix_local.copy() for n in names}
R_dst = {n: dst.data.bones[n].matrix_local.copy() for n in order}
# Hip height: the hips' largest rest-translation axis (the rig's up, which
# depends on how the importer oriented the armature).
hs, hd = R_src[root].translation, R_dst[root].translation
axis = max(range(3), key=lambda k: abs(hs[k]))
hip_ratio = hd[axis] / hs[axis]
print("retarget: hip height ratio %.3f (axis %d)" % (hip_ratio, axis))

for action in sorted(src_actions, key=lambda a: a.name):
    f0, f1 = int(action.frame_range[0]), int(action.frame_range[1])
    assign(src, action)
    frames = []
    for f in range(f0, f1 + 1):
        sc.frame_set(f)
        frames.append({n: src.pose.bones[n].matrix.copy() for n in names})
    dst_action = bpy.data.actions.new(action.name)
    dst_action.use_fake_user = True
    assign(dst, dst_action)
    for i, f in enumerate(range(f0, f1 + 1)):
        P = {}
        for n in order:
            b = dst.data.bones[n]
            if n in frames[i]:
                Ps = frames[i][n]
                delta = Ps.to_quaternion() @ R_src[n].to_quaternion().inverted()
                rot = delta @ R_dst[n].to_quaternion()
            else:
                rot = None
            if b.parent is None:
                t = R_dst[n].translation + (frames[i][n].translation - R_src[n].translation) * hip_ratio
            else:
                rel = R_dst[b.parent.name].inverted() @ R_dst[n]
                t = (P[b.parent.name] @ rel).translation
                if rot is None: rot = (P[b.parent.name] @ rel).to_quaternion()
            P[n] = Matrix.Translation(t) @ rot.to_matrix().to_4x4()
            basis = (R_dst[n].inverted() @ P[n]) if b.parent is None else \
                (R_dst[n].inverted() @ R_dst[b.parent.name] @ P[b.parent.name].inverted() @ P[n])
            pb = dst.pose.bones[n]
            pb.rotation_mode = 'QUATERNION'
            loc, q, _ = basis.decompose()
            pb.location = loc if b.parent is None else (0, 0, 0)
            pb.rotation_quaternion = q
            pb.scale = (1, 1, 1)
            pb.keyframe_insert("location", frame=f)
            pb.keyframe_insert("rotation_quaternion", frame=f)
            pb.keyframe_insert("scale", frame=f)
    print("retarget:", action.name, f1 - f0 + 1, "frames")

for o in list(sc.objects):
    if o not in dst_objs: bpy.data.objects.remove(o, do_unlink=True)
for a in src_actions: bpy.data.actions.remove(a)
for a in bpy.data.actions: a.name = a.name.removesuffix(".001")
for o in dst_objs: o.name = o.name.removesuffix(".001")
dst.animation_data.action = None
for pb in dst.pose.bones:
    pb.location = (0, 0, 0); pb.rotation_quaternion = (1, 0, 0, 0); pb.scale = (1, 1, 1)
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("retarget: wrote", out, sorted(a.name for a in bpy.data.actions))
