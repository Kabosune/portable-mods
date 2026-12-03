#include "brush_stroke.h"

#include <math.h>

#define BS_TWO_PI 6.28318530717958647692f

static float bs_clampf(float v, float lo, float hi, float fallback) {
    if (!(v == v)) return fallback; /* NaN */
    return v < lo ? lo : (v > hi ? hi : v);
}

/* splitmix64 seeding + xorshift64* stream: tiny, portable, deterministic across compilers. */
typedef struct { uint64_t s; } bs_rng_t;

static void bs_rng_seed(bs_rng_t* r, uint32_t seed) {
    uint64_t z = (uint64_t)seed + 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z = z ^ (z >> 31);
    r->s = z ? z : 0x2545F4914F6CDD1Dull;
}

static float bs_rng_uniform(bs_rng_t* r) {
    r->s ^= r->s >> 12;
    r->s ^= r->s << 25;
    r->s ^= r->s >> 27;
    return (float)((r->s * 0x2545F4914F6CDD1Dull) >> 40) * (1.0f / 16777216.0f);
}

static float bs_rng_range(bs_rng_t* r, float lo, float hi) {
    return lo + (hi - lo) * bs_rng_uniform(r);
}

void bs_params_default(bs_params_t* p) {
    p->peak_speed_deg_s = 45.0f;
    p->yaw_amp_deg      = 60.0f;
    p->pitch_amp_deg    = 12.0f;
    p->center_pitch_deg = 4.0f;
    p->smoothness       = 0.6f;
    p->seed             = 4242u;
}

void bs_params_sanitize(bs_params_t* p) {
    bs_params_t d;
    bs_params_default(&d);
    p->peak_speed_deg_s = bs_clampf(p->peak_speed_deg_s, BS_SPEED_MIN, BS_SPEED_MAX, d.peak_speed_deg_s);
    p->yaw_amp_deg      = bs_clampf(p->yaw_amp_deg, BS_YAW_AMP_MIN, BS_YAW_AMP_MAX, d.yaw_amp_deg);
    p->pitch_amp_deg    = bs_clampf(p->pitch_amp_deg, BS_PITCH_AMP_MIN, BS_PITCH_AMP_MAX, d.pitch_amp_deg);
    p->smoothness       = bs_clampf(p->smoothness, 0.0f, 1.0f, d.smoothness);
    const float lim = BS_PITCH_LIMIT - p->pitch_amp_deg;
    p->center_pitch_deg = bs_clampf(p->center_pitch_deg, -lim, lim, d.center_pitch_deg);
}

float bs_accel_cap(const bs_params_t* p) {
    /* Minimum turn radius grows with smoothness: 4 deg (tight hooks) .. 24 deg (wide sweeps). */
    const float s = bs_clampf(p->smoothness, 0.0f, 1.0f, 0.6f);
    const float r_min = 4.0f + 20.0f * s;
    const float v = bs_clampf(p->peak_speed_deg_s, BS_SPEED_MIN, BS_SPEED_MAX, 45.0f);
    return v * v / r_min;
}

/* Harmonic weights: smoothness fades out the higher harmonics (fewer wiggles per stroke). */
static void bs_axis_build(bs_axis_t* ax, bs_rng_t* rng, float amp, float base_freq, float smooth, int zero_phase0) {
    float w[BS_HARMONICS];
    w[0] = 1.0f;
    w[1] = 0.60f * (1.0f - 0.70f * smooth);
    w[2] = 0.40f * (1.0f - 0.90f * smooth);
    const float wsum = w[0] + w[1] + w[2];

    const float ratio[BS_HARMONICS] = {
        1.0f,
        bs_rng_range(rng, 1.62f, 2.38f),
        bs_rng_range(rng, 2.71f, 3.67f),
    };
    for (int i = 0; i < BS_HARMONICS; ++i) {
        ax->amp[i] = amp * w[i] / wsum;
        ax->freq[i] = base_freq * ratio[i];
        ax->phase[i] = bs_rng_range(rng, 0.0f, BS_TWO_PI);
    }
    /* Start the dominant sweep at its centre (heading either way) so the run opens near forward. */
    if (zero_phase0) ax->phase[0] = bs_rng_uniform(rng) < 0.5f ? 0.0f : 0.5f * BS_TWO_PI;
}

static float bs_axis_vel_bound(const bs_axis_t* ax) {
    float s = 0.0f;
    for (int i = 0; i < BS_HARMONICS; ++i) s += ax->amp[i] * ax->freq[i];
    return s;
}

static float bs_axis_acc_bound(const bs_axis_t* ax) {
    float s = 0.0f;
    for (int i = 0; i < BS_HARMONICS; ++i) s += ax->amp[i] * ax->freq[i] * ax->freq[i];
    return s;
}

void bs_path_init(bs_path_t* path, const bs_params_t* params) {
    path->params = *params;
    bs_params_sanitize(&path->params);
    const bs_params_t* p = &path->params;

    bs_rng_t rng;
    bs_rng_seed(&rng, p->seed);
    /* Vertical waves ride on the slower horizontal sweep: pitch base frequency 2.2-3.2x yaw's. */
    const float pitch_ratio = bs_rng_range(&rng, 2.2f, 3.2f);
    bs_axis_build(&path->yaw, &rng, p->yaw_amp_deg, 1.0f, p->smoothness, 1);
    bs_axis_build(&path->pitch, &rng, p->pitch_amp_deg, pitch_ratio, p->smoothness, 1);

    /* Worst case (all harmonics in phase) bounds at unit time scale, then scale the clock:
     * velocity scales by k, acceleration by k^2. */
    const float vy = bs_axis_vel_bound(&path->yaw), vp = bs_axis_vel_bound(&path->pitch);
    const float ay = bs_axis_acc_bound(&path->yaw), ap = bs_axis_acc_bound(&path->pitch);
    const float v1 = sqrtf(vy * vy + vp * vp);
    const float a1 = sqrtf(ay * ay + ap * ap);
    path->accel_cap = bs_accel_cap(p);

    /* amp is in deg and freq in rad/s, so amp*freq is already deg/s. */
    float k = p->peak_speed_deg_s / (v1 > 1e-6f ? v1 : 1e-6f);
    const float k_acc = sqrtf(path->accel_cap / (a1 > 1e-6f ? a1 : 1e-6f));
    if (k_acc < k) k = k_acc;
    /* Small safety margin so float rounding never pushes a bound over its cap. */
    k *= 0.999f;
    for (int i = 0; i < BS_HARMONICS; ++i) {
        path->yaw.freq[i] *= k;
        path->pitch.freq[i] *= k;
    }
    path->speed_bound = v1 * k;
    path->accel_bound = a1 * k * k;
}

static void bs_axis_eval(const bs_axis_t* ax, double t, float* pos, float* vel, float* acc) {
    double x = 0.0, v = 0.0, a = 0.0;
    for (int i = 0; i < BS_HARMONICS; ++i) {
        const double w = ax->freq[i];
        const double th = w * t + ax->phase[i];
        const double s = sin(th), c = cos(th);
        x += ax->amp[i] * s;
        v += ax->amp[i] * w * c;
        a -= ax->amp[i] * w * w * s;
    }
    *pos = (float)x;
    *vel = (float)v;
    *acc = (float)a;
}

void bs_path_eval(const bs_path_t* path, double t, bs_sample_t* out) {
    if (t < 0.0) t = 0.0;
    bs_axis_eval(&path->yaw, t, &out->yaw_deg, &out->vel_yaw, &out->acc_yaw);
    float py = 0.0f;
    bs_axis_eval(&path->pitch, t, &py, &out->vel_pitch, &out->acc_pitch);
    out->pitch_deg = path->params.center_pitch_deg + py;
}
