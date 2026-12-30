#include "blast.h"

#include <math.h>
#include <string.h>

#define PULL_PIECE 0.002f /* the braking is far stronger than anything else: walk it in small pieces */

static float len3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

/* 1 up to inner, 0 from outer on */
static float fade(float d, float inner, float outer) {
    if (outer <= inner) return d <= outer ? 1.0f : 0.0f;
    return clamp01((outer - d) / (outer - inner));
}

float prj_blast_share(const prj_blast *b, float distance) {
    if (!isfinite(distance) || b->outer <= 0.0f) return 0.0f;
    return fade(distance < 0.0f ? 0.0f : distance, b->inner, b->outer);
}

int prj_blast_body(const prj_blast *b, const float at[3], const prj_body *body, prj_clear_fn clear, void *user, prj_blast_hit *out) {
    memset(out, 0, sizeof(*out));
    if (!finite3(at) || !finite3(body->mid) || !finite3(body->half)) return 0;
    float to[3];
    for (int i = 0; i < 3; ++i) to[i] = body->mid[i] - at[i];
    const float d = len3(to);

    /* Share of the way to the middle at which the line enters the box */
    float enter = 0.0f;
    for (int i = 0; i < 3; ++i)
        if (fabsf(to[i]) > body->half[i]) enter = fmaxf(enter, 1.0f - body->half[i] / fabsf(to[i]));
    out->distance = d * enter;
    const float share = prj_blast_share(b, out->distance);
    if (share <= 0.0f) return 0;

    if (clear && enter > 0.0f) {
        float near_side[3];
        for (int i = 0; i < 3; ++i) near_side[i] = at[i] + to[i] * enter;
        if (!clear(user, at, near_side, body->id) && !clear(user, at, body->eyes, body->id)) return 0;
    }
    out->share = share;
    out->damage = share * (body->armoured ? b->damage_armour : b->damage);
    const float mass = body->mass > 0.0f ? body->mass : PRJ_MASS;
    if (d > 1e-6f)
        for (int i = 0; i < 3; ++i) out->push[i] = to[i] / d * b->force * share / mass;
    return 1;
}

void prj_push(float vel[3], const float push[3], float max_speed) {
    if (!finite3(push)) return;
    const float was = len3(vel);
    for (int i = 0; i < 3; ++i) vel[i] += push[i];
    const float limit = fmaxf(max_speed, was), now = len3(vel);
    if (max_speed > 0.0f && now > limit)
        for (int i = 0; i < 3; ++i) vel[i] *= limit / now;
}

int prj_area_due(const prj_area *a, float age, int done) {
    if (!isfinite(age) || a->tick_sec <= 0.0f || age < a->first_sec - 1e-5f || a->end_sec <= a->first_sec) return 0;
    const int all = (int)ceilf((a->end_sec - a->first_sec) / a->tick_sec - 1e-3f);
    int by_now = 1 + (int)floorf((age - a->first_sec) / a->tick_sec + 1e-3f);
    if (by_now > all) by_now = all;
    return by_now > done ? by_now - done : 0;
}

float prj_pull_step(const prj_pull *p, const float at[3], const float pos[3], float vel[3], float dt) {
    float to[3];
    if (!isfinite(dt) || dt <= 0.0f || !finite3(pos)) return 0.0f;
    for (int i = 0; i < 3; ++i) to[i] = at[i] - pos[i];
    const float d = len3(to), pull = fade(d, p->inner, p->outer), brake = fade(d, p->brake_inner, p->brake_outer);
    if (d > 1e-6f) for (int i = 0; i < 3; ++i) to[i] /= d;
    for (float left = fminf(dt, 0.25f); left > 1e-7f; left -= PULL_PIECE) {
        const float h = fminf(left, PULL_PIECE);
        if (pull > 0.0f && d > 1e-6f) {
            const float in = vel[0] * to[0] + vel[1] * to[1] + vel[2] * to[2];
            const float add = fminf(p->accel * pull * h, p->top_speed - in);
            if (add > 0.0f) for (int i = 0; i < 3; ++i) vel[i] += to[i] * add;
        }
        const float v = len3(vel);
        if (brake > 0.0f && v > p->brake_floor && v > 0.0f) {
            const float to_speed = fmaxf(p->brake_floor, v - p->brake * brake * h);
            for (int i = 0; i < 3; ++i) vel[i] *= to_speed / v;
        }
    }
    return pull;
}
