// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing_anim.h - Poses for web_swing: swings, tricks, landings, skids and hands on the web, on a generic
 * humanoid skeleton. Pure C11, no allocation. Optional: web_swing.c neither needs nor knows it.
 *
 * Ported from the animations of Web Shooters (Kabosune/oot-remake-modding, pull request 33; the exact commit is
 * in SOURCE.txt). Which clip plays when is dreddsy's GTA-6-Webshooters (GPL-3.0) by way of Web Shooters; the
 * movement in the clips was written by hand for Web Shooters. No clip, skeleton or model of any game is in here.
 *
 * It only reads the swing: call wsa_step() after ws_step() with the same input, state and output. It casts at
 * most 9 rays, on the step a web is let go, to choose the trick.
 *
 * THE SKELETON. 20 joints, see wsa_joint_t. Everything public is right-handed Z-up in meters like web_swing.h.
 * In the rest pose the body stands in a T facing +Y: +X its right, +Z up, arms straight out to the sides with
 * the palms down, legs straight down. There every joint's own axes are the body's (+X right, +Y forward, +Z up)
 * and every rotation is the identity. A pose is one rotation per joint, relative to its parent, as a unit
 * quaternion (x, y, z, w). PORTING.md says how to put that on a rig whose bones are turned differently.
 */
#ifndef WEB_SWING_ANIM_H
#define WEB_SWING_ANIM_H

#include "../core/web_swing.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum wsa_joint {
    WSA_HIPS, /* the root: the only joint that also moves */
    WSA_SPINE, WSA_CHEST, WSA_NECK, WSA_HEAD,
    WSA_PELVIS, /* at the hips' place; carries the legs */
    WSA_CLAVICLE_L, WSA_CLAVICLE_R, WSA_UPPER_ARM_L, WSA_UPPER_ARM_R, WSA_FOREARM_L, WSA_FOREARM_R, WSA_HAND_L, WSA_HAND_R,
    WSA_THIGH_L, WSA_THIGH_R, WSA_SHIN_L, WSA_SHIN_R, WSA_FOOT_L, WSA_FOOT_R,
    WSA_JOINTS
} wsa_joint_t;

typedef enum wsa_style {
    WSA_OFF     = 0, /* the host's own pose, untouched */
    WSA_FULL    = 1, /* everything: Web Shooters' clips, more moves, and weight (wsa_motion.c) */
    WSA_MINIMAL = 2, /* one calm pose, one hand on the web */
    WSA_CLASSIC = 3  /* Web Shooters' own animations, without what this module adds to them */
} wsa_style_t;

/* The proportions the poses are fitted to: lengths, so hands reach the web and feet the floor. */
typedef struct wsa_skeleton {
    float offset[WSA_JOINTS][3]; /* each joint from its parent in the rest pose, meters; [WSA_HIPS] from between the feet */
    /* the rest in hip heights */
    float head_radius;           /* half as wide as the head (with hair or a hat) and a wrist beside it */
    float head_top;              /* above the head joint */
    float hold[2][3];            /* right, left wrist with both hands on a web above, from the head joint */
    float hold_back;             /* 0..1: how far those may go back over the head with the web */
    float heel[3], toe[3];       /* the sole, from the foot joint */
} wsa_skeleton_t;

/* A pose on that skeleton. */
typedef struct wsa_host_pose {
    float hips[3];               /* the hips from between the feet, along the body's axes, meters */
    float rot[WSA_JOINTS][4];
    float grip[2];               /* right, left: 0 open, 1 fist */
} wsa_host_pose_t;

typedef struct wsa_params {
    wsa_style_t style;           /* may change at any time */
    int         look_at_camera;  /* now and then a look at whoever is watching (Full and Classic) */
} wsa_params_t;

typedef struct wsa_input {
    const ws_input_t*  swing_input;  /* as given to ws_step() */
    const ws_state_t*  swing_state;  /* after it */
    const ws_output_t* swing;
    const wsa_skeleton_t*  skeleton; /* NULL = the generic one at swing_input->body_height_m */
    const wsa_host_pose_t* host;     /* the host's own animation this frame, which the poses blend from and to; NULL = standing */
    float pos[3];                    /* where the player is drawn: feet and level facing. swing->pos / fwd while it */
    float fwd[3];                    /* holds the player, else the host's own */
    const float* eye;                /* where the picture is taken from, or NULL */
} wsa_input_t;

typedef struct wsa_output {
    int   active;                    /* 0: exactly the host's pose */
    float hips[3];                   /* world */
    float hips_rot[4];               /* world; the same as world_rot[WSA_HIPS] */
    float rot[WSA_JOINTS][4];        /* relative to the parent joint; [WSA_HIPS] relative to the level facing */
    float world_pos[WSA_JOINTS][3];
    float world_rot[WSA_JOINTS][4];
    float grip[2];                   /* right, left */
    float web_hand[2][3];            /* right, left: where a web leaves the hand */
    float eye_yaw, eye_up;           /* radians, left > 0: the eyes in the head, for models that have them */
    float upper, lower;              /* 0..1: how much of the pose is this layer's, above and below the waist */
    float finger[2][5][2];           /* right, left; thumb to little finger: bend at the knuckle, and of the joints after it, radians. */
    float spread[2];                 /* 0 fingers together, 1 splayed. For rigs with fingers; `grip` says the same in one number */
    float load;                      /* what the body feels: 0 = standing, -1 = weightless, 1 = twice its weight. 0 but in Full */
    const char* move_name;           /* what Full plays instead of the clip, "" = the clip itself */
    /* the clip Web Shooters would play now, in every style */
    int         clip;                /* -1 = none */
    const char* clip_name;           /* "" = none */
    float clip_time, clip_phase, clip_blend;
    int   clip_loops;
} wsa_output_t;

typedef struct wsa_quat { float x, y, z, w; } wsa_quat_t;
typedef struct wsa_body { wsa_quat_t j[WSA_JOINTS]; ws_vec3_t move; float grip[2]; } wsa_body_t; /* grip here: left, right */

/* One player. Plain data without pointers; its fields belong to web_swing_anim.c. */
typedef struct wsa_state {
    int ready;
    /* which clip */
    struct {
        int      id, shown, loops, equipping, wall_on, low, arc, side, skid, second_skid;
        double   t, cast_until, wall_until, skid_t;
        float    from, blend;
        uint32_t seed;
    } pick;
    /* how it plays */
    int   clip, minimal, missed, moved;
    float clip_time, upper, lower, tilt, reach[2], borrow;
    ws_vec3_t to, slip;
    float slip_left, fade[WSA_JOINTS], since, blend, left;
    ws_vec3_t lean_v;
    wsa_quat_t lean_to;
    struct { float wait, left, v[4], kept[4], cut, side, clock; } look;
    ws_vec3_t sway, sway_v, vel, heading;
    float sway_on, dip_v, twist_v, twist_to, calm_time, settle;
    wsa_body_t off, now;
    struct {
        wsa_body_t pose;
        float upper, lower, tilt, reach[2], both, rest, dt;
        ws_vec3_t fwd, up, anchor, sway;
        wsa_quat_t lean;
        float look[4], look_yaw, look_pitch, look_free, dip, floor, twist, stretch;
        int calm;
        uint32_t number;
    } f;
    struct { wsa_quat_t was[6], now[6]; uint32_t number; int set; } arm;
    /* Full's own (wsa_motion.c) */
    struct {
        int      on, set, known, held, ported, move, playing, last[3], swing, low, air;
        uint32_t seed;
        float    age, rate, blend, time, u, clock, rise, wind, load, load_v, side, side_v, brace, spin, wall, wall_v, wall_to, seen, seen_v, dip;
        ws_vec3_t vel, felt, gaze;
        wsa_quat_t root, q[WSA_JOINTS];
        ws_vec3_t  w[WSA_JOINTS];
        float    finger[2][5], finger_v[2][5], spread[2];
        ws_vec3_t brick, brick_n; /* the wall it is at: a place on it and its normal */
        float    at_wall;
        struct { wsa_quat_t was[8], now[8]; uint32_t number; int set; } shown; /* neck, head and legs as they were shown */
    } m;
} wsa_state_t;

void wsa_params_defaults(wsa_params_t* out_params); /* Full, with the looks at the camera */

/* The generic body at this height (1.8 = 1.8 m). For a character of other proportions change offset[] afterwards. */
void wsa_skeleton_default(wsa_skeleton_t* out_skeleton, float height_m);

void wsa_state_init(wsa_state_t* state);

/* One frame, right after ws_step(). params may be NULL (defaults). */
void wsa_step(const wsa_params_t* params, const wsa_input_t* input, wsa_state_t* state, wsa_output_t* out);

const char* wsa_joint_name(wsa_joint_t joint);
int         wsa_joint_parent(wsa_joint_t joint); /* -1 for the hips; parents come before their children */

#ifdef __cplusplus
}
#endif

#endif /* WEB_SWING_ANIM_H */
