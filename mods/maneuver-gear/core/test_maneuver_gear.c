// SPDX-License-Identifier: MIT
/*
 * test_maneuver_gear.c - Tests for maneuver_gear.c. `--report` prints the flight table of the README.
 */
#include "flight.h"

#include <stdio.h>
#include <stdlib.h>

static int g_pass, g_fail;

#define CHECK(cond, ...)                                             \
    do {                                                             \
        if (cond) ++g_pass;                                          \
        else {                                                       \
            ++g_fail;                                                \
            printf("[FAIL] line %d: ", __LINE__);                    \
            printf(__VA_ARGS__);                                     \
            printf("\n");                                            \
        }                                                            \
    } while (0)

static float len3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

/* ---- A body, a world and the usual loop ---- */

typedef struct rig { fl_world_t w; mg_params_t p; mg_state_t s; mg_input_t in; } rig_t;

static void add_box(rig_t* r, float x, float y, float z, float hx, float hy, float hz) {
    pt_put(r->w.box, &r->w.count, PT_TOWER, 0, x, y, z - hz, hx, hy, 2.0f * hz);
}

static rig_t* rig(mg_preset_id_t preset, float x, float y, float z) {
    static rig_t r;
    memset(&r, 0, sizeof(r));
    mg_params_defaults(preset, &r.p);
    mg_state_init(&r.s);
    r.s.pos[0] = x;
    r.s.pos[1] = y;
    r.s.pos[2] = z;
    r.in.raycast = fl_ray;
    r.in.raycast_ctx = &r.w;
    r.in.on_ground = -1;
    return &r;
}

static void tick(rig_t* r, float dt) {
    memcpy(r->in.pos, r->s.pos, sizeof(r->in.pos));
    memcpy(r->in.vel, r->s.vel, sizeof(r->in.vel));
    r->in.dt_sec = dt;
    mg_step(&r->p, &r->in, &r->s, &r->s);
}

static void run(rig_t* r, float seconds, float fps) {
    int i, n = (int)(seconds * fps + 0.5f);
    for (i = 0; i < n; ++i) tick(r, 1.0f / fps);
}

static void street(rig_t* r) { /* Two rows of blocks, 30 m apart, high above any ground */
    int i;
    for (i = 0; i < 12; ++i) {
        add_box(r, -25.0f, 20.0f + 40.0f * (float)i, 40.0f, 10.0f, 10.0f, 80.0f);
        add_box(r, 25.0f, 20.0f + 40.0f * (float)i, 40.0f, 10.0f, 10.0f, 80.0f);
    }
}

/* Attach one hook by hand, for the parts that are about cables and not about aiming. */
static void hang(rig_t* r, int side, float x, float y, float z) {
    mg_hook_t* h = &r->s.hook[side];
    float d[3];
    h->phase = MG_HOOK_ATTACHED;
    h->wants = h->was_held = 1;
    h->anchor[0] = h->tip[0] = x;
    h->anchor[1] = h->tip[1] = y;
    h->anchor[2] = h->tip[2] = z;
    d[0] = x - r->s.pos[0];
    d[1] = y - r->s.pos[1];
    d[2] = z - r->s.pos[2] - MG_BODY_HEIGHT;
    h->length = len3(d);
    r->in.hook_held[side] = 1;
}

static void hold(rig_t* r) { /* Keep hand-made hooks alive: there is no surface behind them */
    r->s.hook[0].blocked = r->s.hook[1].blocked = 0.0f;
}

/* ---- Tests ---- */

static void test_settings(void) {
    int n, i, p;
    const mg_setting_t* all = mg_settings(&n);
    mg_params_t q;
    mg_preset_id_t id;
    CHECK(n * sizeof(float) == sizeof(mg_params_t), "every field has a menu row (%d)", n);
    for (p = 0; p < MG_PRESET_COUNT; ++p) {
        mg_params_defaults((mg_preset_id_t)p, &q);
        for (i = 0; i < n; ++i) {
            const float v = mg_setting_get(&q, &all[i]);
            CHECK(v >= all[i].min_value && v <= all[i].max_value, "%s.%s = %g in range", mg_preset_name((mg_preset_id_t)p), all[i].key, v);
        }
        CHECK(mg_preset_from_name(mg_preset_name((mg_preset_id_t)p), &id) && id == (mg_preset_id_t)p, "preset found by name");
    }
    CHECK(mg_preset_from_name("storm", &id) && id == MG_PRESET_STORM && !mg_preset_from_name("sto", &id), "names in any case, no guesses");
    memset(&q, 0xFF, sizeof(q)); /* Every float a NaN */
    mg_params_sanitize(&q);
    for (i = 0; i < n; ++i) {
        const float v = mg_setting_get(&q, &all[i]);
        CHECK(v >= all[i].min_value && v <= all[i].max_value, "%s repaired", all[i].key);
    }
}

static void test_separate_hooks(void) {
    int side;
    for (side = 0; side < 2; ++side) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        const float way = side ? 1.0f : -1.0f;
        street(r);
        run(r, 0.1f, 60);
        CHECK(r->s.hook[0].aim_valid && r->s.hook[1].aim_valid, "both sides show where they would land");
        CHECK(r->s.hook[0].aim_point[0] < 0.0f && r->s.hook[1].aim_point[0] > 0.0f, "each on its own side");
        r->in.hook_held[side] = 1;
        run(r, 0.4f, 60);
        CHECK(r->s.hook[side].phase == MG_HOOK_ATTACHED && r->s.hook[!side].phase == MG_HOOK_READY, "only the pressed hook flies");
        CHECK(r->s.hook[side].anchor[0] * way > 5.0f, "hook %d lands on its own side", side);
        r->in.hook_held[!side] = 1;
        run(r, 0.4f, 60);
        CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED && r->s.hook[1].phase == MG_HOOK_ATTACHED, "both hold together");
        r->in.hook_held[side] = 0;
        tick(r, 1.0f / 60.0f);
        CHECK(r->s.hook[side].phase == MG_HOOK_READY && r->s.hook[side].release == MG_RELEASE_BUTTON, "one lets go");
        CHECK(r->s.hook[!side].phase == MG_HOOK_ATTACHED, "the other holds on");
        r->in.safety_abort = 1;
        tick(r, 1.0f / 60.0f);
        CHECK(r->s.hook[!side].phase == MG_HOOK_READY && len3(r->s.move_delta) == 0.0f, "abort drops everything and moves nothing");
    }
    { /* Nothing there: a miss, once, and no hook */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        int misses = 0, i;
        r->in.hook_held[0] = 1;
        for (i = 0; i < 60; ++i) {
            tick(r, 1.0f / 60.0f);
            misses += (r->s.hook[0].events & MG_HOOK_MISSED) != 0;
        }
        CHECK(misses == 1 && r->s.hook[0].phase == MG_HOOK_READY && !r->s.hook[0].aim_valid, "a miss is told once (%d)", misses);
    }
    { /* Nose against a wall there is still a way up */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 0);
        add_box(r, 0, 10.4f, 40, 20, 10, 40);
        add_box(r, 0, 0, -1, 50, 50, 1);
        run(r, 0.2f, 60);
        CHECK(r->s.hook[0].aim_valid && r->s.hook[1].aim_valid && r->s.hook[0].aim_point[2] > 5.0f, "hooks climb a wall in front of the face");
    }
}

static void test_hook_modes(void) {
    int mode;
    for (mode = 0; mode < 3; ++mode) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        street(r);
        r->p.hook_mode = mode;
        r->p.gravity = 4.0f;
        r->in.hook_held[0] = 1; /* A tap */
        run(r, 0.1f, 60);
        r->in.hook_held[0] = 0;
        run(r, 0.4f, 60);
        CHECK((r->s.hook[0].phase == MG_HOOK_ATTACHED) == (mode != MG_HOOKS_HOLD), "mode %d after a tap", mode);
        r->in.hook_held[0] = 1; /* Again */
        run(r, 0.1f, 60);
        r->in.hook_held[0] = 0;
        run(r, 0.1f, 60);
        CHECK(r->s.hook[0].phase == MG_HOOK_READY, "mode %d after a second tap", mode);
        r->in.hook_held[0] = 1; /* A long press */
        run(r, 0.6f, 60);
        CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED, "mode %d while held", mode);
        r->in.hook_held[0] = 0;
        run(r, 0.1f, 60);
        CHECK((r->s.hook[0].phase == MG_HOOK_ATTACHED) == (mode == MG_HOOKS_TOGGLE), "mode %d after a long press", mode);
    }
}

static void test_cable(void) {
    rig_t* r;
    float free_fall[3], e0, e1, worst = 0.0f;
    int i;
    /* A loose cable does nothing at all */
    r = rig(MG_PRESET_HEAVY, 0, 0, 100);
    run(r, 0.5f, 120);
    memcpy(free_fall, r->s.pos, sizeof(free_fall));
    r = rig(MG_PRESET_HEAVY, 0, 0, 100);
    hang(r, 0, 0, 0, 130);
    r->s.hook[0].length = 60.0f;
    run(r, 0.5f, 120);
    CHECK(fabsf(r->s.pos[2] - free_fall[2]) < 1e-3f, "cables never push");

    /* A long swing neither gains nor loses much */
    r = rig(MG_PRESET_HEAVY, 25, 0, 100);
    r->p.air_resistance = 0.0f;
    r->p.top_speed = 120.0f;
    r->p.momentum_kept = 1.0f;
    hang(r, 0, 0, 0, 101);
    e0 = r->p.gravity * r->s.pos[2];
    for (i = 0; i < 60 * 20; ++i) {
        float d[3];
        hold(r);
        tick(r, 1.0f / 60.0f);
        d[0] = r->s.pos[0];
        d[1] = r->s.pos[1];
        d[2] = r->s.pos[2] + MG_BODY_HEIGHT - 101.0f;
        if (len3(d) - 25.0f > worst) worst = len3(d) - 25.0f;
    }
    e1 = r->p.gravity * r->s.pos[2] + 0.5f * r->s.speed * r->s.speed;
    CHECK(fabsf(e1 - e0) < 0.04f * r->p.gravity * 25.0f, "swing energy after 20 s: %.1f of %.1f", e1 - e0, r->p.gravity * 25.0f);
    CHECK(worst < 0.3f, "the cable does not stretch (%.2f m)", worst);
}

static void test_momentum(void) {
    int preset;
    for (preset = 0; preset < 3; ++preset) {
        rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 100);
        float before, side, v[3];
        int i;
        r->p.gravity = 4.0f;
        r->p.air_resistance = 0.0f;
        r->s.vel[0] = 20.0f; /* Across the cable */
        hang(r, 0, 0, 60, 101);
        r->in.reel_held = 1;
        before = 20.0f;
        for (i = 0; i < 48; ++i) {
            hold(r);
            tick(r, 1.0f / 60.0f);
        }
        CHECK(r->s.speed > before + 6.0f, "%s: reeling adds speed (%.1f)", mg_preset_name((mg_preset_id_t)preset), r->s.speed);
        {
            float u[3] = {-r->s.pos[0], 60.0f - r->s.pos[1], 101.0f - MG_BODY_HEIGHT - r->s.pos[2]}, along, d = len3(u);
            along = (u[0] * r->s.vel[0] + u[1] * r->s.vel[1] + u[2] * r->s.vel[2]) / d;
            side = sqrtf(r->s.speed * r->s.speed - along * along);
        }
        CHECK(side > 15.0f, "speed across the cable survives reeling (%.1f)", side);
        memcpy(v, r->s.vel, sizeof(v));
        r->in.hook_held[0] = r->in.reel_held = 0;
        tick(r, 1.0f / 60.0f);
        CHECK(fabsf(r->s.vel[0] - v[0]) < 0.3f && fabsf(r->s.vel[1] - v[1]) < 0.3f, "letting go keeps the momentum");
    }
    { /* A cable that snaps tight at an angle bends the flight and keeps most of its speed */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 100);
        r->s.vel[0] = 28.0f;
        r->s.vel[1] = -28.0f;
        r->p.gravity = 4.0f;
        r->p.auto_release = 0;
        hang(r, 0, 0, 40, 101);
        run(r, 0.3f, 60);
        CHECK(r->s.speed > 36.0f, "a sudden catch keeps %.0f of 40 m/s", r->s.speed);
    }
}

static void test_two_cables(void) {
    rig_t* r;
    int i, turns = 0;
    float was[3] = {0, 0, 0}, peak = 0.0f, late = 0.0f;
    /* Reeling between two walls: comes to rest between them, no shaking, no launch */
    r = rig(MG_PRESET_FLOW, -8, 0, 90);
    r->p.auto_release = 0;
    hang(r, 0, -30, 0, 100);
    hang(r, 1, 30, 0, 100);
    r->in.reel_held = 1;
    for (i = 0; i < 60 * 8; ++i) {
        hold(r);
        tick(r, 1.0f / 60.0f);
        if (r->s.speed > peak) peak = r->s.speed;
        if (i > 60 * 6) {
            if (r->s.vel[0] * was[0] + r->s.vel[1] * was[1] + r->s.vel[2] * was[2] < -0.05f) ++turns;
            if (r->s.speed > late) late = r->s.speed;
        }
        memcpy(was, r->s.vel, sizeof(was));
    }
    CHECK(peak < 45.0f && late < 1.5f && turns < 4, "two reeling cables settle: peak %.1f, late %.2f m/s, %d turns", peak, late, turns);
    CHECK(fabsf(r->s.pos[0]) < 12.0f && fabsf(r->s.pos[1]) < 1.0f && r->s.pos[2] > 60.0f, "and hang between the anchors");

    /* Flying between two hooks: through, not back */
    r = rig(MG_PRESET_FLOW, 0, 0, 100);
    hang(r, 0, -14, 50, 106);
    hang(r, 1, 14, 50, 106);
    r->in.reel_held = 1;
    peak = 0.0f;
    late = 1e9f;
    for (i = 0; i < 150; ++i) {
        hold(r);
        tick(r, 1.0f / 60.0f);
        if (r->s.speed > peak) peak = r->s.speed;
        if (r->s.pos[1] > 50.0f && r->s.speed < late) late = r->s.speed;
    }
    CHECK(r->s.pos[1] > 65.0f && late > 0.8f * peak, "passes between the hooks at %.1f of %.1f m/s", late, peak);

    /* Two tight cables without the reel: the body turns around the line between them and calms down */
    r = rig(MG_PRESET_HEAVY, 0, -20, 90);
    hang(r, 0, -10, 0, 100);
    hang(r, 1, 10, 0, 100);
    for (i = 0; i < 60 * 20; ++i) {
        hold(r);
        tick(r, 1.0f / 60.0f);
    }
    CHECK(r->s.speed < 30.0f && r->s.pos[2] < 95.0f && isfinite(r->s.speed), "two cables hold (%.1f m/s)", r->s.speed);
}

static void test_gas(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 500);
    float t = 0.0f, v;
    tick(r, 1.0f / 60.0f);
    CHECK(fabsf(r->s.gas - r->p.gas_tank) < 1e-3f, "starts with a full tank");
    r->in.gas_held = 1;
    r->in.cam_pitch_rad = 0.5f;
    while (r->s.gas > 0.0f && t < 30.0f) {
        tick(r, 1.0f / 60.0f);
        t += 1.0f / 60.0f;
    }
    CHECK(fabsf(t - r->p.gas_tank) < 0.05f && (r->s.events & MG_EVENT_GAS_EMPTY), "a tank lasts %.2f s", t);
    v = r->s.speed;
    CHECK(v > 30.0f && v < r->p.top_speed * 1.15f, "gas reaches a sane speed (%.1f)", v);
    run(r, 0.5f, 60);
    CHECK(r->s.gas == 0.0f && !r->s.gas_on, "an empty tank does not push, nor refill while held");
    r->in.gas_held = 0;
    run(r, 2.35f, 60);
    CHECK(r->s.gas > 1.2f * r->p.gas_refill && r->s.gas < 2.4f * r->p.gas_refill, "refills in the air (%.2f)", r->s.gas);
    /* Direction */
    r = rig(MG_PRESET_FLOW, 0, 0, 500);
    r->in.wish_right = 1.0f;
    r->in.gas_held = r->in.gas_pressed = 1;
    tick(r, 1.0f / 60.0f);
    CHECK((r->s.events & MG_EVENT_GAS_BURST) && r->s.vel[0] > 5.0f && fabsf(r->s.vel[1]) < 0.5f, "gas goes where you steer");
    /* Tapping is not better than the tank allows */
    r = rig(MG_PRESET_FLOW, 0, 0, 5000);
    for (t = 0; t < 600; ++t) {
        r->in.gas_pressed = (int)t % 4 == 0;
        tick(r, 1.0f / 60.0f);
    }
    CHECK(r->s.gas >= 0.0f && hypotf(r->s.vel[0], r->s.vel[1]) <= r->p.top_speed + 1.0f, "tapping gas has the same limits");
    r = rig(MG_PRESET_FLOW, 0, 0, 5000);
    r->p.gas_unlimited = 1;
    r->in.gas_held = 1;
    run(r, 20.0f, 60);
    CHECK(r->s.gas > 0.9f * r->p.gas_tank && r->s.gas_on, "unlimited gas");
}

static void test_ground_and_walls(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 0.5f);
    float top = 0.0f;
    int i;
    add_box(r, 0, 0, -1, 500, 500, 1);
    run(r, 0.5f, 60);
    CHECK(r->s.on_ground && fabsf(r->s.pos[2]) < 0.05f, "stands");
    r->in.wish_forward = 1.0f;
    run(r, 0.6f, 60);
    CHECK(fabsf(r->s.speed - r->p.run_speed) < 0.2f, "runs");
    r->in.jump_pressed = 1;
    tick(r, 1.0f / 60.0f);
    CHECK(r->s.events & MG_EVENT_JUMPED, "jumps");
    r->in.jump_pressed = 0;
    for (i = 0; i < 90; ++i) {
        tick(r, 1.0f / 60.0f);
        if (r->s.pos[2] > top) top = r->s.pos[2];
    }
    CHECK(top > 1.5f && r->s.on_ground, "and lands");
    /* A fast shallow landing slides on, a wall met at an angle turns the flight */
    r = rig(MG_PRESET_FLOW, 0, 0, 2.0f);
    add_box(r, 0, 0, -1, 500, 500, 1);
    r->s.vel[1] = 40.0f;
    r->s.vel[2] = -8.0f;
    run(r, 0.6f, 60);
    CHECK(r->s.phase == MG_SLIDE && r->s.speed > 32.0f, "slides on after a fast landing (%.1f)", r->s.speed);
    r = rig(MG_PRESET_FLOW, 0, 0, 100.0f);
    add_box(r, 0, 60, 100, 200, 10, 100);
    r->s.vel[0] = 28.0f;
    r->s.vel[1] = 28.0f;
    run(r, 1.8f, 60);
    CHECK(r->s.vel[0] > 30.0f && r->s.pos[1] < 50.0f, "bends along a wall (%.1f m/s)", r->s.vel[0]);
    r = rig(MG_PRESET_FLOW, 0, 0, 100.0f);
    add_box(r, 0, 60, 100, 200, 10, 200);
    r->s.vel[1] = 40.0f;
    run(r, 1.4f, 60);
    CHECK(r->s.vel[2] > 8.0f, "runs up a wall met head on (%.1f m/s)", r->s.vel[2]);
    r->in.wish_forward = 1.0f; /* And jumps off it */
    for (i = 0; i < 180 && r->s.wall_near <= 0.0f; ++i) tick(r, 1.0f / 60.0f);
    r->in.jump_pressed = 1;
    tick(r, 1.0f / 60.0f);
    CHECK((r->s.events & MG_EVENT_WALL_KICK) && r->s.vel[1] < -5.0f, "kicks off the wall");
    { /* Thin walls, silly speeds, long frames */
        float fps;
        for (fps = 10.0f; fps < 200.0f; fps *= 1.7f) {
            float help;
            for (help = 0.0f; help < 1.1f; help += 1.0f) {
                r = rig(MG_PRESET_STORM, 0, 0, 100.0f);
                r->p.wall_help = help;
                r->p.top_speed = 120.0f;
                add_box(r, 0, 40, 100, 300, 0.1f, 300);
                r->s.vel[1] = 200.0f;
                r->in.wish_forward = 1.0f;
                run(r, 1.5f, fps);
                CHECK(r->s.pos[1] < 40.0f, "no way through a thin wall at %.0f fps", fps);
            }
        }
    }
}

static void test_frame_rates(void) {
    static const float rates[5] = {20.0f, 30.0f, 60.0f, 144.0f, 0.0f}; /* 0: uneven */
    float end[5][3];
    int i, k;
    for (i = 0; i < 5; ++i) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        float t = 0.0f;
        unsigned seed = 7;
        street(r);
        while (t < 3.0f - 1e-4f) {
            float dt = rates[i] > 0.0f ? 1.0f / rates[i] : 0.0f;
            if (dt <= 0.0f) {
                seed = seed * 1103515245u + 12345u;
                dt = 0.004f + 0.05f * (float)((seed >> 16) & 0xFF) / 255.0f;
            }
            if (t < 1.0f && t + dt > 1.0f + 1e-4f) dt = 1.0f - t; /* Buttons change at the same moment */
            if (t < 2.0f && t + dt > 2.0f + 1e-4f) dt = 2.0f - t;
            dt = fminf(dt, 3.0f - t);
            r->in.hook_held[0] = t < 1.0f - 1e-4f;
            r->in.hook_held[1] = t > 1.0f - 1e-4f && t < 2.0f - 1e-4f;
            r->in.reel_held = 1;
            r->in.wish_forward = 1.0f;
            tick(r, dt);
            t += dt;
        }
        memcpy(end[i], r->s.pos, sizeof(end[i]));
    }
    for (i = 0; i < 5; ++i) {
        float d[3];
        for (k = 0; k < 3; ++k) d[k] = end[i][k] - end[3][k];
        CHECK(end[i][1] > 60.0f && len3(d) < 4.5f, "%.0f fps ends %.2f m from 144 fps after %.0f m", rates[i], len3(d), end[3][1]);
    }
}

static float noise(unsigned* seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return (float)((*seed >> 8) & 0xFFFF) / 65535.0f;
}

static void test_abuse(void) {
    static fl_world_t town;
    int preset, i;
    town.count = pt_build(town.box);
    CHECK(town.count < PT_MAX_BOXES, "the town fits (%d)", town.count);
    for (preset = 0; preset < 3; ++preset) {
        rig_t* r = rig((mg_preset_id_t)preset, 0, -200, 50);
        unsigned seed = 11u + (unsigned)preset;
        float peak = 0.0f;
        int bad = 0;
        r->w = town;
        r->p.gas_unlimited = 1;
        for (i = 0; i < 6000; ++i) { /* Mashes everything */
            if (i % 7 == 0) {
                r->in.hook_held[0] = noise(&seed) > 0.4f;
                r->in.hook_held[1] = noise(&seed) > 0.4f;
                r->in.reel_held = noise(&seed) > 0.4f;
                r->in.gas_held = noise(&seed) > 0.5f;
                r->in.crouch_held = noise(&seed) > 0.8f;
                r->in.wish_forward = noise(&seed) * 2.0f - 1.0f;
                r->in.wish_right = noise(&seed) * 2.0f - 1.0f;
                r->in.cam_yaw_rad += noise(&seed) * 3.0f - 1.5f;
                r->in.cam_pitch_rad = noise(&seed) * 2.0f - 1.0f;
            }
            r->in.gas_pressed = noise(&seed) > 0.8f;
            r->in.jump_pressed = noise(&seed) > 0.9f;
            tick(r, 0.002f + 0.06f * noise(&seed));
            bad += !isfinite(r->s.speed) || !isfinite(len3(r->s.pos));
            if (r->s.speed > peak) peak = r->s.speed;
            if (r->s.pos[2] < -50.0f) {
                r->s.pos[0] = 0;
                r->s.pos[1] = -200;
                r->s.pos[2] = 50;
            }
        }
        CHECK(!bad && peak < 2.0f * r->p.top_speed, "%s: mashing buttons stays sane (peak %.0f m/s)", mg_preset_name((mg_preset_id_t)preset), peak);
    }
    {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        const mg_state_t before = r->s;
        street(r);
        tick(r, 0.0f);
        CHECK(memcmp(before.pos, r->s.pos, sizeof(before.pos)) == 0, "no time, no change");
        tick(r, NAN);
        r->in.wish_forward = NAN;
        r->in.cam_yaw_rad = NAN;
        r->in.cam_pitch_rad = INFINITY;
        r->in.dt_sec = 0.016f;
        r->in.pos[0] = NAN;
        r->in.vel[1] = INFINITY;
        mg_step(&r->p, &r->in, &r->s, &r->s);
        CHECK(isfinite(len3(r->s.pos)) && isfinite(len3(r->s.vel)), "broken input does not spread");
        mg_step(NULL, NULL, NULL, &r->s);
        r->in.raycast = NULL;
        r->in.hook_held[0] = 1;
        r->in.wish_forward = r->in.cam_yaw_rad = r->in.cam_pitch_rad = 0.0f;
        run(r, 0.2f, 60);
        CHECK(isfinite(r->s.speed), "works without a raycast");
    }
}

static const char* const k_styles[FL_STYLES] = {"Holds both, reels", "Left, right, left", "One hook", "Both and gas", "No reel, no gas"};

static void test_flights(void) {
    static fl_world_t town;
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int style, i;
    town.count = pt_build(town.box);
    for (style = 0; style < FL_SWING; ++style) {
        for (i = 0; i < 3; ++i) {
            mg_params_t p;
            fl_result_t r;
            mg_params_defaults(MG_PRESET_FLOW, &p);
            r = fl_fly(&town, &p, (fl_style_t)style, 40.0f, rates[i]);
            CHECK(r.finite && r.inside == 0, "%s at %.0f fps stays outside the walls", k_styles[style], rates[i]);
            CHECK(r.to_speed < 1.5f && r.average > 36.0f && r.low_share < 0.08f && r.crashes <= 2,
                  "%s at %.0f fps: 30 m/s after %.1f s, average %.1f, stalled %.0f%%, %d crashes", k_styles[style], rates[i], r.to_speed,
                  r.average, 100.0f * r.low_share, r.crashes);
        }
    }
    for (i = MG_PRESET_HEAVY; i <= MG_PRESET_STORM; ++i) {
        mg_params_t p;
        fl_result_t r;
        mg_params_defaults((mg_preset_id_t)i, &p);
        r = fl_fly(&town, &p, FL_ALTERNATE, 40.0f, 60.0f);
        CHECK(r.finite && r.inside == 0 && r.average > 0.45f * p.top_speed, "%s average %.1f", mg_preset_name((mg_preset_id_t)i), r.average);
    }
}

static void report(void) {
    static fl_world_t town;
    int preset, style;
    town.count = pt_build(town.box);
    printf("| Preset | Player | To 30 m/s | Average | Peak | Under 12 m/s | On foot | Crashes |\n| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |\n");
    for (preset = 0; preset < 3; ++preset) {
        for (style = 0; style < FL_STYLES; ++style) {
            mg_params_t p;
            fl_result_t r;
            mg_params_defaults((mg_preset_id_t)preset, &p);
            r = fl_fly(&town, &p, (fl_style_t)style, 60.0f, 60.0f);
            printf("| %s | %s | %.1f s | %.0f m/s | %.0f m/s | %.0f%% | %.0f%% | %d |\n", mg_preset_name((mg_preset_id_t)preset), k_styles[style],
                   r.to_speed, r.average, r.peak, 100.0f * r.low_share, 100.0f * r.ground, r.crashes);
        }
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "--report") == 0) {
        report();
        return 0;
    }
    test_settings();
    test_separate_hooks();
    test_hook_modes();
    test_cable();
    test_momentum();
    test_two_cables();
    test_gas();
    test_ground_and_walls();
    test_frame_rates();
    test_abuse();
    test_flights();
    printf("maneuver_gear: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
