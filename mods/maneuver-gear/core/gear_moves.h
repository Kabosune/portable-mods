// SPDX-License-Identifier: MIT
/*
 * gear_moves.h - What Maneuver Gear does on top of the flight in maneuver_gear.h: a tap boost, a
 * rush that carries speed along the floor from jump to jump, a launch over the edge of a wall,
 * a tow behind vehicles, a wall kick that needs no touch, and a cinematic camera.
 *
 * Call gm_step instead of mg_step, with the same settings, input and state. The flight itself is
 * not changed: Maneuver Gear Classic is mg_step alone. Same frame (Z-up meters), same rules: no
 * allocation, no globals, no OS. C11.
 *
 * The tap boost, the skid with its jump, the edge launch, the tow and the camera come from Web Swing (MIT, Copyright (c) 2026
 * Web Swing contributors). See ../LICENSE and the credits in ../README.md.
 */

#ifndef GEAR_MOVES_H
#define GEAR_MOVES_H

#include "maneuver_gear.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Settings -------------------------------------------------------------------------- */

typedef struct gm_params {
    /* Tap boost */
    int   tap_on;
    float tap_time;      /* s from firing a hook to letting go that still count as a tap */
    float tap_lift;      /* m/s: a tap raises the upward speed to at least this */
    float tap_wait;      /* s from one boost to the next. Longer by itself where the boost would still be climbing */
    float tap_push;      /* m/s a tap adds toward where you look, if you move that way. Up to the gear's top speed. 0 = only up */

    /* Rush */
    int   rush_on;
    float rush_grace;    /* s after a fast landing before the skid starts to slow down */
    float rush_buffer;   /* s a jump pressed before touchdown is remembered */
    float rush_jump;     /* m/s upward for a jump out of a fast landing or skid */
    float skid_friction; /* 1/s: share of speed the skid loses */
    int   rush_hold;     /* 1 = holding jump keeps hopping while you are fast */

    /* Letting go */
    int   edge_on;
    float edge_height;   /* m: how far above you the top of the wall may be */
    float edge_speed;    /* m/s ahead over the edge at least. More if you came with more */
    int   trick_on;      /* Only for the body: gm_step does not look at it. Hand it to ga_state_t.tricks */

    /* Vehicles */
    int   tow_on;
    float tow_length;    /* m of cable behind a vehicle, once it is reeled in */

    /* Wall kick */
    int   kick_on;       /* 0 = the gear's own: only while you touch the wall, and with no hook out */
    float kick_reach;    /* m from the body to a wall that can be kicked. Up to 1.5 m more at high speed */

    /* Training machines */
    int   seek_on;       /* Hooks like machines (gm_vehicle_t.round) near the crosshair, and hold on their plate's side */

    /* Camera */
    int   camera_on;
    float camera_move;   /* 0..1.5: how far it falls back, leans and rises */
    float camera_wide;   /* 0..1.5: how much the view widens with speed */
    float camera_kick;   /* 0..1.5: the pull back when a hook catches or lets go */
} gm_params_t;

typedef enum gm_group { GM_GROUP_TAP = 0, GM_GROUP_RUSH = 1, GM_GROUP_CAMERA = 2, GM_GROUP_RELEASE = 3, GM_GROUP_TOW = 4, GM_GROUP_KICK = 5, GM_GROUP_SEEK = 6, GM_GROUP_COUNT = 7 } gm_group_t;

/* One menu row, like mg_setting_t. */
typedef struct gm_setting {
    const char* key;
    const char* label;
    const char* unit;
    const char* help;
    int         toggle;  /* The field is an int, 0 or 1 */
    gm_group_t  group;
    size_t      offset;  /* Into gm_params_t */
    float       min_value, max_value;
} gm_setting_t;

const gm_setting_t* gm_settings(int* out_count);
float gm_setting_get(const gm_params_t* params, const gm_setting_t* setting);
void  gm_setting_set(gm_params_t* params, const gm_setting_t* setting, float value); /* Clamps */
void  gm_params_defaults(gm_params_t* out_params);
void  gm_params_sanitize(gm_params_t* params); /* Clamps; non-finite values become the default */

/* ---- Movement -------------------------------------------------------------------------- */

typedef enum gm_event {
    GM_EVENT_TAP_BOOST = 1 << 0,
    GM_EVENT_SKID      = 1 << 1, /* A landing fast enough to skid */
    GM_EVENT_RUSH_JUMP = 1 << 2, /* A jump that carried that speed on; chain counts them */
    GM_EVENT_HOOK_OUT  = 1 << 3, /* A hook caught during a skid and lifted you off with your speed */
    GM_EVENT_EDGE      = 1 << 4, /* Let go against a wall: on the way over its top */
    GM_EVENT_TOW       = 1 << 5, /* A hook caught a vehicle and tows you */
    GM_EVENT_TOW_OUT   = 1 << 6  /* Off it with the speed, by a jump or by a hook somewhere else */
} gm_event_t;

/* Something that drives and can be hooked: a box. All of it is as it is at the start of the step; gm_step moves it on by vel. */
typedef struct gm_vehicle {
    int   id;            /* Not 0, and the same for as long as it exists */
    float pos[3];        /* The middle of its floor */
    float yaw;           /* 0 = its front faces +Y, like the camera */
    float half[3];       /* m: half its width, length and height */
    float vel[3];
    int   hold;          /* 1 = never tows: a hook in it holds and swings you like any other, and goes along with it */
    float round;         /* m: radius of an upright round body with its weak side to the back; 0 = just a box. For seek_on */
} gm_vehicle_t;

/* The host's list, for this step only. One that is missing the next time is gone, and its hook lets go. Leave vehicles out of
   the raycasts: a building between you and one ends the tow. */
typedef struct gm_traffic { const gm_vehicle_t* vehicle; int count; } gm_traffic_t;

/* Plain data without pointers. Lives beside mg_state_t. */
typedef struct gm_state {
    uint32_t events;     /* gm_event_t bits of this gm_step */
    int      chain;      /* Fast jumps in a row. 0 once a skid has run out or a hook has caught */
    float    tap_wait;   /* s until the next boost */
    float    skid_time;  /* s since the fast landing, while on the ground */

    int      towed_by;   /* id of the vehicle that tows you, 0 = none */
    int      vehicle[2]; /* id of the vehicle each hook is in or on its way to, 0 = none */
    int      aim_vehicle; /* id of the one a hook would catch right now, 0 = none, */
    float    aim_spot[3]; /* and where */

    int      under;       /* Set by the host, if it likes: id of the vehicle right under the crosshair (gm_under), 0 = none. It comes before all beside it */

    int      kick_ready; /* 1 = a press of jump now kicks off a wall. With a hook out: a short press, a long one reels */
    float    kick_normal[3]; /* Of that wall */

    /* Internal */
    float kick_level, kick_look, kick_seen, kick_left, kick_age, kick_last[2], kick_came[2]; /* The wall's place along its normal; s: to the next look, since it was in reach, a press still counts, since a press with a hook out; the last wall kicked; the speed at that press */
    int   kick_tap, kick_count;
    float tow_length, blocked, local[2][3], aim_local[3];
    float jump_buffer, carry, hook_age[2];
    int   jump_mine, tapped[2];
    float edge_time;     /* Edge launch: s left to get over it, 0 = none */
    float edge_top, edge_go, edge_dir[2], edge_side[2], edge_at; /* Height of the edge, speed ahead beyond it, way over it, speed along it, where along that way to rise */
} gm_state_t;

void gm_state_init(gm_state_t* state);

/*
 * Advance one frame: mg_step with the tap boost, the rush, the edge launch, the tow and the wall kick. Takes
 * exactly what mg_step takes, and with all of them turned off gives exactly what it gives.
 * jump_held: the jump button is down (rush_hold). traffic: what drives around, or NULL. gear_in and gear_out may alias.
 */
void gm_step(const gm_params_t* params, const mg_params_t* gear_params, const mg_input_t* input, int jump_held,
             const gm_traffic_t* traffic, gm_state_t* state, const mg_state_t* gear_in, mg_state_t* gear_out);

/* The vehicle that a look from `eye` along `dir` (length 1) meets first, 0 = none. For gm_state_t.under, where different kinds of vehicles
   get close to each other. Buildings are not looked at */
int gm_under(const gm_traffic_t* traffic, const float eye[3], const float dir[3]);

/* 0..1: how far the next tap boost has come. 1 = a tap gives one now */
float gm_tap_ready(const gm_params_t* params, const mg_params_t* gear_params, const gm_state_t* state);

/* ---- Camera ---------------------------------------------------------------------------- */

typedef struct gm_camera {
    /* Output: add to the camera position along the view, and scale the vertical field of view */
    float back;          /* m, 0 or less: along the view direction */
    float side;          /* m to the right */
    float up;            /* m */
    float fov_scale;     /* 1 or more */

    /* Internal */
    float vel[3], blend, lean[3], kick, kick_size, kick_time, kick_long;
    int   hooked[2];
} gm_camera_t;

void gm_camera_init(gm_camera_t* camera);

/* Once per rendered frame, after gm_step. Reads the gear state only. `hook_events`: every hook event since the last call. */
void gm_camera_step(const gm_params_t* params, const mg_params_t* gear_params, const mg_state_t* gear, uint32_t hook_events,
                    float cam_yaw_rad, float dt_sec, gm_camera_t* camera);

#define GM_KICK_MAX 2.2f /* m: the most a kick pulls back at camera_kick 1, however many hooks catch and let go */

#ifdef __cplusplus
}
#endif

#endif /* GEAR_MOVES_H */
