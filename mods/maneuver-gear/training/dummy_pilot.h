// SPDX-License-Identifier: MIT
/*
 * dummy_pilot.h - For the tests: a scripted player that flies a round of practice_dummies.h, practice_carts.h or practice_walkers.h.
 * It hooks like the players of ../core/flight.h, goes round behind the next drum, lines up, and slashes as it passes.
 */
#ifndef DUMMY_PILOT_H
#define DUMMY_PILOT_H

#include "../core/flight.h"
#include "practice_carts.h"
#include "practice_dummies.h"
#include "practice_walkers.h"

typedef struct dp_world { const fl_world_t* town; const pd_run_t* run; } dp_world_t;

static int dp_ray(const float o[3], const float d[3], float max_dist, mg_ray_hit_t* out, void* ctx) {
    const dp_world_t* w = (const dp_world_t*)ctx;
    int i, k, found = fl_ray(o, d, max_dist, out, (void*)w->town);
    float best = found ? out->distance_m : max_dist, n[3];
    for (i = 0; i < PD_COUNT; ++i) {
        float t;
        if (w->run->target[i].health <= 0.0f) continue;
        t = pd_ray(&pd_spots[i], o, d, best, n);
        if (t < 0.0f || t >= best) continue;
        best = t;
        found = 1;
        memset(out, 0, sizeof *out);
        for (k = 0; k < 3; ++k) { out->point[k] = o[k] + d[k] * t; out->normal[k] = n[k]; }
        out->distance_m = t;
    }
    return found;
}

static int dp_sees(const float from[3], const float to[3], void* ctx) {
    float d[3], len;
    mg_ray_hit_t hit;
    int k;
    for (k = 0; k < 3; ++k) d[k] = to[k] - from[k];
    len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 0.1f) return 1;
    for (k = 0; k < 3; ++k) d[k] /= len;
    return !fl_ray(from, d, len, &hit, ctx);
}

/* How it uses its hooks on the machines themselves. DP_NEVER: not at all, the player of the first tables */
typedef enum dp_grab { DP_NEVER, DP_GOOD, DP_SIMPLE } dp_grab_t; /* Good: only from behind or beside one. Simple: straight at it from anywhere */

typedef struct dp_pilot { fl_pilot_t fly; int target, lined; float yaw, pitch, wait, on_it, aside; dp_grab_t grab; float holds, rests; } dp_pilot_t;

/* Presses buttons for this frame. Returns whether to slash. */
static int dp_steer(dp_pilot_t* b, const mg_params_t* p, const mg_state_t* s, const pd_run_t* run, float dt, mg_input_t* in, tc_sight_fn_t sees, void* ctx) {
    const gs_target_t* t;
    float body[3], from[3], goal[3], d, ahead, across, yaw, pitch, flat, speed = fmaxf(s->speed, 1.0f), nearing;
    int i, slash = 0;
    for (i = 0; i < 3; ++i) body[i] = s->pos[i] + (i == 2 ? MG_BODY_HEIGHT : 0.0f);
    if (b->target < 0 || run->target[b->target].health <= 0.0f || b->on_it > 25.0f) { /* The nearest that stands. Stuck: another */
        float best = 1e9f;
        const int was = b->target;
        for (i = 0; i < PD_COUNT; ++i) {
            const float gap = hypotf(run->target[i].weak[0] - body[0], run->target[i].weak[1] - body[1]) + (i == was ? 400.0f : 0.0f);
            if (run->target[i].health > 0.0f && gap < best) { best = gap; b->target = i; }
        }
        b->on_it = 0.0f;
        b->lined = 0;
    }
    b->on_it += dt;
    b->wait = fmaxf(0.0f, b->wait - dt);
    t = &run->target[b->target];
    for (i = 0; i < 3; ++i) from[i] = body[i] - t->weak[i];
    ahead = from[0] * t->out[0] + from[1] * t->out[1];           /* How far behind the drum */
    across = from[0] * -t->out[1] + from[1] * t->out[0];         /* And to which side */
    d = sqrtf(from[0] * from[0] + from[1] * from[1] + from[2] * from[2]);
    nearing = -(from[0] * s->vel[0] + from[1] * s->vel[1] + from[2] * s->vel[2]) / (fmaxf(d, 0.1f) * speed); /* 1 = straight at it */
    if (!b->lined && ahead > 14.0f && fabsf(across) < 1.2f * ahead && d < 95.0f) b->lined = 1;
    if (b->lined && (ahead < 0.0f || fabsf(across) > 3.0f * fmaxf(ahead, 4.0f))) { /* Past it: round again */
        b->lined = 0;
        b->aside = across > 0.0f ? 1.0f : -1.0f;
    }
    if (!b->lined && ahead < 0.0f && (b->aside == 0.0f || fabsf(across) > 12.0f)) b->aside = across > 0.0f ? 1.0f : -1.0f;
    if (b->lined) {
        for (i = 0; i < 3; ++i) goal[i] = t->weak[i] + t->out[i] * 1.5f;
    } else { /* Beside it first, then to the place behind it */
        const float out = ahead > -4.0f ? 34.0f : 6.0f, off = ahead > -4.0f ? 6.0f : 15.0f;
        goal[0] = t->weak[0] + t->out[0] * out - t->out[1] * off * b->aside;
        goal[1] = t->weak[1] + t->out[1] * out + t->out[0] * off * b->aside;
        goal[2] = t->weak[2] + 6.0f;
    }
    yaw = atan2f(-(goal[0] - body[0]), goal[1] - body[1]);
    flat = hypotf(goal[0] - body[0], goal[1] - body[1]);
    /* Aims off against its own drift, and over the target against the fall */
    if (b->lined) yaw += fminf(1.0f, fmaxf(-1.0f, 0.8f * fl_wrap(yaw - atan2f(-s->vel[0], s->vel[1]))));
    pitch = atan2f(goal[2] - body[2] + 0.5f * p->gravity * (flat / speed) * (flat / speed) * 0.6f, fmaxf(flat, 2.0f));
    fl_steer(&b->fly, p, s, dt, in);
    b->rests = fmaxf(0.0f, b->rests - dt);
    if (b->grab != DP_NEVER) { /* Looks at the machine, fires one hook, reels, and lets go once past it */
        const float mid[3] = { t->a[0], t->a[1], 0.5f * (t->a[2] + t->b[2]) }, x = body[0] - mid[0], y = body[1] - mid[1], off = sqrtf(x * x + y * y + (body[2] - mid[2]) * (body[2] - mid[2]));
        const float behind = (x * t->out[0] + y * t->out[1]) / fmaxf(hypotf(x, y), 0.1f), comes = -(x * s->vel[0] + y * s->vel[1]) / (fmaxf(off, 0.1f) * speed);
        const int can = b->rests <= 0.0f && off < 55.0f && off > 12.0f && (b->grab == DP_SIMPLE || behind > 0.1f) && sees(mid, body, ctx);
        if (b->holds > 0.0f ? b->holds < 4.0f && (comes > -0.2f || off > 25.0f) : can) {
            const float up = atan2f(mid[2] - body[2], fmaxf(hypotf(x, y), 2.0f)), at = atan2f(x, -y);
            b->holds += dt;
            b->yaw = fl_wrap(b->yaw + fl_wrap(at - b->yaw) * fminf(1.0f, 8.0f * dt));
            b->pitch += (up - b->pitch) * fminf(1.0f, 7.0f * dt);
            in->cam_yaw_rad = b->yaw;
            in->cam_pitch_rad = b->pitch;
            in->auto_hooks = 0;
            in->hook_held[1] = 0;
            in->hook_held[0] = b->holds > FL_REACTION && fabsf(fl_wrap(at - b->yaw)) < 0.25f ? 1 : s->hook[0].wants;
            in->reel_held = 1;
            in->gas_held = in->jump_pressed = 0;
            in->wish_forward = 1.0f;
            if (b->wait <= 0.0f && (b->grab == DP_SIMPLE ? comes > 0.0f : ahead > 0.3f * d) && d - 4.0f < speed * 0.14f) {
                b->wait = 0.5f;
                return 1;
            }
            return 0;
        }
        if (b->holds > 0.0f) { b->holds = 0.0f; b->rests = 0.8f; in->hook_held[0] = in->hook_held[1] = 0; }
    }
    b->yaw = fl_wrap(b->yaw + fl_wrap(yaw - b->yaw) * fminf(1.0f, 8.0f * dt)); /* A hand on a mouse, not a machine */
    b->pitch += (fminf(1.0f, fmaxf(-0.9f, pitch)) - b->pitch) * fminf(1.0f, 7.0f * dt);
    in->cam_yaw_rad = b->yaw;
    if (!in->auto_hooks || b->lined) in->cam_pitch_rad = b->pitch;
    else in->cam_pitch_rad = body[2] < goal[2] - 4.0f ? 0.5f : body[2] > goal[2] + 25.0f ? -0.5f : 0.0f;
    if (b->lined && d < 45.0f && nearing > 0.75f && body[2] > t->weak[2] - 6.0f) { /* The last stretch on its own speed */
        in->hook_held[0] = in->hook_held[1] = 0;
        in->auto_hooks = 0;
        in->gas_held = s->gas > 0.1f;
    }
    if (b->lined && b->wait <= 0.0f && nearing > 0.3f && d - 4.0f < speed * 0.14f) {
        slash = 1;
        b->wait = 0.5f;
    }
    return slash;
}

/* standing: a bit for each that still does. lost: the most speed a machine took in one step, m/s. Walkers only: deep: m inside one; stuck: s without moving on while
   touching one; knees: blows at knees */
typedef struct dp_result { float time, damage_speed, lost, deep, stuck; int down, hits, bounces, slashes, falls, standing, knees; } dp_result_t;

typedef enum dp_kind { DP_STANDING, DP_CARTS, DP_WALKERS } dp_kind_t;

static inline dp_result_t dp_round(const fl_world_t* town, int kind, mg_preset_id_t preset, int automatic, dp_grab_t grab, int seek, float fps, float most, unsigned seed) {
    dp_result_t r;
    dp_pilot_t b;
    dp_world_t w;
    pd_run_t run;
    mg_params_t p;
    mg_state_t s;
    mg_input_t in;
    gs_params_t gp;
    gs_state_t gs;
    gm_params_t moves;
    gm_state_t extra;
    gm_vehicle_t hold[TW_HOLDS];
    gc_cart_t cart[TC_COUNT];
    gw_walker_t walker[TW_COUNT];
    const int carts = kind == DP_CARTS, walkers = kind == DP_WALKERS;
    float still = 0.0f;
    int i, slash = 0, said[PD_COUNT] = { 0 };
    const float dt = 1.0f / fps;
    memset(&r, 0, sizeof r);
    memset(&b, 0, sizeof b);
    memset(&in, 0, sizeof in);
    mg_params_defaults(preset, &p);
    mg_state_init(&s);
    gs_params_default(&gp);
    gp.full_speed = fminf(28.0f, 0.62f * p.top_speed);
    gs_reset(&gs);
    if (walkers) tw_restart(&run, walker);
    else if (carts) tc_restart(&run, cart);
    else pd_restart(&run);
    b.target = -1;
    b.grab = grab;
    memset(&moves, 0, sizeof moves); /* Nothing of the extra moves but the hooks in machines */
    moves.tow_on = 1;
    moves.seek_on = seek;
    gm_state_init(&extra);
    b.fly.style = automatic ? FL_AUTO_GAS : FL_GOOD;
    s.pos[0] = PT_START_X + 0.5f * (float)(seed % 9u) - 2.0f;
    s.pos[1] = PT_START_Y + 4.0f + 0.7f * (float)(seed % 5u);
    s.pos[2] = PT_START_Z + 0.05f;
    w.town = town;
    w.run = &run;
    in.raycast = kind ? fl_ray : dp_ray;
    in.raycast_ctx = kind ? (void*)town : (void*)&w;
    in.on_ground = -1;
    in.dt_sec = dt;
    while (run.time < most && !run.done) {
        gs_hit_t hit[8];
        float body[3], dir[3];
        int n, gas = in.gas_held;
        const int was[2] = { in.hook_held[0], in.hook_held[1] };
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        slash = dp_steer(&b, &p, &s, &run, dt, &in, dp_sees, (void*)town);
        in.gas_pressed = in.gas_held && !gas;
        if (grab == DP_NEVER) {
            mg_step(&p, &in, &s, &s);
        } else {
            gm_traffic_t list = { hold, 0 };
            for (i = 0; i < TW_COUNT && walkers; ++i) if (run.target[i].health > 0.0f) list.count += tw_holds(i, &walker[i], &hold[list.count]);
            for (i = 0; i < PD_COUNT && !walkers && (carts || seek); ++i) if (run.target[i].health > 0.0f) hold[list.count++] = carts ? tc_hold(i, &cart[i]) : tc_hold_still(i);
            in.hook_pressed[0] = in.hook_held[0] && !was[0];
            in.hook_pressed[1] = in.hook_held[1] && !was[1];
            gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
        }
        for (i = 0; i < 3; ++i) body[i] = s.pos[i] + (i == 2 ? MG_BODY_HEIGHT : 0.0f);
        for (i = 0; i < PD_COUNT; ++i) {
            float over, had;
            pd_spot_t spot;
            int k;
            if (run.target[i].health <= 0.0f) continue;
            had = sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]);
            if (walkers) {
                const int met = gw_lead_round(&tw_specs[i], &walker[i], body, s.vel, dt);
                r.lost = fmaxf(r.lost, had - sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]));
                over = gw_overlap(&tw_specs[i], &walker[i], body, dir);
                r.deep = fmaxf(r.deep, over);
                if (over > 0.0f) for (k = 0; k < 3; ++k) { const float by = dir[k] * fminf(over, 12.0f * dt); s.pos[k] += by; body[k] += by; } /* As the host does */
                still = met && s.speed < 1.0f ? still + dt : over > 0.0f ? still : 0.0f;
                r.stuck = fmaxf(r.stuck, still);
                continue;
            }
            spot = carts ? tc_spot(i, &cart[i]) : pd_spots[i];
            if (carts) tc_lead_round(i, &cart[i], body, s.vel, dt);
            else if (seek) tc_lead(&spot, (const float[3]){ 0.0f, 0.0f, 0.0f }, body, s.vel, dt);
            else pd_lead_round(&spot, body, s.vel, dt);
            r.lost = fmaxf(r.lost, had - sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]));
            over = pd_overlap(&spot, body, dir);
            for (k = 0; k < 3 && over > 0.0f; ++k) { s.pos[k] += dir[k] * over; body[k] += dir[k] * over; }
        }
        if (carts) tc_step(&run, cart, body, dp_sees, (void*)town, dt, said);
        if (walkers) {
            gw_spot_t what[8];
            tw_step(&run, walker, body, dp_sees, (void*)town, dt, said);
            n = tw_slash(&gp, &gs, slash, body, s.vel, &run, walker, dt, hit, what, 8);
            for (i = 0; i < n; ++i) r.knees += what[i] == GW_KNEE;
        } else n = gs_step(&gp, &gs, slash, body, s.vel, run.target, PD_COUNT, dt, hit, 8);
        for (i = 0; i < n; ++i) {
            if (carts) tc_hit(cart, &hit[i], s.vel);
            if (hit[i].kind == GS_WEAK) { ++r.hits; r.damage_speed += hit[i].speed; }
            else ++r.bounces;
        }
        if (s.pos[2] < -25.0f) { /* Over the edge of the town: back to the start, the clock goes on */
            mg_state_init(&s);
            gs_reset(&gs);
            s.pos[0] = PT_START_X;
            s.pos[1] = PT_START_Y + 4.0f;
            s.pos[2] = PT_START_Z + 0.05f;
            ++r.falls;
        }
        pd_update(&run, hypotf(s.pos[0] - PT_START_X, s.pos[1] - PT_START_Y) > 12.0f || s.speed > 4.0f, dt);
    }
    r.time = run.time;
    r.down = (walkers ? (int)TW_COUNT : carts ? (int)TC_COUNT : (int)PD_COUNT) - run.left;
    r.slashes = gs.count;
    for (i = 0; i < PD_COUNT; ++i) r.standing |= (run.target[i].health > 0.0f) << i;
    if (r.hits) r.damage_speed /= (float)r.hits;
    return r;
}

#endif /* DUMMY_PILOT_H */
