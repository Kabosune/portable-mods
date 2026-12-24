// SPDX-License-Identifier: MIT
/*
 * swing_poses.h - Poses for a body that hangs, flies, falls and lands, and a player that blends them, gives them weight,
 * and puts hands and feet where they belong. Pure C11, no allocation, no engine, no globals.
 *
 * It decides nothing: the caller says which clips play, how far along and how strongly, and where things are.
 *
 * World: right-handed, +X right, +Y forward, +Z up, meters, seconds, radians. Quaternions are x, y, z, w.
 * Body:  the same axes; the rest pose is a T (arms along X, palms down) facing +Y with every rotation nothing at all.
 * Pairs: [0] is left, [1] is right.
 */
#ifndef SWING_POSES_H
#define SWING_POSES_H

#include "sp_clips.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum sp_joint {
    SP_HIPS, SP_SPINE, SP_CHEST, SP_NECK, SP_HEAD,
    SP_CLAVICLE_L, SP_CLAVICLE_R, SP_UPPER_ARM_L, SP_UPPER_ARM_R, SP_FOREARM_L, SP_FOREARM_R, SP_HAND_L, SP_HAND_R,
    SP_THIGH_L, SP_THIGH_R, SP_SHIN_L, SP_SHIN_R, SP_FOOT_L, SP_FOOT_R,
    SP_JOINTS
} sp_joint_t;

int         sp_joint_parent(int joint); /* -1 for the hips; parents come before their children */
const char* sp_joint_name(int joint);

/* ---- skeleton: only lengths, so that hands and feet reach what they should ---- */

typedef struct sp_skeleton {
    float offset[SP_JOINTS][3]; /* each joint from its parent in the rest pose; the hips from the ground. Arms and legs are straight */
    float palm;                 /* from the wrist to the middle of the palm */
    float sole, heel, toe;      /* from the ankle: down to the sole, back to the heel, forward to the toes */
} sp_skeleton_t;

void sp_skeleton_default(sp_skeleton_t* out, float height_m); /* a grown person of this height; not a positive number: 1.8 */

/* ---- poses ---- */

typedef struct sp_pose {
    float rot[SP_JOINTS][4]; /* relative to the parent joint; [SP_HIPS] relative to the body's own axes */
    float move[3];           /* of the hips from their rest place, in hip heights */
    float grip[2];           /* 0 open, 1 fist */
} sp_pose_t;

void sp_pose_rest(sp_pose_t* out);  /* the T */
void sp_pose_stand(sp_pose_t* out); /* at ease */
void sp_pose_mirror(sp_pose_t* pose);
void sp_pose_blend(sp_pose_t* pose, const sp_pose_t* other, float t); /* 0 = pose, 1 = other; whole turns go the short way */

/* ---- clips ---- */

typedef enum sp_clip_kind {
    SP_CLIP_LOOP,  /* time goes around */
    SP_CLIP_ONCE,  /* time stops at the end */
    SP_CLIP_SWEEP  /* time is a place from 0 to 1, moved by the caller, forward or back */
} sp_clip_kind_t;

typedef struct sp_clip_info {
    const char*    name;
    float          seconds; /* 1 for a sweep */
    sp_clip_kind_t kind;
    int            holds;   /* hands drawn holding on to something above: 0, 1 (the right) or 2 */
    int            floor;   /* 1: made to lie on the ground, with the hips' move */
} sp_clip_info_t;

int  sp_clip_find(const char* name); /* -1 = no such clip */
int  sp_clip_info(int clip, sp_clip_info_t* out); /* 0 = no such clip */
void sp_clip_sample(int clip, float time, int mirrored, sp_pose_t* out);

/* ---- one clip after another: a small helper that turns "play this now" into layers ---- */

enum { SP_TRACK_LAYERS = 4 };

typedef struct sp_layer {
    int   clip;     /* anything that is no clip is left out */
    float time;     /* seconds, or the place of a sweep */
    float weight;   /* together more than 1 is scaled down to 1; what is missing to 1 is the base pose */
    int   mirrored; /* left and right changed over */
} sp_layer_t;

typedef struct sp_track {
    sp_layer_t layer[SP_TRACK_LAYERS]; /* the newest first */
    float      rate[SP_TRACK_LAYERS], fade[SP_TRACK_LAYERS];
    int        count;
} sp_track_t;

void sp_track_init(sp_track_t* track);
void sp_track_play(sp_track_t* track, int clip, float fade_sec, float rate, int mirrored); /* no clip: fade to the base pose */
void sp_track_step(sp_track_t* track, float dt_sec);
void sp_track_place(sp_track_t* track, float place);   /* of the newest clip, when it is a sweep */
int  sp_track_done(const sp_track_t* track, float early_sec); /* the newest is a one-shot with no more than this left */

/* ---- the player ---- */

typedef enum sp_hold_kind {
    SP_HOLD_NONE,
    SP_HOLD_LINE, /* hand: closed around a line through pos that runs along dir (the way up it) */
    SP_HOLD_FLAT  /* hand or foot: flat on a surface at pos whose normal is dir */
} sp_hold_kind_t;

typedef struct sp_hold {
    sp_hold_kind_t kind;
    float pos[3], dir[3];
    float weight; /* 0..1; move it over a few frames to take hold or let go */
} sp_hold_t;

typedef struct sp_plane { float pos[3], normal[3]; } sp_plane_t; /* solid behind the normal */
enum { SP_PLANES = 4 };

typedef struct sp_params {
    float looseness;   /* 0 = exactly the clips .. 1 = joints follow with weight, wind and lag */
    float life;        /* 0..1: breath and small movements that never repeat */
    float gravity;     /* m/s2 */
    float pull;        /* how far a hand that cannot reach its line may draw the body after it, m */
    float turn_rate;   /* the fastest the whole body turns, rad/s; 0 = any */
    float joint_rate;  /* the fastest a joint turns, rad/s; 0 = any */
} sp_params_t;

void sp_params_default(sp_params_t* out);

typedef struct sp_input {
    const sp_layer_t* layer;
    int               layers;
    const sp_pose_t*  base;     /* the game's own pose, under the layers; NULL = standing */
    float hips[3];              /* where the hips are while a pose does not move them; standing: feet + skeleton.offset[SP_HIPS][2] */
    float forward[3], up[3];    /* which way the body is turned: up is kept, forward made square to it */
    float velocity[3];          /* m/s, of the body in the world */
    sp_hold_t hand[2], foot[2];
    sp_plane_t solid[SP_PLANES]; /* the ground, a wall: hands and feet stay out */
    int        solids;
    float look[3], look_weight; /* a place to look at */
} sp_input_t;

typedef struct sp_output {
    float pos[SP_JOINTS][3], world[SP_JOINTS][4]; /* in the world */
    float rot[SP_JOINTS][4];    /* relative to the parent joint; [SP_HIPS] relative to forward and up */
    float palm[2][3];
    float finger[2][5][2];      /* thumb to little finger: bend at the knuckle, and at the joints after it */
    float spread[2];            /* 0 fingers together, 1 splayed */
    float load;                 /* along the body: 0 = its own weight, -1 = weightless, 1 = twice its weight */
} sp_output_t;

/* One body. Plain data without pointers; the fields belong to swing_poses.c. */
typedef struct sp_state {
    int   ready;
    float vel[3], acc[3], load, clock, spin;
    float hips[4];                                  /* world rotation */
    float turn[SP_JOINTS][4], turn_v[SP_JOINTS][3]; /* the springs */
    float shown[SP_JOINTS][4];
    float gaze[2], gaze_v[2], gaze_on;
    float finger[2][5], finger_v[2][5], spread[2];
    sp_output_t last;
} sp_state_t;

void sp_state_init(sp_state_t* state); /* also after a cut or a teleport */

/* Once a frame. dt_sec that is not a positive number changes nothing and gives the last output again. params and
 * skeleton may be NULL (defaults). Numbers in the input that are not finite are taken as 0, a direction as its default. */
void sp_step(const sp_params_t* params, const sp_skeleton_t* skeleton, const sp_input_t* input, float dt_sec, sp_state_t* state, sp_output_t* out);

#ifdef __cplusplus
}
#endif

#endif /* SWING_POSES_H */
