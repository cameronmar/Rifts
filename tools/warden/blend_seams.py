"""Softens the remaining hard skinning seams (shoulder mantle vs sleeve,
hood vs head, sleeve end vs hip): around every non-cloth edge that the
stretch audit flagged, skin weights are smoothed across part boundaries
over a band a few rings wide, so a lifted arm spreads its stretch across
many edges instead of tearing one. Nothing is cut (cuts leave holes).
Usage: blender -b -P blend_seams.py -- <in.glb> <stretch.json> <out.glb>"""
import bpy, sys, json
argv = sys.argv[sys.argv.index("--") + 1:]
src, worst_json, dst = argv
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
N = {g.index: g.name for g in mesh.vertex_groups}
worst = json.load(open(worst_json))
edges = [tuple(e.vertices) for e in mesh.data.edges]
assert len(edges) == len(worst)
cloth = [0.0] * len(mesh.data.vertices)
ca = mesh.data.color_attributes[0] if mesh.data.color_attributes else None
if ca:
    if ca.domain == 'POINT':
        for i, c in enumerate(ca.data): cloth[i] = max(c.color[0], c.color[1])
    else:
        for li, lp in enumerate(mesh.data.loops): cloth[lp.vertex_index] = max(cloth[lp.vertex_index], ca.data[li].color[0], ca.data[li].color[1])
def is_sword(v):
    gs = mesh.data.vertices[v].groups
    return len(gs) == 1 and N[gs[0].group] == "RightHand" and gs[0].weight > 0.99
fixed = {v for v in range(len(mesh.data.vertices)) if is_sword(v) or cloth[v] > 0.05}
nbr = [[] for _ in mesh.data.vertices]
for a, b in edges:
    nbr[a].append(b); nbr[b].append(a)
seed = set()
for i, (a, b) in enumerate(edges):
    if worst[i] > 2.5 and a not in fixed and b not in fixed: seed.update((a, b))
band = set(seed)
for _ in range(3):
    band |= {n for v in band for n in nbr[v] if n not in fixed}
W = {v.index: {g.group: g.weight for g in v.groups} for v in mesh.data.vertices}
for _ in range(5):
    new = {}
    for v in band:
        ns = [n for n in nbr[v] if n not in fixed] or nbr[v]
        avg = {}
        for n in ns:
            for gi, w in W[n].items(): avg[gi] = avg.get(gi, 0) + w / len(ns)
        mix = {gi: 0.5 * W[v].get(gi, 0) + 0.5 * avg.get(gi, 0) for gi in set(W[v]) | set(avg)}
        top = sorted(mix.items(), key=lambda kv: -kv[1])[:4]
        tot = sum(w for _, w in top)
        new[v] = {gi: w / tot for gi, w in top if w > 1e-4}
    W.update(new)
for v in band:
    vert = mesh.data.vertices[v]
    for g in list(vert.groups): mesh.vertex_groups[g.group].remove([v])
    for gi, w in W[v].items(): mesh.vertex_groups[gi].add([v], w, 'REPLACE')
print("blended seams: %d stretched-edge vertices, band of %d" % (len(seed), len(band)))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
