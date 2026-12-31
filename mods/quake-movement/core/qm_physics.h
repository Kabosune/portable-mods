/*
 * qm_physics.h - Decoupled pure-C11 Quake / Source / Apex / Deadlock / Titanfall 2 movement solver.
 *
 * Coordinate frame: right-handed Z-up in meters
 *   +X = Right (at cam_yaw_rad = 0)
 *   +Y = Forward (at cam_yaw_rad = 0)
 *   +Z = Up
 *   cam_yaw_rad = 0 faces +Y; positive yaw rotates counter-clockwise around +Z:
 *     forward = (-sin(yaw),  cos(yaw), 0)
 *     right   = ( cos(yaw),  sin(yaw), 0)
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef QM_PHYSICS_H
#define QM_PHYSICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum qm_preset_id {
    QM_PRESET_QUAKE_VQ3    = 0,
    QM_PRESET_QUAKE_CPMA   = 1,
    QM_PRESET_HALF_LIFE    = 2,
    QM_PRESET_APEX_LEGENDS = 3,
    QM_PRESET_DEADLOCK     = 4,
    QM_PRESET_CUSTOM       = 5,
    QM_PRESET_TITANFALL2   = 6, /* after CUSTOM so saved preset numbers keep their meaning */
    QM_PRESET_APEX_CLASSIC = 7, /* our first Apex port: estimated values, not an older Apex */
    QM_PRESET_TITANFALL2_CLASSIC = 8, /* our first Titanfall 2 port, kept to compare; not an older game version */
    QM_PRESET_COUNT        = 9
} qm_preset_id_t;

typedef enum qm_move_mode {
    QM_MODE_GROUND = 0,
    QM_MODE_AIR    = 1,
    QM_MODE_SLIDE  = 2,
    QM_MODE_DASH   = 3,
    QM_MODE_WALLRUN = 4
} qm_move_mode_t;

typedef struct qm_params {
    /* Core ground/air locomotion */
    float max_speed;           /* Target ground max speed (m/s) */
    float ground_accel;        /* Ground PM_Accelerate factor */
    float air_accel;           /* Air PM_AirAccelerate factor */
    float air_wish_cap;        /* Max wishspeed cap in air (m/s) */
    float air_control;         /* CPMA air-control turning strength (0 = off) */
    float air_stop_accel;      /* Extra air braking when counter-strafing (0 = off) */
    float cpm_strafe_accel;    /* CPMA pure A/D strafe accel (0 = use air_accel) */
    float cpm_strafe_wish_cap; /* CPMA pure A/D strafe wish cap (m/s) */
    float friction;            /* Ground friction coefficient */
    float stop_speed;          /* Minimum control speed for friction (m/s) */
    float gravity;             /* Downward gravity magnitude (m/s^2, positive) */
    float jump_speed;          /* Vertical jump launch velocity (m/s) */
    float crouch_jump_boost;   /* Optional extra jump vz when crouching (m/s) */
    float coyote_time_sec;     /* Grace window after leaving ground (s) */
    float jump_buffer_sec;     /* Early jump press buffer before landing (s) */
    int   auto_bhop;           /* 1 = holding jump auto-jumps on landing without ground friction */

    /* Momentum-preserving crouch-slide (Apex / Deadlock / Custom) */
    int   slide_enabled;
    float slide_min_speed;     /* Min horizontal speed to initiate slide (m/s) */
    float slide_exit_speed;    /* Speed below which slide ends (m/s) */
    float slide_boost;         /* Flat-ground slide initiation speed boost (m/s) */
    float slide_friction;      /* Reduced ground friction while sliding */
    float slide_steer_accel;   /* Mild lateral steering while sliding */
    float slide_slope_accel;   /* Downhill slope acceleration factor (m/s^2) */
    float slide_max_speed;     /* Hard speed cap while sliding (m/s) */
    float slide_cooldown_sec;  /* Cooldown before another flat slide boost (s) */
    float slide_jump_boost;    /* Horizontal boost when jumping out of a slide (m/s) */

    /* Tap-strafe / air-lurch window right after jump (Apex / Custom) */
    int   tap_strafe_enabled;
    float tap_strafe_window_sec; /* Duration after jump where lurching redirects velocity (s) */
    float tap_strafe_strength;   /* Redirect responsiveness (0..1+) */

    /* Directional ground/air dash & timed dash-jump (Deadlock / Custom) */
    int   dash_enabled;
    int   dash_max_stamina;          /* Max stamina pips (e.g. 3) */
    float dash_stamina_cost;         /* Pips spent per dash (e.g. 1.0) */
    float dash_recharge_sec;         /* Seconds to recharge 1 pip */
    float dash_impulse;              /* Directional dash speed (m/s) */
    float dash_duration_sec;         /* Active dash duration (s) */
    float dash_jump_window_start_sec;/* Earliest elapsed time after dash for dash-jump (s) */
    float dash_jump_window_end_sec;  /* Latest elapsed time after dash for dash-jump (s) */
    float dash_jump_boost;           /* Forward speed boost on timed dash-jump (m/s) */
    float dash_jump_up_bonus;        /* Extra jump vz on timed dash-jump (m/s) */

    /* Optional wall-bounce hook (consumes wall probe callback when supplied) */
    int   wall_bounce_enabled;
    float wall_bounce_probe_dist; /* Probe radius in meters */
    float wall_bounce_push;       /* Outward speed along wall normal (m/s) */
    float wall_bounce_up;         /* Upward Z launch on wall-bounce (m/s) */
    float wall_bounce_cooldown;   /* Cooldown between wall-bounces (s) */
    float tap_strafe_retention; /* Speed fraction at 90 degrees, full strength */
    float tap_strafe_full_sec;  /* Then fade linearly to window end */

    /* ---- Pilot kit (Titanfall 2). Every field below is inert at 0. ---- */

    /* Walk / sprint / crouch speeds and fixed-rate acceleration (m/s, m/s^2) */
    float sprint_speed;            /* Ground speed with sprint_held and forward input (0 = max_speed) */
    float crouch_speed;            /* Ground speed while crouched, not sliding (0 = fraction of max_speed) */
    float ground_accel_abs;        /* Replaces ground_accel * wishspeed */
    float air_accel_abs;           /* Replaces the Quake air kernel; air_wish_cap still applies */
    float air_turn_accel;          /* Extra push once past the air cap; bends the path, adds no speed */
    float tap_strafe_max_delta;    /* >0: blend-and-renormalise lurch, velocity change limited to this */

    /* Double jump */
    int   air_jump_count;          /* Jumps available before touching ground or a wall */
    float air_jump_speed;          /* Vertical launch (m/s) */
    float air_jump_redirect;       /* Horizontal push toward input (m/s) */
    float air_jump_min_fraction;   /* Jump height fraction still added while rising fast */

    /* Slide extras on top of the slide_* fields above */
    float slide_boost_cap;         /* Entry boost never lifts speed past this (0 = slide_max_speed) */
    float slide_walk_min_speed;    /* Below slide_min_speed, a crouch slide without boost starts here */
    float slide_decel;             /* Constant slowdown, replaces slide_friction (m/s^2) */
    float slide_brake_decel;       /* Slowdown when pulling back or letting go of crouch (m/s^2) */
    float slide_keep_per_sec;      /* Fraction of speed kept per second (0 or 1 = no loss) */
    float slide_release_speed;     /* Letting go of crouch keeps braking in the slide above this speed */
    int   slide_no_cooldown;       /* 1 = every fresh slide may boost: new crouch press or real landing (host option) */
    int   slide_cooldown_on_start; /* 1 = every full slide restarts the boost cooldown, boosted or not */
    float slide_jump_speed;        /* Vertical launch out of a slide (0 = jump_speed) */
    float slide_jump_min_speed;    /* Slide jumps within 15% below this are raised to it */
    float slide_boost_lock_sec;    /* Jumping before crouch has been held this long gives the boost back */

    /* Wall run */
    int   wall_run_enabled;
    float wall_run_probe_dist;     /* Reach from the player's side to the wall (m) */
    float wall_run_min_speed;      /* Speed along the wall needed to attach without pushing into it */
    float wall_run_min_air_sec;    /* Time off the ground before a wall can be grabbed */
    float wall_run_time_limit;     /* s */
    float wall_run_max_speed;      /* Horizontal input cap (m/s); faster entries keep the excess, decaying */
    float wall_run_back_speed;     /* Cap when running backwards */
    float wall_run_accel;          /* m/s^2 */
    float wall_run_friction;       /* 1/s, on the whole velocity */
    float wall_run_max_climb;      /* m/s */
    float wall_run_climb_accel;    /* m/s^2 */
    float wall_run_auto_climb;     /* 0..1 upward input implied by running along the wall */
    float wall_run_up_boost;       /* Vertical speed topped up on contact (m/s) */
    float wall_run_gravity_ramp;   /* Seconds for gravity to fade in */
    float wall_run_slip_start;     /* Seconds before grip starts to go */
    float wall_run_slip_sec;       /* Fade duration */
    float wall_run_idle_slip;      /* Minimum slip with no input, 0..1 */
    float wall_run_fall_push;      /* Shove off the wall when letting go (m/s) */
    float wall_run_away_dot;       /* Input this much away from the wall lets go */
    float wall_run_away_sec;       /* ...after this long */
    float wall_run_turn_dot;       /* Sharpest corner that can be followed (cosine) */
    float wall_run_same_wall_dot;  /* Normals closer than this count as the same wall */
    float wall_run_top_decel;      /* Climb braking at the wall top (m/s^2) */
    float wall_jump_out;           /* Speed away from the wall (m/s) */
    float wall_jump_up;            /* Vertical launch (m/s) */
    float wall_jump_input;         /* Extra speed toward input; the source of chain speed (m/s) */
    float wall_jump_repel_sec;     /* No re-attach to the same wall for this long */
    float wall_coyote_sec;         /* A jump this soon after a run ends is still a wall jump (0 = off) */

    /* Camera lean, reported through qm_state_t.view_roll_deg */
    float wall_run_tilt_deg;
    float wall_run_tilt_rate;      /* 1/s */
    float wall_run_tilt_lead_sec;  /* Starts leaning this long before contact */
    float slide_tilt_deg;          /* Full lean when looking across a fast slide */

    /* ---- Apex Legends game data. Every field below is inert at 0. ---- */

    /* Ground movement without friction (on when ground_decel > 0): only speed the input does not ask for brakes,
     * and the total speed picks one of three acceleration rates. Uses ground_accel_abs for the middle one. */
    float ground_decel;            /* m/s^2 */
    float ground_low_accel;        /* m/s^2 below ground_low_speed */
    float ground_low_speed;        /* m/s */
    float sprint_accel;            /* m/s^2 from max_speed up to sprint_speed */

    /* Landing */
    float slide_land_min_speed;    /* Replaces slide_min_speed when landing with crouch held */
    float slide_land_fall_speed;   /* ...after falling at least this fast (m/s) */
    float land_jump_height_frac;   /* Jump height left right after landing from a jump */
    float land_jump_min_sec;       /* Height starts to come back */
    float land_jump_full_sec;      /* Full height again */
    float hop_speed_loss;          /* Speed lost by jumping soon after landing, never below sprint speed */
    float hop_loss_sec;            /* ...within this long of landing */

    /* ---- Game formulas read from Titanfall 2. Every field below is inert at 0. ---- */

    int   wall_run_game_rules;     /* 1 = the view steers the run in the wall plane (needs cam_pitch_rad), contact
                                    * attaches, every way of letting go shoves off, reuse is measured from the start */
    float wall_run_max_lean;       /* Largest normal.z of a wall that leans away (0 = same limit as leaning in) */
    int   wall_run_free_look;      /* Host option: a held key keeps its direction while the view turns away */
    float wall_run_look_back_speed; /* Our own addition, with wall_run_free_look: share of the run's speed while looking
                                     * straight back, 0.1..1. 1 (or 0 = not set) = no slower */
    float ground_free_decel;       /* Replaces friction: brakes only the speed the input does not ask for (m/s^2) */
    int   slide_game_rules;        /* 1 = slides start on the crouch press or a landing, forward input does not push,
                                    * slope pull uses the real incline and has no ceiling when slide_max_speed is 0 */
    int   slide_any_direction;     /* Host option, our own addition for slide_game_rules: a crouch press while running starts
                                    * the slide whichever way the player moves, and a key held in a slide keeps its
                                    * direction while the view turns */
    int   coyote_keep_fall;        /* 1 = a late jump is added to the falling speed */
    int   tap_strafe_after_accel;  /* 1 = lurch comes after air acceleration */
    int   gravity_half_steps;      /* 1 = half of gravity before the move, half after: height does not depend on dt */
    float jump_wall_push;          /* Jumping while pushing into a touched wall adds this away from it, or towards it if negative (m/s) */
    float land_hop_sec;            /* A ground jump this soon after landing is a hop: */
    float land_hop_height_frac;    /* ...this part of the jump height */
    float land_hop_speed_loss;     /* ...and this much speed lost (m/s) */
    float land_hop_speed_floor;    /* ...but never below this speed */

    /* ---- Game formulas read from Apex Legends. Every field below is inert at 0. ---- */

    float ground_crouch_decel;     /* Replaces ground_decel while crouched (m/s^2) */
    float sprint_min_forward;      /* Sprinting needs this share of the input to point forward */
    int   air_speed_limit;         /* 1 = air acceleration turns but never raises the total speed above air_wish_cap */
    float slide_refund_duck_sec;   /* >0: slide jumps follow Apex. Only a slide that began with the boost ready gives a long jump,
                                    * the boost goes back only this soon after crouching, and the raise to
                                    * slide_jump_min_speed looks at the speed from before that */
    float slide_step_loss;         /* Speed lost per metre of height when a slide goes up a step (1/s) */
    float land_slow_min_drop;      /* Landing from higher than this slows the player (m of free fall) */
    float land_slow_max_drop;      /* ...and from here on stops them */
    float land_slow_sec;           /* Time until full speed is back */
    float land_slow_no_sprint;     /* No sprint while the speed share is below this */
    float wall_bounce_facing_loss; /* >0: wall bounces follow Apex, a jump out of a climb: looking at the wall within
                                    * wall_bounce_probe_dist, pushed off less (by up to this share) when looking and pushing in */
    float wall_bounce_max_rise;    /* ...and not while rising faster than this, unless wall_climbing is set (m/s) */
    int   crouch_kick;             /* Pilot: fresh crouch + jump together on early wall contact */
    int   wall_run_crouch_hold;    /* Host option, our own addition: crouch already held before the contact keeps the wall
                                    * run. A new crouch press on the wall still lets go (needs crouch_pressed) */
} qm_params_t;

typedef struct qm_wall_probe_result {
    int   hit;
    float normal[3];   /* Outward unit normal in Z-up world coords */
    float distance_m;
} qm_wall_probe_result_t;

/* Optional surface normal callback for host raycast or sweep queries */
typedef int (*qm_wall_probe_fn_t)(
    const float             pos[3],
    const float             probe_dir[3],
    float                   max_dist_m,
    qm_wall_probe_result_t* out_hit,
    void*                   user_ctx);

typedef struct qm_input {
    float dt_sec;
    float wish_forward;     /* -1..+1 (W=+1, S=-1) */
    float wish_right;       /* -1..+1 (D=+1, A=-1) */
    float cam_yaw_rad;      /* 0=+Y Forward, +CCW around +Z */
    int   jump_held;
    int   jump_pressed;
    int   crouch_held;
    int   crouch_pressed;
    int   dash_pressed;
    int   on_ground;
    float slope_normal[3];  /* Surface normal; (0,0,0) treated as flat (0,0,1) */

    /* Optional wall-bounce surface probe hook (NULL = disabled for this tick) */
    qm_wall_probe_fn_t wall_probe;
    void*              wall_probe_ctx;
    int move_press; /* 0 infer axis edges, +1 fresh combined wish, -1 suppress inference */
    int sprint_held; /* Only used when params.sprint_speed > 0 */
    float cam_pitch_rad;      /* 0 = level, positive looks up; only used when params.wall_run_game_rules is set */
    int   leave_wall;         /* 1 = something else (a grapple) pulls the player off: ends a wall run, blocks a new one */
} qm_input_t;

typedef enum qm_wall_boost {
    QM_WALL_BOOST_NONE, QM_WALL_BOOST_EDGE, QM_WALL_BOOST_END
} qm_wall_boost_t;

/* wall_run_crouch_hold: what the crouch button held now means for walls */
typedef enum qm_wall_crouch {
    QM_WALL_CROUCH_NONE,  /* not held, or pressed on this step */
    QM_WALL_CROUCH_KEPT,  /* held since before the contact: runs go on */
    QM_WALL_CROUCH_SPENT  /* this press let go of a wall: it does not catch the same wall again */
} qm_wall_crouch_t;

typedef struct qm_state {
    float pos[3];
    float vel[3];

    /* Persistent timers & mechanic state */
    float coyote_timer;
    float jump_buffer_timer;
    int   sliding;
    float slide_cooldown;
    float tap_strafe_timer;
    float last_wish_dir[2];
    int   has_last_wish;

    /* Dash & stamina state */
    float stamina;
    float dash_timer;
    float dash_elapsed;
    int   dash_active_window;
    int   dash_jumped_this_dash;
    float dash_dir[2];

    /* Wall-bounce cooldown */
    float wall_bounce_timer;

    /* Per-step telemetry / event flags */
    qm_move_mode_t mode;
    float          horiz_speed;
    float          peak_speed;
    int            jumped;
    int            slide_started;
    int            slide_jumped;
    int            tap_strafed;
    int            dashed;
    int            dash_jumped;
    int            wall_bounced;
    unsigned move_mask; /* Camera-local directional history */

    /* Pilot kit state (all zero unless the matching params are set) */
    int   wall_running;
    int   wall_weak;          /* Fell off a wall: no lift on the next one until a jump or landing */
    int   wall_run_count;     /* Walls used since last on the ground */
    float wall_run_sec;
    float wall_normal[2];     /* Outward, valid while wall_running */
    float wall_away_timer;
    float wall_repel_timer;
    float wall_coyote_timer;  /* Wall jump still available; hosts zero it when a grapple or mantle takes over */
    float wall_coyote_vz;     /* Vertical speed when that run ended */
    int   wall_coyote_weak;   /* ...and whether it had no lift */
    int   has_last_wall;
    float last_wall_normal[2];
    float last_wall_z;
    int   air_jumps_used;
    float air_sec;
    float duck_sec;
    float slide_sec;
    float slide_boost_given;
    int   slide_spent;        /* This crouch press already started a slide */
    float view_roll_deg;      /* Camera lean for the host, + = clockwise */
    float slide_roll_deg;     /* The part of view_roll_deg that comes from sliding */
    float slide_lean[2];      /* Eased, world space: across the slide direction, length 0..1 */
    /* Per-step events */
    int   wall_run_started;
    int   wall_run_ended;
    int   wall_jumped;
    int   air_jumped;

    /* Landing state for the Apex game-data fields */
    float since_land_sec;     /* Valid while has_landed */
    int   has_landed;
    int   left_by_jump;       /* Last take-off was a jump */
    float fall_speed;         /* Downward speed on the last airborne tick */

    /* Titanfall 2 game rules */
    float wall_start_z;       /* Feet height where the current run started */
    float wall_nz;            /* Vertical part of the wall normal; wall_normal is its flat direction */
    float last_vel[2];        /* Velocity given to the host last step, to notice a wall it stopped the player at */
    float gravity_owed;       /* Second half of last tick's gravity */
    int   slide_carried;      /* A slide ran off an edge and goes on at the next ground contact */

    /* wall_run_free_look: the camera yaw each held key (forward, side) still refers to */
    int   look_active;
    int   look_held[2];
    float look_yaw[2];
    float wall_look_slow;     /* wall_run_look_back_speed: part of the run's speed taken away now, 0 = none */
    float move_yaw;           /* Yaw the movement used this step: the camera's, or the one a held key refers to */

    /* slide_any_direction: which way each key (forward, side) is held, and the camera yaw it refers to */
    int   slide_key_held[2];
    float slide_key_yaw[2];
    int   slide_key_air;      /* ...still so after a slide jump, until the view is back, the keys are let go or the player lands */

    /* Apex Legends game rules */
    int   wall_climbing;      /* Set by the host for the step in which a jump leaves its wall climb; cleared by the step */
    int   slide_long_jump;    /* This slide began with the boost ready */
    float land_slow;          /* Share of speed taken by the last hard landing, fading over land_slow_sec */
    float slide_last_z;       /* Feet height on the last sliding tick, to notice steps */
    int   slide_last_flat;    /* ...and that tick was on level ground */
    int   crouch_kicked;      /* This tick's wall jump also got the wall exit shove */
    qm_wall_boost_t wall_boost; /* Exit shove carried through grace or taken on this jump */
    int   wall_contact_tick;  /* One-based, including the step that starts the run */
    qm_wall_crouch_t wall_crouch; /* Only used with wall_run_crouch_hold */
} qm_state_t;

/* Preset metadata & helpers */
const char* qm_preset_name(qm_preset_id_t preset);
/* The name to show players: "(estimate)" follows it when qm_preset_is_estimate() */
const char* qm_preset_label(qm_preset_id_t preset);
/* 1 = made from public knowledge and tuned by feel, not checked against the game's own code */
int         qm_preset_is_estimate(qm_preset_id_t preset);
const char* qm_preset_key(qm_preset_id_t preset);
const char* qm_mode_name(qm_move_mode_t mode);
int         qm_preset_from_name(const char* name, qm_preset_id_t* out_preset);

/* Populate parameter struct with preset defaults */
void qm_preset_defaults(qm_preset_id_t preset, qm_params_t* out_params);

/* Initialize or reset persistent movement state cleanly for given parameters */
void qm_state_init(qm_state_t* state, const qm_params_t* params);

/*
 * Start a slide in the air, boost included. Apex allows it for a crouch press exactly one tick after jumping out of
 * the end of a mantle (a superglide); the host decides when. Returns 0 when the player is too slow for a slide.
 */
int qm_start_air_slide(const qm_params_t* params, qm_state_t* state);

/* Compute horizontal speed hypot(vel[0], vel[1]) */
float qm_horiz_speed(const float vel[3]);

/* Compute camera forward & right unit vectors in Z-up world coords */
void qm_yaw_basis(float cam_yaw_rad, float out_forward[2], float out_right[2]);

/*
 * Deterministic single-tick movement physics step.
 * `in_state` and `out_state` may alias.
 */
void qm_step(
    const qm_params_t* params,
    const qm_input_t*  input,
    const qm_state_t*  in_state,
    qm_state_t*        out_state);

#ifdef __cplusplus
}
#endif

#endif /* QM_PHYSICS_H */
