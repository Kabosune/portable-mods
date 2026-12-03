#ifndef SB_BRUSH_STROKE_H
#define SB_BRUSH_STROKE_H

/*
 * Brush Stroke tracking path (pure C11, no allocation, no globals).
 *
 * A single target glides around the player on a spherical shell. Yaw and pitch are each a sum
 * of BS_HARMONICS seeded sines with incommensurate frequencies, so the path is C-infinity
 * (no snaps, no instant reversals), never repeats as a single loop, and has hard analytic
 * bounds that hold for every t >= 0:
 *   |yaw|                   <= yaw_amp_deg
 *   |pitch - center_pitch|  <= pitch_amp_deg
 *   angular speed           <= peak_speed_deg_s       (combined yaw/pitch, deg/s)
 *   angular acceleration    <= bs_accel_cap(params)   (combined yaw/pitch, deg/s^2)
 * The caps are met by construction: the whole path's clock is scaled so the worst-case
 * (all harmonics aligned) speed and acceleration sit at or below the caps.
 * Yaw is relative to the trainer's forward axis (+ = right); pitch is + = up.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BS_HARMONICS 3

typedef struct bs_params {
    float    peak_speed_deg_s; /* cap on combined angular speed */
    float    yaw_amp_deg;      /* max |yaw| either side of forward */
    float    pitch_amp_deg;    /* max |pitch - center_pitch_deg| */
    float    center_pitch_deg; /* vertical centre of the stroke band */
    float    smoothness;       /* 0 = busy, wiggly strokes .. 1 = long gentle arcs */
    uint32_t seed;
} bs_params_t;

typedef struct bs_axis {
    float amp[BS_HARMONICS];   /* deg, all >= 0, sum == axis amplitude */
    float freq[BS_HARMONICS];  /* rad/s after time scaling */
    float phase[BS_HARMONICS]; /* rad */
} bs_axis_t;

typedef struct bs_path {
    bs_params_t params;        /* sanitized copy */
    bs_axis_t   yaw;
    bs_axis_t   pitch;
    float       speed_bound;   /* guaranteed max angular speed (<= peak_speed_deg_s) */
    float       accel_bound;   /* guaranteed max angular accel (<= accel_cap) */
    float       accel_cap;
} bs_path_t;

typedef struct bs_sample {
    float yaw_deg, pitch_deg;     /* position */
    float vel_yaw, vel_pitch;     /* deg/s */
    float acc_yaw, acc_pitch;     /* deg/s^2 */
} bs_sample_t;

/* Ranges enforced by bs_params_sanitize. */
#define BS_SPEED_MIN       5.0f
#define BS_SPEED_MAX     120.0f
#define BS_YAW_AMP_MIN     5.0f
#define BS_YAW_AMP_MAX   100.0f
#define BS_PITCH_AMP_MIN   1.0f
#define BS_PITCH_AMP_MAX  25.0f
#define BS_PITCH_LIMIT    35.0f /* |center +/- amp| never exceeds this: no overhead / underfoot */

void  bs_params_default(bs_params_t* p);
/* Clamp every field into range (NaN -> default). Keeps the whole pitch band within +/-BS_PITCH_LIMIT. */
void  bs_params_sanitize(bs_params_t* p);
/* Acceleration cap implied by speed & smoothness: speed^2 / min turn radius (deg/s^2). */
float bs_accel_cap(const bs_params_t* p);

/* Build a deterministic path from (sanitized) params. Same params + seed => identical path. */
void  bs_path_init(bs_path_t* path, const bs_params_t* params);
/* Evaluate position / velocity / acceleration at time t (seconds since start). */
void  bs_path_eval(const bs_path_t* path, double t, bs_sample_t* out);

#ifdef __cplusplus
}
#endif

#endif /* SB_BRUSH_STROKE_H */
