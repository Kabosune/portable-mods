// SPDX-License-Identifier: GPL-3.0-only
/*
 * ws_math.h - Private maths of web_swing.c, from wmath.h of Web Shooters 0.1.1.
 *
 * The approximations are kept instead of libm's functions: they are part of 0.1.1's exact results, and
 * they give the same numbers with every compiler and C library. Y-up, right-handed, radians.
 */
#ifndef WS_MATH_H
#define WS_MATH_H

#include "web_swing.h"

#include <math.h>
#include <string.h>

#define WS_PI  3.14159265358979f
#define WS_DEG (180.0f / WS_PI)

static inline uint32_t ws_bits(float x) { uint32_t u; memcpy(&u, &x, sizeof u); return u; }
static inline float ws_from_bits(uint32_t u) { float x; memcpy(&x, &u, sizeof x); return x; }
static inline int ws_finite(float x) { return (ws_bits(x) & 0x7f800000u) != 0x7f800000u; }
static inline float ws_abs(float x) { return ws_from_bits(ws_bits(x) & 0x7fffffffu); }
static inline float ws_min(float a, float b) { return a < b ? a : b; }
static inline float ws_max(float a, float b) { return a > b ? a : b; }
static inline float ws_clamp(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; } /* NaN gives lo */
static inline float ws_01(float x) { return ws_clamp(x, 0, 1); }

static inline float ws_floor(float x) {
    if (!(ws_abs(x) < 8388608.0f)) {
        return x; /* no fraction left, or NaN */
    }
    float t = (float)(int32_t)x;
    return t > x ? t - 1 : t;
}

static inline float ws_mod(float x, float m) { return x - ws_floor(x / m) * m; } /* 0 <= result < m */
static inline float ws_sqrt(float x) { return x > 0 ? sqrtf(x) : 0; }

static inline void ws_sincos(float x, float* s, float* c) {
    if (!(ws_abs(x) < 100000.0f)) {
        x = 0;
    }
    float n = ws_floor(x * (2 / WS_PI) + 0.5f);
    float r = ((x - n * 1.5703125f) - n * 4.837512969970703125e-4f) - n * 7.54978995489188e-8f, z = r * r;
    float a = r + r * z * (-1.6666654611e-1f + z * (8.3321608736e-3f - z * 1.9515295891e-4f));
    float b = 1 - 0.5f * z + z * z * (4.166664568298827e-2f + z * (-1.388731625493765e-3f + z * 2.443315711809948e-5f));
    int q = (int)n & 3;
    *s = q == 0 ? a : q == 1 ? b : q == 2 ? -a : -b;
    *c = q == 0 ? b : q == 1 ? -a : q == 2 ? -b : a;
}
static inline float ws_sin(float x) { float s, c; ws_sincos(x, &s, &c); return s; }
static inline float ws_tan(float x) { float s, c; ws_sincos(x, &s, &c); return s / (ws_abs(c) < 1e-6f ? 1e-6f : c); }

static inline float ws_atan(float x) {
    float a = ws_abs(x), base = 0;
    if (a > 2.414213562f) {
        base = WS_PI / 2;
        a = -1 / a;
    } else if (a > 0.4142135624f) {
        base = WS_PI / 4;
        a = (a - 1) / (a + 1);
    }
    float z = a * a;
    float r = base + a + a * z * (-3.33329491539e-1f + z * (1.99777106478e-1f + z * (-1.38776856032e-1f + z * 8.05374449538e-2f)));
    return x < 0 ? -r : r;
}
static inline float ws_atan2(float y, float x) {
    if (x == 0) {
        return y > 0 ? WS_PI / 2 : y < 0 ? -WS_PI / 2 : 0;
    }
    float r = ws_atan(y / x);
    return x > 0 ? r : y < 0 ? r - WS_PI : r + WS_PI;
}
static inline float ws_acos(float x) {
    x = ws_clamp(x, -1, 1);
    return ws_atan2(ws_sqrt((1 - x) * (1 + x)), x);
}

static inline float ws_exp(float x) {
    x = ws_clamp(x, -87, 88);
    float n = ws_floor(x * 1.44269504088896341f + 0.5f);
    float r = (x - n * 0.693359375f) + n * 2.12194440e-4f;
    float p = 1 + r + r * r * (5.0000001201e-1f + r * (1.6666665459e-1f + r * (4.1665795894e-2f + r * (8.3334519073e-3f + r * 1.3981999151e-3f))));
    return p * ws_from_bits((uint32_t)((int)n + 127) << 23);
}

static inline ws_vec3_t ws_v3(float x, float y, float z) { ws_vec3_t v = { x, y, z }; return v; }
static inline float ws_dot(ws_vec3_t a, ws_vec3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float ws_len(ws_vec3_t a) { return ws_sqrt(ws_dot(a, a)); }
static inline ws_vec3_t ws_add(ws_vec3_t a, ws_vec3_t b) { return ws_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline ws_vec3_t ws_sub(ws_vec3_t a, ws_vec3_t b) { return ws_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline ws_vec3_t ws_mul(ws_vec3_t a, float k) { return ws_v3(a.x * k, a.y * k, a.z * k); }
static inline ws_vec3_t ws_mad(ws_vec3_t a, ws_vec3_t b, float k) { return ws_v3(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static inline ws_vec3_t ws_cross(ws_vec3_t a, ws_vec3_t b) {
    return ws_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline ws_vec3_t ws_unit(ws_vec3_t a, ws_vec3_t otherwise) {
    float l = ws_len(a);
    return l > 1e-5f ? ws_mul(a, 1 / l) : otherwise;
}
static inline ws_vec3_t ws_flat(ws_vec3_t a) { return ws_v3(a.x, 0, a.z); }
static inline ws_vec3_t ws_right(ws_vec3_t f) { return ws_v3(-f.z, 0, f.x); } /* right of a level direction */
static inline int ws_finite3(ws_vec3_t a) { return ws_finite(a.x) && ws_finite(a.y) && ws_finite(a.z); }

/* Usable numbers from the host: finite, and small enough that their squares are finite too. */
static inline int ws_usable(ws_vec3_t a) {
    return ws_abs(a.x) < WS_COORD_LIMIT && ws_abs(a.y) < WS_COORD_LIMIT && ws_abs(a.z) < WS_COORD_LIMIT;
}

/* Public Z-up <-> solver Y-up. Only moves components and flips a sign: exact both ways. */
static inline ws_vec3_t ws_from_host(const float a[3]) { return ws_v3(a[0], a[2], -a[1]); }
static inline void ws_to_host(float out[3], ws_vec3_t a) { out[0] = a.x; out[1] = -a.z; out[2] = a.y; }

#endif /* WS_MATH_H */
