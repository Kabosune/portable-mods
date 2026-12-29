/*
 * aim_assist.h - Pure-C11 controller aim assist for any gun and camera.
 *
 * Three parts, all for the look stick only:
 *   slowdown  the stick turns the view slower while the aim is on a target
 *   follow    the view turns along with a share of the target's motion around you
 *   pull      while you aim down sights, the view closes in on the target's chest
 *
 * The host passes in the view, the stick's turn for this frame and the targets, and gets back the changed stick turn
 * plus a turn to add. Mouse, trackpad, touch and gyro look are never changed.
 *
 * Units: any length unit, as long as every length uses the same one (cfg.unit says how long an inch is in it), seconds,
 * degrees. Axes: any. Turns are [0] = yaw, + right and [1] = pitch, + up.
 *
 * Call asst_step() once per rendered frame with the real frame time. It walks long frames in short pieces, so the
 * result does not depend on the frame rate.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */
#ifndef AIM_ASSIST_H
#define AIM_ASSIST_H

#ifdef __cplusplus
extern "C" {
#endif

#define ASST_MAX_DT 0.25f /* longer frames are cut to this */

/* How far from the chest the aim-down-sights pull reaches, chosen by the weapon */
typedef enum asst_pull_class { ASST_PULL_NONE = 0, ASST_PULL_PRECISE, ASST_PULL_BROAD } asst_pull_class;

typedef struct asst_cfg {
    float strength;             /* 0 = off .. 1 = as in the game */
    float unit;                 /* one inch in the host's length unit: 0.0254 for meters */
    float slow_strength, follow_strength, pull_strength; /* each part on its own, times strength. 1 = as in the game, 0..2 */
    float area_scale;           /* size of all regions around a target, the pull's reach included. 1 = as in the game */

    /* Regions, as shares of the target's radius */
    float inner_scale;          /* slowdown: within this of the center, or of a point above or below it */
    float inner_offset;         /* how far above and below those points are */
    float outer_fast_scale;     /* the follow region grows up to this for a target that crosses fast */
    float fast_from, fast_to;   /* radii per second where that growth starts and ends */
    float keep_scale;           /* the target already held gets this much more room */

    /* Range */
    float min_size_hip_deg;     /* not aiming: the target must look at least this big (radius) */
    float max_size_ground_deg, max_size_air_deg, max_size_wall_deg; /* and never bigger than this */
    float view_limit_deg;
    float look_up_deg;          /* looking further up than this: no assist at all */
    float look_down_deg, look_fade_deg; /* looking further down: follow fades over look_fade_deg, then no assist */

    /* Slowdown */
    float slow_factor;
    float slow_hold_sec, slow_end_sec; /* after leaving the target: full until hold, gone at end */
    float cutoff_hip_deg, cutoff_aim_deg; /* the target crosses at least this fast (degrees in one second): the stick is let go
                                             when it tracks along. Below 0: never */

    /* Follow */
    float follow_share;
    float min_look, min_move;   /* stick needed */

    /* Aim-down-sights pull */
    float precise_inner, precise_outer, broad_inner, broad_outer; /* times the target's chest radius */
    float pull_limit_deg;
    float pull_again_sec;

    /* Which device is in use */
    float pointer_off_sec;      /* a clear mouse movement turns the assist off for this long */
    float pointer_counts;       /* what counts as clear */
} asst_cfg;

typedef struct asst_target {
    int   id;                   /* the same number every frame, 0 or more */
    int   visible;              /* an enemy, drawn, and with a clear line from the eye to center */
    float center[3];            /* middle of the body's collision box */
    float radius;               /* half the diagonal of that box */
    float velocity[3];
    float chest[3], chest_radius; /* the pull goes here. Radius 0: this target has no pull */
    float head[3], head_radius;   /* an aim already on the head is left alone */
} asst_target;

typedef struct asst_input {
    float dt_sec;
    float eye[3], velocity[3];  /* the player's, at the start of the frame like the targets */
    float forward[3], right[3], world_up[3]; /* where shots go (recoil included, spread not), and the axis yaw turns around */
    float view_pitch_deg;       /* how far up the player looks, without recoil */
    float fovy_deg;             /* vertical field of view now */
    int   aiming;               /* aiming down sights: from the start of zooming in until the start of zooming out */
    float zoom;                 /* 0 hip .. 1 fully aimed, straight in time */
    float pull_from, pull_to;   /* the part of the zoom the pull runs over */
    int   pull_class;           /* asst_pull_class */
    int   airborne, wallrunning;
    float stick_deg[2];         /* what the look stick would turn the view by this frame, after curve, sensitivity and zoom */
    float look, move;           /* how far the sticks are pushed, 0..1 */
    float pointer_counts;       /* mouse counts this frame, the larger axis. Other pointer-like looking belongs here too */
    int   blocked;              /* menu, death, a weapon without assist */
} asst_input;

typedef struct asst_state {
    int   id;                   /* target held, -1 = none */
    float since_inner_sec;      /* since the aim was last on a target */
    float pointer_wait_sec;
    float pointer_sum;
    int   stick_last;           /* the stick was used after the pointer */
    float zoom;                 /* last frame's */
    float since_zoom_sec;       /* since zoom last rose or was full */
    int   pull_id;              /* target of the running pull, -1 = none. It starts with the zoom-in or not at all */
    int   pull_idle;            /* it was already on the chest or head, so the pull only holds the target */
    float pull_radius;          /* outer radius it started with */
} asst_state;

typedef enum asst_region { ASST_NONE = 0, ASST_PULL_ONLY, ASST_OUTER, ASST_INNER } asst_region;

typedef struct asst_output {
    float stick_deg[2];         /* use this in place of the input's */
    float turn_deg[2];          /* and turn the view by this as well (follow + pull) */
    float follow_deg[2], pull_deg[2]; /* the two parts of turn_deg */
    float slow;                 /* factor on the stick right now, 1 = untouched */
    int   active;               /* the stick is in use and nothing blocks the assist */
    int   target;               /* id, or -1 */
    asst_region region;         /* where the aim is on that target */
    float outer_radius;         /* size of the follow region now */
} asst_output;

/* The values a player may change, for a settings page. Lengths are shown in meters (cfg.unit converts). Changing them
 * at any time is safe. cfg.strength is not in the list: it is the switch and overall slider. */
typedef enum asst_setting_id {
    ASSTS_SLOW = 0, ASSTS_FOLLOW, ASSTS_PULL, ASSTS_HIP_RANGE, ASSTS_AREA, ASSTS_SLOW_HOLD, ASSTS_SLOW_END,
    ASSTS_PRECISE_INNER, ASSTS_PRECISE_OUTER, ASSTS_BROAD_INNER, ASSTS_BROAD_OUTER, ASSTS_PULL_LIMIT, ASSTS_PULL_AGAIN,
    ASSTS_POINTER_OFF, ASSTS_COUNT
} asst_setting_id;
typedef struct asst_setting {
    const char *key, *label, *format, *help; /* format: printf with the unit, one double */
    float lo, hi;
    int   advanced;
} asst_setting;
const asst_setting *asst_info(int id); /* NULL for a bad id */
float asst_get(const asst_cfg *cfg, int id);
int   asst_set(asst_cfg *cfg, int id, float value); /* clamps; 0 and no change for a bad id or not a number */

void asst_defaults(asst_cfg *cfg, float unit); /* the game's values */
void asst_reset(asst_state *st);
/* Returns 0 with the stick unchanged when dt is not finite or <= 0. */
int  asst_step(const asst_cfg *cfg, asst_state *st, const asst_input *in, const asst_target *targets, int count, asst_output *out);

#ifdef __cplusplus
}
#endif
#endif /* AIM_ASSIST_H */
