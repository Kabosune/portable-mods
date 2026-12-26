// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing.h - Pure-C11 web swinging: aiming, rope, release, air steering, skids and the swing camera.
 *
 * Ported from Web Shooters 0.1.1 (Kabosune/oot-remake-modding, mods/web-shooters/src/swing.c), which is
 * itself a port of GTA-6-Webshooters by dreddsy (https://github.com/dreddsy/GTA-6-Webshooters, commit
 * 59bf974eae3ba79d773db172b80ae48ead9f6e52, GPL-3.0). The feel and every default value are 0.1.1's.
 *
 * LICENCE: GPL-3.0-only, unlike the MIT modules next to it. See mods/web-swing/LICENSE and README.md.
 *
 * Coordinate frame of everything public: right-handed Z-up in meters (matching qm_physics.h and
 * grapple_physics.h 1:1)
 *   +X = Right, +Y = Forward, +Z = Up (camera yaw 0)
 *   Player positions are at the FEET.
 *
 * The solver itself runs in the original's right-handed Y-up frame. The boundary conversion only moves
 * components and flips one sign, so it is exact for every float:
 *   solver (x, y, z) = public (X, Z, -Y)      public (X, Y, Z) = solver (x, -z, y)
 *
 * No OS, engine or allocation. The host supplies rays, input, delta time and player state.
 */

#ifndef WEB_SWING_H
#define WEB_SWING_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Positions, directions and speeds with a component at or beyond this are treated like NaN / Inf. */
#define WS_COORD_LIMIT 1.0e9f

typedef enum ws_mode {
    WS_OFF   = 0, /* web shooters are off */
    WS_READY = 1, /* on, the host moves the player */
    WS_SWING = 2, /* on a web */
    WS_AIR   = 3, /* flying, no web */
    WS_SKID  = 4  /* sliding out a fast landing */
} ws_mode_t;

/* What a ray should collide with. */
typedef enum ws_ray_kind {
    WS_RAY_SOLID  = 1, /* anything the player's body collides with */
    WS_RAY_TARGET = 2  /* anything a web can stick to */
} ws_ray_kind_t;

typedef struct ws_raycast_hit {
    float    point[3];
    float    normal[3]; /* out of the surface */
    uint64_t actor;     /* 0 = fixed world, else the host's id of a movable actor */
} ws_raycast_hit_t;

/*
 * Nearest hit on the segment from -> to, never the player. Returns 1 and fills out_hit, or 0.
 * A segment rather than origin + direction + distance: turning one into the other rounds, and that would
 * already differ from 0.1.1.
 */
typedef int (*ws_raycast_fn_t)(
    const float       from[3],
    const float       to[3],
    ws_ray_kind_t     kind,
    ws_raycast_hit_t* out_hit,
    void*             user_ctx);

/* A point between world space and an actor's own space. Return 0 when the actor is gone. */
typedef int (*ws_actor_point_fn_t)(uint64_t actor, const float in[3], float out[3], void* user_ctx);

/*
 * ws_params_defaults() = 0.1.1. In the first six 1 is the default; out-of-range values are clamped, non-finite ones count as 1.
 * The last four are new. There 0 is the default too, so a host that fills in only the first six keeps 0.1.1's feel.
 */
/* top_speed from here on is no limit any more, only WS_MAX_SPEED, which holds for every setting (at scale 1) */
#define WS_MAX_SPEED    120.0f
#define WS_NO_TOP_SPEED (WS_MAX_SPEED / 21.0f)

typedef struct ws_params {
    float scale;    /* 0.2..3   size of the world: lengths, speeds and accelerations; counts once on foot */
    float range;    /* 0.25..3  how far a web reaches */
    float strength; /* 0.25..3  steering and reeling */
    float gravity;  /* 0.25..3  while the module holds the player */
    float wait;     /* 0..3     pause from one web to the next (1 = 1.5 s) */
    float camera;   /* 0..2     swing camera, 0 = off */

    float top_speed; /* 0.25..WS_NO_TOP_SPEED  the level speed that steering can reach, 1 = 21 m/s; 0 or less = 1 */
    float accel;     /* 0.25..5  how hard the stick pushes, on a web and in the air, on top of strength; without the reel. 0 or less = 1 */
    float drag;      /* 0..1     air resistance, growing with the square of the speed: at 21 m/s it takes this share of it a second. 0 = none */
    float carry;     /* 0..1     what a swing brings above top_speed: 0 = cut off at once, as in 0.1.1; 0.5 = halved every 0.17 s; 1 = kept */
} ws_params_t;

typedef struct ws_input {
    float dt_sec;           /* real time since the last step; <= 0 or non-finite = paused */
    float pos[3];           /* player feet, as the host has them */
    float vel[3];
    float fwd[3];
    float body_height_m;    /* 1.8 = the original's body */
    float cam_pos[3];       /* the host's own camera, WITHOUT the last cam_offset */
    float cam_fwd[3];
    float cam_right[3];
    float cam_up[3];
    float cam_fov_y_rad;    /* vertical */
    float stick_right;      /* -1..1 */
    float stick_forward;    /* -1..1 */
    int   fire_held;        /* hold = stay on the web, let go = release */
    int   jump_pressed;     /* rising edge: jumps off a skid */
    int   toggle_pressed;   /* rising edge: web shooters on / off */
    int   cam_toggle_pressed; /* rising edge: swing camera on / off */
    int   allowed;          /* 0 in cutscenes, menus, vehicles, water, death ...: lets go at once */

    ws_raycast_fn_t     raycast;
    ws_actor_point_fn_t actor_to_world; /* both may be NULL: movable actors then count as walls */
    ws_actor_point_fn_t actor_to_local;
    void*               host_ctx;
} ws_input_t;

typedef enum ws_event {
    WS_EV_EQUIP       = 1,
    WS_EV_UNEQUIP     = 2,
    WS_EV_FIRE        = 4,
    WS_EV_SWING_START = 8,
    WS_EV_CANNOT      = 16, /* fired, nothing to hold on to */
    WS_EV_RELEASE     = 32,
    WS_EV_LAND        = 64,
    WS_EV_HIT         = 128, /* flew into something */
    WS_EV_ATTACH      = 256  /* the web reaches its anchor, 0.09 s after the shot */
} ws_event_t;

typedef enum ws_release_reason {
    WS_RELEASE_NONE = 0,
    WS_RELEASE_LET_GO,
    WS_RELEASE_TAP,        /* held for less than 0.3 s: straight up */
    WS_RELEASE_ACTOR_GONE,
    WS_RELEASE_WALL,       /* dragged into a wall by an actor */
    WS_RELEASE_TOO_LONG,
    WS_RELEASE_ON_GROUND
} ws_release_reason_t;

/* Why the player was last given back to the host. */
typedef enum ws_return_reason {
    WS_RETURN_NONE = 0,
    WS_RETURN_LANDED,
    WS_RETURN_SKID_OVER,
    WS_RETURN_STUCK,
    WS_RETURN_NOTHING_BELOW,
    WS_RETURN_MOVED_BY_HOST,
    WS_RETURN_NOT_ALLOWED,
    WS_RETURN_BAD_NUMBERS
} ws_return_reason_t;

typedef struct ws_output {
    ws_mode_t mode;
    int   holds_player;     /* 1: the host must use pos / vel / fwd / up this step */
    int   safe_fall;        /* 1: no fall damage now */
    float pos[3];           /* feet */
    float vel[3];           /* on the step the player is given back: what to leave with */
    float fwd[3];
    float up[3];            /* leans with the web */

    int   web_on;
    float web_from[3];      /* about at the raised hand */
    float web_anchor[3];
    float web_normal[3];
    float web_center[3];    /* the point the swing really turns around */
    float web_length_m;     /* rope length from the center; shortens while reeling */
    float web_age_sec;
    int   web_hand;         /* 0 right, 1 left */
    int   web_towing;       /* pulled along behind an actor */

    int   aim_ok;           /* a web would stick at aim, and the pause is over */
    float aim[3];

    uint32_t events;        /* ws_event_t bits of this step */
    float event_pos[3];     /* of the most telling one */
    float event_normal[3];
    ws_release_reason_t last_release;
    ws_return_reason_t  last_return;

    float arc_deg;          /* on a web: -90 start, 0 bottom, 90 end */
    float ground_m;         /* while held: feet to ground, large = nothing below */

    int   cam_on;
    float cam_offset[3];    /* add to the host's camera; already kept out of walls */
    float cam_fov_offset_rad;
} ws_output_t;

/* One step's happenings for ws_state_t.show. */
typedef enum ws_cue {
    WS_CUE_EQUIP,   /* put on, on foot */
    WS_CUE_HOLSTER, /* taken off, on foot */
    WS_CUE_DROP,    /* taken off on a web: the web is gone */
    WS_CUE_THROW,
    WS_CUE_WALL,
    WS_CUE_SKID,    /* a landing that turns into a skid */
    WS_CUE_JUMP,    /* off the skid */
    WS_CUE_RELEASE,
    WS_CUE_BACK     /* given back to the host */
} ws_cue_t;
#define WS_MAX_CUES 16

/* Solver-frame vector (Y-up, meters / scale). */
typedef struct ws_vec3 {
    float x, y, z;
} ws_vec3_t;

/*
 * One player. Plain data without pointers: copy it to snapshot, keep one per player. The fields belong to
 * the solver (Y-up, meters / scale); read ws_output_t instead.
 */
typedef struct ws_state {
    double now;
    float  scale, body_k, mid; /* mid = feet to the middle of the body */
    int    on, held;
    ws_mode_t mode;
    ws_vec3_t p, v, fwd, up;   /* p = the middle of the body */

    int web_on;
    struct {
        ws_vec3_t p, n, c;     /* anchor, wall normal, swing center */
        float     r;           /* length */
        double    t;
        int       hand;
        uint64_t  actor;
        ws_vec3_t local, va;   /* the spot on the actor and its speed */
        int       va_known, tow, gone, hit;
        int       calm;        /* the first swing is over */
        double    calm_t;
        int       dir_known;
        ws_vec3_t dir;
    } web;

    int       aim_ok, aim_n;
    ws_vec3_t aim_p, aim_nrm;
    uint64_t  aim_actor;

    int    hand;
    float  cap, ground, floor, rot_t, deg;
    int    drag, jump, slow;
    double slow_t, hit_t, last_detach, shot_t, safe_until;
    int    hit_known, detach_known, shot_known, safe, fire_was, used;

    ws_vec3_t still_p, last_out;
    double    still_t, void_t;
    int       in_void, moved;
    int       late_jump, late_toggle, late_camera;

    int       cam_known;
    ws_vec3_t cam_base, cam_f, cam_r, cam_u;
    float     cam_base_fov;
    int       cam_wanted, cam_on, cam_rel_known, boost;
    float     cam_w, cam_fov, boost_len, boost_far;
    ws_vec3_t cam_v, cam_off, cam_him, cam_rel, cam_rest;
    double    boost_t;

    uint32_t  events;
    int       ev_rank;
    ws_vec3_t ev_pos, ev_normal;
    ws_release_reason_t last_release;
    ws_return_reason_t  last_return;

    /*
     * For the layers that show the swing (anim/, fx/): what happened in the last step, and a few numbers it
     * was decided by. The solver writes this and never reads it, so nothing here can change the movement.
     */
    struct {
        uint8_t   cue[WS_MAX_CUES];  /* ws_cue_t, in the order they happened */
        int       cues;
        int       ran, blocked;      /* 0: paused, no time passed; 1: the player was not free, or there is no camera */
        float     roll, lean;        /* degrees: the web to the side (right > 0), the web from straight up */
        float     steer;             /* 0..1, how far the stick is pushed */
        float     throw_rise, throw_ground, throw_speed; /* the last throw: anchor above the player, ground below, level speed */
        int       throw_flying;      /* thrown while flying or skidding */
        float     arc;               /* the last release: place on the arc in degrees */
        int       over_edge, plain, hand;
        ws_vec3_t from, to, vel, normal; /* the strand that came loose, and the speed its free end had */
        double    released;
    } show;
} ws_state_t;

void ws_params_defaults(ws_params_t* out_params);

/* Everything off, swing camera wanted. Call once per player and after loading. */
void ws_state_init(ws_state_t* state);

/* One frame. params may be NULL (defaults). Without state, input or output it does nothing. */
void ws_step(const ws_params_t* params, const ws_input_t* input, ws_state_t* state, ws_output_t* out);

const char* ws_mode_name(ws_mode_t mode);
const char* ws_release_reason_name(ws_release_reason_t reason);
const char* ws_return_reason_name(ws_return_reason_t reason);

#ifdef __cplusplus
}
#endif

#endif /* WEB_SWING_H */
