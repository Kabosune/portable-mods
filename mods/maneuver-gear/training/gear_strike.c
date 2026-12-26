// SPDX-License-Identifier: MIT
/* gear_strike.c - see gear_strike.h */

#include "gear_strike.h"

#include <math.h>
#include <string.h>

#define GS_QUEUE 0.18f /* s before the end of the wait in which a press is remembered */
#define GS_CONE  0.5f  /* The weak spot is met from up to 60 degrees off its own direction */
#define GS_AWAY  0.7f  /* Leaving more steeply than this, nothing meets it: whoever came past the front has to turn round first */
#define GS_BODY  0.62f /* Share of the reach for all but the weak spot */

static float gs_dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float gs_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void gs_params_default(gs_params_t* out) {
    out->window = 0.34f;
    out->grace = 0.12f;
    out->wait = 0.45f;
    out->reach = 3.4f;
    out->reach_speed = 0.035f;
    out->reach_most = 2.0f;
    out->full_speed = 28.0f;
}

void gs_reset(gs_state_t* s) { memset(s, 0, sizeof *s); }

float gs_damage(const gs_params_t* p, float speed) {
    const float x = speed / fmaxf(p->full_speed, 1.0f);
    if (!(x > 0.0f)) return 0.05f;
    return x >= 1.0f ? 1.0f : 0.05f + 0.85f * powf(x, 1.6f);
}

/* Distance from a point to the line a-b */
static float gs_to_line(const float p[3], const float a[3], const float b[3], float near[3]) {
    float ab[3], ap[3], d[3], t;
    int k;
    for (k = 0; k < 3; ++k) { ab[k] = b[k] - a[k]; ap[k] = p[k] - a[k]; }
    t = gs_dot(ab, ab);
    t = t > 1e-8f ? gs_clamp(gs_dot(ap, ab) / t, 0.0f, 1.0f) : 0.0f;
    for (k = 0; k < 3; ++k) { near[k] = a[k] + ab[k] * t; d[k] = p[k] - near[k]; }
    return sqrtf(gs_dot(d, d));
}

/* Is the weak spot met on the way from p0 to p1 (relative to the target's place now)? */
static int gs_meets_weak(const gs_target_t* t, const float p0[3], const float p1[3], const float rel[3], float speed, float reach) {
    float d[3], r[3], len2, near, half, lo, hi, c0, slope;
    const float far = reach + t->weak_radius;
    int k;
    if (gs_dot(rel, t->out) > GS_AWAY * speed && speed > 1.0f) return 0;
    for (k = 0; k < 3; ++k) { d[k] = p1[k] - p0[k]; r[k] = p0[k] - t->weak[k]; }
    len2 = gs_dot(d, d);
    if (len2 < 1e-10f) return gs_dot(r, r) <= far * far && gs_dot(r, t->out) >= GS_CONE * sqrtf(gs_dot(r, r));
    /* The part of the way inside the ball round it */
    near = -gs_dot(r, d) / len2;
    half = near * near - (gs_dot(r, r) - far * far) / len2;
    if (half < 0.0f) return 0;
    half = sqrtf(half);
    lo = fmaxf(0.0f, near - half);
    hi = fminf(1.0f, near + half);
    if (lo > hi) return 0;
    /* Of that, anything inside the cone in front of it. The way is short, a few looks along it are exact enough */
    c0 = 0.0f;
    slope = (hi - lo) / 8.0f;
    for (k = 0; k <= 8; ++k) {
        float q[3];
        int i;
        c0 = lo + slope * (float)k;
        for (i = 0; i < 3; ++i) q[i] = r[i] + d[i] * c0;
        if (gs_dot(q, t->out) >= GS_CONE * sqrtf(gs_dot(q, q))) return 1;
    }
    return 0;
}

int gs_step(const gs_params_t* p, gs_state_t* s, int pressed, const float pos[3], const float vel[3], gs_target_t* targets, int n, float dt, gs_hit_t* out, int max_hits) {
    float way[GS_PAST + 1][3], when[GS_PAST + 1];
    int ways = 0, hits = 0, i, k, w;
    if (!(dt > 0.0f) || !isfinite(dt) || !isfinite(gs_dot(pos, pos)) || !isfinite(gs_dot(vel, vel))) return 0;
    if (n > GS_MAX_TARGETS) n = GS_MAX_TARGETS;
    s->began = 0;
    s->wait = fmaxf(0.0f, s->wait - dt);
    s->queued = fmaxf(0.0f, s->queued - dt);
    if (pressed) s->queued = fmaxf(GS_QUEUE, dt);
    if (!s->ready) {
        memcpy(s->last, pos, sizeof s->last);
        s->ready = 1;
    }
    if (s->queued > 0.0f && s->wait <= 0.0f) { /* A new one: it also looks at the way just flown */
        s->active = p->window + dt;
        s->wait = p->wait;
        s->queued = 0.0f;
        s->done = s->bounced = 0;
        s->began = 1;
        ++s->count;
        for (i = 0; i < GS_MAX_TARGETS; ++i) s->nearest[i] = 1e9f;
        for (i = 0; i < s->past_count; ++i) {
            if (s->past_time[i] > p->grace) continue;
            memcpy(way[ways], s->past[i], sizeof way[ways]);
            when[ways++] = s->past_time[i] + dt;
        }
    }
    if (s->active > 0.0f) {
        const float over = s->active - dt; /* <= 0: the last step of it */
        memcpy(way[ways], s->last, sizeof way[ways]);
        when[ways++] = dt;
        for (i = 0; i < n; ++i) {
            gs_target_t* t = &targets[i];
            float rel[3], speed, reach, near[3], gap = 1e9f, at[3] = { 0.0f, 0.0f, 0.0f };
            int weak = 0;
            if (t->health <= 0.0f || (s->done >> i & 1u)) continue;
            for (k = 0; k < 3; ++k) rel[k] = vel[k] - t->vel[k];
            speed = sqrtf(gs_dot(rel, rel));
            reach = p->reach + gs_clamp(p->reach_speed * speed, 0.0f, p->reach_most);
            for (w = 0; w < ways && !weak; ++w) {
                float p0[3], p1[3], q[3], to = w + 1 < ways ? when[w + 1] : 0.0f;
                int part;
                for (k = 0; k < 3; ++k) { /* Where it was, seen from the target */
                    p0[k] = way[w][k] + t->vel[k] * when[w];
                    p1[k] = (w + 1 < ways ? way[w + 1][k] : pos[k]) + t->vel[k] * to;
                }
                weak = gs_meets_weak(t, p0, p1, rel, speed, reach);
                for (part = 0; part <= 4; ++part) {
                    float g;
                    for (k = 0; k < 3; ++k) q[k] = p0[k] + (p1[k] - p0[k]) * 0.25f * (float)part;
                    g = gs_to_line(q, t->a, t->b, near) - t->radius;
                    if (g < gap) {
                        const float l = fmaxf(g + t->radius, 1e-4f);
                        gap = g;
                        for (k = 0; k < 3; ++k) at[k] = near[k] + (q[k] - near[k]) * (t->radius / l);
                    }
                }
            }
            if (weak) {
                s->done |= 1u << i;
                if (hits < max_hits) {
                    gs_hit_t* h = &out[hits++];
                    h->target = i;
                    h->kind = GS_WEAK;
                    h->speed = speed;
                    h->damage = gs_damage(p, speed);
                    t->health = fmaxf(0.0f, t->health - h->damage);
                    if (t->health < 0.02f) t->health = 0.0f;
                    h->down = t->health <= 0.0f;
                    memcpy(h->at, t->weak, sizeof h->at);
                }
                continue;
            }
            /* All the rest: decided where the way is closest, so that a cut that still comes round to the weak spot is not turned away */
            if (!(s->bounced >> i & 1u) && fminf(gap, s->nearest[i]) < GS_BODY * reach && (gap > s->nearest[i] - 1e-3f || over <= 0.0f)) {
                s->bounced |= 1u << i;
                if (hits < max_hits) {
                    gs_hit_t* h = &out[hits++];
                    h->target = i;
                    h->kind = GS_BOUNCE;
                    h->speed = speed;
                    h->damage = 0.0f;
                    h->down = 0;
                    memcpy(h->at, at, sizeof h->at);
                }
            }
            s->nearest[i] = fminf(s->nearest[i], gap);
        }
        s->active = fmaxf(0.0f, over);
    }
    /* Remember the way for a press that comes a little late. The oldest is dropped when it is full */
    for (i = 0; i < s->past_count; ++i) s->past_time[i] += dt;
    for (i = 0; i < s->past_count && s->past_time[i] > p->grace + 0.1f; ++i) {}
    if (i == 0 && s->past_count == GS_PAST) i = 1;
    memmove(s->past, s->past + i, sizeof s->past[0] * (size_t)(s->past_count - i));
    memmove(s->past_time, s->past_time + i, sizeof s->past_time[0] * (size_t)(s->past_count - i));
    s->past_count -= i;
    memcpy(s->past[s->past_count], s->last, sizeof s->last);
    s->past_time[s->past_count++] = dt;
    memcpy(s->last, pos, sizeof s->last);
    return hits;
}
