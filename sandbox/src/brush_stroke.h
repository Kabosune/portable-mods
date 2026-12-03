#ifndef SB_BRUSH_STROKE_H
#define SB_BRUSH_STROKE_H

/*
 * Brush Stroke tracking path (pure C11, no allocation, no globals).
 *
 * A single target glides around the player on a spherical shell (yaw/pitch). It is driven like
 * a brush: a heading that turns at a bounded rate and a speed that breathes smoothly between a
 * floor and a peak, so it never stops or crawls and never snaps. Horizontal sweeps carry
 * smooth vertical waves (the heading tracks a seeded sum-of-sines pitch wave); at each side of
 * the sweep it makes a round U-turn arc sized to fit the pitch band, easing toward the floor
 * speed through the turn.
 *
 * Guarantees for every t >= 0 (checked by test_brush_stroke.c):
 *   |yaw|                   <= yaw_amp_deg
 *   |pitch - center_pitch|  <= pitch_amp_deg
 *   speed in [min_speed, peak_speed_deg_s]        (min_speed = peak * min_speed_pct / 100)
 *   angular acceleration    <= bs_accel_cap(params)
 *   heading turn rate       <= lateral cap / speed (curves, never instant reversals)
 * Yaw is relative to the trainer's forward axis (+ = right); pitch is + = up.
 *
 * The path is integrated with internal sub-steps, so bs_path_eval is stateful: query it with a
 * non-decreasing t (an earlier t restarts from 0). The same params and the same query times
 * always give bit-identical results.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct bs_params {
    float    peak_speed_deg_s; /* top angular speed */
    float    min_speed_pct;    /* speed floor as % of peak */
    float    yaw_amp_deg;      /* max |yaw| either side of forward */
    float    pitch_amp_deg;    /* max |pitch - center_pitch_deg| */
    float    center_pitch_deg; /* vertical centre of the stroke band */
    float    smoothness;       /* 0 = busy, quick waves .. 1 = long gentle waves & wide turns */
    uint32_t seed;
} bs_params_t;

typedef struct bs_path {
    bs_params_t params;        /* sanitized copy */

    /* Derived, fixed for the run */
    float min_speed;           /* deg/s */
    float speed_bound;         /* == peak speed */
    float accel_bound;         /* == accel cap */
    float accel_cap;           /* deg/s^2, combined lateral + tangential */
    float lat_cap;             /* deg/s^2, lateral (turning) part */
    float turn_radius;         /* preferred U-turn radius (deg) */
    float spd_w[2], spd_ph[2]; /* speed-breathing sines */
    float wave_w[2], wave_ph[2], wave_amp[2]; /* vertical wave target sines */

    /* Integrator state */
    double t;
    float  x, y;               /* yaw, pitch - center (deg) */
    float  heading;            /* rad, 0 = +yaw (right), pi/2 = up */
    float  omega;              /* last turn rate (rad/s) */
    float  speed, speed_rate;  /* deg/s, deg/s^2 */
    float  ease;               /* 0..1: 1 = full breathing speed, 0 = turn speed */
    int    dir;                /* +1 sweeping right, -1 sweeping left */
    int    turning;            /* 1 while in a U-turn arc */
    int    turn_sense;         /* +1 = U-turn curls upward, -1 = downward */
    float  turn_r;             /* radius of the current U-turn (deg) */
} bs_path_t;

typedef struct bs_sample {
    float yaw_deg, pitch_deg;     /* position */
    float vel_yaw, vel_pitch;     /* deg/s */
    float acc_yaw, acc_pitch;     /* deg/s^2 */
} bs_sample_t;

/* Ranges enforced by bs_params_sanitize. */
#define BS_SPEED_MIN         5.0f
#define BS_SPEED_MAX       120.0f
#define BS_MIN_SPEED_PCT_MIN 30.0f
#define BS_MIN_SPEED_PCT_MAX 95.0f
#define BS_YAW_AMP_MIN      15.0f
#define BS_YAW_AMP_MAX     100.0f
#define BS_PITCH_AMP_MIN     4.0f
#define BS_PITCH_AMP_MAX    25.0f
#define BS_PITCH_LIMIT      35.0f /* |center +/- amp| never exceeds this: no overhead / underfoot */

void  bs_params_default(bs_params_t* p);
/* Clamp every field into range (NaN -> default). Keeps the whole pitch band within +/-BS_PITCH_LIMIT. */
void  bs_params_sanitize(bs_params_t* p);
/* Worst-case combined angular acceleration of the path for these params (deg/s^2). */
float bs_accel_cap(const bs_params_t* p);

/* Build a deterministic path from params (sanitized internally) and rewind it to t = 0. */
void  bs_path_init(bs_path_t* path, const bs_params_t* params);
/* Advance to time t (seconds since start; an earlier t rewinds) and sample it. */
void  bs_path_eval(bs_path_t* path, double t, bs_sample_t* out);

#ifdef __cplusplus
}
#endif

#endif /* SB_BRUSH_STROKE_H */
