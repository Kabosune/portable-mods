// SPDX-License-Identifier: MIT
/*
 * practice_dummies.h - Seven training machines in the practice town, and a round against the clock.
 * Each is a canvas drum on a timber mast: shield boards in front, a glowing plate on the back, a lantern on a boom that
 * points to the plate's side. Local frame of practice_town.h: Z-up meters.
 */
#ifndef PRACTICE_DUMMIES_H
#define PRACTICE_DUMMIES_H

#include "gear_strike.h"

#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct pd_spot {
    float foot[3];
    float yaw;    /* The way the front looks: 0 = +Y, turning left */
    float height; /* m from the foot to the middle of the drum */
    float size;   /* Radius of the drum, m */
} pd_spot_t;

enum { PD_COUNT = 7, PD_MAX = 8 }; /* How many there are; how many machines of any kind a round has room for */
#define PD_LONG 1.30f /* Half the length of the drum, */
#define PD_DISC 0.48f /* the radius of the plate, */
#define PD_MAST 0.13f /* and of the mast, for a drum of radius 1 */

static const pd_spot_t pd_spots[PD_COUNT] = {
    { {   0.0f, -245.0f,  0.0f },  0.000f, 35.0f, 2.8f }, /* The first: seen from the start roof, its back to you */
    { {   0.0f, -150.0f,  0.0f }, -1.571f, 15.0f, 2.3f }, /* Side on to the avenue */
    { {  54.0f,  -66.0f,  0.0f },  3.142f, 28.0f, 2.8f }, /* A side street, front to whoever comes */
    { {   0.0f,    4.0f,  0.0f },  3.142f, 40.0f, 3.3f }, /* The tall one, front first: turn round behind it */
    { { -56.0f,   50.0f,  0.0f },  1.571f, 12.0f, 2.0f }, /* Low, close to the ground */
    { {  93.0f,   25.0f, 16.29f },  1.571f,  8.5f, 1.8f }, /* On the roof of a hall, back to the street */
    { {   0.0f,  222.0f,  0.0f },  2.356f, 22.0f, 2.8f }  /* The far end, half turned away */
};

/* As a target, in the local frame. */
static inline gs_target_t pd_target(const pd_spot_t* d) {
    gs_target_t t;
    const float out[3] = { sinf(d->yaw), -cosf(d->yaw), 0.0f };
    const float half = (PD_LONG - 0.6f) * d->size; /* The ends of the drum are round */
    int k;
    memset(&t, 0, sizeof t);
    for (k = 0; k < 3; ++k) {
        t.a[k] = t.b[k] = d->foot[k] + (k == 2 ? d->height : 0.0f);
        t.out[k] = out[k];
    }
    t.a[2] -= half;
    t.b[2] += half;
    t.radius = d->size;
    for (k = 0; k < 3; ++k) t.weak[k] = d->foot[k] + (k == 2 ? d->height : 0.0f) + out[k] * 1.04f * d->size;
    t.weak_radius = PD_DISC * d->size;
    t.health = 1.0f;
    return t;
}

/* A ray against an upright cylinder. Returns the distance, or a negative number. */
static inline float pd_ray_cylinder(const float o[3], const float d[3], float x, float y, float z0, float z1, float r, float normal[3]) {
    const float ox = o[0] - x, oy = o[1] - y;
    const float a = d[0] * d[0] + d[1] * d[1], b = ox * d[0] + oy * d[1], c = ox * ox + oy * oy - r * r;
    const float disc = b * b - a * c;
    int end;
    if (a > 1e-9f && disc >= 0.0f) {
        const float t = (-b - sqrtf(disc)) / a, z = o[2] + d[2] * t;
        if (t >= 0.0f && z >= z0 && z <= z1) {
            normal[0] = (ox + d[0] * t) / r;
            normal[1] = (oy + d[1] * t) / r;
            normal[2] = 0.0f;
            return t;
        }
    }
    for (end = 0; end < 2; ++end) { /* Top and bottom */
        const float z = end ? z1 : z0;
        float t, px, py;
        if (fabsf(d[2]) < 1e-6f || (end ? d[2] > 0.0f || o[2] < z : d[2] < 0.0f || o[2] > z)) continue;
        t = (z - o[2]) / d[2];
        px = ox + d[0] * t;
        py = oy + d[1] * t;
        if (t < 0.0f || px * px + py * py > r * r) continue;
        normal[0] = normal[1] = 0.0f;
        normal[2] = end ? 1.0f : -1.0f;
        return t;
    }
    return -1.0f;
}

/* What a hook can bite: the drum and the mast. Returns the distance, or a negative number. */
static inline float pd_ray(const pd_spot_t* s, const float o[3], const float d[3], float max_dist, float normal[3]) {
    const float mid = s->foot[2] + s->height, half = PD_LONG * s->size;
    float n[2][3], best = -1.0f, t[2];
    int i;
    t[0] = pd_ray_cylinder(o, d, s->foot[0], s->foot[1], mid - half, mid + half, s->size, n[0]);
    t[1] = pd_ray_cylinder(o, d, s->foot[0], s->foot[1], s->foot[2], mid - half, PD_MAST * s->size + 0.05f, n[1]);
    for (i = 0; i < 2; ++i) {
        if (t[i] < 0.0f || t[i] > max_dist || (best >= 0.0f && t[i] >= best)) continue;
        best = t[i];
        memcpy(normal, n[i], sizeof n[i]);
    }
    return best;
}

/*
 * Nobody crashes into a drum: whoever flies at one is led round it. Turns vel a little before, and takes away only what
 * would still go in. Never adds speed. body: the middle of the player. Returns 1 when it did something.
 */
static inline int pd_lead_round(const pd_spot_t* s, const float body[3], float vel[3], float dt) {
    const gs_target_t t = pd_target(s);
    const float room = s->size + 0.75f; /* With the player's own radius */
    const float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    float to[3], miss[3], along, time, off, z, side[3], in, len, want, turn, share;
    int k, did = 0;
    if (speed < 0.5f || !(dt > 0.0f)) return 0;
    /* Where the way comes closest to the line through the drum */
    along = -((body[0] - t.a[0]) * vel[0] + (body[1] - t.a[1]) * vel[1]);
    len = vel[0] * vel[0] + vel[1] * vel[1];
    time = len > 1.0f ? along / len : 0.0f;
    if (time > 0.0f && time < 0.45f) {
        z = body[2] + vel[2] * time;
        miss[0] = body[0] + vel[0] * time - t.a[0];
        miss[1] = body[1] + vel[1] * time - t.a[1];
        miss[2] = z > t.b[2] ? z - t.b[2] : z < t.a[2] ? z - t.a[2] : 0.0f;
        off = sqrtf(miss[0] * miss[0] + miss[1] * miss[1] + miss[2] * miss[2]);
        if (off < room) {
            const float flat = sqrtf(len);
            if (off < 0.05f) { miss[0] = -vel[1] / flat; miss[1] = vel[0] / flat; miss[2] = 0.0f; off = 0.05f; for (k = 0; k < 3; ++k) miss[k] *= off; }
            for (k = 0; k < 3; ++k) side[k] = miss[k] / off;
            in = side[0] * vel[0] + side[1] * vel[1] + side[2] * vel[2];
            for (k = 0; k < 3; ++k) side[k] -= vel[k] * in / (speed * speed); /* Square to the way */
            len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
            if (len > 0.05f) {
                want = (room - off) / fmaxf(speed * time, 0.5f); /* rad, about */
                turn = fminf(want, 1.4f) * fminf(1.0f, dt / fmaxf(0.35f * time, 0.02f));
                for (k = 0; k < 3; ++k) vel[k] = vel[k] * cosf(turn) + side[k] / len * speed * sinf(turn);
                did = 1;
            }
        }
    }
    /* Touching it */
    share = t.b[2] > t.a[2] ? (body[2] - t.a[2]) / (t.b[2] - t.a[2]) : 0.0f;
    share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
    to[0] = body[0] - t.a[0];
    to[1] = body[1] - t.a[1];
    to[2] = body[2] - (t.a[2] + (t.b[2] - t.a[2]) * share);
    len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    if (len < room) {
        if (len < 0.01f) { to[0] = 1.0f; to[1] = to[2] = 0.0f; len = 1.0f; }
        if (to[2] > 0.95f * len) to[0] += 0.4f * len; /* Nobody stands on top of it */
        len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        in = (to[0] * vel[0] + to[1] * vel[1] + to[2] * vel[2]) / len;
        if (in < 0.0f) for (k = 0; k < 3; ++k) vel[k] -= to[k] / len * in;
        did = 1;
    }
    return did;
}

/* Metres to move the player out of the drum, 0 when outside. dir: which way. */
static inline float pd_overlap(const pd_spot_t* s, const float body[3], float dir[3]) {
    const gs_target_t t = pd_target(s);
    const float room = s->size + 0.70f, z = body[2] < t.a[2] ? t.a[2] : body[2] > t.b[2] ? t.b[2] : body[2];
    const float d[3] = { body[0] - t.a[0], body[1] - t.a[1], body[2] - z };
    const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    int k;
    if (len >= room) return 0.0f;
    if (len < 0.01f) { dir[0] = 1.0f; dir[1] = dir[2] = 0.0f; }
    else for (k = 0; k < 3; ++k) dir[k] = d[k] / len;
    return room - len;
}

/* ---- A round: the clock runs from leaving the start until the last one is down ---- */

typedef struct pd_run {
    gs_target_t target[PD_MAX]; /* Local frame. Those not in the round have no health */
    int   left, slashes, started, done;
    float time;
} pd_run_t;

static inline void pd_restart(pd_run_t* r) {
    int i;
    memset(r, 0, sizeof *r);
    for (i = 0; i < PD_COUNT; ++i) r->target[i] = pd_target(&pd_spots[i]);
    r->left = PD_COUNT;
}

/* After gs_step. moved: the player has left the start. Returns 1 in the moment the round is finished. */
static inline int pd_update(pd_run_t* r, int moved, float dt) {
    int i;
    if (r->done) return 0;
    r->started |= moved;
    if (r->started) r->time += dt;
    r->left = 0;
    for (i = 0; i < PD_MAX; ++i) r->left += r->target[i].health > 0.0f;
    r->done = r->left == 0;
    return r->done;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_DUMMIES_H */
