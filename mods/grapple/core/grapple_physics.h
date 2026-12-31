/*
 * grapple_physics.h - Decoupled pure-C11 Pathfinder-style grapple physics solver.
 *
 * Coordinate frame: right-handed Z-up in meters (matching qm_physics.h 1:1)
 *   +X = Right (at cam_yaw_rad = 0)
 *   +Y = Forward (at cam_yaw_rad = 0)
 *   +Z = Up
 *   1.0 m = 39.3701 hu (1 hu = 0.0254 m)
 *   cam_yaw_rad = 0 faces +Y; positive yaw rotates counter-clockwise around +Z:
 *     cam_fwd_3d   = (-sin(yaw)*cos(pitch), cos(yaw)*cos(pitch), sin(pitch))
 *     cam_fwd_xy   = (-sin(yaw), cos(yaw), 0)
 *     cam_right_xy = ( cos(yaw), sin(yaw), 0)
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef GRAPPLE_PHYSICS_H
#define GRAPPLE_PHYSICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum gr_preset_id {
    GR_PRESET_APEX_AUTHENTIC  = 0,
    GR_PRESET_APEX_PLAYGROUND = 1,
    GR_PRESET_MOMENTUM_02     = 2,
    GR_PRESET_CUSTOM          = 3,
    GR_PRESET_TITANFALL2      = 4, /* after CUSTOM so saved preset numbers keep their meaning */
    GR_PRESET_COUNT           = 5
} gr_preset_id_t;

typedef enum gr_solver {
    GR_SOLVER_R5 = 2,   /* Pathfinder with host movement and Apex cooldown */
    GR_SOLVER_ROPE = 0, /* Pathfinder: this solver owns the player's motion while attached */
    GR_SOLVER_REEL = 1  /* Titanfall 2 pilot: only adds velocity; the host keeps running its normal
                         * movement with gravity * gravity_frac and reel_air_* while gr_is_reeling() */
} gr_solver_t;

typedef enum gr_phase {
    GR_IDLE           = 0,
    GR_SHOOTING       = 1,
    GR_ATTACHED_DELAY = 2,
    GR_PULLING        = 3,
    GR_SWINGING       = 4,
    GR_RETRACTING     = 5
} gr_phase_t;

typedef enum gr_detach_reason {
    GR_DETACH_NONE      = 0,
    GR_DETACH_CROUCH    = 1,
    GR_DETACH_REPRESS   = 2,
    GR_DETACH_ANGLE     = 3,
    GR_DETACH_ARRIVAL   = 4,
    GR_DETACH_STRETCH   = 5,
    GR_DETACH_LOW_SPEED = 6,
    GR_DETACH_LOS       = 7,
    GR_DETACH_TIMEOUT   = 8,
    GR_DETACH_SAFETY    = 9,
    GR_DETACH_PASSED    = 10, /* Reel: flew past the hook, or looked away from it and lost lift */
    GR_DETACH_TARGET_LOST = 11
} gr_detach_reason_t;

typedef enum gr_jump_grade {
    GR_JUMP_NONE    = 0,
    GR_JUMP_EARLY   = 1,
    GR_JUMP_PERFECT = 2,
    GR_JUMP_GOOD    = 3,
    GR_JUMP_LATE    = 4
} gr_jump_grade_t;

typedef struct gr_raycast_hit {
    int   hit;
    float point[3];
    float normal[3];
    float distance_m;
    int target_id; /* Zero for scenery, otherwise unique for this life */
} gr_raycast_hit_t;

typedef struct gr_target {
    float pos[3], yaw_rad, vel[3];
    int light, on_ground;
} gr_target_t;

typedef int (*gr_raycast_fn_t)(
    const float       origin[3],
    const float       dir[3],
    float             max_dist_m,
    gr_raycast_hit_t* out_hit,
    void*             user_ctx);

typedef struct gr_params {
    /* Range & geometry */
    float max_length_m;              /* Max 3D attach reach (m) */
    float max_length_vert_m;         /* Max vertical delta for attach (m) */
    float min_range_m;               /* Min 3D attach reach (m) */
    float detach_extra_length_m;     /* Extra allowed stretch beyond max_length_m (m) */
    float detach_min_dist_m;         /* Arrival detach distance (m) */
    float eye_height_m;              /* Default eye offset above feet (m) */
    float chest_height_m;            /* Player center/chest offset above feet (m) */
    float lift_m;                    /* Vertical lift added above anchor for pull target (m) */

    /* Projectile flight & fire buffer */
    float shoot_vel_mps;             /* Outward hook projectile speed (m/s) */
    int   instant_attach;            /* 1 = hitscan instant attach, 0 = projectile flight */
    float retract_vel_mps;           /* Hook return speed on miss (m/s) */
    float forced_retract_vel_mps;    /* Hook return speed on detach/cancel (m/s) */
    float fire_buffer_sec;           /* Early fire press buffer window (s) */
    float pull_delay_sec;            /* Delay between hook attach and reel-in (s) */

    /* On-attach velocity conditioning */
    float initial_slow_frac_xy;      /* XY velocity fraction retained on attach */
    float initial_slow_frac_z;       /* Z velocity fraction retained on attach */
    int   damp_upward_on_attach;     /* 1 = damp upward Z on attach too (penalizes early jump) */
    float initial_impulse_ground;    /* Initial closing impulse when grounded (m/s) */
    float initial_impulse_air;       /* Initial closing impulse when airborne (m/s) */
    float ground_liftoff_min_vz;     /* Min upward Z velocity on grounded attach (m/s) */

    /* Pull & swing dynamics */
    float pull_accel;                /* Inward reel acceleration (m/s^2) */
    float pull_decel;                /* Off-axis deceleration in Pull mode (m/s^2) */
    int   dont_fight_gravity;        /* 1 = ignore downward Z in pull off-axis decel */
    float let_gravity_help_cos;      /* Downward pull cosine threshold to still damp Z */
    float pull_speed_ramp_min;       /* Pull target closing speed at ramp start (m/s) */
    float pull_speed_ramp_max;       /* Pull target closing speed at ramp end (m/s) */
    float swing_speed_ramp_min;      /* Swing target closing speed at ramp start (m/s) */
    float swing_speed_ramp_max;      /* Swing target closing speed at ramp end (m/s) */
    float speed_ramp_time_sec;       /* Ramp duration from min to max speed (s) */
    float swing_enter_angle_deg;     /* Look-away angle threshold to enter Swing mode (deg) */
    float swing_exit_angle_deg;      /* Look-away angle threshold to return to Pull mode (deg) */
    float swing_min_length_m;        /* Min rope length for Swing mode (m) */
    float swing_pull_scale;          /* Inward reel scale at long rope in Swing mode */
    float swing_pull_length_m;       /* Length below which swing_pull_scale eases toward 1.0 (m) */
    float centripetal_scale;         /* Scale factor on centripetal rope tension |v_tan|^2/dist */
    float centripetal_max_accel;     /* Cap on centripetal rope acceleration (m/s^2) */
    float steer_accel;               /* Tangent-plane directional steering accel (m/s^2) */
    float swing_max_speed;           /* Soft target speed cap for tangent steering (m/s) */
    float swing_gravity_scale;       /* Gravity multiplier while swinging */
    float pull_gravity_scale;        /* Gravity multiplier while pulling */
    float push_under_gravity_mult;   /* Extra gravity mult when pushing forward under anchor */
    float max_speed_cap;             /* Soft 3D safety speed cap (m/s) */

    /* Timed Grapple Jump */
    float grapple_jump_frac;         /* Multiplier on qm_jump_speed for grapple jump */
    float grapple_jump_window_sec;   /* Post-attach window accepting grapple jump (s) */
    float grapple_jump_perfect_sec;  /* Perfect grade upper bound (s) */
    float grapple_jump_assist_sec;   /* Optional extra practice assist added to window (s) */
    float grapple_jump_up_bonus;     /* Extra vertical boost on grapple jump (m/s) */
    float grapple_jump_pull_bonus;   /* Extra pull-axis boost on grapple jump (m/s) */
    int   grapple_jump_cuts_delay;   /* 1 = grapple jump immediately transitions past pull delay */

    /* Detach / break conditions */
    float break_angle_deg;           /* Look-away angle break threshold (deg, >=180 disables) */
    float angle_break_grace_sec;     /* Initial attach grace before break_angle_deg triggers (s) */
    float angle_break_immediate_deg; /* Immediate angle break threshold bypassing grace (deg) */
    float detach_debounce_sec;       /* Min attach age before toggle re-press detaches (s) */
    int   hold_to_grapple;           /* 0 = Toggle (re-press/crouch), 1 = Hold button */
    float low_speed_thresh_mps;      /* Stall detach speed threshold (m/s, <=0 disables) */
    float low_speed_time_sec;        /* Sustained low-speed duration before detach (s) */
    float los_grace_sec;             /* Sustained chest-to-anchor occlusion before detach (s) */
    float los_clearance_m;           /* Hit distance margin short of anchor for LOS occlusion (m) */
    float max_duration_sec;          /* Max attached duration timeout (s) */
    float safety_max_step_m;         /* Max single-tick position jump before safety detach (m) */
    float safety_max_dt_sec;         /* Max single-tick dt before safety detach (s) */
    float detach_speed_loss;         /* Velocity fraction lost on detach (0.0 = 100% preserved) */
    float auto_mantle_sec;           /* Post-detach auto-mantle grace timer duration (s) */
    int   grapple_detach_grants_lurch; /* 0 = authentic (jump only), 1 = detach opens lurch */

    /* Distance-scaled cooldown (R5 model) */
    float grace_period_sec;          /* Early cancel refund window (s) */
    float grace_max_travel_m;        /* Max 2D travel eligible for grace refund (m) */
    float cd_min_sec;                /* Minimum cooldown at <= cd_min_dist_m (s) */
    float cd_max_sec;                /* Maximum cooldown at >= cd_max_dist_m (s) */
    float cd_min_dist_m;             /* Min 2D distance for scaling (m) */
    float cd_max_dist_m;             /* Max 2D distance for scaling (m) */
    float post_track_speed_mps;      /* Post-detach speed threshold to keep tracking distance (m/s) */
    float post_track_max_sec;        /* Max total tracking duration from attach (s) */
    float cooldown_scale;            /* Final cooldown multiplier (0.0 = instant practice) */

    /* ---- Host movement solvers. Power/charges are Pilot only. ---- */
    int   solver;                    /* gr_solver_t */
    float reel_start_impulse;        /* Closing speed added when the pull starts, up to pull_speed_ramp_min (m/s) */
    float reel_arrive_slow_m;        /* Let go this close to the hook... */
    float reel_arrive_fast_m;        /* ...and up to this far when closing fast (m) */
    float reel_arrive_boost;         /* Upward boost on reaching the hook, and the speed it stops at (m/s) */
    float reel_away_speed;           /* Moving away from the hook faster than this lets go (m/s) */
    float reel_away_boost;           /* Upward boost when that happens, and the speed it stops at (m/s) */
    float reel_release_loss;         /* Speed lost on every release after the pull started (m/s)... */
    float reel_release_loss_floor;   /* ...but never below this speed (m/s) */
    float reel_slow_wall_sec;        /* low_speed_time_sec while wall running (s) */
    float reel_slow_ground_sec;      /* ...and on the ground (s) */
    float reel_gravity_min;          /* Share of normal gravity while reeling */
    float reel_gravity_max;          /* ...when pulling away from the hook or pushing below it */
    float reel_push_under;           /* How strongly pushing below the hook counts */
    float reel_air_speed;            /* Air control target speed while reeling (m/s) */
    float reel_air_accel;            /* Air control acceleration while reeling (m/s^2) */
    float power_max;                 /* Full charge */
    float power_cost;                /* Used when the pull starts; needed to fire */
    float power_regen;               /* Charge per second (divided by cooldown_scale) */
    float power_regen_delay_sec;     /* Recharging waits this long after a pull starts (s) */
} gr_params_t;

typedef struct gr_input {
    float dt_sec;
    float pos[3];             /* Player feet position in Z-up meters */
    float vel[3];             /* Player current 3D velocity in m/s */
    float wish_forward;       /* -1..+1 (W=+1, S=-1) */
    float wish_right;         /* -1..+1 (D=+1, A=-1) */
    float cam_yaw_rad;        /* 0=+Y Forward, +CCW around +Z */
    float cam_pitch_rad;      /* Positive upward, radians */
    float eye_height_m;       /* Eye offset above feet (<=0 uses params->eye_height_m) */
    float qm_gravity;         /* Gravity magnitude m/s^2 (<=0 defaults to 19.0f) */
    float qm_jump_speed;      /* Jump speed m/s (<=0 defaults to 6.8f) */
    int   on_ground;
    int   grapple_pressed;    /* Rising edge of grapple input */
    int   grapple_held;       /* Grapple input currently held */
    int   jump_pressed;       /* Rising edge of jump input */
    int   crouch_pressed;     /* Rising edge of crouch input */
    int   crouch_held;        /* Crouch input currently held */
    int   safety_abort;       /* Host safety cancel (death, vehicle, pause, mode switch) */

    gr_raycast_fn_t raycast;
    void*           raycast_ctx;

    int   wall_running;       /* Reel solver only */
    /* Return zero for an expired or disabled target. Output starts zeroed. */
    int (*target)(int id, gr_target_t* out, void* user);
    void* target_ctx;
    int   jump_grace;         /* R5: host still accepts a late ground jump this tick */
} gr_input_t;

typedef struct gr_state {
    /* Primary phase & integrated kinematic output */
    gr_phase_t phase;
    float      pos[3];
    float      vel[3];
    int        vel_modified;
    int        release_ground;

    /* Hook, anchor & live geometry telemetry */
    float hook_pos[3];
    float anchor_pos[3];
    float anchor_normal[3];
    float pull_target[3];
    float attach_dist_m;
    float live_rope_len_m;
    float look_angle_deg;

    /* Travel, cooldown & post-detach tracking telemetry */
    float travel_2d_m;
    float cooldown_remaining_sec;
    float apex_cd_equiv_sec;
    int   is_post_tracking;
    float post_detach_mantle_timer;

    /* Idle/retract range preview telemetry */
    int   preview_in_range;
    float preview_dist_m;
    float preview_point[3];

    /* Grapple-jump & detach diagnostics */
    gr_jump_grade_t    last_jump_grade;
    float              last_jump_delta_ms;
    gr_detach_reason_t last_detach_reason;
    float              peak_launch_speed_mps;

    /* Per-step event pulses (cleared every gr_step) */
    int just_fired;
    int just_attached;
    int just_detached;
    int grapple_jumped;
    int request_lurch_window;
    int slingshot_active;

    /* Internal state machine timers & trackers */
    float aim_dir[3];
    float shoot_origin[3];
    float shoot_elapsed_sec;
    float attach_age_sec;
    float pull_elapsed_sec;
    int   delay_completed;
    float total_track_elapsed_sec;
    float fire_buffer_timer;
    float low_speed_timer;
    float los_blocked_timer;
    float retract_vel_active;
    int   grapple_jumped_this_grapple;
    int   pre_attach_jump_active;
    float pre_attach_jump_elapsed_sec;
    float prev_pos[3];
    int   has_prev_pos;

    /* Reel solver */
    float power;              /* Current charge, 0..power_max */
    float since_pull_sec;     /* Time since the last pull started, for the recharge delay */
    float gravity_frac;       /* Gravity multiplier for the host while gr_is_reeling() */
    float check_vel[3];       /* Velocity at the previous release check */
    int preview_target_id, target_id;
    float local_point[3], local_normal[3], target_origin[3];
    int target_moved; /* Apply target_vel to target_id this step only */
    float target_vel[3];
} gr_state_t;

void gr_target_point(const gr_state_t* state, const gr_target_t* target, float out[3]);

/* Metadata & naming helpers */
const char* gr_preset_name(gr_preset_id_t preset);
const char* gr_preset_key(gr_preset_id_t preset);
int         gr_preset_from_name(const char* name, gr_preset_id_t* out_preset);
const char* gr_phase_name(gr_phase_t phase);
const char* gr_detach_reason_name(gr_detach_reason_t reason);
const char* gr_jump_grade_name(gr_jump_grade_t grade);

/* Parameter defaults & state initialization */
/* Apply R5 Pathfinder motion after selecting Apex defaults, before user overrides.
 * The host still runs normal movement, including jumps, through the delay and pull. */
void gr_params_r5(gr_params_t* params);
void gr_params_defaults(gr_preset_id_t preset, gr_params_t* out_params);
void gr_state_init(gr_state_t* state, const gr_params_t* params);

/* Returns 1 while player movement is attached (DELAY, PULLING, or SWINGING), 0 otherwise */
int gr_is_attached(const gr_state_t* state);

/* Returns 1 while the reel solver is pulling: the host applies gravity_frac and reel_air_* */
int gr_is_reeling(const gr_params_t* params, const gr_state_t* state);

/* Whole uses left / in a full charge. The rope solver has one use, ready when its cooldown is over. */
int gr_charges(const gr_params_t* params, const gr_state_t* state);
int gr_max_charges(const gr_params_t* params);

/* Let go without changing velocity (the host starts a mantle, for example) */
void gr_cancel(const gr_params_t* params, gr_state_t* state);

/* Compute 3D forward, horizontal forward, and horizontal right unit vectors in Z-up coords */
void gr_camera_basis(
    float cam_yaw_rad,
    float cam_pitch_rad,
    float out_fwd_3d[3],
    float out_fwd_xy[3],
    float out_right_xy[3]);

/*
 * Deterministic single-tick grapple physics step.
 * `in_state` and `out_state` may alias.
 */
void gr_step(
    const gr_params_t* params,
    const gr_input_t*  input,
    const gr_state_t*  in_state,
    gr_state_t*        out_state);

#ifdef __cplusplus
}
#endif

#endif /* GRAPPLE_PHYSICS_H */
