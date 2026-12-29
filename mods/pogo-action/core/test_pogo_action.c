/*
 * test_pogo_action.c - Standalone pure-C11 unit tests for pogo_action.
 */

#include "pogo_action.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks   = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        g_checks++;                                                            \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

static const float kDt = 1.0f / 60.0f; /* Godot default physics tick */

/* Minimal host: flat floor at y = 0, no walls. */
typedef struct host {
    pa_params_t p;
    pa_state_t  s;
    pa_output_t out;
    float       pos[3];
    int         on_floor;
    uint32_t    prev_held;
} host_t;

static void host_init(host_t* h, pa_preset_id_t preset) {
    memset(h, 0, sizeof(*h));
    pa_preset_defaults(preset, &h->p);
    pa_state_init(&h->s, &h->p, 0.0f, 0.0f);
    h->on_floor = 1;
}

static void host_tick_ex(host_t* h, float mx, float my, uint32_t held, const pa_hit_t* hits, int hit_count,
                         const pa_target_t* targets, int target_count) {
    pa_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt      = kDt;
    in.move[0] = mx;
    in.move[1] = my;
    in.held    = held;
    pa_button_edges(h->prev_held, held, &in.pressed, &in.released);
    h->prev_held = held;
    in.on_floor  = h->on_floor;
    memcpy(in.pos, h->pos, sizeof(in.pos));
    in.hits         = hits;
    in.hit_count    = hit_count;
    in.targets      = targets;
    in.target_count = target_count;
    pa_step(&h->p, &in, &h->s, &h->out);

    float slid[3];
    memcpy(slid, h->out.move_vel, sizeof(slid));
    for (int i = 0; i < 3; ++i) {
        h->pos[i] += h->out.move_vel[i] * kDt;
    }
    if (h->pos[1] <= 0.0f && slid[1] <= 0.0f) {
        h->pos[1]   = 0.0f;
        slid[1]     = 0.0f;
        h->on_floor = 1;
    } else {
        h->on_floor = 0;
    }
    pa_apply_move_result(&h->s, &h->out, slid);
}

static void host_tick(host_t* h, float mx, float my, uint32_t held) {
    host_tick_ex(h, mx, my, held, NULL, 0, NULL, 0);
}

static float horiz(const float v[3]) { return sqrtf(v[0] * v[0] + v[2] * v[2]); }

/* ------------------------------------------------------------------------- */

static void test_presets(void) {
    pa_params_t a, b;
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &a);
    pa_preset_defaults(PA_PRESET_FIXED, &b);
    CHECK(a.max_speed == 7.0f && a.acceleration == 21.0f && a.air_control == 0.8f, "movement constants");
    CHECK(a.ground_friction == 120.0f && a.air_friction == 5.0f, "friction as applied (120 / 5)");
    CHECK(a.jump_velocity == 22.0f && a.gravity == 20.0f && a.fall_gravity_mult == 1.5f, "jump constants");
    CHECK(a.pogo_velocity == 22.0f && a.pogo_hold_time == 0.135f, "pogo constants");
    CHECK(a.quirk_dash_double_move && a.quirk_hitstop_short && a.quirk_pogo_any_hit &&
              a.quirk_pogo_double_on_damage && a.quirk_combo_dive_lock_always && a.quirk_move_basis_pitch &&
              a.quirk_stick_look_per_frame && a.quirk_dash_no_input_friction,
          "Prototype keeps every quirk");
    CHECK(!b.quirk_dash_double_move && !b.quirk_hitstop_short && !b.quirk_pogo_any_hit &&
              !b.quirk_pogo_double_on_damage && !b.quirk_combo_dive_lock_always && !b.quirk_move_basis_pitch &&
              !b.quirk_stick_look_per_frame && !b.quirk_dash_no_input_friction,
          "Fixed clears every quirk");
    CHECK(b.max_speed == a.max_speed && b.dive_forward_speed == a.dive_forward_speed, "Fixed keeps the tuning");
    CHECK(a.dash_speed == 21.0f && b.dash_speed == 38.5f, "Fixed dash speed 38.5 (single move keeps the distance)");
    pa_preset_id_t id;
    CHECK(pa_preset_from_name("fixed", &id) && id == PA_PRESET_FIXED, "preset key lookup");
    CHECK(pa_preset_from_name("Prototype", &id) && id == PA_PRESET_PROTOTYPE, "preset name lookup");
    CHECK(!pa_preset_from_name("nope", &id), "unknown preset");
}

static float jump_apex(pa_preset_id_t preset, int hold_ticks) {
    host_t h;
    host_init(&h, preset);
    host_tick(&h, 0, 0, 0);
    float apex = 0.0f;
    for (int i = 0; i < 240; ++i) {
        uint32_t held = (i < hold_ticks) ? PA_BTN_JUMP : 0u;
        host_tick(&h, 0, 0, held);
        if (h.pos[1] > apex) apex = h.pos[1];
        if (i > 2 && h.on_floor) break;
    }
    return apex;
}

static void test_variable_jump(void) {
    float full = jump_apex(PA_PRESET_PROTOTYPE, 200);
    float tap  = jump_apex(PA_PRESET_PROTOTYPE, 1);
    float mid  = jump_apex(PA_PRESET_PROTOTYPE, 9);
    CHECK(full > mid && mid > tap, "jump height grows with hold time");
    CHECK(full > 6.0f && full < 9.0f, "full jump apex in expected range");
    CHECK(tap < 4.0f, "tapped jump is low");
}

static void test_gravity_branches(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 10.0f;
    h.s.vel[1] = -1.0f;
    host_tick(&h, 0, 0, 0);
    CHECK(NEAR(h.s.vel[1], -1.0f - 30.0f * kDt, 1e-4f), "fall gravity x1.5");

    /* Rising, jump held inside the hold window: base gravity */
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, PA_BTN_JUMP);
    CHECK(h.out.events & PA_EV_JUMP, "jump fires on press");
    CHECK(NEAR(h.s.vel[1], 22.0f, 1e-4f), "jump velocity");
    host_tick(&h, 0, 0, PA_BTN_JUMP);
    CHECK(NEAR(h.s.vel[1], 22.0f - 20.0f * kDt, 1e-4f), "held rise uses base gravity");

    /* Release: jump-cut spike x5 */
    float before = h.s.vel[1];
    host_tick(&h, 0, 0, 0);
    CHECK(NEAR(h.s.vel[1], before - 100.0f * kDt, 1e-4f), "jump-cut x5 on release");
    int spike_ticks = 1;
    for (int i = 0; i < 20; ++i) {
        before = h.s.vel[1];
        host_tick(&h, 0, 0, 0);
        if (NEAR(before - h.s.vel[1], 100.0f * kDt, 1e-3f)) spike_ticks++;
        else break;
    }
    CHECK(spike_ticks >= 6 && spike_ticks <= 7, "jump-cut lasts ~0.1 s");
    before = h.s.vel[1];
    host_tick(&h, 0, 0, 0);
    CHECK(before <= 0.0f || NEAR(before - h.s.vel[1], 40.0f * kDt, 1e-3f), "low-jump x2 after the spike");
}

static void test_coyote(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, 0);
    h.on_floor = 0; /* walked off a ledge */
    h.pos[1]   = 5.0f;
    for (int i = 0; i < 6; ++i) host_tick(&h, 0, 0, 0);
    host_tick(&h, 0, 0, PA_BTN_JUMP);
    CHECK(h.out.events & PA_EV_JUMP, "coyote jump within 0.15 s");

    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, 0);
    h.on_floor = 0;
    h.pos[1]   = 50.0f;
    for (int i = 0; i < 12; ++i) host_tick(&h, 0, 0, 0);
    host_tick(&h, 0, 0, PA_BTN_JUMP);
    CHECK(!(h.out.events & PA_EV_JUMP), "no jump after coyote time");
}

static void test_ground_movement(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    int ticks = 0;
    while (horiz(h.s.vel) < 7.0f - 1e-3f && ticks < 200) {
        host_tick(&h, 0, 1, 0);
        ticks++;
    }
    CHECK(ticks >= 19 && ticks <= 21, "reach run speed in ~1/3 s at accel 21");
    /* Camera yaw 0: forward is -Z */
    CHECK(h.s.vel[2] < -6.9f && NEAR(h.s.vel[0], 0.0f, 1e-4f), "stick forward moves along camera forward (-Z)");
    host_tick(&h, 0, 0, 0);
    CHECK(NEAR(horiz(h.s.vel), 5.0f, 1e-3f), "ground friction 120 m/s^2");

    for (int i = 0; i < 60; ++i) host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(NEAR(horiz(h.s.vel), 15.75f, 1e-2f), "sprint speed 7 * 2.25");
    CHECK(h.out.fx_dash_trail && h.out.fx_sprint_ground, "sprint particles flags");
    CHECK(h.s.facing_rad > 3.0f || h.s.facing_rad < -3.0f, "facing turns toward -Z");
}

static void test_sprint_burst_and_stall(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(h.out.events & PA_EV_SPRINT_BURST, "sprint press bursts");
    CHECK(NEAR(horiz(h.s.vel), 15.75f + 8.0f, 1e-3f), "burst = sprint speed + boost");

    /* Airborne: burst cooldown 0.2 s, stall cooldown 2 s */
    h.on_floor = 0;
    h.pos[1]   = 100.0f;
    h.s.vel[1] = -5.0f;
    host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(h.out.events & PA_EV_AIR_STALL, "air stall on sprint press while falling");
    CHECK(h.s.vel[1] == 0.0f, "air stall zeroes fall speed");
    for (int i = 0; i < 4; ++i) host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(!(h.out.events & PA_EV_SPRINT_BURST), "burst cooldown blocks a quick re-press");
    CHECK(!(h.out.events & PA_EV_AIR_STALL), "stall cooldown blocks a second stall");
    for (int i = 0; i < 15; ++i) host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(h.out.events & PA_EV_SPRINT_BURST, "burst returns after 0.2 s");
    CHECK(!(h.out.events & PA_EV_AIR_STALL), "stall still on 2 s cooldown");

    /* Pogo clears both cooldowns */
    pa_hit_t wall = {0, 0};
    host_tick_ex(&h, 0, 1, 0, &wall, 1, NULL, 0);
    for (int i = 0; i < 80 && h.s.vel[1] >= 0.0f; ++i) host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_SPRINT);
    CHECK(h.out.events & PA_EV_AIR_STALL, "pogo resets the stall cooldown");
}

static float dash_distance_ex(const pa_params_t* p, float stick) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.p = *p;
    h.s.facing_rad = 0.0f;
    h.s.cam_yaw_deg = 180.0f; /* camera forward = +Z = facing */
    host_tick(&h, 0, 0, 0);
    float start = h.pos[2];
    host_tick(&h, 0, stick, PA_BTN_DASH);
    for (int i = 0; i < 9; ++i) host_tick(&h, 0, stick, 0);
    return h.pos[2] - start;
}

static float dash_distance(pa_preset_id_t preset, float stick) {
    pa_params_t p;
    pa_preset_defaults(preset, &p);
    return dash_distance_ex(&p, stick);
}

/* Dash from rest, then keep the same stick for 1 s (60 ticks in total). */
typedef struct dash_run {
    float dash_dist;   /* distance after the dash window (10 ticks) */
    float total_1s;    /* distance after 1 s */
    float exit_speed;  /* horizontal speed kept after the tick that ends the dash */
} dash_run_t;

static dash_run_t dash_run(pa_preset_id_t preset, float stick) {
    dash_run_t r = {0.0f, 0.0f, -1.0f};
    host_t h;
    host_init(&h, preset);
    h.s.facing_rad  = 0.0f;
    h.s.cam_yaw_deg = 180.0f;
    host_tick(&h, 0, 0, 0);
    float start = h.pos[2];
    host_tick(&h, 0, stick, PA_BTN_DASH);
    for (int i = 1; i < 60; ++i) {
        host_tick(&h, 0, stick, 0);
        if (h.out.events & PA_EV_DASH_END) r.exit_speed = horiz(h.out.kept_vel);
        if (i == 9) r.dash_dist = h.pos[2] - start;
    }
    r.total_1s = h.pos[2] - start;
    return r;
}

static void test_dash_exit_speed(void) {
    pa_params_t a, b;
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &a);
    pa_preset_defaults(PA_PRESET_FIXED, &b);
    CHECK(a.dash_exit_speed == 0.0f, "Prototype: no dash exit cap");
    CHECK(b.dash_exit_speed == 15.5f, "Fixed: dash exit cap 15.5 m/s");

    dash_run_t ps = dash_run(PA_PRESET_PROTOTYPE, 1.0f);
    dash_run_t pn = dash_run(PA_PRESET_PROTOTYPE, 0.0f);
    dash_run_t fs = dash_run(PA_PRESET_FIXED, 1.0f);
    dash_run_t fn = dash_run(PA_PRESET_FIXED, 0.0f);

    /* Prototype stick dash ends at 21 - 10 x 0.35 (stick pull) - 2 (end friction) = 15.5 m/s at the
       dash-end point, then 15.15 m/s after the tick's stick pull. The Fixed cap is that 15.5. */
    CHECK(NEAR(ps.exit_speed, 15.15f, 1e-3f), "Prototype stick dash exits at 15.15 m/s");
    CHECK(NEAR(fs.exit_speed, ps.exit_speed, 1e-3f), "Fixed stick dash exits at the Prototype speed");
    CHECK(fn.exit_speed <= 15.5f + 1e-3f, "Fixed no-stick dash exits at most 15.5 m/s");
    CHECK(NEAR(ps.total_1s, 13.81f, 0.05f) && NEAR(pn.total_1s, 3.32f, 0.05f), "Prototype 1 s totals 13.8 / 3.3 m");
    /* Same exit speed; the Prototype end tick still moves twice (one extra 15.5/60 m pass), so ~0.23 m more. */
    CHECK(NEAR(fs.total_1s, ps.total_1s, 0.3f), "Fixed stick 1 s total matches the Prototype slide");
    CHECK(fn.total_1s > fn.dash_dist && fn.total_1s < fn.dash_dist + 1.5f, "Fixed no-stick slide stops quickly after the cap");

    /* The cap keeps direction and never raises speed */
    b.dash_exit_speed = 100.0f;
    CHECK(dash_distance_ex(&b, 1.0f) > fs.dash_dist - 1e-3f, "a cap above the exit speed changes nothing");
}

static void test_dash(void) {
    float proto = dash_distance(PA_PRESET_PROTOTYPE, 1.0f);
    float fixed = dash_distance(PA_PRESET_FIXED, 1.0f);
    float proto_idle = dash_distance(PA_PRESET_PROTOTYPE, 0.0f);
    float fixed_idle = dash_distance(PA_PRESET_FIXED, 0.0f);
    CHECK(proto > 5.6f && proto < 6.6f, "prototype stick dash ~6.1 m (double move)");
    /* 38.5 m/s single move: 6.10 m vs the prototype's 6.07 m (closest 0.5 m/s step). */
    CHECK(fixed > 5.9f && fixed < 6.3f, "fixed stick dash keeps ~6.1 m (38.5 m/s, single move)");
    CHECK(fabsf(proto - fixed) < 0.05f, "fixed stick dash matches the prototype distance");
    CHECK(proto_idle > 2.9f && proto_idle < 3.7f, "prototype no-stick dash cut to ~3.3 m by friction 120");
    CHECK(fixed_idle > 6.2f && fixed_idle < 6.6f, "fixed no-stick dash goes the full distance (~6.4 m)");
    CHECK(fabsf(fixed_idle - fixed) < 0.5f, "fixed no-stick dash ~ stick dash");

    /* Single-flag checks on the Prototype tuning */
    pa_params_t p;
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    p.quirk_dash_double_move = 0;
    float single = dash_distance_ex(&p, 1.0f);
    CHECK(single > 2.6f && single < 3.4f, "double move off at 21 m/s: ~3.2 m");
    CHECK(proto / single > 1.8f && proto / single < 2.2f, "double move ~2x");
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    p.quirk_dash_no_input_friction = 0;
    CHECK(dash_distance_ex(&p, 0.0f) > 5.6f, "no-input friction off: no-stick dash keeps its speed");

    /* Gravity off during an air dash */
    host_t h;
    host_init(&h, PA_PRESET_FIXED);
    h.on_floor = 0;
    h.pos[1]   = 10.0f;
    h.s.vel[1] = -8.0f;
    host_tick(&h, 0, 0, PA_BTN_DASH);
    host_tick(&h, 0, 0, 0);
    CHECK(h.s.dashing && h.s.vel[1] == 0.0f, "air dash holds height");
}

static void test_dive(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 30.0f;
    host_tick(&h, 0, 1, PA_BTN_DIVE);
    CHECK(h.out.events & PA_EV_DIVE, "dive in air");
    CHECK(h.s.vel[1] == -25.0f, "dive forces down speed");
    CHECK(horiz(h.s.vel) > 20.0f, "dive forward speed with input");

    pa_hit_t enemy = {1, 0};
    host_tick_ex(&h, 0, 1, PA_BTN_DIVE, &enemy, 1, NULL, 0);
    CHECK(h.s.dive_locked, "pogo sets dive lock");
    host_tick(&h, 0, 1, PA_BTN_DIVE);
    CHECK(!(h.out.events & PA_EV_DIVE), "held dive stays locked after pogo");
    host_tick(&h, 0, 1, 0);
    host_tick(&h, 0, 1, PA_BTN_DIVE);
    CHECK(h.out.events & PA_EV_DIVE, "re-press dives again");

    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, PA_BTN_DIVE);
    CHECK(!(h.out.events & PA_EV_DIVE), "no dive on floor");
}

static void test_pogo(void) {
    pa_hit_t wall  = {0, 0};
    pa_hit_t enemy = {1, 0};
    pa_hit_t spike = {0, 1};
    host_t h;

    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    h.s.vel[1] = -10.0f;
    host_tick_ex(&h, 0, 0, PA_BTN_ATTACK, &wall, 1, NULL, 0);
    CHECK(h.out.pogo_count == 1, "prototype: any airborne hit pogos");
    CHECK(h.s.vel[1] > 21.0f, "pogo velocity floor");

    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, 0, &enemy, 1, NULL, 0);
    CHECK(h.out.pogo_count == 2, "prototype: damageable hit pogos twice");
    CHECK(h.out.hitstop_requests == 3, "prototype: 3 hit-stop requests");
    CHECK(h.out.events & PA_EV_HIT_CONFIRM, "hit confirm event");

    host_init(&h, PA_PRESET_FIXED);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, 0, &wall, 1, NULL, 0);
    CHECK(h.out.pogo_count == 0, "fixed: plain wall hit does not pogo");
    host_tick_ex(&h, 0, 0, 0, &enemy, 1, NULL, 0);
    CHECK(h.out.pogo_count == 1 && h.out.hitstop_requests == 2, "fixed: one pogo per damageable hit");
    host_init(&h, PA_PRESET_FIXED);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, 0, &spike, 1, NULL, 0);
    CHECK(h.out.pogo_count == 1, "fixed: pogoable surface pogos");

    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick_ex(&h, 0, 0, 0, &enemy, 1, NULL, 0);
    CHECK(h.out.pogo_count == 0, "no pogo on the floor");

    /* Upward floor keeps a faster upward speed */
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    h.s.vel[1] = 30.0f;
    host_tick_ex(&h, 0, 0, 0, &wall, 1, NULL, 0);
    CHECK(h.s.vel[1] > 29.0f, "pogo never lowers upward speed");

    /* Hold attack: x1.4 inside the window, x2.8 without */
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, PA_BTN_ATTACK, &wall, 1, NULL, 0);
    float v0 = h.s.vel[1];
    host_tick(&h, 0, 0, PA_BTN_ATTACK);
    CHECK(NEAR(v0 - h.s.vel[1], 28.0f * kDt, 1e-3f), "pogo hold gravity x1.4");
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, 0, &wall, 1, NULL, 0);
    v0 = h.s.vel[1];
    host_tick(&h, 0, 0, 0);
    CHECK(NEAR(v0 - h.s.vel[1], 56.0f * kDt, 1e-3f), "pogo release gravity x1.4 x2");

    /* Hold window ends after ~0.135 s */
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 5.0f;
    host_tick_ex(&h, 0, 0, PA_BTN_ATTACK, &wall, 1, NULL, 0);
    int held_ticks = 0;
    for (int i = 0; i < 30; ++i) {
        v0 = h.s.vel[1];
        host_tick(&h, 0, 0, PA_BTN_ATTACK);
        if (NEAR(v0 - h.s.vel[1], 28.0f * kDt, 1e-3f)) held_ticks++;
        else break;
    }
    CHECK(held_ticks >= 7 && held_ticks <= 9, "pogo keep-alive ~0.135 s");
}

static void test_hitstop(void) {
    pa_params_t p;
    pa_state_t  s;
    pa_output_t out;
    pa_hit_t    enemy = {1, 0};
    pa_input_t  in;

    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    pa_state_init(&s, &p, 0, 0);
    memset(&in, 0, sizeof(in));
    in.dt = kDt;
    in.hits = &enemy;
    in.hit_count = 1;
    pa_step(&p, &in, &s, &out);
    CHECK(out.hitstop_longest == 0.1f, "hit requests 0.1 s");
    CHECK(pa_hitstop_update(&p, &s, 0.002f) == 0.05f, "prototype: slowed for the first 2 ms");
    CHECK(pa_hitstop_update(&p, &s, 0.001f) == 1.0f, "prototype: first 2.5 ms expiry restores");

    pa_preset_defaults(PA_PRESET_FIXED, &p);
    pa_state_init(&s, &p, 0, 0);
    pa_step(&p, &in, &s, &out);
    float t = 0.0f;
    while (pa_hitstop_update(&p, &s, 0.001f) < 1.0f && t < 1.0f) t += 0.001f;
    CHECK(t > 0.095f && t < 0.105f, "fixed: hit-stop lasts the full 0.1 s real time");

    /* Fixed pogo off a plain pogo surface: one 0.05 s request, held for the full 0.05 s */
    pa_hit_t spike = {0, 1};
    pa_state_init(&s, &p, 0, 0);
    in.hits = &spike;
    pa_step(&p, &in, &s, &out);
    CHECK(out.pogo_count == 1 && out.hitstop_requests == 1 && out.hitstop_longest == 0.05f, "fixed: pogo requests 0.05 s");
    t = 0.0f;
    while (pa_hitstop_update(&p, &s, 0.001f) < 1.0f && t < 1.0f) t += 0.001f;
    CHECK(t > 0.045f && t < 0.055f, "fixed: pogo hit-stop lasts the full 0.05 s real time");
    in.hits = &enemy;
    CHECK(pa_hitstop_update(&p, &s, NAN) == 1.0f, "NaN real dt is ignored");
}

static void test_combo(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    int steps[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) {
        host_tick(&h, 0, 0, PA_BTN_COMBO);
        steps[k] = (h.out.events & PA_EV_COMBO_STEP) ? h.out.combo_step : 0;
        for (int i = 0; i < 14; ++i) host_tick(&h, 0, 0, 0);
    }
    CHECK(steps[0] == 1 && steps[1] == 2 && steps[2] == 3, "combo steps 1-2-3");
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    CHECK(!(h.out.events & PA_EV_COMBO_STEP), "cooldown after hit 3");
    host_tick(&h, 0, 0, 0);
    CHECK(h.s.dive_locked == 0, "floor clears dive lock on the next tick");

    /* Lunge and air float */
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.on_floor = 0;
    h.pos[1]   = 10.0f;
    h.s.vel[1] = -10.0f;
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    CHECK(h.s.vel[1] > 3.0f, "air float sets vel.y to 4 (then gravity)");
    CHECK(NEAR(h.s.vel[2], 10.0f - 5.0f * kDt, 1e-3f), "lunge 10 m/s along facing");

    /* Window expiry resets the string */
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    for (int i = 0; i < 60; ++i) host_tick(&h, 0, 0, 0);
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    CHECK(h.out.combo_step == 1, "combo window expiry restarts at hit 1");

    /* Per-hit delay */
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    host_tick(&h, 0, 0, 0);
    host_tick(&h, 0, 0, PA_BTN_COMBO);
    CHECK(!(h.out.events & PA_EV_COMBO_STEP), "attack delay blocks spam");

    /* Quirk 4: combo press on cooldown still sets dive lock */
    for (int preset = 0; preset < 2; ++preset) {
        host_init(&h, (pa_preset_id_t)preset);
        h.on_floor = 0;
        h.pos[1]   = 100.0f;
        h.s.combo_cooldown_timer = 0.5f;
        host_tick(&h, 0, 0, PA_BTN_COMBO);
        host_tick(&h, 0, 0, PA_BTN_DIVE);
        if (preset == PA_PRESET_PROTOTYPE) {
            CHECK(!(h.out.events & PA_EV_DIVE), "prototype: dive locked by a blocked combo press");
        } else {
            CHECK(h.out.events & PA_EV_DIVE, "fixed: blocked combo press leaves dive free");
        }
    }
}

static void cam_frames(const pa_params_t* p, pa_state_t* s, int n, float dt, float mx, float my, float sx, float sy,
                       int sprint) {
    pa_camera_input_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.dt = dt;
    ci.move[0] = mx;
    ci.move[1] = my;
    ci.look_stick[0] = sx;
    ci.look_stick[1] = sy;
    ci.sprint_held = sprint;
    for (int i = 0; i < n; ++i) pa_camera_step(p, &ci, s);
}

static void test_camera(void) {
    pa_params_t p;
    pa_state_t  s;
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    pa_state_init(&s, &p, 0, 0);
    s.turn_delay_timer = p.turn_delay;

    cam_frames(&p, &s, 11, kDt, 1.0f, 0, 0, 0, 0);
    CHECK(s.cam_yaw_deg == 0.0f, "auto-turn waits for the delay");
    cam_frames(&p, &s, 120, kDt, 1.0f, 0, 0, 0, 0);
    CHECK(s.cam_yaw_deg < -50.0f, "auto-turn rotates the view right for right input");
    CHECK(NEAR(s.turn_speed, -2.5f, 1e-4f), "auto-turn ramps to max");
    CHECK(NEAR(s.cam_roll_deg, -2.0f, 1e-3f), "strafe tilt -2 deg for right input");
    cam_frames(&p, &s, 1, kDt, -1.0f, 0, 0, 0, 0);
    CHECK(s.turn_speed == 0.0f, "sign flip resets turn speed");
    cam_frames(&p, &s, 120, kDt, -1.0f, 0, 0, 0, 0);
    CHECK(NEAR(s.cam_roll_deg, 2.0f, 1e-3f), "strafe tilt +2 deg for left input");

    /* Crossing neutral between keys must still cancel the old turn. */
    cam_frames(&p, &s, 4, kDt, 0, 0, 0, 0, 0);
    float coast_yaw = s.cam_yaw_deg;
    CHECK(s.turn_speed > 0, "releasing the stick preserves smooth coast");
    cam_frames(&p, &s, 1, kDt, 1, 0, 0, 0, 0);
    CHECK(s.turn_speed == 0, "opposite input cancels coast across neutral");
    cam_frames(&p, &s, 24, kDt, 1, 0, 0, 0, 0);
    CHECK(s.cam_yaw_deg < coast_yaw, "camera follows the new direction after the delay");

    /* Manual override */
    pa_state_init(&s, &p, 0, 0);
    pa_camera_input_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.dt = kDt;
    ci.move[0] = 1.0f;
    ci.mouse_px[0] = 10.0f;
    pa_camera_step(&p, &ci, &s);
    CHECK(NEAR(s.cam_yaw_deg, -0.5f, 1e-5f), "mouse look 0.05 deg/px");
    float yaw = s.cam_yaw_deg;
    cam_frames(&p, &s, 16, kDt, 1.0f, 0, 0, 0, 0);
    CHECK(s.cam_yaw_deg == yaw, "manual override pauses auto-turn");

    /* Auto-pitch safe zone */
    pa_state_init(&s, &p, 0, 0);
    s.cam_pitch_deg = 60.0f;
    cam_frames(&p, &s, 60, kDt, 0, 1.0f, 0, 0, 0);
    CHECK(NEAR(s.cam_pitch_deg, 60.0f - 20.5f, 1e-2f), "auto-pitch 20.5 deg/s toward the zone");
    s.cam_pitch_deg = 0.0f;
    cam_frames(&p, &s, 30, kDt, 0, 1.0f, 0, 0, 0);
    CHECK(s.cam_pitch_deg == 0.0f, "inside the safe zone pitch is left alone");

    /* Pitch clamps */
    pa_state_init(&s, &p, 0, 0);
    cam_frames(&p, &s, 200, kDt, 0, 0, 0, 1.0f, 0);
    CHECK(s.cam_pitch_deg == 86.0f, "pitch max clamp");

    /* Sprint FOV */
    pa_state_init(&s, &p, 0, 0);
    cam_frames(&p, &s, 120, kDt, 0, 0, 0, 0, 1);
    CHECK(NEAR(s.cam_fov_deg, 95.0f, 0.05f), "sprint FOV");

    /* Stick look per frame (prototype) vs per second (fixed) */
    pa_state_t a, b;
    pa_state_init(&a, &p, 0, 0);
    pa_state_init(&b, &p, 0, 0);
    cam_frames(&p, &a, 60, 1.0f / 60.0f, 0, 0, 1.0f, 0, 0);
    cam_frames(&p, &b, 144, 1.0f / 144.0f, 0, 0, 1.0f, 0, 0);
    CHECK(NEAR(a.cam_yaw_deg, -150.0f, 1e-2f) && b.cam_yaw_deg < -300.0f, "prototype stick look is frame-rate dependent");
    pa_params_t f;
    pa_preset_defaults(PA_PRESET_FIXED, &f);
    pa_state_init(&a, &f, 0, 0);
    pa_state_init(&b, &f, 0, 0);
    cam_frames(&f, &a, 60, 1.0f / 60.0f, 0, 0, 1.0f, 0, 0);
    cam_frames(&f, &b, 144, 1.0f / 144.0f, 0, 0, 1.0f, 0, 0);
    CHECK(NEAR(a.cam_yaw_deg, -150.0f, 0.05f) && NEAR(b.cam_yaw_deg, -150.0f, 0.05f), "fixed stick look 150 deg/s");

    /* Pose */
    float pos[3] = {0, 0, 0}, pivot[3], cam[3], fwd[3];
    pa_state_init(&s, &p, 0, 0);
    pa_camera_pose(&p, &s, pos, pivot, cam, fwd);
    CHECK(NEAR(cam[2], pivot[2] + 6.0f, 1e-4f) && NEAR(fwd[2], -1.0f, 1e-5f), "camera sits behind (+Z) looking -Z");
}

static void test_move_basis_quirk(void) {
    pa_params_t p, f;
    pa_state_t  s;
    float d[3];
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    pa_preset_defaults(PA_PRESET_FIXED, &f);
    pa_state_init(&s, &p, 0, 0);
    s.cam_pitch_deg = -60.0f;
    float diag[2] = {1.0f, 1.0f};
    pa_move_direction(&f, &s, diag, d);
    CHECK(NEAR(atan2f(d[0], -d[2]), 0.7853982f, 1e-4f), "fixed: diagonal is 45 deg");
    pa_move_direction(&p, &s, diag, d);
    CHECK(atan2f(d[0], -d[2]) > 1.0f, "prototype: pitched camera skews diagonals toward strafe");
    float fwd[2] = {0.0f, 1.0f};
    pa_move_direction(&p, &s, fwd, d);
    CHECK(NEAR(d[2], -1.0f, 1e-5f), "pure forward stays full forward");
}

static void test_lock_on(void) {
    host_t h;
    host_init(&h, PA_PRESET_PROTOTYPE);
    pa_target_t t[3] = {
        {7, {0.0f, 0.0f, -10.0f}}, /* ahead of the camera (-Z) */
        {8, {0.0f, 0.0f, 10.0f}},  /* behind */
        {9, {0.0f, 0.0f, -30.0f}}, /* out of range */
    };
    host_tick_ex(&h, 0, 0, PA_BTN_LOCK_ON, NULL, 0, t, 3);
    CHECK((h.out.events & PA_EV_LOCK_ON) && h.s.lock_id == 7, "lock the target ahead in range");
    CHECK(NEAR(h.s.facing_rad, 3.1415927f, 1e-4f) || NEAR(h.s.facing_rad, -3.1415927f, 1e-4f),
          "locked facing points at the target");

    pa_camera_input_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.dt = kDt;
    h.s.cam_yaw_deg = 90.0f;
    for (int i = 0; i < 120; ++i) pa_camera_step(&h.p, &ci, &h.s);
    CHECK(NEAR(h.s.cam_yaw_deg, 0.0f, 1.0f), "locked camera yaws to the target");
    CHECK(h.s.cam_pitch_deg > 0.0f, "locked camera aims at the raised aim point");

    host_tick_ex(&h, 0, 0, 0, NULL, 0, t + 1, 2);
    CHECK((h.out.events & PA_EV_LOCK_OFF) && !h.s.locked, "target gone -> unlock");

    /* A stale candidate must neither mask a valid one nor corrupt an existing lock. */
    pa_target_t stale[] = {{-1, {0, 0, -5}}, {12, {1, 0, -5}}};
    host_init(&h, PA_PRESET_FIXED);
    host_tick_ex(&h, 0, 0, PA_BTN_LOCK_ON, NULL, 0, stale, 2);
    CHECK(h.s.locked && h.s.lock_id == 12, "negative target ids are skipped");
    stale[1].pos[0] = NAN;
    host_tick_ex(&h, 0, 0, 0, NULL, 0, stale, 2);
    CHECK((h.out.events & PA_EV_LOCK_OFF) && !h.s.locked && isfinite(h.s.facing_rad),
          "invalid tracked position releases lock without poisoning facing");

    /* Stick direction picks the target behind */
    host_init(&h, PA_PRESET_PROTOTYPE);
    host_tick_ex(&h, 0, -1.0f, PA_BTN_LOCK_ON, NULL, 0, t, 3);
    CHECK(h.s.lock_id == 8, "stick-back search picks the target behind");
    host_tick_ex(&h, 0, 0, 0, NULL, 0, t, 3);
    host_tick_ex(&h, 0, 0, PA_BTN_LOCK_ON, NULL, 0, t, 3);
    CHECK(!h.s.locked, "toggle press unlocks");

    /* Hold mode */
    host_init(&h, PA_PRESET_PROTOTYPE);
    h.p.lock_toggle = 0;
    host_tick_ex(&h, 0, 0, PA_BTN_LOCK_ON, NULL, 0, t, 3);
    CHECK(h.s.locked, "hold mode locks while held");
    host_tick_ex(&h, 0, 0, 0, NULL, 0, t, 3);
    CHECK(!h.s.locked, "hold mode releases");
}

static void test_guards(void) {
    pa_params_t p;
    pa_state_t  s;
    pa_output_t out;
    pa_input_t  in;
    pa_preset_defaults(PA_PRESET_PROTOTYPE, &p);
    pa_state_init(&s, &p, 0, 0);
    s.vel[0] = 3.0f;
    memset(&in, 0, sizeof(in));
    in.dt = 0.0f;
    CHECK(pa_step(&p, &in, &s, &out) == 0 && s.vel[0] == 3.0f && out.move_vel[0] == 3.0f, "dt 0 is a no-op");
    in.dt = NAN;
    CHECK(pa_step(&p, &in, &s, &out) == 0, "NaN dt is a no-op");
    in.dt = kDt;
    in.move[0] = NAN;
    s.vel[1] = INFINITY;
    pa_step(&p, &in, &s, &out);
    CHECK(isfinite(s.vel[0]) && isfinite(s.vel[1]) && isfinite(s.facing_rad), "non-finite input sanitized");

    pa_camera_input_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.dt = kDt;
    ci.mouse_px[0] = NAN;
    pa_camera_step(&p, &ci, &s);
    CHECK(isfinite(s.cam_yaw_deg), "camera ignores NaN mouse");

    /* Double-move write-back keeps a blocked axis blocked */
    pa_output_t o;
    memset(&o, 0, sizeof(o));
    o.double_move = 1;
    o.move_vel[0] = 40.0f;
    o.kept_vel[0] = 20.0f;
    o.move_vel[2] = 10.0f;
    o.kept_vel[2] = 5.0f;
    float slid[3] = {40.0f, 0.0f, 0.0f};
    pa_apply_move_result(&s, &o, slid);
    CHECK(s.vel[0] == 20.0f && s.vel[2] == 0.0f, "double-move write-back rescales per axis");

    CHECK(NEAR(pa_lerp_angle(3.0f, -3.0f, 0.5f), 3.1415927f, 1e-4f), "lerp_angle takes the short way");
    CHECK(pa_move_toward(0.0f, 5.0f, 2.0f) == 2.0f && pa_move_toward(4.5f, 5.0f, 2.0f) == 5.0f, "move_toward");

    float c[3], half[3], pos[3] = {0, 0, 0};
    pa_state_init(&s, &p, 0, 0);
    pa_attack_box(&p, &s, pos, c, half);
    CHECK(NEAR(c[2], 1.15f, 1e-4f) && NEAR(half[0], 1.888f, 1e-3f), "attack box in front of facing");
}

int main(void) {
    test_presets();
    test_variable_jump();
    test_gravity_branches();
    test_coyote();
    test_ground_movement();
    test_sprint_burst_and_stall();
    test_dash();
    test_dash_exit_speed();
    test_dive();
    test_pogo();
    test_hitstop();
    test_combo();
    test_camera();
    test_move_basis_quirk();
    test_lock_on();
    test_guards();

    if (g_failures) {
        fprintf(stderr, "pogo_action: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("pogo_action: all %d checks passed\n", g_checks);
    return 0;
}
