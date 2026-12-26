// SPDX-License-Identifier: MIT
/*
 * maneuver_gear.h - Two hooks on cables, a winch and gas: fly between tall things at speed.
 *
 * Coordinate frame: right-handed Z-up in meters (the same as rope_swing.h and qm_physics.h)
 *   +X = Right (at cam_yaw_rad = 0)
 *   +Y = Forward (at cam_yaw_rad = 0)
 *   +Z = Up
 *   cam_yaw_rad = 0 faces +Y; positive yaw rotates counter-clockwise around +Z.
 *   cam_pitch_rad is positive looking up.
 * Pairs: [0] is left, [1] is right.
 *
 * The host supplies raycasts, input, delta time and player state, and receives movement and
 * events. Zero OS or third-party dependencies, no allocation, no globals. C11.
 */

#ifndef MANEUVER_GEAR_H
#define MANEUVER_GEAR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Settings -------------------------------------------------------------------------- */

typedef enum mg_preset_id {
    MG_PRESET_FLOW   = 0, /* Default: strong pulls to the hook and free flight between them */
    MG_PRESET_HEAVY  = 1, /* Physical: gas runs out, walls hurt */
    MG_PRESET_STORM  = 2, /* Very fast */
    MG_PRESET_CUSTOM = 3, /* Starts from Flow; the host keeps the player's values */
    MG_PRESET_GLIDE  = 4, /* The first Flow: light, even and steered by the stick. The later ones come last, so saved numbers keep their meaning */
    MG_PRESET_NIMBLE = 5, /* Short, exact hooks and strong brakes, for tight courses on foot and in the air */
    MG_PRESET_PULSE  = 6, /* Flow with gas that comes in single strong bursts */
    MG_PRESET_PENDULUM = 7, /* Flow without free energy: only gas, reel, legs and drops make it fast */
    MG_PRESET_COUNT  = 8
} mg_preset_id_t;

typedef enum mg_hook_mode {
    MG_HOOKS_HOLD   = 0, /* Hooked while the button is down */
    MG_HOOKS_TOGGLE = 1, /* Press to hook, press again to let go */
    MG_HOOKS_EITHER = 2  /* A tap stays hooked until the next tap, a longer press lets go with the button */
} mg_hook_mode_t;

/* Every field is listed with label, unit, range and help text in mg_settings(). */
typedef struct mg_params {
    /* Main */
    float top_speed;       /* m/s: gas fades out here and extra air drag fades in above */
    float reel_power;      /* m/s^2 */
    float reel_speed;      /* m/s: the winch adds nothing beyond this */
    float gas_power;       /* m/s^2 */
    float gas_burst;       /* m/s added at once by a press */
    float gas_tank;        /* s of holding the button */
    float gas_refill;      /* s of gas regained per second in the air; four times that on the ground */
    int   gas_unlimited;
    float gravity;         /* m/s^2 */
    float cable_reach;     /* m */
    float aim_assist;      /* 0 = where you point .. 1 = searches the whole side */
    int   hook_mode;       /* mg_hook_mode_t */
    int   auto_reel;       /* 1 = hooked cables reel in by themselves */

    /* Cables */
    float hook_speed;      /* m/s the hook flies at */
    float catch_time;      /* s: how softly a cable pulls tight */
    float momentum_kept;   /* 0..1: share of the caught speed that turns into swing speed */
    float pass_width;      /* m: reeling flies past the hook at this distance instead of into it */
    float search_width;    /* deg to the side each hook looks at full aim_assist */
    float reel_bite;       /* 0..2: extra pull when the reel takes the load, gone after about half a second */
    float reel_grip;       /* 0..1: how much the reel still pulls you round to the hook at full speed */
    float cable_steering;  /* 0..1: share of air steering and air push left on a cable, before cable_control_extra */
    float long_pulls;      /* 0..1: hooks prefer places further ahead; automatic hooks stay with one, then fly free */
    int   rehook;          /* 0 = one press, one hook. 1 = a held or latched button hooks again after the cable ended by itself */

    /* Body */
    float air_steering;    /* deg/s the flight turns toward the move stick; costs no speed */
    float air_push;        /* m/s^2 from the move stick in the air */
    float air_resistance;  /* 0..1: share of speed lost per second at top speed */
    float run_speed;       /* m/s */
    float jump_speed;      /* m/s */
    float wall_kick;       /* m/s away from a wall for jumping off it, 0 = off */
    float wall_help;       /* 0..1: how much flight bends along a wall or the ground instead of hitting it */
    float slide_friction;  /* m/s^2 lost while sliding after a fast landing */
    float camera_help;     /* 0..1: how strongly the camera drifts toward the travel direction */
    float precision;       /* 0..1: near anchors and the spot aimed at, shorter cables, brakes in the air and after landing. Automatic hooks place instead of travel */

    float hook_spread;     /* deg: how far apart the two hooks look for their places, as seen from the player. 0 = each looks for itself */
    float burst_wait;      /* s from one burst of gas to the next. A press before that does nothing until the wait is over; at 0.3 or less it still pushes. A push that is held goes on */
    int   earned_speed;    /* 1 = in the air and on a cable only gas, the reel, jumps and wall kicks add energy. Without them speed and height together never rise, and slowly run down */
} mg_params_t;

typedef enum mg_setting_kind  { MG_SETTING_FLOAT = 0, MG_SETTING_TOGGLE = 1, MG_SETTING_CHOICE = 2 } mg_setting_kind_t;
typedef enum mg_setting_group { MG_GROUP_MAIN = 0, MG_GROUP_CABLE = 1, MG_GROUP_BODY = 2, MG_GROUP_COUNT = 3 } mg_setting_group_t;

/* One menu row. Hosts can build the whole menu, config file and range tests from this table. */
typedef struct mg_setting {
    const char*        key;     /* Stable config key */
    const char*        label;
    const char*        unit;    /* "" when the value has none */
    const char*        help;    /* One line */
    mg_setting_kind_t  kind;
    mg_setting_group_t group;
    size_t             offset;  /* Into mg_params_t: float, or int for toggles and choices */
    float              min_value;
    float              max_value;
    const char*        choices; /* MG_SETTING_CHOICE: names separated by '|' */
} mg_setting_t;

const mg_setting_t* mg_settings(int* out_count);
float mg_setting_get(const mg_params_t* params, const mg_setting_t* setting);
void  mg_setting_set(mg_params_t* params, const mg_setting_t* setting, float value); /* Clamps */

const char* mg_preset_name(mg_preset_id_t preset);
const char* mg_preset_help(mg_preset_id_t preset);
int         mg_preset_from_name(const char* name, mg_preset_id_t* out_preset); /* Any case */
void        mg_params_defaults(mg_preset_id_t preset, mg_params_t* out_params);
void        mg_params_sanitize(mg_params_t* params); /* Clamps; non-finite values become the Flow value */

/* ---- Host callback --------------------------------------------------------------------- */

typedef struct mg_ray_hit {
    float point[3];
    float normal[3];
    float distance_m;
} mg_ray_hit_t;

/* Solid world geometry only, never the player. `dir` is unit length. Return nonzero and fill `out_hit` on a hit. */
typedef int (*mg_raycast_fn_t)(const float origin[3], const float dir[3], float max_dist_m, mg_ray_hit_t* out_hit, void* user_ctx);

/* ---- Step ------------------------------------------------------------------------------ */

typedef struct mg_input {
    float dt_sec;
    float pos[3];           /* Player feet position */
    float vel[3];           /* Player velocity after the host's own collision */
    float wish_forward;     /* -1..+1 */
    float wish_right;       /* -1..+1 */
    float cam_yaw_rad;
    float cam_pitch_rad;
    int   hook_held[2];
    int   hook_pressed[2];  /* Rising edge, for taps shorter than a frame */
    int   both_held;        /* Optional: one button for both hooks. Follows hook_mode and mixes with the two above */
    int   both_pressed;     /* Rising edge */
    int   auto_release;     /* 0 = a cable stays until the player lets go. 1 = one that is being reeled lets go once you have flown past its hook. auto_hooks always does */
    int   auto_hooks;       /* 1 = hooks fire, reel and let go by themselves; the hook and reel buttons do nothing */
    float auto_look;        /* 0..1: how much looking up and down asks auto_hooks for height. MG_AUTO_LOOK is a good value */
    float hook_steer;       /* 0..1: how far a catching hook bends the flight toward where you look and steer. Adds no speed. 0 = off */
    float fall_brake;       /* 0..1: how much of its downward speed a flight loses when a hook catches. Nothing else changes. 0 = off */
    float air_control_extra;   /* Steering with no hook attached, on top of the preset: 0 = as it is, -1 = none, 1 = twice, up to MG_CONTROL_MAX - 1 */
    float cable_control_extra; /* The same while hooked. Neither makes the flight faster */
    float cable_bounce;     /* 0..1: how far a cable stretches under load and springs back. Gives back what it took and never more. 0 = it does not stretch */
    int   cable_blocking;   /* 0 = a cable passes through whatever comes between player and hook. 1 = that ends it after a moment */
    int   reel_held;
    int   gas_held;
    int   gas_pressed;      /* Rising edge */
    int   jump_pressed;     /* Rising edge. May be the reel button: with a hook out it never jumps */
    int   crouch_held;      /* Slide on the ground, let cable out when hooked, dive in free air */
    int   looking;          /* Player is moving the camera: camera help waits */
    int   on_ground;        /* 1/0 from the host, or -1 to let the core find the floor by raycast */
    float wall_speed;       /* Optional: speed the host's own collision took out against a wall since the last */
    float wall_normal[3];   /* step (m/s), and that wall's normal. 0 = none. vel is without it */
    int   safety_abort;     /* Death, vehicle, cutscene, mode switch: drop both cables, change nothing else */
    mg_raycast_fn_t raycast;
    void*           raycast_ctx;
} mg_input_t;

typedef enum mg_hook_phase { MG_HOOK_READY = 0, MG_HOOK_FLYING = 1, MG_HOOK_ATTACHED = 2 } mg_hook_phase_t;

typedef enum mg_release {
    MG_RELEASE_NONE    = 0,
    MG_RELEASE_BUTTON  = 1,
    MG_RELEASE_PASSED  = 2, /* Reeled past the hook (auto_release) */
    MG_RELEASE_BLOCKED = 3, /* Something stayed between player and hook, with cable_blocking */
    MG_RELEASE_GONE    = 4, /* The surface is no longer there */
    MG_RELEASE_ABORT   = 5
} mg_release_t;

typedef enum mg_hook_event {
    MG_HOOK_FIRED    = 1 << 0,
    MG_HOOK_CAUGHT   = 1 << 1,
    MG_HOOK_RELEASED = 1 << 2, /* release says why */
    MG_HOOK_MISSED   = 1 << 3  /* Nothing in reach on this side. Once per press */
} mg_hook_event_t;

typedef struct mg_hook {
    mg_hook_phase_t phase;
    uint32_t        events;      /* mg_hook_event_t bits of this mg_step */
    mg_release_t    release;     /* Why it last let go */
    float           anchor[3], normal[3];
    float           tip[3];      /* The hook itself while flying; the anchor when attached */
    float           length;      /* m of cable out. With cable_bounce it can be stretched longer than this */
    float           tension;     /* m/s^2 the cable pulled with, smoothed, winch included */
    int             taut;
    int             reeling;     /* The winch pulled in this step */
    int             through;     /* Something is between player and hook, and the cable passes through it */
    float           time;        /* s in this phase */

    /* Where it would land right now; only looked for while the hook is ready */
    int             aim_valid;
    float           aim_point[3], aim_normal[3];
    int             aim_shared;  /* With hook_spread: there is no second place. The other hook has the same one, and a press for both fires only that */
    int             solo_valid;  /* With hook_spread and either precision or little aim_assist, while both are ready: this hook pressed alone goes here, aim_point is for the pair */
    float           solo_point[3];

    /* Internal */
    int   wants, was_held, latched, missed, ahead, passed, pulled; /* pulled: cable_bounce, tight since it was last loose */
    float winch; /* cable_bounce: m/s^2 the winch pulls along this cable in this step */
    float slips; /* s since it was reeled past its hook without auto_release: the winch gives way */
    float held_time, wait, blocked, check, search, rate, load, around; /* load: s the winch has been pulling. around: rad flown round the hook */
} mg_hook_t;

typedef enum mg_event {
    MG_EVENT_JUMPED    = 1 << 0,
    MG_EVENT_WALL_KICK = 1 << 1,
    MG_EVENT_LANDED    = 1 << 2, /* impact_speed */
    MG_EVENT_WALL_HIT  = 1 << 3, /* wall_speed, wall_normal */
    MG_EVENT_GAS_BURST = 1 << 4, /* gas_dir */
    MG_EVENT_GAS_EMPTY = 1 << 5
} mg_event_t;

typedef enum mg_phase { MG_GROUND = 0, MG_SLIDE = 1, MG_AIR = 2, MG_CABLE = 3 } mg_phase_t;

/* Plain data without pointers. */
typedef struct mg_state {
    /* Output: move the player by move_delta (or to pos), then keep vel */
    float pos[3];
    float vel[3];
    float move_delta[3];
    float camera_yaw_delta_rad; /* Add to the camera yaw */
    mg_phase_t phase;
    mg_hook_t  hook[2];

    uint32_t events;            /* mg_event_t bits of this mg_step */
    float    impact_speed;      /* Last landing: downward speed */
    float    wall_speed;        /* Last wall hit: speed straight into it */
    float    wall_normal[3];
    float    wall_near;         /* > 0 while touching a wall, with a little grace (s) */
    float    speed;
    float    gas;               /* s of gas left */
    int      gas_on;
    float    gas_dir[3];
    float    ground_gap;        /* m below the feet, large when nothing is near */
    int      auto_flying;       /* auto_hooks is at work: in flight with a direction held */
    float    look_climb;        /* -1 = looks down .. 0 = about level .. 1 = looks up, smoothed. For a body or a HUD: only auto_hooks flies by it */
    float    auto_climb;        /* look_climb times auto_look: the height asked of auto_hooks */

    /* Internal */
    int   ready, on_ground, both_was, both_on, auto_was, auto_side, auto_started, auto_glide, auto_hooked;
    float auto_idle, auto_wait, auto_air, auto_pull, auto_probe, auto_turn, auto_detour, auto_lost, auto_yaw, auto_free, auto_wall;
    float steer_dir[3], steer_left, steer_rate, steer_used; /* hook_steer: goal, turn still to come (rad), its speed (rad/s), allowance spent (rad) */
    float brake_time, brake_share, brake_wait; /* fall_brake: s still to go, share it takes, s until it is back at full strength */
    float foot_z, close_wait, close_probe, ledge_wait; /* Automatic hooks with precision: height last stood on, s until the next hook may come */
    int   close_lands, close_short, close_tries; /* Hooks in a row that got it nowhere */
    float close_best[3];             /* Where it was at the last one that did */
    float pressed; /* s held against a building by a cable that goes through it */
    int   slipping;
    float slip[3], slip_wall[3], slip_time; /* The way along it, the wall, s in this part of the way */
    int   gas_push;  /* This press of gas pushes: not one that came during burst_wait */
    float gas_idle, gas_wait, coyote, jump_buffer, ground_lock, kick_wait, look_idle, wall_event_wait, fall_speed;
} mg_state_t;

void        mg_state_init(mg_state_t* state);
/* 0..1: how far the next burst of gas has come. 1 = a press gives one now */
float       mg_burst_ready(const mg_params_t* params, const mg_state_t* state);

const char* mg_phase_name(mg_phase_t phase);
const char* mg_release_name(mg_release_t release);

/*
 * Advance one frame. Split internally into steps of at most 1/240 s, so 30, 60 and 144 fps give
 * the same motion. dt <= 0 or non-finite changes nothing; dt above 0.1 s is treated as 0.1 s.
 * `in_state` and `out_state` may alias.
 */
void mg_step(const mg_params_t* params, const mg_input_t* input, const mg_state_t* in_state, mg_state_t* out_state);

#define MG_AUTO_LOOK 0.7f

/* Body point the cables pull on, above the feet (m) */
#define MG_CONTROL_MAX 3.0f /* Most steering, times that of the preset */
#define MG_BODY_HEIGHT 1.0f
#define MG_BODY_RADIUS 0.35f

#ifdef __cplusplus
}
#endif

#endif /* MANEUVER_GEAR_H */
