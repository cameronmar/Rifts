"""The PC's held guard (F): forearms crossed in an X before the chest (Cameron, 15 Dec 2026), the sword in a
reverse grip - the end of the handle at the thumb, the blade running down from the fist, out past the right
elbow and in front of the body. A clip `guard_x`: from the idle's first pose into the guard over IN
seconds, then held to the end (the engine holds it while F is down, Simulation's pcGuard_).

The engine turns the sword over in the hand for the guard (Renderer::buildHeldModel's flip: 180 degrees about
the weapon's edge axis, so the grip stays in the fist and the blade points the other way). So the hand here
aims the UNflipped blade the opposite way to where the flipped one should go.

Usage: python guard_pose.py <body.glb> <out.glb> [--sockets <body>_sockets.json] [--strip out.jpg]
"""
import argparse, json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
import gs_styles as G
import polish as P

FPS = 60.0
IN, LEN = 0.18, 0.60
UP = np.array([0.0, 1.0, 0.0])
SIDES = ('Left', 'Right')
# The pose, in metres along the body's own axes (side: to its right; fwd: the way it faces).
CHEST_UP, CHEST_FWD = 0.42, 0.30       # where the wrists cross: before the mouth and nose, covering the face (from Spine02; 0.30, the chin, until Cameron asked 15 Dec)
CROSS = 0.06                           # each wrist past the middle, to the other side
DIP, BOW = 0.06, 10.0                  # knees bent a little, the trunk bowed into the guard (degrees)
HEAD = 14.0                            # the chin tucked (degrees)
DOWN = (0.55, 1.0, 0.30)               # the reversed blade's way from the fist: out to the right, down, forward


def copy_of(L): return {j: [v[0].copy(), v[1].copy(), v[2]] for j, v in L.items()}


def axes(rig):
    side = G.unit(rig.pos('RightUpLeg') - rig.pos('LeftUpLeg'))
    side = G.unit(side - (side @ UP) * UP)
    toes = sum(rig.pos(s + 'ToeBase') - rig.pos(s + 'Foot') for s in SIDES) * [1, 0, 1]
    fwd = G.unit(np.cross(side, UP))
    if fwd @ toes < 0: fwd = -fwd
    return side, fwd


def guard(rig, L0, sock):
    L = copy_of(L0)
    rig.set_local(L)
    side, fwd = axes(rig)
    feet = {s: rig.W[rig.index[s + 'Foot']].copy() for s in SIDES}
    h = rig.index['Hips']
    L[h][0] = L[h][0] + np.linalg.inv(rig.W[rig.parent[h]][:3, :3]) @ (-UP * DIP)
    rig.solve()
    for s in SIDES:
        knee = rig.pos(s + 'Leg').copy()
        mid = (rig.pos(s + 'UpLeg') + feet[s][:3, 3]) / 2
        G.solve_leg(rig, s, feet[s], mid + G.unit((knee - mid) + fwd * 0.02) * 0.6)   # the knee kept in its own plane (no flip)
    bow = G.axis_angle(side, math.radians(BOW))
    if (bow @ UP) @ fwd < 0: bow = bow.T
    rig.turn('Spine01', bow)
    nod = G.axis_angle(side, math.radians(HEAD))
    if (nod @ UP) @ fwd < 0: nod = nod.T
    rig.turn('Head', nod)                                     # chin down, eyes over the guard
    C = rig.pos('Spine02') + UP * CHEST_UP + fwd * CHEST_FWD
    prev = {}
    for s, sgn in (('Right', -1.0), ('Left', 1.0)):
        # Each wrist across the middle to the other side (the right a little nearer the foe, over the left);
        # the elbow low and out on its own side, so the forearms make the X.
        T = rig.W[rig.index[s + 'Hand']].copy()
        T[:3, 3] = C + side * sgn * CROSS + fwd * (0.03 if s == 'Right' else -0.01) + UP * (0.0 if s == 'Right' else -0.03)
        sh = rig.pos(s + 'Arm')
        pole = sh - side * sgn * 0.30 - UP * 0.70 + fwd * 0.15
        rig.arm(s, T, pole)
        # A straight wrist (the hand as it rests on the forearm)
        j = rig.index[s + 'Hand']
        rig.L[j][1] = rig.base[j][1].copy()
        rig.solve()
    # The reversed blade runs down from the fist, out past the right elbow and in front of the body (not into it);
    # the hand aims the unflipped blade the other way (the smallest turn of the hand that does).
    down = G.unit(side * DOWN[0] - UP * DOWN[1] + fwd * DOWN[2])
    want = -down
    W = rig.W[rig.index['RightHand']].copy()
    a = G.unit((W @ sock)[:3, 1])
    W[:3, :3] = G.rot_between(a, want) @ W[:3, :3]
    rig.set_world('RightHand', W)
    bend, roll = rig.swing_twist('Right', signed=True)
    # How far the reversed blade stays in front of the body: each point's distance ahead of the spine's line.
    Wb = rig.W[rig.index['RightHand']] @ sock
    o, y = Wb[:3, 3], -G.unit(Wb[:3, 1])
    spine = rig.pos('Spine01')
    ahead = min(float((o + y * k * 0.82 - spine) @ fwd) for k in np.linspace(0.0, 1.0, 9))
    return copy_of(rig.L), dict(wrist=float(bend), roll=float(roll), blade=float(math.degrees(math.acos(np.clip(G.unit((rig.W[rig.index['RightHand']] @ sock)[:3, 1]) @ want, -1, 1)))),
                                hands=float(np.linalg.norm(rig.pos('RightHand') - rig.pos('LeftHand'))), ahead=ahead)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('body'); ap.add_argument('out'); ap.add_argument('--sockets')
    a = ap.parse_args()
    g = Glb(a.body)
    rig = G.Rig(g)
    sj = json.load(open(a.sockets or a.body.replace('.glb', '_sockets.json')))
    sock = np.array(sj['RightHand']['matrix'], float).reshape(4, 4).T
    sock[:3, :3] /= np.linalg.norm(sock[:3, 0])
    L0 = rig.local('Idle_Life', 0.0)
    pose, info = guard(rig, L0, sock)
    print('guard_x: wrist bend %.0f, roll %+.0f deg; blade %.1f deg off its aim; hands %.2f m apart; reversed blade at least %.2f m ahead of the spine' % (info['wrist'], info['roll'], info['blade'], info['hands'], info['ahead']))
    times = np.arange(0.0, LEN + 1e-6, 1 / FPS)
    poses = []
    for t in times:
        u = P.smooth(min(1.0, t / IN))
        poses.append({j: [L0[j][0] * (1 - u) + pose[j][0] * u, G.nlerp(L0[j][1], pose[j][1], u)] for j in rig.order})
    c = P.Clip(rig, 'Idle_Life')
    c.animated = [j for j in rig.order if j in rig.joints]
    c.moved = [rig.index['Hips']]
    had = any(x['name'] == 'guard_x' for x in g.json['animations'])
    P.put(g, rig, c, times, poses, {'hold': round(IN + 0.02, 3)}, 'guard_x', had)
    G.compact(g)
    g.save(a.out)
    print('wrote', a.out)


if __name__ == '__main__':
    main()
