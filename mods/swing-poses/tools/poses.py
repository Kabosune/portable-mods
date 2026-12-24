# SPDX-License-Identifier: MIT
"""Every clip, typed in as joint angles (what they mean: body.py). Nothing here was captured, traced or read from anywhere.

  hang_   on one straight arm (the right) or both, over a whole arc: 0 = the back end, .5 = the lowest point, 1 = the front end
  reach_  an arm shoots up; push_ does it off the ground
  flip_ spin_ and so on: free in the air, once, from a pulled-in start to READY
  air_ fall_ dive_: free in the air, going on for as long as it takes
  land_ slide_ run_   the lowest point of the body is on the ground
  wall_   facing it, beside it or with the back to it"""
import math

from keys import P, cycle, gait, once, sway, sweep, turned

CLIPS = {}

# The arm that holds on; whoever plays the clip puts its hand where it belongs.
ARM = P(aR=(170, 50, 6, 0), wR=(-5, 0), gR=(1,))
ARMS = P(ARM, aR=(156, 26, 18, 0), aL=(148, 22, 28, 0), wL=(-5, 0), gL=(1,))

# ---- hanging: over the arc ----
CATCH = P(ARM, spine=(-12, 14, 0), head=(2, -6, 0), aL=(64, 128, 48, 0), lL=(26, 8, 72, 30, 5), lR=(-20, 8, 58, 45, 5))
FLOAT = P(ARM, spine=(-4, 14, -4), head=(-10, -10, 0), aL=(126, 66, 24, 0), lL=(66, 12, 100, 25, 8), lR=(6, 10, 52, 40, 5))

CLIPS["hang_arch_kick"] = sweep(
    (0, P(CATCH, lL=(4, 8, 80, 40, 5), lR=(-8, 8, 72, 45, 5))),
    (0.159, P(ARM, spine=(-22, 6, 0), head=(12, 4, 0), aL=(58, 136, 26, 0), lL=(-18, 7, 62, 50, 5), lR=(-32, 7, 48, 52, 5))),
    (0.341, P(ARM, spine=(-28, -4, 0), head=(16, 4, 0), aL=(50, 146, 14, 0), lL=(-34, 6, 44, 58, 5), lR=(-38, 6, 34, 60, 5))),
    (0.5, P(ARM, spine=(-8, -6, 0), head=(6, 0, 0), aL=(28, 112, 10, 0), lL=(-12, 4, 12, 60, 2), lR=(-16, 4, 16, 60, 2))),
    (0.616, P(ARM, root=(-6, 0, 0), spine=(24, -8, 0), head=(-8, 4, 0), aL=(48, 62, 12, 0), lL=(64, 6, 8, 55, 3), lR=(54, 6, 12, 55, 3))),
    (0.732, P(ARM, root=(-8, -4, 0), spine=(30, -10, 2), head=(-14, 6, 0), aL=(82, 34, 14, 0), lL=(94, 9, 16, 45, 5), lR=(76, 9, 30, 40, 5))),
    (0.866, P(ARM, root=(-2, 0, 0), spine=(16, 4, 0), head=(-14, -2, 0), aL=(108, 52, 26, 0), lL=(84, 12, 86, 25, 8), lR=(46, 10, 64, 35, 5))),
    (1, FLOAT))
CLIPS["hang_air_run"] = sweep(
    (0, P(CATCH, lL=(-24, 8, 62, 45, 5), lR=(34, 8, 76, 25, 5))),
    (0.159, P(ARM, spine=(-10, -10, 0), head=(6, 6, 0), aL=(66, 58, 44, 0), lL=(-32, 7, 70, 50, 5), lR=(70, 9, 82, 20, 5))),
    (0.341, P(ARM, spine=(-14, -14, 0), head=(8, 8, 0), aL=(78, 40, 30, 0), lL=(-40, 7, 36, 58, 5), lR=(76, 8, 40, 20, 5))),
    (0.5, P(ARM, spine=(-4, 0, 0), head=(4, 0, 0), aL=(26, 84, 24, 0), lL=(10, 6, 74, 35, 3), lR=(12, 5, 12, 45, 3))),
    (0.616, P(ARM, spine=(6, 16, 0), head=(-4, -8, 0), aL=(52, 152, 44, 0), lL=(82, 8, 78, 20, 5), lR=(-26, 6, 18, 58, 5))),
    (0.732, P(ARM, spine=(2, 18, 0), head=(-8, -10, 0), aL=(62, 146, 30, 0), lL=(92, 8, 38, 25, 5), lR=(-32, 7, 46, 55, 5))),
    (0.866, P(ARM, spine=(12, -4, 0), head=(-10, 2, 0), aL=(84, 60, 48, 0), lL=(38, 9, 30, 42, 5), lR=(64, 10, 92, 25, 5))),
    (1, P(ARM, spine=(4, -14, 4), head=(-10, 8, 0), aL=(136, 52, 18, 0), lL=(2, 9, 28, 50, 5), lR=(98, 12, 104, 25, 8))))
CLIPS["hang_tuck_open"] = sweep(
    (0, P(CATCH, lL=(40, 12, 70, 35, 8), lR=(22, 6, 92, 30, 4))),
    (.18, P(ARM, root=(-10, 6, 0), spine=(16, 10, 0), head=(-4, -6, 0), aL=(92, 34, 58, 0), lL=(78, 14, 92, 20, 10), lR=(62, 5, 118, 28, 2))),
    (.36, P(ARM, root=(-22, 10, 0), spine=(34, 14, 0), head=(-12, -10, 0), aL=(72, 4, 40, -10), gL=(.85,), lL=(108, 10, 128, 8, 6), lR=(96, 2, 136, 30, 0))),
    (.52, P(ARM, root=(-24, 6, 0), spine=(36, 8, 0), head=(-10, -6, 0), aL=(70, 0, 36, -10), gL=(.85,), lL=(112, 8, 132, 6, 5), lR=(102, 1, 138, 28, 0))),
    (.66, P(ARM, root=(-14, 0, 0), spine=(6, 2, 0), head=(-10, 0, 0), aL=(96, 40, 10, 0), gL=(.2,), lL=(76, 16, 40, 45, 8), lR=(58, 14, 56, 45, 8))),
    (.78, P(ARM, root=(2, -8, 0), spine=(-24, -10, 0), head=(-8, 6, 0), aL=(86, 118, 6, 0), gL=(.05,), lL=(14, 34, 8, 62, 12), lR=(-22, 24, 12, 62, 10))),
    (.9, P(ARM, spine=(-18, 0, -4), head=(-14, -4, 0), aL=(100, 112, 10, 0), gL=(.05,), lL=(24, 30, 34, 55, 12), lR=(-20, 18, 30, 58, 8))),
    (1, P(FLOAT, lL=(48, 14, 84, 30, 8), lR=(-8, 12, 40, 45, 5), aL=(96, 78, 30, 0))))
CLIPS["hang_ankle_on_knee"] = sweep(
    (0, P(CATCH, root=(0, 10, -4), lL=(-10, 7, 40, 45, 5), lR=(12, 16, 76, 32, 12))),
    (0.148, P(ARM, root=(0, 22, -8), spine=(-14, -14, 4), head=(8, -10, 4), aL=(66, 122, 18, 0), lL=(-14, 6, 24, 52, 5), lR=(26, 26, 84, 25, 20))),
    (0.364, P(ARM, root=(0, 30, -12), spine=(-12, -18, 6), head=(6, -14, 6), aL=(74, 118, 12, 0), lL=(-12, 5, 14, 55, 5), lR=(54, 40, 112, 15, 30))),
    (0.536, P(ARM, root=(-4, 30, -10), spine=(-4, -16, 6), head=(2, -14, 6), aL=(54, 106, 14, 0), lL=(6, 5, 16, 52, 5), lR=(62, 42, 114, 15, 32))),
    (0.696, P(ARM, root=(-10, 24, -6), spine=(16, -12, 4), head=(-8, -12, 4), aL=(58, 74, 36, 0), lL=(58, 6, 26, 42, 5), lR=(86, 40, 112, 15, 30))),
    (0.857, P(ARM, root=(-6, 16, -4), spine=(8, -8, 0), head=(-8, -8, 0), aL=(94, 72, 118, 0), gL=(.45,), lL=(66, 8, 42, 35, 5), lR=(88, 34, 104, 20, 24))),
    (0.938, P(ARM, root=(-2, 14, -4), spine=(0, -4, 0), head=(-10, -8, 0), aL=(108, 66, 96, 0), gL=(.45,), lL=(52, 9, 44, 35, 5), lR=(70, 26, 96, 25, 18))),
    (1, P(FLOAT, aL=(104, 54, 34, 0), gL=(.35,))))
CLIPS["hang_split_leap"] = sweep(
    (0, P(CATCH, aL=(80, 110, 16, 0), gL=(.1,), lL=(34, 16, 92, 35, 10), lR=(-30, 8, 30, 55, 5))),
    (0.136, P(ARM, spine=(-18, 10, 0), head=(4, -4, 0), aL=(84, 112, 14, 0), gL=(.1,), lL=(28, 22, 100, 45, 14), lR=(-34, 8, 30, 58, 5))),
    (0.364, P(ARM, spine=(-28, 12, 0), head=(2, -4, 0), aL=(98, 100, 6, 0), gL=(.05,), lL=(40, 34, 114, 52, 24), lR=(-43, 9, 10, 62, 5))),
    (0.518, P(ARM, spine=(-20, 6, 0), head=(2, -2, 0), aL=(76, 108, 8, 0), gL=(.1,), lL=(28, 26, 92, 52, 18), lR=(-34, 7, 8, 62, 5))),
    (0.643, P(ARM, spine=(-2, 8, 0), head=(-4, -6, 0), aL=(66, 88, 12, 0), lL=(74, 8, 40, 50, 5), lR=(-30, 7, 12, 60, 5))),
    (0.768, P(ARM, spine=(-8, 14, 0), head=(-8, -8, 0), aL=(104, 86, 6, 0), gL=(.05,), lL=(100, 7, 8, 58, 5), lR=(-42, 7, 10, 62, 5))),
    (0.893, P(ARM, spine=(-6, 12, 0), head=(-10, -8, 0), aL=(116, 82, 8, 0), gL=(.05,), lL=(96, 8, 22, 52, 5), lR=(-36, 8, 28, 58, 5))),
    (1, P(FLOAT, lL=(74, 12, 88, 30, 8), lR=(-10, 10, 44, 48, 5))))
CLIPS["hang_full_twist"] = sweep(
    (0, CATCH),
    (0.159, P(ARM, spine=(-20, 10, 0), head=(10, 0, 0), aL=(60, 134, 28, 0), lL=(-20, 7, 58, 50, 5), lR=(-30, 7, 44, 52, 5))),
    (0.341, P(ARM, root=(0, -14, 0), spine=(-22, -16, 0), head=(12, 10, 0), aL=(64, 150, 20, 0), lL=(-30, 7, 36, 58, 5), lR=(-24, 7, 52, 55, 5))),
    (0.5, P(ARM, root=(0, -18, 0), spine=(-6, -20, 0), head=(4, 14, 0), aL=(70, 130, 18, 0), lL=(4, 8, 30, 50, 5), lR=(-14, 6, 16, 60, 2))),
    (0.607, P(ARM, root=(0, 60, 0), spine=(2, 16, 0), head=(-2, 10, 0), aL=(70, 40, 60, 0), lL=(26, 3, 56, 45, 0), lR=(2, 2, 10, 60, 0))),
    (0.714, P(ARM, root=(0, 210, 0), spine=(0, 6, 0), head=(-2, 6, 0), aL=(50, 18, 108, 0), gL=(.7,), lL=(34, 0, 74, 45, -5), lR=(0, 0, 8, 62, 0))),
    (0.821, P(ARM, root=(0, 330, 0), spine=(-6, 4, 0), head=(-6, 0, 0), aL=(80, 60, 50, 0), lL=(38, 8, 66, 40, 5), lR=(-6, 5, 18, 58, 3))),
    (0.911, P(ARM, root=(0, 366, 0), spine=(-12, 10, 0), head=(-8, -6, 0), aL=(118, 88, 8, 0), gL=(.05,), lL=(44, 18, 64, 45, 8), lR=(-14, 14, 28, 55, 5))),
    (1, P(FLOAT, root=(0, 360, 0))))
CLIPS["hang_legs_ahead"] = sweep(
    (0, P(CATCH, lL=(70, 8, 84, 15, 5), lR=(44, 8, 88, 20, 5))),
    (0.205, P(ARM, root=(-14, 0, 0), spine=(18, -6, 0), head=(2, 4, 0), aL=(58, 112, 26, 0), lL=(92, 8, 62, 15, 5), lR=(74, 8, 88, 15, 5))),
    (0.409, P(ARM, root=(-24, -6, 0), spine=(24, -8, 0), head=(-2, 6, 0), aL=(48, 122, 12, 0), lL=(104, 8, 22, 30, 5), lR=(88, 9, 70, 20, 5))),
    (0.554, P(ARM, root=(-26, -8, 0), spine=(24, -8, 0), head=(-4, 6, 0), aL=(42, 116, 8, 0), gL=(.05,), lL=(106, 8, 12, 35, 5), lR=(96, 10, 86, 15, 5))),
    (0.696, P(ARM, root=(-18, -2, 0), spine=(22, -4, 0), head=(-8, 4, 0), aL=(60, 84, 14, 0), lL=(98, 10, 40, 30, 5), lR=(104, 10, 28, 35, 5))),
    (0.857, P(ARM, root=(-6, 0, 0), spine=(14, 4, 0), head=(-10, 0, 0), aL=(94, 62, 24, 0), lL=(74, 11, 84, 25, 8), lR=(86, 10, 66, 28, 5))),
    (1, FLOAT))
CLIPS["hang_leg_folded"] = sweep(
    (0, P(CATCH, lL=(58, 8, 98, 15, 5), lR=(64, 8, 70, 15, 5))),
    (0.205, P(ARM, root=(-10, 14, -12), spine=(14, 0, -4), head=(2, -6, 4), aL=(44, 96, 18, 0), lL=(74, 12, 112, 10, 8), lR=(84, 8, 48, 20, 5))),
    (0.409, P(ARM, root=(-18, 20, -22), spine=(16, 2, -10), head=(0, -10, 8), aL=(30, 98, 6, 0), gL=(.05,), wL=(-20, 0), lL=(82, 18, 122, 10, 14),
        lR=(98, 8, 10, 30, 5))),
    (0.554, P(ARM, root=(-20, 18, -24), spine=(18, 2, -12), head=(-2, -10, 8), aL=(26, 104, 4, 0), gL=(.05,), wL=(-26, 0), lL=(84, 18, 124, 10, 14),
        lR=(100, 8, 6, 32, 5))),
    (0.696, P(ARM, root=(-14, 8, -12), spine=(18, 0, -4), head=(-6, -4, 4), aL=(52, 92, 12, 0), lL=(92, 14, 92, 18, 8), lR=(88, 8, 28, 32, 5))),
    (0.857, P(ARM, root=(-4, 0, 0), spine=(10, 6, 0), head=(-10, -4, 0), aL=(98, 70, 22, 0), lL=(88, 12, 74, 28, 8), lR=(56, 10, 62, 35, 5))),
    (1, FLOAT))

# ---- hanging: still ----
CLIPS["hang_still"] = cycle(6.8,                         # crossed ankles, slowly turning; now and then a leg swings free
    P(ARM, root=(2, 14, -4), spine=(-2, -12, -8), head=(10, 14, 6), aL=(8, 60, 16, 0), lL=(14, -8, 26, 44, -6), lR=(2, -2, 12, 52, 2)),
    P(ARM, root=(-3, 4, -6), spine=(3, -8, -9), head=(14, -6, 8), aL=(14, 68, 26, 0), lL=(20, -9, 34, 40, -6), lR=(6, -2, 18, 48, 2)),
    P(ARM, root=(-1, -12, -4), spine=(1, 2, -7), head=(6, -20, 6), aL=(22, 52, 42, 0), lL=(34, 6, 52, 34, 6), lR=(-6, 2, 14, 54, 3)),
    P(ARM, root=(3, -4, -5), spine=(-4, -4, -8), head=(4, 4, 5), aL=(12, 74, 22, 0), lL=(6, 3, 38, 46, 2), lR=(6, 1, 10, 50, 3)), rate=3, holds=1)
CLIPS["hang_still_both"] = cycle(5.2,                    # both knees up in front, let down again
    P(ARMS, root=(-6, 5, 0), spine=(8, 0, 0), head=(4, 8, 0), lL=(58, 6, 78, 24, 4), lR=(50, 6, 84, 24, 4)),
    P(ARMS, root=(0, 0, 0), spine=(-1, 0, 0), head=(8, 0, 0), lL=(22, 4, 36, 38, 3), lR=(18, 4, 44, 36, 3)),
    P(ARMS, root=(4, -5, 0), spine=(-7, 0, 0), head=(10, -10, 0), lL=(-8, 3, 16, 54, 2), lR=(-14, 3, 26, 52, 2)),
    P(ARMS, root=(-1, 0, 0), spine=(1, 0, 0), head=(6, -2, 0), lL=(28, 5, 52, 34, 3), lR=(20, 5, 46, 36, 3)), rate=4, holds=2)

# ---- an arm shoots up ----
CLIPS["reach_up_lunge"] = once(.55,
    (0, P(ARM, spine=(6, -16, 0), head=(-4, 8, 0), aL=(70, 60, 50, 0), gR=(.5,), lL=(18, 8, 44, 30, 5), lR=(4, 8, 50, 35, 5))),
    (.07, P(ARM, spine=(-8, 28, -4), head=(-10, -14, 0), aL=(58, 150, 78, 0), gL=(.8,), gR=(.2,), lL=(52, 9, 84, 25, 5), lR=(-20, 8, 44, 50, 5))),
    (.18, P(ARM, spine=(12, 24, -4), head=(-12, -12, 0), aL=(48, 154, 84, 0), gL=(.8,), lL=(66, 10, 100, 22, 5), lR=(-6, 8, 72, 45, 5))),
    (.34, P(ARM, spine=(-6, 18, -2), head=(-4, -8, 0), aL=(60, 140, 60, 0), gL=(.5,), lL=(44, 9, 90, 28, 5), lR=(-22, 8, 66, 48, 5))), (.55, CATCH), rate=18)
CLIPS["reach_up_knees_snap"] = once(.55,
    (0, P(ARM, spine=(4, -10, 0), head=(-4, 6, 0), aL=(80, 70, 40, 0), gR=(.5,), lL=(30, 8, 60, 30, 5), lR=(24, 8, 64, 30, 5))),
    (.08, P(ARM, spine=(18, 22, 0), head=(-14, -12, 0), aL=(96, 110, 30, 0), gL=(.1,), gR=(.2,), lL=(88, 10, 116, 20, 5), lR=(80, 10, 118, 20, 5))),
    (.2, P(ARM, spine=(20, 16, 0), head=(-14, -10, 0), aL=(104, 108, 18, 0), gL=(.1,), lL=(96, 11, 122, 20, 5), lR=(88, 11, 124, 20, 5))),
    (.38, P(ARM, spine=(-16, 8, 0), head=(-2, -4, 0), aL=(90, 122, 20, 0), gL=(.1,), lL=(-6, 9, 46, 48, 5), lR=(-20, 9, 40, 52, 5))),
    (.55, P(ARM, spine=(-22, 6, 0), head=(6, -2, 0), aL=(70, 132, 30, 0), lL=(-16, 8, 58, 48, 5), lR=(-28, 8, 46, 52, 5))), rate=18)
CLIPS["reach_up_side_whip"] = once(.55,
    (0, P(ARM, root=(0, -14, 0), spine=(2, -20, 0), head=(0, 22, 0), aL=(60, 40, 60, 0), gR=(.5,), lL=(10, 10, 40, 35, 5), lR=(26, 10, 60, 30, 5))),
    (.08, P(ARM, root=(0, 14, -8), spine=(-10, 30, -6), head=(-8, -26, 0), aL=(82, 158, 20, 0), gL=(.1,), gR=(.2,), lL=(-26, 12, 38, 55, 5), lR=(40, 12, 78, 30, 5))),
    (.2, P(ARM, root=(0, 38, -14), spine=(-4, 20, -8), head=(-8, -32, 4), aL=(92, 150, 12, 0), gL=(.1,), lL=(-30, 14, 56, 55, 5), lR=(58, 14, 96, 25, 8))),
    (.38, P(ARM, root=(0, 22, -8), spine=(-12, 10, -4), head=(-2, -18, 2), aL=(82, 138, 20, 0), lL=(-12, 10, 70, 45, 5), lR=(30, 10, 84, 30, 5))),
    (.55, P(CATCH, lL=(-16, 8, 66, 48, 5), lR=(14, 8, 66, 38, 5))), rate=18)
CLIPS["reach_up_both"] = once(.55,
    (0, P(ARMS, spine=(14, 0, 0), head=(-6, 0, 0), gL=(.5,), gR=(.5,), lL=(44, 9, 78, 25, 5), lR=(38, 9, 82, 25, 5))),
    (.08, P(ARMS, spine=(-20, 0, 0), head=(-10, 0, 0), gL=(.15,), gR=(.15,), lL=(-14, 8, 34, 52, 5), lR=(-22, 8, 30, 52, 5))),
    (.2, P(ARMS, spine=(18, 0, 0), head=(-12, 0, 0), lL=(72, 11, 104, 22, 5), lR=(66, 11, 108, 22, 5))),
    (.36, P(ARMS, spine=(-8, 4, 0), head=(-2, 0, 0), lL=(22, 9, 84, 35, 5), lR=(6, 9, 78, 38, 5))), (.55, P(CATCH, aL=ARMS["aL"])), rate=18)
CLIPS["push_off_reach_up"] = once(.6,
    (0, P(ARM, spine=(22, -10, 0), head=(-18, 6, 0), aL=(50, 150, 40, 0), gR=(.3,), lL=(62, 8, 98, -10, 5), lR=(34, 8, 78, 0, 5))),
    (.12, P(ARM, spine=(-6, 22, 0), head=(-12, -10, 0), aL=(66, 146, 60, 0), lL=(88, 8, 102, 15, 5), lR=(-24, 6, 8, 60, 3))),
    (.3, P(ARM, spine=(-4, 20, 0), head=(-8, -10, 0), aL=(64, 142, 56, 0), lL=(86, 9, 98, 20, 5), lR=(-26, 7, 36, 58, 5))), (.6, P(CATCH,
        lL=(60, 8, 84, 20, 5))), rate=18)

# ---- free in the air, once ----
PULL = P(spine=(10, -8, 0), head=(-10, 4, 0), aR=(112, 34, 70, 0), gR=(.8,), aL=(70, 60, 60, 0), gL=(.6,), lL=(46, 8, 70, 30, 5), lR=(-14, 8, 44, 48, 5))
WIDE = P(spine=(-15, 0, 0), head=(-8, 0, 0), aL=(106, 94, 12, 0), aR=(106, 94, 12, 0), gL=(.05,), gR=(.05,), lL=(4, 15, 24, 56, 6), lR=(-14, 15, 14, 60, 6))
BALL = P(spine=(38, 0, 0), head=(34, 0, 0), aL=(66, 6, 44, 0), aR=(66, 6, 44, 0), gL=(.9,), gR=(.9,), lL=(114, 15, 138, 4, 10),
        lR=(114, 15, 138, 4, 10))   # hands on the shins
FOLDED = dict(aL=(62, -14, 118, -24), aR=(54, -20, 124, -24), gL=(.7,), gR=(.7,))                              # arms crossed over the chest
LINE = dict(lL=(3, -3, 5, 62, 0), lR=(-5, -4, 9, 62, 0))                                                      # one ankle behind the other
READY = P(spine=(3, 4, 0), head=(12, -4, 0), aL=(88, 98, 36, 0), aR=(98, 74, 28, 0), gL=(.15,), gR=(.15,), lL=(24, 9, 46, 34, 5), lR=(12, 11, 58, 30, 6))
SPOT = dict(head=(20, 0, 0))                             # the eyes find the ground before the body does


def T(seconds, *keys, **whole):
    assert all(v % 360 == 0 for v in whole.values())
    return once(seconds, (0, PULL), *keys, (seconds, turned(READY, **whole)))


CLIPS["flip_back_straight"] = T(1.45,
    (.16, turned(P(WIDE, spine=(-30, 0, 0), head=(-24, 0, 0), aL=(168, 50, 6, 0), aR=(168, 50, 6, 0)), -24)),
    (.45, turned(P(WIDE, spine=(-22, 0, 0), head=(-26, 0, 0), aL=(104, 90, 4, 0), aR=(104, 90, 4, 0), **LINE), -128)),
    (.75, turned(P(WIDE, spine=(-18, 0, 0), head=(-20, 0, 0), aL=(92, 90, 4, 0), aR=(92, 90, 4, 0), **LINE), -236)),
    (1.0, turned(P(WIDE, spine=(8, 0, 0), aL=(80, 78, 20, 0), aR=(80, 78, 20, 0), lL=(34, 8, 30, 45, 5), lR=(22, 8, 34, 45, 5), **SPOT), -322)),
    (1.18, turned(P(WIDE, spine=(-10, 10, 0), aL=(134, 74, 12, 0), aR=(96, 104, 18, 0), lL=(48, 12, 72, 32, 5), lR=(-16, 10, 24, 55, 5)), -356)), pitch=-360)
CLIPS["flip_back_two_twists"] = T(1.5,
    (.17, turned(P(WIDE, spine=(-22, -20, 8), head=(-14, -18, 0), aR=(150, 20, 12, 0), aL=(84, 146, 14, 0), lL=(-28, 10, 32, 56, 5),
        lR=(20, 10, 44, 46, 5)), -24, 20, 6)),
    (.4, turned(P(WIDE, spine=(-8, 12, 0), head=(-6, 16, 0), **FOLDED, **LINE), -104, 170, 12)),
    (.64, turned(P(WIDE, spine=(-5, 12, 0), head=(-4, 16, 0), **FOLDED, **LINE), -190, 390, 14)),
    (.88, turned(P(WIDE, spine=(-2, 6, 0), aL=(70, 20, 70, 0), aR=(70, 20, 70, 0), **LINE), -274, 590, 8)),
    (1.08, turned(P(WIDE, spine=(8, 0, 0), aL=(90, 96, 14, 0), aR=(90, 96, 14, 0), lL=(40, 18, 60, 34, 6), lR=(30, 18, 52, 38, 6), **SPOT), -332, 696, 3)),
    (1.24, turned(P(WIDE, spine=(-6, 12, 0), aL=(152, 62, 10, 0), gL=(.8,), aR=(76, 122, 24, 0), lL=(60, 10, 94, 24, 5),
        lR=(-18, 13, 26, 54, 5)), -355, 718)), pitch=-360, yaw=720)
CLIPS["flip_back_kick_tuck"] = T(1.3,                    # one straight leg kicks it round, the other knee joins
    (.18, turned(P(WIDE, spine=(-6, 0, 0), head=(-10, 0, 0), aL=(154, 30, 12, 0), aR=(130, 80, 10, 0), lL=(108, 4, 4, 58, 2), lR=(-20, 8, 58, 48, 5)), -30)),
    (.4, turned(P(WIDE, spine=(24, 0, 0), head=(6, 0, 0), aL=(96, 10, 8, 0), gL=(.7,), aR=(74, 12, 46, 0), gR=(.7,), lL=(116, 5, 12, 50, 3),
        lR=(96, 12, 130, 16, 8)), -134)),
    (.64, turned(BALL, -246)),
    (.84, turned(P(WIDE, spine=(18, 0, 0), aL=(86, 60, 30, 0), aR=(86, 60, 30, 0), lL=(84, 16, 96, 18, 8), lR=(58, 14, 70, 28, 6), **SPOT), -326)),
    (1.04, turned(P(WIDE, spine=(-10, -12, 0), aL=(136, 72, 10, 0), aR=(62, 126, 28, 0), lL=(70, 11, 76, 30, 5), lR=(-16, 11, 42, 52, 5)), -355)), pitch=-360)
CLIPS["flip_front_scissor"] = T(1.35,
    (.17, turned(P(WIDE, spine=(12, 0, 0), head=(8, 0, 0), aL=(150, 60, 10, 0), aR=(160, 50, 10, 0), lL=(-40, 7, 14, 60, 5), lR=(36, 7, 20, 50, 5)), 26)),
    (.45, turned(P(WIDE, spine=(28, 0, 0), head=(22, 0, 0), aL=(84, 70, 20, 0), aR=(84, 70, 20, 0), lL=(-42, 7, 8, 62, 5), lR=(94, 7, 10, 58, 5)), 138)),
    (.75, turned(P(WIDE, spine=(24, 0, 0), head=(20, 0, 0), aL=(74, 84, 20, 0), aR=(74, 84, 20, 0), lL=(-24, 8, 40, 58, 5), lR=(98, 8, 48, 45, 5)), 262)),
    (.98, turned(P(WIDE, spine=(-6, 0, 0), aL=(100, 84, 14, 0), aR=(100, 84, 14, 0), lL=(46, 10, 80, 30, 5), lR=(34, 10, 60, 35, 5)), 336)),
    (1.14, turned(P(WIDE, spine=(-14, -8, 0), aL=(122, 92, 8, 0), aR=(88, 112, 20, 0), lL=(62, 12, 84, 32, 5), lR=(-16, 10, 30, 55, 5)), 357)), pitch=360)
CLIPS["flip_back_double_tuck"] = T(1.7,
    (.15, turned(P(WIDE, spine=(-24, 0, 0), head=(-14, 0, 0), aL=(166, 24, 6, 0), aR=(166, 24, 6, 0), lL=(-20, 6, 40, 56, 4), lR=(-20, 6, 40, 56, 4)), -28)),
    (.36, turned(BALL, -150)), (.62, turned(P(BALL, spine=(42, 0, 0)), -334)), (.9, turned(BALL, -522)),
    (1.13, turned(P(WIDE, spine=(20, 0, 0), aL=(96, 40, 20, 0), aR=(96, 40, 20, 0), lL=(98, 14, 66, 26, 7), lR=(90, 14, 72, 26, 7), **SPOT), -646)),
    (1.38, turned(P(WIDE, spine=(-20, 0, 0), aL=(140, 96, 6, 0), aR=(140, 96, 6, 0), lL=(-14, 20, 22, 58, 8), lR=(-8, 20, 34, 54, 8)), -714)), pitch=-720)
CLIPS["cartwheel_split"] = T(1.45,                       # sideways, one leg after the other; the legs meet at the top and come down together
    (.18, turned(P(WIDE, root=(0, -12, 0), spine=(4, 10, 22), head=(6, 0, 12), aR=(148, 74, 6, 0), aL=(166, 60, 8, 0), lL=(-30, 26, 10, 60, 8),
        lR=(52, 16, 38, 40, 6)), roll=34)),
    (.42, turned(P(WIDE, root=(0, -34, 0), spine=(2, 6, 12), head=(-10, 0, 0), aL=(174, 44, 4, 0), aR=(174, 44, 4, 0), lL=(-36, 40, 6, 62, 10),
        lR=(66, 34, 8, 60, 10)), roll=122)),
    (.7, turned(P(WIDE, root=(0, -20, 0), spine=(-4, 0, 0), head=(-12, 0, 0), aL=(168, 40, 8, 0), aR=(168, 40, 8, 0), **LINE), roll=214)),
    (.98, turned(P(WIDE, root=(0, -6, 0), spine=(26, 0, -10), aL=(112, 50, 24, 0), aR=(88, 72, 40, 0), lL=(88, 8, 58, 30, 5),
        lR=(94, 8, 74, 26, 5), **SPOT), roll=318)),
    (1.2, turned(P(WIDE, spine=(-12, 10, 6), aL=(74, 124, 22, 0), aR=(128, 58, 14, 0), lL=(-22, 11, 48, 50, 5), lR=(36, 13, 58, 36, 6)), roll=356)), roll=360)
CLIPS["barrel_roll_flat"] = T(1.25,
    (.2, turned(P(WIDE, spine=(-18, 0, 0), head=(-34, 0, 0), aR=(172, 30, 4, 0), aL=(20, 110, 6, 0), gR=(.8,), **LINE), 82, 0, 6)),
    (.45, turned(P(WIDE, spine=(-16, 10, 0), head=(-30, 0, 0), aR=(172, 30, 6, 0), aL=(34, 20, 100, 0), gR=(.8,), gL=(.8,), **LINE), 88, 0, 122)),
    (.7, turned(P(WIDE, spine=(-18, 8, 0), head=(-30, 0, 0), aR=(168, 34, 10, 0), aL=(34, 24, 96, 0), gR=(.8,), gL=(.8,), lL=(-8, 3, 14, 62, 0),
        lR=(-2, 3, 26, 62, 0)), 78, 0, 288)),
    (.95, turned(P(WIDE, spine=(-8, 0, 0), head=(-14, 0, 0), aL=(94, 84, 12, 0), aR=(124, 74, 14, 0), lL=(16, 14, 44, 48, 5),
        lR=(-10, 14, 36, 52, 5)), 30, 0, 352)), roll=360)
CLIPS["leap_long_reach"] = T(1.2,
    (.2, P(WIDE, root=(62, 0, 0), spine=(-28, -10, 0), head=(-18, 4, 0), aR=(164, 34, 4, 0), gR=(.05,), aL=(60, 132, 8, 0), lL=(-16, 8, 10, 62, 5),
        lR=(-6, 8, 34, 58, 5))),
    (.5, P(WIDE, root=(88, 4, 0), spine=(-32, -12, 0), head=(-24, 6, 0), aR=(158, 40, 6, 0), gR=(.05,), aL=(66, 126, 6, 0), lL=(-20, 9, 8, 64, 5),
        lR=(-10, 9, 24, 62, 5))),
    (.75, P(WIDE, root=(48, 0, 0), spine=(10, 6, 0), head=(-8, 0, 0), aL=(98, 58, 30, 0), aR=(108, 46, 34, 0), lL=(58, 12, 96, 28, 5), lR=(42, 12, 92, 30, 5))),
    (.95, P(WIDE, root=(2, 0, 0), spine=(-8, 8, 0), aL=(116, 80, 14, 0), aR=(94, 100, 20, 0), lL=(48, 12, 62, 32, 5), lR=(-10, 10, 30, 50, 5))))
CLIPS["spin_shoe_grab"] = T(1.35,
    (.16, turned(P(WIDE, spine=(-4, -24, 0), head=(0, -16, 0), aL=(96, 120, 16, 0), aR=(110, 30, 20, 0), lL=(30, 12, 70, 35, 5), lR=(10, 10, 60, 40, 5)), -6, -18)),
    (.42, turned(P(BALL, spine=(30, -10, 0), head=(-6, 0, 0), aL=(118, 98, 10, 0), gL=(.05,), aR=(34, 44, 22, 0), lL=(112, 16, 118, 10, 15),
        lR=(92, 24, 126, 5, 20)), -14, 130, 12)),
    (.72, turned(P(BALL, spine=(32, -12, 0), head=(-6, 0, 0), aL=(126, 102, 8, 0), gL=(.05,), aR=(32, 46, 20, 0), lL=(116, 16, 120, 10, 15),
        lR=(94, 24, 126, 5, 20)), -14, 268, 14)),
    (.98, turned(P(WIDE, spine=(0, 8, 0), aL=(104, 92, 12, 0), aR=(98, 88, 14, 0), lL=(40, 18, 62, 35, 8), lR=(22, 18, 54, 40, 8)), -4, 346, 2)),
    (1.14, turned(P(WIDE, spine=(-14, 6, 0), aL=(140, 74, 8, 0), aR=(70, 118, 18, 0), lL=(-12, 14, 26, 56, 5), lR=(40, 14, 64, 38, 5)), 0, 360)), yaw=360)
CLIPS["recline_midair"] = T(1.4,
    (.24, P(WIDE, root=(-24, 0, 0), spine=(-8, 0, 0), head=(10, 0, 0), aL=(112, 86, 76, 40), aR=(116, 86, 76, 40), lL=(30, 5, 30, 45, 3), lR=(46, 4, 50, 40, 3))),
    (.5, P(WIDE, root=(-46, 0, 0), spine=(8, 0, 0), head=(18, 0, 0), aL=(118, 100, 138, 76), aR=(118, 100, 138, 76), gL=(.4,), gR=(.4,), lL=(28, -1, 16, 45, 0),
        lR=(64, 0, 74, 35, -4))),
    (.82, P(WIDE, root=(-50, 0, 4), spine=(8, 0, 0), head=(16, 8, 0), aL=(120, 102, 138, 78), aR=(120, 102, 138, 78), gL=(.4,), gR=(.4,), lL=(30, -1, 14, 45, 0),
        lR=(68, 0, 62, 20, -4))),
    (1.08, P(WIDE, root=(-18, 0, 0), spine=(14, 0, 0), aL=(100, 60, 50, 0), aR=(100, 60, 50, 0), lL=(66, 12, 92, 25, 5), lR=(54, 12, 86, 28, 5))))
CLIPS["hop_knee_up"] = T(.8,
    (.16, P(WIDE, spine=(-10, 18, 0), head=(-6, -10, 0), aR=(142, 60, 14, 0), aL=(58, 140, 40, 0), lL=(78, 10, 96, 25, 5), lR=(-20, 8, 20, 58, 5))),
    (.42, P(WIDE, spine=(0, -8, 0), aL=(108, 76, 20, 0), aR=(88, 104, 26, 0), lL=(50, 11, 70, 28, 5), lR=(8, 10, 44, 40, 5))))
CLIPS["leap_off_ground"] = once(.6,
    (0, P(spine=(18, 0, 0), head=(-14, 0, 0), aL=(50, 150, 30, 0), aR=(50, 150, 30, 0), lL=(60, 8, 96, -8, 5), lR=(38, 8, 80, 0, 5))),
    (.14, P(spine=(-10, 0, 0), head=(-10, 0, 0), aL=(140, 40, 20, 0), aR=(120, 50, 30, 0), lL=(66, 8, 86, 20, 5), lR=(-18, 6, 6, 62, 3))),
    (.6, P(spine=(-8, 4, 0), aL=(100, 84, 24, 0), aR=(84, 92, 28, 0), lL=(40, 10, 66, 32, 5), lR=(-12, 9, 34, 52, 5))), rate=16)

# ---- free in the air, for as long as it takes ----
CLIPS["air_rise"] = sway(2.2, P(root=(-4, 0, 0), spine=(-14, 6, 0), head=(-10, -4, 0), aL=(42, 122, 22, 0), aR=(54, 112, 26, 0), gL=(.25,), gR=(.25,),
        lL=(-14, 8, 30, 55, 5), lR=(28, 8, 62, 40, 5)), ("root", (3, 5, 3), 1, 0), ("aL", (8, 8, 6), 1, .2), ("aR", (8, 8, 6), 1, .6),
        ("lL", (8, 1, 10, 4), 1, .1), ("lR", (8, 1, 10, 4), 1, .55), ("spine", (3, 3, 2), 1, .3), rate=5)
CLIPS["air_float"] = cycle(3.2,                          # weightless: gathers itself in, and spreads out again
    P(root=(-8, 5, 0), spine=(18, 0, 0), head=(-6, -4, 0), aL=(66, 40, 52, 0), aR=(58, 52, 60, 0), lL=(84, 10, 104, 22, 6), lR=(66, 10, 96, 28, 5)),
    P(root=(-2, 0, 3), spine=(2, -6, 0), head=(2, 4, 0), aL=(84, 90, 30, 0), aR=(98, 76, 34, 0), gL=(.1,), gR=(.1,), lL=(44, 14, 58, 40, 7), lR=(38, 12, 78, 32, 6)),
    P(root=(4, -5, 0), spine=(-14, 0, 0), head=(6, 2, 0), aL=(108, 102, 12, 0), aR=(116, 94, 14, 0), gL=(.05,), gR=(.05,), lL=(8, 17, 26, 54, 8),
        lR=(-10, 15, 40, 50, 6)),
    P(root=(-2, 2, -3), spine=(4, 6, 0), head=(0, -6, 0), aL=(92, 70, 32, 0), aR=(82, 84, 40, 0), gL=(.15,), gR=(.15,), lL=(52, 13, 82, 32, 7),
        lR=(28, 12, 54, 40, 6)), rate=4)
CLIPS["fall_pedal"] = gait(1.5,                          # upright, the legs pedal, the arms circle against them
    P(root=(8, 6, 4), spine=(2, -10, -3), head=(12, 4, 0), aL=(70, 124, 22, 0), aR=(142, 58, 16, 0), gL=(.05,), gR=(.05,), lL=(74, 9, 62, 14, 5),
        lR=(-24, 8, 28, 52, 5)),
    P(root=(12, 2, 0), spine=(6, -3, 0), head=(14, 1, 0), aL=(118, 128, 14, 0), aR=(96, 40, 30, 0), gL=(.05,), gR=(.05,), lL=(46, 11, 20, 30, 5),
        lR=(-6, 9, 98, 48, 5)), rate=10)
CLIPS["fall_side_on"] = sway(2.6, P(root=(6, 24, -12), spine=(0, -14, 8), head=(10, -8, 4), aL=(92, 100, 18, 0), aR=(138, 72, 24, 0), gL=(.08,), gR=(.08,),
        lL=(-10, 12, 34, 48, 5), lR=(64, 14, 96, 28, 8)), ("root", (4, 8, 6), 1, .2), ("spine", (4, 6, 4), 1, .4), ("aL", (22, 18, 10), 2, 0),
        ("aR", (22, 18, 10), 2, .5), ("lL", (20, 2, 16, 6), 2, .1), ("lR", (18, 2, 16, 6), 2, .6), rate=6)
CLIPS["fall_spread"] = sway(2.0, P(root=(78, 0, 0), spine=(-22, 0, 0), head=(-34, 0, 0), aL=(92, 88, 62, -50),
        aR=(92, 88, 62, -50), gL=(.05,), gR=(.05,), wL=(-15, 0), wR=(-15, 0), lL=(-16, 20, 46, 50, 5), lR=(-12, 20, 42, 50, 5)), ("root", (4, 5, 7), 1, 0),
        ("spine", (2, 3, 4), 1, .3), ("aL", (6, 5, 7), 2, 0), ("aR", (6, 5, 7), 2, .45), ("lL", (6, 2, 9, 4), 2, .1), ("lR", (6, 2, 9, 4), 2, .6), rate=7)
CLIPS["dive_arms_ahead"] = gait(1.1,                     # head first, hands leading, a slow kick of the feet
    P(root=(124, 0, 5), spine=(-10, 3, 0), head=(-12, 0, 0), aL=(170, 22, 10, 0), aR=(174, 16, 6, 0), gL=(.05,), gR=(.05,), lL=(8, 3, 6, 62, 0),
        lR=(-16, 3, 18, 62, 0)),
    P(root=(122, 0, 0), spine=(-12, 0, 0), head=(-14, 0, 0), aL=(172, 18, 8, 0), aR=(172, 20, 8, 0), gL=(.05,), gR=(.05,), lL=(-6, 3, 14, 62, 0),
        lR=(-2, 3, 8, 62, 0)), rate=10)
CLIPS["air_legs_down"] = sway(1.0, P(root=(-6, 0, 0), spine=(16, 0, 0), head=(12, 0, 0), aL=(74, 88, 34, 0), aR=(68, 92, 36, 0), gL=(.1,), gR=(.1,),
        lL=(38, 8, 46, 2, 6), lR=(24, 8, 40, 6, 6)), rate=2)

# ---- on the ground again ----
CLIPS["land_soft"] = once(.62,
    (0, P(spine=(18, 0, 0), head=(6, 0, 0), aL=(66, 90, 30, 0), aR=(60, 92, 34, 0), lL=(38, 7, 50, 4, 5), lR=(22, 7, 40, 10, 5))),
    (.11, P(spine=(32, 0, 0), head=(-14, 0, 0), aL=(56, 70, 34, 0), aR=(48, 78, 38, 0), lL=(74, 9, 98, -20, 7), lR=(62, 9, 92, -14, 7))),
    (.3, P(spine=(14, 0, 0), head=(-8, 0, 0), aL=(30, 74, 28, 0), aR=(26, 78, 30, 0), lL=(32, 6, 48, -14, 5), lR=(26, 6, 42, -12, 5))),
    (.62, P()), rate=18, floor=True)
CLIPS["land_kneel"] = once(1.15,                         # the left foot flat, the right knee down, the left hand low
    (0, P(spine=(20, 0, 0), head=(4, 0, 0), aL=(76, 70, 26, 0), aR=(84, 104, 24, 0), lL=(52, 9, 62, -2, 6), lR=(24, 9, 56, 10, 5))),
    (.13, P(root=(18, 0, 0), spine=(40, 8, 0), head=(-10, 0, 0), aL=(68, 22, 10, 0), wL=(-40, 0), gL=(.05,), aR=(76, 140, 14, 0), lL=(108, 18, 102, -12, 10), lR=(20, 8, 88, -10, 6))),
    (.24, P(root=(24, 0, 0), spine=(50, 10, 0), head=(-20, 0, 0), aL=(72, 24, 4, 0), wL=(-50, 0), gL=(.05,), aR=(86, 142, 10, 0), lL=(116, 20, 106, -12, 10), lR=(18, 8, 98, -14, 6))),
    (.48, P(root=(22, 0, 0), spine=(46, 10, 0), head=(-36, -4, 0), aL=(70, 24, 6, 0), wL=(-48, 0), gL=(.05,), aR=(70, 136, 18, 0), lL=(114, 20, 104, -12, 10), lR=(17, 8, 96, -14, 6))),
    (.8, P(root=(8, 0, 0), spine=(30, 4, 0), head=(-18, 0, 0), aL=(34, 50, 24, 0), aR=(30, 84, 30, 0), lL=(68, 10, 74, -13, 7), lR=(-2, 8, 60, 4, 5))),
    (1.15, P()), rate=16, floor=True)
CLIPS["land_roll"] = once(.85,
    (0, P(root=(14, 0, 0), spine=(24, 0, 0), head=(14, 0, 0), aL=(84, 40, 26, 0), aR=(92, 34, 22, 0), gL=(.05,), gR=(.05,), lL=(46, 8, 62, 10, 6),
        lR=(20, 8, 52, 24, 5))),
    (.13, P(root=(58, -8, 8), spine=(52, 10, 0), head=(40, 14, 0), aL=(108, 22, 56, 0), aR=(100, 20, 74, 0), gL=(.05,), gR=(.05,), lL=(74, 9, 92, 24, 6),
        lR=(48, 9, 84, 34, 5))),
    (.3, P(root=(168, -10, 12), spine=(62, 12, 0), head=(46, 14, 0), aL=(80, 24, 86, 0), aR=(64, 18, 108, 0), gL=(.4,), gR=(.6,), lL=(98, 8, 108, 20, 5),
        lR=(88, 8, 112, 22, 5))),
    (.46, P(root=(272, -4, 6), spine=(58, 6, 0), head=(38, 4, 0), aL=(66, 26, 60, 0), aR=(66, 26, 66, 0), lL=(108, 8, 130, 6, 5), lR=(96, 9, 116, 8, 5))),
    (.6, P(root=(346, 0, 0), spine=(44, 0, 0), head=(4, 0, 0), aL=(62, 40, 30, 0), aR=(58, 60, 34, 0), lL=(108, 9, 118, 2, 6), lR=(66, 9, 112, 30, 5))),
    (.85, P(root=(364, 0, 0), spine=(18, 0, 0), head=(-6, 0, 0), aL=(36, 110, 50, 0), aR=(48, 40, 60, 0), lL=(48, 7, 58, 6, 5),
        lR=(2, 7, 50, 30, 5))), rate=20, floor=True)

# ---- against a wall, and along the ground: hands and feet are put on it by whoever plays the clip ----
WALLED = P(spine=(4, 0, 0), head=(-14, 0, 0), aL=(128, 26, 62, 0), aR=(128, 26, 62, 0), wL=(-58, 0), wR=(-58, 0), gL=(0,), gR=(0,), lL=(78, 16, 100, -14, 14), lR=(46, 14, 84, -10, 12))
CLIPS["wall_hold"] = sway(2.4, WALLED, ("root", (2, 4, 2), 1, 0), ("spine", (4, 3, 2), 1, .3), ("head", (5, 14, 2), 1, .6), rate=4)
CLIPS["wall_brace"] = once(.7,                           # arms and legs out ahead, folded by the push, and open again
    (0, P(WALLED, root=(-14, 0, 0), spine=(14, 0, 0), aL=(96, 18, 14, 0), aR=(96, 18, 14, 0), lL=(92, 12, 36, -16, 8), lR=(78, 12, 30, -12, 8))),
    (.11, P(WALLED, root=(-4, 0, 0), spine=(30, 0, 0), head=(12, 0, 0), aL=(84, 34, 112, 0), aR=(84, 34, 112, 0), lL=(112, 18, 132, -18, 14), lR=(98, 18, 128, -16, 14))),
    (.34, P(WALLED, spine=(18, 4, 0), head=(-8, 0, 0), aL=(104, 30, 84, 0), aR=(104, 30, 84, 0), lL=(92, 17, 112, -14, 14), lR=(66, 16, 102, -12, 12))), (.7, WALLED), rate=18)
CLIPS["wall_slam"] = once(1.0,                           # flat against it, the head turned away; hangs there, shakes it off
    (0, P(WALLED, root=(-8, 0, 0), spine=(-6, 0, 0), aL=(112, 40, 30, 0), aR=(100, 34, 24, 0), lL=(58, 14, 70, -8, 8), lR=(40, 14, 60, -4, 8))),
    (.09, P(root=(8, 6, 6), spine=(-18, 8, 6), head=(-6, 58, 0), aL=(122, 78, 46, 0), aR=(76, 72, 64, 0), wL=(-50, 0), wR=(-50, 0), gL=(0,), gR=(0,), lL=(30, 30, 62, 10, 34), lR=(8, 18, 34, 26, 20))),
    (.4, P(root=(4, 4, 8), spine=(6, 6, 8), head=(22, 44, 0), aL=(112, 70, 56, 0), aR=(66, 64, 72, 0), wL=(-46, 0), wR=(-46, 0), gL=(.1,), gR=(.1,), lL=(38, 26, 74, 8, 26), lR=(14, 16, 48, 20, 16))),
    (.62, P(WALLED, spine=(12, -8, 0), head=(6, -26, 0), lR=(34, 14, 74, 0, 12))), (.76, P(WALLED, spine=(8, 4, 0), head=(2, 20, 0))), (1.0, WALLED), rate=18)
CLIPS["wall_climb"] = gait(.62,                          # up it with running steps, the hands pulling in turn
    P(root=(-4, 5, 4), spine=(8, -10, -4), head=(-24, 4, 0), aL=(152, 24, 40, 0), aR=(78, 34, 96, 0), wL=(-54, 0), wR=(-54, 0), gL=(0,), gR=(0,), lL=(42, 9, 52, -4, 6), lR=(112, 12, 116, -16, 10)),
    P(root=(-4, 2, 2), spine=(6, -4, 0), head=(-24, 2, 0), aL=(120, 28, 74, 0), aR=(108, 30, 84, 0), wL=(-54, 0), wR=(-54, 0), gL=(0,), gR=(0,), lL=(70, 11, 92, -8, 8), lR=(86, 11, 78, -14, 8)), rate=14)
CLIPS["wall_run_beside"] = gait(.60,                     # the wall is on the right; both halves of the step are alike but for the arms
    P(root=(4, 4, 0), spine=(8, -14, -4), head=(-4, 8, 0), aL=(64, 128, 74, 0), aR=(66, 92, 48, 0), wR=(-40, 0), gL=(.5,), gR=(0,), lL=(72, 6, 74, 0, 4), lR=(-14, 4, 34, 30, 4)),
    P(root=(4, 0, 0), spine=(8, 0, -4), head=(-4, 0, 0), aL=(34, 80, 88, 0), aR=(76, 78, 44, 0), wR=(-40, 0), gL=(.5,), gR=(0,), lL=(34, 5, 38, 8, 4), lR=(34, 5, 92, 14, 4)), rate=14)
# mirrored halves would swap the hand that is on the wall: the arms are put back
_beside = CLIPS["wall_run_beside"].at


def _one_side(t):
    p = _beside(t)
    s = math.sin(2 * math.pi * t / .60)
    return {**p, "aR": (72 + 4 * s, 86 - 8 * s, 46, 0), "wR": (-40, 0), "gR": (0,), "aL": (50 + 18 * s, 104 + 30 * s, 78, 0), "wL": (0, 0), "gL": (.5,)}


CLIPS["wall_run_beside"].at = _one_side
CLIPS["wall_back_crouch"] = sway(1.8, P(root=(16, 0, 0), spine=(30, 0, 0), head=(-34, 0, 0), aL=(52, 146, 40, 0), aR=(44, 150, 46, 0), gL=(.05,), gR=(.05,), lL=(66, 14, 122, 6, 10),
        lR=(50, 12, 118, 10, 10)), ("spine", (3, 3, 1), 1, 0), ("aL", (6, 5, 5), 1, .3), ("aR", (6, 5, 5), 1, .5), rate=4)
CLIPS["wall_kick_off"] = once(.85,                       # wound up with the back to it, one long line, and open
    (0, P(root=(30, 14, 0), spine=(38, -10, 0), head=(-30, 0, 0), aL=(40, 132, 30, 0), aR=(40, 128, 34, 0), gL=(.4,), gR=(.4,), lL=(70, 10, 124, 4, 8), lR=(48, 10, 116, 12, 8))),
    (.16, P(root=(44, 6, 0), spine=(-14, 6, 0), head=(-26, 0, 0), aL=(140, 42, 10, 0), aR=(156, 30, 8, 0), gL=(.1,), gR=(.1,), lL=(44, 8, 78, 30, 6), lR=(-24, 6, 6, 62, 3))),
    (.34, P(root=(34, 0, 0), spine=(-24, 0, 0), head=(-22, 0, 0), aL=(126, 78, 10, 0), aR=(140, 60, 10, 0), gL=(.05,), gR=(.05,), lL=(12, 10, 46, 52, 6), lR=(-30, 8, 22, 62, 4))),
    (.85, P(READY)), rate=18)
CLIPS["line_haul_up"] = once(.75,                        # both hands haul down on the line, the knees shoot up, and let go
    (0, P(ARMS, spine=(-10, 0, 0), head=(-14, 0, 0), lL=(-6, 6, 40, 50, 5), lR=(-16, 6, 34, 54, 5))),
    (.12, P(root=(-10, 0, 0), spine=(22, 0, 0), head=(-20, 0, 0), aL=(112, 28, 84, 0), aR=(120, 30, 80, 0), gL=(1,), gR=(1,), lL=(104, 9, 118, 16, 6), lR=(92, 9, 122, 18, 6))),
    (.27, P(root=(2, 0, 0), spine=(-16, 0, 0), head=(-10, 0, 0), aL=(36, 70, 34, 0), aR=(32, 74, 38, 0), gL=(.3,), gR=(.3,), lL=(56, 9, 88, 34, 5), lR=(-18, 7, 20, 60, 4))),
    (.75, P(READY)), rate=18)
CLIPS["slide_low"] = sway(1.3, P(root=(-34, 12, 16), spine=(26, 6, -8), head=(8, -8, -4), aL=(76, 60, 24, 0), gL=(.1,), aR=(46, 146, 16, 0), wR=(-46, 0), gR=(0,),
        lL=(66, 7, 14, 12, 8), lR=(78, 20, 122, 26, 22)), ("spine", (3, 3, 2), 2, 0), ("aL", (9, 9, 6), 1, .2), ("root", (1.5, 1.5, 1.5), 2, .4), ("lL", (3, 1, 5, 4), 2, .1), rate=10, floor=True)
CLIPS["run_brake"] = once(.5,                            # heels in, leaning back against it, and upright
    (0, P(root=(-6, 0, 0), spine=(6, 0, 0), aL=(40, 70, 40, 0), aR=(40, 110, 40, 0), lL=(40, 6, 16, -14, 5), lR=(6, 6, 42, 10, 5))),
    (.13, P(root=(-10, 6, 0), spine=(16, 6, 0), head=(-6, 0, 0), aL=(64, 84, 30, 0), aR=(60, 98, 34, 0), lL=(40, 8, 18, -10, 6), lR=(26, 8, 56, -2, 6))),
    (.3, P(root=(-6, 2, 0), spine=(12, 2, 0), aL=(36, 84, 26, 0), aR=(34, 90, 28, 0), lL=(28, 6, 26, -8, 6), lR=(18, 6, 34, -6, 6))), (.5, P()), rate=18, floor=True)

for name, look in dict(
    hang_arch_kick="chest out, one long line at the bottom, then both legs kick up in front",
    hang_air_run="long running strides through the air, the free arm against the leg",
    hang_tuck_open="rolls into a ball at the bottom, then bursts open wide",
    hang_ankle_on_knee="lounges side on with an ankle over the other knee; a small salute at the front end",
    hang_split_leap="one leg stretched far back, then a dancer's split",
    hang_full_twist="arches, then turns once around the line on the way up",
    hang_legs_ahead="both legs held up straight ahead, so the body stays short below the hips",
    hang_leg_folded="one leg folded under, one straight ahead, the free hand trailing low",
    hang_still="one hand, ankles crossed, turning slowly and looking around",
    hang_still_both="both hands, the knees drawn up and let down again",
    reach_up_lunge="the right arm shoots up, shoulder first, and the left knee follows",
    reach_up_knees_snap="both knees snap up with the reach, then shoot out behind",
    reach_up_side_whip="turned half away, the hips come round after the arm",
    reach_up_both="arches, both arms up, then a pull that folds the body",
    push_off_reach_up="from a crouch, a long push off one leg with the right arm up",
    flip_back_straight="one slow back flip, stretched out, arms wide",
    flip_back_two_twists="one back flip with two twists, arms crossed over the chest",
    flip_back_kick_tuck="a back flip kicked round by one straight leg, ending in a tuck",
    flip_front_scissor="one front flip, legs split like scissors",
    flip_back_double_tuck="two tight back flips holding the shins; needs a lot of air",
    cartwheel_split="a sideways turn, legs split wide, then snapped together",
    barrel_roll_flat="stretched out flat with one fist ahead, once around the long axis",
    leap_long_reach="no turn: thrown out long and flat, one hand ahead, then gathered in",
    spin_shoe_grab="a flat spin, one hand holding a shoe",
    recline_midair="leans back with hands behind the head and legs crossed",
    hop_knee_up="short: one knee and one fist up, and ready again",
    leap_off_ground="both arms swing up out of a crouch, one knee leads",
    air_rise="going up: chest open, arms trailing, one knee forward",
    air_float="weightless: gathers itself in and spreads out again",
    fall_pedal="falling upright, legs pedalling, arms circling against them",
    fall_side_on="falling half side on, one arm high, one knee up",
    fall_spread="falling flat on the belly, elbows bent, arms and legs wide",
    dive_arms_ahead="head first, both hands leading, a slow kick of the feet",
    air_legs_down="legs reaching down for the ground, arms out",
    land_soft="the knees give and come up again",
    land_kneel="down on one knee, one hand low, a breath, and up",
    land_roll="over one shoulder and back onto the feet, ending in a step",
    wall_hold="facing a wall, hands and feet on it, looking around",
    wall_brace="arms and legs take the push of a wall and open again",
    wall_slam="flat against a wall, the head turned away, then shaken off",
    wall_climb="running steps up a wall, the hands pulling in turn",
    wall_run_beside="running along a wall on the right, that hand on it",
    wall_back_crouch="a wall behind, the feet up on it, ready to go",
    wall_kick_off="wound up with the back to a wall, one long push, and open",
    line_haul_up="both hands haul down on the line and the knees shoot up",
    slide_low="on one hip, a leg ahead, the other folded, a hand trailing",
    run_brake="heels in, leaning back, and upright again").items():
    CLIPS[name].look = look
    if name.startswith(("reach", "push")) or CLIPS[name].kind == "sweep":
        CLIPS[name].holds = 2 if name.endswith("_both") else 1
assert all(c.look for c in CLIPS.values())
