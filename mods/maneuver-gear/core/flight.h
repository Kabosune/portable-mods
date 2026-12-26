// SPDX-License-Identifier: MIT
/*
 * flight.h - For the tests: a world of boxes, and scripted players that fly through it.
 */
#ifndef MG_FLIGHT_H
#define MG_FLIGHT_H

#include "maneuver_gear.h"
#include "practice_town.h"

#include <math.h>
#include <string.h>

typedef struct fl_world { pt_box_t box[PT_MAX_BOXES]; int count; } fl_world_t;

static int fl_ray(const float o[3], const float d[3], float max_dist, mg_ray_hit_t* out, void* ctx) {
    const fl_world_t* w = (const fl_world_t*)ctx;
    float best = max_dist;
    int i, k, found = 0;
    for (i = 0; i < w->count; ++i) {
        const pt_box_t* b = &w->box[i];
        float t0 = -1e9f, t1 = 1e9f;
        int axis = 0, miss = 0;
        for (k = 0; k < 3 && !miss; ++k) {
            const float lo = b->center[k] - b->half[k] - o[k], hi = b->center[k] + b->half[k] - o[k];
            float a, c;
            if (fabsf(d[k]) < 1e-8f) {
                miss = lo > 0.0f || hi < 0.0f;
                continue;
            }
            a = (d[k] > 0.0f ? lo : hi) / d[k];
            c = (d[k] > 0.0f ? hi : lo) / d[k];
            if (a > t0) { t0 = a; axis = k; }
            t1 = fminf(t1, c);
            miss = t0 > t1;
        }
        if (miss || t0 < 0.0f || t0 >= best) continue;
        best = t0;
        found = 1;
        memset(out, 0, sizeof(*out));
        for (k = 0; k < 3; ++k) out->point[k] = o[k] + d[k] * t0;
        out->normal[axis] = d[axis] > 0.0f ? -1.0f : 1.0f;
        out->distance_m = t0;
    }
    return found;
}

static inline int fl_inside(const fl_world_t* w, const float p[3]) { /* The body point is in something solid */
    int i, k;
    for (i = 0; i < w->count; ++i) {
        int in = 1;
        for (k = 0; k < 3; ++k) in &= fabsf(p[k] - w->box[i].center[k]) < w->box[i].half[k] - 0.02f;
        if (in) return 1;
    }
    return 0;
}

typedef enum fl_style {
    FL_BOTH,      /* Holds both hooks, the reel and forward: the laziest player */
    FL_ALTERNATE, /* Left, right, left..., lets go while climbing */
    FL_ONE,       /* Only the left hook */
    FL_GAS,       /* Both hooks and a puff of gas between them */
    FL_SWING,     /* Hooks without the reel: height and timing only */
    FL_AGAIN,     /* Holds both and the reel, and presses again a moment after a cable has ended */
    FL_GOOD,      /* Plays well: one side after the other, lets go while climbing, gas between the cables */
    FL_HAUL,      /* Rides every pull in to the hook, lets go, and flies until it falls */
    FL_AUTO,      /* Automatic hooks: only steers, and jumps off the ground */
    FL_AUTO_GAS,  /* The same with gas between the cables */
    FL_STYLES
} fl_style_t;

#define FL_REACTION 0.2f /* s until a player presses again */

typedef struct fl_pilot { fl_style_t style; int side; float timer, gas, pitch, steer; } fl_pilot_t; /* pitch: where automatic flight looks. steer: hook_steer */

static float fl_wrap(float a) { return atan2f(sinf(a), cosf(a)); }

/* Looks along a round course through the town and presses buttons. */
static void fl_steer(fl_pilot_t* b, const mg_params_t* p, const mg_state_t* s, float dt, mg_input_t* in) {
    static const float course[8][2] = {{0, 200}, {-90, 270}, {-196, 180}, {-196, -160}, {-90, -270}, {90, -270}, {190, -120}, {60, 0}};
    float dx, dy, yaw;
    int k;
    const int hangs = s->hook[b->side].phase == MG_HOOK_ATTACHED && s->hook[b->side].time > 1.0f && s->speed < 7.0f; /* Nobody waits there */
    const int nothing = s->hook[b->side].missed && b->timer > 1.0f && s->speed < 12.0f; /* Or keeps trying the side that finds nothing */
    const float climb = atan2f(s->vel[2], hypotf(s->vel[0], s->vel[1]));
    b->timer += dt;
    dx = course[(int)b->gas % 8][0] - s->pos[0];
    dy = course[(int)b->gas % 8][1] - s->pos[1];
    if (hypotf(dx, dy) < 45.0f) b->gas = floorf(b->gas) + 1.0f; /* gas doubles as the waypoint counter */
    yaw = atan2f(-dx, dy);
    in->cam_yaw_rad += fl_wrap(yaw - in->cam_yaw_rad) * fminf(1.0f, 4.0f * dt);
    in->cam_pitch_rad = s->pos[2] < 18.0f ? 0.25f : (s->pos[2] > 70.0f ? -0.2f : 0.05f);
    in->wish_forward = 1.0f;
    in->hook_steer = b->steer;
    in->reel_held = b->style != FL_SWING;
    in->gas_held = in->gas_pressed = 0;
    in->hook_held[0] = in->hook_held[1] = 0;
    in->jump_pressed = s->on_ground;
    in->auto_hooks = b->style >= FL_AUTO;
    if (in->auto_hooks) {
        in->auto_look = MG_AUTO_LOOK;
        in->cam_pitch_rad = b->pitch;
        in->jump_pressed = s->on_ground && s->phase == MG_GROUND;
        in->reel_held = 0;
        in->gas_held = b->style == FL_AUTO_GAS && s->gas > 1.0f && !s->on_ground && s->hook[0].phase == MG_HOOK_READY && s->hook[1].phase == MG_HOOK_READY;
        return;
    }
    switch (b->style) {
    case FL_BOTH:
    case FL_GAS:
        in->hook_held[0] = in->hook_held[1] = 1;
        if (b->style == FL_GAS) in->gas_held = s->hook[0].phase != MG_HOOK_ATTACHED && s->hook[1].phase != MG_HOOK_ATTACHED;
        break;
    case FL_AGAIN:
        for (k = 0; k < 2; ++k) in->hook_held[k] = s->hook[k].wants || !s->hook[k].was_held;
        for (k = 0; k < 2; ++k) in->hook_held[k] &= s->hook[k].wants || s->hook[k].time > FL_REACTION;
        break;
    case FL_GOOD: {
        const mg_hook_t* h = &s->hook[b->side];
        if (h->was_held && (!h->wants || hangs || nothing || (h->phase == MG_HOOK_ATTACHED && h->time > 0.35f && climb > 0.45f && s->speed > 0.4f * p->top_speed))) {
            b->side = !b->side;
            b->timer = 0.0f;
        }
        in->hook_held[b->side] = b->timer > (climb > 0.0f ? FL_REACTION : 0.5f * FL_REACTION) || s->hook[b->side].wants;
        in->gas_held = s->hook[0].phase != MG_HOOK_ATTACHED && s->hook[1].phase != MG_HOOK_ATTACHED && s->gas > 0.3f;
        break;
    }
    case FL_HAUL: {
        const mg_hook_t* h = &s->hook[b->side];
        const float d = sqrtf((h->anchor[0] - s->pos[0]) * (h->anchor[0] - s->pos[0]) + (h->anchor[1] - s->pos[1]) * (h->anchor[1] - s->pos[1]) + (h->anchor[2] - s->pos[2]) * (h->anchor[2] - s->pos[2]));
        if (h->was_held && (!h->wants || hangs || nothing || (h->phase == MG_HOOK_ATTACHED && h->time > 0.25f && d < fmaxf(9.0f, 0.35f * s->speed)))) {
            b->side = !b->side;
            b->timer = 0.0f;
        }
        in->hook_held[b->side] = s->hook[b->side].wants || (b->timer > FL_REACTION && (b->timer > 0.7f || s->vel[2] < -5.0f || s->pos[2] < 12.0f || s->speed < 0.5f * p->top_speed));
        break;
    }
    case FL_ONE:
        in->hook_held[0] = 1;
        break;
    case FL_SWING:
        in->hook_held[0] = in->hook_held[1] = !(climb > 0.5f && b->timer > 0.8f);
        if (!in->hook_held[0] && b->timer > 1.1f) b->timer = 0.0f;
        break;
    default:
        if ((b->timer > 0.45f && climb > 0.3f) || b->timer > 1.4f) {
            b->side = !b->side;
            b->timer = 0.0f;
        }
        in->hook_held[b->side] = b->timer > 0.05f;
        break;
    }
    if (!in->auto_release && b->style != FL_SWING) { /* Then the player has to let go once past the hook */
        for (k = 0; k < 2; ++k) {
            const mg_hook_t* h = &s->hook[k];
            float along = 0.0f;
            int i;
            for (i = 0; i < 3; ++i) along += (h->anchor[i] - s->pos[i]) * s->vel[i];
            if (h->phase == MG_HOOK_ATTACHED && h->time > 0.3f && along < 0.0f) in->hook_held[k] = 0;
        }
    }
}

#ifndef FL_PILOT_ONLY
static int fl_blocking; /* cable_blocking of every flight here */
static float fl_brake;  /* fall_brake, too */
static int fl_release;  /* auto_release */
static float fl_bounce; /* cable_bounce */
static float fl_air, fl_cable; /* air_control_extra, cable_control_extra */

typedef struct fl_result {
    float to_speed;   /* s until 30 m/s, 99 = never */
    float height;     /* average, m */
    float average, peak, low_share; /* share of time under 12 m/s: stalled */
    float jerk;       /* worst speed lost within 1/20 s outside landings (m/s) */
    float ground;     /* share of time on foot */
    int   crashes;    /* wall hits above 12 m/s */
    int   caught, inside, finite;
    int   refired;    /* hooks fired by a button that had already had its cable */
    float wall;       /* share of time touching a wall */
    float through;    /* share of time with a cable through a building */
    int   ended[6];   /* cables by mg_release_t */
} fl_result_t;

static inline fl_result_t fl_fly_with(const fl_world_t* w, const mg_params_t* p, fl_style_t style, float seconds, float fps, float pitch_deg, float steer) {
    fl_result_t r;
    fl_pilot_t pilot;
    mg_state_t s;
    mg_input_t in;
    float dt = 1.0f / fps, sum = 0.0f, past = 0.0f, clock = 0.0f;
    int i, n = (int)(seconds * fps), k, had[2] = {0, 0};
    memset(&r, 0, sizeof(r));
    memset(&pilot, 0, sizeof(pilot));
    memset(&in, 0, sizeof(in));
    pilot.style = style;
    pilot.pitch = pitch_deg / 57.29578f;
    pilot.steer = steer;
    r.to_speed = 99.0f;
    r.finite = 1;
    mg_state_init(&s);
    s.pos[0] = PT_START_X;
    s.pos[1] = PT_START_Y + 8.0f;
    s.pos[2] = PT_START_Z + 0.05f;
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)w;
    in.on_ground = -1;
    in.cable_blocking = fl_blocking;
    in.fall_brake = fl_brake;
    in.auto_release = fl_release;
    in.cable_bounce = fl_bounce;
    in.air_control_extra = fl_air;
    in.cable_control_extra = fl_cable;
    for (i = 0; i < n; ++i) {
        float body[3];
        memcpy(in.pos, s.pos, sizeof(in.pos));
        memcpy(in.vel, s.vel, sizeof(in.vel));
        in.dt_sec = dt;
        fl_steer(&pilot, p, &s, dt, &in);
        mg_step(p, &in, &s, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        body[0] = s.pos[0];
        body[1] = s.pos[1];
        body[2] = s.pos[2] + MG_BODY_HEIGHT;
        r.inside += fl_inside(w, body);
        for (k = 0; k < 3; ++k) r.finite &= isfinite(s.pos[k]) && isfinite(s.vel[k]);
        for (k = 0; k < 2; ++k) {
            if (!in.hook_held[k]) had[k] = 0;
            if (s.hook[k].events & MG_HOOK_FIRED) r.refired += had[k];
            if (s.hook[k].events & MG_HOOK_CAUGHT) had[k] = 1;
        }
        for (k = 0; k < 2; ++k) r.ended[s.hook[k].release] += (s.hook[k].events & MG_HOOK_RELEASED) != 0;
        r.wall += s.wall_near > 0.0f && !s.on_ground ? 1.0f / (float)n : 0.0f;
        r.through += s.hook[0].through || s.hook[1].through ? 1.0f / (float)n : 0.0f;
        for (k = 0; k < 2; ++k) r.caught += (s.hook[k].events & MG_HOOK_CAUGHT) != 0;
        if ((s.events & MG_EVENT_WALL_HIT) && s.wall_speed > 12.0f) r.crashes++;
        if (s.speed >= 30.0f && r.to_speed > 98.0f) r.to_speed = (float)i * dt;
        if (s.speed > r.peak) r.peak = s.speed;
        if (s.speed < 12.0f && i > (int)(2.0f * fps)) r.low_share += 1.0f / (float)n;
        if (s.on_ground) r.ground += 1.0f / (float)n;
        sum += s.speed / (float)n;
        r.height += s.pos[2] / (float)n;
        clock += dt;
        if (clock >= 0.05f) {
            if (!s.on_ground && past - s.speed > r.jerk) r.jerk = past - s.speed;
            past = s.speed;
            clock = 0.0f;
        }
    }
    r.average = sum;
    return r;
}

static inline fl_result_t fl_fly_look(const fl_world_t* w, const mg_params_t* p, fl_style_t style, float seconds, float fps, float pitch_deg) {
    return fl_fly_with(w, p, style, seconds, fps, pitch_deg, 0.0f);
}

static inline fl_result_t fl_fly(const fl_world_t* w, const mg_params_t* p, fl_style_t style, float seconds, float fps) {
    return fl_fly_look(w, p, style, seconds, fps, 0.0f);
}

#endif /* FL_PILOT_ONLY */

#endif /* MG_FLIGHT_H */
