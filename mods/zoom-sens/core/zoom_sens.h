/*
 * zoom_sens.h - Portable pure-C11 header-only true-magnification FOV & focal-length zoom sensitivity helper.
 *
 * Zero OS or engine dependencies. Safe to include from C11 and C++20.
 *
 * Why true magnification & 0% monitor-distance (focal-length) matching?
 * 1. Shrinking FOV angle linearly (fov / M) does NOT produce true Mx magnification because perspective
 *    projection scales screen size by 1 / tan(fov / 2), not 1 / fov.
 *    True Mx magnification satisfies:
 *        tan(fov_zoomed / 2) = tan(fov_hip / 2) / M
 *    Blending ADS in tangent space:
 *        tan(fov_cur / 2) = lerp(tan(fov_hip / 2), tan(fov_hip / 2) / M, ads_blend)
 *    gives a smooth transition where projected world scale and focal-length sensitivity interpolate
 *    cleanly from 1.0 to 1/M with zero discontinuity.
 *
 * 2. Scaling look input by:
 *        k = tan(fov_cur / 2) / tan(fov_hip / 2)
 *    matches screen-space speed near the crosshair (0% monitor distance / focal-length matching) at
 *    every zoom level and mid-transition, with identical results for vertical and horizontal FOV
 *    (aspect ratio cancels out of the tangent ratio).
 *
 * 3. Optional monitor-distance coefficient c >= 0:
 *        c == 0 -> tan(fov_cur / 2) / tan(fov_hip / 2)            (0% MD / focal-length; default)
 *        c  > 0 -> atan(c * tan(fov_cur / 2)) / atan(c * tan(fov_hip / 2))
 *    (e.g. c = 1.0 for 100% MDV, c = 1.3333 for 133% MDV / CS/BF USA).
 *
 * IMPORTANT: Apply k to rate/relative look inputs (mouse, stick, gyro, touch drag).
 *            Do NOT apply k to absolute-angle turns such as Flick Stick.
 */

#ifndef ZOOM_SENS_H
#define ZOOM_SENS_H

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZS_PI        3.14159265358979323846f
#define ZS_DEG2RAD(d) ((d) * (ZS_PI / 180.0f))
#define ZS_RAD2DEG(r) ((r) * (180.0f / ZS_PI))

static inline float zs_clampf(float v, float lo, float hi) {
    if (!(v == v)) return lo; /* NaN guard */
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float zs_finite_or(float v, float fallback) {
    return isfinite(v) ? v : fallback;
}

/*
 * Compute zoomed FOV (degrees) for true optical magnification `magnification` (>= 1.0),
 * blended in tangent space by `ads_blend` in [0, 1].
 *
 * Works identically for vertical or horizontal FOV (the same angle convention is returned).
 * At ads_blend == 0 -> returns clamped hip_fov_deg.
 * At ads_blend == 1 -> returns 2 * atan(tan(hip_fov_deg / 2) / magnification).
 */
static inline float zs_magnified_fov(float hip_fov_deg, float magnification, float ads_blend) {
    float hip = zs_clampf(zs_finite_or(hip_fov_deg, 75.0f), 1.0f, 175.0f);
    float mag = zs_clampf(zs_finite_or(magnification, 1.0f), 1.0f, 100.0f);
    float b   = zs_clampf(zs_finite_or(ads_blend, 0.0f), 0.0f, 1.0f);
    if (mag <= 1.0f + 1e-6f || b <= 0.0f) {
        return hip;
    }
    float tan_hip    = tanf(ZS_DEG2RAD(hip * 0.5f));
    float tan_zoomed = tan_hip / mag;
    float tan_cur    = tan_hip + (tan_zoomed - tan_hip) * b;
    return zs_clampf(ZS_RAD2DEG(2.0f * atanf(tan_cur)), 0.5f, 175.0f);
}

/*
 * Compute effective optical magnification tan(hip_fov / 2) / tan(current_fov / 2).
 */
static inline float zs_effective_magnification(float current_fov_deg, float hip_fov_deg) {
    float cur = zs_clampf(zs_finite_or(current_fov_deg, 75.0f), 0.5f, 175.0f);
    float hip = zs_clampf(zs_finite_or(hip_fov_deg, 75.0f), 0.5f, 175.0f);
    float tan_cur = tanf(ZS_DEG2RAD(cur * 0.5f));
    if (tan_cur <= 1e-7f) {
        return 1.0f;
    }
    return tanf(ZS_DEG2RAD(hip * 0.5f)) / tan_cur;
}

/*
 * Compute zoom sensitivity multiplier for `current_fov_deg` relative to `hip_fov_deg`.
 *
 * `md_coeff` is the monitor-distance coefficient (>= 0):
 *   - 0.0f (default / recommended): 0% monitor-distance (focal-length matching):
 *       k = tan(current_fov / 2) / tan(hip_fov / 2)
 *     Equals 1 / M at full zoom and is invariant to aspect ratio (vertical vs horizontal FOV).
 *   - > 0.0f: general monitor-distance matching at fraction `md_coeff` of the half-FOV axis:
 *       k = atan(md_coeff * tan(current_fov / 2)) / atan(md_coeff * tan(hip_fov / 2))
 */
static inline float zs_sens_scale(float current_fov_deg, float hip_fov_deg, float md_coeff) {
    float cur = zs_clampf(zs_finite_or(current_fov_deg, 75.0f), 0.5f, 175.0f);
    float hip = zs_clampf(zs_finite_or(hip_fov_deg, 75.0f), 0.5f, 175.0f);
    float tan_cur = tanf(ZS_DEG2RAD(cur * 0.5f));
    float tan_hip = tanf(ZS_DEG2RAD(hip * 0.5f));
    if (tan_hip <= 1e-7f) {
        return 1.0f;
    }
    float c = zs_finite_or(md_coeff, 0.0f);
    if (c <= 1e-6f) {
        return tan_cur / tan_hip;
    }
    float denom = atanf(c * tan_hip);
    if (denom <= 1e-7f) {
        return tan_cur / tan_hip;
    }
    return atanf(c * tan_cur) / denom;
}

/* Convenience wrapper for 0% monitor-distance / focal-length matching. */
static inline float zs_focal_scale(float current_fov_deg, float hip_fov_deg) {
    return zs_sens_scale(current_fov_deg, hip_fov_deg, 0.0f);
}

#ifdef __cplusplus
}
#endif

#endif /* ZOOM_SENS_H */
