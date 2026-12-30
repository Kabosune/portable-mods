/* test_pilot_world.h - Checks and a tiny world (a floor and a few upright walls) for the pilot tests. */
#ifndef TEST_PILOT_WORLD_H
#define TEST_PILOT_WORLD_H

#include "qm_physics.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PILOT_TEST_PRESET
#define PILOT_TEST_PRESET QM_PRESET_TITANFALL2
#endif

#define HU(x) ((x) * 0.0254f)

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

/* ---- Tiny test world: a floor at z=0 and up to four upright wall slabs ---- */

typedef struct wall {
    float nx, ny, d;      /* plane: n.p = d, player on the +n side */
    float s0, s1;         /* extent along the tangent (-ny, nx) */
    float top;
    float nz;             /* lean: vertical part of the normal the probe reports */
} wall_t;

typedef struct world {
    wall_t walls[4];
    int    count;
    int    floor;
} world_t;

static int probe(const float pos[3], const float dir[3], float max_d, qm_wall_probe_result_t* out, void* ctx) {
    const world_t* w = (const world_t*)ctx;
    float best = max_d;
    int found = 0;
    for (int i = 0; i < w->count; ++i) {
        const wall_t* k = &w->walls[i];
        float gap = pos[0] * k->nx + pos[1] * k->ny - k->d;
        float rate = -(dir[0] * k->nx + dir[1] * k->ny);
        if (rate < 0.01f || gap < -0.05f) continue;
        float t = fmaxf(gap, 0.0f) / rate;
        float hx = pos[0] + dir[0] * t, hy = pos[1] + dir[1] * t;
        float s = -hx * k->ny + hy * k->nx;
        if (t > best || s < k->s0 || s > k->s1 || pos[2] + 0.95f > k->top) continue;
        best = t;
        found = 1;
        out->hit = 1;
        out->normal[0] = k->nx * sqrtf(1.0f - k->nz * k->nz);
        out->normal[1] = k->ny * sqrtf(1.0f - k->nz * k->nz);
        out->normal[2] = k->nz;
        out->distance_m = t;
    }
    return found;
}

typedef struct sim {
    qm_params_t p;
    qm_state_t  st;
    world_t     w;
    float       dt;
    float       t;
} sim_t;

typedef struct ctl {
    float f, r, yaw;
    int   jump, crouch, sprint;
    float pitch;
} ctl_t;

static void sim_init(sim_t* s, float hz) {
    memset(s, 0, sizeof(*s));
    qm_preset_defaults(PILOT_TEST_PRESET, &s->p);
    qm_state_init(&s->st, &s->p);
    s->w.floor = 1;
    s->dt = 1.0f / hz;
}

static void add_wall(sim_t* s, float nx, float ny, float d, float s0, float s1) {
    wall_t k = { nx, ny, d, s0, s1, 50.0f, 0.0f };
    s->w.walls[s->w.count++] = k;
}

static void tick_edges(sim_t* s, ctl_t c, int crouch_pressed) {
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = s->dt;
    in.wish_forward = c.f;
    in.wish_right = c.r;
    in.cam_yaw_rad = c.yaw;
    in.cam_pitch_rad = c.pitch;
    in.jump_pressed = c.jump;
    in.jump_held = c.jump;
    in.crouch_held = c.crouch;
    in.crouch_pressed = crouch_pressed;
    in.sprint_held = c.sprint;
    in.on_ground = s->w.floor && s->st.pos[2] <= 0.0f && s->st.vel[2] <= 0.0f;
    in.wall_probe = probe;
    in.wall_probe_ctx = &s->w;
    qm_step(&s->p, &in, &s->st, &s->st);
    if (s->w.floor && s->st.pos[2] < 0.0f) s->st.pos[2] = 0.0f;
    for (int i = 0; i < s->w.count; ++i) {
        const wall_t* k = &s->w.walls[i];
        float gap = s->st.pos[0] * k->nx + s->st.pos[1] * k->ny - k->d;
        float along = -s->st.pos[0] * k->ny + s->st.pos[1] * k->nx;
        if (gap < 0.0f && gap > -1.0f && along >= k->s0 && along <= k->s1) {
            float vn = s->st.vel[0] * k->nx + s->st.vel[1] * k->ny;
            s->st.pos[0] -= gap * k->nx;
            s->st.pos[1] -= gap * k->ny;
            if (vn < 0.0f) {
                s->st.vel[0] -= vn * k->nx;
                s->st.vel[1] -= vn * k->ny;
            }
        }
    }
    s->t += s->dt;
}

static void tick(sim_t* s, ctl_t c) { tick_edges(s, c, 0); }

static void run(sim_t* s, ctl_t c, float sec) {
    int n = (int)(sec / s->dt + 0.5f);
    for (int i = 0; i < n; ++i) tick(s, c);
}

static float spd(const sim_t* s) { return qm_horiz_speed(s->st.vel); }
static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

/* Player is at (x, 0) in the air next to a wall on their right (outward normal -X at x=1). */
static inline void sim_beside_wall(sim_t* s, float hz, float forward_speed) {
    sim_init(s, hz);
    add_wall(s, -1.0f, 0.0f, -1.0f, -1000.0f, 1000.0f);
    s->st.pos[0] = 0.95f;
    s->st.pos[2] = 3.0f;
    s->st.vel[0] = 1.0f;
    s->st.vel[1] = forward_speed;
    s->st.air_sec = 0.5f;
}

#endif
