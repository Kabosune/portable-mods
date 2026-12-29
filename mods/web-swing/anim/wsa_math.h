// SPDX-License-Identifier: GPL-3.0-only
/*
 * wsa_math.h - Private: turns and springs shared by web_swing_anim.c and wsa_motion.c. From anim.c of Web Shooters
 * (SOURCE.txt), unchanged; only moved here.
 */
#ifndef WSA_MATH_H
#define WSA_MATH_H

#include "web_swing_anim.h"

#include "../core/ws_math.h"

typedef wsa_quat_t quat;
typedef ws_vec3_t  vec;

/* ---- numbers ---- */

static const quat ONE = { 0, 0, 0, 1 };
static const vec X = { 1, 0, 0 }, Y = { 0, 1, 0 }, Z = { 0, 0, 1 }, NONE = { 0, 0, 0 }, FORWARD = { 0, 0, -1 };

static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float t) { return t * t * (3 - 2 * t); }
static inline float ramp(float t) { return smooth(ws_01(t)); }
static inline float toward(float x, float goal, float step) {
    return x < goal ? (x + step > goal ? goal : x + step) : (x - step < goal ? goal : x - step);
}
static inline quat q4(float x, float y, float z, float w) { quat q = { x, y, z, w }; return q; }
static inline quat qmul(quat a, quat b) {
    return q4(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
              a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}
static inline quat qconj(quat q) { return q4(-q.x, -q.y, -q.z, q.w); }
static inline float qdot(quat a, quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
static inline quat qunit(quat q) {
    float l = ws_sqrt(qdot(q, q));
    return l > 1e-6f ? q4(q.x / l, q.y / l, q.z / l, q.w / l) : ONE;
}
static inline vec qrot(quat q, vec v) {
    vec u = ws_v3(q.x, q.y, q.z), t = ws_mul(ws_cross(u, v), 2);
    return ws_add(ws_add(v, ws_mul(t, q.w)), ws_cross(u, t));
}
static inline quat qmix(quat a, quat b, float t) { /* the short way */
    if (t <= 0) {
        return a;
    }
    if (t >= 1) {
        return b;
    }
    float s = qdot(a, b) < 0 ? -t : t, r = 1 - t;
    return qunit(q4(a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s));
}
static inline quat axes(vec x, vec y, vec z) { /* the turn that puts a body's axes there */
    float tr = x.x + y.y + z.z;
    quat q;
    if (tr > 0) {
        q = q4(y.z - z.y, z.x - x.z, x.y - y.x, 1 + tr);
    } else if (x.x > y.y && x.x > z.z) {
        q = q4(1 + x.x - y.y - z.z, y.x + x.y, z.x + x.z, y.z - z.y);
    } else if (y.y > z.z) {
        q = q4(y.x + x.y, 1 + y.y - x.x - z.z, z.y + y.z, z.x - x.z);
    } else {
        q = q4(z.x + x.z, z.y + y.z, 1 + z.z - x.x - y.y, x.y - y.x);
    }
    return qunit(q);
}
static inline quat between(vec a, vec b) { /* the shortest turn from one direction to the other */
    vec x = ws_unit(a, Y), y = ws_unit(b, Y), c = ws_cross(x, y);
    return qunit(q4(c.x, c.y, c.z, 1 + ws_dot(x, y) + 1e-6f));
}
static inline quat turn_about(vec axis, float a) {
    float s, c;
    ws_sincos(a / 2, &s, &c);
    return q4(axis.x * s, axis.y * s, axis.z * s, c);
}
static inline float angle_of(float s, float c) { return s == 0 && c == 0 ? 0 : ws_atan2(s, c); }

/* Turns are twice the sine of half the angle here. */
static inline vec way_from(quat to, quat from) { /* the turn from `to` to `from` */
    quat d = qmul(from, qconj(to));
    return ws_mul(ws_v3(d.x, d.y, d.z), d.w < 0 ? -2.f : 2.f);
}
static inline quat way_on(vec e, quat to) {
    float l = ws_len(e);
    if (l > 1.99f) {
        e = ws_mul(e, 1.99f / l);
        l = 1.99f;
    }
    return qunit(qmul(q4(e.x / 2, e.y / 2, e.z / 2, ws_sqrt(1 - l * l / 4)), to));
}
static inline float damp(float x) { return 1 / (1 + x + .48f * x * x + .235f * x * x * x); }
static inline float spring(float x, float* v, float to, float w, float dt) { /* critically damped; the same whatever the frame rate */
    float k = damp(w * dt), e = x - to, t = (*v + w * e) * dt;
    *v = (*v - w * t) * k;
    return to + (e + t) * k;
}

/* A chain of joints: turns and places in the world, and relative to the parent. */
typedef struct chain { quat q[WSA_JOINTS], lq[WSA_JOINTS], q0; vec p[WSA_JOINTS], lp[WSA_JOINTS], p0; } chain_t;

#endif /* WSA_MATH_H */
