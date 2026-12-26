// SPDX-License-Identifier: MIT
/*
 * practice_carts.h - Six rolling carts in the streets of the practice town, and their round against the clock.
 * The first are slow, large and easily taken in; the last are small and quick. The round itself is pd_run_t, as for the
 * standing machines. Same local frame as practice_town.h.
 */
#ifndef PRACTICE_CARTS_H
#define PRACTICE_CARTS_H

#include "gear_cart.h"
#include "gear_moves.h"
#include "practice_dummies.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { TC_COUNT = 6 }; /* No more than PD_COUNT: they use its round */

static const gc_spec_t tc_specs[TC_COUNT] = {
    /* west   south    east   north  corner start back  speed height size  plate tough  notice sign  turn  guard rest */
    {  -7.0f, -255.0f,   7.0f, -150.0f, 7.0f, 0.02f, 0,  3.0f, 17.0f, 3.6f, 0.62f, 0.55f, 40.0f, 1.1f, 0.35f, 3.5f, 7.0f }, /* Rolls away from the start roof, its plate to the player */
    {  50.0f, -200.0f,  62.0f,  -90.0f, 6.0f, 0.05f, 0,  3.5f, 15.0f, 3.2f, 0.58f, 0.60f, 42.0f, 1.0f, 0.40f, 4.0f, 6.0f }, /* A side street */
    {  -7.5f,  -70.0f,   7.5f,   60.0f, 7.5f, 0.05f, 0,  4.5f, 19.0f, 2.9f, 0.54f, 0.75f, 44.0f, 0.85f, 0.50f, 4.5f, 5.0f }, /* The middle of the avenue */
    { -61.0f,  -10.0f, -51.0f,  115.0f, 5.0f, 0.60f, 1,  5.5f, 13.0f, 2.6f, 0.52f, 0.85f, 45.0f, 0.75f, 0.60f, 5.0f, 4.5f }, /* The street to the west */
    {   0.0f,  109.0f,  56.0f,  221.0f, 9.0f, 0.10f, 0,  7.0f, 11.0f, 2.4f, 0.50f, 0.95f, 45.0f, 0.60f, 0.70f, 5.5f, 4.0f }, /* Round two blocks in the north */
    {  56.0f,   -3.0f, 112.0f,  109.0f, 9.0f, 0.55f, 1,  9.0f,  9.0f, 2.1f, 0.48f, 1.00f, 45.0f, 0.50f, 0.80f, 6.0f, 3.5f }  /* Small and quick */
};

/* The drum where it is now, in the words of the standing machines */
static inline pd_spot_t tc_spot_of(const gc_spec_t* spec, const gc_cart_t* c) {
    pd_spot_t s;
    memcpy(s.foot, c->pos, sizeof s.foot);
    s.yaw = c->yaw;
    s.height = spec->height;
    s.size = spec->size;
    return s;
}
static inline pd_spot_t tc_spot(int i, const gc_cart_t* c) { return tc_spot_of(&tc_specs[i], c); }

static inline gs_target_t tc_target_of(const gc_spec_t* spec, const gc_cart_t* c, float health) {
    const pd_spot_t s = tc_spot_of(spec, c);
    gs_target_t t = pd_target(&s);
    memcpy(t.vel, c->vel, sizeof t.vel);
    t.weak_radius = spec->plate * s.size;
    t.health = health;
    return t;
}
static inline gs_target_t tc_target(int i, const gc_cart_t* c, float health) { return tc_target_of(&tc_specs[i], c, health); }

/* What a hook holds on to: it goes along with the cart, and swings like any other hook */
static inline gm_vehicle_t tc_hold_of(const gc_spec_t* spec, int i, const gc_cart_t* c) {
    const float half = PD_LONG * spec->size;
    gm_vehicle_t v;
    memset(&v, 0, sizeof v);
    v.id = i + 1;
    v.hold = 1;
    memcpy(v.pos, c->pos, sizeof v.pos);
    v.pos[2] += spec->height - half;
    v.yaw = c->yaw;
    v.half[0] = v.half[1] = 0.85f * spec->size;
    v.half[2] = half;
    v.round = spec->size;
    memcpy(v.vel, c->vel, sizeof v.vel);
    return v;
}
static inline gm_vehicle_t tc_hold(int i, const gc_cart_t* c) { return tc_hold_of(&tc_specs[i], i, c); }

/* The same for a standing machine */
static inline gm_vehicle_t tc_hold_still(int i) {
    const pd_spot_t* d = &pd_spots[i];
    gm_vehicle_t v;
    memset(&v, 0, sizeof v);
    v.id = i + 1;
    v.hold = 1;
    memcpy(v.pos, d->foot, sizeof v.pos);
    v.pos[2] += d->height - PD_LONG * d->size;
    v.yaw = d->yaw;
    v.half[0] = v.half[1] = 0.85f * d->size;
    v.half[2] = PD_LONG * d->size;
    v.round = d->size;
    return v;
}

/*
 * As pd_lead_round, seen from the cart. Never adds speed, however the cart comes. A cart can turn into the player's way too
 * late to be led round: then a hard bump becomes a slide along the drum, with the speed they had.
 */
static inline int tc_lead(const pd_spot_t* s, const float moves[3], const float body[3], float vel[3], float dt) {
    const float before = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    float rel[3], came[3], had = 0.0f, has = 0.0f, bump = 0.0f, after = 0.0f;
    int k;
    for (k = 0; k < 3; ++k) { rel[k] = came[k] = vel[k] - moves[k]; had += rel[k] * rel[k]; }
    if (!pd_lead_round(s, body, rel, dt)) return 0;
    for (k = 0; k < 3; ++k) { has += rel[k] * rel[k]; bump += (rel[k] - came[k]) * (rel[k] - came[k]); }
    had = sqrtf(had);
    has = sqrtf(has);
    bump = sqrtf(bump);
    if (bump > 4.0f && has < 0.98f * had) {
        if (has < 0.05f * had) { /* Dead centre: to the side */
            const float flat = fmaxf(hypotf(came[0], came[1]), 0.01f);
            rel[0] = -came[1] / flat;
            rel[1] = came[0] / flat;
            rel[2] = 0.0f;
            has = 1.0f;
        }
        for (k = 0; k < 3; ++k) rel[k] *= had / has;
    }
    for (k = 0; k < 3; ++k) { vel[k] = rel[k] + moves[k]; after += vel[k] * vel[k]; }
    after = sqrtf(after);
    if (after > before) for (k = 0; k < 3; ++k) vel[k] *= before / after;
    return 1;
}

static inline int tc_lead_round(int i, const gc_cart_t* c, const float body[3], float vel[3], float dt) {
    const pd_spot_t s = tc_spot(i, c);
    return tc_lead(&s, c->vel, body, vel, dt);
}

static inline void tc_restart(pd_run_t* r, gc_cart_t cart[TC_COUNT]) {
    int i;
    memset(r, 0, sizeof *r); /* Those beyond the last cart count as down */
    for (i = 0; i < TC_COUNT; ++i) {
        gc_reset(&tc_specs[i], &cart[i]);
        r->target[i] = tc_target(i, &cart[i], tc_specs[i].tough);
    }
    r->left = TC_COUNT;
}

typedef int (*tc_sight_fn_t)(const float from[3], const float to[3], void* ctx); /* 1 = nothing solid in between */

/*
 * Before gs_step: moves the carts on and puts the targets where they are now. They set off with the clock, so that every
 * round begins alike. events: gc_event_t bits are added for each cart. Finish the step with gs_step, tc_hit and pd_update.
 */
static inline void tc_step(pd_run_t* r, gc_cart_t cart[TC_COUNT], const float player[3], tc_sight_fn_t sees, void* ctx, float dt, int events[TC_COUNT]) {
    int i;
    if (!r->started) return;
    for (i = 0; i < TC_COUNT; ++i) {
        const float lamp[3] = {cart[i].pos[0], cart[i].pos[1], cart[i].pos[2] + tc_specs[i].height};
        const int seen = cart[i].mood == GC_ROLL && gc_in_range(&tc_specs[i], &cart[i], player) && (!sees || sees(lamp, player, ctx));
        events[i] |= gc_step(&tc_specs[i], &cart[i], player, seen, dt);
        r->target[i] = tc_target(i, &cart[i], r->target[i].health);
    }
}

static inline void tc_hit(gc_cart_t cart[TC_COUNT], const gs_hit_t* hit, const float vel[3]) {
    gc_hit(&tc_specs[hit->target], &cart[hit->target], hit->kind == GS_WEAK, hit->down, vel);
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_CARTS_H */
