/*
 * trackpad_aim.h - Engine-agnostic pure-C11 controller-trackpad aiming core.
 *
 * Turns controller touchpad fingers (DualSense / DualShock 4 touchpad, Steam Deck trackpads,
 * any pad SDL3 reports through SDL_GetNumGamepadTouchpads) into a relative "trackpad as mouse"
 * look delta, with the same velocity acceleration and smoothing as mods/touch-controls
 * (shared tc_look_accel.h), plus optional trackball-style inertia.
 *
 * Zero OS, SDL or engine dependencies. Compiles under C11 with strict warnings and from C++.
 *
 * Coordinate / sign conventions:
 *   Finger input:  normalized pad coordinates in [0, 1] (+x right, +y DOWN), exactly what SDL3
 *                  SDL_GamepadTouchpadEvent / SDL_GetGamepadTouchpadFinger report.
 *   Pad heights:   travel is measured in pad heights (x travel is scaled by the pad's physical
 *                  width / height aspect) so a swipe of equal length turns equally on both axes.
 *   Look output:   per-frame delta = travel (pad heights) * sensitivity (+dx right, +dy up).
 *                  The unit is the sensitivity's unit (the sandbox uses degrees).
 */

#ifndef TRACKPAD_AIM_H
#define TRACKPAD_AIM_H

#include "tc_look_accel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TPA_MAX_PADS    4
#define TPA_MAX_FINGERS 8 /* Fingers tracked per pad (DualSense reports 2) */

/* Physical width / height of common pads (normalized coords are stretched to [0, 1] per axis) */
#define TPA_ASPECT_DUALSHOCK 2.0f /* DualSense / DualShock 4 touchpad (~1920 x 943 / 1080 counts) */
#define TPA_ASPECT_SQUARE    1.0f /* Steam Deck / Steam Controller pads */

/* Recommended defaults (speeds in pad heights per second) */
#define TPA_DEFAULT_SENS          100.0f /* Output units (deg) per pad height of travel */
#define TPA_ACCEL_RECOMMENDED     0.04f  /* Gain per (pad-h/s above threshold)^exponent */
#define TPA_ACCEL_THRESHOLD       3.0f   /* pad-h/s (~90-100 mm/s): slower swipes are exactly 1:1 */
#define TPA_ACCEL_EXPONENT        1.5f
#define TPA_ACCEL_MAX             2.5f
#define TPA_ACCEL_Y_SCALE         0.5f
#define TPA_ACCEL_SPEED_TAU       0.04f
#define TPA_INERTIA_FRICTION      3.0f   /* 1/s exponential decay of the rolling speed */
#define TPA_INERTIA_MIN_SPEED     60.0f  /* Output units/s: slower releases do not roll (stops below 10% of it) */
#define TPA_INERTIA_VEL_TAU       0.05f  /* Release-velocity estimate low-pass (s) */

/* Which part of a single-touchpad device aims (DualSense / DualShock 4) */
typedef enum tpa_area {
    TPA_AREA_WHOLE      = 0,
    TPA_AREA_RIGHT_HALF = 1, /* Fingers must land at x >= 0.5; the left half stays free */
    TPA_AREA_COUNT      = 2
} tpa_area_t;

/* Which pad aims on a multi-pad device (Steam Deck: pad 0 = left, 1 = right) */
typedef enum tpa_pad_pick {
    TPA_PAD_RIGHT = 0, /* Last (rightmost) pad: Steam Deck right pad */
    TPA_PAD_LEFT  = 1, /* Pad 0 */
    TPA_PAD_COUNT = 2
} tpa_pad_pick_t;

typedef enum tpa_phase {
    TPA_DOWN = 0,
    TPA_MOVE = 1,
    TPA_UP   = 2
} tpa_phase_t;

typedef struct tpa_cfg {
    int               enabled;
    float             sens_x;          /* Output per pad height of horizontal travel (0..2000) */
    float             sens_y;          /* Output per pad height of vertical travel (0..2000) */
    int               invert_y;        /* 1 = swiping up looks down */
    tc_accel_params_t accel;           /* Shared curve; accel.accel = 0 turns it off */
    float             smoothing;       /* Output low-pass time constant, s (0 = off, 0..0.25) */
    int               inertia;         /* 1 = trackball: a flick keeps rolling after release */
    float             friction;        /* Rolling decay rate, 1/s (0.1..20) */
    float             inertia_min_speed; /* Output/s release speed needed to roll; stops below 10% of it */
    tpa_area_t        single_pad_area; /* Aiming area on a one-touchpad device */
    tpa_pad_pick_t    multi_pad;       /* Aiming pad on a multi-touchpad device */
} tpa_cfg_t;

typedef struct tpa_output {
    float dx, dy;    /* Per-frame look delta (+right, +up) */
    int   touching;  /* 1 while an aiming finger is down */
    int   rolling;   /* 1 while trackball inertia is coasting */
    int   any_down;  /* 1 while ANY finger is on ANY pad (hosts drop OS-mouse motion from the pad) */
    float speed;     /* Low-passed finger speed (pad heights / s) */
    float gain;      /* Horizontal acceleration multiplier this frame (>= 1) */
} tpa_output_t;

typedef struct tpa_ctx {
    tpa_cfg_t    cfg;          /* Edit freely between frames */
    int          num_pads;     /* Reported by the device; 0 = no touchpad */
    float        aspect;       /* Aim pad width / height */
    unsigned int down_mask[TPA_MAX_PADS]; /* Bit f set while finger f is down on pad p */
    int          aim_finger;   /* Finger index driving aim on the aim pad, -1 if none */
    float        last[2];      /* Last aiming finger position (normalized) */
    float        acc[2];       /* Accumulated travel since last update (pad heights, +y up) */
    float        speed;        /* Low-passed finger speed (pad heights / s) */
    float        smooth[2];    /* Smoothing reservoir */
    float        vel[2];       /* Low-passed output velocity (output/s) for the release flick */
    float        roll[2];      /* Rolling velocity (output/s) while coasting */
    int          rolling;
    int          release_pending; /* Aim finger lifted since the last update (inertia check) */
    tpa_output_t out;
} tpa_ctx_t;

void tpa_cfg_defaults(tpa_cfg_t* cfg); /* Enabled, 100/100, recommended accel, no inertia, whole pad, right pad */
void tpa_init(tpa_ctx_t* ctx);          /* Default cfg, no device */

/* Device change: number of touchpads (0 = none) and the aim pad's physical width / height
 * (TPA_ASPECT_*; <= 0 picks DualShock for one pad and square otherwise). Releases all fingers. */
void tpa_set_device(tpa_ctx_t* ctx, int num_pads, float aspect);

/* Aim pad index for the current device & cfg, or -1 when there is no touchpad */
int tpa_aim_pad(const tpa_ctx_t* ctx);

/* Feed one SDL touchpad event. Returns 1 if the finger drives aiming. Out-of-range pads / fingers
 * are ignored. A DOWN on the aim pad (inside the aiming area) stops any trackball roll. */
int tpa_touch(tpa_ctx_t* ctx, int pad, int finger, tpa_phase_t phase, float x, float y);

/* Release every finger and stop rolling (focus loss, controller UI, disconnect) */
void tpa_reset(tpa_ctx_t* ctx);

/* Per-frame step: consumes accumulated travel. dt_sec <= 0 or non-finite: zero delta, state kept.
 * With cfg.enabled == 0 the output is zero and travel is discarded (any_down is still reported). */
const tpa_output_t* tpa_update(tpa_ctx_t* ctx, float dt_sec);

#ifdef __cplusplus
}
#endif

#endif /* TRACKPAD_AIM_H */
