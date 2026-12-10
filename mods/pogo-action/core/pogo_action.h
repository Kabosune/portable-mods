/*
 * pogo_action.h - Pure-C11 third-person pogo-bounce action-platformer feel core.
 *
 * Covers the gravity model (fall multiplier, variable-height jump, jump-cut
 * spike, coyote time), ground/air movement with sprint burst and air-stall,
 * dash, dive, pogo bounce, hit-stop, a 3-hit combo, a third-person orbit
 * camera (auto-turn, auto-pitch safe zone, strafe tilt, sprint FOV) and
 * lock-on target selection. Collision and move-and-slide stay with the host.
 *
 * Coordinate frame: right-handed Y-up in meters and seconds (Godot style).
 *   +Y = Up. Character facing yaw `facing_rad` (radians) points along
 *     facing_dir = ( sin(facing), 0, cos(facing) )        (0 faces +Z)
 *   Camera orbit angles are kept in DEGREES (the tuned values are degrees):
 *     cam_yaw_deg   rotates the orbit arm around +Y; cam_pitch_deg > 0 looks up.
 *     camera forward = ( -sin(yaw)cos(pitch), sin(pitch), -cos(yaw)cos(pitch) )
 *     camera right   = (  cos(yaw),           0,          -sin(yaw)          )
 *     (yaw 0, pitch 0 looks down -Z; decreasing yaw turns the view right.)
 *
 * Stepping: call pa_step() once per fixed physics tick with the time-scaled dt,
 * pa_camera_step() once per rendered frame, and pa_hitstop_update() once per
 * rendered frame with the REAL (unscaled) frame time to get the time scale.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef POGO_ACTION_H
#define POGO_ACTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Presets                                                                   */
/* ------------------------------------------------------------------------- */

typedef enum pa_preset_id {
    PA_PRESET_PROTOTYPE = 0, /* Tuned prototype feel, quirks included (default) */
    PA_PRESET_FIXED     = 1, /* Quirks corrected; dash_speed 38.5 keeps the dash distance */
    PA_PRESET_COUNT     = 2
} pa_preset_id_t;

/* ------------------------------------------------------------------------- */
/* Buttons (bitmask) and events (bitmask)                                    */
/* ------------------------------------------------------------------------- */

enum {
    PA_BTN_JUMP    = 1u << 0,
    PA_BTN_DASH    = 1u << 1,
    PA_BTN_DIVE    = 1u << 2,
    PA_BTN_SPRINT  = 1u << 3,
    PA_BTN_ATTACK  = 1u << 4, /* Normal attack: opens the pogo hitbox window */
    PA_BTN_COMBO   = 1u << 5, /* Special attack: 3-hit lunge combo */
    PA_BTN_LOCK_ON = 1u << 6
};

enum {
    PA_EV_JUMP          = 1u << 0,
    PA_EV_DASH          = 1u << 1,
    PA_EV_DASH_END      = 1u << 2,
    PA_EV_DIVE          = 1u << 3,  /* Dive applied this tick (fires every held tick) */
    PA_EV_SPRINT_BURST  = 1u << 4,
    PA_EV_AIR_STALL     = 1u << 5,
    PA_EV_ATTACK        = 1u << 6,  /* Normal attack started (host enables hitbox) */
    PA_EV_COMBO_STEP    = 1u << 7,  /* pa_output_t.combo_step holds 1..3 */
    PA_EV_POGO          = 1u << 8,  /* pa_output_t.pogo_count holds how many fired */
    PA_EV_HITSTOP       = 1u << 9,  /* At least one hit-stop request this tick */
    PA_EV_LOCK_ON       = 1u << 10,
    PA_EV_LOCK_OFF      = 1u << 11,
    PA_EV_HIT_CONFIRM   = 1u << 12  /* A damageable body was hit (host applies damage) */
};

/* Final animation the prototype leaves playing each tick (airborne always reads JUMP). */
typedef enum pa_anim {
    PA_ANIM_IDLE = 0,
    PA_ANIM_WALK = 1,
    PA_ANIM_JUMP = 2
} pa_anim_t;

#define PA_HITSTOP_MAX_PENDING 8

/* ------------------------------------------------------------------------- */
/* Parameters                                                                */
/* ------------------------------------------------------------------------- */

typedef struct pa_params {
    /* Ground & air movement */
    float max_speed;              /* Run speed (m/s) */
    float acceleration;           /* Ground accel toward target speed, per axis (m/s^2) */
    float air_control;            /* Air accel multiplier on `acceleration` */
    float ground_friction;        /* Decel with no input on floor or while dashing (m/s^2) */
    float air_friction;           /* Decel with no input in the air (m/s^2) */
    float sprint_multiplier;      /* Sprint target speed = max_speed * this */
    float sprint_boost;           /* Extra speed on the sprint-press burst (m/s) */
    float sprint_burst_cooldown;  /* Horizontal burst cooldown (s), cleared on floor and pogo */
    float sprint_stall_cooldown;  /* Air-stall cooldown (s), cleared on floor and pogo */
    float facing_turn_rate;       /* lerp_angle weight per second toward move direction */

    /* Gravity & jump */
    float gravity;                /* Base gravity (m/s^2, positive = down) */
    float fall_gravity_mult;      /* Applied while vel.y < 0 */
    float low_jump_gravity_mult;  /* Applied while rising without the hold keep-alive */
    float jump_velocity;          /* Jump launch speed (m/s) */
    float jump_hold_time;         /* Hold window that keeps base gravity while rising (s) */
    float jump_cut_gravity_mult;  /* Gravity spike after releasing jump while rising */
    float jump_cut_time;          /* Duration of the jump-cut spike (s) */
    float coyote_time;            /* Grace window after leaving the floor (s) */

    /* Dash & dive */
    float dash_speed;             /* Dash burst speed along facing (m/s); Fixed 38.5 (no double move) */
    float dash_duration;          /* Dash duration (s); gravity is off while dashing */
    float dash_exit_speed;        /* Horizontal speed cap when a dash ends (m/s, direction kept); 0 = off */
    float dive_down_speed;        /* Forced fall speed while diving (m/s, positive = down) */
    float dive_forward_speed;     /* Forward speed along facing while diving with input (m/s) */

    /* Pogo bounce */
    float pogo_velocity;          /* Upward velocity floor on pogo (m/s) */
    float pogo_gravity_mult;      /* Gravity multiplier while pogo-rising */
    float pogo_hold_time;         /* Hold-attack keep-alive window (s) */

    /* Hit-stop */
    float hitstop_time_scale;     /* Engine time scale while a hit-stop is active */
    float pogo_hitstop;           /* Requested hit-stop on pogo (s) */
    float hit_hitstop;            /* Requested hit-stop on a damageable hit (s) */

    /* Normal attack (pogo hitbox) */
    float attack_window;          /* Hitbox active time after attack press (s) */
    float attack_box_offset[3];   /* Hitbox center in the facing frame (x right, y up, z forward) */
    float attack_box_size[3];     /* Hitbox full extents in the facing frame (m) */

    /* Combo */
    int   combo_hits;             /* Hits per string before the cooldown */
    float combo_window;           /* Time to press the next hit before the string resets (s) */
    float combo_attack_delay;     /* Minimum time between hits (s) */
    float combo_cooldown;         /* Cooldown after the last hit of a string (s) */
    float combo_lunge_speed;      /* Horizontal lunge along facing on each hit (m/s) */
    float combo_air_float;        /* vel.y set on each hit while airborne (m/s) */

    /* Third-person camera */
    float base_fov_deg;           /* Vertical FOV (deg) */
    float sprint_fov_deg;         /* Vertical FOV while sprint is held (deg) */
    float fov_lerp_rate;          /* FOV lerp weight per second */
    float tilt_deg;               /* Strafe roll at full side input (deg) */
    float tilt_lerp_rate;         /* Roll lerp weight per second */
    float turn_max;               /* Auto-turn max speed (units; deg/s = units * turn_deg_per_unit) */
    float turn_deg_per_unit;      /* Auto-turn unit -> deg/s */
    float turn_delay;             /* Delay before auto-turn starts (s) */
    float turn_ramp;              /* Auto-turn ramp (units per second) */
    float manual_override_time;   /* Auto-turn/pitch suppressed after manual look (s) */
    float auto_pitch_speed;       /* Auto-pitch speed back into the safe zone (deg/s) */
    float pitch_neutral_low_deg;  /* Safe zone low edge (deg) */
    float pitch_neutral_high_deg; /* Safe zone high edge (deg) */
    float pitch_min_deg;          /* Manual pitch clamp (deg) */
    float pitch_max_deg;          /* Manual pitch clamp (deg) */
    float mouse_deg_per_px;       /* Mouse look (deg per pixel) */
    float stick_look_deg;         /* Stick look at full deflection: deg per frame, or deg/s (see quirk) */
    float stick_look_threshold_sq;/* Stick look ignored below this squared length */
    float cam_pivot_offset[3];    /* Orbit pivot relative to the character origin (m) */
    float cam_distance;           /* Orbit arm length (m) */

    /* Lock-on */
    float lock_range;             /* Max target distance (m) */
    float lock_min_alignment;     /* Min dot(search_dir, dir_to_target) */
    int   lock_toggle;            /* 1 = press toggles, 0 = hold */
    float lock_pitch_limit_deg;   /* Locked camera pitch clamp (deg) */
    float lock_cam_lerp_rate;     /* Locked camera lerp weight per second */
    float lock_target_height;     /* Aim point above the target origin (m) */

    /* Prototype quirks (1 = reproduce the prototype, 0 = corrected) */
    int   quirk_dash_double_move;     /* Dash ticks move twice: ~2x dash distance */
    int   quirk_hitstop_short;        /* Hit-stop lasts duration*0.05 real s; first expiry restores */
    int   quirk_pogo_any_hit;         /* Any airborne hitbox hit pogos (walls, floor too) */
    int   quirk_pogo_double_on_damage;/* Damageable airborne hit fires pogo twice */
    int   quirk_combo_dive_lock_always;/* Combo press sets dive lock even on cooldown */
    int   quirk_move_basis_pitch;     /* Move/lock-on direction built from the pitched camera basis */
    int   quirk_stick_look_per_frame; /* Stick look is per frame (frame-rate dependent) */
    int   quirk_dash_no_input_friction;/* Dash without move input is braked by ground friction */
} pa_params_t;

/* ------------------------------------------------------------------------- */
/* Host -> core data                                                         */
/* ------------------------------------------------------------------------- */

typedef struct pa_hit {
    int damageable;  /* Body can take damage (host applies the damage itself) */
    int pogoable;    /* Host-flagged pogo surface (spikes, hazards); used when quirk_pogo_any_hit = 0 */
} pa_hit_t;

typedef struct pa_target {
    int32_t id;          /* Stable host id (>= 0) */
    float   pos[3];      /* World position (Y-up meters) */
} pa_target_t;

typedef struct pa_input {
    float    dt;          /* Physics tick, already time-scaled by the host (s) */
    float    move[2];     /* Move stick after host deadzone: [0] right +, [1] forward +, |v| <= 1 */
    uint32_t held;        /* PA_BTN_* currently held */
    uint32_t pressed;     /* PA_BTN_* rising edges this tick */
    uint32_t released;    /* PA_BTN_* falling edges this tick */
    int      on_floor;    /* Floor contact from the host's last move-and-slide */
    float    pos[3];      /* Character world position (lock-on) */

    const pa_hit_t*    hits;          /* Hitbox contacts since the last tick (may be NULL) */
    int                hit_count;
    const pa_target_t* targets;       /* Lock-on candidates (may be NULL) */
    int                target_count;
} pa_input_t;

typedef struct pa_camera_input {
    float dt;             /* Frame time as the host's frame callback sees it (s) */
    float move[2];        /* Same move vector as pa_input_t */
    float look_stick[2];  /* Look stick after deadzone: [0] right +, [1] up + */
    float mouse_px[2];    /* Mouse delta this frame in pixels: [0] right +, [1] down + */
    int   sprint_held;
    float pos[3];         /* Character world position */
    int   has_target_pos; /* 1 = use target_pos below for the locked target, 0 = last physics value */
    float target_pos[3];
} pa_camera_input_t;

/* ------------------------------------------------------------------------- */
/* State & output                                                            */
/* ------------------------------------------------------------------------- */

typedef struct pa_state {
    /* Persistent velocity: host writes the post-collision velocity back (pa_apply_move_result) */
    float vel[3];
    float facing_rad;

    /* Gravity / jump */
    float jump_hold_timer;
    float jump_cut_timer;
    float coyote_timer;
    int   pogo_boosting;
    float pogo_hold_timer;

    /* Dash / dive / sprint */
    int   dashing;
    float dash_timer;
    int   dive_locked;
    float sprint_burst_timer;
    float sprint_stall_timer;

    /* Attack & combo */
    float attack_timer;      /* > 0 while the normal-attack hitbox is open */
    int   combo_count;
    float combo_timer;
    float combo_delay_timer;
    float combo_cooldown_timer;

    /* Lock-on */
    int     locked;
    int32_t lock_id;
    float   lock_pos[3];     /* Last known target position */

    /* Hit-stop (real time). Each request keeps its own real-time expiry. */
    int   hitstop_active;    /* 1 while the time scale is held down */
    int   hitstop_count;     /* Pending requests in hitstop_pending */
    float hitstop_pending[PA_HITSTOP_MAX_PENDING]; /* Real seconds left per request */

    /* Camera */
    float cam_yaw_deg;
    float cam_pitch_deg;
    float cam_roll_deg;
    float cam_fov_deg;
    float turn_delay_timer;
    float turn_speed;
    float manual_timer;
    float last_move_x;
} pa_state_t;

typedef struct pa_output {
    float     move_vel[3];   /* Velocity the host integrates this tick (move-and-slide input) */
    uint32_t  events;        /* PA_EV_* */
    int       pogo_count;    /* Pogo bounces fired this tick */
    int       combo_step;    /* 1..combo_hits when PA_EV_COMBO_STEP */
    int       hitstop_requests;
    float     hitstop_longest;   /* Longest requested hit-stop this tick (s, before the quirk scale) */
    pa_anim_t anim;
    int       fx_dash_trail;     /* Dashing, or sprinting with move input */
    int       fx_sprint_ground;  /* On floor, sprinting with move input */
    int       double_move;       /* 1 when move_vel carries the dash double-move */
    float     kept_vel[3];       /* Velocity kept after this tick before collision (== state.vel) */
} pa_output_t;

/* ------------------------------------------------------------------------- */
/* API                                                                       */
/* ------------------------------------------------------------------------- */

const char* pa_preset_name(pa_preset_id_t preset);
const char* pa_preset_key(pa_preset_id_t preset);
int         pa_preset_from_name(const char* name, pa_preset_id_t* out_preset);
void        pa_preset_defaults(pa_preset_id_t preset, pa_params_t* out_params);

void pa_state_init(pa_state_t* state, const pa_params_t* params, float facing_rad, float cam_yaw_deg);

/* Rising / falling edges from the previous and current held masks. */
void pa_button_edges(uint32_t prev_held, uint32_t held, uint32_t* out_pressed, uint32_t* out_released);

/* One fixed physics tick. Returns 0 (and leaves state untouched) when dt is not finite or <= 0. */
int pa_step(const pa_params_t* params, const pa_input_t* input, pa_state_t* state, pa_output_t* out);

/*
 * After the host moved the character with out->move_vel and collision adjusted it,
 * pass the slid velocity here. Without a double move this sets state->vel = slid_vel.
 * With a double move each axis is rescaled by kept/move so a blocked axis stays blocked.
 */
void pa_apply_move_result(pa_state_t* state, const pa_output_t* out, const float slid_vel[3]);

/* One rendered frame of the orbit camera (FOV, auto-turn, auto-pitch, tilt, look, lock-on). */
void pa_camera_step(const pa_params_t* params, const pa_camera_input_t* input, pa_state_t* state);

/* Camera world pose without collision: pivot + arm. Host shortens the arm on collision. */
void pa_camera_pose(const pa_params_t* params, const pa_state_t* state, const float char_pos[3],
                    float out_pivot[3], float out_cam_pos[3], float out_forward[3]);

/* Orbit arm basis from yaw/pitch (degrees): right, up and back (= -forward) unit vectors. */
void pa_camera_basis(float yaw_deg, float pitch_deg, float out_right[3], float out_up[3], float out_back[3]);

/*
 * Advance hit-stop by REAL (unscaled) seconds; returns the time scale to apply
 * (params->hitstop_time_scale while active, otherwise 1).
 */
float pa_hitstop_update(const pa_params_t* params, pa_state_t* state, float real_dt);

/* Lock-on selection: returns the index into `targets`, or -1. Uses the camera stored in state. */
int pa_select_lock_target(const pa_params_t* params, const pa_state_t* state, const float pos[3],
                          const float move[2], const pa_target_t* targets, int target_count);

/* Normal-attack hitbox in world space (center, half extents, yaw = facing_rad). */
void pa_attack_box(const pa_params_t* params, const pa_state_t* state, const float char_pos[3],
                   float out_center[3], float out_half[3]);

/* Camera-relative horizontal move direction (unit, y = 0); returns 0 when there is no input. */
int pa_move_direction(const pa_params_t* params, const pa_state_t* state, const float move[2], float out_dir[3]);

/* Godot-compatible helpers (exposed for ports and tests). */
float pa_move_toward(float from, float to, float delta);
float pa_lerp_angle(float from, float to, float weight);

#ifdef __cplusplus
}
#endif

#endif /* POGO_ACTION_H */
