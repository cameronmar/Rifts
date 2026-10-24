import bpy, sys, collections
argv = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=argv[0])
sc = bpy.context.scene
mesh = [o for o in sc.objects if o.type == 'MESH'][0]; arm = [o for o in sc.objects if o.type == 'ARMATURE'][0]
N = {g.index: g.name for g in mesh.vertex_groups}
edges = [tuple(e.vertices) for e in mesh.data.edges]
def coords():
    dg = bpy.context.evaluated_depsgraph_get(); ev = mesh.evaluated_get(dg); me = ev.to_mesh()
    c = [mesh.matrix_world @ v.co for v in me.vertices]; ev.to_mesh_clear(); return c
arm.data.pose_position = 'REST'; sc.frame_set(0); rest = coords(); arm.data.pose_position = 'POSE'
restlen = [(rest[a] - rest[b]).length for a, b in edges]
worst = [1.0] * len(edges)
for act in bpy.data.actions:
    arm.animation_data.action = act
    try: arm.animation_data.action_slot = act.slots[0]
    except Exception: pass
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    bad = 0
    for f in range(f0, f1 + 1, max(1, (f1 - f0) // 12)):
        sc.frame_set(f); c = coords()
        for i, (a, b) in enumerate(edges):
            if restlen[i] < 1e-4: continue
            r = (c[a] - c[b]).length / restlen[i]
            if r > worst[i]: worst[i] = r
    print("clip %-22s edges stretched >2x so far: %d" % (act.name, sum(1 for w in worst if w > 2)))
# region of bad edges
def region(v):
    p = rest[v]; gs = sorted(mesh.data.vertices[v].groups, key=lambda g: -g.weight)
    dom = N[gs[0].group] if gs else "-"
    zone = "head" if p.z > 1.5 else "shoulders" if p.z > 1.3 else "torso" if p.z > 1.0 else "hips/thigh" if p.z > 0.55 else "lower legs/hem"
    return zone, dom
cnt = collections.Counter()
for i, w in enumerate(worst):
    if w > 2.0: cnt[region(edges[i][0])] += 1
print("TOTAL edges >2x:", sum(cnt.values()), " >4x:", sum(1 for w in worst if w > 4))
for k, n in cnt.most_common(15): print("  ", k, n)
import json; json.dump(worst, open(argv[1], "w"))
