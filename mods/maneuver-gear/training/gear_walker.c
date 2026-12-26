// SPDX-License-Identifier: MIT
/* gear_walker.c - see gear_walker.h */

#include "gear_walker.h"

#include <math.h>
#include <string.h>

#define GW_PI      3.14159265f
#define GW_SUB     (1.0f / 240.0f) /* Its own step, so that the frame rate does not matter */
#define GW_PUSH    1.6f  /* m/s2 it sets off and brakes with */
#define GW_HALT    4.0f  /* and stops with when it has seen the player, or was hit */
#define GW_RATTLE  1.6f  /* s after a blow on the shield */
#define GW_FAR     1.5f  /* Times the notice distance: the player is gone, */
#define GW_GONE    1.0f  /* after so many s */
#define GW_DWELL   0.28f /* Share of a step for which all feet stand before the next goes */
#define GW_NEAR    0.7f  /* m a foot may be off its place without a step */
#define GW_KNEES   0.44f /* Height of the body on its knees, for 1 standing */
#define GW_BOW     0.24f /* rad it bows forward then */
#define GW_DROP    11.0f /* m/s2 it goes down with, */
#define GW_DROPS   11.0f /* and m/s at most: something this big buckles, it does not fall like a stone */
#define GW_BODY    0.75f /* m: the player's own radius, with a little air */
#define GW_AHEAD   0.45f /* s ahead that whoever flies at it is led round */
#define GW_LOW     3.5f  /* m over the street, under which nobody is pushed down */

typedef struct gw_shape { float a[3], b[3], va[3], vb[3], r; } gw_shape_t;
enum { GW_SHAPES = 1 + 3 * GW_LEGS };

static float gw_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float gw_wrap(float a) { return remainderf(a, 2.0f * GW_PI); }
static float gw_dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float gw_len(const float a[3]) { return sqrtf(gw_dot(a, a)); }

static float gw_way(const gw_spec_t* s, float dir[2]) { /* Its length, and which way it goes */
    const float x = s->to[0] - s->from[0], y = s->to[1] - s->from[1], len = fmaxf(hypotf(x, y), 0.01f);
    dir[0] = x / len;
    dir[1] = y / len;
    return len;
}

static void gw_ground(const gw_spec_t* s, float along, float out[2]) {
    float dir[2];
    const float len = gw_way(s, dir);
    along = gw_clamp(along, 0.0f, len);
    out[0] = s->from[0] + dir[0] * along;
    out[1] = s->from[1] + dir[1] * along;
}

/* Where a foot belongs: one ahead, two behind with the plate between them */
static void gw_home(const gw_spec_t* s, float along, float yaw, int leg, float out[2]) {
    const float a = yaw + 2.0f * GW_PI / 3.0f * (float)leg;
    gw_ground(s, along, out);
    out[0] -= sinf(a) * GW_STAND * s->size;
    out[1] += cosf(a) * GW_STAND * s->size;
}

/* The body on its legs. Velocities are what changed since the last time */
static void gw_pose(const gw_spec_t* s, gw_walker_t* w, float h) {
    const gw_walker_t was = *w;
    const float knees = (1.0f - GW_KNEES) * s->height, cy = cosf(w->yaw), sy = sinf(w->yaw);
    float at[2], c, t;
    int i, k;
    gw_ground(s, w->along, at);
    w->tilt = GW_BOW * gw_clamp(w->low / knees, 0.0f, 1.6f);
    c = cosf(w->tilt);
    t = sinf(w->tilt);
    w->body[0] = at[0] + w->sway[0];
    w->body[1] = at[1] + w->sway[1];
    w->body[2] = s->height - w->low - 0.25f * hypotf(w->sway[0], w->sway[1]);
    for (i = 0; i < GW_LEGS; ++i) {
        const float a = 2.0f * GW_PI / 3.0f * (float)i, r = 0.80f * s->size, z = -0.80f * s->size;
        const float lx = -sinf(a) * r, ly = cosf(a) * r, fy = ly * c + z * t, fz = z * c - ly * t; /* Bowed with the body */
        const float full = sqrtf(s->height * s->height + 0.6f * s->size * s->size) - 0.62f * s->size;
        float d[3], len, out;
        w->hip[i][0] = w->body[0] + cy * lx - sy * fy;
        w->hip[i][1] = w->body[1] + sy * lx + cy * fy;
        w->hip[i][2] = w->body[2] + fz;
        for (k = 0; k < 3; ++k) d[k] = w->foot[i][k] - w->hip[i][k];
        len = gw_len(d);
        /* The shins slide in brass sleeves, so a knee never has to go further out than this */
        out = s->size * (0.15f + 0.8f * (1.0f - expf(-7.0f * fmaxf(0.0f, full - len) / s->height)));
        for (k = 0; k < 3; ++k) w->knee[i][k] = w->hip[i][k] + 0.46f * d[k];
        w->knee[i][0] += -sinf(w->yaw + a) * out;
        w->knee[i][1] += cosf(w->yaw + a) * out;
        w->knee[i][2] += 0.25f * out;
    }
    for (k = 0; k < 3; ++k) {
        w->vel[k] = h > 0.0f ? (w->body[k] - was.body[k]) / h : 0.0f;
        for (i = 0; i < GW_LEGS; ++i) {
            w->hip_vel[i][k] = h > 0.0f ? (w->hip[i][k] - was.hip[i][k]) / h : 0.0f;
            w->knee_vel[i][k] = h > 0.0f ? (w->knee[i][k] - was.knee[i][k]) / h : 0.0f;
        }
    }
}

void gw_reset(const gw_spec_t* s, gw_walker_t* w) {
    float dir[2];
    int i;
    memset(w, 0, sizeof *w);
    w->along = s->start * gw_way(s, dir);
    w->way = 1;
    w->yaw = atan2f(-dir[0], dir[1]);
    w->health = s->tough;
    w->lifted = -1;
    for (i = 0; i < GW_LEGS; ++i) gw_home(s, w->along, w->yaw, i, w->foot[i]);
    gw_pose(s, w, 0.0f);
}

static float gw_distance(const gw_walker_t* w, const float p[3]) {
    const float d[3] = {p[0] - w->body[0], p[1] - w->body[1], p[2] - w->body[2]};
    return gw_len(d);
}

int gw_in_range(const gw_spec_t* s, const gw_walker_t* w, const float player[3]) { return gw_distance(w, player) < s->notice; }

static void gw_become(gw_walker_t* w, gw_mood_t mood) {
    w->mood = mood;
    w->time = w->away = 0.0f;
}

/* One foot at a time, each in its turn, if it is not where it should be. On its knees they all stay */
static int gw_feet(const gw_spec_t* s, gw_walker_t* w, float h) {
    int i, k, said = 0;
    if (w->lifted < 0) {
        w->settle -= h;
        if (w->settle <= 0.0f && w->low <= 0.0f && w->mood != GW_KNEEL && w->mood != GW_DOWN) {
            const float ahead = s->step * (2.0f + 1.5f * GW_DWELL); /* s until it is half way through standing again */
            for (k = 1; k <= GW_LEGS && w->lifted < 0; ++k) {
                float to[2];
                i = (w->stepped + k) % GW_LEGS;
                gw_home(s, w->along + w->speed * ahead, w->yaw + gw_clamp(w->spin * ahead, -0.6f, 0.6f), i, to);
                if (hypotf(to[0] - w->foot[i][0], to[1] - w->foot[i][1]) <= GW_NEAR) continue;
                w->lifted = w->stepped = i;
                memcpy(w->lift_to, to, sizeof to);
            }
            if (w->lifted >= 0) {
                w->lift_time = 0.0f;
                memcpy(w->lift_from, w->foot[w->lifted], sizeof w->lift_from);
            }
        }
    }
    if (w->lifted >= 0) {
        float* foot = w->foot[w->lifted];
        const float was[3] = {foot[0], foot[1], foot[2]};
        float t, go;
        w->lift_time += h;
        t = fminf(1.0f, w->lift_time / s->step);
        go = t * t * (3.0f - 2.0f * t);
        for (k = 0; k < 2; ++k) foot[k] = w->lift_from[k] + (w->lift_to[k] - w->lift_from[k]) * go;
        foot[2] = 0.13f * s->height * sinf(GW_PI * t * t * (1.6f - 0.6f * t)) * (1.0f - 0.3f * t); /* Up slowly, down with a stomp */
        if (t >= 1.0f) {
            foot[2] = 0.0f;
            said = GW_EVENT_STEP << w->lifted;
            for (k = 0; k < 3; ++k) w->foot_vel[w->lifted][k] = 0.0f;
            w->lifted = -1;
            w->settle = GW_DWELL * s->step;
        } else {
            for (k = 0; k < 3; ++k) w->foot_vel[w->lifted][k] = (foot[k] - was[k]) / h;
        }
    }
    for (k = 0; k < 2; ++k) { /* The weight goes over the feet that stand */
        const float want = w->lifted < 0 ? 0.0f : 0.22f * (w->body[k] - w->hip[w->lifted][k]);
        w->sway[k] += (want - w->sway[k]) * (1.0f - expf(-3.0f / s->step * h));
    }
    return said;
}

int gw_step(const gw_spec_t* s, gw_walker_t* w, const float player[3], int in_sight, float dt) {
    int events = 0, steps, i;
    float h, dir[2], len;
    if (!(dt > 0.0f) || !isfinite(dt) || !isfinite(player[0] + player[1] + player[2])) return 0;
    dt = fminf(dt, 0.25f);
    steps = (int)ceilf(dt / GW_SUB - 0.01f);
    if (steps < 1) steps = 1;
    h = dt / (float)steps;
    len = gw_way(s, dir);
    for (i = 0; i < steps; ++i) {
        const float dx = player[0] - w->body[0], dy = player[1] - w->body[1], away = gw_distance(w, player);
        const float ahead = atan2f(-dir[0] * (float)w->way, dir[1] * (float)w->way), to_player = dx * dx + dy * dy > 9.0f ? atan2f(-dx, dy) : w->yaw;
        float want = 0.0f, rate = 0.0f, look, gain, push, left;
        w->time += h;
        switch (w->mood) {
        case GW_WALK:
            if (in_sight && away < s->notice) {
                gw_become(w, GW_SIGN);
                events |= GW_EVENT_SIGN;
            }
            break;
        case GW_SIGN:
            if (w->time >= s->sign) {
                gw_become(w, GW_GUARD);
                events |= GW_EVENT_TURN;
            }
            break;
        case GW_GUARD:
            w->away = away > GW_FAR * s->notice ? w->away + h : 0.0f;
            if (w->time >= s->guard || w->away >= GW_GONE) {
                gw_become(w, GW_REST);
                events |= GW_EVENT_REST;
            }
            break;
        case GW_REST:
            if (w->time >= s->rest && w->low <= 0.0f) gw_become(w, GW_WALK);
            break;
        case GW_DAZED:
            if (w->time >= GW_RATTLE) {
                gw_become(w, GW_REST);
                events |= GW_EVENT_REST;
            }
            break;
        case GW_KNEEL:
            if (w->time >= s->kneel) {
                gw_become(w, GW_REST);
                w->sink = 0.0f;
                events |= GW_EVENT_RISE | GW_EVENT_REST;
            }
            break;
        case GW_DOWN: break;
        }

        /* Up and down */
        if (w->mood == GW_KNEEL || w->mood == GW_DOWN) {
            const float floor = w->mood == GW_DOWN ? s->height - GW_HALF * s->size : (1.0f - GW_KNEES) * s->height;
            if (w->low < floor || w->sink < 0.0f) {
                w->sink = fminf(GW_DROPS, w->sink + GW_DROP * h);
                w->low += w->sink * h;
                if (w->low >= floor) {
                    w->low = floor;
                    if (w->sink > 3.0f) {
                        w->sinks = 0;
                        events |= w->mood == GW_DOWN ? GW_EVENT_LANDED : GW_EVENT_KNELT;
                        w->sink *= -0.2f; /* A small bounce */
                    } else w->sink = 0.0f;
                }
            }
        } else if (w->low > 0.0f) {
            w->sink += gw_clamp(-fminf(0.24f * s->height, 0.35f + 1.6f * w->low) - w->sink, -4.0f * h, 4.0f * h);
            w->low += w->sink * h;
            if (w->low <= 0.0f) w->low = w->sink = 0.0f;
        }

        /* On along the street, once it looks that way */
        if ((w->mood == GW_WALK || w->mood == GW_REST) && w->low <= 0.0f) {
            left = w->way > 0 ? len - w->along : w->along;
            look = ahead;
            if (left < 0.3f && fabsf(w->speed) < 0.6f) w->way = -w->way;
            else if (fabsf(gw_wrap(ahead - w->yaw)) < 0.3f) want = (float)w->way * fminf(s->speed, sqrtf(2.0f * 0.8f * GW_PUSH * left) + 0.15f);
            rate = gw_clamp(1.5f * gw_wrap(look - w->yaw), -0.8f * s->turn, 0.8f * s->turn);
        } else if (w->mood == GW_GUARD) {
            rate = gw_clamp(2.0f * gw_wrap(to_player - w->yaw), -s->turn, s->turn);
        }
        push = (w->mood == GW_WALK || w->mood == GW_REST ? GW_PUSH : GW_HALT) * h;
        w->speed += gw_clamp(want - w->speed, -push, push);
        w->along = gw_clamp(w->along + w->speed * h, 0.0f, len);

        /* The whole machine turns, and the feet step after it */
        gain = (rate == 0.0f ? 6.0f : 1.6f) * s->turn * h;
        w->spin = gw_clamp(w->spin + gw_clamp(rate - w->spin, -gain, gain), -s->turn, s->turn);
        w->yaw = gw_wrap(w->yaw + w->spin * h);
        if (w->mood == GW_SIGN) w->side = gw_wrap(to_player - w->yaw) < 0.0f ? -1 : 1;
        else w->side = fabsf(rate) < 0.12f * s->turn ? 0 : rate < 0.0f ? -1 : 1;

        events |= gw_feet(s, w, h);
        gw_pose(s, w, h);
    }
    return events;
}

int gw_hit(const gw_spec_t* s, gw_walker_t* w, gw_spot_t spot, float damage) {
    if (w->mood == GW_DOWN) return 0;
    if (spot == GW_SHIELD) {
        if (w->mood != GW_KNEEL && w->low <= 0.0f) gw_become(w, GW_DAZED);
        return 0;
    }
    if (spot == GW_PLATE) {
        if (!w->sinks && (w->cracked || w->mood == GW_KNEEL)) {
            w->health -= damage;
            if (w->health < 0.02f) {
                w->health = 0.0f;
                w->sink = fmaxf(w->sink, 0.0f);
                gw_become(w, GW_DOWN);
                return 1;
            }
        } else {
            w->health = fmaxf(w->health - 0.5f * damage, fminf(w->health, 0.4f * s->tough));
        }
        w->cracked = 1;
    }
    if (w->mood != GW_KNEEL) {
        w->sink = fmaxf(w->sink, 0.0f);
        w->sinks = 1;
    }
    gw_become(w, GW_KNEEL);
    return 0;
}

void gw_plate(const gw_spec_t* s, const gw_walker_t* w, float at[3], float out[3]) {
    int k;
    out[0] = sinf(w->yaw) * cosf(w->tilt);
    out[1] = -cosf(w->yaw) * cosf(w->tilt);
    out[2] = sinf(w->tilt);
    for (k = 0; k < 3; ++k) at[k] = w->body[k] + 1.04f * s->size * out[k];
}

/* ---- Flying round it ---- */

static int gw_shapes(const gw_spec_t* s, const gw_walker_t* w, const float p[3], gw_shape_t out[GW_SHAPES]) {
    const float x = p[0] - w->body[0], y = p[1] - w->body[1], far = 4.0f * s->size + 40.0f;
    int i, k, n = 0;
    if (w->mood == GW_DOWN || x * x + y * y > far * far || p[2] > w->body[2] + far) return 0;
    for (k = 0; k < 3; ++k) {
        out[0].a[k] = out[0].b[k] = w->body[k];
        out[0].va[k] = out[0].vb[k] = w->vel[k];
    }
    out[0].a[2] -= (GW_HALF - 0.6f) * s->size; /* Its ends are round */
    out[0].b[2] += (GW_HALF - 0.6f) * s->size;
    out[0].r = s->size;
    n = 1;
    for (i = 0; i < GW_LEGS; ++i, n += 3) {
        gw_shape_t *thigh = &out[n], *shin = &out[n + 1], *foot = &out[n + 2];
        memcpy(thigh->a, w->hip[i], sizeof thigh->a);
        memcpy(thigh->b, w->knee[i], sizeof thigh->b);
        memcpy(thigh->va, w->hip_vel[i], sizeof thigh->va);
        memcpy(thigh->vb, w->knee_vel[i], sizeof thigh->vb);
        memcpy(shin->a, w->knee[i], sizeof shin->a);
        memcpy(shin->b, w->foot[i], sizeof shin->b);
        memcpy(shin->va, w->knee_vel[i], sizeof shin->va);
        memcpy(shin->vb, w->foot_vel[i], sizeof shin->vb);
        memcpy(foot->a, w->foot[i], sizeof foot->a);
        memcpy(foot->b, w->foot[i], sizeof foot->b);
        memcpy(foot->va, w->foot_vel[i], sizeof foot->va);
        memcpy(foot->vb, w->foot_vel[i], sizeof foot->vb);
        thigh->r = shin->r = GW_LEG * s->size;
        foot->r = GW_FOOT * s->size;
    }
    return n;
}

/* From the nearest place on it to p. share: where along it that is */
static float gw_off(const gw_shape_t* s, const float p[3], float off[3], float* share) {
    float ab[3], ap[3], t;
    int k;
    for (k = 0; k < 3; ++k) { ab[k] = s->b[k] - s->a[k]; ap[k] = p[k] - s->a[k]; }
    t = gw_dot(ab, ab);
    t = t > 1e-6f ? gw_clamp(gw_dot(ap, ab) / t, 0.0f, 1.0f) : 0.0f;
    for (k = 0; k < 3; ++k) off[k] = ap[k] - ab[k] * t;
    *share = t;
    return gw_len(off);
}

/* When the way p + v t comes closest to it, for t up to `most` */
static float gw_closest(const gw_shape_t* s, const float p[3], const float v[3], float most) {
    float d2[3], r[3], a, e, b, c, f, den, t, u;
    int k;
    for (k = 0; k < 3; ++k) { d2[k] = s->b[k] - s->a[k]; r[k] = p[k] - s->a[k]; }
    a = gw_dot(v, v);
    e = gw_dot(d2, d2);
    c = gw_dot(v, r);
    if (a < 1e-6f) return 0.0f;
    if (e < 1e-6f) return gw_clamp(-c / a, 0.0f, most);
    b = gw_dot(v, d2);
    f = gw_dot(d2, r);
    den = a * e - b * b;
    t = den > 1e-5f * a * e ? gw_clamp((b * f - c * e) / den, 0.0f, most) : 0.0f;
    u = (b * t + f) / e;
    if (u < 0.0f) t = gw_clamp(-c / a, 0.0f, most);
    else if (u > 1.0f) t = gw_clamp((b - c) / a, 0.0f, most);
    return t;
}

/* Close to the street nobody is pushed down into it: to the side instead */
static float gw_flatten(const float player[3], const float middle[3], float dir[3], float len) {
    float flat;
    if (dir[2] >= 0.0f || player[2] > GW_LOW) return len;
    dir[2] = 0.0f;
    flat = hypotf(dir[0], dir[1]);
    if (flat < 0.05f * fmaxf(len, 0.1f)) { /* Right under it: away from the machine */
        dir[0] = player[0] - middle[0];
        dir[1] = player[1] - middle[1];
        flat = hypotf(dir[0], dir[1]);
        if (flat < 0.01f) { dir[0] = 1.0f; dir[1] = 0.0f; flat = 1.0f; }
    }
    return flat;
}

static int gw_lead(const gw_shape_t* s, const float middle[3], const float p[3], float vel[3], float dt) {
    const float room = s->r + GW_BODY, before = gw_len(vel);
    float off[3], share, now, moves[3], rel[3], came[3], speed, time, bump = 0.0f, had, has = 0.0f, after;
    int k, did = 0;
    now = gw_off(s, p, off, &share);
    for (k = 0; k < 3; ++k) {
        moves[k] = s->va[k] + (s->vb[k] - s->va[k]) * share;
        rel[k] = came[k] = vel[k] - moves[k];
    }
    had = speed = gw_len(rel);
    if (speed < 0.5f || now > room + speed * GW_AHEAD) return 0;
    time = gw_closest(s, p, rel, GW_AHEAD);
    if (time > 0.0f && now >= room) {
        float at[3], miss[3], away;
        for (k = 0; k < 3; ++k) at[k] = p[k] + rel[k] * time;
        away = gw_off(s, at, miss, &share);
        if (away < room) {
            float side[3], in, len;
            if (away < 0.05f) { /* Dead centre: square to the way and to it */
                const float d[3] = {s->b[0] - s->a[0], s->b[1] - s->a[1], s->b[2] - s->a[2] + 0.01f};
                miss[0] = rel[1] * d[2] - rel[2] * d[1];
                miss[1] = rel[2] * d[0] - rel[0] * d[2];
                miss[2] = rel[0] * d[1] - rel[1] * d[0];
                if (gw_len(miss) < 0.05f * speed * gw_len(d)) { miss[0] = -rel[1]; miss[1] = rel[0]; miss[2] = 0.01f; }
            }
            memcpy(side, miss, sizeof side);
            gw_flatten(p, middle, side, gw_len(side));
            in = gw_dot(side, rel) / (speed * speed);
            for (k = 0; k < 3; ++k) side[k] -= rel[k] * in; /* Square to the way */
            len = gw_len(side);
            if (len > 1e-4f) {
                const float turn = fminf((room - away) / fmaxf(speed * time, 0.5f), 1.4f) * fminf(1.0f, dt / fmaxf(0.35f * time, 0.02f));
                for (k = 0; k < 3; ++k) rel[k] = rel[k] * cosf(turn) + side[k] / len * speed * sinf(turn);
                did = 1;
            }
        }
    }
    if (now < room) { /* Touching it: takes away only what still goes in */
        float len = now, in;
        if (len < 0.01f) { off[0] = 1.0f; off[1] = off[2] = 0.0f; len = 1.0f; }
        if (off[2] > 0.95f * len) off[0] += 0.4f * len; /* Nobody stands on top of it */
        gw_flatten(p, middle, off, len);
        len = gw_len(off);
        in = gw_dot(off, rel) / len;
        if (in < 0.0f) {
            for (k = 0; k < 3; ++k) rel[k] -= off[k] / len * in;
            did = 1;
        }
    }
    if (!did) return 0;
    for (k = 0; k < 3; ++k) { has += rel[k] * rel[k]; bump += (rel[k] - came[k]) * (rel[k] - came[k]); }
    has = sqrtf(has);
    bump = sqrtf(bump);
    if (bump > 4.0f && has < 0.98f * had) { /* A hard bump becomes a slide, with the speed they had */
        if (has < 0.05f * had) {
            const float flat = fmaxf(hypotf(came[0], came[1]), 0.01f);
            rel[0] = -came[1] / flat;
            rel[1] = came[0] / flat;
            rel[2] = 0.0f;
            has = 1.0f;
        }
        for (k = 0; k < 3; ++k) rel[k] *= had / has;
    }
    for (k = 0; k < 3; ++k) vel[k] = rel[k] + moves[k];
    after = gw_len(vel);
    if (after > before) for (k = 0; k < 3; ++k) vel[k] *= before / after;
    return 1;
}

int gw_lead_round(const gw_spec_t* s, const gw_walker_t* w, const float player[3], float vel[3], float dt) {
    gw_shape_t shape[GW_SHAPES];
    const int n = dt > 0.0f ? gw_shapes(s, w, player, shape) : 0;
    int i, did = 0;
    for (i = 0; i < n; ++i) did |= gw_lead(&shape[i], w->body, player, vel, dt);
    return did;
}

float gw_overlap(const gw_spec_t* s, const gw_walker_t* w, const float player[3], float dir[3]) {
    gw_shape_t shape[GW_SHAPES];
    const int n = gw_shapes(s, w, player, shape);
    float most = 0.0f;
    int i, k;
    for (i = 0; i < n; ++i) {
        const float room = shape[i].r + GW_BODY - 0.05f;
        float off[3], share, len = gw_off(&shape[i], player, off, &share), out;
        if (len >= room) continue;
        if (len < 0.01f) { off[0] = 1.0f; off[1] = off[2] = 0.0f; len = 0.01f; out = room; }
        else {
            const float down = off[2];
            const float flat = gw_flatten(player, w->body, off, len);
            out = off[2] == down ? room - len : sqrtf(fmaxf(room * room - down * down, 0.0f)) - (hypotf(off[0], off[1]) > len ? 0.0f : flat);
        }
        if (out <= most) continue;
        most = out;
        len = gw_len(off);
        for (k = 0; k < 3; ++k) dir[k] = off[k] / len;
    }
    return most;
}
