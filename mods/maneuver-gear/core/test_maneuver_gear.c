// SPDX-License-Identifier: MIT
/*
 * test_maneuver_gear.c - Tests for maneuver_gear.c. `--report` prints the flight tables of the README, `--earned` only those of Pendulum.
 */
#include "course_run.h"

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

static float heading(const rig_t* r) { return atan2f(-r->s.vel[0], r->s.vel[1]) * 57.29578f; } /* Degrees to the left */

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
        r->in.auto_release = 0;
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
    r->in.auto_release = 0;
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
    r->in.auto_release = 1;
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
    { /* Nimble has little, Heavy the least of the ones to travel with */
        float tank[MG_PRESET_COUNT];
        int i;
        for (i = 0; i < MG_PRESET_COUNT; ++i) {
            mg_params_t p;
            mg_params_defaults((mg_preset_id_t)i, &p);
            tank[i] = p.gas_tank;
        }
        CHECK(tank[MG_PRESET_NIMBLE] < tank[MG_PRESET_HEAVY] && tank[MG_PRESET_HEAVY] < tank[MG_PRESET_FLOW] && tank[MG_PRESET_FLOW] < tank[MG_PRESET_STORM] && tank[MG_PRESET_NIMBLE] >= 1.5f,
              "tanks: Nimble %.1f, Heavy %.1f, Flow %.1f, Storm %.1f s", tank[MG_PRESET_NIMBLE], tank[MG_PRESET_HEAVY], tank[MG_PRESET_FLOW], tank[MG_PRESET_STORM]);
    }
}

/* 0: no gas, 1: tapped as fast as it goes, 2: a push of up to half a second when a burst is ready and no cable holds */
static float gas_flight(mg_preset_id_t preset, int how, float* used) {
    static const float rates[4] = {30.0f, 60.0f, 90.0f, 144.0f};
    static fl_world_t w;
    float sum = 0.0f;
    int i, n;
    w.count = pt_build(w.box);
    *used = 0.0f;
    for (i = 0; i < 4; ++i) {
        fl_pilot_t b = {0};
        mg_params_t p;
        mg_state_t s;
        mg_input_t in = {0};
        const float dt = 1.0f / rates[i];
        const int frames = (int)(40.0f * rates[i]);
        float free_for = 9.0f, held = 0.0f;
        int was = 0;
        mg_params_defaults(preset, &p);
        mg_state_init(&s);
        s.pos[0] = PT_START_X; s.pos[1] = PT_START_Y + 8.0f; s.pos[2] = PT_START_Z + 0.05f;
        b.style = FL_GOOD;
        in.raycast = fl_ray; in.raycast_ctx = &w; in.on_ground = -1; in.dt_sec = dt;
        for (n = 0; n < frames; ++n) {
            const float before = s.gas;
            int gas = 0;
            memcpy(in.pos, s.pos, sizeof(in.pos));
            memcpy(in.vel, s.vel, sizeof(in.vel));
            fl_steer(&b, &p, &s, dt, &in);
            free_for = s.hook[0].phase == MG_HOOK_ATTACHED || s.hook[1].phase == MG_HOOK_ATTACHED ? 0.0f : free_for + dt;
            if (how == 1) gas = fmodf((float)n * dt, 0.16f) < 0.08f;
            if (how == 2) gas = free_for > 0.05f && free_for < 0.9f && held < 0.5f && (was || mg_burst_ready(&p, &s) >= 1.0f) && (s.speed < p.top_speed || s.vel[2] < -5.0f);
            held = gas ? held + dt : 0.0f;
            in.gas_held = gas;
            in.gas_pressed = gas && !was;
            was = gas;
            mg_step(&p, &in, &s, &s);
            in.cam_yaw_rad += s.camera_yaw_delta_rad;
            *used += fmaxf(0.0f, before - s.gas) / 4.0f;
            sum += s.speed / (float)frames / 4.0f;
        }
    }
    return sum;
}

/* Pulse: Flow in everything but gas, which is worth a thought */
static void test_pulse(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    const mg_setting_t* all;
    mg_params_t flow, p;
    int i, n, preset, differ = 0;
    all = mg_settings(&n);
    mg_params_defaults(MG_PRESET_FLOW, &flow);
    mg_params_defaults(MG_PRESET_PULSE, &p);
    for (i = 0; i < n; ++i) differ += mg_setting_get(&flow, &all[i]) != mg_setting_get(&p, &all[i]);
    CHECK(differ == 2 && p.gas_burst > flow.gas_burst && p.burst_wait > flow.burst_wait && p.gas_tank == 8.0f, "Pulse is Flow with other gas (%d settings differ)", differ);
    for (preset = 0; preset < MG_PRESET_PULSE; ++preset) {
        mg_params_defaults((mg_preset_id_t)preset, &p);
        CHECK(p.burst_wait == 0.3f, "%s gives gas as often as ever", mg_preset_name((mg_preset_id_t)preset));
    }
    for (i = 0; i < 3; ++i) {
        const float dt = 1.0f / rates[i];
        rig_t* r = rig(MG_PRESET_PULSE, 0, 0, 5000);
        float speed, gas, t;
        CHECK(mg_burst_ready(&r->p, &r->s) == 1.0f, "ready at the start");
        r->in.wish_forward = 1.0f;
        r->in.gas_held = r->in.gas_pressed = 1;
        tick(r, dt);
        CHECK((r->s.events & MG_EVENT_GAS_BURST) && r->s.vel[1] > 13.0f && mg_burst_ready(&r->p, &r->s) < 0.02f, "one strong burst (%.1f m/s)", r->s.vel[1]);
        r->in.gas_pressed = 0;
        run(r, 1.0f, rates[i]);
        CHECK(r->s.gas_on && r->s.vel[1] > 35.0f, "a push that is held goes on (%.1f m/s)", r->s.vel[1]);
        r->in.gas_held = 0;
        tick(r, dt);
        r->s.vel[1] = 0.0f;
        r->in.wish_forward = 0.0f;
        gas = r->s.gas;
        r->in.gas_held = r->in.gas_pressed = 1;
        tick(r, dt);
        r->in.gas_pressed = 0;
        run(r, 0.5f, rates[i]);
        speed = hypotf(r->s.vel[0], r->s.vel[1]);
        CHECK(!r->s.gas_on && r->s.gas == gas && speed < 0.5f && mg_burst_ready(&r->p, &r->s) > 0.4f && mg_burst_ready(&r->p, &r->s) < 0.6f, "a press too early does nothing and costs nothing (%.2f m/s)", speed);
        run(r, 1.7f, rates[i]);
        CHECK(r->s.gas_on && hypotf(r->s.vel[0], r->s.vel[1]) > 3.0f, "still held, it pushes once the wait is over");
        for (r->in.gas_held = 0, t = 0.0f; t < 3.0f; t += dt) tick(r, dt);
        CHECK(mg_burst_ready(&r->p, &r->s) == 1.0f, "ready again");
        r->in.gas_held = r->in.gas_pressed = 1;
        tick(r, dt);
        CHECK(r->s.events & MG_EVENT_GAS_BURST, "and it comes");
        mg_params_defaults(MG_PRESET_FLOW, &r->p); /* Another preset does not wait for the old one */
        r->in.gas_held = r->in.gas_pressed = 0;
        run(r, 0.35f, rates[i]);
        CHECK(mg_burst_ready(&r->p, &r->s) == 1.0f, "Flow is ready at once");
        r->s.gas = 0.1f;
        CHECK(mg_burst_ready(&r->p, &r->s) == 0.0f, "never without gas");
    }
    {
        float used[3], none = gas_flight(MG_PRESET_PULSE, 0, &used[0]), tap = gas_flight(MG_PRESET_PULSE, 1, &used[1]), timed = gas_flight(MG_PRESET_PULSE, 2, &used[2]);
        CHECK(timed > none + 0.3f && tap < timed + 1.0f && used[2] < used[1], "in the town: %.1f m/s without gas, %.1f tapping (%.1f s of gas), %.1f with timed bursts (%.1f s)", none, tap, used[1], timed, used[2]);
    }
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
    CHECK(r->s.vel[0] > 28.5f && r->s.pos[1] < 50.0f, "bends along a wall (%.1f m/s)", r->s.vel[0]);
    r = rig(MG_PRESET_FLOW, 0, 0, 100.0f);
    add_box(r, 0, 60, 100, 200, 10, 200);
    r->s.vel[1] = 44.0f;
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
    enum { TRIES = 7 };
    static float end[TRIES][5][3];
    int i, k, n, m;
    for (n = 0; n < TRIES; ++n) for (i = 0; i < 5; ++i) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 5.0f * (float)n, 40);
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
        memcpy(end[n][i], r->s.pos, sizeof(end[n][i]));
    }
    for (i = 0; i < 5; ++i) { /* Two places can be equally good, then a hair decides: the middle of the seven flights counts */
        float off[TRIES], middle = 0.0f;
        for (n = 0; n < TRIES; ++n) {
            float d[3];
            for (k = 0; k < 3; ++k) d[k] = end[n][i][k] - end[n][3][k];
            off[n] = len3(d);
            CHECK(end[n][i][1] > 60.0f, "%.0f fps gets on (%.0f m)", rates[i], end[n][i][1]);
        }
        for (n = 0; n < TRIES; ++n) {
            int below = 0;
            for (m = 0; m < TRIES; ++m) below += off[m] < off[n] || (off[m] == off[n] && m < n);
            if (below == TRIES / 2) middle = off[n];
        }
        CHECK(middle < 1.5f, "%.0f fps ends %.2f m from 144 fps", rates[i], middle);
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

static const char* const k_styles[FL_STYLES] = {"Holds both, reels", "Left, right, left", "One hook", "Both and gas", "No reel, no gas",
                                              "Presses both again", "Plays well", "Rides in, flies on", "Automatic", "Automatic and gas"};

/* These never let go of a button: they only fly on with rehook */
static int never_presses(int style) { return style == FL_BOTH || style == FL_ONE || style == FL_GAS; }

static void test_flights(void) {
    static fl_world_t town;
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int style, i;
    town.count = pt_build(town.box);
    for (style = 0; style < FL_AUTO; ++style) {
        if (style == FL_SWING) continue;
        for (i = 0; i < 3; ++i) {
            mg_params_t p;
            fl_result_t r;
            mg_params_defaults(MG_PRESET_FLOW, &p);
            p.rehook = fl_release = never_presses(style);
            r = fl_fly(&town, &p, (fl_style_t)style, 40.0f, rates[i]);
            CHECK((r.refired > 0) == p.rehook, "%s: %d hooks fired without a press", k_styles[style], r.refired);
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

static int hooks_out(const rig_t* r) { return (r->s.hook[0].phase != MG_HOOK_READY) + (r->s.hook[1].phase != MG_HOOK_READY); }

static void press(rig_t* r, int* button, float seconds) {
    *button = 1;
    run(r, seconds, 60);
    *button = 0;
    run(r, 0.1f, 60);
}

static void test_both_button(void) {
    int mode, side;
    for (mode = 0; mode < 3; ++mode) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        const int latches = mode != MG_HOOKS_HOLD;
        street(r);
        r->p.hook_mode = mode;
        r->p.gravity = 4.0f;
        r->in.both_held = 1;
        run(r, 0.6f, 60);
        CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED && r->s.hook[1].phase == MG_HOOK_ATTACHED, "mode %d: one button, both hooks", mode);
        CHECK(r->s.hook[0].anchor[0] < -5.0f && r->s.hook[1].anchor[0] > 5.0f, "mode %d: each on its own side", mode);
        r->in.both_held = 0;
        run(r, 0.1f, 60);
        CHECK(hooks_out(r) == (mode == MG_HOOKS_TOGGLE ? 2 : 0), "mode %d after a long press (%d out)", mode, hooks_out(r));
        if (hooks_out(r)) press(r, &r->in.both_held, 0.1f);
        CHECK(hooks_out(r) == 0, "mode %d: all in", mode);
        press(r, &r->in.both_held, 0.1f); /* A tap */
        run(r, 0.3f, 60);
        CHECK(hooks_out(r) == (latches ? 2 : 0), "mode %d after a tap (%d out)", mode, hooks_out(r));
        press(r, &r->in.both_held, 0.1f);
        CHECK(hooks_out(r) == 0, "mode %d after a second tap", mode);

        for (side = 0; side < 2; ++side) { /* One hook is already out: the shared button adds the other */
            r = rig(MG_PRESET_FLOW, 0, 0, 30);
            street(r);
            r->p.hook_mode = mode;
            r->p.gravity = 4.0f;
            r->in.hook_held[side] = 1;
            run(r, 0.15f, 60);
            if (latches) r->in.hook_held[side] = 0;
            run(r, 0.2f, 60);
            CHECK(hooks_out(r) == 1, "mode %d: one out first", mode);
            r->in.both_held = 1;
            run(r, 0.4f, 60);
            CHECK(hooks_out(r) == 2, "mode %d: both adds the missing one (%d)", mode, hooks_out(r));
            r->in.both_held = 0;
            run(r, 0.1f, 60);
            if (mode != MG_HOOKS_TOGGLE)
                CHECK(r->s.hook[side].phase == MG_HOOK_ATTACHED && r->s.hook[!side].phase == MG_HOOK_READY, "mode %d: the first hook does not drop with it", mode);
            r->in.hook_held[side] = 0;
            run(r, 0.1f, 60);
            if (hooks_out(r)) press(r, &r->in.both_held, 0.1f);
            if (hooks_out(r)) press(r, &r->in.both_held, 0.1f); /* A press that added one, the next takes both */
            CHECK(hooks_out(r) == 0, "mode %d: nothing stays stuck (%d)", mode, hooks_out(r));
        }
    }
    for (side = 0; side < 2; ++side) { /* A wall on one side only */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        int misses = 0, i;
        add_box(r, side ? 25.0f : -25.0f, 100.0f, 40.0f, 10.0f, 100.0f, 80.0f);
        r->in.both_held = 1;
        for (i = 0; i < 30; ++i) {
            tick(r, 1.0f / 60.0f);
            misses += (r->s.hook[!side].events & MG_HOOK_MISSED) != 0;
        }
        CHECK(hooks_out(r) == 2 && r->s.hook[0].anchor[0] * (side ? 1.0f : -1.0f) > 10.0f && r->s.hook[1].anchor[0] * (side ? 1.0f : -1.0f) > 10.0f, "both on the one wall");
        CHECK(misses <= 1, "no string of misses (%d)", misses);
        r->in.both_held = 0;
        run(r, 0.1f, 60);
        CHECK(hooks_out(r) == 0, "and lets go");
    }
    { /* Mashing all three buttons ends with everything in once they are up and the last press is undone */
        unsigned seed = 77u;
        int mode_i, i, stuck = 0;
        for (mode_i = 0; mode_i < 3; ++mode_i) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
            street(r);
            r->p.hook_mode = mode_i;
            for (i = 0; i < 1500; ++i) {
                if (i % 5 == 0) {
                    r->in.hook_held[0] = noise(&seed) > 0.6f;
                    r->in.hook_held[1] = noise(&seed) > 0.6f;
                    r->in.both_held = noise(&seed) > 0.6f;
                }
                tick(r, 1.0f / 60.0f);
                r->s.pos[0] = r->s.pos[1] = 0.0f;
                r->s.pos[2] = 30.0f;
                r->s.vel[0] = r->s.vel[1] = r->s.vel[2] = 0.0f;
            }
            r->in.hook_held[0] = r->in.hook_held[1] = r->in.both_held = 0;
            run(r, 0.1f, 60);
            for (i = 0; i < 2 && r->s.hook[0].wants + r->s.hook[1].wants; ++i) press(r, &r->in.both_held, 0.1f);
            stuck += hooks_out(r);
        }
        CHECK(stuck == 0, "at most two presses take everything in (%d stuck)", stuck);
    }
}

static rig_t* auto_rig(int preset, float x, float y, float z) {
    rig_t* r = rig((mg_preset_id_t)preset, x, y, z);
    r->in.auto_hooks = 1;
    r->in.auto_look = MG_AUTO_LOOK;
    return r;
}

static void test_auto(void) {
    static fl_world_t town;
    int preset, i, k;
    town.count = pt_build(town.box);
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        rig_t* r = auto_rig(preset, PT_START_X, PT_START_Y + 4.0f, PT_START_Z + 0.05f);
        int out = 0;
        r->w = town;
        for (i = 0; i < 240; ++i) { /* Standing, looking all over the place, with the hook buttons down */
            r->in.cam_yaw_rad = (float)i * 0.1f;
            r->in.cam_pitch_rad = sinf((float)i * 0.07f);
            r->in.hook_held[0] = r->in.hook_held[1] = r->in.both_held = r->in.reel_held = i > 120;
            tick(r, 1.0f / 60.0f);
            out += hooks_out(r);
        }
        CHECK(out == 0 && r->s.on_ground && r->s.speed < 0.1f, "%s: looking alone does nothing", name);
        r->in.hook_held[0] = r->in.hook_held[1] = r->in.both_held = r->in.reel_held = 0;
        r->in.cam_yaw_rad = r->in.cam_pitch_rad = 0.0f;
        r->in.jump_pressed = 1; /* A jump on the spot */
        for (i = 0; i < 90; ++i) {
            tick(r, 1.0f / 60.0f);
            r->in.jump_pressed = 0;
            out += hooks_out(r);
        }
        CHECK(out == 0, "%s: a jump without a direction stays a jump", name);
        r->in.wish_forward = 1.0f;
        run(r, 0.3f, 60);
        CHECK(hooks_out(r) == 0 && r->s.on_ground, "%s: running stays running", name);
        r->in.jump_pressed = 1;
        tick(r, 1.0f / 60.0f);
        r->in.jump_pressed = 0;
        for (i = 0; i < 60 && !hooks_out(r); ++i) tick(r, 1.0f / 60.0f);
        if (r->p.precision > 0.5f) { /* Legs first: this jump lands where it should */
            CHECK(i > 40, "%s: a jump that lands needs no hook", name);
            continue;
        }
        CHECK(i < 40 && r->s.auto_flying, "%s: a jump while running starts the flight (%d frames)", name, i);
        run(r, 3.0f, 60);
        CHECK(!r->s.on_ground && r->s.speed > 0.5f * r->p.top_speed, "%s: and it is flying (%.0f m/s)", name, r->s.speed);
        for (i = 0; i < 120 && r->s.hook[0].phase != MG_HOOK_ATTACHED && r->s.hook[1].phase != MG_HOOK_ATTACHED; ++i) tick(r, 1.0f / 60.0f);
        { /* Jump on a cable: it lets go with a hop and leaves the player free for a moment */
            const float up = r->s.vel[2], fast = hypotf(r->s.vel[0], r->s.vel[1]);
            r->in.jump_pressed = 1;
            tick(r, 1.0f / 60.0f);
            r->in.jump_pressed = 0;
            CHECK(hooks_out(r) == 0 && r->s.vel[2] > fmaxf(up, 0.0f) && r->s.vel[2] > 0.5f * r->p.jump_speed, "%s: jump lets go with a hop (%.1f -> %.1f)", name, up, r->s.vel[2]);
            CHECK(hypotf(r->s.vel[0], r->s.vel[1]) > 0.93f * fast, "%s: and keeps the speed", name);
            for (i = 0; i < 20; ++i) {
                tick(r, 1.0f / 60.0f);
                out += hooks_out(r);
            }
            CHECK(out == 0, "%s: no hook during the hop", name);
        }
        run(r, 1.5f, 60);
        r->in.wish_forward = 0.0f; /* Off the stick: everything lets go and stays in */
        run(r, 0.2f, 60);
        for (i = 0; i < 120; ++i) {
            tick(r, 1.0f / 60.0f);
            out += hooks_out(r);
        }
        CHECK(out == 0 && !r->s.auto_flying, "%s: without a direction no hook", name);
        CHECK(hypotf(r->s.vel[0], r->s.vel[1]) < 0.35f * r->p.top_speed, "%s: and the flight brakes (%.0f m/s)", name, hypotf(r->s.vel[0], r->s.vel[1]));
    }
    { /* Pulling back turns the flight round */
        rig_t* r = auto_rig(MG_PRESET_FLOW, 0, -100, 60);
        r->w = town;
        r->s.vel[1] = 35.0f;
        r->in.wish_forward = 1.0f;
        run(r, 1.5f, 60);
        CHECK(r->s.vel[1] > 20.0f, "forward first (%.0f)", r->s.vel[1]);
        r->in.wish_forward = -1.0f;
        run(r, 3.0f, 60);
        CHECK(r->s.vel[1] < -10.0f, "back where the stick points (%.0f)", r->s.vel[1]);
    }
    { /* Open ground: nothing to hook, so it is a run with jumps */
        rig_t* r = auto_rig(MG_PRESET_FLOW, 0, 0, 0.05f);
        int out = 0;
        add_box(r, 0, 0, -1, 900, 900, 1);
        r->in.wish_forward = 1.0f;
        for (i = 0; i < 600; ++i) {
            r->in.jump_pressed = i % 90 == 30;
            tick(r, 1.0f / 60.0f);
            out += hooks_out(r);
        }
        CHECK(out == 0 && r->s.pos[2] > -0.1f && r->s.pos[1] > 60.0f, "nothing to hook: it runs on (%.0f m)", r->s.pos[1]);
    }
    { /* Crouch wins, and switching drops what the other way of flying had out */
        rig_t* r = auto_rig(MG_PRESET_FLOW, 0, -100, 60);
        r->w = town;
        r->s.vel[1] = 35.0f;
        r->in.wish_forward = 1.0f;
        for (i = 0; i < 90 && !hooks_out(r); ++i) tick(r, 1.0f / 60.0f);
        r->in.crouch_held = 1;
        run(r, 0.2f, 60);
        CHECK(hooks_out(r) == 0, "crouch lets go");
        r->in.crouch_held = 0;
        for (i = 0; i < 90 && !hooks_out(r); ++i) tick(r, 1.0f / 60.0f);
        CHECK(hooks_out(r) > 0, "and back");
        r->in.hook_held[0] = 1; /* Held through the switch: not a press */
        tick(r, 1.0f / 60.0f);
        r->in.auto_hooks = 0;
        run(r, 0.1f, 60);
        CHECK(hooks_out(r) == 0, "off drops the hooks");
        r->in.hook_held[0] = 0;
        run(r, 0.1f, 60);
        r->in.hook_held[0] = 1;
        run(r, 0.3f, 60);
        CHECK(r->s.hook[0].phase != MG_HOOK_READY, "then the button works again");
        r->in.auto_hooks = 1;
        r->in.wish_forward = 0.0f;
        run(r, 0.1f, 60);
        CHECK(hooks_out(r) == 0, "on drops the held hook");
    }
    { /* Broken numbers and mashing */
        rig_t* r = auto_rig(MG_PRESET_STORM, 0, -200, 50);
        unsigned seed = 5u;
        int bad = 0;
        float peak = 0.0f;
        r->w = town;
        for (i = 0; i < 6000; ++i) {
            if (i % 9 == 0) {
                r->in.wish_forward = noise(&seed) * 2.0f - 1.0f;
                r->in.wish_right = noise(&seed) * 2.0f - 1.0f;
                r->in.cam_yaw_rad += noise(&seed) * 3.0f - 1.5f;
                r->in.cam_pitch_rad = noise(&seed) * 3.0f - 1.5f;
                r->in.auto_look = i % 63 == 0 ? NAN : noise(&seed) * 3.0f - 1.0f;
                r->in.gas_held = noise(&seed) > 0.5f;
                r->in.crouch_held = noise(&seed) > 0.9f;
                r->in.auto_hooks = noise(&seed) > 0.1f;
                r->in.both_held = noise(&seed) > 0.5f;
            }
            r->in.jump_pressed = noise(&seed) > 0.95f;
            tick(r, 0.002f + 0.06f * noise(&seed));
            for (k = 0; k < 3; ++k) bad += !isfinite(r->s.pos[k]) || !isfinite(r->s.vel[k]);
            bad += !isfinite(r->s.auto_climb) || !isfinite(r->s.auto_yaw);
            peak = fmaxf(peak, r->s.speed);
            if (r->s.pos[2] < -50.0f) {
                r->s.pos[0] = 0;
                r->s.pos[1] = -200;
                r->s.pos[2] = 50;
            }
        }
        CHECK(!bad && peak < 2.0f * r->p.top_speed, "mashing in automatic stays sane (%d, %.0f m/s)", bad, peak);
    }
}

/* The whole course by stick and jump alone, and by where the camera looks */
static void test_auto_flights(void) {
    static fl_world_t town;
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int preset, i, gas;
    town.count = pt_build(town.box);
    for (preset = 0; preset < 3; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        mg_params_t p;
        fl_result_t r, up, down;
        float high[3];
        mg_params_defaults((mg_preset_id_t)preset, &p);
        for (i = 0; i < 3; ++i) {
            for (gas = 0; gas < 2; ++gas) {
                r = fl_fly(&town, &p, gas ? FL_AUTO_GAS : FL_AUTO, 40.0f, rates[i]);
                CHECK(r.finite && r.inside == 0, "%s automatic at %.0f fps stays outside the walls", name, rates[i]);
                CHECK(r.average > (preset == MG_PRESET_HEAVY ? 0.62f : 0.75f) * p.top_speed && r.low_share < 0.08f && r.crashes <= 2, "%s automatic at %.0f fps: average %.1f, stalled %.0f%%, %d crashes",
                      name, rates[i], r.average, 100.0f * r.low_share, r.crashes);
            }
        }
        memset(high, 0, sizeof(high));
        for (i = 0; i < 3; ++i) { /* One flight is a matter of luck */
            down = fl_fly_look(&town, &p, FL_AUTO, 40.0f, rates[i], -35.0f);
            r = fl_fly_look(&town, &p, FL_AUTO, 40.0f, rates[i], 0.0f);
            up = fl_fly_look(&town, &p, FL_AUTO, 40.0f, rates[i], 35.0f);
            high[0] += down.height / 3.0f;
            high[1] += r.height / 3.0f;
            high[2] += up.height / 3.0f;
            CHECK(down.low_share < 0.08f && up.low_share < 0.08f, "%s: no stalls (%.0f%%, %.0f%%)", name, 100.0f * down.low_share, 100.0f * up.low_share);
        }
        CHECK(high[0] < high[1] - 5.0f && high[2] > high[1] + 4.0f, "%s: down %.0f m, level %.0f m, up %.0f m", name, high[0], high[1], high[2]);
    }
}

/* The same moments of the same flight, then a few seconds of looking somewhere: what height costs in speed */
typedef enum trade_look { LOOK_DOWN, LOOK_LEVEL, LOOK_UP, LOOK_UP_THEN_DOWN, LOOK_BOB, LOOKS } trade_look_t;
typedef struct trade { float height, along, speed, energy; } trade_t;

static void look_trade(const fl_world_t* town, int preset, float seconds, trade_t out[LOOKS]) {
    enum { STARTS = 24 };
    int k, look, i;
    memset(out, 0, LOOKS * sizeof(out[0]));
    for (k = 0; k < STARTS; ++k) {
        rig_t* r = rig((mg_preset_id_t)preset, PT_START_X, PT_START_Y + 8.0f, PT_START_Z + 0.05f);
        rig_t begin;
        fl_pilot_t pilot, pilot0;
        memset(&pilot, 0, sizeof(pilot));
        pilot.style = FL_AUTO;
        r->w = *town;
        for (i = 0; i < 360 + 97 * k; ++i) {
            fl_steer(&pilot, &r->p, &r->s, 1.0f / 60.0f, &r->in);
            tick(r, 1.0f / 60.0f);
        }
        begin = *r;
        pilot0 = pilot;
        for (look = 0; look < LOOKS; ++look) {
            const int n = (int)(seconds * 60.0f) + (look == LOOK_UP_THEN_DOWN ? 300 : 0);
            *r = begin;
            pilot = pilot0;
            for (i = 0; i < n; ++i) {
                float deg = look == LOOK_DOWN ? -35.0f : look == LOOK_LEVEL ? 0.0f : 35.0f;
                if (look == LOOK_UP_THEN_DOWN && i >= n - 300) deg = -35.0f;
                if (look == LOOK_BOB) deg = 35.0f * sinf((float)i / 60.0f * 6.28f);
                pilot.pitch = deg / 57.3f;
                fl_steer(&pilot, &r->p, &r->s, 1.0f / 60.0f, &r->in);
                tick(r, 1.0f / 60.0f);
                if (i < n - 60) continue; /* The last second */
                out[look].height += r->s.pos[2] / (60.0f * STARTS);
                out[look].along += hypotf(r->s.vel[0], r->s.vel[1]) / (60.0f * STARTS);
                out[look].speed += r->s.speed / (60.0f * STARTS);
                out[look].energy += (r->p.gravity * r->s.pos[2] + 0.5f * r->s.speed * r->s.speed) / (60.0f * STARTS);
            }
        }
    }
}

static void test_look_trade(void) {
    static fl_world_t town;
    int preset;
    town.count = pt_build(town.box);
    for (preset = 0; preset < 3; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        trade_t t[LOOKS];
        look_trade(&town, preset, 3.0f, t);
        CHECK(t[LOOK_UP].height > t[LOOK_LEVEL].height + 6.0f && t[LOOK_DOWN].height < t[LOOK_LEVEL].height - 2.0f, "%s after 3 s: %.0f, %.0f, %.0f m", name,
              t[LOOK_DOWN].height, t[LOOK_LEVEL].height, t[LOOK_UP].height);
        CHECK(t[LOOK_UP].along < t[LOOK_LEVEL].along - 1.0f, "%s: height costs speed (%.1f, %.1f m/s)", name, t[LOOK_LEVEL].along, t[LOOK_UP].along);
        CHECK(t[LOOK_UP_THEN_DOWN].height < t[LOOK_UP].height - 5.0f, "%s: and is given up again (%.0f, %.0f m)", name, t[LOOK_UP].height, t[LOOK_UP_THEN_DOWN].height);
        CHECK(t[LOOK_BOB].energy < 1.03f * fmaxf(t[LOOK_LEVEL].energy, t[LOOK_UP].energy), "%s: a bobbing camera makes no energy (%.0f, %.0f, %.0f)", name,
              t[LOOK_LEVEL].energy, t[LOOK_UP].energy, t[LOOK_BOB].energy);
    }
}

static void test_look(void) {
    static const float pitches[5] = {-45.0f, -8.0f, 0.0f, 3.0f, 45.0f};
    int i, k, mode;
    for (mode = 0; mode < 4; ++mode) { /* Gas goes where the stick points, tilted by the view: forward, back, right, no stick */
        float up[5];
        for (i = 0; i < 5; ++i) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 50);
            r->in.cam_pitch_rad = pitches[i] / 57.29578f;
            r->in.wish_forward = mode == 0 ? 1.0f : mode == 1 ? -1.0f : 0.0f;
            r->in.wish_right = mode == 2 ? 1.0f : 0.0f;
            r->in.gas_held = r->in.gas_pressed = 1;
            tick(r, 1.0f / 60.0f);
            up[i] = asinf(r->s.gas_dir[2]) * 57.29578f;
            CHECK(r->s.gas_dir[mode == 2 ? 0 : 1] * (mode == 1 ? -1.0f : 1.0f) > 0.65f, "gas still follows the stick (%d, %d)", mode, i);
        }
        CHECK(fabsf(up[0] + 45.0f) < 1.0f && fabsf(up[4] - 45.0f) < 1.0f, "far looks tilt it fully (%.0f, %.0f)", up[0], up[4]);
        CHECK(fabsf(up[1]) < 0.1f && fabsf(up[2]) < 0.1f && fabsf(up[3]) < 0.1f, "small looks boost level (%.1f %.1f %.1f)", up[1], up[2], up[3]);
    }
    { /* No jump anywhere on the way */
        float last = -99.0f, step = 0.0f;
        int falls = 0;
        for (i = -600; i <= 600; ++i) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 50);
            float now;
            r->in.cam_pitch_rad = 0.1f * (float)i / 57.29578f;
            r->in.gas_held = 1;
            tick(r, 1.0f / 60.0f);
            now = asinf(r->s.gas_dir[2]) * 57.29578f;
            if (i > -600) {
                step = fmaxf(step, now - last);
                falls += now < last - 0.01f;
            }
            last = now;
        }
        CHECK(!falls && step < 0.35f, "the tilt grows smoothly (%d, %.2f degrees per 0.1)", falls, step);
    }
    for (mode = 0; mode < 4; ++mode) { /* Looking up and down on its own pushes nothing: hooked by hand, in the air with and without automatic hooks */
        float end[2][3];
        for (k = 0; k < 2; ++k) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 200);
            r->s.vel[1] = 25.0f;
            r->in.wish_forward = 1.0f;
            r->in.auto_hooks = mode == 1;
            r->in.auto_look = 1.0f;
            r->in.reel_held = mode == 3;
            if (mode >= 2) {
                street(r);
                for (i = 0; i < 12; ++i) r->w.box[2 * i].half[2] = r->w.box[2 * i + 1].half[2] = 300.0f;
                r->in.hook_held[0] = r->in.hook_held[1] = 1;
                run(r, 0.4f, 60);
                CHECK(hooks_out(r) == 2, "both hooks out (%d)", hooks_out(r));
            }
            for (i = 0; i < 30; ++i) {
                r->in.cam_pitch_rad = k ? 0.8f * sinf((float)i * 0.3f) : 0.0f;
                tick(r, 1.0f / 60.0f);
            }
            memcpy(end[k], r->s.pos, sizeof(end[k]));
        }
        CHECK(memcmp(end[0], end[1], sizeof(end[0])) == 0, "looking alone does not move the player (%d: %.3f, %.3f m)", mode, end[0][2], end[1][2]);
    }
}

/* ---- One press, one hook ---- */

typedef enum end_how { END_PASSED, END_OPPOSED, END_BLOCKED, END_GONE, END_ABORT, ENDS } end_how_t;
typedef enum press_how { PRESS_HOLD, PRESS_TOGGLE, PRESS_TAP, PRESS_LONG, PRESSES } press_how_t;

static void pinned(rig_t* r, float seconds, int fired[2]) { /* Everything goes on except the movement */
    int i, k, n = (int)(seconds * 60.0f + 0.5f);
    for (i = 0; i < n; ++i) {
        r->s.pos[0] = r->s.pos[1] = 0.0f;
        r->s.pos[2] = 30.0f;
        r->s.vel[0] = r->s.vel[1] = r->s.vel[2] = 0.0f;
        tick(r, 1.0f / 60.0f);
        for (k = 0; k < 2; ++k) fired[k] += (r->s.hook[k].events & MG_HOOK_FIRED) != 0;
    }
}

static void end_cable(rig_t* r, end_how_t how, int side, int fired[2]) { /* By the rules of the core, not by hand */
    mg_hook_t* h = &r->s.hook[side];
    const int boxes = r->w.count;
    int i, k;
    h->time = r->s.hook[!side].time = 0.5f;
    r->in.cable_blocking = how == END_BLOCKED;
    if (how == END_BLOCKED) add_box(r, 0.5f * h->anchor[0], 0.5f * h->anchor[1], 0.5f * (h->anchor[2] + 31.0f), 1.0f, 1.0f, 1.0f);
    if (how == END_GONE) h->anchor[0] *= 0.5f; /* Its wall went away */
    r->in.reel_held = how == END_PASSED || how == END_OPPOSED;
    for (i = 0; i < 40 && !(h->events & MG_HOOK_RELEASED); ++i) {
        r->s.pos[0] = r->s.pos[1] = r->s.vel[1] = r->s.vel[2] = 0.0f;
        r->s.pos[2] = 30.0f;
        r->s.vel[0] = 0.0f;
        if (how == END_PASSED) { /* Flying away from this one, along the other */
            r->s.vel[0] = side ? -20.0f : 20.0f;
            h->ahead = 1;
            h->anchor[1] = r->s.hook[!side].anchor[1] = 0.0f;
            r->s.hook[0].blocked = r->s.hook[1].blocked = 0.0f;
        }
        if (how == END_OPPOSED) { /* One ahead, one behind */
            h->anchor[1] = -30.0f;
            r->s.hook[!side].anchor[1] = 30.0f;
            r->s.hook[0].blocked = r->s.hook[1].blocked = 0.0f;
        }
        r->in.safety_abort = how == END_ABORT;
        tick(r, 1.0f / 60.0f);
        for (k = 0; k < 2; ++k) fired[k] += (r->s.hook[k].events & MG_HOOK_FIRED) != 0;
    }
    r->in.safety_abort = r->in.reel_held = r->in.cable_blocking = 0;
    r->w.count = boxes;
}

static void test_one_press(void) {
    static const char* const ends[ENDS] = {"passed", "opposed", "blocked", "gone", "aborted"};
    static const char* const presses[PRESSES] = {"held", "toggled", "tapped", "long press"};
    int rehook, shared, side, how, by;
    for (rehook = 0; rehook < 2; ++rehook) for (shared = 0; shared < 2; ++shared) for (side = 0; side < 2; ++side)
    for (how = 0; how < ENDS; ++how) for (by = 0; by < PRESSES; ++by) {
        rig_t* r = rig(MG_PRESET_HEAVY, 0, 0, 30); /* The presets that let go by themselves are covered by auto_release below */
        int fired[2] = {0, 0}, ended;
        mg_hook_t kept;
        street(r);
        r->p.aim_assist = 0.75f;
        r->in.auto_release = 1;
        r->p.rehook = rehook;
        r->p.hook_mode = by == PRESS_HOLD ? MG_HOOKS_HOLD : by == PRESS_TOGGLE ? MG_HOOKS_TOGGLE : MG_HOOKS_EITHER;
        if (shared) r->in.both_held = 1;
        else r->in.hook_held[0] = r->in.hook_held[1] = 1;
        pinned(r, 0.1f, fired);
        if (by == PRESS_TOGGLE || by == PRESS_TAP) r->in.both_held = r->in.hook_held[0] = r->in.hook_held[1] = 0;
        pinned(r, 0.5f, fired);
        CHECK(fired[0] == 1 && fired[1] == 1 && r->s.hook[0].phase == MG_HOOK_ATTACHED && r->s.hook[1].phase == MG_HOOK_ATTACHED,
              "%s: both catch once (%d, %d)", presses[by], fired[0], fired[1]);
        fired[0] = fired[1] = 0;
        end_cable(r, (end_how_t)how, side, fired);
        ended = (r->s.hook[side].events & MG_HOOK_RELEASED) != 0;
        CHECK(ended && r->s.hook[side].release == (how <= END_OPPOSED ? MG_RELEASE_PASSED : how == END_BLOCKED ? MG_RELEASE_BLOCKED : how == END_GONE ? MG_RELEASE_GONE : MG_RELEASE_ABORT),
              "side %d %s ends as %s (%s)", side, presses[by], ends[how], mg_release_name(r->s.hook[side].release));
        kept = r->s.hook[!side];
        r->s.hook[!side].normal[1] = 0.0f;
        if (how == END_PASSED || how == END_OPPOSED) r->s.hook[!side].blocked = 0.0f;
        { /* The moved anchor of the other cable has no wall behind it: look at this side alone there */
            int i;
            for (i = 0; i < 60; ++i) {
                if (how <= END_OPPOSED) r->s.hook[!side].blocked = 0.0f;
                pinned(r, 1.0f / 60.0f, fired);
            }
        }
        if (how == END_ABORT) {
            CHECK(!fired[0] && !fired[1], "aborted: nothing comes back by itself");
        } else {
            CHECK((fired[side] > 0) == (rehook != 0), "%s%s, side %d %s, rehook %d: fired %d times by itself", shared ? "both " : "", presses[by], side, ends[how], rehook, fired[side]);
            CHECK(!fired[!side] && kept.phase == MG_HOOK_ATTACHED && r->s.hook[!side].phase == MG_HOOK_ATTACHED, "and the other cable holds on");
        }
        if (rehook) continue;
        fired[0] = fired[1] = 0;
        r->s.hook[!side].blocked = 0.0f;
        r->in.both_held = r->in.hook_held[side] = 0;
        pinned(r, 0.05f, fired);
        if (shared) r->in.both_held = 1;
        else r->in.hook_held[side] = 1;
        pinned(r, 0.1f, fired);
        CHECK(fired[side] == 1 && r->s.hook[side].phase != MG_HOOK_READY, "%s%s, side %d %s: the next press fires it again", shared ? "both " : "", presses[by], side, ends[how]);
    }
    for (by = 0; by < PRESSES; ++by) { /* Nothing in reach yet */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
        const int down = by == PRESS_HOLD || by == PRESS_LONG;
        int fired[2] = {0, 0};
        r->p.hook_mode = by == PRESS_HOLD ? MG_HOOKS_HOLD : by == PRESS_TOGGLE ? MG_HOOKS_TOGGLE : MG_HOOKS_EITHER;
        r->in.hook_held[0] = 1;
        pinned(r, 0.1f, fired);
        r->in.hook_held[0] = down;
        pinned(r, 0.5f, fired);
        street(r);
        pinned(r, 1.0f, fired);
        CHECK(fired[0] == down, "%s with nothing in reach: %s (%d)", presses[by], down ? "waits for the first one" : "is over", fired[0]);
    }
}

static void test_auto_off(void) { /* Automatic hooks chain by themselves, and leave nothing behind */
    static fl_world_t town;
    int preset, mode, held, k, i;
    town.count = pt_build(town.box);
    for (preset = 0; preset < 3; ++preset) for (mode = 0; mode < 3; ++mode) for (held = 0; held < 2; ++held) {
        rig_t* r = rig((mg_preset_id_t)preset, PT_START_X, PT_START_Y + 8.0f, PT_START_Z + 0.05f);
        fl_pilot_t pilot;
        int caught = 0, fired = 0;
        memset(&pilot, 0, sizeof(pilot));
        pilot.style = FL_AUTO;
        r->w = town;
        r->p.hook_mode = mode;
        for (i = 0; i < 600 || (i < 900 && !hooks_out(r)); ++i) {
            fl_steer(&pilot, &r->p, &r->s, 1.0f / 60.0f, &r->in);
            r->in.hook_held[0] = r->in.hook_held[1] = r->in.both_held = held;
            tick(r, 1.0f / 60.0f);
            for (k = 0; k < 2; ++k) caught += (r->s.hook[k].events & MG_HOOK_CAUGHT) != 0;
        }
        CHECK(caught > 3 && hooks_out(r), "%s: automatic hooks chain without rehook (%d)", mg_preset_name((mg_preset_id_t)preset), caught);
        r->in.auto_hooks = 0;
        for (i = 0; i < 180; ++i) {
            tick(r, 1.0f / 60.0f);
            for (k = 0; k < 2; ++k) fired += (r->s.hook[k].events & MG_HOOK_FIRED) != 0;
            fired += i > 0 && hooks_out(r);
        }
        CHECK(!fired, "%s mode %d held %d: switched off, nothing fires any more (%d)", mg_preset_name((mg_preset_id_t)preset), mode, held, fired);
    }
}

/* ---- The pull: to the hook, strongest as it bites ---- */

/* What the reel alone does to the flight in this moment (m/s^2). The rig is left as it was */
static void reel_force(const rig_t* r, float out[3]) {
    int k;
    rig_t with = *r, without = *r;
    with.in.raycast_ctx = &with.w;
    without.in.raycast_ctx = &without.w;
    with.in.reel_held = 1;
    without.in.reel_held = 0;
    tick(&with, 1.0f / 240.0f);
    tick(&without, 1.0f / 240.0f);
    for (k = 0; k < 3; ++k) out[k] = (with.s.vel[k] - without.s.vel[k]) * 240.0f;
}

static float to_hook(const rig_t* r, int side, float dir[3]) {
    float d;
    int k;
    for (k = 0; k < 3; ++k) dir[k] = r->s.hook[side].anchor[k] - r->s.pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
    d = len3(dir);
    for (k = 0; k < 3; ++k) dir[k] /= d;
    return d;
}

static float cosine(const float a[3], const float b[3]) { return (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / fmaxf(len3(a) * len3(b), 1e-6f); }

static void test_pull(void) {
    static const int presets[4] = {MG_PRESET_FLOW, MG_PRESET_HEAVY, MG_PRESET_STORM, MG_PRESET_CUSTOM};
    int i, k, n;
    for (n = 0; n < 4; ++n) {
        const char* name = mg_preset_name((mg_preset_id_t)presets[n]);
        float f[3], dir[3], other[3];
        { /* Slow: straight along the cable. Fast, whichever way it goes: still to the hook, and strongly from the side */
            float worst = 1.0f, weak = 1e9f, side_ = 1e9f;
            for (i = 0; i < 36; ++i) {
                const float a = (float)i * 0.1745f;
                rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 200);
                hang(r, 0, -30.0f, 60.0f, 225.0f);
                r->s.hook[0].length += 20.0f; /* Slack, so that only the reel pulls */
                r->s.hook[0].load = 0.5f;
                r->s.vel[0] = -0.1f * r->p.top_speed * sinf(a);
                r->s.vel[1] = 0.1f * r->p.top_speed * cosf(a);
                reel_force(r, f);
                to_hook(r, 0, dir);
                worst = fminf(worst, cosine(f, dir));
                for (k = 0; k < 3; ++k) r->s.vel[k] *= 10.0f;
                reel_force(r, f);
                weak = fminf(weak, cosine(f, dir) * len3(f));
                if (fabsf(cosine(r->s.vel, dir)) < 0.5f) side_ = fminf(side_, cosine(f, dir) * len3(f));
            }
            CHECK(worst > 0.99f, "%s: slow, it pulls along the cable (%.1f degrees off)", name, acosf(worst) * 57.29578f);
            CHECK(weak > -0.5f && side_ > 0.5f * rig((mg_preset_id_t)presets[n], 0, 0, 0)->p.reel_power, "%s: at top speed it pulls to the hook (%.1f, from the side %.1f m/s2)", name, weak, side_);
        }
        for (i = 0; i < 2; ++i) { /* Standing, it also starts toward a hook lower than the feet */
            rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 0.02f);
            add_box(r, 0, 0, -20, 12, 12, 20);
            run(r, 0.2f, 60);
            hang(r, 0, 0.0f, 60.0f, i ? -8.0f : 6.0f);
            r->in.reel_held = 1;
            for (k = 0; k < 60; ++k) {
                hold(r);
                tick(r, 1.0f / 60.0f);
            }
            CHECK(r->s.pos[1] > 6.0f, "%s: reels off its feet toward a hook %s (%.1f m)", name, i ? "below" : "above", r->s.pos[1]);
        }
        { /* Two cables: to the place between them */
            float between[3];
            rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 200);
            hang(r, 0, -40.0f, 60.0f, 220.0f);
            hang(r, 1, 40.0f, 60.0f, 220.0f);
            r->s.vel[1] = 8.0f;
            r->s.hook[0].load = r->s.hook[1].load = 0.5f;
            reel_force(r, f);
            to_hook(r, 0, dir);
            to_hook(r, 1, other);
            for (k = 0; k < 3; ++k) between[k] = dir[k] + other[k];
            CHECK(cosine(f, between) > 0.99f && fabsf(f[0]) < 0.05f * len3(f), "%s: two cables pull between their hooks (%.1f %.1f %.1f)", name, f[0], f[1], f[2]);
        }
        { /* The bite: a tug that swells and fades without a jolt */
            rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 200);
            float most = 0.0f, late = 0.0f, last = -1.0f, jump = 0.0f, at = 0.0f;
            hang(r, 0, 0.0f, 65.0f, 222.0f);
            for (i = 0; i < 240; ++i) {
                float now;
                reel_force(r, f);
                now = len3(f);
                if (now > most) {
                    most = now;
                    at = (float)i / 240.0f;
                }
                if (last >= 0.0f) jump = fmaxf(jump, fabsf(now - last));
                last = late = now;
                r->s.hook[0].load += 1.0f / 240.0f;
            }
            CHECK(most > 1.4f * late && at > 0.02f && at < 0.15f, "%s: the pull is strongest as it bites (%.0f after %.2f s, later %.0f m/s2)", name, most, at, late);
            CHECK(jump < 0.15f * r->p.reel_power, "%s: and swells smoothly (%.1f m/s2 in 1/240 s)", name, jump);
        }
        for (i = 0; i < 3; ++i) { /* It hauls you there, at every frame rate, even when you come from the side */
            static const float rates[3] = {30.0f, 60.0f, 144.0f};
            rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 200);
            float d0, d = 0.0f, fast = 0.0f, closing = 0.0f, t;
            hang(r, 0, -40.0f, 50.0f, 240.0f);
            d0 = to_hook(r, 0, dir);
            r->s.vel[0] = 0.25f * r->p.top_speed;
            r->s.vel[1] = 0.4f * r->p.top_speed;
            r->in.reel_held = 1;
            for (t = 0.0f; t < 3.5f && r->s.hook[0].phase == MG_HOOK_ATTACHED; t += 1.0f / rates[i]) {
                hold(r);
                tick(r, 1.0f / rates[i]);
                fast = fmaxf(fast, r->s.speed);
                if (r->s.hook[0].phase != MG_HOOK_ATTACHED) break;
                d = to_hook(r, 0, dir);
                if (cosine(r->s.vel, dir) > 0.0f) closing += 1.0f / rates[i];
                if (d < 0.35f * d0) break;
            }
            CHECK(d < (n == 1 ? 0.55f : 0.45f) * d0 && /* Heavy swings by below it */ closing > 0.7f * t, "%s at %.0f fps: hauled from %.0f m to %.0f m, %.0f%% of %.1f s closing", name, rates[i], d0, d, 100.0f * closing / fmaxf(t, 0.01f), t);
            CHECK(fast < 1.25f * fmaxf(r->p.reel_speed, 0.5f * r->p.top_speed), "%s: no faster than the reel (%.1f m/s)", name, fast);
        }
        { /* The stick bends the way there, and does less of it than in free flight */
            float end[3], free_[2];
            for (i = 0; i < 5; ++i) {
                rig_t* r = rig((mg_preset_id_t)presets[n], 0, 0, 200);
                r->s.vel[1] = 0.6f * r->p.top_speed;
                r->in.wish_forward = 1.0f;
                r->in.wish_right = i % 3 == 0 ? 0.0f : 0.7f;
                r->in.reel_held = 1;
                if (i < 3) hang(r, 0, 0.0f, 90.0f, 215.0f);
                if (i == 2) r->in.wish_right = -0.7f;
                for (k = 0; k < 24; ++k) {
                    hold(r);
                    tick(r, 1.0f / 60.0f);
                }
                if (i < 3) end[i] = heading(r);
                else free_[i - 3] = heading(r);
            }
            CHECK(end[1] < end[0] - 1.0f && end[2] > end[0] + 1.0f, "%s: the stick bends a pull (%.1f, %.1f, %.1f degrees)", name, end[2], end[0], end[1]);
            CHECK(fabsf(end[1] - end[0]) < 0.6f * fabsf(free_[1] - free_[0]) && fabsf(end[1]) < 20.0f, "%s: and does not replace it (%.1f degrees, free %.1f)", name, end[1], free_[1]);
        }
    }
    { /* The earlier Flow keeps its even pull */
        rig_t* r = rig(MG_PRESET_GLIDE, 0, 0, 200);
        float a[3], b[3];
        CHECK(r->p.reel_bite == 0.0f && r->p.reel_grip == 0.0f && r->p.cable_steering == 1.0f && r->p.long_pulls == 0.0f, "Glide leaves the new settings out");
        hang(r, 0, 0.0f, 60.0f, 220.0f);
        reel_force(r, a);
        r->s.hook[0].load = 1.0f;
        reel_force(r, b);
        CHECK(fabsf(len3(a) - len3(b)) < 0.1f, "Glide pulls evenly (%.1f, %.1f)", len3(a), len3(b));
    }
}

/* ---- Cables pass through buildings ---- */

typedef enum shape { SHAPE_WALL, SHAPE_CORNER, SHAPE_POCKET, SHAPE_LEDGE, SHAPE_ROOF, SHAPES } shape_t;

static rig_t* behind(int preset, shape_t shape, int hooks, float x) { /* Flying at a building, hooked to the one behind it */
    rig_t* r = rig((mg_preset_id_t)preset, x, shape == SHAPE_ROOF ? 10.0f : 4.0f, shape == SHAPE_ROOF ? 10.0f : 12.0f);
    int k;
    add_box(r, 0, 0, -1, 300, 300, 1);
    if (shape == SHAPE_LEDGE) { /* A wall with a slab sticking out over the player */
        add_box(r, 0, 35, 30, 15, 5, 30);
        add_box(r, 0, 22, 24, 15, 12, 2);
    } else if (shape == SHAPE_ROOF) {
        add_box(r, 0, 20, 30, 25, 25, 2);
    } else {
        add_box(r, 0, 30, 20, 15, 5, 20);
        if (shape != SHAPE_WALL) add_box(r, 20, 20, 20, 5, 15, 20);
        if (shape == SHAPE_POCKET) add_box(r, -20, 20, 20, 5, 15, 20);
    }
    add_box(r, 0, 70, 40, 40, 10, 40);
    r->s.vel[1] = 20.0f;
    r->in.reel_held = 1;
    for (k = 0; k < hooks; ++k) {
        hang(r, k, hooks == 1 ? 0.0f : k ? 12.0f : -12.0f, 60.0f, shape == SHAPE_ROOF ? 60.0f : 30.0f);
        r->s.hook[k].normal[1] = -1.0f;
    }
    return r;
}

static void test_through(void) {
    static const char* const shapes[SHAPES] = {"a wall", "a corner", "a pocket", "a ledge", "a roof"};
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int preset, shape, hooks, i, k, start;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        for (i = 0; i < 3; ++i) for (k = 0; k < 2; ++k) { /* Something in between, for two seconds: on and off, both sides, let it hang */
            rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 30);
            float length;
            int n;
            add_box(r, 0, 70, 40, 40, 10, 40);
            hang(r, 0, -8.0f, 60.0f, 50.0f);
            hang(r, 1, 8.0f, 60.0f, 50.0f);
            r->s.hook[0].normal[1] = r->s.hook[1].normal[1] = -1.0f;
            length = r->s.hook[0].length;
            add_box(r, 0, 30, 40, 30, 1, 40);
            r->in.cable_blocking = k;
            for (n = 0; n < (int)(2.0f * rates[i]); ++n) {
                r->s.pos[0] = r->s.pos[1] = r->s.vel[0] = r->s.vel[1] = r->s.vel[2] = 0.0f;
                r->s.pos[2] = 30.0f;
                tick(r, 1.0f / rates[i]);
            }
            if (k) CHECK(r->s.hook[0].release == MG_RELEASE_BLOCKED && r->s.hook[1].release == MG_RELEASE_BLOCKED && !hooks_out(r), "%s at %.0f fps, off: a building ends both cables", name, rates[i]);
            else CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED && r->s.hook[1].phase == MG_HOOK_ATTACHED && r->s.hook[0].through && fabsf(r->s.hook[0].length - length) < 0.2f && r->s.hook[0].anchor[1] == 60.0f,
                       "%s at %.0f fps, on: both cables stay as they are", name, rates[i]);
            if (!k) { /* The surface itself goes away behind the building */
                r->w.box[0].center[1] += 100.0f;
                run(r, 1.0f, rates[i]);
                CHECK(!hooks_out(r) && r->s.hook[0].release == MG_RELEASE_GONE, "%s: but not without their wall", name);
            }
        }
        for (shape = 0; shape < SHAPES; ++shape) for (hooks = 1; hooks < 3; ++hooks) {
            float still = 0.0f, slowest = 0.0f, shake = 0.0f;
            int inside = 0, stuck = 0;
            for (i = 0; i < 3; ++i) for (start = -1; start < 2; ++start) {
                rig_t* r = behind(preset, (shape_t)shape, hooks, 8.0f * (float)start);
                const float dt = 1.0f / rates[i];
                float t = 0.0f, rest = 0.0f, was = 0.0f, turns = 0.0f;
                while (t < 11.0f) {
                    const float before = r->s.pos[1];
                    float body[3];
                    tick(r, dt);
                    t += dt;
                    memcpy(body, r->s.pos, sizeof(body));
                    body[2] += MG_BODY_HEIGHT;
                    inside += fl_inside(&r->w, body);
                    if (r->s.speed < 1.5f) rest += dt;
                    if ((r->s.pos[1] - before) * was < 0.0f && fabsf(r->s.pos[1] - before) > 0.05f && fabsf(was) > 0.05f) turns += 1.0f; /* Thrown to and fro */
                    was = r->s.pos[1] - before;
                    if (!hooks_out(r) || (t > 0.4f && !r->s.hook[0].through && !r->s.hook[1].through)) break;
                }
                stuck += t >= 11.0f;
                still = fmaxf(still, rest);
                slowest = fmaxf(slowest, t);
                shake = fmaxf(shake, turns);
            }
            CHECK(!inside && !stuck && still < 0.6f && shake < 8.0f, "%s pulled into %s by %d: %d steps inside, %d stuck, %.1f s at rest, %.0f times to and fro, %.1f s to get past it", name, shapes[shape],
                  hooks, inside, stuck, still, shake, slowest);
        }
        for (hooks = 1; hooks < 3; ++hooks) { /* Pressed against it: letting go and jumping off works */
            rig_t* r = behind(preset, SHAPE_LEDGE, hooks, 0.0f);
            for (i = 0; i < 180 && r->s.wall_near <= 0.0f; ++i) tick(r, 1.0f / 60.0f);
            r->in.hook_held[0] = r->in.hook_held[1] = r->in.reel_held = 0;
            tick(r, 1.0f / 60.0f);
            CHECK(!hooks_out(r), "%s: lets go at the wall", name);
            r->in.jump_pressed = 1;
            tick(r, 1.0f / 60.0f);
            CHECK((r->s.events & MG_EVENT_WALL_KICK) && r->s.vel[1] < -3.0f, "%s: and jumps off it (%.1f m/s)", name, r->s.vel[1]);
        }
        for (shape = 0; shape < SHAPES; ++shape) for (i = 0; i < 3; ++i) { /* Automatic: notices it and takes another way */
            rig_t* r = behind(preset, (shape_t)shape, 1, 0.0f);
            float held = 0.0f, t, moved = 0.0f, rest = 0.0f;
            int first = 1, inside = 0;
            const float x = r->s.pos[0], y = r->s.pos[1];
            r->in.hook_held[0] = r->in.reel_held = 0;
            r->in.auto_hooks = r->s.auto_was = r->s.auto_started = r->s.ready = 1;
            r->s.auto_air = r->s.auto_pull = 1.0f;
            r->in.auto_look = MG_AUTO_LOOK;
            r->in.wish_forward = 1.0f;
            for (t = 0.0f; t < 8.0f; t += 1.0f / rates[i]) {
                float body[3];
                r->in.jump_pressed = r->s.on_ground;
                tick(r, 1.0f / rates[i]);
                first &= r->s.hook[0].phase == MG_HOOK_ATTACHED;
                held += first ? 1.0f / rates[i] : 0.0f;
                memcpy(body, r->s.pos, sizeof(body));
                body[2] += MG_BODY_HEIGHT;
                inside += fl_inside(&r->w, body);
                rest = r->s.speed < 3.0f ? rest + 1.0f / rates[i] : 0.0f;
                moved = fmaxf(moved, hypotf(r->s.pos[0] - x, r->s.pos[1] - y));
                if (rest > 1.5f) break;
            }
            CHECK(!inside && held < 3.0f && rest <= 1.5f && moved > fminf(30.0f, 0.8f * r->p.top_speed), "%s automatic, pulled into %s at %.0f fps: held on for %.1f s, %.1f s at rest, %.0f m away", name, shapes[shape], rates[i], held, rest, moved);
        }
    }
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (k = 0; k < 2; ++k) for (start = 0; start < 2; ++start) { /* Nothing cuts it any more, but no cable whirls you round its hook for good */
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        for (i = 0; i < 3; ++i) {
            rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 60);
            float t = 0.0f;
            const float d = start ? 30.0f : 8.0f;
            r->in.auto_release = 1;
            r->p.gravity = 0.0f;
            add_box(r, 0, d + 1.0f, 60, 1, 1, 1);
            r->w.box[r->w.count - 1].center[0] = 0.0f;
            hang(r, k, 0.0f, d, 60.0f + MG_BODY_HEIGHT);
            r->s.hook[k].normal[1] = -1.0f;
            r->in.reel_held = 1;
            r->s.vel[0] = 0.8f * r->p.top_speed;
            while (t < 12.0f && hooks_out(r)) {
                tick(r, 1.0f / rates[i]);
                t += 1.0f / rates[i];
            }
            CHECK(t < 8.0f && r->s.hook[k].release == MG_RELEASE_PASSED, "%s at %.0f fps: whirling round a hook %.0f m away ends (%.1f s, %d)", name, rates[i], d, t, r->s.hook[k].release);
        }
    }
}

/* ---- Automatic hooks pick a place and stay with it ---- */

typedef struct commit { int hooks, stretches; float hooked, both, closing, closed, away, total, average; } commit_t;

static commit_t commitment(const fl_world_t* town, const mg_params_t* p, float fps, float wobble) {
    commit_t c;
    fl_pilot_t pilot;
    rig_t* r = rig(MG_PRESET_FLOW, PT_START_X, PT_START_Y + 8.0f, PT_START_Z + 0.05f);
    float from[2] = {0.0f, 0.0f}, last[2] = {0.0f, 0.0f}, dir[3], sum = 0.0f;
    int i, k, was = 0;
    memset(&c, 0, sizeof(c));
    memset(&pilot, 0, sizeof(pilot));
    pilot.style = FL_AUTO;
    r->w = *town;
    r->p = *p;
    for (i = 0; i < (int)(40.0f * fps); ++i) {
        const float dt = 1.0f / fps;
        int on = 0;
        fl_steer(&pilot, &r->p, &r->s, dt, &r->in);
        r->in.wish_right = wobble * sinf(4.0f * (float)i * dt);
        tick(r, dt);
        r->in.cam_yaw_rad += r->s.camera_yaw_delta_rad;
        for (k = 0; k < 2; ++k) {
            const mg_hook_t* h = &r->s.hook[k];
            if (h->phase == MG_HOOK_ATTACHED) {
                const float d = to_hook(r, k, dir);
                if (h->events & MG_HOOK_CAUGHT) {
                    ++c.hooks;
                    from[k] = d;
                }
                last[k] = d;
                c.closing += cosine(r->s.vel, dir) > 0.0f ? dt : 0.0f;
                c.hooked += dt;
                ++on;
            } else if (from[k] > 0.0f) {
                sum += 1.0f - last[k] / from[k];
                from[k] = 0.0f;
            }
        }
        c.both += on == 2 ? dt : 0.0f;
        if (!on) c.away += dt;
        if (!on && was) ++c.stretches;
        was = on;
        c.total += dt;
        c.average += r->s.speed;
    }
    c.average /= (float)i;
    c.closing /= fmaxf(c.hooked, 0.01f);
    c.closed = sum / (float)(c.hooks ? c.hooks : 1);
    return c;
}

static void test_commitment(void) {
    static fl_world_t town;
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int preset, i;
    town.count = pt_build(town.box);
    for (preset = 0; preset < 3; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        mg_params_t p;
        commit_t many;
        int hooks = 0;
        mg_params_defaults((mg_preset_id_t)preset, &p);
        for (i = 0; i < 3; ++i) {
            const commit_t c = commitment(&town, &p, rates[i], 0.0f);
            const float rate = 60.0f * (float)c.hooks / c.total, each = c.hooked / fmaxf((float)c.hooks, 1.0f);
            hooks += c.hooks;
            CHECK(rate > 20.0f && rate < 70.0f && each > 0.45f, "%s at %.0f fps: %.0f hooks a minute, %.2f s each", name, rates[i], rate, each);
            CHECK(c.closing > 0.93f && c.closed > 0.28f, "%s at %.0f fps: closing %.0f%% of the time, by %.0f%%", name, rates[i], 100.0f * c.closing, 100.0f * c.closed);
            CHECK(c.both < 0.12f * c.total, "%s at %.0f fps: one place at a time (%.0f%% on two)", name, rates[i], 100.0f * c.both / c.total);
            CHECK(c.away > 0.18f * c.total && c.away / (float)(c.stretches ? c.stretches : 1) > 0.22f, "%s at %.0f fps: flies free between them (%.0f%%, %.2f s)", name, rates[i],
                  100.0f * c.away / c.total, c.away / (float)(c.stretches ? c.stretches : 1));
        }
        { /* A hand that is not quite still on the stick changes nothing about that */
            const commit_t c = commitment(&town, &p, 60.0f, 0.3f);
            CHECK(60.0f * (float)c.hooks / c.total < 75.0f && c.closing > 0.93f, "%s with a restless stick: %.0f hooks a minute", name, 60.0f * (float)c.hooks / c.total);
        }
        p.long_pulls = 0.0f;
        many = commitment(&town, &p, 60.0f, 0.0f);
        CHECK((float)hooks / 3.0f < 0.8f * (float)many.hooks, "%s: fewer hooks than without long pulls (%.0f, %d)", name, (float)hooks / 3.0f, many.hooks);
    }
    for (preset = 0; preset < 3; ++preset) { /* At the foot of a tower, pushing into it, looking level or down: it gets away */
        for (i = 0; i < 4; ++i) {
            static const float spots[2][3] = {{184.8f, -261.0f, 1.5708f}, {-207.0f, -270.2f, 0.0f}};
            const float* at = spots[i & 1];
            rig_t* r = auto_rig(preset, at[0], at[1], 0.05f);
            float moved = 0.0f;
            int k;
            r->w = town;
            r->in.wish_forward = 1.0f;
            r->in.cam_yaw_rad = at[2];
            r->in.cam_pitch_rad = i > 1 ? -0.6f : 0.0f;
            for (k = 0; k < 480; ++k) {
                r->in.jump_pressed = r->s.on_ground;
                tick(r, 1.0f / 60.0f);
                moved = fmaxf(moved, fmaxf(r->s.pos[2], hypotf(r->s.pos[0] - at[0], r->s.pos[1] - at[1])));
            }
            CHECK(moved > 7.0f, "%s: not stuck at the foot of a wall (%d, %.1f m)", mg_preset_name((mg_preset_id_t)preset), i, moved);
        }
    }
}

/* ---- Hook steers momentum ---- */

static rig_t* catching(float strength, float speed) { /* Flying ahead with no push, no drag and nothing around */
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 0);
    r->p.gravity = 4.0f;
    r->p.air_resistance = r->p.air_push = r->p.air_steering = r->p.camera_help = 0.0f;
    r->p.top_speed = 120.0f;
    r->s.vel[1] = speed;
    r->in.hook_steer = strength;
    return r;
}

static void catch_now(rig_t* r, int side, float ax, float ay) { /* The hook is about to land there */
    mg_hook_t* h = &r->s.hook[side];
    h->phase = MG_HOOK_FLYING;
    h->wants = h->was_held = 1;
    h->anchor[0] = h->tip[0] = ax;
    h->anchor[1] = h->tip[1] = ay;
    h->anchor[2] = h->tip[2] = r->s.pos[2] + 1.0f;
    r->in.hook_held[side] = 1;
}

static void test_hook_steer(void) {
    static const float rates[5] = {20.0f, 30.0f, 60.0f, 144.0f, 240.0f};
    float turned[5];
    int i, k, preset;
    for (i = 0; i < 5; ++i) { /* Looking 80 degrees to the left */
        rig_t* r = catching(1.0f, 30.0f);
        r->in.cam_yaw_rad = 80.0f / 57.29578f;
        catch_now(r, 0, -60.0f, 60.0f);
        run(r, 0.3f, rates[i]);
        turned[i] = heading(r);
        CHECK(turned[i] > 44.0f && turned[i] < 51.0f && r->s.speed < 30.1f && r->s.speed > 29.0f, "full strength, %.0f fps: %.1f degrees at %.1f m/s", rates[i], turned[i], r->s.speed);
        CHECK(fabsf(turned[i] - turned[0]) < 1.0f, "the same at every frame rate (%.2f, %.2f)", turned[i], turned[0]);
    }
    {
        static const float looks[6] = {0.0f, 20.0f, 60.0f, 80.0f, 178.0f, -80.0f};
        for (i = 0; i < 6; ++i) {
            float got[3], first = 0.0f, most = 0.0f, before;
            for (k = 0; k < 3; ++k) {
                rig_t* r = catching(0.5f * (float)k, 30.0f);
                r->in.cam_yaw_rad = looks[i] / 57.29578f;
                catch_now(r, i == 5, i == 5 ? 60.0f : -60.0f, 60.0f);
                before = 0.0f;
                while (r->s.hook[i == 5].phase != MG_HOOK_READY && r->s.hook[i == 5].time < 0.3f) {
                    tick(r, 1.0f / 60.0f);
                    if (first == 0.0f) first = fabsf(heading(r));
                    most = fmaxf(most, fabsf(heading(r) - before));
                    before = heading(r);
                }
                got[k] = heading(r);
            }
            CHECK(fabsf(got[0]) < 0.5f, "0 turns nothing (%.2f)", got[0]);
            CHECK(fabsf(got[2]) < 51.0f && (looks[i] < 170.0f ? fabsf(got[2] - (looks[i] > 0 ? fminf(looks[i], 50.0f) : fmaxf(looks[i], -50.0f))) < 4.0f : fabsf(got[2]) < 1.0f),
                  "looking %.0f: %.1f degrees at full strength", looks[i], got[2]);
            CHECK(fabsf(got[1] - 0.5f * got[2]) < 2.0f, "half strength is half of it (%.1f of %.1f)", got[1], got[2]);
            CHECK(most < 6.0f, "it eases in: at most %.1f degrees in a frame", most);
        }
    }
    { /* Look left, steer right: halfway, and with the stick alone against the look nothing */
        rig_t* r = catching(1.0f, 30.0f);
        r->in.cam_yaw_rad = 40.0f / 57.29578f;
        r->in.wish_right = 1.0f; /* 50 degrees right of ahead */
        catch_now(r, 0, -60.0f, 60.0f);
        run(r, 0.3f, 60);
        CHECK(fabsf(heading(r) + 5.0f) < 3.0f, "look and stick count the same (%.1f degrees)", heading(r));
        r = catching(1.0f, 30.0f);
        r->in.cam_yaw_rad = 0.7f;
        r->in.wish_forward = -1.0f;
        catch_now(r, 0, -60.0f, 60.0f);
        run(r, 0.3f, 60);
        CHECK(fabsf(heading(r)) < 1.0f, "opposite ways cancel out (%.1f degrees)", heading(r));
    }
    { /* Two at once share one allowance; many in a row turn no faster than it comes back */
        rig_t* r = catching(1.0f, 30.0f);
        float total = 0.0f, was;
        r->in.cam_yaw_rad = 90.0f / 57.29578f;
        catch_now(r, 0, -60.0f, 60.0f);
        catch_now(r, 1, 60.0f, 80.0f);
        run(r, 0.1f, 60);
        r->s.hook[1].phase = MG_HOOK_READY;
        r->s.hook[1].wants = 0;
        catch_now(r, 1, 60.0f, 80.0f);
        run(r, 0.3f, 60);
        CHECK(fabsf(heading(r)) < 62.0f, "two hooks turn no further than one (%.1f degrees)", heading(r));
        r = catching(1.0f, 30.0f);
        was = heading(r);
        for (i = 0; i < 120; ++i) {
            const float ahead = (heading(r) + 90.0f) / 57.29578f, a = (heading(r) + 45.0f) / 57.29578f;
            float d;
            r->in.cam_yaw_rad = ahead; /* Always asks for more */
            if (i % 5 == 0) catch_now(r, 0, r->s.pos[0] - 60.0f * sinf(a), r->s.pos[1] + 60.0f * cosf(a));
            tick(r, 1.0f / 60.0f);
            d = (heading(r) - was) / 57.29578f;
            total += fabsf(atan2f(sinf(d), cosf(d))) * 57.29578f;
            was = heading(r);
        }
        CHECK(total > 60.0f && total < 175.0f, "spamming for 2 s turns %.0f degrees", total);
    }
    { /* Mashing hooks and looking anywhere never makes energy */
        float gain[2];
        for (k = 0; k < 2; ++k) {
            rig_t* r = catching((float)k, 40.0f);
            unsigned seed = 5u;
            float e0, high = 0.0f;
            street(r);
            r->s.pos[2] = 60.0f;
            e0 = r->p.gravity * 60.0f + 800.0f;
            for (i = 0; i < 1800; ++i) {
                if (i % 6 == 0) {
                    r->in.hook_held[0] = noise(&seed) > 0.4f;
                    r->in.hook_held[1] = noise(&seed) > 0.4f;
                    r->in.cam_yaw_rad = noise(&seed) * 6.28f;
                    r->in.cam_pitch_rad = noise(&seed) * 2.0f - 1.0f;
                    r->in.wish_forward = noise(&seed) * 2.0f - 1.0f;
                    r->in.wish_right = noise(&seed) * 2.0f - 1.0f;
                }
                tick(r, 1.0f / 60.0f);
                high = fmaxf(high, r->p.gravity * r->s.pos[2] + 0.5f * r->s.speed * r->s.speed);
            }
            gain[k] = high / e0 - 1.0f;
        }
        CHECK(gain[1] < 0.01f, "no energy from it: %+.2f%% (off: %+.2f%%)", 100.0f * gain[1], 100.0f * gain[0]);
    }
    { /* A broken strength is off, and off is the flight there always was */
        mg_state_t end[2];
        for (k = 0; k < 2; ++k) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
            street(r);
            r->in.hook_steer = k ? NAN : 0.0f;
            r->in.reel_held = r->in.hook_held[0] = r->in.hook_held[1] = 1;
            r->in.cam_yaw_rad = 0.4f;
            run(r, 2.0f, 60);
            end[k] = r->s;
        }
        CHECK(memcmp(end[0].pos, end[1].pos, sizeof(end[0].pos)) == 0, "no number, no turn");
    }
    {
        static fl_world_t town;
        float slow[2] = {0.0f, 0.0f};
        town.count = pt_build(town.box);
        for (preset = 0; preset < 3; ++preset) for (i = 0; i < 3; ++i) for (k = 0; k < 2; ++k) {
            mg_params_t p;
            fl_result_t off, on;
            const float fps = i == 0 ? 30.0f : i == 1 ? 60.0f : 144.0f;
            mg_params_defaults((mg_preset_id_t)preset, &p);
            if (i == 0) slow[k] = 0.0f;
            off = fl_fly_with(&town, &p, k ? FL_AUTO : FL_GOOD, 40.0f, fps, 0.0f, 0.0f);
            on = fl_fly_with(&town, &p, k ? FL_AUTO : FL_GOOD, 40.0f, fps, 0.0f, 1.0f);
            CHECK(on.finite && !on.inside && on.crashes <= 2 && on.peak < fmaxf(1.06f * off.peak, 1.2f * p.top_speed),
                  "%s %s at %.0f fps with full strength: %.1f m/s, was %.1f, peak %.0f, was %.0f, slow %.0f%%", mg_preset_name((mg_preset_id_t)preset), k ? "automatic" : "by hand",
                  fps, on.average, off.average, on.peak, off.peak, 100.0f * on.low_share);
            slow[k] += (on.low_share - off.low_share) / 3.0f; /* One flight can get stuck somewhere by chance */
            if (i == 2) CHECK(slow[k] < 0.15f, "%s %s: slow for %+.0f%% more of the time", mg_preset_name((mg_preset_id_t)preset), k ? "automatic" : "by hand", 100.0f * slow[k]);
        }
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
            p.rehook = fl_release = never_presses(style);
            r = fl_fly(&town, &p, (fl_style_t)style, 60.0f, 60.0f);
            printf("| %s | %s%s | %.1f s | %.0f m/s | %.0f m/s | %.0f%% | %.0f%% | %d |\n", mg_preset_name((mg_preset_id_t)preset), k_styles[style],
                   p.rehook ? ", re-hook on" : "", r.to_speed, r.average, r.peak, 100.0f * r.low_share, 100.0f * r.ground, r.crashes);
        }
    }
    printf("\nAutomatic hooks, the same course with the camera held up or down:\n\n| Preset | Looking | Average height | Average speed | Under 12 m/s |\n| :--- | :--- | ---: | ---: | ---: |\n");
    for (preset = 0; preset < 3; ++preset) {
        for (style = 0; style < 5; ++style) {
            static const float looks[5] = {-35.0f, -20.0f, 0.0f, 20.0f, 35.0f};
            static const char* const names[5] = {"35 degrees down", "20 degrees down", "level", "20 degrees up", "35 degrees up"};
            mg_params_t p;
            fl_result_t r;
            mg_params_defaults((mg_preset_id_t)preset, &p);
            r = fl_fly_look(&town, &p, FL_AUTO, 60.0f, 60.0f, looks[style]);
            printf("| %s | %s | %.0f m | %.0f m/s | %.0f%% |\n", mg_preset_name((mg_preset_id_t)preset), names[style], r.height, r.average, 100.0f * r.low_share);
        }
    }
    printf("\nThe same moments of level flight, 3 s later:\n\n| Preset | Looking | Height | Forward speed | Speed |\n| :--- | :--- | ---: | ---: | ---: |\n");
    for (preset = 0; preset < 3; ++preset) {
        static const char* const names[LOOKS] = {"35 degrees down", "level", "35 degrees up", "3 s up, then 5 s down", "up and down once a second"};
        trade_t t[LOOKS];
        look_trade(&town, preset, 3.0f, t);
        for (style = 0; style < LOOKS; ++style)
            printf("| %s | %s | %.0f m | %.1f m/s | %.1f m/s |\n", mg_preset_name((mg_preset_id_t)preset), names[style], t[style].height, t[style].along, t[style].speed);
    }
}

/* ---- Two hooks, two places ---- */

static float spread_deg(const rig_t* r, const float a[3], const float b[3], float* order) { /* As the player sees them. *order > 0: a is left of b */
    float u[3], v[3];
    int k;
    for (k = 0; k < 3; ++k) {
        u[k] = a[k] - r->s.pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        v[k] = b[k] - r->s.pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
    }
    if (order) *order = v[0] * u[1] - v[1] * u[0];
    return 57.29578f * acosf(fmaxf(-1.0f, fminf(1.0f, (u[0] * v[0] + u[1] * v[1] + u[2] * v[2]) / fmaxf(len3(u) * len3(v), 1e-6f))));
}

typedef enum way_to_press { WAY_BOTH, WAY_TOGETHER, WAY_LEFT_FIRST, WAY_RIGHT_FIRST, WAYS } way_to_press_t;

static void press_two(rig_t* r, way_to_press_t way, float fps) {
    run(r, 0.1f, fps);
    if (way == WAY_BOTH) r->in.both_held = 1;
    if (way == WAY_TOGETHER || way == WAY_LEFT_FIRST) r->in.hook_held[0] = 1;
    if (way == WAY_TOGETHER || way == WAY_RIGHT_FIRST) r->in.hook_held[1] = 1;
    if (way >= WAY_LEFT_FIRST) {
        run(r, 0.25f, fps);
        r->in.hook_held[0] = r->in.hook_held[1] = 1;
    }
    run(r, 2.0f / fps, fps);
}

static void test_spread_places(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    static const char* const ways[WAYS] = {"both button", "left and right", "left, then right", "right, then left"};
    int preset, way, i, k, scene;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (way = 0; way < WAYS; ++way) for (scene = 0; scene < 2; ++scene) for (i = 0; i < 3; ++i) {
        rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 30);
        float order, deg;
        if (scene && preset != MG_PRESET_NIMBLE) street(r); /* Down a street: one on each side */
        else if (scene) for (k = 0; k < 4; ++k) add_box(r, k % 2 ? 15.0f : -15.0f, 20.0f + 40.0f * (float)(k / 2), 40.0f, 10.0f, 10.0f, 80.0f); /* An alley */
        else add_box(r, 0.0f, preset == MG_PRESET_NIMBLE ? 22.0f : 60.0f, 40.0f, 60.0f, 5.0f, 60.0f); /* One wall: two places on it */
        press_two(r, (way_to_press_t)way, rates[i]);
        deg = spread_deg(r, r->s.hook[0].anchor, r->s.hook[1].anchor, &order);
        CHECK(hooks_out(r) == 2 && order > 0.0f && deg > 0.6f * r->p.hook_spread, "%s, %s, %s, %.0f fps: %d out, %.0f deg apart, order %.0f",
              mg_preset_name((mg_preset_id_t)preset), scene ? "street" : "wall", ways[way], rates[i], hooks_out(r), deg, order);
        if (scene)
            CHECK(r->s.hook[0].anchor[0] < -4.5f && r->s.hook[1].anchor[0] > 4.5f, "%s, %s: one on each side of the street (%.0f, %.0f)",
                  mg_preset_name((mg_preset_id_t)preset), ways[way], r->s.hook[0].anchor[0], r->s.hook[1].anchor[0]);
    }
}

static void test_one_place(void) { /* A thin post and nothing else */
    int preset, i, side;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 30);
        int misses = 0, fired = 0, shared = 0;
        r->p.gravity = 0.0f;
        add_box(r, 0.0f, 15.0f, 32.0f, 0.4f, 0.4f, 1.5f);
        for (i = 0; i < 20; ++i) {
            tick(r, 1.0f / 60.0f);
            shared += r->s.hook[0].aim_shared + r->s.hook[1].aim_shared;
        }
        CHECK(shared > 15 && r->s.hook[0].aim_shared + r->s.hook[1].aim_shared == 1, "%s: the markers say there is one place (%d)", mg_preset_name((mg_preset_id_t)preset), shared);
        r->in.both_held = 1;
        for (i = 0; i < 12; ++i) {
            tick(r, 1.0f / 60.0f);
            for (side = 0; side < 2; ++side) {
                misses += (r->s.hook[side].events & MG_HOOK_MISSED) != 0;
                fired += (r->s.hook[side].events & MG_HOOK_FIRED) != 0;
            }
        }
        CHECK(fired == 1 && hooks_out(r) == 1 && misses == 0, "%s: the shared button fires one hook at a post (%d) and does not complain (%d)", mg_preset_name((mg_preset_id_t)preset), fired, misses);

        for (side = 0; side < 2; ++side) { /* A second press on purpose: it says so, waits, and goes as soon as there is a place */
            r = rig((mg_preset_id_t)preset, 0, 0, 30);
            r->p.gravity = 0.0f;
            add_box(r, 0.0f, 15.0f, 32.0f, 0.4f, 0.4f, 1.5f);
            misses = 0;
            r->in.hook_held[side] = 1;
            run(r, 0.3f, 60);
            CHECK(hooks_out(r) == 1, "%s: the first takes the post", mg_preset_name((mg_preset_id_t)preset));
            r->in.hook_held[!side] = 1;
            for (i = 0; i < 12; ++i) {
                tick(r, 1.0f / 60.0f);
                misses += (r->s.hook[!side].events & MG_HOOK_MISSED) != 0;
            }
            CHECK(hooks_out(r) == 1 && misses == 1, "%s: the second does not double up and says so once (%d)", mg_preset_name((mg_preset_id_t)preset), misses);
            add_box(r, side ? -12.0f : 12.0f, 15.0f, 32.0f, 4.0f, 4.0f, 8.0f);
            run(r, 0.15f, 60);
            CHECK(hooks_out(r) == 2, "%s: still held, it takes the first place that turns up", mg_preset_name((mg_preset_id_t)preset));
        }
    }
}

static void test_spread_markers(void) {
    int preset, i, k, scene;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (scene = 0; scene < 3; ++scene) { /* Standing, looking round, flying on */
        rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 30);
        float was[2][3];
        int moves = 0, swaps = 0, both = 0, gone = 0;
        r->p.gravity = 0.0f;
        for (i = 0; i < 9; ++i) add_box(r, i % 3 * 18.0f - 18.0f, 30.0f + 18.0f * (float)(i / 3), 34.0f, 5.0f, 5.0f, 12.0f + 3.0f * (float)(i % 4));
        run(r, 0.3f, 60);
        memset(was, 0, sizeof(was));
        for (i = 0; i < 240; ++i) {
            if (scene == 1) r->in.cam_yaw_rad = 0.25f * sinf((float)i / 60.0f);
            if (scene == 2) r->s.vel[1] = 5.0f, r->s.vel[0] = r->s.vel[2] = 0.0f;
            else memset(r->s.vel, 0, sizeof(r->s.vel));
            tick(r, 1.0f / 60.0f);
            for (k = 0; k < 2; ++k) {
                float d[3];
                const mg_hook_t* h = &r->s.hook[k];
                int c;
                for (c = 0; c < 3; ++c) d[c] = h->aim_point[c] - was[k][c];
                moves += i > 0 && len3(d) > 0.5f;
                memcpy(was[k], h->aim_point, sizeof(was[k]));
                gone += !h->aim_valid;
            }
            if (r->s.hook[0].aim_valid && r->s.hook[1].aim_valid && !r->s.hook[0].aim_shared && !r->s.hook[1].aim_shared) {
                float order, deg = spread_deg(r, r->s.hook[0].aim_point, r->s.hook[1].aim_point, &order);
                ++both;
                swaps += order <= 0.0f || deg < 0.5f * r->p.hook_spread;
            }
        }
        CHECK(both > 200 && swaps == 0 && gone < 20, "%s, scene %d: two places shown in %d of 240 frames, %d on the wrong side, %d gone", mg_preset_name((mg_preset_id_t)preset), scene, both, swaps, gone);
        CHECK(scene ? moves <= 40 : moves == 0, "%s, scene %d: the markers jump %d times in 4 s", mg_preset_name((mg_preset_id_t)preset), scene, moves);
    }
}

static void test_single_nimble(void) { /* One hook at a time goes where the crosshair is, to the bit as without a spread */
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int f, i;
    for (f = 0; f < 3; ++f) {
        static rig_t a, b;
        int same = 1, caught = 0;
        a = *rig(MG_PRESET_NIMBLE, 0, 0, 30);
        street(&a);
        for (i = 0; i < 6; ++i) add_box(&a, i % 2 ? 9.0f : -9.0f, 15.0f + 15.0f * (float)i, 36.0f, 2.0f, 2.0f, 10.0f);
        b = a;
        a.in.raycast_ctx = &a.w;
        b.in.raycast_ctx = &b.w;
        b.p.hook_spread = 0.0f;
        for (i = 0; i < (int)(6.0f * rates[f]); ++i) {
            const float t = (float)i / rates[f];
            const int turn = (int)t & 1;
            rig_t* r;
            for (r = &a; r; r = r == &a ? &b : NULL) {
                r->in.cam_yaw_rad = 0.3f * sinf(2.0f * t);
                r->in.cam_pitch_rad = 0.2f * sinf(3.0f * t);
                r->in.wish_forward = r->in.reel_held = 1;
                r->in.hook_held[turn] = t - (float)(int)t < 0.7f;
                r->in.hook_held[!turn] = 0;
                tick(r, 1.0f / rates[f]);
            }
            same &= !memcmp(a.s.pos, b.s.pos, sizeof(a.s.pos)) && !memcmp(a.s.vel, b.s.vel, sizeof(a.s.vel));
            caught += (a.s.hook[0].events | a.s.hook[1].events) & MG_HOOK_CAUGHT ? 1 : 0;
        }
        CHECK(same && caught >= 3, "Nimble at %.0f fps, one hook at a time: as without the spread (%d hooks)", rates[f], caught);
    }
    for (i = 0; i < 2; ++i) { /* And a marker shows that place beside the two of the pair. No aim assist means the same in every preset */
        rig_t* r = rig(i ? MG_PRESET_FLOW : MG_PRESET_NIMBLE, 0, 0, 30);
        float at[3];
        if (i) r->p.aim_assist = 0.0f;
        add_box(r, 0.0f, 22.0f, 40.0f, 60.0f, 5.0f, 60.0f);
        run(r, 0.2f, 60);
        CHECK(r->s.hook[0].solo_valid && r->s.hook[1].solo_valid && fabsf(r->s.hook[0].solo_point[0]) < 0.3f, "the exact place is known before (%.2f m off)", r->s.hook[0].solo_point[0]);
        CHECK(r->s.hook[0].aim_point[0] < -1.0f && r->s.hook[1].aim_point[0] > 1.0f, "and so are the two of the pair");
        memcpy(at, r->s.hook[0].solo_point, sizeof(at));
        r->in.hook_held[0] = 1;
        tick(r, 1.0f / 60.0f);
        CHECK(fabsf(r->s.hook[0].anchor[0] - at[0]) < 0.3f && fabsf(r->s.hook[0].anchor[2] - at[2]) < 0.5f, "pressed alone the hook goes there");
    }
}

static void test_spread_off(void) { /* 0: the hooks know nothing of each other */
    int preset, k;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        float alone[2][3];
        rig_t* r;
        for (k = 0; k < 3; ++k) {
            r = rig((mg_preset_id_t)preset, 0, 0, 30);
            r->p.hook_spread = 0.0f;
            add_box(r, 0.0f, 22.0f, 40.0f, 60.0f, 5.0f, 60.0f);
            run(r, 0.1f, 60);
            if (k < 2) r->in.hook_held[k] = 1;
            else r->in.both_held = 1;
            tick(r, 1.0f / 60.0f);
            if (k < 2) memcpy(alone[k], r->s.hook[k].anchor, sizeof(alone[k]));
        }
        CHECK(!memcmp(alone[0], r->s.hook[0].anchor, sizeof(alone[0])) && !memcmp(alone[1], r->s.hook[1].anchor, sizeof(alone[1])), "%s without a spread: each hook where it goes alone", mg_preset_name((mg_preset_id_t)preset));
        CHECK(!r->s.hook[0].aim_shared && !r->s.hook[1].aim_shared && !r->s.hook[0].solo_valid, "%s without a spread: nothing shared", mg_preset_name((mg_preset_id_t)preset));
    }
}

/* Between two hooks far apart: held in the middle, or to either side with the stick or by letting one go */
static void test_between_two(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    enum { MIDDLE, STICK_LEFT, STICK_RIGHT, LET_GO_RIGHT, LET_GO_LEFT, HOWS };
    float x[3][HOWS];
    int f, how;
    for (f = 0; f < 3; ++f) for (how = 0; how < HOWS; ++how) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        int kept;
        street(r);
        r->s.vel[1] = 20.0f;
        hang(r, 0, -15.0f, 60.0f, 60.0f);
        hang(r, 1, 15.0f, 60.0f, 60.0f);
        r->in.reel_held = 1;
        r->in.wish_right = how == STICK_LEFT ? -1.0f : how == STICK_RIGHT ? 1.0f : 0.0f;
        run(r, 0.4f, rates[f]);
        kept = r->s.hook[0].phase == MG_HOOK_ATTACHED && r->s.hook[1].phase == MG_HOOK_ATTACHED;
        CHECK(kept, "%.0f fps, %d: neither cable is dropped at once", rates[f], how);
        if (how == LET_GO_RIGHT) r->in.hook_held[1] = 0;
        if (how == LET_GO_LEFT) r->in.hook_held[0] = 0;
        run(r, 0.4f, rates[f]);
        x[f][how] = r->s.pos[0];
    }
    for (f = 0; f < 3; ++f) {
        CHECK(fabsf(x[f][MIDDLE]) < 0.5f, "%.0f fps: through the middle (%.1f m off)", rates[f], x[f][MIDDLE]);
        CHECK(x[f][STICK_LEFT] < -3.0f && x[f][STICK_RIGHT] > 3.0f, "%.0f fps: the stick picks a side (%.1f, %.1f m)", rates[f], x[f][STICK_LEFT], x[f][STICK_RIGHT]);
        CHECK(x[f][LET_GO_RIGHT] < -1.0f && x[f][LET_GO_LEFT] > 1.0f, "%.0f fps: and so does letting one go (%.1f, %.1f m)", rates[f], x[f][LET_GO_RIGHT], x[f][LET_GO_LEFT]);
        for (how = 0; how < HOWS; ++how) CHECK(fabsf(x[f][how] - x[2][how]) < 1.0f, "%.0f fps, %d: %.1f m, %.1f m at 144", rates[f], how, x[f][how], x[2][how]);
    }
}

/* Long flights: with the shared button, and automatic */
static void test_spread_flights(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    static fl_world_t town;
    int preset, f, k, way;
    town.count = pt_build(town.box);
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (way = 0; way < 2; ++way) {
        float two = 0.0f, near = 0.0f, crossed = 0.0f, speed[2] = {0.0f, 0.0f};
        int chained = 0, same = 0, off;
        for (off = 0; off < 2; ++off) for (f = 0; f < 6; ++f) { /* off: without the spread, for the speed */
            rig_t* r = rig((mg_preset_id_t)preset, PT_START_X + 3.0f * (float)f, PT_START_Y + 8.0f, PT_START_Z + 0.05f);
            const float dt = 1.0f / rates[f % 3];
            fl_pilot_t pilot;
            float last[3] = {0.0f, 0.0f, 0.0f}, since = 9.0f, t, up = 1.0f, down = 0.0f;
            memset(&pilot, 0, sizeof(pilot));
            pilot.style = FL_AUTO;
            r->w = town;
            if (preset == MG_PRESET_NIMBLE && !way) { /* The avenue is too wide for it: a narrow street with gaps */
                memset(&r->w, 0, sizeof(r->w));
                for (k = 0; k < 24; ++k) add_box(r, k % 2 ? 11.0f : -11.0f, 20.0f + 36.0f * (float)(k / 2) + (k % 2 ? 9.0f : 0.0f), 20.0f, 6.0f, 12.0f, 20.0f);
                r->s.pos[0] = (float)f - 2.5f;
                r->s.pos[1] = r->s.pos[2] = 0.0f;
            }
            if (off) r->p.hook_spread = 0.0f;
            r->in.cam_yaw_rad = 0.3f * (float)f;
            for (t = 0.0f; t < 20.0f; t += dt) {
                float order, deg;
                fl_steer(&pilot, &r->p, &r->s, dt, &r->in);
                if (!way) { /* Holds the shared button until both are gone, then presses again */
                    r->in.auto_hooks = 0;
                    r->in.reel_held = r->in.auto_release = 1;
                    r->in.jump_pressed = r->s.on_ground;
                    r->in.cam_pitch_rad = r->s.pos[2] < 18.0f ? 0.25f : r->s.pos[2] > 70.0f ? -0.2f : 0.05f;
                    if (down > 0.0f && ((down > 0.05f && !r->s.hook[0].wants && !r->s.hook[1].wants) || down > 1.4f || (down > 0.5f && hooks_out(r) == 0))) down = up = 0.0f;
                    else if (down > 0.0f) down += dt;
                    else if ((up += dt) > 0.2f) down = dt;
                    r->in.both_held = down > 0.0f;
                }
                tick(r, dt);
                speed[off] += r->s.speed * dt / 120.0f;
                since += dt;
                if (off) continue;
                for (k = 0; k < 2; ++k) if (r->s.hook[k].events & MG_HOOK_CAUGHT && since < 1.2f) {
                    ++chained;
                    same += spread_deg(r, r->s.hook[k].anchor, last, NULL) < 10.0f;
                }
                for (k = 0; k < 2; ++k) if (r->s.hook[k].phase == MG_HOOK_ATTACHED) {
                    memcpy(last, r->s.hook[k].anchor, sizeof(last));
                    since = 0.0f;
                }
                if (r->s.hook[0].phase != MG_HOOK_ATTACHED || r->s.hook[1].phase != MG_HOOK_ATTACHED) continue;
                deg = spread_deg(r, r->s.hook[0].anchor, r->s.hook[1].anchor, &order);
                two += dt;
                near += deg < 10.0f ? dt : 0.0f;
                for (k = 0; k < 2; ++k) if (-sinf(r->in.cam_yaw_rad) * (r->s.hook[k].anchor[0] - r->s.pos[0]) + cosf(r->in.cam_yaw_rad) * (r->s.hook[k].anchor[1] - r->s.pos[1]) < 0.0f) order = 1.0f;
                crossed += order < 0.0f ? dt : 0.0f;
            }
        }
        if (!way) {
            CHECK(two > 15.0f && near < 0.03f * two, "%s: %.1f s on both, close together %.1f s", mg_preset_name((mg_preset_id_t)preset), two, near);
            CHECK(crossed < 0.1f * two, "%s: %.1f s on both, crossed %.1f s", mg_preset_name((mg_preset_id_t)preset), two, crossed);
        } else {
            CHECK(chained >= 10 && same * 10 <= chained, "%s automatic: %d of %d hooks to where the last one was", mg_preset_name((mg_preset_id_t)preset), same, chained);
        }
        CHECK(speed[0] < 1.06f * speed[1], "%s %s: no faster than without the spread (%.1f, %.1f m/s)", mg_preset_name((mg_preset_id_t)preset), way ? "automatic" : "on both", speed[0], speed[1]);
    }
}

/* ---- Cables that stay until the player lets go ---- */

typedef enum stay { STAY_FAST, STAY_SLOW, STAY_ROUND, STAY_CROSS, STAY_OPPOSED, STAY_AT_HOOK, STAY_WALL, STAYS } stay_t;

static rig_t* stay(int preset, stay_t how, int release) { /* Reeling, on the way past one hook or two */
    rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 100);
    r->in.reel_held = 1;
    r->in.auto_release = release;
    r->s.vel[1] = how == STAY_FAST ? 45.0f : how == STAY_SLOW ? 20.0f : how == STAY_ROUND || how == STAY_AT_HOOK ? 0.0f : 30.0f;
    if (how == STAY_ROUND) r->s.vel[0] = 35.0f;
    if (how == STAY_WALL) {
        add_box(r, 0, 60, 100, 15, 10, 100);
        hang(r, 0, -5, 50, 115);
        r->s.hook[0].normal[1] = -1.0f;
    } else if (how == STAY_CROSS) {
        hang(r, 0, 12, 50, 115);
        hang(r, 1, -12, 60, 115);
    } else if (how == STAY_OPPOSED) {
        hang(r, 0, -6, 50, 115);
        hang(r, 1, 6, -50, 115);
    } else if (how == STAY_AT_HOOK) {
        hang(r, 0, 0, 2, 105);
    } else {
        hang(r, 0, how == STAY_ROUND ? 0.0f : -8.0f, how == STAY_ROUND ? 25.0f : 50.0f, how == STAY_ROUND ? 103.0f : 112.0f);
    }
    return r;
}

static void test_stay(void) {
    static const char* const names[STAYS] = {"fast past a hook", "slowly past a hook", "round a hook", "past two crossed ones", "between two", "at the hook", "past a hook on a wall"};
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int preset, how, i, k;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (how = 0; how < STAYS; ++how) for (i = 0; i < 3; ++i) {
        rig_t* r = stay(preset, (stay_t)how, 0);
        const int hooks = hooks_out(r);
        const float dt = 1.0f / rates[i], top = fmaxf(r->p.reel_speed, 45.0f);
        float t = 0.0f, best[3] = {0.0f, 0.0f, 0.0f}, whirl = 0.0f, kick = 0.0f;
        int inside = 0;
        while (t < 15.0f) {
            float was[3], body[3], now, d[3], v, along = 0.0f;
            memcpy(was, r->s.vel, sizeof(was));
            if (how != STAY_WALL) hold(r);
            tick(r, dt);
            t += dt;
            now = r->s.speed;
            best[(int)fminf(2.0f, t / 5.0f)] = fmaxf(best[(int)fminf(2.0f, t / 5.0f)], now);
            for (k = 0; k < 3; ++k) was[k] = r->s.vel[k] - was[k];
            if (how != STAY_WALL && r->s.hook[0].slips > 2.0f * dt) kick = fmaxf(kick, len3(was) / dt);
            for (k = 0; k < 3; ++k) body[k] = r->s.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
            for (k = 0; k < 3; ++k) d[k] = r->s.hook[0].anchor[k] - body[k];
            v = len3(d);
            for (k = 0; k < 3; ++k) along += d[k] * r->s.vel[k] / v;
            if (r->s.hook[0].slips > 0.5f && v > 3.0f) whirl = fmaxf(whirl, sqrtf(fmaxf(0.0f, now * now - along * along)) / v);
            inside += fl_inside(&r->w, body);
        }
        CHECK(kick < 2.6f * top + 3.0f * r->p.reel_power + r->p.gravity, "%s, %s at %.0f fps: pulled at %.0f m/s2", mg_preset_name((mg_preset_id_t)preset), names[how], rates[i], kick);
        CHECK(hooks_out(r) == hooks, "%s, %s at %.0f fps: %d of %d cables hold", mg_preset_name((mg_preset_id_t)preset), names[how], rates[i], hooks_out(r), hooks);
        CHECK(!inside && best[0] < 1.2f * top && best[1] < best[0] + 1.5f && best[2] < best[1] + 1.5f && best[2] < 0.92f * best[0], "and no speed builds up (%.1f, %.1f, %.1f m/s)", best[0], best[1], best[2]);
        CHECK(whirl < 6.0f, "%s, %s at %.0f fps: turns at %.1f rad/s round it", mg_preset_name((mg_preset_id_t)preset), names[how], rates[i], whirl);
        r->in.hook_held[0] = r->in.hook_held[1] = 0;
        tick(r, dt);
        CHECK(!hooks_out(r) && r->s.hook[0].release == MG_RELEASE_BUTTON, "and the button always lets go");
    }
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        rig_t* r = stay(preset, STAY_FAST, 1);
        for (i = 0; i < 300 && hooks_out(r); ++i) {
            hold(r);
            tick(r, 1.0f / 60.0f);
        }
        CHECK(r->s.hook[0].release == MG_RELEASE_PASSED, "%s with auto_release: gone once it is past", mg_preset_name((mg_preset_id_t)preset));
    }
    { /* A tapped hook as well: another tap ends it, also in the middle of the swing round */
        rig_t* r = stay(MG_PRESET_FLOW, STAY_FAST, 0);
        r->p.hook_mode = MG_HOOKS_EITHER;
        r->p.auto_reel = 1;
        r->in.reel_held = r->in.hook_held[0] = 0;
        r->s.hook[0].latched = 1;
        for (i = 0; i < 90; ++i) {
            hold(r);
            tick(r, 1.0f / 60.0f);
        }
        CHECK(hooks_out(r) == 1 && r->s.hook[0].slips > 0.0f, "a tapped hook stays");
        r->in.hook_held[0] = 1;
        tick(r, 1.0f / 60.0f);
        CHECK(!hooks_out(r), "until the next tap");
    }
    { /* Automatic hooks let go either way */
        static fl_world_t town;
        fl_result_t r[2];
        mg_params_t p;
        town.count = pt_build(town.box);
        for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
            mg_params_defaults((mg_preset_id_t)preset, &p);
            for (k = 0; k < 2; ++k) {
                fl_release = k;
                r[k] = fl_fly(&town, &p, FL_AUTO, 10.0f, 60.0f);
            }
            fl_release = 0;
            CHECK(memcmp(&r[0], &r[1], sizeof(r[0])) == 0 && r[0].ended[MG_RELEASE_PASSED] > 0, "%s: automatic hooks fly the same", mg_preset_name((mg_preset_id_t)preset));
        }
    }
}

/* ---- Cables that stretch and spring back ---- */

static float stretched(const rig_t* r, int k) {
    const mg_hook_t* h = &r->s.hook[k];
    const float d[3] = {h->anchor[0] - r->s.pos[0], h->anchor[1] - r->s.pos[1], h->anchor[2] - r->s.pos[2] - MG_BODY_HEIGHT};
    return h->phase == MG_HOOK_ATTACHED ? len3(d) - h->length : 0.0f;
}

typedef struct bob { float stretch, low, rebound, settled, energy, top, high, force; int bounces; float z[80]; } bob_t;

/* Falls into a cable at 20 m/s and hangs there for 20 s */
static bob_t bob(int preset, float bounce, float length, float fps, int uneven) {
    static float path[4000];
    rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 100);
    bob_t b;
    const float start = 200.0f + r->p.gravity * 100.0f;
    float t = 0.0f, was = -1.0f;
    int n = 0, i, mark = 0;
    memset(&b, 0, sizeof(b));
    b.low = 1e9f;
    b.high = b.rebound = -1e9f;
    r->in.cable_bounce = bounce;
    r->s.vel[2] = -20.0f;
    hang(r, 0, 0, 0, 101.0f + length);
    while (t < 20.0f && n < 4000) {
        const float dt = uneven ? (n % 7 == 3 ? 0.1f : n % 2 ? 0.02f : 0.008f) : 1.0f / fps;
        const float before = r->s.vel[2];
        hold(r);
        tick(r, dt);
        t += dt;
        b.stretch = fmaxf(b.stretch, stretched(r, 0));
        b.force = fmaxf(b.force, fabsf(r->s.vel[2] - before) / dt);
        b.top = fmaxf(b.top, r->s.speed);
        b.energy = fmaxf(b.energy, 0.5f * r->s.speed * r->s.speed + r->p.gravity * r->s.pos[2] - start);
        if (r->s.pos[2] < b.low) b.low = b.rebound = r->s.pos[2];
        b.rebound = fmaxf(b.rebound, r->s.pos[2]);
        if (was < -0.3f && r->s.vel[2] > 0.3f) ++b.bounces;
        if (fabsf(r->s.vel[2]) > 0.3f) was = r->s.vel[2];
        for (; mark < 80 && t > 0.25f * (float)(mark + 1) - 1e-4f; ++mark) b.z[mark] = r->s.pos[2] - r->s.vel[2] * (t - 0.25f * (float)(mark + 1));
        path[n++] = r->s.pos[2];
    }
    for (i = n - 1; i > 0 && fabsf(path[i] - path[n - 1]) < 0.25f; --i) b.settled = (float)i * 20.0f / (float)n;
    b.rebound -= b.low;
    return b;
}

static void test_bounce(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    int preset, i, k, how;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        const char* name = mg_preset_name((mg_preset_id_t)preset);
        for (k = 0; k < 2; ++k) {
            const float length = k ? 40.0f : 10.0f;
            const bob_t none = bob(preset, 0.0f, length, 60, 0), some = bob(preset, 0.5f, length, 60, 0), full = bob(preset, 1.0f, length, 60, 0), hint = bob(preset, 0.1f, length, 60, 0);
            CHECK(none.stretch < 0.05f && none.rebound < 0.3f, "%s, %.0f m: without bounce it does not stretch (%.2f m, back %.2f m)", name, length, none.stretch, none.rebound);
            CHECK(some.stretch > (k ? 1.8f : 0.8f) && full.stretch > 1.8f * some.stretch && full.stretch < 0.4f * length, "%s, %.0f m: stretches %.1f m at 0.5, %.1f m at 1", name, length, some.stretch, full.stretch);
            CHECK(full.rebound > full.stretch && some.rebound > 0.2f * some.stretch && full.rebound > 2.0f * some.rebound, "and springs back %.1f m, %.1f m", some.rebound, full.rebound);
            CHECK(some.settled < 4.0f && full.settled < 9.0f && some.bounces <= 3 && full.bounces <= 5, "and is calm after %.1f s, %.1f s (%d, %d bounces)", some.settled, full.settled, some.bounces, full.bounces);
            CHECK(some.energy < 0.5f && full.energy < 0.5f && full.top < 21.5f, "and gives back no more than it took (%.1f, %.1f, %.1f m/s)", some.energy, full.energy, full.top);
            CHECK(hint.force < 2.1f * none.force && some.force < 2.0f * none.force && full.force < 2.0f * none.force, "and catches no harder (%.0f, %.0f, %.0f, %.0f m/s2)", none.force, hint.force, some.force, full.force);
            for (how = 1; how < 3; ++how) {
                const bob_t at = how == 1 ? some : full;
                for (i = 0; i < 4; ++i) {
                    const bob_t other = bob(preset, 0.5f * (float)how, length, i < 3 ? rates[i] : 60.0f, i == 3);
                    float off = 0.0f;
                    int m;
                    for (m = 0; m < 80; ++m) off = fmaxf(off, fabsf(other.z[m] - at.z[m]));
                    CHECK(off < 0.7f && other.energy < 0.5f && fabsf(other.settled - at.settled) < 1.0f, "%s, %.0f m, bounce %.1f, rate %d: %.2f m apart", name, length, 0.5f * (float)how, i, off);
                }
            }
        }
        /* One hook or two, reeling, letting out, catching again and again, with the fall broken and more control: never higher or
           faster than the same without the bounce */
        for (how = 0; how < 6; ++how) for (i = 0; i < 3; ++i) {
            float top[2], high[2];
            int inside = 0;
            for (k = 0; k < 2; ++k) {
                rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 60);
                float t = 0.0f;
                add_box(r, 0, 0, 0, 200, 200, 10);
                r->in.cable_bounce = k ? 1.0f : 0.0f;
                r->in.wish_right = how == 4 ? 1.0f : 0.0f;
                r->in.cable_control_extra = r->in.air_control_extra = how == 4 ? 2.0f : 0.0f;
                r->in.fall_brake = how == 5 ? 0.5f : 0.0f;
                r->s.vel[1] = 15.0f;
                r->s.vel[2] = -15.0f;
                hang(r, 0, -10, 25, 100);
                if (how == 1 || how == 3) hang(r, 1, 10, 30, 100);
                top[k] = high[k] = 0.0f;
                while (t < 12.0f) {
                    float body[3];
                    hold(r);
                    r->in.reel_held = (how == 2 || how == 3) && fmodf(t, 2.0f) < 0.8f; /* In time with the bouncing */
                    r->in.crouch_held = how == 2 && fmodf(t, 2.0f) > 1.7f;
                    if (how == 5 && fmodf(t, 1.0f) < 1.0f / rates[i]) { /* A fresh cable every second */
                        hang(r, 0, -10, 25, 100);
                        r->s.hook[0].time = r->s.hook[0].rate = 0.0f;
                        r->s.hook[0].taut = r->s.hook[0].pulled = 0;
                    }
                    tick(r, 1.0f / rates[i]);
                    t += 1.0f / rates[i];
                    top[k] = fmaxf(top[k], r->s.speed);
                    high[k] = fmaxf(high[k], r->s.pos[2] + 0.5f * r->s.speed * r->s.speed / r->p.gravity); /* As high as it could get */
                    memcpy(body, r->s.pos, sizeof(body));
                    body[2] += MG_BODY_HEIGHT;
                    inside += fl_inside(&r->w, body) || r->s.pos[2] < 9.9f || !isfinite(r->s.speed);
                }
            }
            /* A cable without bounce throws away what a catch takes; reeling in time with the bounce keeps some of that */
            CHECK(!inside && top[1] < 1.12f * top[0] + 1.5f && high[1] < (how == 2 || how == 3 ? 1.3f : 1.05f) * high[0] + 1.5f, "%s, way %d at %.0f fps: %.1f m/s, %.1f m, without the bounce %.1f m/s, %.1f m, %d inside", name, how, rates[i], top[1], high[1],
                  top[0], high[0], inside);
        }
    }
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (how = 0; how < 3; ++how) { /* The books: speed and height never hold more than the winch has put in */
        rig_t* r = rig((mg_preset_id_t)preset, 0, 0, 60);
        float start, given = 0.0f, over = -1e9f;
        r->p.pass_width = r->p.reel_grip = 0.0f; /* Then all of it is along the cable */
        r->in.cable_bounce = 1.0f;
        r->s.vel[1] = 15.0f;
        r->s.vel[2] = -15.0f;
        hang(r, 0, -10, 25, 100);
        start = 225.0f + r->p.gravity * 60.0f;
        for (i = 0; i < 240 * 20; ++i) {
            const float t = (float)i / 240.0f;
            float d[3], was[3], along = 0.0f;
            memcpy(was, r->s.pos, sizeof(was));
            hold(r);
            r->in.reel_held = how && fmodf(t, 2.0f) < 0.8f;
            r->in.crouch_held = how == 2 && fmodf(t, 2.0f) > 1.7f;
            for (k = 0; k < 3; ++k) d[k] = r->s.hook[0].anchor[k] - r->s.pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
            tick(r, 1.0f / 240.0f);
            for (k = 0; k < 3; ++k) along += d[k] / len3(d) * (r->s.pos[k] - was[k]);
            if (r->s.hook[0].reeling) given += r->s.hook[0].winch * along;
            over = fmaxf(over, 0.5f * r->s.speed * r->s.speed + r->p.gravity * r->s.pos[2] - start - given);
        }
        CHECK(over < 1.0f + 0.01f * given, "%s, way %d: %.1f more than the %.0f the winch gave", mg_preset_name((mg_preset_id_t)preset), how, over, given);
    }
    { /* 0 and broken values leave the flight as it is */
        static const float odd[5] = {0.0f, -1.0f, NAN, INFINITY, 0.0f};
        float at[5][3], most[2][3];
        for (k = 0; k < 7; ++k) {
            rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 100);
            r->s.vel[1] = 20.0f;
            hang(r, 0, 0, 10, 130);
            r->in.cable_bounce = k < 5 ? odd[k] : k == 5 ? 1.0f : 7.0f;
            for (i = 0; i < 120; ++i) {
                hold(r);
                tick(r, 1.0f / 60.0f);
            }
            memcpy(k < 5 ? at[k] : most[k - 5], r->s.pos, sizeof(at[0]));
        }
        for (k = 1; k < 5; ++k) CHECK(memcmp(at[0], at[k], sizeof(at[0])) == 0, "bounce %g is none", odd[k]);
        CHECK(memcmp(most[0], most[1], sizeof(most[0])) == 0 && memcmp(at[0], most[0], sizeof(at[0])) != 0, "and 7 is 1");
    }
    { /* Through the town, by hand and automatic */
        static fl_world_t town;
        town.count = pt_build(town.box);
        for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (how = 0; how < 2; ++how) {
            mg_params_t p;
            fl_result_t r[2];
            float average[2] = {0.0f, 0.0f}, peak[2] = {0.0f, 0.0f};
            mg_params_defaults((mg_preset_id_t)preset, &p);
            for (k = 0; k < 2; ++k) for (i = 0; i < 3; ++i) {
                fl_bounce = (float)k;
                r[k] = fl_fly(&town, &p, how ? FL_AUTO : FL_GOOD, 20.0f, rates[i]);
                CHECK(r[k].finite && !r[k].inside && r[k].crashes <= 2, "%s bounces through the town outside the walls", mg_preset_name((mg_preset_id_t)preset));
                average[k] += r[k].average / 3.0f;
                peak[k] = fmaxf(peak[k], r[k].peak);
            }
            fl_bounce = 0.0f;
            CHECK(average[1] < 1.08f * average[0] + 1.0f && peak[1] < 1.1f * peak[0], "%s %s: %.1f m/s with the bounce, %.1f without, at most %.0f and %.0f", mg_preset_name((mg_preset_id_t)preset), how ? "automatic" : "by hand",
                  average[1], average[0], peak[1], peak[0]);
        }
    }
}

/* ---- Speed is earned ---- */

typedef struct ebb { float worst; int ticks, given; } ebb_t;

static float either(unsigned* seed) { return 2.0f * noise(seed) - 1.0f; }

static float stored(const mg_params_t* p, const mg_state_t* s) { return 0.5f * (s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1] + s->vel[2] * s->vel[2]) + p->gravity * s->pos[2]; }

/* A player with restless hands and no gas or reel: how much speed and height together ever rise above what they were (m^2/s^2).
   sliders: 0 none, 1 stick at 3 and hook_steer, 2 full bounce, 3 both, 4 a little bounce */
static ebb_t restless(const fl_world_t* town, const mg_params_t* p, int sliders, int blocking, unsigned seed, float fps) {
    ebb_t e = {0.0f, 0, 0};
    mg_state_t s;
    mg_input_t in;
    float t = 0.0f, next = 0.0f, top = 0.0f;
    int i, k, flew = 0;
    memset(&in, 0, sizeof(in));
    mg_state_init(&s);
    s.pos[0] = PT_START_X;
    s.pos[1] = PT_START_Y + 8.0f;
    s.pos[2] = PT_START_Z + 50.0f + 30.0f * either(&seed);
    s.vel[1] = 15.0f + 15.0f * either(&seed);
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)town;
    in.on_ground = -1;
    in.cable_blocking = blocking;
    if (sliders & 1) in.air_control_extra = in.cable_control_extra = in.hook_steer = 2.0f;
    in.cable_bounce = sliders == 4 ? 0.3f : sliders & 2 ? 1.0f : 0.0f;
    for (i = 0; i < (int)(15.0f * fps); ++i) {
        int slack = 1, stood = s.on_ground;
        float now;
        t += 1.0f / fps;
        if (t > next) {
            next = t + 0.9f + 0.7f * either(&seed);
            in.wish_forward = either(&seed);
            in.wish_right = either(&seed);
            in.cam_yaw_rad += 0.8f * either(&seed);
            in.cam_pitch_rad = 0.4f + 0.6f * either(&seed);
            in.hook_held[0] = either(&seed) < 0.2f;
            in.hook_held[1] = either(&seed) < 0.0f;
            in.crouch_held = either(&seed) > 0.7f;
        }
        memcpy(in.pos, s.pos, sizeof(in.pos));
        memcpy(in.vel, s.vel, sizeof(in.vel));
        in.dt_sec = 1.0f / fps;
        mg_step(p, &in, &s, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        now = stored(p, &s);
        for (k = 0; k < 2; ++k) { /* What a stretched cable gives back it has taken before */
            float d[3];
            int j;
            for (j = 0; j < 3; ++j) d[j] = s.hook[k].anchor[j] - s.pos[j] - (j == 2 ? MG_BODY_HEIGHT : 0.0f);
            if (s.hook[k].phase == MG_HOOK_ATTACHED && len3(d) > s.hook[k].length + 0.001f) slack = 0;
        }
        if (stood || s.on_ground || !flew || (s.events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK))) {
            top = now;
            flew = !s.on_ground;
            continue;
        }
        ++e.ticks;
        e.given += now > top + 0.05f;
        e.worst = fmaxf(e.worst, now - top);
        if (slack || in.cable_bounce <= 0.0f) top = fminf(top, now);
    }
    return e;
}

typedef struct tide { float start, top[6], still, off; int swings; } tide_t; /* top: height of each swing above the lowest point (m), still: s until it hangs still */

static tide_t tide(const mg_params_t* p, float length, float deg, float bounce, float fps) {
    rig_t* r = rig(MG_PRESET_FLOW, 0.0f, -length * sinf(deg / 57.29578f), 100.0f - MG_BODY_HEIGHT - length * cosf(deg / 57.29578f));
    const float low = 100.0f - MG_BODY_HEIGHT - length;
    float rose = 0.0f, t;
    tide_t e;
    memset(&e, 0, sizeof(e));
    r->p = *p;
    r->in.cable_bounce = bounce;
    hang(r, 0, 0.0f, 0.0f, 100.0f);
    e.start = r->s.pos[2] - low;
    for (t = 0.0f; t < 240.0f; t += 1.0f / fps) {
        hold(r);
        tick(r, 1.0f / fps);
        if (rose > 0.0f && r->s.vel[2] <= 0.0f && r->s.pos[2] - low > 0.05f) {
            if (e.swings < 6) e.top[e.swings] = r->s.pos[2] - low;
            ++e.swings;
        }
        rose = r->s.vel[2];
        if (r->s.speed > 0.1f) e.still = t;
    }
    e.off = hypotf(r->s.pos[0], r->s.pos[1]);
    return e;
}

/* Average speed through the town, over the three frame rates */
static float town_speed(const fl_world_t* town, const mg_params_t* p, fl_style_t style) {
    return (fl_fly(town, p, style, 40.0f, 30.0f).average + fl_fly(town, p, style, 40.0f, 60.0f).average + fl_fly(town, p, style, 40.0f, 144.0f).average) / 3.0f;
}

static void test_earned(void) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    static fl_world_t town;
    const mg_setting_t* all;
    mg_params_t flow, p;
    int i, n, sliders, blocking, differ = 0, preset;
    town.count = pt_build(town.box);
    all = mg_settings(&n);
    mg_params_defaults(MG_PRESET_FLOW, &flow);
    mg_params_defaults(MG_PRESET_PENDULUM, &p);
    for (i = 0; i < n; ++i) differ += mg_setting_get(&flow, &all[i]) != mg_setting_get(&p, &all[i]);
    CHECK(differ == 2 && p.earned_speed && p.air_resistance < flow.air_resistance, "Pendulum is Flow with other air (%d settings differ)", differ);
    for (preset = 0; preset < MG_PRESET_PENDULUM; ++preset) {
        mg_params_t other;
        mg_params_defaults((mg_preset_id_t)preset, &other);
        CHECK(!other.earned_speed, "%s flies as it did", mg_preset_name((mg_preset_id_t)preset));
    }
    for (sliders = 0; sliders < 5; ++sliders) for (blocking = 0; blocking < 2; ++blocking) for (i = 0; i < 3; ++i) {
        ebb_t sum = {0.0f, 0, 0};
        unsigned seed;
        for (seed = 1; seed <= 4; ++seed) {
            const ebb_t e = restless(&town, &p, sliders, blocking, seed * 7919u, rates[i]);
            sum.worst = fmaxf(sum.worst, e.worst);
            sum.ticks += e.ticks;
            sum.given += e.given;
        }
        CHECK(sum.ticks > (int)(15.0f * rates[i]) && !sum.given, "sliders %d, blocking %d, %.0f fps: %.3f more than there was, in %d of %d steps", sliders, blocking, rates[i], sum.worst, sum.given, sum.ticks);
    }
    CHECK(restless(&town, &flow, 0, 0, 7919u, 60.0f).given > 20, "the same hands do find speed for nothing in Flow");
    for (i = 0; i < 3; ++i) for (sliders = 0; sliders < 3; ++sliders) {
        const float bounce = sliders == 0 ? 0.0f : sliders == 1 ? 0.3f : 1.0f;
        const tide_t e = tide(&p, 30.0f, 80.0f, bounce, rates[i]);
        CHECK(e.still < 200.0f && e.off < 0.5f, "bounce %.1f, %.0f fps: hangs still after %.0f s, %.2f m from under the hook", bounce, rates[i], e.still, e.off);
        if (!sliders) for (n = 1; n < 6; ++n) CHECK(e.top[n] < 0.9f * e.top[n - 1] && e.top[n] > 0.8f * e.top[n - 1], "swing %d: %.1f m after %.1f m", n, e.top[n], e.top[n - 1]);
    }
    for (i = 0; i < 3; ++i) { /* The stick turns and brakes, and does not push */
        rig_t* r = rig(MG_PRESET_PENDULUM, 0, 0, 5000);
        float turned, slow;
        r->s.vel[1] = 20.0f;
        r->in.wish_right = 1.0f;
        run(r, 1.0f, rates[i]);
        turned = -heading(r);
        CHECK(turned > 20.0f && hypotf(r->s.vel[0], r->s.vel[1]) <= 20.0f, "turns %.0f degrees in a second", turned);
        r = rig(MG_PRESET_PENDULUM, 0, 0, 5000);
        r->s.vel[1] = 20.0f;
        r->in.wish_forward = -1.0f;
        run(r, 1.0f, rates[i]);
        slow = r->s.vel[1];
        CHECK(slow < 17.0f, "pulled back it brakes, %.1f m/s left", slow);
        r = rig(MG_PRESET_PENDULUM, 0, 0, 5000); /* Gas is worth what it is in Flow */
        r->in.wish_forward = 1.0f;
        r->in.gas_held = r->in.gas_pressed = 1;
        run(r, 1.0f, rates[i]);
        CHECK(r->s.vel[1] > 25.0f, "gas gives %.1f m/s in a second", r->s.vel[1]);
    }
    {
        const float none = town_speed(&town, &p, FL_SWING), good = town_speed(&town, &p, FL_GOOD), before = town_speed(&town, &flow, FL_GOOD);
        CHECK(good > none + 10.0f && good > 0.85f * before, "in the town: %.0f m/s without gas and reel, %.0f with them, Flow %.0f", none, good, before);
    }
}

static void report_earned(void) {
    static const float lengths[3] = {15.0f, 30.0f, 60.0f};
    static const char* const names[6] = {"Hooks only, no gas or reel", "One side after the other, reel", "Rides every pull in, reel", "Plays well, reel and gas", "Automatic hooks", "Automatic hooks and gas"};
    static const fl_style_t styles[6] = {FL_SWING, FL_ALTERNATE, FL_HAUL, FL_GOOD, FL_AUTO, FL_AUTO_GAS};
    static fl_world_t town;
    mg_params_t flow, p;
    int i, k;
    town.count = pt_build(town.box);
    mg_params_defaults(MG_PRESET_FLOW, &flow);
    mg_params_defaults(MG_PRESET_PENDULUM, &p);
    printf("| Cable | Starts at | The next swings reach | Swings | Hangs still after |\n| ---: | ---: | :--- | ---: | ---: |\n");
    for (i = 0; i < 3; ++i) for (k = 0; k < 2; ++k) {
        const tide_t e = tide(&p, lengths[i], k ? 80.0f : 40.0f, 0.0f, 60.0f);
        printf("| %.0f m | %.1f m | %.1f, %.1f, %.1f, %.1f, %.1f m | %d | %.0f s |\n", lengths[i], e.start, e.top[0], e.top[1], e.top[2], e.top[3], e.top[4], e.swings, e.still);
    }
    printf("\n| Through the town | Pendulum | Flow |\n| :--- | ---: | ---: |\n");
    for (i = 0; i < 6; ++i) printf("| %s | %.0f m/s | %.0f m/s |\n", names[i], town_speed(&town, &p, styles[i]), town_speed(&town, &flow, styles[i]));
}

/* ---- The obstacle course ---- */

typedef struct course_sum { int done, runs, falls, inside, hooks; float time, off, slid, corner, still, split[PC_SPOTS], fell[PC_SPOTS]; } course_sum_t;

static course_sum_t course(mg_preset_id_t preset, int line, int automatic, int blocking, int seeds, float limit) {
    static const float rates[3] = {30.0f, 60.0f, 144.0f};
    static fl_world_t w;
    course_sum_t c;
    mg_params_t p;
    int i, k;
    cr_world(&w);
    memset(&c, 0, sizeof(c));
    mg_params_defaults(preset, &p);
    c.runs = 3 * seeds;
    for (i = 0; i < c.runs; ++i) {
        const cr_result_t r = cr_run(&w, &p, line, automatic, blocking, rates[i % 3], (unsigned)i, limit);
        c.done += r.finished;
        c.falls += r.falls;
        c.inside += r.inside;
        c.hooks += r.hooks;
        c.time += r.time / (float)c.runs;
        c.off += r.off / (float)c.runs;
        c.slid += r.slid / (float)c.runs;
        c.corner += r.corner / (float)c.runs;
        c.still += r.still / (float)c.runs;
        for (k = 0; k < PC_SPOTS; ++k) {
            c.split[k] += r.split[k] / (float)c.runs;
            c.fell[k] += r.fell[k] / (float)c.runs;
        }
    }
    return c;
}

static void test_course(void) {
    static const char* ways[3] = {"by hand", "by hand, the other line", "automatic"};
    static fl_world_t w;
    int k, i;
    cr_world(&w);
    CHECK(w.count < PC_MAX_BOXES, "the course fits its room (%d)", w.count);
    for (k = 0; k < 3; ++k) {
        const course_sum_t n = course(MG_PRESET_NIMBLE, k == 1, k == 2, 0, 4, 90.0f), f = course(MG_PRESET_FLOW, k == 1, k == 2, 0, 2, 60.0f);
        CHECK(n.done == n.runs && n.falls <= 2 * n.runs && n.inside == 0 && n.time < 38.0f, "Nimble %s: %d of %d, %d falls, %.1f s", ways[k], n.done, n.runs, n.falls, n.time);
        CHECK(n.off < 0.9f && n.slid < 0.9f && n.corner < 3.5f && n.still < 1.0f, "Nimble %s: lands %.2f m off, slides %.2f m, %.1f m past the corner, stalls %.1f s", ways[k], n.off, n.slid, n.corner, n.still);
        CHECK(f.done * 2 <= f.runs && f.falls >= f.runs && f.inside == 0, "and Flow is no match for it %s: %d of %d, %d falls", ways[k], f.done, f.runs, f.falls);
    }
    { /* A slower and wilder player gets there too */
        course_sum_t n;
        cr_late = 0.22f;
        cr_sloppy = 0.06f;
        n = course(MG_PRESET_NIMBLE, 0, 0, 0, 4, 120.0f);
        CHECK(n.done >= n.runs - 1 && n.falls <= 3 * n.runs, "Nimble with a slow hand: %d of %d, %d falls", n.done, n.runs, n.falls);
        cr_late = 0.12f;
        cr_sloppy = 0.03f;
    }
    { /* And with cables that let go by themselves */
        course_sum_t n;
        cr_release = 1;
        n = course(MG_PRESET_NIMBLE, 0, 0, 0, 4, 90.0f);
        CHECK(n.done == n.runs && n.falls <= 2 * n.runs && n.time < 35.0f, "Nimble with auto_release: %d of %d, %d falls, %.1f s", n.done, n.runs, n.falls, n.time);
        cr_release = 0;
    }
    { /* Cables through walls are no way round anything */
        const course_sum_t pass = course(MG_PRESET_NIMBLE, 1, 0, 0, 3, 90.0f), cut = course(MG_PRESET_NIMBLE, 1, 0, 1, 3, 90.0f);
        CHECK(cut.done == cut.runs && pass.time > 0.75f * cut.time, "passing cables save little: %.1f s against %.1f s", pass.time, cut.time);
    }
    { /* One long hook does not skip it, whichever way it points */
        int best = 0, yaw, pitch, blocking;
        for (blocking = 0; blocking < 2; ++blocking) for (yaw = 0; yaw < 48; ++yaw) for (pitch = 0; pitch < 6; ++pitch) {
            rig_t* r = rig(MG_PRESET_NIMBLE, 0.0f, 0.0f, 0.02f);
            pc_run_t run;
            memset(&run, 0, sizeof(run));
            r->w = w;
            r->in.raycast = fl_ray;
            r->in.raycast_ctx = &r->w;
            r->in.cable_blocking = blocking;
            r->in.cam_yaw_rad = 0.1309f * (float)yaw;
            r->in.cam_pitch_rad = 0.2f * (float)pitch;
            r->in.wish_forward = 1.0f;
            r->in.hook_held[0] = r->in.reel_held = 1;
            for (i = 0; i < 360; ++i) {
                r->in.jump_pressed = i == 1;
                tick(r, 1.0f / 60.0f);
                if (pc_update(&run, r->s.pos, r->s.on_ground, 1.0f / 60.0f) & PC_FELL) break;
            }
            best = run.at > best ? run.at : best;
        }
        CHECK(best < 2, "one hook from the start reaches platform %d", best);
    }
    for (k = 0; k < 96; ++k) { /* The rings need hooks: legs and gas fall short, held or in bursts, whenever and wherever it points */
        rig_t* r = rig(MG_PRESET_NIMBLE, 19.0f, 64.5f, 16.02f);
        static float far;
        const int when = 6 * (k / 2 % 8), bursts = k & 1;
        if (k == 0) far = 99.0f;
        r->w = w;
        r->in.raycast = fl_ray;
        r->in.raycast_ctx = &r->w;
        r->in.cam_yaw_rad = PC_WEST;
        r->in.cam_pitch_rad = 0.18f * (float)(k / 16);
        r->in.wish_forward = 1.0f;
        for (i = 0; i < 480 && r->s.pos[2] > 4.0f; ++i) {
            const int gas = !r->s.on_ground && r->s.pos[0] < 16.4f - 0.17f * (float)when;
            r->in.jump_pressed = r->s.pos[0] < 16.4f && r->s.on_ground;
            r->in.gas_held = gas && !bursts;
            r->in.gas_pressed = gas && bursts && !r->in.gas_pressed && r->s.gas_wait <= 0.0f;
            tick(r, 1.0f / 60.0f);
            if (r->s.pos[2] > pc_spots[6].pos[2] - 2.0f) far = fminf(far, r->s.pos[0]);
        }
        if (k == 95) CHECK(far > pc_spots[6].pos[0] + pc_spots[6].half[0] + 20.0f, "no hook, no way over the rings: gas ends at x %.1f, the platform begins at %.0f", far, pc_spots[6].pos[0] + pc_spots[6].half[0]);
    }
    { /* The rules: in order, standing on it, and back to the last one after a fall */
        const float start[3] = {0.0f, 0.0f, 0.0f}, off[3] = {0.0f, 5.0f, 1.0f}, deep[3] = {0.0f, 10.0f, PC_LAVA};
        pc_run_t run;
        memset(&run, 0, sizeof(run));
        pc_update(&run, start, 1, 0.1f);
        CHECK(!run.running && run.time == 0.0f, "the clock waits on the start");
        CHECK(!pc_update(&run, pc_spots[PC_SPOTS - 1].pos, 1, 0.1f) && run.at == 0, "the finish counts only after the others");
        pc_update(&run, off, 0, 0.1f);
        CHECK(run.running, "it runs once you leave");
        CHECK(!(pc_update(&run, pc_spots[1].pos, 0, 0.1f) & PC_REACHED), "flying over a platform is not reaching it");
        CHECK((pc_update(&run, pc_spots[1].pos, 1, 0.1f) & PC_REACHED) && run.at == 1, "standing on it is");
        CHECK((pc_update(&run, deep, 0, 0.1f) & PC_FELL) && run.at == 1 && run.falls == 1, "a fall costs a try, not the way so far");
        for (i = 2; i < PC_SPOTS; ++i) k = pc_update(&run, pc_spots[i].pos, 1, 1.0f);
        CHECK((k & PC_FINISHED) && (k & PC_BEST) && run.best > 5.0f && run.best == run.time, "finished, and the best so far (%.1f s)", run.best);
        k = (int)(run.time * 100.0f);
        pc_update(&run, pc_spots[PC_SPOTS - 1].pos, 1, 1.0f);
        CHECK(k == (int)(run.time * 100.0f), "the clock stops at the finish");
        pc_restart(&run);
        CHECK(run.at == 0 && run.falls == 0 && run.time == 0.0f && run.best > 5.0f, "a restart keeps the best time");
    }
    for (k = 0; k < 2; ++k) { /* A ledge the legs alone miss: the hands do the rest, but not up a real wall */
        rig_t* r = rig(MG_PRESET_NIMBLE, 0.0f, 0.0f, 0.02f);
        const float high = k ? 5.0f : 3.2f;
        add_box(r, 0.0f, 0.0f, -1.0f, 60.0f, 60.0f, 1.0f);
        add_box(r, 0.0f, 9.0f, 0.5f * high, 5.0f, 5.0f, 0.5f * high);
        r->in.wish_forward = 1.0f;
        for (i = 0; i < 90; ++i) {
            r->in.jump_pressed = i == 12;
            tick(r, 1.0f / 60.0f);
        }
        CHECK((r->s.pos[2] > high - 0.1f) == !k, "Nimble and a ledge %.1f m high: ends at %.1f m", high, r->s.pos[2]);
    }
}

/* What is drawn, what is solid and what counts as a fall are one height, everywhere on the course */
static void test_lava(void) {
    static fl_world_t w;
    static const float rates[3] = {20.0f, 60.0f, 144.0f}, down[3] = {0.0f, 0.0f, -1.0f};
    const pt_box_t* lava = NULL;
    float high = -99.0f, low = 99.0f;
    int i, k, n = 0, early = 0, missed = 0, saved = 0, lost = 0, preset, two;
    cr_world(&w);
    for (i = 0; i < w.count; ++i) if (w.box[i].kind == PT_LAVA) { lava = &w.box[i]; ++n; }
    CHECK(n == 1 && lava->center[2] + lava->half[2] == PC_LAVA, "one lava, its top where a fall ends");
    for (i = 0; i < w.count; ++i) {
        const pt_box_t* b = &w.box[i];
        const float top = b->center[2] + b->half[2], bottom = b->center[2] - b->half[2];
        if (b == lava) continue;
        CHECK(top > PC_LAVA + 15.0f && (bottom < PC_LAVA || bottom > PC_LAVA + 15.0f), "box %d stands in the lava or is well above it (%.1f to %.1f)", i, bottom, top);
        CHECK(fabsf(b->center[0] - lava->center[0]) + b->half[0] < lava->half[0] - 100.0f && fabsf(b->center[1] - lava->center[1]) + b->half[1] < lava->half[1] - 100.0f, "and far from its edges");
    }
    for (k = 0; k < 3; ++k) for (i = 0; i < 80; ++i) { /* Dropped all over it, slowly and at 90 m/s */
        const float x = -120.0f + 25.0f * (float)(i % 10), y = -30.0f + 20.0f * (float)(i / 10);
        rig_t* r = rig(MG_PRESET_NIMBLE, x, y, -12.0f);
        pc_run_t run;
        mg_ray_hit_t hit;
        const float from[3] = {x, y, -12.0f};
        int f, fell = 0;
        if (!fl_ray(from, down, 30.0f, &hit, &w) || hit.point[2] > PC_LAVA + 0.01f) continue; /* Inside a wall */
        memset(&run, 0, sizeof(run));
        run.at = i % PC_SPOTS;
        r->w = w;
        r->in.raycast_ctx = &r->w;
        r->s.vel[2] = i & 1 ? -90.0f : -1.0f;
        for (f = 0; f < 200 && !fell; ++f) {
            tick(r, 1.0f / rates[k]);
            fell = pc_update(&run, r->s.pos, r->s.on_ground, 1.0f / rates[k]) & PC_FELL;
            if (!fell && r->s.pos[2] <= hit.point[2] + 0.01f) ++missed;
        }
        if (!fell) ++missed;
        else if (r->s.pos[2] > hit.point[2] + 0.1f) ++early;
        high = fmaxf(high, r->s.pos[2]);
        low = fminf(low, r->s.pos[2]);
    }
    CHECK(!early && !missed && low > PC_LAVA - 0.1f, "falls end on the lava you see: feet %.2f to %.2f, lava %.2f (%d early, %d missed)", low, high, PC_LAVA, early, missed);
    /* Late hooks: down past where a fall used to end, 9 m under the lower platform, and up again */
    for (preset = 0; preset < 2; ++preset) for (two = 0; two < 2; ++two) {
        int deep = 0;
        float lowest = 0.0f;
        for (i = 0; i < 7 * 15; ++i) {
            const int at = i / 15;
            const pc_spot_t* a = &pc_spots[at];
            const float base = fminf(a->pos[2], pc_spots[at + 1].pos[2]), look = a->yaw + 0.4f * (float)(i % 5 - 2), way[2] = {-sinf(a->yaw), cosf(a->yaw)};
            rig_t* r = rig(preset ? MG_PRESET_FLOW : MG_PRESET_NIMBLE, a->pos[0] + way[0] * (a->half[0] + 0.7f), a->pos[1] + way[1] * (a->half[1] + 0.7f), a->pos[2]);
            pc_run_t run;
            float dip = 99.0f;
            int f, fell = 0, up = 0;
            memset(&run, 0, sizeof(run));
            run.at = at;
            r->w = w;
            r->in.raycast_ctx = &r->w;
            r->s.vel[0] = 9.0f * way[0];
            r->s.vel[1] = 9.0f * way[1];
            r->in.wish_forward = 1.0f;
            r->in.cam_yaw_rad = a->yaw;
            for (f = 0; f < 300 && !fell && !up; ++f) {
                if (f == 48) {
                    r->in.cam_yaw_rad = look;
                    r->in.cam_pitch_rad = 0.2f + 0.35f * (float)(i / 5 % 3);
                    r->in.hook_held[0] = r->in.reel_held = 1;
                    r->in.hook_held[1] = two;
                }
                tick(r, 1.0f / 60.0f);
                fell = pc_update(&run, r->s.pos, r->s.on_ground, 1.0f / 60.0f) & PC_FELL;
                dip = fminf(dip, r->s.pos[2] - base);
                up = f > 48 && r->s.pos[2] > base;
            }
            if (dip > -9.0f) continue;
            if (up) ++deep, lowest = fminf(lowest, dip);
            saved += up;
            lost += fell;
        }
        CHECK(deep >= 3, "%s, %s: %d late hooks that used to be falls get back up, from %.1f m under the platform", preset ? "Flow" : "Nimble", two ? "both" : "one", deep, -lowest);
    }
    CHECK(lost > 0, "and without a good hook it is still a fall (%d saved, %d fell)", saved, lost);
}

/* ---- Hook breaks your fall ---- */

static rig_t* falling(float strength, float down) {
    rig_t* r = catching(0.0f, 20.0f);
    r->s.pos[2] = 3000.0f;
    r->s.vel[0] = 5.0f;
    r->s.vel[2] = -down;
    r->in.fall_brake = strength;
    return r;
}

static void test_fall_brake(void) {
    static const float rates[5] = {20.0f, 30.0f, 60.0f, 144.0f, 240.0f};
    int i, k, side;
    for (i = 0; i < 5; ++i) for (k = 0; k < 3; ++k) for (side = 0; side < 3; ++side) { /* Left, right, both */
        const float share = 0.5f * (float)k;
        rig_t* r = falling(share, 24.0f);
        float was, most = 0.0f;
        int f;
        if (side != 1) catch_now(r, 0, -60.0f, 60.0f);
        if (side != 0) catch_now(r, 1, 60.0f, 60.0f);
        for (f = 0; f < (int)(0.4f * rates[i]); ++f) {
            was = r->s.vel[2];
            tick(r, 1.0f / rates[i]);
            most = fmaxf(most, r->s.vel[2] - was);
        }
        { /* Gravity goes on meanwhile; the share is taken from what it adds during the brake too */
            const float want = 24.0f * (1.0f - share) + r->p.gravity * (float)f / rates[i];
            CHECK(-r->s.vel[2] < want + 0.03f && -r->s.vel[2] > want - share * r->p.gravity * 0.16f - 0.03f, "strength %.1f, %.0f fps, hooks %d: falls at %.2f m/s after 24, wanted %.2f", share, rates[i], side, -r->s.vel[2], want);
        }
        CHECK(fabsf(r->s.vel[0] - 5.0f) < 0.02f && fabsf(r->s.vel[1] - 20.0f) < 0.02f, "and nothing sideways changes (%.3f, %.3f)", r->s.vel[0], r->s.vel[1]);
        if (rates[i] > 100.0f) CHECK(most < 3.0f, "it eases in (%.1f m/s in a frame)", most);
    }
    for (k = 0; k < 4; ++k) { /* Up, diving, standing, broken number */
        rig_t* r = falling(k == 3 ? NAN : 1.0f, k == 0 ? -12.0f : 24.0f);
        const float was = r->s.vel[2] - r->p.gravity * 0.4f;
        if (k == 2) {
            add_box(r, 0.0f, 0.0f, 0.0f, 90.0f, 90.0f, 1.0f);
            r->s.pos[2] = 1.02f;
            r->s.vel[2] = 0.0f;
        }
        r->in.crouch_held = k == 1;
        catch_now(r, 0, -60.0f, 60.0f);
        run(r, 0.4f, 60);
        if (k != 2) CHECK(r->s.vel[2] < was + 0.02f && r->s.vel[2] > was - (k == 1 ? 1.0f : 0.02f), "%s: untouched (%.2f, was %.2f)", k == 0 ? "flying up" : k == 1 ? "crouch dives on" : "no number", r->s.vel[2], was);
        else CHECK(r->s.brake_time == 0.0f, "nothing to break on the ground");
    }
    { /* Automatic hooks catch the same way */
        rig_t* r = rig(MG_PRESET_FLOW, 0.0f, 0.0f, 70.0f);
        float least = 0.0f;
        street(r);
        r->in.auto_hooks = 1;
        r->in.auto_look = MG_AUTO_LOOK;
        r->in.wish_forward = r->in.fall_brake = 1.0f;
        r->s.vel[1] = 25.0f;
        r->s.vel[2] = -20.0f;
        for (i = 0; i < 60 && r->s.brake_time <= 0.0f; ++i) tick(r, 1.0f / 60.0f);
        least = r->s.vel[2];
        run(r, 0.17f, 60);
        CHECK(i < 60 && least < -15.0f && r->s.vel[2] > -1.0f, "automatic hooks break it too (%.1f to %.1f m/s)", least, r->s.vel[2]);
    }
    for (k = 2; k <= 60; k += k < 12 ? 1 : 6) { /* Tapping, at any pace: still a fall */
        rig_t* r = falling(1.0f, 0.0f);
        r->p.gravity = 22.0f;
        for (i = 0; i < 480; ++i) {
            if (i % k == 0) {
                const int s = i / k & 1;
                r->s.hook[!s].phase = MG_HOOK_READY;
                r->s.hook[!s].wants = r->in.hook_held[!s] = 0;
                catch_now(r, s, r->s.pos[0] + 60.0f, r->s.pos[1] + 60.0f);
                r->s.hook[s].anchor[2] = r->s.hook[s].tip[2] = r->s.pos[2] - 40.0f; /* Slack: only the brake works */
            }
            tick(r, 1.0f / 60.0f);
        }
        CHECK(r->s.pos[2] < 3000.0f - 80.0f, "a hook every %.2f s still sinks %.1f m/s", (float)k / 60.0f, (3000.0f - r->s.pos[2]) / 8.0f);
    }
    for (k = 0; k < 5; ++k) { /* With Hook steers momentum: the fall first, then the turn, at every rate alike */
        static float end[3];
        rig_t* r = falling(0.5f, 24.0f);
        r->in.hook_steer = 1.0f;
        r->in.cam_yaw_rad = 0.6f;
        catch_now(r, 0, -60.0f, 60.0f);
        run(r, 0.6f, rates[k]);
        if (k == 0) memcpy(end, r->s.vel, sizeof(end));
        CHECK(fabsf(r->s.vel[0] - end[0]) < 0.7f && fabsf(r->s.vel[1] - end[1]) < 0.7f && fabsf(r->s.vel[2] - end[2]) < 0.7f && r->s.speed < 25.5f,
              "both settings, %.0f fps: %.1f %.1f %.1f (%.1f %.1f %.1f)", rates[k], r->s.vel[0], r->s.vel[1], r->s.vel[2], end[0], end[1], end[2]);
    }
    { /* Mashing hooks makes no energy */
        rig_t* r = catching(0.5f, 40.0f);
        unsigned seed = 9u;
        float e0, high = 0.0f;
        street(r);
        r->s.pos[2] = 60.0f;
        r->in.fall_brake = 1.0f;
        e0 = r->p.gravity * 60.0f + 800.0f;
        for (i = 0; i < 1800; ++i) {
            if (i % 6 == 0) {
                r->in.hook_held[0] = noise(&seed) > 0.4f;
                r->in.hook_held[1] = noise(&seed) > 0.4f;
                r->in.cam_yaw_rad = noise(&seed) * 6.28f;
                r->in.cam_pitch_rad = noise(&seed) * 2.0f - 1.0f;
            }
            tick(r, 1.0f / 60.0f);
            high = fmaxf(high, r->p.gravity * r->s.pos[2] + 0.5f * r->s.speed * r->s.speed);
        }
        CHECK(high < 1.01f * e0, "no energy from it: %+.2f%%", 100.0f * (high / e0 - 1.0f));
    }
}

/* ---- Air control ---- */

/* One second with the stick to the right, free or on a cable to a post ahead, and what the flight did meanwhile */
typedef struct swerve { float turn, side, speed, top, left; mg_state_t end; } swerve_t;

static swerve_t swerve(mg_preset_id_t preset, int hooks, int reel, float speed, float forward, float air, float cable, float seconds, float fps) {
    rig_t* r = rig(preset, 0.0f, 0.0f, 100.0f);
    const float ahead = reel ? (preset == MG_PRESET_NIMBLE ? 30.0f : 70.0f) : 25.0f, high = reel ? 125.0f : 135.0f;
    swerve_t out;
    float was;
    int i, k;
    memset(&out, 0, sizeof(out));
    for (k = 0; k < hooks; ++k) {
        const float x = hooks == 1 ? 0.0f : k ? 20.0f : -20.0f;
        add_box(r, x, ahead + 0.5f, high, 1.0f, 0.5f, 3.0f);
        hang(r, k, x, ahead, high);
        r->s.hook[k].normal[1] = -1.0f;
    }
    r->s.vel[1] = speed;
    if (hooks && !reel) { /* On the way down in a swing, so the cable is tight */
        r->s.vel[1] = 0.8f * speed;
        r->s.vel[2] = -0.6f * speed;
    }
    r->in.reel_held = reel;
    r->in.wish_right = forward > 0.0f ? 0.7071f : 1.0f;
    r->in.wish_forward = forward > 0.0f ? 0.7071f : 0.0f;
    r->in.air_control_extra = air - 1.0f;
    r->in.cable_control_extra = cable - 1.0f;
    was = heading(r);
    for (i = 0; i < (int)(seconds * fps + 0.5f); ++i) {
        tick(r, 1.0f / fps);
        out.turn -= fl_wrap((heading(r) - was) / 57.29578f) * 57.29578f;
        was = heading(r);
        out.top = fmaxf(out.top, r->s.speed);
    }
    out.side = r->s.pos[0];
    out.speed = r->s.speed;
    out.left = r->s.hook[0].phase == MG_HOOK_ATTACHED ? ahead - r->s.pos[1] : -1.0f;
    out.end = r->s;
    return out;
}

static void test_air_control(void) {
    static const float speeds[2] = {20.0f, 45.0f}, much[4] = {0.0f, 1.0f, 2.0f, 3.0f};
    int preset, i, k, hooks, reel, forward;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (i = 0; i < 2; ++i) { /* Free */
        const mg_preset_id_t id = (mg_preset_id_t)preset;
        swerve_t s[4], other = swerve(id, 0, 0, speeds[i], 0.0f, 1.0f, 3.0f, 0.3f, 60.0f), broken = swerve(id, 0, 0, speeds[i], 0.0f, NAN, INFINITY, 0.3f, 60.0f), far = swerve(id, 0, 0, speeds[i], 0.0f, 99.0f, 1.0f, 0.3f, 60.0f);
        for (k = 0; k < 4; ++k) s[k] = swerve(id, 0, 0, speeds[i], 0.0f, much[k], 1.0f, 0.3f, 60.0f);
        CHECK(fabsf(s[0].turn) < 0.1f && s[2].turn > 1.35f * s[1].turn - (s[1].turn > 45.0f ? 20.0f : 0.0f) && s[3].turn >= s[2].turn - 0.1f, "%s free at %.0f m/s: turns %.1f, %.1f, %.1f and %.1f degrees in 0.3 s", mg_preset_name(id), speeds[i], s[0].turn, s[1].turn, s[2].turn, s[3].turn);
        CHECK(s[3].top < s[1].top + 0.5f, "and no faster (%.1f, was %.1f)", s[3].top, s[1].top);
        CHECK(memcmp(&s[1].end, &other.end, sizeof(other.end)) == 0, "the slider for cables does nothing here");
        CHECK(memcmp(&s[1].end, &broken.end, sizeof(broken.end)) == 0 && memcmp(&s[3].end, &far.end, sizeof(far.end)) == 0, "no number is 1, too much is the most");
    }
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) for (hooks = 1; hooks < 3; ++hooks) for (reel = 0; reel < 2; ++reel) for (i = 0; i < 2; ++i) for (forward = 0; forward < 2; ++forward) { /* Hooked */
        const mg_preset_id_t id = (mg_preset_id_t)preset;
        const float t = 0.4f;
        swerve_t s[4], other = swerve(id, hooks, reel, speeds[i], (float)forward, 3.0f, 1.0f, t, 60.0f);
        for (k = 0; k < 4; ++k) s[k] = swerve(id, hooks, reel, speeds[i], (float)forward, 1.0f, much[k], t, 60.0f);
        mg_params_t p;
        const int pinned = hooks == 2 && !reel; /* Two tight cables from both sides leave little room */
        CHECK(fabsf(s[0].side) < 0.5f && (pinned || s[1].side > s[0].side + 0.1f) && s[2].side > 1.12f * s[1].side - 0.01f && s[3].side > 1.03f * s[2].side && s[3].side > s[0].side + 1.0f, "%s, %d hooks, %s, %.0f m/s, %s: %.1f, %.1f, %.1f and %.1f m to the side", mg_preset_name(id), hooks,
              reel ? "reeling" : "hanging", speeds[i], forward ? "forward and right" : "right", s[0].side, s[1].side, s[2].side, s[3].side);
        mg_params_defaults(id, &p);
        CHECK(s[3].top < s[1].top + 1.5f || (s[3].top < 1.15f * p.top_speed && s[3].top < s[1].top + 3.5f), "%s, %d hooks, reel %d: no faster than the reel (%.1f, was %.1f)", mg_preset_name(id), hooks, reel, s[3].top, s[1].top); /* It pulls a little longer when the flight is not straight at the hook */
        if (s[1].left >= 0.0f) CHECK(memcmp(&s[1].end, &other.end, sizeof(other.end)) == 0, "the slider for free flight does nothing here");
    }
    { /* The hook still pulls: forward and to the side at full control goes on toward it, not past across */
        const swerve_t s = swerve(MG_PRESET_FLOW, 1, 1, 45.0f, 1.0f, 1.0f, 3.0f, 1.0f, 60.0f), a = swerve(MG_PRESET_FLOW, 1, 1, 45.0f, 0.0f, 1.0f, 3.0f, 1.0f, 60.0f);
        CHECK(s.left > 0.0f && s.left < 40.0f && a.left > 0.0f && a.left < 48.0f && a.turn < 60.0f, "a hook 70 m ahead: %.0f and %.0f m left after 1 s", s.left, a.left);
    }
    for (hooks = 0; hooks < 3; ++hooks) for (reel = 0; reel < 2; ++reel) for (k = 0; k < 4; ++k) { /* Frame rates */
        const swerve_t a = swerve(MG_PRESET_FLOW, hooks, reel, 40.0f, 1.0f, much[k], much[k], 0.5f, 30.0f), b = swerve(MG_PRESET_FLOW, hooks, reel, 40.0f, 1.0f, much[k], much[k], 0.5f, 60.0f),
                       c = swerve(MG_PRESET_FLOW, hooks, reel, 40.0f, 1.0f, much[k], much[k], 0.5f, 144.0f);
        CHECK(fabsf(a.turn - b.turn) < 1.0f && fabsf(c.turn - b.turn) < 1.0f && fabsf(a.side - b.side) < 0.3f && fabsf(c.side - b.side) < 0.3f, "%d hooks, %.0fx: %.1f, %.1f and %.1f degrees at 30, 60 and 144 fps", hooks, much[k], a.turn, b.turn, c.turn);
    }
    { /* Town flights, by hand and automatic: steadier turns, not more speed */
        static fl_world_t town;
        static const float rates[3] = {30.0f, 60.0f, 144.0f};
        town.count = pt_build(town.box);
        for (preset = 0; preset < 2; ++preset) for (k = 0; k < 2; ++k) {
            const mg_preset_id_t id = preset ? MG_PRESET_STORM : MG_PRESET_FLOW;
            mg_params_t p;
            float average[2] = {0.0f, 0.0f}, peak[2] = {0.0f, 0.0f};
            int bad = 0;
            mg_params_defaults(id, &p);
            for (i = 0; i < 6; ++i) {
                fl_result_t r;
                fl_air = fl_cable = i & 1 ? 2.0f : 0.0f;
                r = fl_fly(&town, &p, k ? FL_AUTO : FL_GOOD, 40.0f, rates[i / 2]);
                average[i & 1] += r.average / 3.0f;
                peak[i & 1] = fmaxf(peak[i & 1], r.peak);
                bad += !r.finite || r.inside || r.crashes > 2;
            }
            fl_air = fl_cable = 0.0f;
            CHECK(!bad && average[1] < 1.05f * average[0] && peak[1] < 1.12f * peak[0], "%s %s, both at 3x: %.1f m/s, was %.1f, top %.0f, was %.0f", mg_preset_name(id), k ? "automatic" : "by hand", average[1], average[0], peak[1], peak[0]);
        }
    }
}

static void report_course(void) {
    static const char* names[3] = {"By hand", "By hand, other line", "Automatic"};
    int k, i, j;
    printf("\n| Obstacle course, 30 runs each | Preset | Finished within 90 s | Time | Falls per run | Off the middle | Slides on | Past the corner |\n|---|---|---|---|---|---|---|---|\n");
    for (k = 0; k < 3; ++k) for (i = 0; i < 2; ++i) {
        const course_sum_t c = course(i ? MG_PRESET_FLOW : MG_PRESET_NIMBLE, k == 1, k == 2, 0, 10, 90.0f);
        printf("| %s | %s | %d of %d | %.1f s | %.1f | %.2f m | %.2f m | %.1f m |\n", names[k], i ? "Flow" : "Nimble", c.done, c.runs, c.time, (float)c.falls / (float)c.runs, c.off, c.slid, c.corner);
        if (i) continue;
        fprintf(stderr, "%s, s per section (falls):", names[k]);
        for (j = 1; j < PC_SPOTS; ++j) fprintf(stderr, " %s %.1f (%.1f)", pc_spots[j].name, c.split[j], c.fell[j]);
        fprintf(stderr, "; still %.1f s, %d hooks\n", c.still, c.hooks / c.runs);
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "--report") == 0) {
        report();
        report_course();
        report_earned();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--earned") == 0) {
        report_earned();
        return 0;
    }
    test_settings();
    test_separate_hooks();
    test_hook_modes();
    test_cable();
    test_momentum();
    test_two_cables();
    test_gas();
    test_pulse();
    test_ground_and_walls();
    test_frame_rates();
    test_abuse();
    test_flights();
    test_both_button();
    test_one_press();
    test_auto();
    test_auto_off();
    test_hook_steer();
    test_fall_brake();
    test_air_control();
    test_pull();
    test_through();
    test_commitment();
    test_auto_flights();
    test_look();
    test_look_trade();
    test_spread_places();
    test_one_place();
    test_spread_markers();
    test_single_nimble();
    test_spread_off();
    test_between_two();
    test_spread_flights();
    test_bounce();
    test_stay();
    test_earned();
    test_course();
    test_lava();
    printf("maneuver_gear: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
