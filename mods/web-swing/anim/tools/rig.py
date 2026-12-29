# SPDX-License-Identifier: GPL-3.0-only
"""The generic body the poses are written for, and the generic skeleton they are baked on.

The angles and what they mean are from tools/anim/rig.py of Web Shooters (see ../SOURCE.txt). The skeleton is this
module's own: joint places from common body proportions, nothing measured on a character of any game.

Axes in the body's own frame: x = his left, y = up (along the web while he swings), z = forward. The rest pose is a T: arms out to
the sides, palms down, legs straight down. A pose is a turn per joint, measured from the T pose, relative to the parent joint.

Joint angles (degrees) a pose can set; what isn't set keeps the value in DEFAULT:
  root  (pitch, yaw, roll)     the whole body about the hips: + pitch = forward, + yaw = to his left, + roll = to his right
  move  (x, y, z)              the hips' offset, in hip heights
  spine, head, waist           (pitch, yaw, roll), the same signs; spine and head are shared out over two bones each
  aL aR (up, out, elbow, swivel)  up: 0 hanging, 90 level, 180 overhead; out: 0 in front, 90 to the side, 180 behind
  wL wR (bend, turn)           wrist: + bend = palm towards the forearm
  gL gR (fingers)              0 open, 1 fist
  lL lR (lift, out, knee, toe, twist)  lift: + = thigh forward, - = back; out: away from the other leg; toe: + = pointed
"""
import math

JOINTS = ["Hips", "Spine", "Chest", "Neck", "Head", "Pelvis", "Clavicle_L", "Clavicle_R", "UpperArm_L", "UpperArm_R", "Forearm_L", "Forearm_R",
          "Hand_L", "Hand_R", "Thigh_L", "Thigh_R", "Shin_L", "Shin_R", "Foot_L", "Foot_R"]
PARENT = [-1, 0, 1, 2, 3, 0, 2, 2, 6, 7, 8, 9, 10, 11, 5, 5, 14, 15, 16, 17]
IX = {b: i for i, b in enumerate(JOINTS)}
DEFAULT = dict(root=(0, 0, 0), move=(0, 0, 0), spine=(0, 0, 0), head=(0, 0, 0), waist=(0, 0, 0), aL=(12, 80, 15, 0), aR=(12, 80, 15, 0), wL=(0, 0), wR=(0, 0),
               gL=(.35,), gR=(.35,), lL=(0, 4, 5, 10, 5), lR=(0, 4, 5, 10, 5))
# What a body can do. Checked for every frame of every clip.
LIMITS = dict(spine=((-45, 75), (-50, 50), (-40, 40)), head=((-50, 50), (-75, 75), (-35, 35)), waist=((-40, 40), (-40, 40), (-30, 30)),
              aL=((-5, 182), (-45, 190), (0, 145), (-80, 80)), wL=((-60, 70), (-80, 80)), gL=((0, 1),),
              lL=((-45, 125), (-25, 60), (0, 145), (-25, 65), (-40, 45)))
for k in ("a", "w", "g", "l"):
    LIMITS[k + "R"] = LIMITS[k + "L"]


# ---- quaternions (x, y, z, w) and vectors ----
def qm(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qc(q): return (-q[0], -q[1], -q[2], q[3])
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def add(a, b): return tuple(x + y for x, y in zip(a, b))
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def mul(a, k): return tuple(x * k for x in a)
def norm(a): return math.sqrt(dot(a, a))
def unit(a): return mul(a, 1 / norm(a))


def qr(q, v):
    t = mul(cross(q[:3], v), 2)
    return add(add(v, mul(t, q[3])), cross(q[:3], t))


def rot(axis, deg):
    a = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}.get(axis) or unit(axis)
    s = math.sin(math.radians(deg) / 2)
    return (a[0] * s, a[1] * s, a[2] * s, math.cos(math.radians(deg) / 2))


def between(a, b):
    a, b = unit(a), unit(b)
    return unit((*cross(a, b), 1 + dot(a, b)))


def mirror(q): return (q[0], -q[1], -q[2], q[3])
def pyr(p, f=1.0): return qm(rot("y", p[1] * f), qm(rot("x", p[0] * f), rot("z", p[2] * f)))
def angle(a, b): return math.degrees(2 * math.acos(min(1, abs(dot(a, b)))))


# ---- a pose -> one turn per joint ----
def solve(pose):
    """({joint: turn}, hips' offset, (fingers left, right))"""
    p = {**DEFAULT, **pose}
    J = {"Hips": pyr(p["root"]), "Spine": pyr(p["spine"], .45), "Chest": pyr(p["spine"], .55),
         "Neck": pyr(p["head"], .4), "Head": pyr(p["head"], .6), "Pelvis": pyr(p["waist"])}
    for s in "LR":
        flip = mirror if s == "R" else (lambda q: q)       # everything is written for the left side
        up, out, elbow, swivel = p["a" + s]
        o, u = math.radians(out), math.radians(up)
        d = (math.sin(u) * math.sin(o), -math.cos(u), math.sin(u) * math.cos(o))
        arm = qm(rot(d, swivel), qm(rot((-math.cos(o), 0, math.sin(o)), up), rot("z", -90)))
        clav = rot("z", max(0, min(26, (up - 55) * .28)))
        J["Clavicle_" + s], J["UpperArm_" + s] = flip(clav), flip(qm(qc(clav), arm))
        J["Forearm_" + s] = flip(rot("y", -elbow))
        bend, turn = p["w" + s]
        J["Hand_" + s] = flip(qm(rot("x", turn), rot("z", -bend)))
        lift, aside, knee, toe, twist = p["l" + s]
        J["Thigh_" + s] = flip(qm(rot("z", aside), qm(rot("x", -lift), rot("y", twist))))
        J["Shin_" + s], J["Foot_" + s] = rot("x", knee), rot("x", toe)
    return J, p["move"], (p["gL"][0], p["gR"][0])


# ---- the generic skeleton ----
# Where each joint sits from its parent in the rest pose, for a body 1.8 m tall: x left, y up, z forward, meters. The same numbers are in
# wsa_skeleton_default() (web_swing_anim.c); test_web_swing_anim.c checks that the baked clips fit them.
OFFSET = dict(Hips=(0, .95, 0), Spine=(0, .06, 0), Chest=(0, .20, 0), Neck=(0, .27, 0), Head=(0, .10, .01), Pelvis=(0, 0, 0),
              Clavicle_L=(.03, .235, 0), UpperArm_L=(.16, .02, 0), Forearm_L=(.29, 0, 0), Hand_L=(.26, 0, 0),
              Thigh_L=(.095, -.02, 0), Shin_L=(0, -.43, 0), Foot_L=(0, -.42, 0))
EXTRA = dict(Crown=("Head", (0, .21, 0)), Toe_L=("Foot_L", (0, -.055, .16)), Fingers_L=("Hand_L", (.09, 0, 0)))
for t in (OFFSET, EXTRA):
    for k in [k for k in t if k.endswith("_L")]:
        v = t[k]
        t[k[:-1] + "R"] = (v[0][:-1] + "R", (-v[1][0], *v[1][1:])) if t is EXTRA else (-v[0], *v[1:])
HIP = OFFSET["Hips"][1]


def fk(J, move=(0, 0, 0)):
    """{joint: place}, feet at 0 in the rest pose; plus the ends in EXTRA"""
    Q, P = {}, {}
    for i, b in enumerate(JOINTS):
        if PARENT[i] < 0:
            Q[b], P[b] = J[b], add(OFFSET[b], mul(move, HIP))
        else:
            p = JOINTS[PARENT[i]]
            Q[b], P[b] = qm(Q[p], J[b]), add(P[p], qr(Q[p], OFFSET[b]))
    for k, (b, v) in EXTRA.items():
        P[k] = add(P[b], qr(Q[b], v))
    return P
