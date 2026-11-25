"""Rigs and animates a four-legged beast from its Meshy mesh (Meshy rigs only two-legged
characters): the wolves of the prologue's first fight (STORYBOARD.md P1, Cameron 22 Nov:
"the first mission should be a normal fight of some kind, some wolves or something").

The skeleton is placed from the mesh itself (the legs are the four columns under the belly,
the head the high end, the tail the low tail end), the skin weights come from each bone's
distance with masks (a leg's bones only take its own leg), and the clips are keyed here:
the paws are planted by IK and the body, head and tail are keyed over them, then the whole
thing is baked to the deforming bones and exported with them alone.

Clips (the engine's enemy names): idle, walk, run, attack, attack2, hit, death, taunt,
strafeL, strafeR, back; and for the Regal Beasts (BUILD_ORDER step 7) roar and land.

The Regal Beasts (haska, ardan, vell, bear) are rigged with this too, at wolf size (withers 0.80):
the engine draws them up to their own height. tools/races/rig_regal.sh.

Usage: blender -b -P wolf_rig.py -- <model.glb> <out.glb> [tris=9000] [height=0.80] [stride=1.0] [drapes]
  height: at the withers (top of the shoulders), metres. A grey wolf is 0.7-0.85 m.
"""
import bpy, math, os, shutil, subprocess, sys
import numpy as np
from mathutils import Vector, Matrix, Euler, Quaternion

HERE = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index("--") + 1:]
SRC, DST = argv[0], argv[1]
TRIS = int(argv[2]) if len(argv) > 2 else 9000
WITHERS = float(argv[3]) if len(argv) > 3 else 0.80
STRIDE = float(argv[4]) if len(argv) > 4 else 1.0   # the walk's stride and lift (an elephant's: 0.55)
DRAPES = len(argv) > 5 and argv[5] == "drapes"       # cloth or chains hanging between the legs (vell, bear)
FPS = 30

bpy.ops.wm.read_factory_settings(use_empty=True)
scn = bpy.context.scene
scn.render.fps = FPS
bpy.ops.import_scene.gltf(filepath=SRC)
mesh = next(o for o in bpy.data.objects if o.type == 'MESH')
for o in list(bpy.data.objects):
    if o is not mesh and o.type != 'MESH': bpy.data.objects.remove(o)
bpy.context.view_layer.objects.active = mesh
mesh.select_set(True)
bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

# Lighter mesh for the game tier.
tris = sum(len(p.vertices) - 2 for p in mesh.data.polygons)
if tris > TRIS:
    m = mesh.modifiers.new("dec", 'DECIMATE'); m.decimate_type = 'COLLAPSE'; m.ratio = TRIS / tris
    bpy.ops.object.modifier_apply(modifier="dec")


def verts():
    return np.array([v.co[:] for v in mesh.data.vertices])


# ---------------------------------------------------------------------------
# Orientation and size: Blender faces -Y (glTF +Z, the engine's forward), Z up.
# ---------------------------------------------------------------------------
P = verts()
ext = P.max(0) - P.min(0)
long_axis = 0 if ext[0] > ext[1] else 1
if long_axis == 0:
    mesh.data.transform(Matrix.Rotation(math.radians(90), 4, 'Z'))
    P = verts()
# The head is the high end.
y0, y1 = P[:, 1].min(), P[:, 1].max()
L = y1 - y0
lo = P[P[:, 1] < y0 + 0.2 * L]; hi = P[P[:, 1] > y1 - 0.2 * L]
if hi[:, 2].max() > lo[:, 2].max():
    mesh.data.transform(Matrix.Rotation(math.radians(180), 4, 'Z'))
    P = verts()


def withers_height(P):
    """Top of the back just behind the neck: the highest point over the front legs."""
    y0, y1 = P[:, 1].min(), P[:, 1].max(); L = y1 - y0
    band = P[(P[:, 1] > y0 + 0.30 * L) & (P[:, 1] < y0 + 0.42 * L) & (np.abs(P[:, 0]) < 0.05 * L)]
    return band[:, 2].max() - P[:, 2].min()


s = WITHERS / withers_height(P)
mesh.data.transform(Matrix.Scale(s, 4))
P = verts()
c = Vector(((P[:, 0].max() + P[:, 0].min()) / 2, (P[:, 1].max() + P[:, 1].min()) / 2, P[:, 2].min()))
mesh.data.transform(Matrix.Translation(-c))
mesh.data.update()
P = verts()
y0, y1 = P[:, 1].min(), P[:, 1].max(); L = y1 - y0
H = P[:, 2].max()
print("wolf_rig: %.2f m long, %.2f m to the ear tips, withers %.2f" % (L, H, WITHERS))

# ---------------------------------------------------------------------------
# Landmarks from the mesh.
# ---------------------------------------------------------------------------
# The belly: the underside of the middle third of the body.
mid = P[(P[:, 1] > y0 + 0.4 * L) & (P[:, 1] < y0 + 0.6 * L) & (np.abs(P[:, 0]) < 0.04)]
belly = np.percentile(mid[:, 2], 3)
legs_z = belly * 0.75
legP = P[P[:, 2] < legs_z]
# Front and back: split at the biggest gap along Y among the leg verts.
ys = np.sort(legP[:, 1])
gaps = np.diff(ys)
cut = ys[np.argmax(gaps)] + gaps.max() / 2
print("wolf_rig: belly %.2f, legs below %.2f, front/back split at y %.2f" % (belly, legs_z, cut))


# The tail hangs as low as the hocks, behind the hind legs and on the centre line: leave it out.
ground = P[P[:, 2] < 0.04]
# The hind paws' back edge. A long tail can rest its tip on the ground behind them (the lion's):
# that's past a gap along Y, so stop at the first gap wider than 8 cm.
gy = np.sort(ground[ground[:, 1] > cut][:, 1])
gap = np.nonzero(np.diff(gy) > 0.08)[0]
back_paw_y = gy[gap[0]] if len(gap) else gy[-1]
print("wolf_rig: hind paws end at y %.2f (ground y %.2f..%.2f, gaps %s)" % (back_paw_y, gy[0], gy[-1], [round(gy[i], 2) for i in gap[:4]]))
is_tail = (P[:, 1] > back_paw_y + 0.02) & (np.abs(P[:, 0]) < 0.045)
legP = P[(P[:, 2] < legs_z) & ~is_tail]


def leg_cluster(front, side):
    sel = legP[((legP[:, 1] < cut) if front else (legP[:, 1] > cut)) & ((legP[:, 0] > 0) if side == 'L' else (legP[:, 0] < 0))]
    return sel


def centre_at(sel, z, band=0.025):
    pts = sel[np.abs(sel[:, 2] - z) < band]
    if len(pts) < 5: pts = sel[np.argsort(np.abs(sel[:, 2] - z))[:20]]
    return Vector(pts.mean(0))


# Blender: the wolf's own left is +X when it faces -Y.
J = {}
head_y = y0
spine_z = belly + (WITHERS - belly) * 0.55
for side in ('L', 'R'):
    sx = 1 if side == 'L' else -1
    F = leg_cluster(True, side); B = leg_cluster(False, side)
    paw_f = Vector(F[F[:, 2] < 0.04].mean(0)); paw_f.z = 0.03
    toe_f = Vector((paw_f.x, F[F[:, 2] < 0.05][:, 1].min() + 0.01, 0.015))
    wrist = centre_at(F, 0.11)
    elbow = centre_at(F, legs_z * 0.98)
    shoulder = Vector((elbow.x * 0.6, elbow.y + 0.02, spine_z + 0.06))
    paw_b = Vector(B[B[:, 2] < 0.04].mean(0)); paw_b.z = 0.03
    toe_b = Vector((paw_b.x, B[B[:, 2] < 0.05][:, 1].min() + 0.01, 0.015))
    hock = centre_at(B, 0.17)
    knee = centre_at(B, legs_z * 0.95)
    # Elbow and stifle at the belly line (the mesh's leg columns only start below it).
    elbow.z = belly - 0.02
    knee.z = belly + 0.01
    # The hip joint sits over the hind paw; the stifle (knee) well forward of it and the hock.
    hip = Vector((knee.x * 0.6, paw_b.y + 0.02, spine_z + 0.02))
    knee.y = min(knee.y, hip.y - 0.10, hock.y - 0.10)
    elbow.y = max(elbow.y, wrist.y + 0.02)
    J.update({'shoulder' + side: shoulder, 'elbow' + side: elbow, 'wrist' + side: wrist, 'pawF' + side: paw_f, 'toeF' + side: toe_f,
              'hip' + side: hip, 'knee' + side: knee, 'hock' + side: hock, 'pawB' + side: paw_b, 'toeB' + side: toe_b})
chest = Vector((0, (J['shoulderL'].y + J['shoulderR'].y) / 2, spine_z + 0.03))
pelvis = Vector((0, (J['hipL'].y + J['hipR'].y) / 2, spine_z))
# Head: the front end above the withers' level less a little; the snout its farthest point.
headP = P[(P[:, 1] < chest.y - 0.12) & (P[:, 2] > belly + 0.08)]
snout_i = np.argmin(headP[:, 1])
snout = Vector(headP[snout_i]); snout.x = 0
skull = Vector(headP[headP[:, 1] < snout.y + 0.22].mean(0)); skull.x = 0
skull.y = snout.y + 0.17
head_base = Vector((0, skull.y + 0.06, skull.z - 0.01))
neck_mid = (chest + head_base) / 2 + Vector((0, 0, 0.02))
# Tail: behind the hips, under the rump.
rump = P[(np.abs(P[:, 0]) < 0.05) & (np.abs(P[:, 2] - spine_z - 0.05) < 0.06)]
# The tail: what's behind the hind paws on the centre line, its tip the point farthest from the hips
# (a wolf's hangs to the hocks, a lion's arcs up off the rump and back down to the ground).
tailS = P[(P[:, 1] > back_paw_y + 0.03) & (np.abs(P[:, 0]) < 0.07)]
if len(tailS) < 10:   # a stub (the bear's): the rump's back end, above the belly
    tailS = P[(P[:, 1] > pelvis.y) & (np.abs(P[:, 0]) < 0.07) & (P[:, 2] > belly)]
    tailS = tailS[tailS[:, 1] > tailS[:, 1].max() - 0.06]
far = np.linalg.norm(tailS[:, 1:] - np.array([pelvis.y, pelvis.z]), axis=1)
tail_tip = Vector(tailS[np.argmax(far)]); tail_tip.x = 0
tail_base = Vector((0, min(rump[:, 1].max() - 0.04, back_paw_y + 0.06), spine_z + 0.05))
# The middle joints follow the tail's own curve: the mean of its points a third and two thirds of the way out.
dist = np.linalg.norm(tailS - np.array(tail_base[:]), axis=1)
dtip = (tail_tip - tail_base).length
def tail_at(f):
    sel = tailS[np.abs(dist - f * dtip) < 0.06 * dtip]
    if len(sel) < 3: return tail_base.lerp(tail_tip, f)
    v = Vector(sel.mean(0)); v.x = 0
    return v
print("wolf_rig: joints", {k: tuple(round(x, 2) for x in v) for k, v in J.items() if k.endswith('L')})
print("wolf_rig: chest %s pelvis %s snout %s tail tip %s" % (tuple(round(v, 2) for v in chest), tuple(round(v, 2) for v in pelvis),
                                                            tuple(round(v, 2) for v in snout), tuple(round(v, 2) for v in tail_tip)))

# ---------------------------------------------------------------------------
# The armature. Deforming bones carry the engine's names where it looks for them
# (Hips, Spine02, Head); the rest are the beast's own.
# ---------------------------------------------------------------------------
arm_data = bpy.data.armatures.new("WolfRig")
arm = bpy.data.objects.new("Wolf", arm_data)
scn.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
eb = arm_data.edit_bones
DEFORM = []


def bone(name, head, tail, parent=None, deform=True, connect=False, roll_up=True):
    b = eb.new(name)
    b.head, b.tail = head, tail
    if parent: b.parent = eb[parent]; b.use_connect = connect
    b.use_deform = deform
    if deform: DEFORM.append(name)
    return b


lerp = lambda a, b, f: a + (b - a) * f
bone('Hips', pelvis, pelvis + Vector((0, -0.08, 0)))
s1 = lerp(pelvis, chest, 0.33) + Vector((0, 0, 0.015)); s2 = lerp(pelvis, chest, 0.66) + Vector((0, 0, 0.02))
bone('Spine', pelvis, s1, 'Hips')
bone('Spine01', s1, s2, 'Spine', connect=True)
bone('Spine02', s2, chest, 'Spine01', connect=True)
bone('neck', chest, neck_mid, 'Spine02', connect=True)
bone('neck1', neck_mid, head_base, 'neck', connect=True)
bone('Head', head_base, snout, 'neck1', connect=True)
bone('Tail', pelvis + Vector((0, 0.04, 0.02)), tail_base, 'Hips')
t1 = tail_at(0.33); t2 = tail_at(0.66)
bone('Tail1', tail_base, t1, 'Tail', connect=True)
bone('Tail2', t1, t2, 'Tail1', connect=True)
bone('Tail3', t2, tail_tip, 'Tail2', connect=True)
for side in ('L', 'R'):
    bone('UpperArm_' + side, J['shoulder' + side], J['elbow' + side], 'Spine02')
    bone('ForeArm_' + side, J['elbow' + side], J['wrist' + side], 'UpperArm_' + side, connect=True)
    bone('Wrist_' + side, J['wrist' + side], J['pawF' + side], 'ForeArm_' + side, connect=True)
    bone('FrontPaw_' + side, J['pawF' + side], J['toeF' + side], 'Wrist_' + side, connect=True)
    bone('Thigh_' + side, J['hip' + side], J['knee' + side], 'Hips')
    bone('Shin_' + side, J['knee' + side], J['hock' + side], 'Thigh_' + side, connect=True)
    bone('Hock_' + side, J['hock' + side], J['pawB' + side], 'Shin_' + side, connect=True)
    bone('HindPaw_' + side, J['pawB' + side], J['toeB' + side], 'Hock_' + side, connect=True)
# Controls (not exported): the root, the paw targets and the knee poles.
bone('root', Vector((0, 0, 0)), Vector((0, -0.2, 0)), deform=False)
eb['Hips'].parent = eb['root']
for side in ('L', 'R'):
    sx = 1 if side == 'L' else -1
    for leg, paw, toe, low in (('F', 'pawF', 'toeF', 'ForeArm_'), ('B', 'pawB', 'toeB', 'Shin_')):
        # Target at the wrist/hock: the paw's own bones then stay level on the ground.
        top = J['wrist' + side] if leg == 'F' else J['hock' + side]
        # The paw bone's twin: the same rest direction and roll, so copying its rotation keeps the paw as built.
        bone('ik%s_%s' % (leg, side), J[paw + side], J[paw + side] + (J[paw + side] - top).normalized() * 0.08, 'root', deform=False)
        bone('ikT%s_%s' % (leg, side), top, top + Vector((0, 0, 0.05)), 'ik%s_%s' % (leg, side), deform=False)
        pole = (J['elbow' + side] + Vector((0, 0.35, 0))) if leg == 'F' else (J['knee' + side] + Vector((0, -0.35, 0)))
        bone('pole%s_%s' % (leg, side), pole, pole + Vector((0, 0, 0.05)), 'Hips' if leg == 'B' else 'Spine02', deform=False)
for b in eb:
    b.roll = 0.0
bpy.ops.object.mode_set(mode='POSE')
pb = arm.pose.bones
for side in ('L', 'R'):
    for leg, low, end in (('F', 'ForeArm_', 'Wrist_'), ('B', 'Shin_', 'Hock_')):
        c = pb[low + side].constraints.new('IK')
        c.target = arm; c.subtarget = 'ikT%s_%s' % (leg, side)
        c.pole_target = arm; c.pole_subtarget = 'pole%s_%s' % (leg, side)
        c.chain_count = 2
        # The pole angle that keeps the rest bend: measured below.
        c.pole_angle = 0.0
        # The paw bones copy the target's rotation (level on the ground).
        cr = pb[end + side].constraints.new('COPY_ROTATION')
        cr.target = arm; cr.subtarget = 'ik%s_%s' % (leg, side)
        cr.mix_mode = 'REPLACE'; cr.target_space = 'WORLD'; cr.owner_space = 'WORLD'
        cr.influence = 1.0
bpy.ops.object.mode_set(mode='OBJECT')


def fix_pole_angles():
    """Finds each IK's pole angle so the rest pose solves to itself."""
    bpy.context.view_layer.update()
    for side in ('L', 'R'):
        for leg, low, up in (('F', 'ForeArm_', 'UpperArm_'), ('B', 'Shin_', 'Thigh_')):
            c = arm.pose.bones[low + side].constraints[0]
            best, pick = 1e9, 0.0
            rest = arm.data.bones[low + side].head_local.copy()
            for deg in range(-180, 180, 5):
                c.pole_angle = math.radians(deg)
                bpy.context.view_layer.update()
                d = (arm.pose.bones[low + side].head - rest).length
                if d < best: best, pick = d, deg
            for deg in np.arange(pick - 5, pick + 5, 0.5):
                c.pole_angle = math.radians(deg)
                bpy.context.view_layer.update()
                d = (arm.pose.bones[low + side].head - rest).length
                if d < best: best, pick = d, deg
            c.pole_angle = math.radians(pick)
            print("wolf_rig: %s%s pole %.1f deg (knee off rest %.1f mm)" % (low, side, pick, best * 1000))


fix_pole_angles()

# ---------------------------------------------------------------------------
# Skin weights: inverse distance to each bone, masked by region.
# ---------------------------------------------------------------------------
P = verts()


def seg_dist(p, a, b):
    ab = b - a
    t = np.clip(((p - a) @ ab) / max(ab @ ab, 1e-9), 0, 1)
    return np.linalg.norm(p - (a[None, :] + t[:, None] * ab[None, :]), axis=1)


bones = arm.data.bones
names = [n for n in DEFORM]
D = np.zeros((len(P), len(names)))
for k, n in enumerate(names):
    b = bones[n]
    D[:, k] = seg_dist(P, np.array(b.head_local[:]), np.array(b.tail_local[:]))
side_of = np.where(P[:, 0] > 0, 'L', 'R')
tail_mask = (P[:, 1] > max(tail_base.y - 0.02, back_paw_y + 0.03)) & (np.abs(P[:, 0]) < 0.06) & (P[:, 2] < tail_base.z + 0.04)
front = P[:, 1] < cut
# Whatever hangs in front of the front paws (an elephant's trunk, tusks, a lion's mane fringe) is the
# head's and neck's, never a leg's.
ahead = P[:, 1] < min(J['toeFL'].y, J['toeFR'].y) - 0.05
# Below the belly, only what's in a leg's own column follows that leg: a blanket or chain hanging
# between the legs (the elephant's, the bear's) stays with the body instead of tearing as they swing.
def hdist(p, a, b):
    a2, b2 = np.array(a[:2]), np.array(b[:2]); ab = b2 - a2
    t = np.clip(((p[:, :2] - a2) @ ab) / max(ab @ ab, 1e-9), 0, 1)
    return np.linalg.norm(p[:, :2] - (a2 + t[:, None] * ab), axis=1)
off_leg = {}
for side in ('L', 'R'):
    for is_front, chain in ((True, ('elbow', 'wrist', 'pawF', 'toeF')), (False, ('knee', 'hock', 'pawB', 'toeB'))):
        cl = leg_cluster(is_front, side)
        cl = cl[(cl[:, 2] > 0.06) & (cl[:, 2] < legs_z)]
        segs = [(J[u + side], J[v + side]) for u, v in zip(chain, chain[1:])]
        hd = lambda p: np.min([hdist(p, a, b) for a, b in segs], axis=0)
        R = np.percentile(hd(cl), 70) * 1.5 + 0.015 if len(cl) > 10 else 0.08
        off_leg[(side, is_front)] = (P[:, 2] < belly + 0.02) & (hd(P) > R) & DRAPES
        print("wolf_rig: %s %s leg column radius %.3f" % (side, "front" if is_front else "hind", R))
for k, n in enumerate(names):
    if n.endswith('_L') or n.endswith('_R'):
        sd = n[-1]
        is_front = n.startswith(('UpperArm', 'ForeArm', 'Wrist', 'FrontPaw'))
        own = (side_of == sd) & (front == is_front)
        # Leg bones only take their own leg's column and the flank just over it.
        D[~own | ahead | off_leg[(sd, is_front)], k] = 1e3
        if n.startswith(('ForeArm', 'Wrist', 'FrontPaw', 'Shin', 'Hock', 'HindPaw')):
            D[P[:, 2] > belly + 0.02, k] = 1e3
    if n.startswith('Tail'):
        D[P[:, 1] < pelvis.y + 0.04, k] = 1e3
    elif n not in ('Hips', 'Spine'):
        D[tail_mask, k] = 1e3     # the tail moves with its own bones and the hips only
    if n in ('Head', 'neck1'):
        D[P[:, 1] > chest.y - 0.02, k] = 1e3
        # What hangs well below the jaw (a chain off the mane) swings from the neck, not the head -
        # unless the head itself hangs low (an elephant's trunk).
        if snout.z > chest.z - 0.15:
            D[P[:, 2] < snout.z - 0.14, k] = 1e3
# Body bones may not reach into the lower legs.
for k, n in enumerate(names):
    if not (n.endswith('_L') or n.endswith('_R')):
        D[P[:, 2] < legs_z * 0.8, k] *= 4.0
W = 1.0 / np.maximum(D, 0.004) ** 4
top = np.argsort(-W, axis=1)[:, :4]
for n in names: mesh.vertex_groups.new(name=n)
for i in range(len(P)):
    w = W[i, top[i]]; w = w / w.sum()
    for kk, ww in zip(top[i], w):
        if ww > 0.01: mesh.vertex_groups[names[kk]].add([i], float(ww), 'REPLACE')
mesh.parent = arm
mod = mesh.modifiers.new("Armature", 'ARMATURE'); mod.object = arm

# ---------------------------------------------------------------------------
# The clips.
# ---------------------------------------------------------------------------
pb = arm.pose.bones
REST = {n: (pb[n].bone.head_local.copy()) for n in pb.keys()}
PAWS = [('F', 'L'), ('F', 'R'), ('B', 'L'), ('B', 'R')]


def reset():
    for p in pb:
        p.location = (0, 0, 0); p.rotation_mode = 'QUATERNION'; p.rotation_quaternion = (1, 0, 0, 0); p.scale = (1, 1, 1)


def rot_world(name, euler_deg):
    """A bone's local rotation for a turn about the WORLD axes (x pitch, y roll, z yaw), deg,
    applied in its rest frame."""
    b = pb[name].bone
    R = Euler([math.radians(a) for a in euler_deg], 'XYZ').to_matrix()
    M = b.matrix_local.to_3x3()
    return (M.inverted() @ R @ M).to_quaternion()


def place(name, world_delta):
    """A bone's local location for a world-space offset from its rest."""
    b = pb[name].bone
    M = b.matrix_local.to_3x3()
    return M.inverted() @ Vector(world_delta)


def key_frame(f, pose):
    """pose: dict of name -> ('rot', euler) / ('loc', delta) / ('both', euler, delta)."""
    for name, v in pose.items():
        p = pb[name]
        if 'rot' in v:
            p.rotation_quaternion = rot_world(name, v['rot']) if name not in ('root',) else Euler([math.radians(a) for a in v['rot']], 'XYZ').to_quaternion()
            p.keyframe_insert('rotation_quaternion', frame=f)
        if 'loc' in v:
            p.location = place(name, v['loc'])
            p.keyframe_insert('location', frame=f)


CONTROL_KEYS = ['Hips', 'Spine', 'Spine01', 'Spine02', 'neck', 'neck1', 'Head', 'Tail', 'Tail1', 'Tail2', 'Tail3'] + \
               ['ik%s_%s' % (l, s) for l, s in PAWS]


def paw_rest(leg, side):
    return REST['ik%s_%s' % (leg, side)]


def gait_paw(phase, duty, stride, lift):
    """A paw's offset (forward, up) at gait phase 0..1: planted and sliding back for `duty`,
    then swung forward through the air."""
    phase %= 1.0
    if phase < duty:
        u = phase / duty
        return stride * (0.5 - u), 0.0
    u = (phase - duty) / (1 - duty)
    s = 0.5 - 0.5 * math.cos(math.pi * u)
    return stride * (-0.5 + s), lift * math.sin(math.pi * u)


def smooth(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


def curve(keys, t):
    """Smoothstep through (t, value) keys; value may be a tuple."""
    if t <= keys[0][0]: return keys[0][1]
    for (ta, va), (tb, vb) in zip(keys, keys[1:]):
        if t <= tb:
            u = smooth((t - ta) / max(tb - ta, 1e-6))
            if isinstance(va, tuple): return tuple(a + (b - a) * u for a, b in zip(va, vb))
            return va + (vb - va) * u
    return keys[-1][1]


CLIPS = {}


def clip(name, length, fn, loop=False):
    CLIPS[name] = (length, fn, loop)


def body_pose(t, *, hips=(0, 0, 0), hips_rot=(0, 0, 0), spine=(0, 0, 0), neck=(0, 0, 0), head=(0, 0, 0), tail=(0, 0, 0), paws=None):
    """One frame: the hips' offset (world m: x left, y back, z up) and turn; spine/neck/head/tail
    turns (deg, world x pitch (+ nose down... see below), y roll, z yaw); paws: {(leg, side): (fwd, up, side)}."""
    pose = {'Hips': {'loc': hips, 'rot': hips_rot}}
    for n, share in (('Spine', 0.3), ('Spine01', 0.35), ('Spine02', 0.35)):
        pose[n] = {'rot': tuple(a * share for a in spine)}
    pose['neck'] = {'rot': tuple(a * 0.5 for a in neck)}
    pose['neck1'] = {'rot': tuple(a * 0.5 for a in neck)}
    pose['Head'] = {'rot': head}
    for n, share in (('Tail', 0.2), ('Tail1', 0.25), ('Tail2', 0.3), ('Tail3', 0.25)):
        pose[n] = {'rot': tuple(a * share for a in tail)}
    for (leg, side) in PAWS:
        fwd, up, sd = (paws or {}).get((leg, side), (0.0, 0.0, 0.0))
        # Blender forward is -Y.
        pose['ik%s_%s' % (leg, side)] = {'loc': (sd, -fwd, up)}
    return pose


# Pitch sign: + X turns a forward (-Y) bone's tip DOWN? Rotation about +X by +a takes -Y toward -Z: nose down.
NOSE_DOWN = 1.0

# idle: breathing, a slow look round, the tail swaying. 3 s.
def idle(t):
    br = math.sin(t / 3.0 * 2 * math.pi * 2)
    look = math.sin(t / 3.0 * 2 * math.pi)
    return body_pose(t, hips=(0, 0, 0.004 * br), spine=(0, 0, 0), neck=(-3 + 2 * br * NOSE_DOWN, 0, 8 * look),
                     head=(2 * br, 0, 6 * look), tail=(6, 0, 12 * math.sin(t / 3.0 * 2 * math.pi * 2 + 0.6)))
clip('idle', 3.0, idle, loop=True)


def gait(t, period, duty, stride, lift, phases, bob, pitch_amp, tail_lift, head_down, speed_sway=0.0):
    ph = t / period
    paws = {}
    for (leg, side), off in phases.items():
        f, u = gait_paw(ph + off, duty, stride, lift)
        # Within the leg's reach (a hind leg overreaching folds its hock flat).
        f = max(-0.30, min(0.22, f)) if leg == 'B' else max(-0.34, min(0.34, f))
        paws[(leg, side)] = (f, u, 0.0)
    bounce = math.cos(ph * 2 * math.pi * 2)
    flex = math.sin(ph * 2 * math.pi)
    return body_pose(t, hips=(0, 0, -bob * 0.5 + bob * 0.5 * bounce),
                     hips_rot=(pitch_amp * 0.4 * flex, 0, speed_sway * math.sin(ph * 2 * math.pi)),
                     spine=(-pitch_amp * flex, 0, -speed_sway * math.sin(ph * 2 * math.pi)),
                     neck=(head_down + pitch_amp * 0.5 * flex, 0, 0), head=(-pitch_amp * 0.3 * flex, 0, 0),
                     tail=(tail_lift, 0, 10 * math.sin(ph * 2 * math.pi)), paws=paws)

# walk: a four-beat walk, 1.1 s a stride (about 1.2 m/s).
WALK = {('B', 'L'): 0.0, ('F', 'L'): 0.25, ('B', 'R'): 0.5, ('F', 'R'): 0.75}
clip('walk', 1.1, lambda t: gait(t, 1.1, 0.62, 0.55 * STRIDE, 0.07 * STRIDE, WALK, 0.02, 2.0, 4, 6, 4.0), loop=True)
# run: a gallop, 0.5 s a stride (about 6 m/s).
RUN = {('B', 'L'): 0.0, ('B', 'R'): 0.08, ('F', 'L'): 0.45, ('F', 'R'): 0.55}
clip('run', 0.5, lambda t: gait(t, 0.5, 0.38, 0.62, 0.12, RUN, 0.06, 7.0, -6, 10), loop=True)
# Circling (strafe) and backing off: the walk, the paws stepping sideways / backwards.
def sidestep(t, sign):
    ph = t / 1.0
    paws = {}
    for (leg, side), off in WALK.items():
        f, u = gait_paw(ph + off, 0.62, 0.32, 0.06)
        paws[(leg, side)] = (0.0, u, -sign * f)
    return body_pose(t, hips=(0, 0, -0.03), neck=(10, 0, -sign * 14), head=(0, 0, -sign * 6), tail=(-4, 0, 8 * math.sin(ph * 6.28)), paws=paws)
clip('strafeL', 1.0, lambda t: sidestep(t, 1), loop=True)
clip('strafeR', 1.0, lambda t: sidestep(t, -1), loop=True)
def back(t):
    ph = t / 1.0
    paws = {}
    for (leg, side), off in WALK.items():
        f, u = gait_paw(-(ph + off), 0.62, 0.40, 0.06)
        paws[(leg, side)] = (f, u, 0.0)
    return body_pose(t, hips=(0, 0.0, -0.05), hips_rot=(-3, 0, 0), neck=(14, 0, 0), head=(-6, 0, 0), tail=(-14, 0, 6 * math.sin(ph * 6.28)), paws=paws)
clip('back', 1.0, back, loop=True)


# attack: crouch, lunge and bite, back. 1.05 s; the bite at 0.48 (the head moves fastest).
def attack(t):
    crouch = curve([(0, 0), (0.30, 1), (0.40, 1), (0.50, 0), (0.85, 0)], t)
    lunge = curve([(0, 0), (0.30, -0.06), (0.48, 0.42), (0.62, 0.40), (1.05, 0)], t)
    head = curve([(0, (0, 0, 0)), (0.30, (14, 0, 0)), (0.44, (-14, 0, 0)), (0.50, (8, 0, -10)), (0.62, (10, 0, 6)), (1.05, (0, 0, 0))], t)
    fpaw = curve([(0, 0), (0.34, 0), (0.48, 0.40), (0.62, 0.40), (0.85, 0.20), (1.05, 0)], t)
    flift = curve([(0, 0), (0.36, 0), (0.42, 0.10), (0.48, 0), (0.85, 0), (0.92, 0.05), (1.0, 0)], t)
    return body_pose(t, hips=(0, -lunge, -0.10 * crouch + 0.03 * (lunge > 0.2)), hips_rot=(-6 * crouch, 0, 0),
                     spine=(8 * crouch - 6 * (lunge > 0.3), 0, 0), neck=(20 * crouch - 10, 0, 0), head=head,
                     tail=(-10 * crouch + 8, 0, 0),
                     paws={('F', 'L'): (fpaw, flift, 0), ('F', 'R'): (fpaw * 0.9, flift, 0),
                           ('B', 'L'): (curve([(0, 0), (0.38, 0), (0.52, 0.26), (0.70, 0.26), (1.0, 0)], t), curve([(0.38, 0), (0.45, 0.06), (0.52, 0), (0.78, 0), (0.86, 0.04), (0.94, 0)], t), 0),
                           ('B', 'R'): (curve([(0, 0), (0.42, 0), (0.56, 0.24), (0.74, 0.24), (1.05, 0)], t), curve([(0.42, 0), (0.49, 0.06), (0.56, 0), (0.84, 0), (0.92, 0.04), (1.0, 0)], t), 0)})
clip('attack', 1.05, attack)


# attack2: a leaping bite at the throat, front paws up. 1.3 s; the bite at 0.62.
def attack2(t):
    crouch = curve([(0, 0), (0.35, 1), (0.45, 1), (0.55, 0), (1.3, 0)], t)
    rise = curve([(0, 0), (0.45, 0), (0.62, 0.32), (0.80, 0.30), (1.0, 0), (1.3, 0)], t)
    lunge = curve([(0, 0), (0.45, -0.05), (0.62, 0.55), (0.85, 0.50), (1.3, 0)], t)
    fp = curve([(0, (0, 0)), (0.45, (0, 0)), (0.62, (0.65, 0.42)), (0.84, (0.60, 0.40)), (1.0, (0.35, 0)), (1.3, (0, 0))], t)
    return body_pose(t, hips=(0, -lunge, -0.11 * crouch + 0.05 * rise / 0.32), hips_rot=(-8 * crouch - 24 * rise / 0.32, 0, 0),
                     spine=(10 * crouch - 6 * rise / 0.32, 0, 0), neck=(22 * crouch - 18 * rise / 0.32, 0, 0),
                     head=curve([(0, (0, 0, 0)), (0.55, (-10, 0, 0)), (0.62, (14, 0, 12)), (0.75, (10, 0, -8)), (1.3, (0, 0, 0))], t),
                     tail=(-12 * crouch + 10 * rise, 0, 0),
                     paws={('F', 'L'): (fp[0], fp[1], 0), ('F', 'R'): (fp[0] * 0.95, fp[1] * 0.95, 0),
                           ('B', 'L'): (curve([(0, 0), (0.48, 0), (0.62, 0.34), (0.90, 0.34), (1.2, 0)], t), curve([(0.48, 0), (0.55, 0.06), (0.62, 0), (0.95, 0), (1.05, 0.05), (1.15, 0)], t), 0),
                           ('B', 'R'): (curve([(0, 0), (0.50, 0), (0.64, 0.32), (0.94, 0.32), (1.25, 0)], t), curve([(0.50, 0), (0.57, 0.06), (0.64, 0), (1.0, 0), (1.1, 0.05), (1.2, 0)], t), 0)})
clip('attack2', 1.3, attack2)


# hit: a flinch, 0.55 s.
def hit(t):
    j = curve([(0, 0), (0.08, 1), (0.25, 0.7), (0.55, 0)], t)
    return body_pose(t, hips=(0.03 * j, 0.06 * j, -0.04 * j), hips_rot=(0, 6 * j, 8 * j), spine=(0, 0, -10 * j),
                     neck=(-6 * j, 0, 18 * j), head=(-8 * j, 0, 10 * j), tail=(-20 * j, 0, 0))
clip('hit', 0.55, hit)


# death: the legs go, it falls on its side and lies still. 1.7 s.
def death(t):
    sag = curve([(0, 0), (0.35, 0.45), (0.65, 0.7), (1.0, 1.0), (1.7, 1.0)], t)
    roll = curve([(0, 0), (0.35, 0), (0.95, 1.0), (1.7, 1.0)], t)
    ang = -80 * roll
    piv = REST['Hips']
    drop = Vector((0.05 * roll, 0, -0.18 * sag - (piv.z - 0.17) * roll * 0.85))
    pose = body_pose(t, hips=tuple(drop), hips_rot=(0, ang, 0),
                     spine=(0, 0, 10 * roll), neck=(-8 * sag, 0, 18 * roll), head=(14 * roll, 0, 0),
                     tail=(10 * roll, 0, 14 * roll))
    # The paws go over with the body (legs limp), drawn in a little.
    R = Euler((0, math.radians(ang), 0), 'XYZ').to_matrix()
    for (leg, side) in PAWS:
        name = 'ik%s_%s' % (leg, side)
        p0 = REST[name]
        p1 = piv + R @ (p0 - piv) + drop
        tuck = Vector((0, 0.06 if leg == 'F' else -0.06, 0)) * roll
        d = (p1 - p0) * smooth(roll * 1.2) + tuck
        d.z = max(d.z, -p0.z + 0.02) if roll < 0.99 else d.z
        pose[name] = {'loc': tuple(d), 'rot': (0, ang * smooth(roll * 1.2), 0)}
    return pose
clip('death', 1.7, death)


# taunt: the snarl, head low and hackles up. 1.4 s.
def taunt(t):
    s = curve([(0, 0), (0.25, 1), (1.1, 1), (1.4, 0)], t)
    shake = math.sin(t * 40) * 2 * s
    return body_pose(t, hips=(0, 0.04 * s, -0.06 * s), hips_rot=(-4 * s, 0, 0), spine=(6 * s, 0, 0),
                     neck=(24 * s, 0, shake), head=(-16 * s, 0, 0), tail=(-20 * s, 0, 0))
clip('taunt', 1.4, taunt)


# roar: the head thrown up, the chest out, a long call, back down. 2.4 s (the Regal Beasts' war cry).
def roar(t):
    s = curve([(0, 0), (0.35, -0.3), (0.7, 1), (1.8, 1), (2.4, 0)], t)
    shake = math.sin(t * 30) * 1.5 * max(0.0, s)
    return body_pose(t, hips=(0, 0.03 * s, 0.02 * s), hips_rot=(-5 * s, 0, 0), spine=(-8 * s, 0, 0),
                     neck=(-30 * s, 0, shake), head=(-14 * s, 0, shake * 0.5), tail=(-10 * s, 0, 0))
clip('roar', 2.4, roar)


# land: coming down from a height (a cage roof, a wall): front paws first, the body sinks to take it,
# then rises. 1.0 s from touch-down (the engine moves the body down to the ground before it plays).
def land(t):
    sink = curve([(0, 0.2), (0.12, 1), (0.35, 0.8), (1.0, 0)], t)
    reach = curve([(0, 0.18), (0.10, 0.10), (0.4, 0.02), (1.0, 0)], t)
    return body_pose(t, hips=(0, 0.02 * sink, -0.14 * sink), hips_rot=(4 * sink, 0, 0), spine=(10 * sink, 0, 0),
                     neck=(14 * sink - 6, 0, 0), head=(-10 * sink, 0, 0), tail=(14 * sink, 0, 0),
                     paws={('F', 'L'): (reach, 0, 0), ('F', 'R'): (reach * 0.9, 0, 0),
                           ('B', 'L'): (curve([(0, -0.10), (0.18, 0), (1.0, 0)], t), curve([(0, 0.08), (0.18, 0), (1.0, 0)], t), 0),
                           ('B', 'R'): (curve([(0, -0.12), (0.22, 0), (1.0, 0)], t), curve([(0, 0.10), (0.22, 0), (1.0, 0)], t), 0)})
clip('land', 1.0, land)


def bake_clip(name, length, fn, loop):
    reset()
    act = bpy.data.actions.new(name + "_ctl")
    arm.animation_data_create()
    arm.animation_data.action = act
    n = int(round(length * FPS))
    for f in range(n + 1):
        t = f / FPS
        if loop and f == n: t = 0.0
        key_frame(f + 1, fn(t))
    scn.frame_start, scn.frame_end = 1, n + 1
    bpy.ops.object.mode_set(mode='POSE')
    for p in arm.pose.bones:
        target = p if hasattr(p, 'select') else p.bone   # (Blender 5 keeps bone selection on the pose bone)
        target.select = p.name in DEFORM
    bpy.ops.nla.bake(frame_start=1, frame_end=n + 1, only_selected=True, visual_keying=True, clear_constraints=False,
                     use_current_action=False, bake_types={'POSE'})
    bpy.ops.object.mode_set(mode='OBJECT')
    baked = arm.animation_data.action
    baked.name = name
    baked.use_fake_user = True
    bpy.data.actions.remove(act)
    arm.animation_data.action = None
    print("wolf_rig: %s %.2f s" % (name, length))


bpy.context.view_layer.objects.active = arm
arm.select_set(True)
for name, (length, fn, loop) in CLIPS.items():
    bake_clip(name, length, fn, loop)

# Drop the controls: constraints and non-deforming bones.
reset()
bpy.ops.object.mode_set(mode='POSE')
for p in pb:
    for c in list(p.constraints): p.constraints.remove(c)
bpy.ops.object.mode_set(mode='EDIT')
for b in list(arm.data.edit_bones):
    if not b.use_deform: arm.data.edit_bones.remove(b)
bpy.ops.object.mode_set(mode='OBJECT')
# Each baked action on its own NLA track so the exporter takes them all.
arm.animation_data_create()
for act in bpy.data.actions:
    tr = arm.animation_data.nla_tracks.new(); tr.name = act.name
    tr.strips.new(act.name, 1, act)
bpy.ops.object.select_all(action='DESELECT')
mesh.select_set(True); arm.select_set(True)
bpy.ops.export_scene.gltf(filepath=DST, export_format='GLB', export_image_format='AUTO', export_skins=True,
                          export_animations=True, export_animation_mode='NLA_TRACKS', export_def_bones=True,
                          export_yup=True, export_apply=False, export_force_sampling=True, export_frame_step=1)
print("wolf_rig: wrote", DST)

subprocess.check_call([shutil.which("python") or "python", "-c", """
import io, sys
sys.path.insert(0, sys.argv[1])
from glbio import Glb
from pad_textures import image_bytes, set_images
from PIL import Image
dst = sys.argv[2]
g = Glb(dst); repl = {}
for k in range(len(g.json.get("images", []))):
    im = Image.open(io.BytesIO(image_bytes(g, k)))
    if im.width > 1024:
        im = im.convert("RGB").resize((1024, 1024), Image.LANCZOS)
        buf = io.BytesIO(); im.save(buf, "JPEG", quality=90); repl[k] = buf.getvalue()
if repl: set_images(g, repl); g.save(dst)
print("wolf_rig: images at 1024,", [a["name"] for a in g.json["animations"]])
""", os.path.join(HERE, "..", "warden"), DST])
