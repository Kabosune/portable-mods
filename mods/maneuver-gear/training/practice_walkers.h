// SPDX-License-Identifier: MIT
/*
 * practice_walkers.h - Eight tall walkers in the streets of the practice town, and their round against the clock. The first is
 * slow, wide and forgiving; the last is the quickest. The round itself is pd_run_t, as for the other machines. Same local
 * frame as practice_town.h.
 */
#ifndef PRACTICE_WALKERS_H
#define PRACTICE_WALKERS_H

#include "gear_moves.h"
#include "gear_walker.h"
#include "practice_carts.h"
#include "practice_dummies.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { TW_COUNT = 8, TW_KNOTS = 4, TW_GRIPS = 12, TW_HOLDS = 104 }; /* No more than PD_MAX, and with their knees than GS_MAX_TARGETS; along each leg; on all legs of one; with the bodies */

static const gw_spec_t tw_specs[TW_COUNT] = { /* From easy to hard. No two share a stretch of street */
    /* from               to                   start speed height size  plate tough  notice sign  turn   guard rest  kneel step */
    { {    0.0f, -278.0f }, {    0.0f, -214.0f }, 0.25f, 2.0f, 29.0f, 5.4f, 0.62f, 0.35f, 32.0f, 1.4f, 0.24f, 4.0f, 9.0f, 9.0f, 1.00f }, /* Walks away from the start roof, its plate to the player */
    { {   56.0f, -225.0f }, {   56.0f,  -85.0f }, 0.30f, 2.2f, 33.0f, 5.3f, 0.61f, 0.40f, 48.0f, 1.3f, 0.26f, 4.2f, 8.5f, 8.5f, 1.00f }, /* The street to the east, in the south */
    { {    0.0f, -180.0f }, {    0.0f,  -50.0f }, 0.15f, 2.4f, 36.0f, 5.2f, 0.60f, 0.45f, 52.0f, 1.2f, 0.29f, 4.5f, 8.0f, 8.0f, 1.00f }, /* The tallest, on the avenue between two crossings */
    { { -112.0f, -150.0f }, { -112.0f,   20.0f }, 0.55f, 2.5f, 31.0f, 5.1f, 0.60f, 0.50f, 52.0f, 1.1f, 0.31f, 4.7f, 7.5f, 7.5f, 0.95f }, /* Two streets to the west */
    { {  -56.0f,  120.0f }, {  -56.0f,  -60.0f }, 0.20f, 2.6f, 25.0f, 4.2f, 0.60f, 0.55f, 52.0f, 1.0f, 0.34f, 5.0f, 7.0f, 7.0f, 0.90f }, /* The street to the west */
    { {  112.0f,  130.0f }, {  112.0f,  -30.0f }, 0.40f, 2.8f, 34.0f, 4.1f, 0.61f, 0.60f, 54.0f, 0.95f, 0.37f, 5.2f, 6.5f, 6.5f, 0.85f }, /* Two streets to the east */
    { {    0.0f,    0.0f }, {    0.0f,  112.0f }, 0.60f, 3.0f, 27.0f, 4.0f, 0.58f, 0.65f, 55.0f, 0.9f, 0.40f, 5.5f, 6.0f, 6.0f, 0.80f }, /* The middle of the avenue */
    { {    0.0f,  270.0f }, {    0.0f,  165.0f }, 0.35f, 3.1f, 30.0f, 4.5f, 0.51f, 0.70f, 56.0f, 0.85f, 0.42f, 5.7f, 5.7f, 5.7f, 0.78f }  /* The quickest, at the far end */
};

/* Its body where it is now, in the words of the standing machines. For drawing the way to it; it is not a drum */
static inline pd_spot_t tw_spot(int i, const gw_walker_t* w) {
    pd_spot_t s;
    s.foot[0] = w->body[0];
    s.foot[1] = w->body[1];
    s.foot[2] = 0.0f;
    s.yaw = w->yaw;
    s.height = w->body[2];
    s.size = tw_specs[i].size;
    return s;
}

static inline gs_target_t tw_target(int i, const gw_walker_t* w) {
    const pd_spot_t s = tw_spot(i, w);
    gs_target_t t = pd_target(&s);
    t.a[2] = w->body[2] - (GW_HALF - 0.6f) * s.size;
    t.b[2] = w->body[2] + (GW_HALF - 0.6f) * s.size;
    gw_plate(&tw_specs[i], w, t.weak, t.out);
    memcpy(t.vel, w->vel, sizeof t.vel);
    t.weak_radius = tw_specs[i].plate * s.size;
    t.health = w->health;
    return t;
}

/* A knee as a target: a blow anywhere near it */
static inline gs_target_t tw_knee(int i, const gw_walker_t* w, int leg) {
    gs_target_t t;
    int k;
    memset(&t, 0, sizeof t);
    for (k = 0; k < 3; ++k) {
        t.a[k] = w->knee[leg][k] + 0.25f * (w->hip[leg][k] - w->knee[leg][k]);
        t.b[k] = w->knee[leg][k] + 0.35f * (w->foot[leg][k] - w->knee[leg][k]);
        t.vel[k] = w->knee_vel[leg][k];
    }
    t.radius = 2.0f * GW_LEG * tw_specs[i].size;
    t.weak[2] = -1e4f; /* It has no weak spot of its own */
    t.out[2] = -1.0f;
    t.health = w->mood == GW_KNEEL || w->mood == GW_DOWN || w->low > 0.0f ? 0.0f : 9.0f; /* On its knees already */
    return t;
}

/* What hooks hold on to: the body, and four places along each leg. They go along with it and never tow. Writes 13 */
static inline int tw_holds(int i, const gw_walker_t* w, gm_vehicle_t* out) {
    const gw_spec_t* s = &tw_specs[i];
    const float half = GW_HALF * s->size, hoop = 0.85f * half;
    gm_vehicle_t* v = out;
    int leg, n, k;
    memset(out, 0, sizeof *out * (1 + TW_GRIPS));
    v->id = i + 1;
    v->hold = 1;
    v->yaw = w->yaw;
    v->pos[0] = w->body[0] - sinf(w->yaw) * sinf(w->tilt) * hoop; /* Hooks sit on its upper hoop, which bows with it */
    v->pos[1] = w->body[1] + cosf(w->yaw) * sinf(w->tilt) * hoop;
    v->pos[2] = w->body[2] - half;
    v->half[0] = v->half[1] = 0.85f * s->size;
    v->half[2] = half;
    v->round = s->size;
    memcpy(v->vel, w->vel, sizeof v->vel);
    for (leg = 0; leg < GW_LEGS; ++leg) for (n = 0; n < TW_KNOTS; ++n) {
        static const float where[TW_KNOTS] = { 0.5f, 1.0f, 1.4f, 1.75f }; /* 0 hip, 1 knee, 2 foot */
        const float t = where[n] < 1.0f ? where[n] : where[n] - 1.0f;
        const float *a = where[n] < 1.0f ? w->hip[leg] : w->knee[leg], *b = where[n] < 1.0f ? w->knee[leg] : w->foot[leg];
        const float *va = where[n] < 1.0f ? w->hip_vel[leg] : w->knee_vel[leg], *vb = where[n] < 1.0f ? w->knee_vel[leg] : w->foot_vel[leg];
        ++v;
        v->id = 100 + i * TW_GRIPS + leg * TW_KNOTS + n;
        v->hold = 1;
        v->yaw = w->yaw;
        v->round = 1.2f * GW_LEG * s->size;
        v->half[0] = v->half[1] = 0.85f * v->round;
        v->half[2] = v->round;
        for (k = 0; k < 3; ++k) {
            v->pos[k] = a[k] + (b[k] - a[k]) * t - (k == 2 ? v->half[2] : 0.0f);
            v->vel[k] = va[k] + (vb[k] - va[k]) * t;
        }
    }
    return 1 + TW_GRIPS;
}

static inline int tw_of(int id) { return id >= 100 ? (id - 100) / (TW_GRIPS) : id - 1; } /* Whose hold that is */

static inline void tw_restart(pd_run_t* r, gw_walker_t walker[TW_COUNT]) {
    int i;
    memset(r, 0, sizeof *r); /* Those beyond the last count as down */
    for (i = 0; i < TW_COUNT; ++i) {
        gw_reset(&tw_specs[i], &walker[i]);
        r->target[i] = tw_target(i, &walker[i]);
    }
    r->left = TW_COUNT;
}

/* Before tw_slash: moves them on. They set off with the clock. events: gw_event_t bits are added for each. */
static inline void tw_step(pd_run_t* r, gw_walker_t walker[TW_COUNT], const float player[3], tc_sight_fn_t sees, void* ctx, float dt, int events[TW_COUNT]) {
    int i;
    if (!r->started) return;
    for (i = 0; i < TW_COUNT; ++i) {
        const int seen = walker[i].mood == GW_WALK && gw_in_range(&tw_specs[i], &walker[i], player) && (!sees || sees(walker[i].body, player, ctx));
        events[i] |= gw_step(&tw_specs[i], &walker[i], player, seen, dt);
        r->target[i] = tw_target(i, &walker[i]);
    }
}

/* Instead of gs_step: finds the hits on plates, shields and knees, and tells the walkers. spot: what each hit met */
static inline int tw_slash(const gs_params_t* p, gs_state_t* s, int pressed, const float pos[3], const float vel[3], pd_run_t* r, gw_walker_t walker[TW_COUNT], float dt, gs_hit_t* out, gw_spot_t* spot, int max_hits) {
    gs_target_t all[TW_COUNT * (1 + GW_LEGS)];
    int i, leg, n;
    for (i = 0; i < TW_COUNT; ++i) {
        all[i] = r->target[i];
        if (all[i].health > 0.0f) all[i].health = 9.0f; /* gw_hit says when it is down */
        for (leg = 0; leg < GW_LEGS; ++leg) all[TW_COUNT + i * GW_LEGS + leg] = tw_knee(i, &walker[i], leg);
    }
    n = gs_step(p, s, pressed, pos, vel, all, TW_COUNT * (1 + GW_LEGS), dt, out, max_hits);
    for (i = 0; i < n; ++i) {
        spot[i] = out[i].kind == GS_WEAK ? GW_PLATE : out[i].target < TW_COUNT ? GW_SHIELD : GW_KNEE;
        if (spot[i] == GW_KNEE) out[i].target = (out[i].target - TW_COUNT) / GW_LEGS;
        out[i].down = gw_hit(&tw_specs[out[i].target], &walker[out[i].target], spot[i], out[i].damage);
        r->target[out[i].target].health = walker[out[i].target].health;
    }
    return n;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_WALKERS_H */
