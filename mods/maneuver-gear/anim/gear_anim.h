// SPDX-License-Identifier: MIT
/*
 * gear_anim.h - Optional: shows Maneuver Gear on a body.
 *
 * Reads the movement state, picks and blends clips of mods/swing-poses, points the arm that fires, keeps a hand on
 * each cable and leans the body into the flight. The movement is const here, so this cannot change how the player
 * moves; leave the folder out for a game with its own animation.
 *
 * Same frame and units as maneuver_gear.h. Pure C11, no allocation. Call ga_step() once per rendered frame, after the
 * last mg_step(). When a frame has several mg_step() calls, collect the event bits of all of them first.
 */
#ifndef GEAR_ANIM_H
#define GEAR_ANIM_H

#include "gear_tricks.h"
#include "../core/maneuver_gear.h"
#include "../../swing-poses/core/swing_poses.h"
#include "../../swing-poses/courier/courier.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ga_style {
    GA_STYLE_OFF  = 0, /* For the host's menu: do not call ga_step at all */
    GA_STYLE_CALM = 1, /* No flips, softer leaning */
    GA_STYLE_FULL = 2
} ga_style_t;

typedef enum ga_mode {
    GA_FOOT, GA_LAND, GA_SLIDE, GA_CATCH, GA_REEL, GA_SWING, GA_GAS, GA_LEAP, GA_FLIP, GA_RISE, GA_FLOAT, GA_FALL, GA_DIVE, GA_LEGS_DOWN,
    GA_WALL_HIT, GA_WALL_RUN, GA_WALL_CLIMB, GA_WALL_HOLD, GA_WALL_KICK,
    GA_MODES
} ga_mode_t;

enum { GA_PLANES = 4, GA_PARTS = 16 };

/* Solid surfaces close to the body. */
typedef struct ga_near { int planes; sp_plane_t plane[GA_PLANES]; } ga_near_t;

/* Plain data without pointers. */
typedef struct ga_state {
    /* Input: set these before ga_step, if at all */
    int         tricks;      /* 1 = letting go shows a trick picked by gear_tricks.h. 0 = a flip now and then. Not with GA_STYLE_CALM */
    int         over_edge;   /* 1 = in this frame the player was launched over the edge of a wall. Counts as the top of the arc */

    /* Output */
    sp_output_t body;
    courier_t   courier;
    float       hip[2][3];   /* Where each cable leaves the gear: draw it from here */
    float       back[3];     /* Where the gas comes out */
    ga_mode_t   mode;
    float       mode_time;
    int         clip;        /* Newest clip, -1 = the walk */
    float       effort;      /* 1 = working its way up, big swings .. 0 = the usual .. -1 = on the way down, small and tucked */

    float       tug, brace;  /* 0..1: the winch hauls at the hips, strongest as it bites; the body gathers just before */

    /* Internal */
    int        ready;
    sp_track_t track;
    sp_state_t pose;
    float      yaw, last_yaw, turn, up[3], offset[3], lean, place, loose, pos[3];
    float      climb, arc, drive, lead; /* The slow trend of the height, the place in the swing, how much of the pose is ours, the leg in front (1 = right) */
    float      hold[2], point[2], hand[2][3], dir[2][3]; /* Hands: weight, 1 = pointing .. 0 = at the hip, place from the hips */
    float      wall_n[3], since_flip;
    ga_near_t  seen;            /* Surfaces of the last frame, */
    float      behind[GA_PLANES]; /* and how far each still stands back: limbs give way over a few frames */
    int        last_clip, side;
    uint32_t   seed;
    gk_deck_t  deck;
    gk_place_t trick_at;    /* The trick that waits for its moment, */
    float      trick_wait;  /* for how long (s), */
    float      trick_air;   /* and the time in the air it may take at most (s) */
    int        lines;       /* Bits of the hooks that held in the last frame */

    /* A slash (ga_slash). blade: 0 folded away .. 1 out; from the hand to the tip, in the world */
    float      slash, blade, blade_hand[3], blade_tip[3], blade_edge[3];
    int        slash_arm, slash_back;
} ga_state_t;

void        ga_init(ga_state_t* a, uint32_t seed);
/* Swings a short crescent blade that folds out of the forearm. The arm without a cable does it, forehand and backhand in turn. The legs and
 * the other arm go on as they were. Not calling it leaves everything exactly as without it. */
void        ga_slash(ga_state_t* a);
void        ga_cut(ga_state_t* a); /* After a teleport. ga_step also notices large jumps by itself */
const char* ga_mode_name(ga_mode_t mode);

/* Finds the surfaces around the body with six short rays. */
void ga_look_around(mg_raycast_fn_t raycast, void* ctx, const mg_state_t* s, ga_near_t* out);

/* aim_yaw: where the player looks, for a body that stands still. dt that is not a positive number changes nothing. `around` may be NULL. */
void ga_step(ga_style_t style, const mg_params_t* p, const mg_state_t* s, const ga_near_t* around, float aim_yaw, float dt, ga_state_t* a);

/* The gear itself as rounded cones, in addition to courier_parts(): a belt, two launchers and two gas bottles. Returns how many. */
int ga_gear_parts(const ga_state_t* a, courier_part_t* out);

/* The blade while it is out: at most GA_BLADE_PARTS. */
enum { GA_BLADE_PARTS = 8 };
int ga_blade_parts(const ga_state_t* a, courier_part_t* out);

#ifdef __cplusplus
}
#endif

#endif /* GEAR_ANIM_H */
