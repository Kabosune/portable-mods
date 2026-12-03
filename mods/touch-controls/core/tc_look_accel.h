/*
 * tc_look_accel.h - Shared pure-C11 relative-look shaping: velocity-based acceleration and the
 * delta-reservoir smoother used by touch-controls' look pad.
 *
 * Split out of touch_controls.c so other relative "finger as mouse" inputs (controller
 * trackpads in mods/trackpad-aim) reuse the exact same curve instead of a second copy.
 * Zero OS / engine dependencies; compiles under C11 with strict warnings and from C++.
 *
 * Units are the caller's: `travel` is a distance per frame in some length unit L (touch-controls
 * uses short-side units, trackpad-aim uses pad heights) and speeds are L per second.
 */

#ifndef TC_LOOK_ACCEL_H
#define TC_LOOK_ACCEL_H

#ifdef __cplusplus
extern "C" {
#endif

/* Acceleration curve:
 *   v    = finger speed (L/s), low-passed with time constant speed_tau
 *   gain = min(1 + accel * max(0, v - threshold)^exponent, accel_max)
 *   x travel *= gain,  y travel *= 1 + (gain - 1) * y_scale */
typedef struct tc_accel_params {
    float accel;     /* Curve amount (0 = off) */
    float accel_max; /* Multiplier cap (>= 1) */
    float threshold; /* Speed at or below which gain is exactly 1 */
    float exponent;  /* Exponent on speed above threshold (1 = linear) */
    float y_scale;   /* Fraction of the extra gain applied vertically (0..1) */
    float speed_tau; /* Speed low-pass time constant, s (0 = raw per-frame speed) */
} tc_accel_params_t;

/*
 * One frame of acceleration. Advances the low-passed speed *io_speed by `travel` over dt_sec and
 * returns the horizontal gain (>= 1); *out_gain_y (optional) receives the vertical gain.
 * The gain is the Simpson average of the speed curve across the frame, so total turn stays nearly
 * identical at 30 / 60 / 144 Hz. dt_sec must be > 0 and finite. A non-finite speed resets to 0.
 */
float tc_accel_step(const tc_accel_params_t* p, float* io_speed, float travel, float dt_sec, float* out_gain_y);

/* Instantaneous gain for a given speed (exposed for UI curve previews and tests) */
float tc_accel_gain(const tc_accel_params_t* p, float speed);

/*
 * Delta-reservoir smoothing: adds io_delta to `reservoir`, then releases (and writes back into
 * io_delta) a 1 - e^(-dt/smoothing) fraction of it. Total travel is conserved exactly under any dt
 * sequence. smoothing <= 0 releases everything. Non-finite state is cleared to zero.
 */
void tc_smooth_release(float reservoir[2], float smoothing, float dt_sec, float io_delta[2]);

#ifdef __cplusplus
}
#endif

#endif /* TC_LOOK_ACCEL_H */
