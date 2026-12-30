// SPDX-License-Identifier: GPL-3.0-only
// Maths for the web shooters without any library: the modules are built freestanding with -fno-builtin, and every libm function would
// be one more import from the game's sdk. Single precision, checked against the PC's libm in tests/web-shooters/. y is up, right-handed.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "web.h"

#define WM_PI 3.14159265358979f
#define WM_DEG (180.0f / WM_PI)

static inline uint32_t wm_bits(float x) { union { float f; uint32_t u; } v = { x }; return v.u; }
static inline float wm_from_bits(uint32_t u) { union { uint32_t u; float f; } v = { u }; return v.f; }
static inline bool wm_finite(float x) { return (wm_bits(x) & 0x7f800000u) != 0x7f800000u; }
static inline float wm_abs(float x) { return wm_from_bits(wm_bits(x) & 0x7fffffffu); }
static inline float wm_min(float a, float b) { return a < b ? a : b; }
static inline float wm_max(float a, float b) { return a > b ? a : b; }
static inline float wm_clamp(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; } // NaN gives lo
static inline float wm_01(float x) { return wm_clamp(x, 0, 1); }
static inline float wm_floor(float x) {
    if (!(wm_abs(x) < 8388608.0f)) return x; // no fraction left (or NaN)
    float t = (float)(int32_t)x;
    return t > x ? t - 1 : t;
}
static inline float wm_mod(float x, float m) { return x - wm_floor(x / m) * m; } // 0 <= result < m, also below zero

static inline float wm_sqrt(float x) {
    if (!(x > 0)) return 0;
#ifdef __aarch64__
    float r;
    __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(x)); // __builtin_sqrtf would become an import under -fno-builtin
    return r;
#else
    return __builtin_sqrtf(x);
#endif
}

static inline void wm_sincos(float x, float *s, float *c) {
    if (!(wm_abs(x) < 100000.0f)) x = 0;
    float n = wm_floor(x * (2 / WM_PI) + 0.5f);
    float r = ((x - n * 1.5703125f) - n * 4.837512969970703125e-4f) - n * 7.54978995489188e-8f, z = r * r;
    float a = r + r * z * (-1.6666654611e-1f + z * (8.3321608736e-3f - z * 1.9515295891e-4f));
    float b = 1 - 0.5f * z + z * z * (4.166664568298827e-2f + z * (-1.388731625493765e-3f + z * 2.443315711809948e-5f));
    int q = (int)n & 3;
    *s = q == 0 ? a : q == 1 ? b : q == 2 ? -a : -b;
    *c = q == 0 ? b : q == 1 ? -a : q == 2 ? -b : a;
}
static inline float wm_sin(float x) { float s, c; wm_sincos(x, &s, &c); return s; }
static inline float wm_cos(float x) { float s, c; wm_sincos(x, &s, &c); return c; }
static inline float wm_tan(float x) { float s, c; wm_sincos(x, &s, &c); return s / (wm_abs(c) < 1e-6f ? 1e-6f : c); }

static inline float wm_atan(float x) {
    float a = wm_abs(x), base = 0;
    if (a > 2.414213562f) { base = WM_PI / 2; a = -1 / a; }
    else if (a > 0.4142135624f) { base = WM_PI / 4; a = (a - 1) / (a + 1); }
    float z = a * a;
    float r = base + a + a * z * (-3.33329491539e-1f + z * (1.99777106478e-1f + z * (-1.38776856032e-1f + z * 8.05374449538e-2f)));
    return x < 0 ? -r : r;
}
static inline float wm_atan2(float y, float x) {
    if (x == 0) return y > 0 ? WM_PI / 2 : y < 0 ? -WM_PI / 2 : 0;
    float r = wm_atan(y / x);
    return x > 0 ? r : y < 0 ? r - WM_PI : r + WM_PI;
}
static inline float wm_acos(float x) { x = wm_clamp(x, -1, 1); return wm_atan2(wm_sqrt((1 - x) * (1 + x)), x); }

static inline float wm_exp(float x) {
    x = wm_clamp(x, -87, 88);
    float n = wm_floor(x * 1.44269504088896341f + 0.5f);
    float r = (x - n * 0.693359375f) + n * 2.12194440e-4f;
    float p = 1 + r + r * r * (5.0000001201e-1f + r * (1.6666665459e-1f + r * (4.1665795894e-2f + r * (8.3334519073e-3f + r * 1.3981999151e-3f))));
    return p * wm_from_bits((uint32_t)((int)n + 127) << 23);
}

// ---- vectors ----
static inline V3 v3(float x, float y, float z) { return (V3){ x, y, z }; }
static inline float v_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float v_len(V3 a) { return wm_sqrt(v_dot(a, a)); }
static inline V3 v_add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v_sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v_mul(V3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline V3 v_mad(V3 a, V3 b, float k) { return v3(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static inline V3 v_cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline V3 v_unit(V3 a, V3 otherwise) { float l = v_len(a); return l > 1e-5f ? v_mul(a, 1 / l) : otherwise; }
static inline V3 v_flat(V3 a) { return v3(a.x, 0, a.z); }
static inline V3 v_right(V3 f) { return v3(-f.z, 0, f.x); } // to the right of a level direction: cross(f, up)
static inline bool v_finite(V3 a) { return wm_finite(a.x) && wm_finite(a.y) && wm_finite(a.z); }
