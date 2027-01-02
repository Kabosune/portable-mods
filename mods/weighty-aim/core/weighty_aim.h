/*
 * weighty_aim.h - Engine-agnostic pure-C11 stick response, look acceleration, and GyroWiki gyro aim.
 *
 * Per-player, zero OS or engine dependencies. Compiles cleanly under C11 with strict warnings.
 *
 * Coordinate / sign conventions:
 *   Stick input:  normalized [-1, +1] per axis (x = right, y = up/down as supplied by host).
 *   Gyro sensor:  SDL-style right-handed angular velocity in degrees/second:
 *                   gyro_deg_s[0] = pitch (+ tilts far edge up)
 *                   gyro_deg_s[1] = yaw   (+ turns controller left)
 *                   gyro_deg_s[2] = roll  (+ rolls controller counter-clockwise / steers left)
 *                 Accelerometer vector in any consistent gravity unit (m/s^2 or g).
 *   Gyro output:  in-game rotation delta in degrees for this frame:
 *                   out_yaw_deg   (+ turns camera right)
 *                   out_pitch_deg (+ pitches camera up; inverted when invert_y != 0)
 *                 invert_x flips the final horizontal output (any space).
 *                 invert_yaw / invert_roll flip the sign of that controller axis before
 *                 the Gyro Space mapping, so they compose with every space (e.g. in
 *                 Local (Yaw + Roll) they decide whether yaw and roll agree or oppose).
 *   Flick Stick:  stick angle measured from up/forward, + clockwise (stick right = +pi/2);
 *                 output is a yaw delta in degrees for this frame (+ turns camera right).
 */

#ifndef WEIGHTY_AIM_H
#define WEIGHTY_AIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WA_NUM_CUSTOM_CURVES 3
#define WA_GRAPH_MAX_SAMPLES 65

/* Curve slope readout (wa_curve_graph_t): slopes are of the unit curve out = curve(n) on the
 * normalized deflection n (1.0 = linear), before deadzones, anti-deadzone and sensitivity. */
#define WA_SLOPE_INFINITE   1.0e6f /* Sentinel for a vertical tangent (Bezier x1 = 0 or x2 = 1) */
#define WA_SLOPE_DEAD_START 0.2f   /* start_slope below this sets warn_dead_start */
#define WA_SLOPE_STEEP_EDGE 2.6f   /* end_slope above this (or Bezier x2 = 1) sets warn_steep_edge */

typedef enum wa_curve {
    WA_CURVE_CLASSIC  = 0, /* Host game's native response (sensitivity & look acceleration still apply) */
    WA_CURVE_LINEAR   = 1, /* out = n */
    WA_CURVE_BALANCED = 2, /* Cubic Bezier (0.16, 0.00, 1.00, 0.84): ease-in with a steep edge */
    WA_CURVE_CUSTOM1  = 3, /* Cubic Bezier (0,0)->(1,1) slot 1 */
    WA_CURVE_CUSTOM2  = 4, /* Cubic Bezier (0,0)->(1,1) slot 2 */
    WA_CURVE_CUSTOM3  = 5, /* Cubic Bezier (0,0)->(1,1) slot 3 */
    WA_CURVE_STEADY   = 6, /* out = n^1.5 */
    /* Glide presets: cubic Beziers with a gentle (never flat) start and a quick, bounded edge.
     * Appended after Steady so saved integer values keep meaning the same curve. */
    WA_CURVE_GLIDE_PRECISE    = 7,  /* Cubic Bezier (0.40, 0.16, 0.70, 0.40): slow start, quick edge */
    WA_CURVE_GLIDE            = 8,  /* Cubic Bezier (0.30, 0.12, 0.70, 0.45): custom slot seed */
    WA_CURVE_GLIDE_BALANCED   = 9,  /* Cubic Bezier (0.22, 0.08, 0.81, 0.60): smoother mid-range */
    WA_CURVE_GLIDE_RESPONSIVE = 10, /* Cubic Bezier (0.25, 0.15, 0.70, 0.60): livelier start, mild edge */
    WA_CURVE_COUNT            = 11
} wa_curve_t;

typedef enum wa_boost_mode {
    WA_BOOST_OFF     = 0,
    WA_BOOST_INSTANT = 1,
    WA_BOOST_RAMPED  = 2,
    WA_BOOST_COUNT   = 3
} wa_boost_mode_t;

typedef enum wa_gyro_mode {
    WA_GYRO_OFF    = 0,
    WA_GYRO_ALWAYS = 1,
    WA_GYRO_AIMING = 2,
    WA_GYRO_COUNT  = 3
} wa_gyro_mode_t;

typedef enum wa_gyro_space {
    WA_GYRO_SPACE_PLAYER     = 0, /* Gravity-aligned yaw from turning and leaning (default) */
    WA_GYRO_SPACE_LOCAL      = 1, /* Controller's local yaw axis only */
    WA_GYRO_SPACE_LOCAL_YAW  = 1, /* Alias for WA_GYRO_SPACE_LOCAL */
    WA_GYRO_SPACE_LOCAL_ROLL = 2, /* Controller's local roll axis only (steering-wheel) */
    WA_GYRO_SPACE_LOCAL_BOTH = 3, /* Combined local yaw + roll (clamped to true speed) */
    WA_GYRO_SPACE_WORLD      = 4, /* Yaw about world up (gravity), pitch about the horizontal
                                   * axis; falls back to Player when no gravity is known yet */
    WA_GYRO_SPACE_COUNT      = 5
} wa_gyro_space_t;

/* Gyro button ("ratchet") behaviour, layered on top of wa_gyro_mode_t */
typedef enum wa_gyro_button_mode {
    WA_GYRO_BUTTON_ALWAYS_ON      = 0, /* Button ignored */
    WA_GYRO_BUTTON_OFF_WHILE_HELD = 1, /* Gyro disabled while the bound button is held */
    WA_GYRO_BUTTON_ON_WHILE_HELD  = 2, /* Gyro enabled only while the bound button is held */
    WA_GYRO_BUTTON_TOGGLE         = 3, /* Pressing the button toggles gyro ON/OFF, starts ON (default) */
    WA_GYRO_BUTTON_COUNT          = 4
} wa_gyro_button_mode_t;

typedef enum wa_gyro_status {
    WA_GYRO_STATUS_NOT_FOUND    = 0,
    WA_GYRO_STATUS_CALIBRATING  = 1,
    WA_GYRO_STATUS_READY        = 2,
    WA_GYRO_STATUS_UNCALIBRATED = 3
} wa_gyro_status_t;

/* Per-player stick response & look acceleration configuration */
typedef struct wa_stick_cfg {
    wa_curve_t curve;                            /* Default: WA_CURVE_CLASSIC */
    float      inner_deadzone;                   /* 0.00..0.40, default 0.01 */
    float      outer_deadzone;                   /* 0.10..1.00, default 0.95 (kept >= inner + 0.05) */
    float      bezier[4];                        /* Active custom curve: x1, y1, x2, y2 in [0,1] */
    float      bezier_profiles[WA_NUM_CUSTOM_CURVES][4];
    int        last_custom_curve;                /* 0..2: slot edited when moving sliders from built-in curve */
    int        game_builtin_deadzone;            /* 1 = keep host's built-in deadzone, 0 = bypass it */
    float      sensitivity;                      /* 0.25..2.50, default 1.0 */
    float      vertical_sens;                    /* 0.25..2.00, default 0.80 */
    float      ads_sensitivity;                  /* 0.10..2.00, default 0.75: look-stick multiplier while
                                                  * aiming down sights (see wa_stick_ads_multiplier) */

    /* Look acceleration */
    wa_boost_mode_t boost_mode;                  /* Default: WA_BOOST_RAMPED */
    float           boost_amount;                /* 1.0..4.0, default 2.0 */
    float           boost_threshold;             /* 0.3..1.0, default 0.9 */
    float           boost_delay;                 /* Seconds before ramp starts, default 0.1 */
    float           boost_time;                  /* Seconds to ramp 0->1 (smoothstep), default 0.25 */
    float           boost_vertical;              /* Vertical share of look acceleration (0..1), default 0.35 */

    /* Anti-deadzone: 0.00..0.40 of output, default 0.00 (off). Non-Classic curves only: just past
     * the inner deadzone the output jumps to this value and the curve is scaled into
     * [anti_deadzone, 1] (out = ad + (1 - ad) * curve(n) for n > 0, 0 inside the inner deadzone),
     * to cancel a hidden deadzone the host game applies after this mod. */
    float           anti_deadzone;
} wa_stick_cfg_t;

/* Per-player persistent stick runtime state */
typedef struct wa_stick_state {
    float boost_held;   /* Seconds held at or above look acceleration threshold */
    float boost_level;  /* Current look acceleration level 0..1 */
} wa_stick_state_t;

/* Gyro acceleration presets (simple mode). NONE = off. LOW/STANDARD/HIGH derive the fast
 * sensitivity from the slow one (1.5x / 2x / 3x) with Start At 0 and Full At 75 deg/s.
 * CUSTOM uses the raw sensitivity_fast / accel_start / accel_threshold values. */
typedef enum wa_gyro_accel_preset {
    WA_GYRO_ACCEL_NONE     = 0,
    WA_GYRO_ACCEL_LOW      = 1,
    WA_GYRO_ACCEL_STANDARD = 2,
    WA_GYRO_ACCEL_HIGH     = 3,
    WA_GYRO_ACCEL_CUSTOM   = 4,
    WA_GYRO_ACCEL_COUNT    = 5
} wa_gyro_accel_preset_t;

/* Per-player GyroWiki gyro configuration */
typedef struct wa_gyro_cfg {
    wa_gyro_mode_t  mode;             /* Default: WA_GYRO_OFF */
    float           sensitivity;      /* Natural units (1.0 = 1 real deg turns 1 in-game deg); the
                                       * "slow" sensitivity when accel is on: 0.0..20.0, default 2.5 */
    float           vertical;         /* Pitch share of horizontal: 0.0..2.0, default 0.75 */
    wa_gyro_space_t space;            /* Default: WA_GYRO_SPACE_PLAYER (hosts may pick per device) */
    wa_gyro_button_mode_t button_mode;/* Default: WA_GYRO_BUTTON_TOGGLE (starts ON; host owns binding) */
    int             invert_x;         /* 0 = normal, 1 = invert horizontal (yaw) output */
    int             invert_y;         /* 0 = normal, 1 = invert pitch (vertical output) */
    int             invert_yaw;       /* 0 = normal, 1 = invert controller yaw axis input */
    int             invert_roll;      /* 0 = normal, 1 = invert controller roll axis input */
    wa_gyro_accel_preset_t accel_preset; /* Default: WA_GYRO_ACCEL_NONE (off) */
    float           sensitivity_fast; /* CUSTOM: sensitivity at/above Full At: 0..40, default 5.0 */
    float           accel_start;      /* CUSTOM: "Start At" deg/s: 0..495, default 0 */
    float           accel_threshold;  /* CUSTOM: "Full At" deg/s, kept > Start At: 5..500, default 75 */
    float           tightening;       /* deg/s below which input scales linearly: 0..30, default 2.5 */
    float           smoothing;        /* Soft-tiered smoothing threshold deg/s (lower tier = half): 0..30, default 3.0 */
    float           player_relax;     /* Player-space yaw relax factor: 1.0..2.0, default 1.41 (~45 deg) */
    int             auto_calibrate;   /* 1 = auto-calibrate from ~1 s still windows (default ON) */
    int             pause_with_stick; /* 1 = ignore gyro while look stick moves (default OFF); with
                                       * Flick Stick on, hosts pass wa_flick_is_flicking() instead */
} wa_gyro_cfg_t;

#define WA_GYRO_ACCEL_MIN_SPAN   5.0f  /* Minimum deg/s gap enforced between Start At and Full At */
#define WA_GYRO_ACCEL_PRESET_FULL 75.0f /* Full At used by the LOW/STANDARD/HIGH presets */

/* Per-player persistent gyro runtime state */
typedef struct wa_gyro_state {
    int   available;     /* Non-zero if controller reported a gyro on last sample */
    float bias[3];       /* Calibration offset in deg/s (pitch, yaw, roll) */
    int   calibrated;    /* Non-zero once manual or auto calibration has settled */
    float calib_time;    /* Remaining manual calibration time in seconds */
    float calib_sum[3];  /* Running sum during manual calibration */
    int   calib_count;   /* Sample count during manual calibration */
    float still_time;    /* Seconds accumulated in the current auto-calibration still window */
    float still_sum[3];  /* Running gyro sum of the current still window */
    int   still_count;   /* Samples in the current still window */
    float still_grav[3]; /* Gravity direction when the still window started */
    float recal_pending[3]; /* Mean of the last still window that disagreed with the bias */
    int   recal_count;   /* Consecutive agreeing still windows that disagree with the bias */
    float grav[3];       /* Smoothed unit gravity vector from accelerometer */
    float smooth[2];     /* Smoothed (yaw, pitch) rates in deg/s */
    int   button_toggled_off; /* WA_GYRO_BUTTON_TOGGLE: 0 = gyro ON (default), 1 = toggled OFF */
    int   button_prev_held;   /* Previous frame button_held for rising-edge toggle detection */
} wa_gyro_state_t;

/* ---- Flick Stick (JibbSmart / GyroWiki) ---- */

#define WA_FLICK_SMOOTH_SAMPLES   8      /* Turn smoothing ring buffer length */
#define WA_FLICK_RELEASE_MARGIN   0.05f  /* Hysteresis: release below threshold - margin */
#define WA_FLICK_REF_DT           (1.0f / 60.0f) /* Turn Smoothing threshold is per 60 Hz frame */

typedef enum wa_flick_snap {
    WA_FLICK_SNAP_NONE  = 0, /* Flick by the exact stick angle (default) */
    WA_FLICK_SNAP_4WAY  = 1, /* Round the flick angle to the nearest 90 deg */
    WA_FLICK_SNAP_8WAY  = 2, /* Round the flick angle to the nearest 45 deg */
    WA_FLICK_SNAP_COUNT = 3
} wa_flick_snap_t;

/* Per-player Flick Stick configuration */
typedef struct wa_flick_cfg {
    int             enabled;     /* 1 = right stick is a flick stick (default OFF) */
    float           threshold;   /* Stick deflection that starts a flick: 0.5..1.0, default 0.9 */
    float           flick_time;  /* Seconds to complete a flick (ease-out): 0..0.5, default 0.1 */
    float           turn_smooth; /* Soft-tiered turn smoothing threshold in rad per 60 Hz frame
                                  * (lower tier = half): 0..0.5, default 0.1 (0 = off) */
    wa_flick_snap_t snap;        /* Flick angle snapping, default WA_FLICK_SNAP_NONE */
} wa_flick_cfg_t;

/* Per-player Flick Stick runtime state */
typedef struct wa_flick_state {
    int   engaged;                              /* Stick is past the threshold (turning) */
    float last_angle;                           /* Stick angle last frame while engaged (rad) */
    float flick_size;                           /* Current flick angle (rad, + = right) */
    float flick_elapsed;                        /* Seconds into the current flick */
    int   flicking;                             /* A flick is still being applied */
    float smooth_buf[WA_FLICK_SMOOTH_SAMPLES];  /* Turn smoothing ring buffer (rad) */
    int   smooth_index;
} wa_flick_state_t;

/* Convenience per-player bundle */
typedef struct wa_player {
    wa_stick_cfg_t   stick_cfg;
    wa_stick_state_t stick_state;
    wa_gyro_cfg_t    gyro_cfg;
    wa_gyro_state_t  gyro_state;
    wa_flick_cfg_t   flick_cfg;
    wa_flick_state_t flick_state;
} wa_player_t;

/* Raw controller motion sensor sample */
typedef struct wa_gyro_sensor {
    int   available;     /* 0 = no gyro on this controller */
    float gyro_deg_s[3]; /* Angular velocity in deg/s: { pitch, yaw, roll } */
    float accel[3];      /* Accelerometer reading (any non-zero gravity unit) */
} wa_gyro_sensor_t;

/* Precomputed data for rendering the Stick Response curve graph in any UI */
typedef struct wa_curve_graph {
    float y_max;                              /* max(sensitivity, 1.0f) */
    float inner_deadzone_x;                   /* [0..1], 0 for Classic */
    float outer_deadzone_x;                   /* [0..1], 1 for Classic */
    float grid_ticks[3];                      /* { 0.25f, 0.50f, 0.75f } */
    int   sample_count;                       /* Number of populated samples (<= WA_GRAPH_MAX_SAMPLES) */
    float curve_raw[WA_GRAPH_MAX_SAMPLES];    /* Curve output in turn-speed units */
    float curve_norm[WA_GRAPH_MAX_SAMPLES];   /* curve_raw / y_max, clamped to [0..1] */
    float linear_norm[WA_GRAPH_MAX_SAMPLES];  /* Linear reference (x / y_max), clamped to [0..1] */
    int   has_custom_handles;                 /* 1 if active curve is Custom 1-3 */
    float anchor0[2];                         /* Normalized graph coords (x, y) of (0,0) anchor */
    float control1[2];                        /* Normalized graph coords (x, y) of P1 */
    float control2[2];                        /* Normalized graph coords (x, y) of P2 */
    float anchor1[2];                         /* Normalized graph coords (x, y) of (1,1) anchor */
    int   has_live_marker;                    /* 1 if current stick deflection > 0.02 */
    float live_x;                             /* Normalized X of live stick deflection */
    float live_y;                             /* Normalized Y of live curve output */
    float anti_deadzone_y;                    /* Normalized Y of the step at inner_deadzone_x where the
                                               * curve starts (anti-deadzone * sens / y_max); 0 when off
                                               * or Classic */

    /* Slope readout (see WA_SLOPE_*), in units of the linear slope (1.0 = 1:1):
     *   Bezier curves (Balanced, Glide*, Custom 1-3):
     *     start_slope = y1 / x1, end_slope = (1 - y2) / (1 - x2); WA_SLOPE_INFINITE when the
     *     tangent is vertical (x1 = 0 with y1 > 0, x2 = 1 with y2 < 1). A degenerate end handle
     *     (x1 = y1 = 0, or x2 = y2 = 1) uses the limit through the other control point.
     *     peak_slope = steepest chord over 256 equal steps of n (always finite).
     *   Linear: 1 / 1 / 1.   Steady (n^1.5): 0 / 1.5 / 1.5 (computed from the derivative).
     *   Classic: all 0 and no warnings (the host's native response is unknown to the core).
     * Warnings: warn_dead_start = start_slope < WA_SLOPE_DEAD_START ("the first part of travel
     * will feel dead"); warn_steep_edge = end_slope > WA_SLOPE_STEEP_EDGE or Bezier x2 = 1
     * ("very steep at the edge: small shakes become big turns"). Balanced (0.16, 0, 1, 0.84)
     * sets both; the Glide presets set neither. */
    float start_slope;
    float end_slope;
    float peak_slope;
    int   warn_dead_start;
    int   warn_steep_edge;
} wa_curve_graph_t;

/* Metadata helpers */
const char* wa_curve_name(wa_curve_t curve);
const char* wa_boost_mode_name(wa_boost_mode_t mode);
const char* wa_gyro_mode_name(wa_gyro_mode_t mode);
const char* wa_gyro_space_name(wa_gyro_space_t space);
const char* wa_gyro_button_mode_name(wa_gyro_button_mode_t mode);
const char* wa_gyro_accel_preset_name(wa_gyro_accel_preset_t preset);
const char* wa_flick_snap_name(wa_flick_snap_t snap);
int         wa_is_custom_curve(wa_curve_t curve);

/*
 * Effective acceleration curve for cfg: returns 1 when acceleration is on and fills
 * slow/fast sensitivity and Start At / Full At (deg/s); returns 0 (fast = slow) when off.
 * Sensitivity is lerp(slow, fast, clamp((speed - start) / (full - start), 0, 1)).
 */
int wa_gyro_accel_curve(const wa_gyro_cfg_t* cfg, float* slow, float* fast, float* start, float* full);

/*
 * Select an acceleration preset. Switching to CUSTOM seeds the raw values from the current
 * effective curve (or fast = 2x slow, Start 0, Full 75 when acceleration was off).
 */
void wa_gyro_set_accel_preset(wa_gyro_cfg_t* cfg, wa_gyro_accel_preset_t preset);

/*
 * Clamp the CUSTOM acceleration values so 0 <= Start At, Start At + WA_GYRO_ACCEL_MIN_SPAN <= Full At
 * (Full At wins when the two collide), and fast sensitivity stays in 0..40.
 * Hosts call this after UI edits / config loads.
 */
void wa_gyro_sanitize_accel(wa_gyro_cfg_t* cfg);

/* Non-zero once an accelerometer has produced a gravity estimate (World / Player spaces). */
int wa_gyro_has_gravity(const wa_gyro_state_t* state);

/* Defaults, initialization & separate reset helpers */
void wa_stick_cfg_defaults(wa_stick_cfg_t* cfg);
void wa_gyro_cfg_defaults(wa_gyro_cfg_t* cfg);
void wa_stick_state_init(wa_stick_state_t* st);
void wa_gyro_state_init(wa_gyro_state_t* st);
void wa_player_init(wa_player_t* player);

void wa_reset_stick_response(wa_stick_cfg_t* cfg);
void wa_reset_boost(wa_stick_cfg_t* cfg);
void wa_reset_gyro(wa_gyro_cfg_t* cfg);
void wa_flick_cfg_defaults(wa_flick_cfg_t* cfg);
void wa_flick_state_init(wa_flick_state_t* st);
void wa_reset_flick(wa_flick_cfg_t* cfg); /* Tuning to defaults, keeps `enabled` */

/* Custom curve selection & editing */
void wa_select_curve(wa_stick_cfg_t* cfg, wa_curve_t curve);
void wa_curve_points_changed(wa_stick_cfg_t* cfg);

/* Pure math helpers */
float wa_bezier_eval(const float pts[4], float x);
float wa_curve_output(const wa_stick_cfg_t* cfg, float deflection);
int   wa_game_builtin_deadzone_wanted(const wa_stick_cfg_t* cfg, int force_original_aim);

/*
 * Process normalized look stick input (-1..+1 per axis) into turn rates.
 *
 * When force_original_aim != 0: returns 1:1 unmodded pass-through (stick_x, stick_y)
 * without mutating saved settings and clears look acceleration runtime state.
 * When dt_sec <= 0 or non-finite: returns (0, 0) and preserves runtime state.
 */
void wa_process_stick(
    const wa_stick_cfg_t* cfg,
    wa_stick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 dt_sec,
    int                   force_original_aim,
    float                 out_rate[2]);

/*
 * ADS look-stick multiplier: 1.0 at the hip, cfg->ads_sensitivity (clamped 0.10..2.00) at full ADS,
 * linear in the host's ADS blend `ads_amount` (0 = hip, 1 = fully aimed / scoped; a plain
 * aiming flag works too). It stacks on top of whatever zoom / FOV scaling the host already applies
 * (e.g. mods/zoom-sens focal-length scaling), so it is a pure "controller feel" preference.
 * Stick only: never apply it to mouse, gyro or Flick Stick.
 */
float wa_stick_ads_multiplier(const wa_stick_cfg_t* cfg, float ads_amount);

/*
 * wa_process_stick() followed by the ADS multiplier on both axes.
 * When force_original_aim != 0 the 1:1 pass-through is returned unscaled.
 */
void wa_process_stick_ads(
    const wa_stick_cfg_t* cfg,
    wa_stick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 ads_amount,
    float                 dt_sec,
    int                   force_original_aim,
    float                 out_rate[2]);

/* Populate UI-agnostic graph geometry for the Stick Response menu */
void wa_build_curve_graph(
    const wa_stick_cfg_t* cfg,
    float                 current_stick_mag,
    int                   sample_count,
    wa_curve_graph_t*     out_graph);

/* Gyro calibration, status, toggle & menu tick helpers */
void             wa_gyro_start_calibration(wa_gyro_state_t* state);
wa_gyro_status_t wa_gyro_status(const wa_gyro_state_t* state);
const char*      wa_gyro_status_text(const wa_gyro_state_t* state);
int              wa_gyro_toggle_active(const wa_gyro_state_t* state);
void             wa_gyro_set_toggle(wa_gyro_state_t* state, int active);

/*
 * Advance gyro sampling and calibration while the settings menu is open (game paused).
 * Falls back to 1/60 s when real_dt_sec <= 0, > 0.25 s, or non-finite.
 */
void wa_gyro_menu_tick(
    const wa_gyro_cfg_t*    cfg,
    wa_gyro_state_t*        state,
    const wa_gyro_sensor_t* sensor,
    float                   real_dt_sec);

/*
 * Process one frame of gyro input into in-game camera rotation deltas (degrees).
 * out_deg[0] = yaw (+right, flipped if invert_x), out_deg[1] = pitch (+up, flipped if invert_y).
 *
 * aiming:        host's ADS state, used by WA_GYRO_AIMING.
 * stick_moving:  non-zero while the look stick is deflected (pause_with_stick).
 * button_held:   non-zero while the host's bound gyro button is held (button_mode).
 *
 * When force_original_aim != 0: returns (0, 0) and resets smoothing state without
 * mutating saved settings.
 * When dt_sec <= 0 or non-finite: returns (0, 0) and preserves runtime state.
 */
void wa_process_gyro(
    const wa_gyro_cfg_t*    cfg,
    wa_gyro_state_t*        state,
    const wa_gyro_sensor_t* sensor,
    int                     aiming,
    int                     stick_moving,
    int                     button_held,
    float                   dt_sec,
    int                     force_original_aim,
    float                   out_deg[2]);

/*
 * Flick Stick math helpers.
 * wa_flick_stick_angle: angle of (x, y) from up/forward in radians, + clockwise
 *   (up = 0, right = +pi/2, left = -pi/2, down = +/-pi). Returns 0 for a centred stick.
 * wa_flick_wrap_pi: wraps an angle into [-pi, pi).
 * wa_flick_ease_out: quadratic ease-out 1 - (1 - t)^2 for t clamped to [0, 1].
 * wa_flick_snap_angle: rounds an angle to the nearest 90 deg (4-way) / 45 deg (8-way); NONE is a no-op.
 */
float wa_flick_stick_angle(float stick_x, float stick_y);
float wa_flick_wrap_pi(float angle_rad);
float wa_flick_ease_out(float t);
float wa_flick_snap_angle(wa_flick_snap_t snap, float angle_rad);

/* Non-zero while a flick is still being applied (used for Pause While Using Look Stick). */
int wa_flick_is_flicking(const wa_flick_state_t* state);

/*
 * Process one frame of Flick Stick input into a yaw delta in degrees (+ = right).
 * stick_x / stick_y are the raw normalized look stick (+x right, +y up/forward).
 *
 * Flick: when |stick| reaches cfg->threshold from below, the camera turns by the stick
 *   angle (snapped per cfg->snap) spread over cfg->flick_time with an ease-out curve. It is
 *   a relative yaw delta, not an absolute target, so gyro and other input keep applying. The
 *   per-frame deltas sum to exactly the flick angle and keep playing after release; a new
 *   flick that starts while one is unfinished first applies the old remainder at once.
 * Turn: while held past the threshold, the per-frame change in stick angle (wrapped to
 *   [-pi, pi)) is applied immediately through GyroWiki soft-tiered smoothing
 *   (cfg->turn_smooth); the smoothing buffer is cleared on release.
 * Release (hysteresis): only below threshold - WA_FLICK_RELEASE_MARGIN.
 * Pitch is never produced (gyro handles pitch in flick mode).
 *
 * When cfg->enabled == 0 or force_original_aim != 0: returns 0 and clears runtime state.
 * When dt_sec <= 0 or non-finite: returns 0 and preserves runtime state.
 */
float wa_process_flick(
    const wa_flick_cfg_t* cfg,
    wa_flick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 dt_sec,
    int                   force_original_aim);

#ifdef __cplusplus
}
#endif

#endif /* WEIGHTY_AIM_H */
