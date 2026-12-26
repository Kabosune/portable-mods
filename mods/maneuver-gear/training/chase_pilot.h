// SPDX-License-Identifier: MIT
/*
 * chase_pilot.h - For the tests: a scripted player for the round of practice_chase.h that rides. It flies to a car behind the next
 * cart, hooks it, swings over to the side of the cart, lets go with a jump and slashes as it passes. CP_FLY is the player of
 * dummy_pilot.h, who only flies.
 */
#ifndef CHASE_PILOT_H
#define CHASE_PILOT_H

#include "dummy_pilot.h"
#include "practice_chase.h"

typedef enum cp_style { CP_FLY, CP_RIDE } cp_style_t;

typedef struct cp_pilot { dp_pilot_t dp; fl_pilot_t fly; int target, car, leaves; float yaw, pitch, wait, on_it, react, towed; } cp_pilot_t;

typedef struct cp_result { float time, speed, lost; int down, hits, bounces, tows, sling, slashes, falls; } cp_result_t;

static inline float cp_toward(float* now, float want, float rate, float dt) { return *now = fl_wrap(*now + fl_wrap(want - *now) * fminf(1.0f, rate * dt)); }

/* list: carts and cars as given to gm_step. jump: let go of the car. Returns whether to slash */
static int cp_steer(cp_pilot_t* b, const mg_params_t* p, const mg_state_t* s, const gm_state_t* extra, const pd_run_t* run, const ch_state_t* carts, const gm_traffic_t* list, float dt, mg_input_t* in, tc_sight_fn_t sees, void* ctx) {
    const float body[3] = { s->pos[0], s->pos[1], s->pos[2] + MG_BODY_HEIGHT };
    const gm_vehicle_t* car = NULL;
    const gs_target_t* t;
    float d[3], dist, ahead[2], along, beside, rel = 0.0f, best;
    int i, k;
    b->wait = fmaxf(0.0f, b->wait - dt);
    b->on_it += dt;
    if (b->target < 0 || run->target[b->target].health <= 0.0f || (b->on_it > 30.0f && !extra->towed_by)) {
        const int was = b->target;
        for (best = 1e9f, i = 0; i < CH_COUNT; ++i) {
            const float gap = hypotf(run->target[i].weak[0] - body[0], run->target[i].weak[1] - body[1]) + (i == was ? 300.0f : 0.0f);
            if (run->target[i].health > 0.0f && gap < best) { best = gap; b->target = i; }
        }
        b->on_it = 0.0f;
        b->car = 0;
    }
    if (b->target < 0) return 0;
    t = &run->target[b->target];
    {
        const gc_cart_t* c = &carts->cart[b->target];
        ahead[0] = -sinf(c->heading);
        ahead[1] = cosf(c->heading);
    }
    for (k = 0; k < 3; ++k) { d[k] = t->weak[k] - body[k]; rel += (s->vel[k] - t->vel[k]) * (s->vel[k] - t->vel[k]); }
    dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    rel = sqrtf(rel);
    along = d[0] * ahead[0] + d[1] * ahead[1];
    beside = d[0] * ahead[1] - d[1] * ahead[0]; /* > 0: the plate is to the right of the way */

    if (extra->towed_by || b->leaves) { /* Behind a car */
        const float soon = along / fmaxf(rel, 4.0f);
        b->towed += dt;
        in->auto_hooks = in->gas_held = in->reel_held = in->jump_pressed = 0;
        in->hook_held[1] = 0;
        in->hook_held[0] = !b->leaves;
        cp_toward(&b->yaw, along > 0.0f && dist < 60.0f ? atan2f(-d[0], d[1]) : atan2f(-s->vel[0], s->vel[1]), 8.0f, dt);
        b->pitch += (-0.05f - b->pitch) * fminf(1.0f, 7.0f * dt);
        in->cam_yaw_rad = b->yaw;
        in->cam_pitch_rad = b->pitch;
        in->wish_forward = 1.0f;
        in->wish_right = along > -2.0f && along < 30.0f && fabsf(beside) > 1.0f ? (beside > 0.0f ? 1.0f : -1.0f) : 0.0f;
        if (!b->leaves && along > 1.0f && soon < 0.75f && dist < 16.0f) { in->jump_pressed = 1; b->leaves = 1; b->towed = 0.0f; }
        if (b->leaves) {
            const int over = along < -3.0f || b->towed > 1.6f;
            if (over) { b->leaves = 0; b->car = 0; b->towed = 0.0f; b->react = 0.0f; }
        } else if (b->towed > 25.0f || along < -8.0f || (b->towed > 1.5f && (along > 90.0f || fabsf(beside) > 25.0f))) { /* Past it, on the wrong street, or it takes too long */
            b->towed = 0.0f;
            b->car = 0;
            in->hook_held[0] = 0;
        }
        if (b->wait <= 0.0f && dist < 5.2f && b->leaves) { b->wait = 0.5f; return 1; }
        return 0;
    }
    b->towed = 0.0f;
    for (i = 0; i < list->count; ++i) if (list->vehicle[i].id == b->car && b->car) car = &list->vehicle[i];
    if (car) { /* Still behind it? */
        const float x = t->weak[0] - car->pos[0], y = t->weak[1] - car->pos[1], gap = x * ahead[0] + y * ahead[1];
        if (gap < 12.0f || gap > 110.0f) car = NULL;
    }
    if (!car) {
        for (best = 1e9f, i = 0; i < list->count; ++i) {
            const gm_vehicle_t* v = &list->vehicle[i];
            const float x = t->weak[0] - v->pos[0], y = t->weak[1] - v->pos[1], gap = x * ahead[0] + y * ahead[1], off = fabsf(x * ahead[1] - y * ahead[0]);
            const float score = fabsf(gap - 45.0f) + 0.3f * hypotf(v->pos[0] - body[0], v->pos[1] - body[1]);
            if (v->hold || gap < 20.0f || gap > 90.0f || off > 9.0f || score >= best) continue;
            best = score;
            car = v;
        }
        b->car = car ? car->id : 0;
        b->react = 0.0f;
    }
    {
        float goal[3], to[3], middle[3], off, yaw, up;
        const int near_ = car && hypotf(car->pos[0] - body[0], car->pos[1] - body[1]) < 45.0f;
        for (k = 0; k < 3; ++k) goal[k] = car ? car->pos[k] + (k == 2 ? car->half[2] : 1.0f * car->vel[k]) : t->weak[k] - (k < 2 ? 30.0f * ahead[k] : 0.0f);
        fl_steer(&b->fly, p, s, dt, in);
        in->wish_right = 0.0f;
        if (near_) { /* Lets go, falls toward the street, looks at the car and hooks it */
            for (k = 0; k < 3; ++k) to[k] = car->pos[k] + (k == 2 ? car->half[2] : 0.0f) - body[k];
            off = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
            yaw = atan2f(-to[0], to[1]);
            up = atan2f(to[2], fmaxf(hypotf(to[0], to[1]), 0.5f));
            for (k = 0; k < 3; ++k) middle[k] = body[k] + to[k];
            cp_toward(&b->yaw, yaw, 9.0f, dt);
            b->pitch += (up - b->pitch) * fminf(1.0f, 9.0f * dt);
            in->hook_held[0] = in->hook_held[1] = in->gas_held = in->reel_held = in->jump_pressed = 0;
            b->react += dt;
            if (extra->aim_vehicle == car->id && off < 45.0f && b->react > FL_REACTION && sees(body, middle, ctx)) in->hook_held[0] = 1;
            if (s->hook[0].wants && (extra->vehicle[0] || s->hook[0].phase == MG_HOOK_FLYING)) in->hook_held[0] = 1;
            if (b->react > 2.5f) { b->react = -1.0f; b->car = 0; }
        } else {
            yaw = atan2f(-(goal[0] - body[0]), goal[1] - body[1]);
            cp_toward(&b->yaw, yaw, 8.0f, dt);
            up = body[2] < 14.0f ? 0.3f : body[2] > 40.0f ? -0.35f : 0.0f;
            b->pitch += (up - b->pitch) * fminf(1.0f, 7.0f * dt);
        }
        in->cam_yaw_rad = b->yaw;
        in->cam_pitch_rad = b->pitch;
        in->wish_forward = 1.0f;
    }
    return 0;
}

#ifndef FL_PILOT_ONLY /* The sandbox has its own world */
/* Cars are solid, as in the sandbox: they shove the player aside */
static inline float cp_shove(const gm_vehicle_t* v, const float pos[3], float vel[3], float out[3], float dt) {
    const float c = cosf(v->yaw), s = sinf(v->yaw), dx = pos[0] - v->pos[0], dy = pos[1] - v->pos[1], z = pos[2] - v->pos[2];
    const float x = dx * c + dy * s, y = -dx * s + dy * c, in_x = v->half[0] + 0.35f - fabsf(x), in_y = v->half[1] + 0.35f - fabsf(y);
    float way[2], into;
    if (in_x <= 0.0f || in_y <= 0.0f || z > 2.0f * v->half[2] || z < -1.8f) return 0.0f;
    if (z > 2.0f * v->half[2] - 0.5f && vel[2] <= 0.0f) { vel[2] = 5.0f; return 0.0f; }
    if (in_x < in_y) { const float k = x < 0.0f ? -1.0f : 1.0f; way[0] = c * k; way[1] = s * k; }
    else { const float k = y < 0.0f ? -1.0f : 1.0f; way[0] = -s * k; way[1] = c * k; }
    into = (v->vel[0] - vel[0]) * way[0] + (v->vel[1] - vel[1]) * way[1];
    if (into > 0.0f) { vel[0] += way[0] * into; vel[1] += way[1] * into; }
    into = fminf(fminf(in_x, in_y), 8.0f * dt);
    out[0] += way[0] * into;
    out[1] += way[1] * into;
    return fminf(in_x, in_y);
}

static inline cp_result_t cp_round(const fl_world_t* town, cp_style_t style, mg_preset_id_t preset, int automatic, float fps, float most, unsigned seed) {
    cp_result_t r;
    cp_pilot_t b;
    pd_run_t run;
    ch_state_t carts;
    mg_params_t p;
    mg_state_t s;
    mg_input_t in;
    gs_params_t gp;
    gs_state_t gs;
    gm_params_t moves;
    gm_state_t extra;
    gm_vehicle_t hold[CH_COUNT + CH_CARS];
    const float dt = 1.0f / fps;
    float clock = 0.37f * (float)seed, since_tow = 9.0f;
    int i, k, said[CH_COUNT] = { 0 };
    memset(&r, 0, sizeof r);
    memset(&b, 0, sizeof b);
    memset(&in, 0, sizeof in);
    mg_params_defaults(preset, &p);
    mg_state_init(&s);
    gs_params_default(&gp);
    gp.full_speed = fminf(28.0f, 0.62f * p.top_speed);
    gs_reset(&gs);
    ch_restart(&run, &carts);
    b.target = b.dp.target = -1;
    b.fly.style = FL_GOOD;
    b.dp.fly.style = automatic ? FL_AUTO_GAS : FL_GOOD;
    memset(&moves, 0, sizeof moves); /* Nothing of the extra moves but the tow and, for a jump off it, the rush */
    if (style == CP_RIDE) gm_params_defaults(&moves);
    moves.tap_on = moves.edge_on = moves.kick_on = moves.seek_on = 0;
    moves.tow_on = 1;
    gm_state_init(&extra);
    s.pos[0] = PT_START_X + 0.5f * (float)(seed % 9u) - 2.0f;
    s.pos[1] = PT_START_Y + 4.0f + 0.7f * (float)(seed % 5u);
    s.pos[2] = PT_START_Z + 0.05f;
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)town;
    in.on_ground = -1;
    in.dt_sec = dt;
    while (run.time < most && !run.done) {
        gm_traffic_t list = { hold, 0 };
        gs_hit_t hit[8];
        float body[3], dir[3];
        const int gas = in.gas_held, was[2] = { in.hook_held[0], in.hook_held[1] };
        int slash, n;
        list.count = ch_holds(&run, &carts, clock, hold);
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        slash = style == CP_RIDE ? cp_steer(&b, &p, &s, &extra, &run, &carts, &list, dt, &in, dp_sees, (void*)town)
                                 : dp_steer(&b.dp, &p, &s, &run, dt, &in, dp_sees, (void*)town);
        in.gas_pressed = in.gas_held && !gas;
        for (k = 0; k < 2; ++k) in.hook_pressed[k] = in.hook_held[k] && !was[k];
        if (style == CP_FLY) list.count = 0; /* Looks past the vehicles */
        gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
        list.count = ch_holds(&run, &carts, clock, hold);
        r.tows += (extra.events & GM_EVENT_TOW) != 0;
        since_tow = extra.towed_by ? 0.0f : since_tow + dt;
        for (k = 0; k < 3; ++k) body[k] = s.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        for (i = 0; i < CH_COUNT; ++i) {
            const float had = sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]);
            float over;
            if (run.target[i].health <= 0.0f) continue;
            ch_lead_round(i, &carts.cart[i], body, s.vel, dt);
            r.lost = fmaxf(r.lost, had - sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]));
            over = ch_overlap(i, &carts.cart[i], body, dir);
            for (k = 0; k < 3 && over > 0.0f; ++k) s.pos[k] += dir[k] * fminf(over, 12.0f * dt);
        }
        for (i = 0; i < list.count; ++i) if (!hold[i].hold) cp_shove(&hold[i], s.pos, s.vel, s.pos, dt);
        for (k = 0; k < 3; ++k) body[k] = s.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        clock += dt;
        ch_step(&run, &carts, body, extra.towed_by, dp_sees, (void*)town, dt, said);
        n = gs_step(&gp, &gs, slash, body, s.vel, run.target, PD_COUNT, dt, hit, 8);
        for (i = 0; i < n; ++i) {
            ch_hit(&carts, &hit[i], s.vel);
            if (hit[i].kind == GS_WEAK) { ++r.hits; r.speed += hit[i].speed; r.sling += since_tow < CH_COVER; }
            else ++r.bounces;
        }
        if (s.pos[2] < -25.0f) {
            mg_state_init(&s);
            gm_state_init(&extra);
            gs_reset(&gs);
            s.pos[0] = PT_START_X;
            s.pos[1] = PT_START_Y + 4.0f;
            s.pos[2] = PT_START_Z + 0.05f;
            ++r.falls;
        }
        pd_update(&run, hypotf(s.pos[0] - PT_START_X, s.pos[1] - PT_START_Y) > 12.0f || s.speed > 4.0f, dt);
    }
    r.time = run.time;
    r.down = CH_COUNT - run.left;
    r.slashes = gs.count;
    if (r.hits) r.speed /= (float)r.hits;
    return r;
}

#endif /* FL_PILOT_ONLY */

#endif /* CHASE_PILOT_H */
