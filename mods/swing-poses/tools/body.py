# SPDX-License-Identifier: MIT
"""The body the poses are written for: joint angles -> one rotation per joint, and where the joints end up.

Axes: x = right, y = forward, z = up, right-handed, meters. The rest pose is a T: arms out, palms down, legs straight.
A rotation is relative to the parent joint and is nothing at all in the rest pose. Quaternions are (x, y, z, w).

Angles in degrees; a pose sets what it needs, the rest comes from STAND:
  root, spine, head  (pitch, yaw, roll)             + = forward, to the left, to the right. spine and head cover two joints each
  move               (x, y, z)                      of the hips, in hip heights
  aL aR              (up, out, elbow, swivel)       up: 0 hanging, 90 level, 180 overhead. out: 0 ahead, 90 to the side, 180 behind
  wL wR              (bend, turn)                   + bend = palm towards the forearm
  gL gR              (grip,)                        0 open hand, 1 fist
  lL lR              (lift, out, knee, toe, twist)  lift + = thigh forward. toe + = pointed. twist + = knee turned out
"""
import math

JOINTS = ("Hips", "Spine", "Chest", "Neck", "Head", "Clavicle_L", "Clavicle_R", "UpperArm_L", "UpperArm_R", "Forearm_L", "Forearm_R",
          "Hand_L", "Hand_R", "Thigh_L", "Thigh_R", "Shin_L", "Shin_R", "Foot_L", "Foot_R")
PARENT = (-1, 0, 1, 2, 3, 2, 2, 5, 6, 7, 8, 9, 10, 0, 0, 13, 14, 15, 16)

STAND = dict(root=(0, 0, 0), spine=(0, 0, 0), head=(0, 0, 0), move=(0, 0, 0), aL=(10, 84, 18, 0), aR=(10, 84, 18, 0), wL=(0, 0), wR=(0, 0),
             gL=(.3,), gR=(.3,), lL=(1, 4, 6, 5, 6), lR=(1, 4, 6, 5, 6))

# How far a healthy body goes. Poses ease into these on the last few degrees.
RANGE = dict(spine=((-45, 70), (-50, 50), (-38, 38)), head=((-50, 48), (-72, 72), (-35, 35)), a=((-5, 180), (-40, 185), (0, 144), (-80, 80)),
             w=((-62, 70), (-70, 70)), l=((-45, 122), (-22, 58), (0, 142), (-24, 65), (-38, 45)))

# From the parent joint in the rest pose, for a body 1.8 m tall. Common proportions; the same numbers are in sp_skeleton_default().
OFFSET = dict(Hips=(0, 0, .95), Spine=(0, 0, .06), Chest=(0, 0, .20), Neck=(0, 0, .27), Head=(0, .01, .10), Clavicle=(.03, 0, .235), UpperArm=(.16, 0, .02),
              Forearm=(.29, 0, 0), Hand=(.26, 0, 0), Thigh=(.095, 0, -.02), Shin=(0, 0, -.43), Foot=(0, 0, -.42))
HIP = OFFSET["Hips"][2]


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + bw * ax + ay * bz - az * by, aw * by + bw * ay + az * bx - ax * bz, aw * bz + bw * az + ax * by - ay * bx, aw * bw - ax * bx - ay * by - az * bz)


def chain(*q):
    out = (0, 0, 0, 1)
    for k in q:
        out = qmul(out, k)
    return out


def about(axis, degrees):
    n = math.sqrt(sum(v * v for v in axis))
    s = math.sin(math.radians(degrees) / 2) / n
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(math.radians(degrees) / 2))


def rotate(q, v):
    p = qmul(qmul(q, (*v, 0)), (-q[0], -q[1], -q[2], q[3]))
    return p[:3]


X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def back(angles, share):
    pitch, yaw, roll = (v * share for v in angles)
    return chain(about(Z, yaw), about(X, -pitch), about(Y, roll))


def left_side(p, s):
    """Shoulder to hand and thigh to foot, written for the left; the right is the mirror image."""
    up, out, elbow, swivel = p["a" + s]
    u, o = math.radians(up), math.radians(out)
    shrug = about(Y, max(0, min(24, (up - 60) * .25)))
    raised = chain(about((-math.sin(u) * math.sin(o), math.sin(u) * math.cos(o), -math.cos(u)), swivel), about((math.cos(o), math.sin(o), 0), up), about(Y, -90))
    bend, turn = p["w" + s]
    lift, aside, knee, toe, twist = p["l" + s]
    return dict(Clavicle=shrug, UpperArm=qmul((-shrug[0], -shrug[1], -shrug[2], shrug[3]), raised), Forearm=about(Z, -elbow), Hand=chain(about(X, -turn), about(Y, -bend)),
                Thigh=chain(about(Y, aside), about(X, lift), about(Z, twist)), Shin=about(X, -knee), Foot=about(X, -toe))


def solve(pose):
    """({joint: rotation}, move, (grip left, right))"""
    p = {**STAND, **pose}
    q = dict(Hips=back(p["root"], 1), Spine=back(p["spine"], .5), Chest=back(p["spine"], .5), Neck=back(p["head"], .45), Head=back(p["head"], .55))
    for s in "LR":
        for k, v in left_side(p, s).items():
            q[f"{k}_{s}"] = v if s == "L" else (v[0], -v[1], -v[2], v[3])
    return q, tuple(p["move"]), (p["gL"][0], p["gR"][0])


def places(q, move=(0, 0, 0)):
    """({joint: place}, {joint: rotation in the body's frame}); the ground is at z = 0 in the rest pose."""
    at, turned = {}, {}
    for j, up in zip(JOINTS, PARENT):
        v = OFFSET[j.split("_")[0]]
        v = (-v[0], v[1], v[2]) if j.endswith("_L") else v
        if up < 0:
            turned[j], at[j] = q[j], tuple(a + b * HIP for a, b in zip(v, move))
        else:
            u = JOINTS[up]
            turned[j], at[j] = qmul(turned[u], q[j]), tuple(a + b for a, b in zip(at[u], rotate(turned[u], v)))
    return at, turned


def lowest(q, move):
    """The height of whatever is nearest to the ground: soles, hands, knees, or the back in a roll."""
    at, turned = places(q, move)
    low = [at[j][2] - r for j, r in (("Head", .1), ("Neck", .09), ("Chest", .13), ("Spine", .12), ("Hips", .12), ("UpperArm_L", .065), ("UpperArm_R", .065), ("Forearm_L", .045),
                                     ("Forearm_R", .045), ("Hand_L", .03), ("Hand_R", .03), ("Shin_L", .06), ("Shin_R", .06))]
    for s in "LR":
        low += [at["Foot_" + s][2] + rotate(turned["Foot_" + s], (0, y, -.08))[2] for y in (-.06, .16)]
        low += [at["Hand_" + s][2] + rotate(turned["Hand_" + s], (.15 if s == "R" else -.15, 0, 0))[2] - .015]
    return min(low)
