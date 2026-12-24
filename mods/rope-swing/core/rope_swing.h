/*
 * rope_swing.h - Swing from buildings, walls and ledges on a line.
 *
 * Coordinate frame: right-handed Z-up in meters (matching qm_physics.h and grapple_physics.h)
 *   +X = Right (at cam_yaw_rad = 0)
 *   +Y = Forward (at cam_yaw_rad = 0)
 *   +Z = Up
 *   cam_yaw_rad = 0 faces +Y; positive yaw rotates counter-clockwise around +Z.
 *   cam_pitch_rad is positive looking up.
 *
 * The host supplies raycasts, input, delta time and player state, and receives movement and
 * events. Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef ROPE_SWING_H
#define ROPE_SWING_H

#include "rope_line.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Settings -------------------------------------------------------------------------- */

typedef enum rs_preset_id {
    RS_PRESET_RELAXED = 0, /* Default: easy, floaty, forgiving */
    RS_PRESET_LIVELY  = 1, /* Quicker everywhere, still easy */
    RS_PRESET_HEAVY   = 2, /* Little help: speed comes from height and timing */
    RS_PRESET_SWIFT   = 3, /* Long lines and high speed */
    RS_PRESET_ROCKET  = 4, /* Very fast */
    RS_PRESET_CUSTOM  = 5, /* Starts from Relaxed; the host keeps the player's values */
    RS_PRESET_COUNT   = 6
} rs_preset_id_t;

typedef enum rs_anchor_mode {
    RS_ANCHOR_AUTO  = 0, /* Search around the look direction */
    RS_ANCHOR_AIMED = 1  /* Only what the player points at, with a little forgiveness */
} rs_anchor_mode_t;

/* Every field is listed with label, unit, range and help text in rs_settings(). */
typedef struct rs_params {
    /* Main */
    float top_speed;        /* m/s: pushing fades out here, extra air drag fades in above */
    float acceleration;     /* m/s^2 from the move stick on the line (about half in free air) */
    float air_resistance;   /* 0..1: share of speed lost per second at top speed */
    float gravity;          /* m/s^2 */
    float line_reach;       /* m */
    float steering;         /* deg/s the swing direction turns toward the move stick */
    float swing_depth;      /* 0..1: how readily flight bends down into the arc */
    float release_boost;    /* m/s added by a well-timed release */
    int   toggle_swing;     /* 0 = hold to swing, 1 = press to swing, press again to let go */
    int   anchor_mode;      /* rs_anchor_mode_t */

    /* Advanced: line */
    float ground_clearance; /* m kept under the feet at the bottom of a swing */
    float line_shorten;     /* 0..0.6: share of the line reeled in during a swing */
    float reel_speed;       /* m/s */
    float momentum_kept;    /* 0..1: share of falling speed the line turns into swing speed */
    float street_centering; /* 0..1: 0 = hang under the anchor, 1 = swing straight ahead */
    float line_jump;        /* m/s upward for jumping off the line */
    float search_width;     /* deg to each side of the look direction */
    int   auto_release;     /* 1 = let go when the player rises over the anchor */

    /* Advanced: body */
    float air_steering;     /* deg/s the flight direction turns toward the move stick */
    float run_speed;        /* m/s */
    float jump_speed;       /* m/s */
    float wall_kick;        /* m/s away from a wall for jumping off it, 0 = off */
    float slide_friction;   /* m/s^2 lost while sliding after a fast landing */
    float camera_help;      /* 0..1: how strongly the camera drifts toward the travel direction */
} rs_params_t;

typedef enum rs_setting_kind  { RS_SETTING_FLOAT = 0, RS_SETTING_TOGGLE = 1, RS_SETTING_CHOICE = 2 } rs_setting_kind_t;
typedef enum rs_setting_group { RS_GROUP_MAIN = 0, RS_GROUP_LINE = 1, RS_GROUP_BODY = 2, RS_GROUP_COUNT = 3 } rs_setting_group_t;

/* One menu row. Hosts can build the whole menu, config file and range tests from this table. */
typedef struct rs_setting {
    const char*        key;     /* Stable config key */
    const char*        label;   /* Player-facing name */
    const char*        unit;    /* "" when the value has none */
    const char*        help;    /* One line */
    rs_setting_kind_t  kind;
    rs_setting_group_t group;
    size_t             offset;  /* Into rs_params_t: float, or int for toggles and choices */
    float              min_value;
    float              max_value;
    const char*        choices; /* RS_SETTING_CHOICE: names separated by '|' */
} rs_setting_t;

const rs_setting_t* rs_settings(int* out_count);
float rs_setting_get(const rs_params_t* params, const rs_setting_t* setting);
void  rs_setting_set(rs_params_t* params, const rs_setting_t* setting, float value); /* Clamps */

const char* rs_preset_name(rs_preset_id_t preset);
const char* rs_preset_key(rs_preset_id_t preset);
const char* rs_preset_help(rs_preset_id_t preset);
int         rs_preset_from_name(const char* name, rs_preset_id_t* out_preset);
void        rs_params_defaults(rs_preset_id_t preset, rs_params_t* out_params);
/* Clamp every field to its range; non-finite values become the Relaxed value. */
void        rs_params_sanitize(rs_params_t* params);

/* ---- Host callbacks -------------------------------------------------------------------- */

typedef struct rs_raycast_hit {
    int   hit;
    float point[3];
    float normal[3];
    float distance_m;
} rs_raycast_hit_t;

/* `dir` is unit length. Return nonzero and fill `out_hit` on a hit. */
typedef int (*rs_raycast_fn_t)(
    const float       origin[3],
    const float       dir[3],
    float             max_dist_m,
    rs_raycast_hit_t* out_hit,
    void*             user_ctx);

typedef struct rs_anchor {
    float point[3];   /* Where the line sticks (draw it to here) */
    float normal[3];
    float pivot[3];   /* What the body really swings around, see street_centering */
    float score;      /* Higher is better; built-in scores are roughly -2..+4 */
    int   host_owned; /* 1 = from the host's own anchor hook: no surface checks are made */
} rs_anchor_t;

struct rs_input;
struct rs_state;

/*
 * Optional: offer your own anchor (a hook point, a moving crane...). Fill `point` and return 1 to
 * use it, 0 to fall through to the built-in search, -1 for "no anchor this time".
 * `pivot` starts as NaN; leave it alone to use `point` with street_centering applied.
 */
typedef int (*rs_anchor_fn_t)(const struct rs_input* input, const float body[3], rs_anchor_t* out_anchor, void* user_ctx);

/* Optional: change the score of a built-in candidate. Return a value below -100 to reject it. */
typedef float (*rs_score_fn_t)(const rs_anchor_t* candidate, void* user_ctx);

typedef enum rs_event {
    RS_EVENT_ATTACHED = 1 << 0,  /* Line caught: state.anchor */
    RS_EVENT_MISSED   = 1 << 1,  /* Nothing in reach: state.miss_point. Sent once per press */
    RS_EVENT_RELEASED = 1 << 2,  /* Line let go: state.release_reason */
    RS_EVENT_LAUNCHED = 1 << 3,  /* Release was well timed: state.launch_quality 0..1 */
    RS_EVENT_BOTTOM   = 1 << 4,  /* Passed the lowest point of a swing */
    RS_EVENT_JUMPED   = 1 << 5,  /* state.jump_kind */
    RS_EVENT_LANDED   = 1 << 6,  /* state.impact_speed, state.land_strength */
    RS_EVENT_SLIDING  = 1 << 7,  /* Landed fast enough to slide */
    RS_EVENT_WALL_HIT = 1 << 8   /* state.wall_speed, state.wall_strength, state.wall_normal */
} rs_event_t;

/* How hard a landing or wall hit was. Only the speed straight into the surface counts. */
typedef enum rs_strength { RS_STRENGTH_NONE = 0, RS_STRENGTH_LIGHT = 1, RS_STRENGTH_FIRM = 2, RS_STRENGTH_HARD = 3 } rs_strength_t;
#define RS_WALL_FIRM 6.0f  /* m/s into the wall: brace with arms and legs */
#define RS_WALL_HARD 15.0f
#define RS_LAND_FIRM 9.0f  /* m/s downward */
#define RS_LAND_HARD 20.0f

typedef enum rs_jump_kind { RS_JUMP_NONE = 0, RS_JUMP_GROUND = 1, RS_JUMP_LINE = 2, RS_JUMP_WALL = 3 } rs_jump_kind_t;

/* Optional: called the moment an event happens. The same bits are in state.events afterwards. */
typedef void (*rs_event_fn_t)(rs_event_t event, const struct rs_state* state, void* user_ctx);

/* ---- Step ------------------------------------------------------------------------------ */

typedef struct rs_input {
    float dt_sec;
    float pos[3];           /* Player feet position */
    float vel[3];           /* Player velocity after the host's own collision */
    float wish_forward;     /* -1..+1 (W=+1, S=-1) */
    float wish_right;       /* -1..+1 (D=+1, A=-1) */
    float cam_yaw_rad;
    float cam_pitch_rad;
    int   swing_held;
    int   swing_pressed;    /* Rising edge, for taps shorter than a frame */
    int   jump_held;
    int   jump_pressed;     /* Rising edge */
    int   looking;          /* Player is moving the camera: camera help waits */
    int   on_ground;        /* 1/0 from the host, or -1 to let the core find the floor by raycast */
    float wall_speed;       /* Optional: speed the host's own collision took out against a wall since */
    float wall_normal[3];   /* the last step (m/s), and that wall's normal. 0 = none. vel is without it */
    int   safety_abort;     /* Death, vehicle, cutscene, mode switch: drop the line, change nothing else */

    rs_raycast_fn_t raycast;     void* raycast_ctx;
    rs_anchor_fn_t  anchor_hook; void* anchor_ctx;  /* Optional */
    rs_score_fn_t   score_hook;  void* score_ctx;   /* Optional */
    rs_event_fn_t   event_hook;  void* event_ctx;   /* Optional */
} rs_input_t;

typedef enum rs_phase {
    RS_GROUND = 0,
    RS_SLIDE  = 1,
    RS_AIR    = 2,
    RS_SWING  = 3
} rs_phase_t;

typedef enum rs_release_reason {
    RS_RELEASE_NONE      = 0,
    RS_RELEASE_BUTTON    = 1,
    RS_RELEASE_JUMP      = 2,
    RS_RELEASE_OVER_TOP  = 3,
    RS_RELEASE_BLOCKED   = 4, /* Something got between player and anchor */
    RS_RELEASE_NO_ANCHOR = 5, /* The surface is gone */
    RS_RELEASE_ABORT     = 6
} rs_release_reason_t;

typedef struct rs_state {
    /* Output: move the player by move_delta (or to pos), then keep vel */
    float pos[3];
    float vel[3];
    float move_delta[3];
    float camera_yaw_delta_rad; /* Add to the camera yaw */
    rs_phase_t phase;

    /* Line, for drawing and for hosts that want the raw state */
    rl_line_t   line;
    rs_anchor_t anchor;

    /* Events of this step (rs_event_t bits) and their details */
    uint32_t            events;
    rs_release_reason_t release_reason;
    float               launch_quality;
    float               impact_speed;  /* Landing: downward speed */
    rs_strength_t       land_strength;
    rs_jump_kind_t      jump_kind;     /* Last jump */
    float               wall_speed;    /* Last wall hit: speed straight into it */
    rs_strength_t       wall_strength;
    float               wall_normal[3];
    float               miss_point[3];

    /* Telemetry */
    float speed;
    float swing_time_sec;
    float height_above_ground; /* Last known, large when nothing is below */

    /* Internal */
    int   initialized;
    int   on_ground;
    int   wants_line;
    int   press_open;
    int   miss_sent;
    int   prev_swing_held;
    float search_timer;
    float regrab_timer;
    float blocked_timer;
    float lost_timer;
    float ground_probe_timer;
    float coyote_timer;
    float jump_buffer_timer;
    float ground_lock_timer;
    float boost_timer;
    float boost_accel[3];
    float look_idle_sec;
    float wall_event_timer;
    float wall_timer;          /* > 0 while touching a wall (wall_normal), with a little grace */
    float wall_kick_timer;
    float jump_charge;         /* 0..1 strength of the next line jump or wall kick; falling refills it */
    float base_length;
    float floor_z;
    float prev_vertical_speed;
} rs_state_t;

void        rs_state_init(rs_state_t* state);
const char* rs_phase_name(rs_phase_t phase);
const char* rs_release_reason_name(rs_release_reason_t reason);

/*
 * The anchor the player would get right now, for a reticle or marker. Uses a few dozen rays:
 * call it at about 10 Hz. Returns 1 when there is one.
 */
int rs_find_anchor(const rs_params_t* params, const rs_input_t* input, rs_anchor_t* out_anchor);

/*
 * Advance one frame. Split internally into steps of at most 1/240 s, so 30, 60 and 120 fps give
 * the same motion. dt <= 0 or non-finite changes nothing; dt above 0.1 s is treated as 0.1 s.
 * `in_state` and `out_state` may alias.
 */
void rs_step(const rs_params_t* params, const rs_input_t* input, const rs_state_t* in_state, rs_state_t* out_state);

/* Body point the line pulls on, above the feet (m) */
#define RS_BODY_HEIGHT 1.1f
#define RS_BODY_RADIUS 0.35f

#ifdef __cplusplus
}
#endif

#endif /* ROPE_SWING_H */
