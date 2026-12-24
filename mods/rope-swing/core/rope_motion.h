/*
 * rope_motion.h - What the body is doing, in the terms an animation layer needs.
 *
 * Read-only by design: it takes a const movement state and writes only its own struct, so nothing
 * here can change how the player moves. Leave the file out if you do not animate.
 *
 * Same frame and units as rope_swing.h. Call rs_motion_update() once after every rs_step().
 */

#ifndef ROPE_MOTION_H
#define ROPE_MOTION_H

#include "rope_swing.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum rs_action {
    RS_ACTION_STAND = 0,
    RS_ACTION_RUN   = 1,
    RS_ACTION_SLIDE = 2,
    RS_ACTION_RISE  = 3, /* In the air going up; see last_jump and release_reason for how it began */
    RS_ACTION_FALL  = 4,
    RS_ACTION_SWING = 5, /* See swing_part */
    RS_ACTION_WALL  = 6, /* In the air against a wall */
    RS_ACTION_COUNT = 7
} rs_action_t;

typedef enum rs_swing_part {
    RS_SWING_NONE   = 0,
    RS_SWING_CATCH  = 1, /* Line just caught */
    RS_SWING_DOWN   = 2,
    RS_SWING_BOTTOM = 3,
    RS_SWING_UP     = 4,
    RS_SWING_HANG   = 5  /* Hardly moving: top of the arc or hanging still */
} rs_swing_part_t;

typedef enum rs_wall_side {
    RS_WALL_NONE  = 0,
    RS_WALL_FRONT = 1,
    RS_WALL_LEFT  = 2,
    RS_WALL_RIGHT = 3,
    RS_WALL_BACK  = 4
} rs_wall_side_t;

/* Times count up in seconds. since_* start at RS_LONG_AGO and are capped there. */
#define RS_LONG_AGO 100.0f

typedef struct rs_motion {
    rs_action_t action;
    rs_action_t last_action;
    float       action_time;     /* In this action */

    /* Body */
    float facing_yaw_rad;        /* Smoothed heading of travel, same convention as cam_yaw_rad */
    float turn_rate;             /* rad/s, left positive: lean into turns */
    float climb_rad;             /* Flight angle, up positive */
    float speed;
    float speed_share;           /* speed / top speed setting */

    /* Swing */
    rs_swing_part_t swing_part;
    float swing_part_time;
    float swing_angle_rad;       /* 0 hanging straight down, positive ahead along the travel direction */
    float line_dir[3];           /* Unit, body to anchor. Keeps the last value after release */
    float line_length;           /* Body to anchor (m) */
    float line_load;             /* Pull on the arms in multiples of body weight, 0 = slack, smoothed */
    float line_slack;            /* Loose line (m) */

    /* What just happened */
    float               since_catch;
    float               since_release;
    rs_release_reason_t release_reason;
    float               release_quality;
    float               since_jump;
    rs_jump_kind_t      last_jump;
    float               since_land;
    rs_strength_t       land_strength;
    float               land_speed;

    /* Wall */
    int            wall_touching;
    rs_wall_side_t wall_side;    /* Seen from facing_yaw_rad */
    float          wall_normal[3];
    float          since_wall_hit;
    rs_strength_t  wall_strength;
    float          wall_speed;

    /* Air */
    float air_time;              /* Since leaving the ground, 0 on it */
    float fall_time;             /* Going down without a line, 0 otherwise */
    float fall_speed;            /* Downward m/s, never negative */
    float time_to_land;          /* Estimate for reaching out with the legs, RS_LONG_AGO when nothing is near */
} rs_motion_t;

void        rs_motion_init(rs_motion_t* motion);
/* dt <= 0 or non-finite changes nothing. */
void        rs_motion_update(const rs_params_t* params, const rs_state_t* state, float dt, rs_motion_t* motion);
const char* rs_action_name(rs_action_t action);
const char* rs_swing_part_name(rs_swing_part_t part);

#ifdef __cplusplus
}
#endif

#endif /* ROPE_MOTION_H */
