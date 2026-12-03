/*
 * tc_look_accel.c - Shared relative-look acceleration & smoothing (see tc_look_accel.h).
 */

#include "tc_look_accel.h"

#include <math.h>

static float tla_clampf(float v, float lo, float hi) {
    if (!(v >= lo)) {
        return lo; /* Also maps NaN to lo */
    }
    return v > hi ? hi : v;
}

/* One low-pass step of speed from `travel` over dt seconds. tau <= 0 gives the raw per-frame
 * speed (may be +INF on a tiny dt). With tau > 0 the update is
 * v += (1 - e^(-dt/tau)) * (travel/dt - v), evaluated without dividing by a tiny dt. */
static float tla_speed_step(float v, float travel, float dt, float tau) {
    if (!isfinite(v)) {
        v = 0.0f;
    }
    if (!(tau > 0.0f)) {
        return travel / dt;
    }
    const float x = dt / tau;
    float       a, k; /* a = 1 - e^-x, k = a / dt */
    if (x < 1e-3f) {
        a = x * (1.0f - 0.5f * x);
        k = (1.0f - 0.5f * x) / tau;
    } else {
        a = 1.0f - expf(-x);
        k = a / dt;
    }
    const float nv = v * (1.0f - a) + travel * k;
    return isfinite(nv) ? nv : 0.0f;
}

float tc_accel_gain(const tc_accel_params_t* p, float speed) {
    if (!isfinite(speed)) {
        return p->accel_max;
    }
    const float over = speed - p->threshold;
    if (!(over > 0.0f)) {
        return 1.0f;
    }
    const float g = 1.0f + p->accel * powf(over, p->exponent);
    return isfinite(g) ? tla_clampf(g, 1.0f, p->accel_max) : p->accel_max;
}

float tc_accel_step(const tc_accel_params_t* p, float* io_speed, float travel, float dt_sec, float* out_gain_y) {
    const float tau  = p->speed_tau;
    const float v0   = *io_speed;
    *io_speed        = tla_speed_step(v0, travel, dt_sec, tau);
    float       mult = 1.0f;
    if (p->accel > 0.0f) {
        if (tau > 0.0f) {
            const float vm = tla_speed_step(v0, travel, dt_sec, 2.0f * tau); /* Value at dt / 2 */
            mult = (tc_accel_gain(p, v0) + 4.0f * tc_accel_gain(p, vm) + tc_accel_gain(p, *io_speed)) / 6.0f;
            mult = tla_clampf(mult, 1.0f, p->accel_max);
        } else {
            mult = tc_accel_gain(p, *io_speed); /* Raw per-frame speed (legacy) */
        }
    }
    if (!isfinite(*io_speed)) {
        *io_speed = 0.0f; /* Raw-speed mode on a tiny dt: gain already saturated */
    }
    if (out_gain_y) {
        *out_gain_y = 1.0f + (mult - 1.0f) * p->y_scale;
    }
    return mult;
}

void tc_smooth_release(float reservoir[2], float smoothing, float dt_sec, float io_delta[2]) {
    reservoir[0] += io_delta[0];
    reservoir[1] += io_delta[1];
    float release = 1.0f;
    if (smoothing > 0.0f) {
        release = 1.0f - expf(-dt_sec / smoothing);
    }
    float ox = reservoir[0] * release;
    float oy = reservoir[1] * release;
    reservoir[0] -= ox;
    reservoir[1] -= oy;
    if (!isfinite(reservoir[0]) || !isfinite(reservoir[1]) || !isfinite(ox) || !isfinite(oy)) {
        reservoir[0] = reservoir[1] = 0.0f;
        ox = oy = 0.0f;
    }
    io_delta[0] = ox;
    io_delta[1] = oy;
}
