// SPDX-License-Identifier: MIT
/*
 * practice_chase.h - Six carts to chase down by car, and their round against the clock.
 *
 * Two loops of one-way street through the practice town: cars at one speed in the lane near the middle of the street, carts in
 * the slow lane beside them. A cart that notices somebody in the air flares its lantern, then flees with its shield turned to
 * them, a little slower than the cars drive. Whoever is towed behind a car is noticed by nobody, and for a moment after it.
 *
 * The carts are those of gear_cart.h, the round itself is pd_run_t. Same local frame as practice_town.h.
 */
#ifndef PRACTICE_CHASE_H
#define PRACTICE_CHASE_H

#include "practice_carts.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { CH_COUNT = 6, CH_LOOPS = 2, CH_PER_LOOP = 16, CH_CARS = CH_LOOPS * CH_PER_LOOP, CH_CAR_ID = 101 }; /* CH_COUNT no more than TC_COUNT. Cars have the ids from CH_CAR_ID on */

#define CH_SPEED 20.0f /* m/s, all cars, so that none ever runs into another. As in the town */
#define CH_LANE  4.5f  /* m from the lane of the cars to that of the carts */
#define CH_COVER 2.5f  /* s after a tow in which still nobody notices you, */
#define CH_LOW   9.0f  /* unless you are higher than this, m */
#define CH_GAP   16.0f /* m from one cart to the next, at least: also room for one that has fallen over */
#define CH_CLEAR 5.0f  /* s until one that is down has been cleared away */
#define CH_SUB   (1.0f / 240.0f)

/* The lanes of the cars, clockwise: a rectangle with round corners each. That of the carts lies CH_LANE inside */
static const float ch_loop[CH_LOOPS][5] = { /* west, south, east, north, corner */
    {    4.0f, -230.0f, 108.0f, 112.0f, 14.0f },
    { -108.0f, -230.0f,  -4.0f, 112.0f, 14.0f }
};

typedef struct ch_spec {
    int   loop;
    float flee;     /* m/s while it knows of the player */
    gc_spec_t cart; /* Its path is filled in by ch_cart: here 0 */
} ch_spec_t;

#define CH_PATH 0.0f, 0.0f, 0.0f, 0.0f, 0.0f
static const ch_spec_t ch_specs[CH_COUNT] = {
    /*  flee          start back speed height size  plate tough  notice sign  turn  guard rest */
    { 0, 11.0f, { CH_PATH, 0.163f, 1,  5.0f, 5.0f, 2.00f, 0.62f, 0.14f, 40.0f, 1.0f, 1.2f,  8.0f, 5.0f } }, /* In the avenue, rolling away from the start roof */
    { 1, 12.5f, { CH_PATH, 0.790f, 1,  5.5f, 5.0f, 2.00f, 0.62f, 0.15f, 44.0f, 0.9f, 1.5f,  9.0f, 4.5f } },
    { 0, 14.0f, { CH_PATH, 0.407f, 1,  6.0f, 4.9f, 1.95f, 0.60f, 0.16f, 48.0f, 0.8f, 1.8f, 10.0f, 4.0f } },
    { 1, 15.0f, { CH_PATH, 0.264f, 1,  6.5f, 4.8f, 1.90f, 0.58f, 0.17f, 52.0f, 0.7f, 2.1f, 11.0f, 3.5f } },
    { 0, 16.0f, { CH_PATH, 0.814f, 1,  7.0f, 4.7f, 1.85f, 0.56f, 0.18f, 56.0f, 0.6f, 2.4f, 12.0f, 3.0f } },
    { 1, 17.0f, { CH_PATH, 0.560f, 1,  7.5f, 4.6f, 1.80f, 0.54f, 0.19f, 60.0f, 0.5f, 2.7f, 13.0f, 2.5f } }  /* Small, quick and wide awake */
};
#undef CH_PATH

static inline void ch_path_of(int loop, float inside, gc_spec_t* s) {
    s->west = ch_loop[loop][0] + inside;
    s->south = ch_loop[loop][1] + inside;
    s->east = ch_loop[loop][2] - inside;
    s->north = ch_loop[loop][3] - inside;
    s->corner = ch_loop[loop][4] - inside;
    s->back = 1;
}

/* Cart i in the words of gear_cart.h */
static inline gc_spec_t ch_cart(int i) {
    gc_spec_t s = ch_specs[i].cart;
    ch_path_of(ch_specs[i].loop, CH_LANE, &s);
    return s;
}

/* Car i (0 to CH_CARS - 1) at t s, from any start. Nothing to keep: the time decides */
static inline void ch_car(int i, float t, gm_vehicle_t* out) {
    const int loop = i / CH_PER_LOOP, van = i % 3 == 2;
    gc_spec_t way;
    float whole;
    memset(&way, 0, sizeof way);
    ch_path_of(loop, 0.0f, &way);
    whole = gc_path_length(&way);
    memset(out, 0, sizeof *out);
    gc_path(&way, CH_SPEED * fmodf(t, whole / CH_SPEED) + whole * (float)(i % CH_PER_LOOP) / (float)CH_PER_LOOP, out->pos, &out->yaw);
    out->id = CH_CAR_ID + i;
    out->half[0] = van ? 1.05f : 0.95f;
    out->half[1] = van ? 2.9f : 2.2f;
    out->half[2] = van ? 1.25f : 0.75f;
    out->vel[0] = -sinf(out->yaw) * CH_SPEED;
    out->vel[1] = cosf(out->yaw) * CH_SPEED;
}

/* s after which all cars are where they were */
static inline float ch_car_period(void) {
    gc_spec_t way;
    memset(&way, 0, sizeof way);
    ch_path_of(0, 0.0f, &way);
    return gc_path_length(&way) / CH_SPEED;
}

typedef struct ch_state {
    gc_cart_t cart[CH_COUNT];
    float cover; /* s in which still nobody notices the player */
} ch_state_t;

static inline int ch_gone(const gc_cart_t* c) { return c->mood == GC_DOWN && c->time > CH_CLEAR; } /* Cleared away: not drawn any more */

static inline void ch_restart(pd_run_t* r, ch_state_t* s) {
    int i;
    memset(r, 0, sizeof *r); /* Those beyond the last cart count as down */
    s->cover = 0.0f;
    for (i = 0; i < CH_COUNT; ++i) {
        const gc_spec_t spec = ch_cart(i);
        gc_reset(&spec, &s->cart[i]);
        r->target[i] = tc_target_of(&spec, &s->cart[i], spec.tough);
    }
    r->left = CH_COUNT;
}

/* m/s that cart i may go at most, for the one ahead of it in its lane: it could stop behind it at any time */
static inline float ch_most(const ch_state_t* s, int i, float whole) {
    float most = 1e9f;
    int k;
    for (k = 0; k < CH_COUNT; ++k) {
        float gap;
        if (k == i || ch_specs[k].loop != ch_specs[i].loop || ch_gone(&s->cart[k])) continue;
        gap = fmodf(s->cart[k].along - s->cart[i].along, whole);
        if (gap < 0.0f) gap += whole;
        most = fminf(most, sqrtf(s->cart[k].speed * s->cart[k].speed + 7.0f * fmaxf(0.0f, gap - CH_GAP)));
    }
    return most < 0.5f ? 0.0f : most;
}

/*
 * Before gs_step: moves the carts on and puts the targets where they are now, as tc_step. towed: the player is behind a car
 * (gm_state_t.towed_by). Finish the step with gs_step, ch_hit and pd_update.
 */
static inline void ch_step(pd_run_t* r, ch_state_t* s, const float player[3], int towed, tc_sight_fn_t sees, void* ctx, float dt, int events[CH_COUNT]) {
    int i, k, n, seen[CH_COUNT];
    gc_spec_t spec[CH_COUNT];
    float whole;
    if (!(dt > 0.0f) || !isfinite(dt)) return;
    dt = fminf(dt, 0.25f);
    s->cover = towed ? CH_COVER : player[2] > CH_LOW ? 0.0f : fmaxf(0.0f, s->cover - dt);
    if (!r->started) return;
    for (i = 0; i < CH_COUNT; ++i) {
        const gc_cart_t* c = &s->cart[i];
        const float lamp[3] = {c->pos[0], c->pos[1], c->pos[2] + ch_specs[i].cart.height};
        spec[i] = ch_cart(i);
        seen[i] = s->cover <= 0.0f && c->mood == GC_ROLL && gc_in_range(&spec[i], c, player) && (!sees || sees(lamp, player, ctx));
    }
    whole = gc_path_length(&spec[0]); /* Both loops are as long */
    n = (int)ceilf(dt / CH_SUB - 0.01f);
    if (n < 1) n = 1;
    for (k = 0; k < n; ++k) for (i = 0; i < CH_COUNT; ++i) {
        gc_cart_t* c = &s->cart[i];
        gc_spec_t now = spec[i];
        /* Out of sight: it looks where it goes, and soon gives up */
        const float ahead[3] = {c->pos[0] - 900.0f * sinf(c->heading), c->pos[1] + 900.0f * cosf(c->heading), 0.0f};
        const float want = fminf(c->mood == GC_SIGN || c->mood == GC_GUARD ? ch_specs[i].flee : now.speed, ch_most(s, i, whole));
        now.speed = c->mood == GC_GUARD ? want / 0.6f : want; /* gc_step rolls slower on guard */
        events[i] |= gc_step(&now, c, s->cover > 0.0f ? ahead : player, seen[i], dt / (float)n);
    }
    for (i = 0; i < CH_COUNT; ++i) r->target[i] = tc_target_of(&spec[i], &s->cart[i], r->target[i].health);
}

/* A slash met one. It falls along its lane, also in a corner: never in front of the cars */
static inline void ch_hit(ch_state_t* s, const gs_hit_t* hit, const float vel[3]) {
    const gc_spec_t spec = ch_cart(hit->target);
    gc_cart_t* c = &s->cart[hit->target];
    const int stood = c->mood != GC_DOWN;
    gc_hit(&spec, c, hit->kind == GS_WEAK, hit->down, vel);
    if (stood && c->mood == GC_DOWN) {
        const float on = c->fall_way[0] * -sinf(c->heading) + c->fall_way[1] * cosf(c->heading) < 0.0f ? -1.0f : 1.0f;
        float at[3], yaw, x, y, len;
        gc_path(&spec, c->along + on * 1.3f * spec.height, at, &yaw);
        x = at[0] - c->pos[0];
        y = at[1] - c->pos[1];
        len = fmaxf(hypotf(x, y), 0.01f);
        c->fall_way[0] = x / len;
        c->fall_way[1] = y / len;
    }
}

/* The drum, for whoever is above the wagon, or the same width down to the street */
static inline pd_spot_t ch_body(int i, const gc_cart_t* c, const float body[3]) {
    pd_spot_t s = tc_spot_of(&ch_specs[i].cart, c);
    if (body[2] < s.foot[2] + s.height) s.height = body[2] - s.foot[2];
    return s;
}

/* As tc_lead_round and pd_overlap, for the whole cart */
static inline int ch_lead_round(int i, const gc_cart_t* c, const float body[3], float vel[3], float dt) {
    const pd_spot_t s = ch_body(i, c, body);
    return tc_lead(&s, c->vel, body, vel, dt);
}

static inline float ch_overlap(int i, const gc_cart_t* c, const float body[3], float dir[3]) {
    const pd_spot_t s = ch_body(i, c, body);
    return pd_overlap(&s, body, dir);
}

/* All that hooks can hold on to: the carts that stand (they hold), then the cars (they tow). out: room for CH_COUNT + CH_CARS */
static inline int ch_holds(const pd_run_t* r, const ch_state_t* s, float t, gm_vehicle_t* out) {
    int i, n = 0;
    for (i = 0; i < CH_COUNT; ++i) if (r->target[i].health > 0.0f) out[n++] = tc_hold_of(&ch_specs[i].cart, i, &s->cart[i]);
    for (i = 0; i < CH_CARS; ++i) ch_car(i, t, &out[n++]);
    return n;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_CHASE_H */
