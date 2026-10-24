import bpy, sys, math
from mathutils import Vector, Quaternion
from mathutils.geometry import intersect_point_line
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst, grip_deg = argv[0], argv[1], float(argv[2])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
mesh = [o for o in sc.objects if o.type == 'MESH'][0]; arm = [o for o in sc.objects if o.type == 'ARMATURE'][0]
mw, aw = mesh.matrix_world, arm.matrix_world
mwi = mw.inverted()
import bmesh
_bm = bmesh.new(); _bm.from_mesh(mesh.data)
bmesh.ops.remove_doubles(_bm, verts=_bm.verts, dist=0.0004)
_bm.to_mesh(mesh.data); _bm.free()
names = {g.index: g.name for g in mesh.vertex_groups}
def bone(b): bb = arm.data.bones[b]; return aw @ bb.head_local, (aw @ bb.tail_local - aw @ bb.head_local).normalized()

# ---------- 1. Re-seat the sword in a real grip ----------
rh_gi = mesh.vertex_groups["RightHand"].index
sword_idx = [v.index for v in mesh.data.vertices if len(v.groups)==1 and v.groups[0].group==rh_gi and v.groups[0].weight>0.99]
wrist, hand_dir = bone("RightHand")
fist = wrist + hand_dir * 0.08
pts = {i: mw @ mesh.data.vertices[i].co for i in sword_idx}
low = [p for p in pts.values() if p.z < 0.6]
c = sum(low, Vector()) / len(low)
blade_up = Vector((0.271, 0.442, 0.855)).normalized()           # fitted blade axis, pointing toward the hand
grip, _ = intersect_point_line(fist, c, c + blade_up)
blade_dir = -blade_up                                            # pommel -> tip
# Perpendicular to the hand, toward the thumb side (forward = -Y in Blender).
fwd = Vector((0, -1, 0)); perp = (fwd - hand_dir * fwd.dot(hand_dir)).normalized()
th = math.radians(grip_deg)
new_dir = (hand_dir * math.cos(th) + perp * math.sin(th)).normalized()
rot = blade_dir.rotation_difference(new_dir)
for i, p in pts.items():
    mesh.data.vertices[i].co = mwi @ (grip + rot @ (p - grip))
print("sword: %d verts, grip at %s, blade %s -> %s (%.0f deg)" % (len(sword_idx), tuple(round(x,3) for x in grip),
      tuple(round(x,2) for x in blade_dir), tuple(round(x,2) for x in new_dir), math.degrees(blade_dir.angle(new_dir))))

# ---------- 2. Cloak: free cloth below the waist ----------
hips, _ = bone("Hips")
waist_z = hips.z + 0.03
legs = []
for s in ("Right", "Left"):
    a, _ = bone(s+"UpLeg"); b, _ = bone(s+"Leg"); f, _ = bone(s+"Foot"); t, _ = bone(s+"ToeBase")
    legs += [(a, b, 0.11), (b, f, 0.085), (f, t, 0.09)]
def leg_dist(p):
    best = 9
    for a, b, r in legs:
        q, t = intersect_point_line(p, a, b); t = max(0, min(1, t))
        best = min(best, (p - (a + (b - a) * t)).length - r)
    return best
col = mesh.data.color_attributes.new("cloth", 'FLOAT_COLOR', 'POINT')
mesh.data.color_attributes.active_color = col
hips_gi = mesh.vertex_groups["Hips"].index
arm_names = {s+n for s in ("Right","Left") for n in ("Hand","ForeArm","Arm")}
raw = [0.0] * len(mesh.data.vertices)
pinned = [False] * len(mesh.data.vertices)
spine_y = (aw @ arm.data.bones["Spine01"].head_local).y
shoulder_z = min((aw @ arm.data.bones[b].head_local).z for b in ("RightArm", "LeftArm")) - 0.03
for v in mesh.data.vertices:
    p = mw @ v.co; w = 0.0
    is_arm = any(names[g.group] in arm_names and g.weight > 0.3 for g in v.groups)
    clearance = leg_dist(p)
    # Legs (and trousers/boots hugging them) are never cloth: pinned at 0 so
    # smoothing can't spread cloth weight onto them.
    pinned[v.index] = is_arm or clearance < 0.04
    if not pinned[v.index]:
        if p.z < waist_z and p.z > 0.12:
            w = min(1.0, (clearance - 0.04) / 0.06)   # loose cloth below the waist, ramping in away from the legs
        elif waist_z <= p.z < shoulder_z and p.y > spine_y + 0.11:
            w = 1.0      # the cloak's layers over the upper back (body surface is ~0.07-0.1 behind the spine)
    raw[v.index] = w
# Smooth across the mesh so cloth fades into the surrounding body/legs
# instead of switching on at a hard edge (that edge is what stretched).
nbrs = [[] for _ in mesh.data.vertices]
for e in mesh.data.edges:
    a, b = e.vertices; nbrs[a].append(b); nbrs[b].append(a)
w = raw[:]
for _ in range(8):
    nw = w[:]
    for i, ns in enumerate(nbrs):
        if pinned[i] or not ns: continue
        nw[i] = 0.5 * w[i] + 0.5 * sum(w[j] for j in ns) / len(ns)
    w = nw
# Sleeves: loose fabric hanging off each forearm (beyond a tight core round
# the bone, away from the hand/fingers) gets a sleeve weight in the green
# channel - the engine sways it with the arm (ClothSim's sleeve springs).
sleeve = [0.0] * len(mesh.data.vertices)
for s_ in ("Right", "Left"):
    fa, _ = bone(s_ + "ForeArm"); hd, hdir = bone(s_ + "Hand")
    hand_tip = hd + hdir * 0.10
    limb_gi = {mesh.vertex_groups[s_ + n].index for n in ("Arm", "ForeArm", "Hand")}
    for v in mesh.data.vertices:
        if sum(g.weight for g in v.groups if g.group in limb_gi) < 0.5: continue
        if len(v.groups) == 1 and v.groups[0].group == rh_gi and v.groups[0].weight > 0.99: continue  # sword
        p = mw @ v.co
        q, t = intersect_point_line(p, fa, hd)
        if t < 0.15 or t > 1.15: continue
        d = (p - (fa + (hd - fa) * max(0, min(1, t)))).length
        qh, th = intersect_point_line(p, hd, hand_tip); th = max(0, min(1, th))
        if (p - (hd + (hand_tip - hd) * th)).length < 0.05 and t > 0.85: continue   # palm/fingers
        sleeve[v.index] = max(0.0, min(1.0, (d - 0.04) / 0.05)) * min(1.0, (t - 0.15) / 0.25)
nbr_all = [[] for _ in mesh.data.vertices]
for e in mesh.data.edges:
    a, b = e.vertices; nbr_all[a].append(b); nbr_all[b].append(a)
for _ in range(3):
    sleeve = [0.5 * sleeve[i] + 0.5 * (sum(sleeve[j] for j in ns) / len(ns)) if ns and sleeve[i] + sum(sleeve[j] for j in ns) > 0 else sleeve[i]
              for i, ns in enumerate(nbr_all)]
print("sleeve vertices:", sum(1 for x in sleeve if x > 0.02))
cloth = 0
for v in mesh.data.vertices:
    wi = w[v.index]
    col.data[v.index].color = (wi, sleeve[v.index], 0.0, 1.0)
    if wi > 0.02:
        cloth += 1
        # Hang the cloth mostly from the hips instead of the legs (less
        # scissoring) - more so further down where it swings freely.
        keep = 1.0 - (0.45 + 0.45 * wi)
        old = [(g.group, g.weight) for g in v.groups]
        for gidx, _ in old: mesh.vertex_groups[gidx].remove([v.index])
        acc = {}
        for gidx, wt in old: acc[gidx] = acc.get(gidx, 0) + wt * keep
        acc[hips_gi] = acc.get(hips_gi, 0) + (1.0 - keep)
        tot = sum(acc.values())
        for gidx, wt in acc.items(): mesh.vertex_groups[gidx].add([v.index], wt / tot, 'REPLACE')
print("cloth vertices:", cloth)
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='JPEG', export_jpeg_quality=90,
                          export_animations=True, export_animation_mode='ACTIONS', export_skins=True,
                          export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
                          export_yup=True, export_draco_mesh_compression_enable=False)
print("EXPORTED")
