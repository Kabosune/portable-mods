/*
 * rope_anim.h - Optional: shows Rope Swing on a body.
 *
 * Reads the movement state and rs_motion_t, picks and places clips of mods/swing-poses, and keeps
 * hands on the line and hands and feet on walls and floors. Everything it is given about the
 * movement is const, so it cannot change how the player moves; leave the folder out for a game
 * with its own animation.
 *
 * Same frame and units as rope_swing.h. Pure C11, no allocation. Call ra_step() once per rendered frame,
 * after the last rs_step() and rs_motion_update() of that frame.
 */

#ifndef ROPE_ANIM_H
#define ROPE_ANIM_H

#include "../core/rope_motion.h"
#include "../../swing-poses/core/swing_poses.h"
#include "../../swing-poses/courier/courier.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ra_style {
    RA_STYLE_OFF  = 0, /* For the host's menu: do not call ra_step at all */
    RA_STYLE_CALM = 1, /* Quiet poses, no flips, softer reactions */
    RA_STYLE_FULL = 2
} ra_style_t;

/* What the body is doing now. For tests and debug text; clips are chosen from rs_motion_t. */
typedef enum ra_mode {
    RA_FOOT, RA_LAND, RA_SLIDE, RA_CATCH, RA_ARC, RA_DANGLE, RA_LEAP, RA_TRICK, RA_RISE, RA_FLOAT, RA_FALL, RA_LONG_FALL, RA_DIVE, RA_LEGS_DOWN,
    RA_WALL_FRONT, RA_WALL_SIDE, RA_WALL_BACK,
    RA_MODES
} ra_mode_t;

enum { RA_PLANES = 4 };

/* Solid surfaces close to the body. The ground, when known, is plane[0]. */
typedef struct ra_near {
    int        planes;
    int        ground;
    sp_plane_t plane[RA_PLANES];
} ra_near_t;

typedef struct ra_step_limb { /* A hand or foot that takes steps along a wall */
    int   down;
    float at[3], from[3], phase, weight;
} ra_step_limb_t;

/* Plain data without pointers. */
typedef struct ra_state {
    /* Output */
    sp_output_t body;
    courier_t   courier;
    float       grip[3];       /* Where the line leaves the hand: draw it from here */
    int         line_hand;     /* 0 left, 1 right */
    ra_mode_t   mode;
    float       mode_time;
    int         clip;          /* Newest clip, -1 on foot */

    /* Internal */
    int        ready;
    sp_track_t track;
    sp_state_t pose;
    float      yaw, yaw_rate, up[3], offset[3], place, hold[2], lean;
    float      seen_catch, seen_release, seen_jump, seen_land, seen_wall, pos[3];
    int        mirrored, spare_hand;
    int        recent[2][4];   /* Last arcs and last tricks: not the same again so soon */
    uint32_t   seed;
    float      dangle, pace;
    int        far_end;        /* This arc has been to its front end */
    int        flip, last_way; /* The flip being shown, -1 = none, and which way the last one went */
    int        soon;           /* A flip follows this push off the ground or a wall */
    int        upending;       /* Caught a line in the middle of a flip: it is finished first */
    int        wanted;         /* The line button at the last frame */
    ra_step_limb_t limb[4];    /* Left and right hand, left and right foot */
    float      wall_n[3], wall_d, flat_n;
    int        skid;
    int        stood[2];       /* On foot: this foot is kept where it stands */
    float      spot[2][3], stand[2];
    float      last_speed, clock, loose;
} ra_state_t;

void        ra_init(ra_state_t* a, uint32_t seed);
void        ra_cut(ra_state_t* a); /* After a teleport. ra_step also notices large jumps by itself */
const char* ra_mode_name(ra_mode_t mode);

/* Finds the surfaces around the body with six short rays. Hosts that know them can fill ra_near_t themselves. */
void ra_look_around(rs_raycast_fn_t raycast, void* ctx, const rs_state_t* s, const rs_motion_t* m, ra_near_t* out);

/* dt that is not a positive number changes nothing. `around` may be NULL. */
void ra_step(ra_style_t style, const rs_params_t* p, const rs_state_t* s, const rs_motion_t* m, const ra_near_t* around, float dt, ra_state_t* a);

#ifdef __cplusplus
}
#endif

#endif /* ROPE_ANIM_H */
