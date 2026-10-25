import bpy, sys, json, bmesh
from mathutils.geometry import intersect_point_line
argv = sys.argv[sys.argv.index("--") + 1:]
src, worst_json, dst = argv[0], argv[1], argv[2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE'][0]
mw, aw = mesh.matrix_world, arm.matrix_world
G = {g.name: g.index for g in mesh.vertex_groups}; N = {v: k for k, v in G.items()}
worst = json.load(open(worst_json))
edges = [tuple(e.vertices) for e in mesh.data.edges]
assert len(edges) == len(worst)
def h(b): return aw @ arm.data.bones[b].head_local
legs = []
for s in ("Right", "Left"):
    legs += [(h(s+"UpLeg"), h(s+"Leg"), 0.11), (h(s+"Leg"), h(s+"Foot"), 0.085), (h(s+"Foot"), h(s+"ToeBase"), 0.09)]
def legd(p):
    best = 9
    for a, b, r in legs:
        q, t = intersect_point_line(p, a, b); t = max(0, min(1, t))
        best = min(best, (p - (a + (b - a) * t)).length - r)
    return best
limbs = {G[s+n] for s in ("Right", "Left") for n in ("Arm", "ForeArm", "Hand")}
def part(v):
    gs = v.groups
    if len(gs) == 1 and N[gs[0].group] == "RightHand" and gs[0].weight > 0.99: return "sword"
    if sum(g.weight for g in gs if g.group in limbs) > 0.5: return "arm"
    if legd(mw @ v.co) < 0.04: return "leg"
    return "body"
P = [part(v) for v in mesh.data.vertices]
bad_cross = set(); bad_same = set()
for i, (a, b) in enumerate(edges):
    if worst[i] <= 2.0: continue
    if P[a] != P[b]: bad_cross.add(i)
    else: bad_same.update((a, b))
print("stretched edges across parts:", len(bad_cross), " vertices on stretched same-part edges:", len(bad_same))

# 1. Same part: smooth skin weights with same-part neighbours (sword stays rigid).
nbr = [[] for _ in mesh.data.vertices]
for a, b in edges:
    if P[a] == P[b]: nbr[a].append(b); nbr[b].append(a)
region = set(bad_same)
for v in list(bad_same): region.update(nbr[v])
region = {v for v in region if P[v] != "sword"}
W = {v.index: {g.group: g.weight for g in v.groups} for v in mesh.data.vertices}
for _ in range(6):
    new = {}
    for v in region:
        if not nbr[v]: continue
        avg = {}
        for n in nbr[v]:
            for gi, w in W[n].items(): avg[gi] = avg.get(gi, 0) + w / len(nbr[v])
        mix = {gi: 0.5 * W[v].get(gi, 0) + 0.5 * avg.get(gi, 0) for gi in set(W[v]) | set(avg)}
        top = sorted(mix.items(), key=lambda kv: -kv[1])[:4]
        tot = sum(w for _, w in top)
        new[v] = {gi: w / tot for gi, w in top if w > 1e-4}
    W.update(new)
for v in region:
    vert = mesh.data.vertices[v]
    for g in list(vert.groups): mesh.vertex_groups[g.group].remove([v])
    for gi, w in W[v].items(): mesh.vertex_groups[gi].add([v], w, 'REPLACE')
print("smoothed weights on", len(region), "vertices")

# 2. Across parts: cut the faces using those edges (scan fused separate
# surfaces) - unless NO_CUT is set, in which case blend_seams.py softens
# them instead (cuts leave see-through gaps; measured worse on the sleeves).
import os
if os.environ.get("NO_CUT"): bad_cross = set()
bm = bmesh.new(); bm.from_mesh(mesh.data); bm.edges.ensure_lookup_table()
key = {frozenset(e): i for i, e in enumerate(edges)}
doomed = set()
for e in bm.edges:
    i = key.get(frozenset((e.verts[0].index, e.verts[1].index)))
    if i in bad_cross: doomed.update(e.link_faces)
bmesh.ops.delete(bm, geom=list(doomed), context='FACES_ONLY')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
bm.to_mesh(mesh.data); bm.free()
print("cut", len(doomed), "cross-part faces")
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("EXPORTED")
