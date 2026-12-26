// SPDX-License-Identifier: MIT
/*
 * course_run.h - For the tests: a scripted player on the practice course. It knows the way, but it is no machine: it
 * looks round at a hand's speed, presses late, and aims beside the spot. By hand it hooks, reels, lets go, jumps and
 * kicks; with automatic hooks it only looks, steers and jumps.
 */
#ifndef MG_COURSE_RUN_H
#define MG_COURSE_RUN_H

#include <stdio.h>
#include "flight.h"
#include "practice_course.h"

typedef enum cr_how { CR_JUMP, CR_HOOK, CR_KICK } cr_how_t;

typedef struct cr_node {
    int      ends;      /* The section it belongs to: platform it leads to */
    cr_how_t how;
    float    to[3];     /* Where to land: a top */
    float    half;      /* Of that place */
    float    hook[3];   /* CR_HOOK: spot to aim at */
} cr_node_t;

/* The plain line, and another one for most sections */
static const cr_node_t cr_line_a[] = {
    {1, CR_JUMP, {0.0f, 12.0f, 0.0f}, 1.3f, {0}},
    {1, CR_JUMP, {0.0f, 22.0f, 0.0f}, 1.3f, {0}},
    {1, CR_JUMP, {0.0f, 32.0f, 1.0f}, 2.5f, {0}},
    {2, CR_HOOK, {1.0f, 50.0f, 1.0f}, 1.6f, {4.5f, 46.0f, 9.0f}},
    {2, CR_HOOK, {20.0f, 53.0f, 2.0f}, 2.5f, {13.0f, 48.5f, 10.0f}},
    {3, CR_JUMP, {28.5f, 53.0f, 2.0f}, 1.5f, {0}},
    {3, CR_JUMP, {36.5f, 53.0f, 2.0f}, 2.0f, {0}},
    {3, CR_JUMP, {45.0f, 53.0f, 2.0f}, 2.5f, {0}},
    {4, CR_JUMP, {45.0f, 57.7f, 2.0f}, 1.6f, {0}},
    {4, CR_HOOK, {45.0f, 64.5f, 16.0f}, 2.5f, {45.0f, 60.4f, 22.0f}},
    {5, CR_KICK, {18.0f, 64.5f, 16.0f}, 2.0f, {0}},
    {6, CR_HOOK, {-81.0f, 64.5f, 18.0f}, 2.0f, {6.4f, 66.4f, 30.0f}},
    {7, CR_JUMP, {-84.0f, 55.5f, 16.0f}, 1.1f, {0}},
    {7, CR_JUMP, {-79.0f, 48.0f, 13.5f}, 1.1f, {0}},
    {7, CR_JUMP, {-83.0f, 41.0f, 11.0f}, 1.1f, {0}},
    {7, CR_JUMP, {-81.0f, 34.0f, 9.0f}, 2.5f, {0}},
};
static const cr_node_t cr_line_b[] = {
    {1, CR_HOOK, {0.0f, 12.0f, 0.0f}, 1.3f, {-6.0f, 19.0f, 10.5f}},
    {1, CR_HOOK, {0.0f, 32.0f, 1.0f}, 2.5f, {-5.7f, 19.0f, 10.0f}}, /* Through the window */
    {2, CR_HOOK, {20.0f, 53.0f, 2.0f}, 2.5f, {4.5f, 47.0f, 10.0f}}, /* Whips round in one go */
    {3, CR_HOOK, {32.0f, 53.0f, 6.2f}, 2.0f, {25.5f, 53.0f, 5.9f}}, /* Over the roof */
    {3, CR_JUMP, {45.0f, 53.0f, 2.0f}, 2.5f, {0}},
    {4, CR_JUMP, {45.0f, 57.7f, 2.0f}, 1.6f, {0}},
    {4, CR_KICK, {45.0f, 64.5f, 16.0f}, 2.5f, {0}}, /* Legs only */
    {5, CR_HOOK, {18.0f, 64.5f, 16.0f}, 2.0f, {30.0f, 62.4f, 23.0f}},
    {6, CR_HOOK, {-81.0f, 64.5f, 18.0f}, 2.0f, {6.4f, 66.4f, 30.0f}},
    {7, CR_JUMP, {-79.0f, 48.0f, 13.5f}, 1.1f, {-88.0f, 44.8f, 20.0f}},
    {7, CR_JUMP, {-81.0f, 34.0f, 9.0f}, 2.5f, {0}},
};

typedef struct cr_player {
    const cr_node_t* line;
    int      nodes, node;
    unsigned seed;
    float    late, sloppy;           /* s, rad: reaction time and aim error */
    float    dwell, air, miss_yaw, miss_pitch, wait, press, hold;
    float    hang, lost;             /* s: on a cable that leads nowhere; on foot without getting on */
    int      hooking, tries, was_ground, side;
    float    off_at;                 /* Landing: distance from the middle, m */
} cr_player_t;

typedef struct cr_result {
    int   finished, falls, at, hooks, hits, inside;
    float time, split[PC_SPOTS], fell[PC_SPOTS];
    float off, landings;    /* Mean distance from the middle on places at most 2.6 m wide, and how many */
    float slid;             /* Mean way on foot after such a landing, m */
    float still;            /* s slower than 1.5 m/s and not on the ground */
    float corner;           /* Section 2: farthest past the ledge, m */
    float wall;             /* s pressed to a wall outside kicks */
    float peak;
} cr_result_t;

static float cr_noise(cr_player_t* c) { /* -1..1 */
    c->seed = c->seed * 1664525u + 1013904223u;
    return (float)(c->seed >> 8 & 0xFFFFu) / 32767.5f - 1.0f;
}

static float cr_late = 0.12f, cr_sloppy = 0.03f; /* s until a press, rad beside the spot */

static void cr_begin(cr_player_t* c, int other_line, unsigned seed) {
    memset(c, 0, sizeof(*c));
    c->line = other_line ? cr_line_b : cr_line_a;
    c->nodes = other_line ? (int)(sizeof(cr_line_b) / sizeof(cr_line_b[0])) : (int)(sizeof(cr_line_a) / sizeof(cr_line_a[0]));
    c->seed = seed * 7919u + 13u;
    c->late = cr_late;
    c->sloppy = cr_sloppy;
}

/* After a fall: from the first step of the section again */
static void cr_back_to(cr_player_t* c, int at) {
    c->node = 0;
    while (c->node < c->nodes - 1 && c->line[c->node].ends <= at) c->node++;
    c->hooking = c->tries = 0;
    c->dwell = c->air = c->hold = c->wait = c->hang = c->lost = 0.0f;
}

/* s until a jump falls to height z, or -1 when it never gets there */
static float cr_fall(const mg_params_t* p, float up, float drop) {
    const float d = up * up + 2.0f * p->gravity * drop;
    return d < 0.0f ? -1.0f : (up + sqrtf(d)) / p->gravity;
}

/* How far the flight still goes in t seconds: legs push only up to the running speed */
static float cr_reach(const mg_params_t* p, float along, float share, float t) {
    return along * t + fminf(share * p->air_push * t * t, fmaxf(0.0f, p->run_speed - along) * t);
}

static void cr_steer(cr_player_t* c, const mg_params_t* p, const mg_state_t* s, float dt, mg_input_t* in) {
    const cr_node_t* n = &c->line[c->node];
    float d[2], dist, look[3], hook[3], yaw, pitch, t, want[2], stick[2], size, drop, body[3];
    int k, hooked, ready = 0, past;
    mg_ray_hit_t hit;
    const float down[3] = {0.0f, 0.0f, -1.0f};
    in->jump_pressed = in->gas_pressed = in->gas_held = in->reel_held = in->crouch_held = 0;
    in->hook_held[0] = in->hook_held[1] = 0;
    memcpy(body, s->pos, sizeof(body));
    body[2] += MG_BODY_HEIGHT;
    /* Arrived: look round for the next one */
    if (s->on_ground && fabsf(s->pos[0] - n->to[0]) < n->half + 0.3f && fabsf(s->pos[1] - n->to[1]) < n->half + 0.3f && fabsf(s->pos[2] - n->to[2]) < 0.5f) {
        c->dwell += dt;
        if (c->node < c->nodes - 1 && c->dwell > c->late) {
            ++c->node;
            c->dwell = 0.0f;
            c->hooking = c->tries = 0;
            c->lost = 0.0f;
            c->miss_yaw = c->sloppy * cr_noise(c);
            c->miss_pitch = c->sloppy * cr_noise(c);
            n = &c->line[c->node];
        }
    }
    c->lost += dt;
    if (c->lost > 6.0f && s->on_ground && c->node < c->nodes - 1 && c->line[c->node + 1].ends == n->ends) { /* This way does not work from here: the next step */
        n = &c->line[++c->node];
        c->lost = 0.0f;
    }
    hooked = s->hook[0].phase != MG_HOOK_READY || s->hook[1].phase != MG_HOOK_READY;
    d[0] = n->to[0] - s->pos[0];
    d[1] = n->to[1] - s->pos[1];
    dist = hypotf(d[0], d[1]);
    memcpy(hook, n->hook, sizeof(hook));
    if (n->ends == 6) { /* The next one ahead */
        for (k = 0; k < PC_RINGS - 1 && pc_ring_x[k] > s->pos[0] - 6.0f; ++k) {}
        hook[0] = pc_ring_x[k] + 0.4f;
        hook[1] = PC_RING_Y(k) + (k & 1 ? 0.6f : -0.6f);
        hook[2] = PC_RING_LOW;
    }
    if (n->ends == 2 && n->half > 2.0f && s->pos[1] > 44.0f && n->hook[0] < 5.0f) { hook[0] = 9.4f; hook[1] = 56.0f; hook[2] = 9.0f; } /* Round the corner: the post */
    if (n->ends == 5 && s->pos[0] < 34.0f) { hook[0] = 23.8f; hook[1] = 66.6f; } /* The other wall */
    past = n->how == CR_HOOK && n->to[2] < s->pos[2] + 3.0f && (hook[0] - s->pos[0]) * d[0] + (hook[1] - s->pos[1]) * d[1] < 0.0f; /* Nobody looks back at a hook */
    c->air = s->on_ground ? 0.0f : c->air + dt;
    if (s->on_ground) c->hold = 0.0f;
    drop = s->pos[2] - n->to[2];
    t = cr_fall(p, s->vel[2], drop);

    /* Where to look: at the hook while one is wanted, else at the next place */
    memcpy(look, n->to, sizeof(look));
    look[2] += 1.0f;
    if (n->how == CR_HOOK && !in->auto_hooks && !past) memcpy(look, hook, sizeof(look));
    {
        const float dx = look[0] - body[0], dy = look[1] - body[1];
        const float turn = fl_wrap(atan2f(-dx, dy) + c->miss_yaw - in->cam_yaw_rad);
        yaw = fmaxf(-7.0f * dt, fminf(7.0f * dt, turn));
        if (hypotf(dx, dy) > 1.0f) in->cam_yaw_rad += yaw;
        pitch = atan2f(look[2] - body[2], hypotf(dx, dy)) + c->miss_pitch - in->cam_pitch_rad;
        in->cam_pitch_rad += fmaxf(-5.0f * dt, fminf(5.0f * dt, pitch));
        ready = (fabsf(turn) < 0.05f || hypotf(dx, dy) < 3.0f) && fabsf(pitch) < 0.05f;
    }

    /* Where to steer: the speed that would land there */
    if (s->on_ground) {
        const float ahead[3] = {body[0] + d[0] / fmaxf(dist, 0.1f) * 0.9f, body[1] + d[1] / fmaxf(dist, 0.1f) * 0.9f, body[2]};
        size = fmaxf(dist, 0.1f);
        stick[0] = d[0] / size * fminf(1.0f, dist);
        stick[1] = d[1] / size * fminf(1.0f, dist);
        if (dist > n->half + 0.4f && (!in->raycast(ahead, down, MG_BODY_HEIGHT + 1.0f, &hit, in->raycast_ctx) || drop < -0.5f)) in->jump_pressed = c->air == 0.0f && (hypotf(s->vel[0], s->vel[1]) > 0.7f * p->run_speed || c->lost > 2.0f);
        if (n->how != CR_JUMP && dist > n->half + 0.4f && drop < -3.0f) { /* Straight up from here */
            stick[0] = stick[1] = 0.0f;
            in->jump_pressed = ready || n->how == CR_KICK;
        }
    } else {
        const float time = t > 0.0f ? fmaxf(t, 0.1f) : 0.4f;
        if (n->ends == 2 && s->pos[1] < 49.0f) { /* Round the end of the block, not through it */
            d[0] = 1.5f - s->pos[0];
            d[1] = 52.0f - s->pos[1];
        }
        want[0] = d[0] / time;
        want[1] = d[1] / time;
        stick[0] = 0.35f * (want[0] - s->vel[0]);
        stick[1] = 0.35f * (want[1] - s->vel[1]);
        if (n->how == CR_HOOK && !in->auto_hooks && drop < -3.0f && t < 0.0f && hypotf(n->hook[0] - s->pos[0], n->hook[1] - s->pos[1]) < 6.0f) { /* Under the hook until it is high enough */
            stick[0] = 0.4f * (n->hook[0] - s->pos[0]) - 0.2f * s->vel[0];
            stick[1] = 0.4f * (n->hook[1] - 1.5f - s->pos[1]) - 0.2f * s->vel[1];
        }
        if (n->how == CR_KICK && !(t > 0.0f && drop > -0.2f && hypotf(s->vel[0], s->vel[1]) * t > dist - n->half)) { /* From wall to wall */
            const float side = s->wall_near > 0.0f ? 0.0f : 0.5f;
            if (n->ends == 4) {
                stick[0] = c->side ? 1.0f : -1.0f;
                stick[1] = 0.6f * (58.0f - s->pos[1]);
            } else {
                stick[0] = d[0] / fmaxf(dist, 0.1f);
                stick[1] = c->side ? side : -side;
            }
            if (s->wall_near > 0.0f && !hooked) {
                c->press += dt;
                if (c->press > 0.5f * c->late) {
                    in->jump_pressed = 1;
                    c->press = 0.0f;
                    c->side = (n->ends == 4 ? s->wall_normal[0] : s->wall_normal[1]) > 0.0f;
                }
            }
        }
    }
    size = hypotf(stick[0], stick[1]);
    if (size > 1.0f) {
        stick[0] /= size;
        stick[1] /= size;
    }
    in->wish_right = cosf(in->cam_yaw_rad) * stick[0] + sinf(in->cam_yaw_rad) * stick[1];
    in->wish_forward = -sinf(in->cam_yaw_rad) * stick[0] + cosf(in->cam_yaw_rad) * stick[1];
    if (in->auto_hooks) return;

    /* Hooks: hold one until the flight would reach the place, then let go a little late */
    c->wait = fmaxf(0.0f, c->wait - dt);
    if (n->how == CR_HOOK && !past && !s->on_ground && !c->hooking && c->air > c->late && c->wait <= 0.0f && ready && s->vel[2] < 0.6f * p->jump_speed) {
        const float along = (s->vel[0] * d[0] + s->vel[1] * d[1]) / fmaxf(dist, 0.1f);
        if (!(t > 0.0f && cr_reach(p, along, 0.25f, t) > dist - 0.7f * n->half)) { /* It would not get there without */
            c->hooking = 1 + (c->tries++ & 1);
            c->hold = 0.0f;
        }
    }
    if (c->hooking) {
        const mg_hook_t* h = &s->hook[c->hooking - 1];
        const float along = (s->vel[0] * d[0] + s->vel[1] * d[1]) / fmaxf(dist, 0.1f);
        in->hook_held[c->hooking - 1] = 1;
        in->reel_held = 1;
        c->hang = h->phase == MG_HOOK_ATTACHED && s->speed < 3.0f ? c->hang + dt : 0.0f;
        if (!in->auto_release && h->phase == MG_HOOK_ATTACHED && h->time > 0.15f && /* Past the hook it is up to the player */
            (h->anchor[0] - s->pos[0]) * s->vel[0] + (h->anchor[1] - s->pos[1]) * s->vel[1] + (h->anchor[2] - s->pos[2] - MG_BODY_HEIGHT) * s->vel[2] < -0.2f * s->speed * h->length) c->hold += dt;
        if ((h->was_held && !h->wants) || c->hang > 0.6f || (h->phase == MG_HOOK_ATTACHED && h->time > 2.5f) || (past && h->phase != MG_HOOK_ATTACHED)) c->hold = 9.0f; /* It has ended, leads nowhere or comes too late */
        else if (h->phase == MG_HOOK_ATTACHED && t > 0.0f && cr_reach(p, along, 0.2f, t) > dist) c->hold += dt;
        if (c->hold > c->late) {
            c->hooking = 0;
            c->wait = c->late;
            in->hook_held[0] = in->hook_held[1] = in->reel_held = 0;
        }
    } else if (s->pos[2] < n->to[2] + 1.0f && t > 0.0f && t < 0.35f && s->gas > 0.4f && !s->on_ground) { /* A little short: one burst */
        const float along = (s->vel[0] * d[0] + s->vel[1] * d[1]) / fmaxf(dist, 0.1f);
        if (along * t < dist - n->half - 0.3f && along * t > dist - n->half - 3.0f) in->gas_pressed = 1;
    }
    for (k = 0; k < 2; ++k) in->hook_pressed[k] = 0;
}

static int cr_release; /* auto_release */
static int cr_trace; /* 1 = print the run */

static inline cr_result_t cr_run(const fl_world_t* w, const mg_params_t* p, int other_line, int automatic, int blocking, float fps, unsigned seed, float limit) {
    cr_result_t r;
    cr_player_t c;
    pc_run_t run;
    mg_state_t s;
    mg_input_t in;
    const float dt = 1.0f / fps;
    float t = 0.0f, landed[2] = {0.0f, 0.0f}, on = 0.0f, reset = 0.0f;
    int k, was = 1, small = 0;
    memset(&r, 0, sizeof(r));
    memset(&run, 0, sizeof(run));
    memset(&in, 0, sizeof(in));
    cr_begin(&c, other_line, seed);
    mg_state_init(&s);
    s.pos[2] = 0.02f;
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)w;
    in.on_ground = -1;
    in.auto_hooks = automatic;
    in.auto_look = MG_AUTO_LOOK;
    in.cable_blocking = blocking;
    in.auto_release = cr_release;
    in.dt_sec = dt;
    while (t < limit) {
        int events;
        float body[3];
        t += dt;
        cr_steer(&c, p, &s, dt, &in);
        if (cr_trace && (int)(t * 10.0f) != (int)((t - dt) * 10.0f))
            printf("%5.1f at%d n%d p %6.1f %6.1f %6.1f v %5.1f %5.1f %5.1f %s h%d%d j%d w%.2f look %.1f\n", t, run.at, c.node, s.pos[0], s.pos[1], s.pos[2], s.vel[0], s.vel[1], s.vel[2], mg_phase_name(s.phase),
                   s.hook[0].phase, s.hook[1].phase, in.jump_pressed, s.wall_near, in.cam_pitch_rad);
        memcpy(in.pos, s.pos, sizeof(in.pos));
        memcpy(in.vel, s.vel, sizeof(in.vel));
        mg_step(p, &in, &s, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        memcpy(body, s.pos, sizeof(body));
        body[2] += MG_BODY_HEIGHT;
        r.inside += fl_inside(w, body);
        r.peak = fmaxf(r.peak, s.speed);
        for (k = 0; k < 2; ++k) r.hooks += (s.hook[k].events & MG_HOOK_CAUGHT) != 0;
        if ((s.events & MG_EVENT_WALL_HIT) && s.wall_speed > 6.0f && c.line[c.node].how != CR_KICK) r.hits++;
        if (!s.on_ground && s.speed < 1.5f) r.still += dt;
        if (!s.on_ground && s.wall_near > 0.0f && c.line[c.node].how != CR_KICK) r.wall += dt;
        if (run.at == 1) r.corner = fmaxf(r.corner, s.pos[1] - 51.6f);
        if (s.on_ground && !was) { /* How well it lands on the small places */
            const cr_node_t* n = &c.line[c.node];
            on = 0.0f;
            landed[0] = s.pos[0];
            landed[1] = s.pos[1];
            small = n->half <= 1.6f && fabsf(s.pos[2] - n->to[2]) < 0.5f && fabsf(s.pos[0] - n->to[0]) < n->half + 0.5f && fabsf(s.pos[1] - n->to[1]) < n->half + 0.5f;
            if (small) {
                r.off += hypotf(s.pos[0] - n->to[0], s.pos[1] - n->to[1]);
                r.landings += 1.0f;
            }
        }
        if (s.on_ground) {
            on += dt;
            if (small && on >= 0.12f) {
                r.slid += hypotf(s.pos[0] - landed[0], s.pos[1] - landed[1]);
                small = 0;
            }
        }
        was = s.on_ground;
        k = run.at;
        reset += dt;
        events = pc_update(&run, s.pos, s.on_ground, dt);
        if (events & PC_REACHED) {
            r.split[k + 1] = reset;
            reset = 0.0f;
        }
        if (events & PC_FELL) {
            r.fell[run.at + 1] += 1.0f;
            mg_state_init(&s);
            memcpy(s.pos, pc_spots[run.at].pos, sizeof(s.pos));
            s.pos[2] += 0.02f;
            in.cam_yaw_rad = pc_spots[run.at].yaw;
            in.cam_pitch_rad = 0.0f;
            cr_back_to(&c, run.at);
            was = 1;
        }
        if (events & PC_FINISHED) break;
    }
    r.finished = run.at == PC_SPOTS - 1;
    r.falls = run.falls;
    r.at = run.at;
    r.time = run.time;
    if (r.landings > 0.0f) {
        r.off /= r.landings;
        r.slid /= r.landings;
    }
    return r;
}

static inline void cr_world(fl_world_t* w) { w->count = pc_build(w->box); }

#endif /* MG_COURSE_RUN_H */
