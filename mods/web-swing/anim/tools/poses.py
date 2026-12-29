# SPDX-License-Identifier: GPL-3.0-only
"""Our own poses and moves for every clip of the web shooters, written by hand as joint angles (what they mean: rig.py).
The clip ids are those of dreddsy's GTA-6-Webshooters; none of its or Fortnite's movement is in here.

A clip is either
  loop(pose, waves...)      a held pose with movement on top: wave = (joint, angles, turns per loop, phase 0..1), always closes
  moves((t, pose), ...)     key poses at times in seconds, joined by smooth curves
In the air the frame is Link's own: up is along the web. `ground=True` puts the lowest point of the body on the floor."""
import math

from rig import DEFAULT, LIMITS


def P(base=None, **kw):
    return {**(base or {}), **kw}


def flip(p):
    """The same pose, left and right swapped."""
    out = {}
    for k, v in p.items():
        if k in ("root", "spine", "head", "waist"):
            out[k] = (v[0], -v[1], -v[2])
        elif k == "move":
            out[k] = (-v[0], v[1], v[2])
        else:
            out[{"L": "R", "R": "L"}[k[-1]].join((k[:-1], ""))] = v
    return out


def plus(p, **kw):
    """Adds angles to a pose."""
    q = {**DEFAULT, **p}
    for k, v in kw.items():
        q[k] = tuple(a + b for a, b in zip(q[k], tuple(v) + (0,) * (len(q[k]) - len(v))))
    return q


def ease(v, lo, hi, soft=8):
    """Slows a joint down over the last degrees before its limit, so that it never hits it."""
    if v < lo + soft:
        return lo + soft * math.exp((v - lo) / soft - 1)
    return hi - soft * math.exp((hi - v) / soft - 1) if v > hi - soft else v


def within(p):
    return {j: tuple(ease(v, *lim) for v, lim in zip(a, LIMITS[j])) if j in LIMITS and j[0] != "g" else a for j, a in p.items()}


class Clip:
    def __init__(self, at, seconds, loop, rate, ground=False, upper=False):
        self.at, self.seconds, self.loop, self.rate, self.ground, self.upper = lambda t: within(at(t)), seconds, loop, rate, ground, upper


def loop(seconds, pose, *waves, rate=4, ground=False):
    def at(t):
        q = {**DEFAULT, **pose}
        for k, amp, turns, phase in waves:
            s = math.sin(2 * math.pi * (turns * t / seconds + phase))
            q[k] = tuple(a + b * s for a, b in zip(q[k], tuple(amp) + (0,) * (len(q[k]) - len(amp))))
        return q
    return Clip(at, seconds, True, rate, ground)


def moves(seconds, *keys, rate=10, ground=False, upper=False):
    keys = [(t, {**DEFAULT, **p}) for t, p in keys]
    T = [t for t, _ in keys]

    def at(t):
        k = max(0, min(len(T) - 2, sum(x <= t for x in T) - 1))
        a, b = keys[k][1], keys[k + 1][1]
        h = T[k + 1] - T[k]
        x = max(0, min(1, (t - T[k]) / h))

        def slope(i, n, j):                    # smooth through a key, flat where the direction changes and at both ends
            if i in (0, len(T) - 1):
                return 0
            v0, v1, v2 = (keys[i + d][1][n][j] for d in (-1, 0, 1))
            s0, s1 = (v1 - v0) / (T[i] - T[i - 1]), (v2 - v1) / (T[i + 1] - T[i])
            return 0 if s0 * s1 <= 0 else 2 * s0 * s1 / (s0 + s1)
        out = {}
        for n in a:
            v = []
            for j in range(len(a[n])):
                m0, m1 = slope(k, n, j) * h, slope(k + 1, n, j) * h
                v.append(a[n][j] * (2 * x**3 - 3 * x * x + 1) + m0 * (x**3 - 2 * x * x + x) + b[n][j] * (3 * x * x - 2 * x**3) + m1 * (x**3 - x * x))
            out[n] = tuple(v)
        return out
    return Clip(at, seconds, False, rate, ground, upper)


# ---------------------------------------------------------------- swinging on one hand (the right), five places on the arc
WEB = dict(aR=(164, 72, 10, 0), gR=(1,), wR=(-8, 0))                      # the web arm; the strand decides its last few degrees
ARC1 = {
    1: P(WEB, spine=(-14, -6, 0), head=(16, 8, 0), aL=(50, 106, 30, 0), lL=(-22, 8, 62, 45, 5), lR=(-6, 6, 88, 40, 5)),    # just caught it: chest out, legs behind
    2: P(WEB, spine=(-6, -12, 3), head=(8, 10, 0), aL=(62, 100, 22, 0), lL=(-14, 8, 30, 50, 5), lR=(48, 8, 82, 35, 8)),    # dropping in: right knee leads
    3: P(WEB, spine=(-16, -8, 0), head=(6, 6, 0), aL=(46, 116, 14, 0), lL=(-20, 6, 18, 60, 5), lR=(-10, 5, 34, 60, 5)),    # the bottom, flat out: one long line
    4: P(WEB, spine=(14, -10, 0), head=(-4, 8, 0), aL=(74, 60, 20, 0), lL=(72, 10, 22, 45, 5), lR=(48, 8, 40, 45, 5)),     # up the far side: legs kicked ahead
    5: P(WEB, spine=(20, 10, -4), head=(-8, -14, 0), aL=(92, 84, 24, 0), lL=(96, 16, 102, 35, 8), lR=(58, 12, 96, 40, 8)),  # the top: knees up, looking for the next one
}
# leaning into a turn: the hips swing out, the inside leg folds, the free arm balances
LEAN_L = dict(root=(0, 10, -20), spine=(2, 8, 12), head=(0, 12, 6), lL=(8, 6, 18), lR=(-4, 16, -8), aL=(22, -8, 0))
LEAN_R = dict(root=(0, -10, 20), spine=(2, -8, -12), head=(0, -12, -6), lR=(8, 6, 18), lL=(-4, 16, -8), aL=(34, -2, -6))


def swing1(p):
    return loop(4.2, p, ("root", (3, 9, 3), 1, 0), ("spine", (4, 5, 3), 2, .1), ("head", (3, 9, 2), 1, .35), ("aL", (11, 14, 9), 1, .2), ("aL", (4, 0, 5), 3, .5),
                ("lL", (11, 2, 13, 5), 2, 0), ("lR", (11, 2, 13, 5), 2, .5), ("lL", (4, 1, 7), 3, .3), ("lR", (3, 1, 6), 1, .7), ("aR", (0, 6, 5), 1, .1))


# ---------------------------------------------------------------- on two hands
WEB2 = dict(aR=(146, 34, 22, 0), aL=(138, 30, 34, 0), gR=(1,), gL=(1,), wR=(-6, 0), wL=(-6, 0))
ARC2 = {
    1: P(WEB2, spine=(-18, 0, 0), head=(18, 0, 0), lL=(-20, 6, 76, 45, 5), lR=(-24, 6, 58, 45, 5)),
    2: P(WEB2, spine=(-4, 6, 0), head=(10, -4, 0), lL=(42, 8, 78, 40, 8), lR=(-16, 6, 36, 50, 5)),
    3: P(WEB2, spine=(-18, 0, 0), head=(8, 0, 0), lL=(-14, 5, 20, 62, 5), lR=(-20, 5, 26, 62, 5)),
    4: P(WEB2, spine=(10, 0, 0), head=(-8, 0, 0), lL=(80, 14, 12, 50, 8), lR=(72, 14, 18, 50, 8)),
    5: P(WEB2, spine=(14, 0, 0), head=(-10, 0, 0), lL=(104, 24, 108, 30, 12), lR=(98, 24, 112, 30, 12)),
}
LEAN2_L = {k: v for k, v in LEAN_L.items() if k != "aL"}
LEAN2_R = {k: v for k, v in LEAN_R.items() if k != "aL"}


def swing2(p):
    return loop(3.7, p, ("root", (4, 6, 4), 1, 0), ("spine", (5, 3, 3), 2, .1), ("head", (3, 10, 2), 1, .3), ("lL", (12, 2, 14, 5), 2, 0), ("lR", (12, 2, 14, 5), 2, .4),
                ("lL", (4, 1, 6), 3, .2), ("aL", (0, 4, 10), 1, .2), ("aR", (0, 4, 10), 1, .7))


CLIPS = {}
for k in range(1, 6):
    for side, l1, l2 in (("", {}, {}), ("l", LEAN_L, LEAN2_L), ("r", LEAN_R, LEAN2_R)):
        CLIPS[f"a{k}{side}"] = swing1(plus(ARC1[k], **l1))
        CLIPS[f"b{k}{side}"] = swing2(plus(ARC2[k], **l2))

# ---------------------------------------------------------------- throwing the web
AIR = P(spine=(4, 0, 0), aL=(52, 95, 28, 0), aR=(52, 95, 28, 0), lL=(26, 8, 48, 35, 5), lR=(-8, 8, 40, 40, 5))
CLIPS["up1"] = moves(.5, (0, P(AIR, spine=(8, 14, 0), aR=(64, 60, 105, 0), gR=(.8,))),
                     (.14, P(AIR, spine=(-10, -14, 4), head=(-20, 0, 0), aR=(160, 66, 4, 0), gR=(.1,), wR=(-35, 0), aL=(40, 130, 40, 0), lL=(38, 8, 66, 40, 5))),
                     (.32, P(AIR, spine=(-6, -10, 2), head=(-14, 2, 0), aR=(162, 68, 16, 0), gR=(1,), wR=(-5, 0), aL=(46, 122, 34, 0), lL=(20, 8, 58, 42, 5), lR=(-14, 8, 56, 42, 5))),
                     (.5, P(ARC1[1], head=(8, 6, 0))), rate=14)
CLIPS["down1"] = moves(.5, (0, P(AIR, spine=(0, 16, 0), aR=(82, 78, 112, 0), gR=(.8,))),
                       (.14, P(AIR, spine=(20, -16, 0), head=(4, 0, 0), aR=(74, 12, 4, 0), gR=(.1,), wR=(-35, 0), aL=(50, 132, 40, 0), lR=(-20, 8, 50, 45, 5))),
                       (.32, P(AIR, spine=(10, -12, 0), head=(0, 4, 0), aR=(120, 18, 26, 0), gR=(1,), wR=(-5, 0), aL=(56, 118, 32, 0))),
                       (.5, P(ARC1[2], spine=(0, -10, 2))), rate=14)
CLIPS["up2"] = moves(.5, (0, P(AIR, spine=(16, 0, 0), head=(4, 0, 0), aL=(66, 45, 112, 0), aR=(66, 45, 112, 0), gL=(.8,), gR=(.8,), lL=(54, 10, 80, 30, 5), lR=(48, 10, 84, 30, 5))),
                     (.14, P(AIR, spine=(-16, 0, 0), head=(-18, 0, 0), aL=(152, 48, 4, 0), aR=(154, 48, 4, 0), gL=(.1,), gR=(.1,), wL=(-35, 0), wR=(-35, 0), lL=(-10, 8, 40, 48, 5), lR=(-18, 8, 34, 48, 5))),
                     (.32, P(ARC2[1], spine=(-14, 0, 0), head=(4, 0, 0), aL=(144, 34, 26, 0))), (.5, ARC2[1]), rate=14)
CLIPS["down2"] = moves(.5, (0, P(AIR, spine=(0, 0, 0), aL=(84, 74, 116, 0), aR=(84, 74, 116, 0), gL=(.8,), gR=(.8,))),
                       (.14, P(AIR, spine=(26, 0, 0), head=(-6, 0, 0), aL=(76, 8, 4, 0), aR=(76, 8, 4, 0), gL=(.1,), gR=(.1,), wL=(-35, 0), wR=(-35, 0), lL=(4, 8, 60, 40, 5), lR=(-16, 8, 54, 45, 5))),
                       (.32, P(AIR, spine=(8, 0, 0), aL=(122, 18, 34, 0), aR=(124, 18, 28, 0), gL=(1,), gR=(1,))), (.5, P(ARC2[2], spine=(0, 4, 0))), rate=14)

# ---------------------------------------------------------------- low over the ground, and hanging still
CLIPS["low"] = loop(4.2, P(WEB, root=(-24, 0, 0), spine=(24, -8, 0), head=(4, 8, 0), aL=(60, 100, 26, 0), lL=(100, 8, 34, 40, 5), lR=(86, 8, 62, 35, 5)),
                    ("root", (4, 6, 4), 1, 0), ("spine", (4, 4, 3), 2, .2), ("aL", (9, 14, 8), 1, .3), ("aL", (4, 0, 6), 3, 0), ("lL", (6, 2, 14, 5), 2, 0), ("lR", (6, 2, 14, 5), 2, .45), ("head", (3, 9, 2), 1, .4))
CLIPS["hang"] = loop(3.2, P(aR=(158, 40, 14, 0), aL=(128, 16, 62, 0), gR=(1,), gL=(1,), spine=(2, -4, 0), head=(-4, 8, 0), lL=(38, 4, 76, 35, 0), lR=(10, 4, 24, 50, 0)),
                     ("root", (3, 7, 3), 1, 0), ("spine", (3, 3, 2), 1, .25), ("head", (4, 16, 2), 1, .5), ("lL", (5, 1, 7, 6), 1, .3), ("lR", (6, 1, 5, 6), 1, .6), ("aL", (0, 0, 4), 2, 0), ("aR", (0, 0, 4), 2, .5))
# skimming the street on the inside of a turn: legs reach ahead, pass under, trail
GROUND = {
    1: P(WEB, root=(-10, 14, -26), spine=(4, 6, 12), head=(4, -8, 8), aL=(46, 88, 16, 0), lL=(62, 14, 30, 5, 5), lR=(34, 10, 74, 25, 5)),
    2: P(WEB, root=(-16, 10, -30), spine=(12, 4, 14), head=(2, -6, 8), aL=(40, 78, 12, 0), lL=(78, 14, 58, 10, 5), lR=(58, 10, 84, 15, 5)),
    3: P(WEB, root=(-8, 6, -28), spine=(8, 0, 12), head=(4, -4, 8), aL=(44, 104, 14, 0), lL=(48, 16, 96, 20, 5), lR=(76, 10, 92, 20, 5)),
    4: P(WEB, root=(4, 0, -22), spine=(-6, -4, 10), head=(8, 0, 6), aL=(60, 100, 20, 0), lL=(4, 12, 74, 40, 5), lR=(44, 10, 66, 35, 5)),
}
for k, p in GROUND.items():
    m = flip(p)                                            # to the other side, but the web stays in the right hand
    m = P(m, aR=WEB["aR"], gR=WEB["gR"], wR=WEB["wR"], aL=(p["aL"][0] + 22, 96, 24, 0), gL=(.35,), wL=(0, 0))
    for side, q in (("l", p), ("r", m)):
        CLIPS[f"g{side}{k}"] = loop(1.0, q, ("root", (3, 3, 3), 1, 0), ("head", (3, 5, 2), 1, .7), ("aL", (13, 10, 9), 1, .3), ("lL", (10, 2, 13, 5), 1, 0), ("lR", (10, 2, 13, 5), 1, .4), ("spine", (4, 2, 2), 1, .6), rate=8)

# ---------------------------------------------------------------- letting go
LETGO = P(spine=(-8, 0, 0), head=(6, 0, 0), aR=(150, 50, 20, 0), aL=(80, 100, 20, 0), lL=(10, 8, 40, 45, 5), lR=(-10, 8, 36, 45, 5))
OPEN = P(spine=(-12, 0, 0), head=(6, 0, 0), aL=(104, 88, 14, 0), aR=(104, 88, 14, 0), gL=(.1,), gR=(.1,), lL=(-6, 14, 26, 55, 5), lR=(12, 14, 44, 50, 5))
TUCK = P(spine=(46, 0, 0), head=(26, 0, 0), aL=(50, 22, 78, 0), aR=(50, 22, 78, 0), gL=(.8,), gR=(.8,), lL=(114, 8, 126, 25, 5), lR=(110, 8, 128, 25, 5))
DOWN = P(spine=(6, 0, 0), head=(12, 0, 0), aL=(84, 72, 50, 0), aR=(68, 62, 56, 0), lL=(42, 10, 62, 25, 5), lR=(6, 8, 44, 35, 5))      # how every trick ends: ready to fall


# the moment a trick is done, one of its own for each: caught mid-stride, a fist up, one knee high ...
END = {
    "r0": P(OPEN, spine=(-10, 14, 0), aL=(138, 62, 18, 0), aR=(58, 122, 30, 0), lL=(62, 10, 84, 30, 5), lR=(-18, 8, 30, 55, 5)),
    "rm45": P(OPEN, spine=(-2, -10, 4), aL=(92, 112, 40, 0), aR=(66, 58, 62, 0), lL=(8, 14, 38, 45, 5), lR=(46, 18, 82, 25, 5)),
    "rground": P(OPEN, spine=(4, 6, 0), aL=(76, 104, 30, 0), aR=(112, 60, 34, 0), lL=(44, 14, 40, 30, 5), lR=(-16, 12, 40, 40, 5)),
    "r45": P(OPEN, spine=(-8, -12, 4), aL=(70, 100, 36, 0), aR=(160, 60, 16, 0), gR=(.9,), lL=(-14, 12, 40, 55, 5), lR=(58, 12, 92, 30, 5)),
    "r45b": P(OPEN, spine=(-20, -8, 0), aL=(118, 108, 20, 0), aR=(84, 110, 26, 0), lL=(-20, 16, 58, 50, 5), lR=(-8, 10, 22, 58, 5)),
    "r45c": P(OPEN, spine=(4, 12, -4), aL=(40, 96, 50, 0), aR=(126, 50, 30, 0), lL=(40, 10, 70, 30, 5), lR=(-10, 16, 36, 50, 5)),
    "r90": P(OPEN, spine=(10, 12, -6), aL=(110, 64, 44, 0), aR=(60, 116, 24, 0), lL=(22, 22, 58, 40, 5), lR=(54, 12, 70, 30, 5)),
    "r90b": P(OPEN, spine=(2, -10, 8), aL=(66, 88, 56, 0), aR=(142, 80, 12, 0), lL=(50, 20, 64, 30, 5), lR=(-6, 20, 30, 50, 5)),
}


def turned(p, pitch=0, yaw=0, roll=0):
    return plus(p, root=(pitch, yaw, roll))


ARMS_IN = dict(aL=(46, 18, 112, 0), aR=(46, 18, 112, 0), gL=(.8,), gR=(.8,))
CLIPS["r0"] = moves(1.3, (0, LETGO), (.2, turned(P(OPEN, spine=(-24, 0, 0)), -12, -20)),                      # bottom: a long leap with a full twist
                    (.55, turned(P(OPEN, **ARMS_IN, spine=(-6, 0, 0), lL=(-4, 3, 10, 60, 0), lR=(-4, 3, 14, 60, 0)), -6, 170)),
                    (.85, turned(P(OPEN, **ARMS_IN, lL=(0, 5, 14, 55, 0), lR=(6, 5, 26, 55, 0)), 0, 318)), (1.05, turned(END["r0"], 4, 360)), (1.3, turned(DOWN, 0, 360)))
CLIPS["rm45"] = moves(1.2, (0, LETGO), (.25, P(LETGO, root=(-14, 8, 0), spine=(-20, 6, 0), aR=(130, 110, 30, 0), aL=(96, 120, 24, 0), lL=(-22, 10, 58, 50, 5), lR=(-14, 10, 74, 50, 5))),   # still going down: arch, then snap the knees up
                      (.55, P(root=(12, -6, 0), spine=(30, -6, 0), head=(-6, 0, 0), aL=(72, 60, 40, 0), aR=(76, 62, 44, 0), lL=(92, 14, 92, 25, 8), lR=(76, 14, 104, 25, 8))),
                      (.85, P(END["rm45"], root=(4, 0, 0))), (1.2, DOWN))
CLIPS["rm90"] = moves(1.2, (0, P(LETGO, spine=(-18, 0, 0))), (.3, turned(P(OPEN, spine=(8, 24, 0), aL=(120, 70, 50, 0), aR=(70, 120, 30, 0), lL=(56, 16, 70, 30, 5), lR=(-16, 12, 62, 40, 5)), -14, 60, -14)),   # let go at the very start: a rolling half turn there and back
                      (.65, turned(P(OPEN, spine=(12, -20, 0), aL=(74, 110, 28, 0), aR=(122, 74, 48, 0), lL=(-14, 14, 58, 40, 5), lR=(52, 16, 72, 30, 5)), 8, 28, 14)), (1.2, DOWN))
CLIPS["rground"] = moves(1.1, (0, P(LETGO, spine=(10, 0, 0), lL=(40, 8, 70, 15, 5), lR=(10, 8, 50, 25, 5))), (.2, turned(P(TUCK, spine=(24, 0, 0), lL=(84, 10, 100, 20, 5), lR=(44, 10, 100, 25, 5)), 14, 60)),    # off the ground: a hop, spinning low
                         (.5, turned(P(TUCK, spine=(18, 0, 0), aL=(66, 40, 96, 0), aR=(66, 40, 96, 0), lL=(74, 14, 96, 20, 5), lR=(62, 14, 100, 20, 5)), 8, 215)),
                         (.8, turned(END["rground"], 4, 345)), (1.1, turned(DOWN, 0, 360)))
CLIPS["r45"] = moves(1.4, (0, LETGO), (.2, turned(P(OPEN, spine=(-30, 0, 0), aL=(165, 40, 10, 0), aR=(168, 40, 10, 0)), -28)), (.5, turned(TUCK, -150)), (.8, turned(TUCK, -290)),        # tucked backflip
                     (1.05, turned(END["r45"], -352)), (1.4, turned(DOWN, -360)))
CLIPS["r45b"] = moves(1.5, (0, LETGO), (.22, turned(P(OPEN, spine=(16, 0, 0), aL=(160, 40, 14, 0), aR=(164, 40, 14, 0), lL=(-26, 10, 40, 55, 5), lR=(-20, 10, 46, 55, 5)), 30)),        # front flip, piked, opening late
                      (.55, turned(P(TUCK, spine=(40, 0, 0), aL=(66, 14, 14, 0), aR=(66, 14, 14, 0), lL=(112, 6, 24, 55, 0), lR=(112, 6, 24, 55, 0)), 158)), (.9, turned(P(TUCK, spine=(26, 0, 0)), 300)), (1.15, turned(END["r45b"], 352)), (1.5, turned(DOWN, 360)))
CLIPS["r45c"] = moves(1.5, (0, LETGO), (.2, turned(P(OPEN, spine=(-26, 0, 0), aL=(160, 50, 10, 0), aR=(165, 40, 10, 0)), -30, 8)), (.5, turned(P(OPEN, **ARMS_IN, spine=(-12, 0, 0), lL=(-4, 3, 8, 60, 0), lR=(-4, 3, 8, 60, 0)), -140, 90)),   # stretched backflip with a full twist
                      (.8, turned(P(OPEN, **ARMS_IN, spine=(-6, 0, 0), lL=(0, 3, 8, 60, 0), lR=(0, 3, 8, 60, 0)), -262, 260)), (1.1, turned(END["r45c"], -350, 355)), (1.5, turned(DOWN, -360, 360)))
CLIPS["r90"] = moves(1.6, (0, P(LETGO, spine=(10, 0, 0))), (.25, turned(P(OPEN, spine=(-30, 0, 0), aL=(150, 70, 10, 0), aR=(150, 70, 10, 0), lL=(-20, 20, 20, 60, 5), lR=(-20, 20, 20, 60, 5)), -34)),             # the top: a slow open backflip, legs wide
                     (.65, turned(P(OPEN, spine=(-14, 0, 0), aL=(96, 90, 6, 0), aR=(96, 90, 6, 0), lL=(10, 44, 6, 60, 10), lR=(10, 44, 6, 60, 10)), -172)), (1.05, turned(P(TUCK, spine=(24, 0, 0), aL=(72, 50, 50, 0), aR=(72, 50, 50, 0), lL=(84, 20, 80, 30, 8), lR=(70, 20, 86, 30, 8)), -310)),
                     (1.3, turned(END["r90"], -354)), (1.6, turned(DOWN, -360)))
CLIPS["r90b"] = moves(1.6, (0, P(LETGO, spine=(10, 0, 0))), (.25, turned(P(OPEN, spine=(0, 0, 16), aL=(150, 85, 8, 0), aR=(120, 85, 20, 0), lL=(8, 26, 30, 50, 5), lR=(-10, 26, 20, 55, 5)), 0, 0, 34)),               # a cartwheel in the air
                      (.65, turned(P(OPEN, spine=(0, 0, 8), aL=(150, 88, 6, 0), aR=(150, 88, 6, 0), lL=(0, 48, 8, 60, 10), lR=(0, 48, 8, 60, 10)), 6, 0, 176)), (1.05, turned(P(OPEN, spine=(14, 0, 0), aL=(80, 70, 40, 0), aR=(80, 70, 40, 0), lL=(60, 22, 74, 35, 8), lR=(40, 22, 70, 35, 8)), 4, 0, 312)),
                      (1.3, turned(END["r90b"], 0, 0, 355)), (1.6, turned(DOWN, 0, 0, 360)))

# ---------------------------------------------------------------- in the air
FALL = P(root=(8, 0, 0), spine=(4, 0, 0), head=(14, 0, 0), aL=(122, 74, 34, 0), aR=(86, 92, 34, 0), gL=(.2,), gR=(.2,), lL=(38, 12, 62, 25, 5), lR=(-2, 10, 40, 35, 5))
CLIPS["fallinto"] = moves(1.1, (0, DOWN), (.35, P(FALL, root=(-6, 0, 0), spine=(-8, 0, 0), head=(4, 0, 0), aL=(148, 70, 20, 0), aR=(108, 92, 34, 0), lL=(12, 10, 30, 45, 5), lR=(-10, 8, 24, 50, 5))),
                          (.75, P(FALL, root=(12, 0, 0), aL=(100, 92, 40, 0), aR=(112, 72, 44, 0), lL=(8, 12, 44, 30, 5), lR=(34, 10, 60, 30, 5))), (1.1, FALL), rate=8)
CLIPS["fallloop"] = loop(2.4, FALL, ("root", (4, 7, 6), 1, .5), ("spine", (4, 8, 4), 1, .7), ("aL", (22, 0, 12), 2, 0), ("aL", (0, 20, 0), 2, .25), ("aR", (22, 0, 12), 2, .45), ("aR", (0, 20, 0), 2, .7),     # arms and legs row for balance
                         ("lL", (18, 2, 0, 6), 2, .1), ("lL", (0, 0, 20), 2, .3), ("lR", (18, 2, 0, 6), 2, .6), ("lR", (0, 0, 20), 2, .8),
                         ("head", (3, 8, 2), 1, .5), rate=6)
CLIPS["freefall"] = loop(1.6, P(root=(74, 0, 0), spine=(-16, 0, 0), head=(-34, 0, 0), aL=(40, 104, 14, 0), aR=(40, 104, 14, 0), gL=(.1,), gR=(.1,), lL=(-8, 8, 22, 58, 5), lR=(-14, 8, 30, 58, 5)),   # diving, arms swept back
                         ("root", (3, 0, 7), 1, 0), ("spine", (2, 3, 3), 2, .2), ("aL", (6, 5, 5), 2, 0), ("aR", (6, 5, 5), 2, .5), ("lL", (6, 1, 9, 3), 2, 0), ("lR", (6, 1, 9, 3), 2, .5), rate=8)
CLIPS["wall"] = moves(.6, (0, P(spine=(6, 0, 0), aL=(98, 30, 14, 0), aR=(102, 30, 14, 0), wL=(-50, 0), wR=(-50, 0), gL=(0,), gR=(0,), lL=(78, 16, 48, -15, 8), lR=(56, 14, 46, -10, 8))),            # hands and feet take the hit, then push off
                      (.16, P(root=(6, 0, 0), spine=(22, 0, 0), head=(-14, 0, 0), aL=(84, 44, 96, 0), aR=(88, 44, 96, 0), wL=(-55, 0), wR=(-55, 0), gL=(0,), gR=(0,), lL=(104, 22, 118, -10, 10), lR=(82, 20, 112, -5, 10))),
                      (.36, P(root=(-8, 0, 0), spine=(-2, 0, 0), aL=(92, 34, 24, 0), aR=(96, 34, 24, 0), wL=(-30, 0), wR=(-30, 0), lL=(66, 14, 52, 10, 5), lR=(46, 12, 56, 15, 5))), (.6, DOWN), rate=14)

# ---------------------------------------------------------------- sliding on the ground (feet on the floor; the last pose is held)
SKID = {
    # straight ahead: leaning back over a bent leg, the other one out in front
    "fast": P(root=(-24, -14, 0), spine=(26, 10, 0), head=(6, 6, 0), aL=(58, 112, 26, 0), aR=(66, 70, 40, 0), lL=(38, 8, 6, -18, 5), lR=(68, 14, 112, 14, 10)),
    # to his left: left leg out that way, weight back over the right one, right hand down
    "left": P(root=(4, 0, 24), spine=(24, 10, 4), head=(-14, 6, -14), aL=(92, 78, 22, 0), aR=(34, 62, 14, 0), lL=(12, 36, 6, 8, 15), lR=(74, 30, 116, 26, 20)),
    # backwards: low, one hand on the floor between the knees, one leg stretched out behind
    "back": P(root=(34, 0, 0), spine=(20, 0, 0), head=(-40, 0, 0), aL=(48, 14, 6, 0), aR=(84, 128, 20, 0), wL=(-45, 0), gL=(.1,), lL=(104, 26, 116, 0, 15), lR=(-4, 20, 24, 10, 5)),
}
SKID["right"] = flip(SKID["left"])
SKID_F = {      # the second set: more upright, narrower, the arms up for balance
    "fast": P(root=(-16, 22, 0), spine=(18, -14, 0), head=(4, -8, 0), aL=(84, 66, 34, 0), aR=(74, 118, 24, 0), lL=(64, 10, 92, 8, 8), lR=(30, 8, 8, -14, 5)),
    "left": P(root=(0, 0, 16), spine=(14, -12, 2), head=(-6, 10, -10), aL=(74, 96, 18, 0), aR=(104, 84, 40, 0), lL=(12, 28, 8, 8, 12), lR=(56, 22, 88, 26, 18)),
    "back": P(root=(26, 10, 0), spine=(14, -8, 0), head=(-30, 0, 0), aL=(74, 104, 24, 0), aR=(46, 20, 22, 0), wR=(-35, 0), gR=(.1,), lL=(10, 14, 34, 25, 5), lR=(82, 20, 98, 18, 12)),
}
SKID_F["right"] = flip(SKID_F["left"])


def skid(p, from_yaw=0):
    # a skid is often over in half a second: the knees give at once, the arms fly up against it, a little too far back up, and it settles
    drop = plus(p, root=(-4, from_yaw, 0), spine=(-10,), aL=(26, 0, 10), aR=(26, 0, 10), lL=(-12, 0, -8), lR=(-14, 0, -30))
    deep = plus(p, root=(3, from_yaw * .45, 0), spine=(10,), head=(-8,), aL=(18, 6, 4), aR=(18, 6, 4), lL=(12, 0, 16), lR=(10, 0, 8))
    up = plus(p, root=(-2, from_yaw * -.05, 0), spine=(-5,), aL=(-10, -4, 6), aR=(-8, 6, -4), lL=(-5, 0, -8), lR=(-5, 0, -12))
    return moves(1.0, (0, drop), (.15, deep), (.36, up), (.6, plus(p, spine=(3,), aL=(4,), aR=(3,), lL=(2, 0, 3), lR=(2, 0, 3))), (1.0, p), rate=14, ground=True)


for m, S in (("m", SKID), ("f", SKID_F)):
    for k in ("fast", "left", "right", "back"):
        CLIPS[f"{m}_{k}"] = skid(S[k])
    CLIPS[f"{m}_leftt"], CLIPS[f"{m}_rightt"] = skid(S["left"], 80), skid(S["right"], -80)       # whipped round into it
CLIPS["castskid"] = moves(.8, (0, P(SKID["fast"], aR=(60, 80, 110, 0), gR=(.8,))), (.16, P(SKID["fast"], spine=(12, -8, 0), head=(-10, 0, 0), aR=(140, 40, 4, 0), gR=(.1,), wR=(-35, 0))),
                          (.4, P(SKID["fast"], spine=(16, -4, 0), aR=(146, 44, 18, 0), gR=(1,))), (.8, P(SKID["fast"], root=(-14, -8, 0), spine=(8, 0, 0), aR=(158, 60, 12, 0), gR=(1,), lL=(40, 8, 16, -5, 5), lR=(56, 12, 96, 22, 8))), ground=True)

# ---------------------------------------------------------------- putting the web shooters on: right hand to left wrist, the other way round, flick both
GRIP = dict(aL=(34, -13, 75, 41), aR=(17, 29, 106, 43))                    # the left forearm level in front of him, the right hand round its wrist
GRIP_R = dict(aL=GRIP["aR"], aR=GRIP["aL"])
CLIPS["equip"] = moves(1.4, (0, P()), (.25, P(GRIP, spine=(8, 6, 0), head=(18, 8, 0), gL=(.8,), gR=(.3,))), (.42, P(GRIP, spine=(10, 8, 0), head=(20, 8, 0), gL=(.9,), gR=(.8,))),
                       (.55, P(spine=(6, 0, 0), head=(16, 0, 0), aL=(34, 34, 84, 20), aR=(34, 34, 84, 20), gL=(.5,), gR=(.5,))),
                       (.68, P(GRIP_R, spine=(8, -6, 0), head=(18, -8, 0), gR=(.8,), gL=(.3,))), (.85, P(GRIP_R, spine=(10, -8, 0), head=(20, -8, 0), gR=(.9,), gL=(.8,))),
                       (1.08, P(spine=(-4, 0, 0), head=(4, 0, 0), aL=(58, 34, 22, 0), aR=(58, 34, 22, 0), wL=(-40, 0), wR=(-40, 0), gL=(0,), gR=(0,))), (1.4, P()), upper=True)

# ---------------------------------------------------------------- Animations: Minimal. One quiet pose for everything; the arm goes up to the web by itself
CLIPS["calm"] = loop(4.0, P(spine=(3, 0, 0), aL=(17, 74, 24, 0), aR=(17, 74, 24, 0), lL=(8, 5, 20, 30, 3), lR=(5, 5, 24, 32, 3)),
                     ("spine", (1.2, 0, 0), 1, 0), ("aL", (1.5, 0, 3), 1, .2), ("aR", (1.5, 0, 3), 1, .3), ("lL", (1.5, 0, 2), 1, .5), ("lR", (1.5, 0, 2), 1, .7), rate=4)
