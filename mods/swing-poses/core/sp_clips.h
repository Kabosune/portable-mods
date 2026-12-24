// SPDX-License-Identifier: MIT
/* Written by tools/bake.py from tools/poses.py. Do not edit. */
#ifndef SP_CLIPS_H
#define SP_CLIPS_H

/* Each name is also what sp_clip_find() takes, without SP_ and in lower case. */
typedef enum sp_clip {
    SP_HANG_ARCH_KICK,
    SP_HANG_AIR_RUN,
    SP_HANG_TUCK_OPEN,
    SP_HANG_ANKLE_ON_KNEE,
    SP_HANG_SPLIT_LEAP,
    SP_HANG_FULL_TWIST,
    SP_HANG_LEGS_AHEAD,
    SP_HANG_LEG_FOLDED,
    SP_HANG_STILL,
    SP_HANG_STILL_BOTH,
    SP_REACH_UP_LUNGE,
    SP_REACH_UP_KNEES_SNAP,
    SP_REACH_UP_SIDE_WHIP,
    SP_REACH_UP_BOTH,
    SP_PUSH_OFF_REACH_UP,
    SP_FLIP_BACK_STRAIGHT,
    SP_FLIP_BACK_TWO_TWISTS,
    SP_FLIP_BACK_KICK_TUCK,
    SP_FLIP_FRONT_SCISSOR,
    SP_FLIP_BACK_DOUBLE_TUCK,
    SP_CARTWHEEL_SPLIT,
    SP_BARREL_ROLL_FLAT,
    SP_LEAP_LONG_REACH,
    SP_SPIN_SHOE_GRAB,
    SP_RECLINE_MIDAIR,
    SP_HOP_KNEE_UP,
    SP_LEAP_OFF_GROUND,
    SP_AIR_RISE,
    SP_AIR_FLOAT,
    SP_FALL_PEDAL,
    SP_FALL_SIDE_ON,
    SP_FALL_SPREAD,
    SP_DIVE_ARMS_AHEAD,
    SP_AIR_LEGS_DOWN,
    SP_LAND_SOFT,
    SP_LAND_KNEEL,
    SP_LAND_ROLL,
    SP_CLIPS
} sp_clip_t;

#endif /* SP_CLIPS_H */
