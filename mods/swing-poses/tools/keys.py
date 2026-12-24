# SPDX-License-Identifier: MIT
"""From key poses to movement over time."""
import math

from body import RANGE, STAND


def P(base=None, **angles):
    return {**(base or {}), **angles}


def turned(p, pitch=0, yaw=0, roll=0):
    """The whole body turned further about the hips."""
    r = p.get("root", (0, 0, 0))
    return {**p, "root": (r[0] + pitch, r[1] + yaw, r[2] + roll)}


def mirror(p):
    out = {}
    for k, v in p.items():
        if k in ("root", "spine", "head"):
            out[k] = (v[0], -v[1], -v[2])
        elif k == "move":
            out[k] = (-v[0], v[1], v[2])
        else:
            out[k[0] + ("R" if k[1] == "L" else "L")] = v
    return out


def soft(v, lo, hi, last=6):
    """v, slowing down over the last degrees before a limit."""
    if v > hi - last:
        return hi - last + last * math.tanh((v - hi + last) / last)
    return lo + last - last * math.tanh((lo + last - v) / last) if v < lo + last else v


def within(p):
    return {k: tuple(soft(v, *r) for v, r in zip(a, RANGE[k if k in RANGE else k[0]])) if k in RANGE or k[0] in "awl" else a for k, a in p.items()}


class Clip:
    """kind: loop, once, or sweep (time is a place between 0 and 1 that the user of the clip moves along).
    holds: hands that are up on something, 0 to 2 (one = the right). floor: the lowest point is put on the ground."""

    def __init__(self, at, seconds, kind, rate, holds=0, floor=False, look=""):
        self.at, self.seconds, self.kind, self.rate, self.holds, self.floor, self.look = lambda t: within(at(t)), seconds, kind, rate, holds, floor, look


def spline(times, poses, closed):
    """Cubic curves through the keys that never overshoot them."""
    full = [{**STAND, **p} for p in poses]
    n, whole = len(times), times[-1]
    span = [b - a for a, b in zip(times, times[1:])]

    def slope(j, i, k):
        if (i == 0 or i == n - 1) and not closed:
            return 0
        a, b = (i - 1) % (n - 1), i % (n - 1)
        va, vb = (full[a + 1][j][k] - full[a][j][k]) / span[a], (full[b + 1][j][k] - full[b][j][k]) / span[b]
        if va * vb <= 0:
            return 0
        wa, wb = 2 * span[b] + span[a], span[b] + 2 * span[a]
        return (wa + wb) / (wa / va + wb / vb)

    def at(t):
        t = t % whole if closed else min(max(t, 0), whole)
        i = max(k for k in range(n - 1) if times[k] <= t)
        x = (t - times[i]) / span[i]
        h = (1 + 2 * x) * (1 - x) ** 2, x * (1 - x) ** 2 * span[i], x * x * (3 - 2 * x), x * x * (x - 1) * span[i]
        return {j: tuple(h[0] * full[i][j][k] + h[1] * slope(j, i, k) + h[2] * full[i + 1][j][k] + h[3] * slope(j, i + 1, k) for k in range(len(full[i][j]))) for j in STAND}
    return at


def once(seconds, *keys, rate=16, **about):
    return Clip(spline([t for t, _ in keys], [p for _, p in keys], False), seconds, "once", rate, **about)


def sweep(*keys, **about):
    return Clip(spline([t for t, _ in keys], [p for _, p in keys], False), 1.0, "sweep", 16, **about)


def cycle(seconds, *poses, rate=8, **about):
    """A loop through poses that are evenly apart."""
    n = len(poses)
    return Clip(spline([seconds * k / n for k in range(n + 1)], [*poses, poses[0]], True), seconds, "loop", rate, **about)


def gait(seconds, *half, **about):
    """A loop whose second half is the first with left and right changed over."""
    return cycle(seconds, *half, *(mirror({**STAND, **p}) for p in half), **about)


def sway(seconds, pose, *waves, rate=6, **about):
    """A held pose with slow waves on it: (angle group, size of each angle, waves per loop, shift 0..1)."""
    def at(t):
        p = {**STAND, **pose}
        for j, size, n, shift in waves:
            s = math.sin(2 * math.pi * (n * t / seconds + shift))
            p[j] = tuple(v + (size[k] * s if k < len(size) else 0) for k, v in enumerate(p[j]))
        return p
    return Clip(at, seconds, "loop", rate, **about)
