import bpy, sys, bmesh
from mathutils import Vector
from mathutils.geometry import intersect_point_line
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
mesh = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
arm = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE'][0]
mw, aw = mesh.matrix_world, arm.matrix_world
G = {g.name: g.index for g in mesh.vertex_groups}; N = {v: k for k, v in G.items()}
def head(b): return aw @ arm.data.bones[b].head_local
def tip(b, scale):
    h = aw @ arm.data.bones[b].head_local; t = aw @ arm.data.bones[b].tail_local
    return h + (t - h).normalized() * scale
arm_tubes = {}
for s in ("Right", "Left"):
    sh, up, fo, ha = head(s+"Arm"), head(s+"ForeArm"), head(s+"Hand"), head(s+"Hand")
    fingertip = tip(s+"Hand", 0.24)
    # Upper arm is tight: the shoulder cape wraps it, and should follow the
    # collarbone rather than swing up with the arm.
    arm_tubes[s] = [(sh, fo, 0.055), (fo, ha, 0.08), (ha, fingertip, 0.095)]
shoulder_z = min(head("RightArm").z, head("LeftArm").z)
limb = {s: {G[s+n] for n in ("Arm", "ForeArm", "Hand") if s+n in G} for s in ("Right", "Left")}
def tube_seg(p, s):
    # index of the nearest arm segment: 0 upper arm, 1 forearm, 2 hand
    best, idx = 9, 0
    for i, (a, b, r) in enumerate(arm_tubes[s]):
        q, t = intersect_point_line(p, a, b); t = max(0, min(1, t))
        d = (p - (a + (b - a) * t)).length - r
        if d < best: best, idx = d, i
    return idx
def tube_dist(p, s):
    best = 9
    for a, b, r in arm_tubes[s]:
        q, t = intersect_point_line(p, a, b); t = max(0, min(1, t))
        off = p - (a + (b - a) * t)
        d = off.length - r
        # With the arms hanging in the rest pose, the cape's side panels sit
        # right behind them (+Y is behind the character) - geometry that far
        # behind the arm's axis is cape, not sleeve.
        if off.y > 0.065: d = max(d, 0.5)
        best = min(best, d)
    return best
rh = G["RightHand"]
# Arm influence is kept only on the sleeves/hands/fingers themselves: full
# inside the tube around the arm bones, fading to none kBlend outside it.
# Everything else the auto-rig hung off the arms - the shoulder mantle and
# the whole upper cape - is handed to the torso (clavicle above the
# armpits, upper spine below), so raising an arm can no longer drag cape
# along with the hand.
kBlend = 0.03
armpit_z = shoulder_z - 0.10
# Small separate pieces sitting on a hand/arm (fingers, glove trim) stay
# wholly with it, so they can't be split and left floating.
_bm = bmesh.new(); _bm.from_mesh(mesh.data); _bm.verts.ensure_lookup_table()
keep_with_arm = {}; _seen = set()
for v0 in _bm.verts:
    if v0.index in _seen: continue
    comp = [v0.index]; _seen.add(v0.index); st = [v0]
    while st:
        c = st.pop()
        for e in c.link_edges:
            o = e.other_vert(c)
            if o.index not in _seen: _seen.add(o.index); comp.append(o.index); st.append(o)
    if len(comp) > 400: continue
    for s_ in ("Right", "Left"):
        lw = sum(g.weight for i in comp for g in mesh.data.vertices[i].groups if g.group in limb[s_]) / len(comp)
        cen = sum((mw @ mesh.data.vertices[i].co for i in comp), Vector()) / len(comp)
        if lw > 0.5 and tube_dist(cen, s_) < -0.04:   # centred on the arm itself, not hanging beside it
            for i in comp: keep_with_arm[i] = s_
_bm.free()
print("small arm pieces kept with the arm:", len(keep_with_arm), "verts")
true_arm = set(); stripped = set()
for v in mesh.data.vertices:
    gs = v.groups
    if len(gs) == 1 and gs[0].group == rh and gs[0].weight > 0.99: continue        # rigid sword
    if v.index in keep_with_arm:
        true_arm.add(v.index); continue
    p = mw @ v.co
    for s in ("Right", "Left"):
        lw = sum(g.weight for g in v.groups if g.group in limb[s])
        if lw <= 0: continue
        d = tube_dist(p, s)
        keep = 1.0 if d <= 0.0 else max(0.0, 1.0 - d / kBlend)
        if keep >= 1.0:
            if lw > 0.5: true_arm.add(v.index)
            if tube_seg(p, s) >= 1 and lw < 0.999:
                # Sleeve below the elbow: follow the arm only - torso weight
                # here just stretches the sleeve toward the body.
                old = [(g.group, g.weight) for g in v.groups if g.group in limb[s]]
                tot = sum(w for _, w in old)
                for g in list(v.groups): mesh.vertex_groups[g.group].remove([v.index])
                for gidx, w in old: mesh.vertex_groups[gidx].add([v.index], w / tot, 'REPLACE')
                true_arm.add(v.index)
            continue
        moved = lw * (1.0 - keep)
        old = [(g.group, g.weight) for g in v.groups]
        for gidx, _ in old: mesh.vertex_groups[gidx].remove([v.index])
        acc = {}
        for gidx, w in old: acc[gidx] = acc.get(gidx, 0.0) + (w * keep if gidx in limb[s] else w)
        if p.z > armpit_z:
            # Shoulder cape: mostly the upper spine, a little collarbone for a shrug.
            acc[G["Spine"]] = acc.get(G["Spine"], 0.0) + moved * 0.75
            acc[G[s + "Shoulder"]] = acc.get(G[s + "Shoulder"], 0.0) + moved * 0.25
        else:
            acc[G["Spine02"]] = acc.get(G["Spine02"], 0.0) + moved
        tot = sum(acc.values())
        for gidx, w in acc.items():
            if w > 1e-4: mesh.vertex_groups[gidx].add([v.index], w / tot, 'REPLACE')
        if keep <= 0.0: stripped.add(v.index)
# The auto-rig also leaned the shoulder cape heavily on the collarbones,
# which rotate a lot when an arm goes overhead. Off the arm itself, most of
# that collarbone weight moves to the upper spine.
shoulder_gi = {G["RightShoulder"], G["LeftShoulder"]}
eased = 0
for v in mesh.data.vertices:
    if v.index in true_arm: continue
    shw = sum(g.weight for g in v.groups if g.group in shoulder_gi)
    if shw <= 0.05: continue
    old = [(g.group, g.weight) for g in v.groups]
    for gidx, _ in old: mesh.vertex_groups[gidx].remove([v.index])
    acc = {}
    for gidx, w in old: acc[gidx] = acc.get(gidx, 0.0) + (w * 0.35 if gidx in shoulder_gi else w)
    acc[G["Spine"]] = acc.get(G["Spine"], 0.0) + shw * 0.65
    tot = sum(acc.values())
    for gidx, w in acc.items():
        if w > 1e-4: mesh.vertex_groups[gidx].add([v.index], w / tot, 'REPLACE')
    eased += 1
print("true arm verts", len(true_arm), "verts freed from arms", len(stripped), "cape verts eased off collarbones", eased)
# Cut only where real arm geometry touches the freed cloth.
bm = bmesh.new(); bm.from_mesh(mesh.data); bm.verts.ensure_lookup_table()
all_limbs = limb["Right"] | limb["Left"]
armw = [sum(g.weight for g in v.groups if g.group in all_limbs) for v in mesh.data.vertices]
def is_bridge(f):
    if any(v.index in true_arm for v in f.verts) and any(v.index in stripped for v in f.verts): return True
    # Below the armpits, a triangle jumping sharply from arm to body is the
    # scan's sleeve fused to the coat side - it can only stretch.
    ws = [armw[v.index] for v in f.verts]
    return max(ws) - min(ws) > 0.6 and max((mw @ v.co).z for v in f.verts) < armpit_z
bridges = [f for f in bm.faces if is_bridge(f)]
bmesh.ops.delete(bm, geom=bridges, context='FACES_ONLY')
bm.to_mesh(mesh.data); bm.free()
print("cut", len(bridges), "arm-to-cloth contact faces")
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("EXPORTED")
