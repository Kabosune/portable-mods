/*
 * test_qm_pilot.c - Unit tests for the Titanfall 2 pilot kit in qm_physics:
 * sprint, double jump, slides, wall running, wall jumps, chaining and tick-rate consistency.
 */

#include "qm_physics.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
        out->normal[0] = k->nx;
        out->normal[1] = k->ny;
        out->normal[2] = 0.0f;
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
} ctl_t;

static void sim_init(sim_t* s, float hz) {
    memset(s, 0, sizeof(*s));
    qm_preset_defaults(QM_PRESET_TITANFALL2, &s->p);
    qm_state_init(&s->st, &s->p);
    s->w.floor = 1;
    s->dt = 1.0f / hz;
}

static void add_wall(sim_t* s, float nx, float ny, float d, float s0, float s1) {
    wall_t k = { nx, ny, d, s0, s1, 50.0f };
    s->w.walls[s->w.count++] = k;
}

static void tick(sim_t* s, ctl_t c) {
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = s->dt;
    in.wish_forward = c.f;
    in.wish_right = c.r;
    in.cam_yaw_rad = c.yaw;
    in.jump_pressed = c.jump;
    in.jump_held = c.jump;
    in.crouch_held = c.crouch;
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

static void run(sim_t* s, ctl_t c, float sec) {
    int n = (int)(sec / s->dt + 0.5f);
    for (int i = 0; i < n; ++i) tick(s, c);
}

static float spd(const sim_t* s) { return qm_horiz_speed(s->st.vel); }
static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

/* Player is at (x, 0) in the air next to a wall on their right (outward normal -X at x=1). */
static void sim_beside_wall(sim_t* s, float hz, float forward_speed) {
    sim_init(s, hz);
    add_wall(s, -1.0f, 0.0f, -1.0f, -1000.0f, 1000.0f);
    s->st.pos[0] = 0.95f;
    s->st.pos[2] = 3.0f;
    s->st.vel[0] = 1.0f;
    s->st.vel[1] = forward_speed;
    s->st.air_sec = 0.5f;
}

/* ---- Tests ---- */

static void test_preset(void) {
    qm_preset_id_t id = QM_PRESET_QUAKE_VQ3;
    CHECK(QM_PRESET_CUSTOM == 5 && QM_PRESET_TITANFALL2 == 6, "saved preset numbers keep their meaning");
    CHECK(qm_preset_from_name("tf2", &id) && id == QM_PRESET_TITANFALL2, "short name resolves");
    CHECK(qm_preset_from_name(qm_preset_key(QM_PRESET_TITANFALL2), &id) && id == QM_PRESET_TITANFALL2, "key round trip");
    CHECK(strcmp(qm_mode_name(QM_MODE_WALLRUN), "WALLRUN") == 0, "mode name");
    for (int i = 0; i < QM_PRESET_COUNT; ++i) {
        qm_params_t p;
        qm_preset_defaults((qm_preset_id_t)i, &p);
        if (i != QM_PRESET_TITANFALL2 && i != QM_PRESET_APEX_LEGENDS) {
            CHECK(!p.wall_run_enabled && !p.air_jump_count && p.sprint_speed == 0.0f && p.air_accel_abs == 0.0f,
                  "other presets leave the pilot kit off");
        }
    }
}

static void test_ground_speeds(void) {
    sim_t s;
    ctl_t c = { 1, 0, 0, 0, 0, 0 };
    sim_init(&s, 120);
    run(&s, c, 1.0f);
    CHECK(near(spd(&s), HU(173.5f), 0.1f), "walk speed");
    c.sprint = 1;
    run(&s, c, 1.0f);
    CHECK(near(spd(&s), HU(260.0f), 0.1f), "sprint speed");
    c.f = -1;
    run(&s, c, 1.0f);
    CHECK(near(spd(&s), HU(173.5f), 0.1f), "no sprint backwards");
    c.sprint = 0; c.crouch = 1;
    sim_init(&s, 120);
    c.f = 1;
    run(&s, c, 1.0f);
    CHECK(near(spd(&s), HU(80.0f), 0.1f), "crouch walk speed");
}

static void test_double_jump(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, press = fwd;
    press.jump = 1;
    sim_init(&s, 120);
    run(&s, fwd, 1.0f);
    tick(&s, press);
    CHECK(s.st.jumped && !s.st.air_jumped, "first press is a ground jump");
    CHECK(near(s.st.vel[2], HU(300.0f), 0.2f), "jump launch speed");
    run(&s, fwd, 0.6f);
    tick(&s, press);
    CHECK(s.st.air_jumped && near(s.st.vel[2], HU(300.0f), 0.2f), "double jump cancels the fall and relaunches");
    CHECK(near(spd(&s), HU(260.0f), 0.35f), "double jump along the heading keeps speed");
    run(&s, fwd, 0.3f);
    float vz = s.st.vel[2];
    tick(&s, press);
    CHECK(!s.st.air_jumped && s.st.vel[2] < vz, "only one double jump");
    run(&s, fwd, 2.0f);
    CHECK(s.st.air_jumps_used == 0, "landing restores it");

    /* Sideways: redirect at the price of some old velocity */
    ctl_t side = { 0, 1, 0, 1, 0, 0 };
    sim_init(&s, 120);
    s.st.pos[2] = 5.0f; s.st.vel[1] = 10.0f; s.st.air_sec = 1.0f;
    tick(&s, side);
    CHECK(near(s.st.vel[0], HU(180.0f), 0.2f), "sideways double jump pushes sideways");
    CHECK(near(s.st.vel[1], 10.0f - HU(180.0f), 0.1f), "and gives up part of the old heading");

    ctl_t idle_press = { 0, 0, 0, 1, 0, 0 };
    sim_init(&s, 120);
    s.st.pos[2] = 5.0f; s.st.vel[1] = 10.0f; s.st.vel[2] = 7.5f; s.st.air_sec = 1.0f;
    tick(&s, idle_press);
    CHECK(near(s.st.vel[1], 10.0f, 1e-3f), "no input keeps horizontal velocity");
    CHECK(near(s.st.vel[2], 7.5f + HU(150.0f), 0.2f), "early double jump tops up instead of replacing");
}

static void test_coyote_jump_is_not_a_double_jump(void) {
    sim_t s;
    ctl_t press = { 1, 0, 0, 1, 0, 1 }, fwd = { 1, 0, 0, 0, 0, 1 };
    sim_init(&s, 120);
    run(&s, fwd, 0.5f);
    s.w.floor = 0;
    run(&s, fwd, 0.1f);
    tick(&s, press);
    CHECK(s.st.jumped && s.st.air_jumps_used == 0, "late ledge jump still leaves the double jump");
}

static void test_sprint_slide(void) {
    sim_t s;
    ctl_t sprint = { 1, 0, 0, 0, 0, 1 }, slide = { 1, 0, 0, 0, 1, 1 };
    sim_init(&s, 120);
    run(&s, sprint, 1.0f);
    tick(&s, slide);
    CHECK(s.st.slide_started && s.st.mode == QM_MODE_SLIDE, "crouch out of sprint slides");
    CHECK(near(spd(&s), HU(400.0f), 0.1f), "entry boost: +150 units limited to 400");
    float before = spd(&s);
    run(&s, slide, 0.5f);
    CHECK(s.st.sliding && spd(&s) < before - 1.0f, "slide decays");
    run(&s, slide, 2.0f);
    CHECK(!s.st.sliding && near(spd(&s), HU(80.0f), 0.2f), "ends into a crouch walk");

    /* Boost cooldown is measured between slide starts */
    sim_init(&s, 120);
    run(&s, sprint, 1.0f);
    run(&s, slide, 0.1f);
    run(&s, sprint, 1.0f);
    before = spd(&s);
    tick(&s, slide);
    CHECK(s.st.slide_started && spd(&s) <= before, "no boost inside the cooldown");
    run(&s, sprint, 1.2f);
    before = spd(&s);
    tick(&s, slide);
    CHECK(s.st.slide_started && spd(&s) <= before, "an unboosted slide restarts the cooldown");
    run(&s, sprint, 2.1f);
    tick(&s, slide);
    CHECK(near(spd(&s), HU(400.0f), 0.1f), "boost returns after two seconds");
}

static void test_crouch_slide(void) {
    sim_t s;
    ctl_t walk = { 1, 0, 0, 0, 0, 0 }, slide = { 1, 0, 0, 0, 1, 0 };
    sim_init(&s, 120);
    run(&s, walk, 1.0f);
    float before = spd(&s);
    tick(&s, slide);
    CHECK(s.st.slide_started && spd(&s) <= before, "crouch while walking slides without a boost");
    CHECK(s.st.slide_cooldown <= 0.0f, "and leaves the sprint boost ready");

    ctl_t still = { 0, 0, 0, 0, 1, 0 };
    sim_init(&s, 120);
    run(&s, still, 0.5f);
    CHECK(!s.st.sliding, "crouching on the spot does not slide");

    /* Landing with crouch held goes straight into a slide and carries the momentum */
    sim_init(&s, 120);
    s.st.pos[2] = 1.0f; s.st.vel[1] = 12.0f; s.st.air_sec = 1.0f;
    run(&s, slide, 0.5f);
    CHECK(s.st.sliding && spd(&s) > 11.0f, "landing into a slide keeps air speed");

    /* Pulling back brakes, steering turns */
    sim_t brake;
    sim_init(&brake, 120);
    brake.st.vel[1] = 9.0f;
    s = brake;
    ctl_t back = { -1, 0, 0, 0, 1, 0 }, right = { 0, 1, 0, 0, 1, 0 };
    run(&brake, back, 0.25f);
    run(&s, right, 0.25f);
    CHECK(spd(&brake) < spd(&s) - 1.5f, "pulling back brakes the slide");
    CHECK(s.st.vel[0] > 0.2f && s.st.vel[0] < 1.0f, "steering is mild");
}

static void sim_preset(sim_t* s, qm_preset_id_t id, int no_cooldown) {
    sim_init(s, 120);
    qm_preset_defaults(id, &s->p);
    s->p.slide_no_cooldown = no_cooldown;
    qm_state_init(&s->st, &s->p);
}

static int boosted(const sim_t* s) { return s->st.slide_started && s->st.slide_boost_given > 0.1f; }

/* Hold crouch and count boosts */
static int hold_slide(sim_t* s, float sec) {
    ctl_t slide = { 1, 0, 0, 0, 1, 1 };
    int n = 0;
    for (int i = 0; i < (int)(sec / s->dt); ++i) { tick(s, slide); n += boosted(s); }
    return n;
}

/* Ten seconds of crouch tapping (and hopping) on flat ground; returns the top speed */
static float spam_slides(qm_preset_id_t id, int no_cooldown, int down, int up, int hop) {
    sim_t s;
    sim_preset(&s, id, no_cooldown);
    ctl_t c = { 1, 0, 0, 0, 0, 1 };
    run(&s, c, 1.0f);
    float top = 0.0f;
    for (int i = 0; i < 1200; ++i) {
        c.crouch = i % (down + up) < down;
        c.jump = hop && i % (down + up) == down - 1;
        tick(&s, c);
        top = fmaxf(top, spd(&s));
    }
    return top;
}

static void test_slide_boost_cooldown(void) {
    static const qm_preset_id_t games[] = { QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS };
    ctl_t run_c = { 1, 0, 0, 0, 0, 1 };
    for (int g = 0; g < 2; ++g) {
        for (int free_boost = 0; free_boost < 2; ++free_boost) {
            sim_t s;
            sim_preset(&s, games[g], free_boost);
            CHECK(near(s.p.slide_cooldown_sec, 2.0f, 1e-6f) && s.p.slide_cooldown_on_start, "both games: 2 s between slide starts");
            run(&s, run_c, 1.0f);
            float before = spd(&s);
            CHECK(hold_slide(&s, 0.2f) == 1 && near(s.st.slide_boost_given, fminf(HU(150.0f), HU(400.0f) - before), 0.05f), "first slide boosts");
            for (int i = 0; i < 240 && s.st.sliding; ++i) tick(&s, run_c);
            run(&s, run_c, 0.1f);
            CHECK(hold_slide(&s, 0.2f) == free_boost, free_boost ? "a new slide boosts again at once" : "Classic: no boost inside 2 s");
            for (int i = 0; i < 240 && s.st.sliding; ++i) tick(&s, run_c);
            run(&s, run_c, 2.1f);
            CHECK(hold_slide(&s, 0.2f) == 1, "after the cooldown both boost");
        }
        /* One press, one boost: holding, and losing the floor for a moment, never boost again */
        sim_t s;
        sim_preset(&s, games[g], 1);
        run(&s, run_c, 1.0f);
        int n = hold_slide(&s, 0.3f);
        for (int k = 0; k < 6; ++k) {
            s.st.pos[2] = 0.01f;
            s.st.vel[2] = 0.3f;
            n += hold_slide(&s, 0.2f);
        }
        CHECK(n + hold_slide(&s, 3.0f) == 1, "one crouch press gives one boost, bumps or not");
        /* Landing from a real hop with crouch held is a new slide */
        sim_preset(&s, games[g], 1);
        run(&s, run_c, 1.0f);
        n = hold_slide(&s, 0.6f);
        s.st.pos[2] = 0.5f;
        CHECK(n == 1 && hold_slide(&s, 1.0f) == 1, "a landing slide can boost again");
    }
    /* Spamming cannot run away: never faster than the best Classic reaches by tapping or slide hopping */
    static const int rhythm[][2] = { { 1, 1 }, { 6, 6 }, { 12, 12 }, { 24, 12 }, { 50, 30 }, { 60, 90 } };
    for (int id = 0; id < QM_PRESET_COUNT; ++id) {
        qm_params_t p;
        qm_preset_defaults((qm_preset_id_t)id, &p);
        CHECK(!p.slide_no_cooldown, "presets are Classic");
        if (!p.slide_enabled) continue;
        float best[2] = { 0, 0 };
        for (int hop = 0; hop < 2; ++hop) {
            float top[2] = { 0, 0 };
            for (int m = 0; m < 2; ++m)
                for (int k = 0; k < 6; ++k) top[m] = fmaxf(top[m], spam_slides((qm_preset_id_t)id, m, rhythm[k][0], rhythm[k][1], hop));
            printf("%-22s %s: top %.1f m/s without cooldown, %.1f Classic\n", qm_preset_name((qm_preset_id_t)id), hop ? "slide hops" : "crouch taps", top[1], top[0]);
            for (int m = 0; m < 2; ++m) best[m] = fmaxf(best[m], top[m]);
        }
        CHECK(best[1] <= best[0] + 0.1f, "slide spam is never faster than the best of Classic");
    }
}

static float slope_slide(float ny, float seconds) {
    sim_t s;
    sim_init(&s, 120);
    s.st.vel[1] = 8.0f;
    s.st.slide_cooldown = 2.0f;
    for (int i = 0; i < (int)(seconds * 120.0f); ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = s.dt;
        in.crouch_held = 1;
        in.on_ground = 1;
        in.slope_normal[1] = ny;
        in.slope_normal[2] = sqrtf(1.0f - ny * ny);
        qm_step(&s.p, &in, &s.st, &s.st);
    }
    return spd(&s);
}

static void test_slope_slide(void) {
    float flat = slope_slide(0.0f, 0.6f), down = slope_slide(0.42f, 0.6f), up = slope_slide(-0.42f, 0.6f);
    CHECK(down > 8.5f && down > flat + 2.0f, "downhill speeds the slide up");
    CHECK(up < flat - 1.0f, "uphill slows it down");
}

static void test_slide_hop(void) {
    sim_t s;
    ctl_t sprint = { 1, 0, 0, 0, 0, 1 }, slide = { 1, 0, 0, 0, 1, 0 }, hop = { 1, 0, 0, 1, 1, 0 };
    sim_init(&s, 120);
    run(&s, sprint, 1.0f);
    run(&s, slide, 0.05f);
    tick(&s, hop);
    CHECK(s.st.slide_jumped && spd(&s) < HU(270.0f), "instant crouch-jump hands the boost back");

    sim_init(&s, 120);
    run(&s, sprint, 1.0f);
    run(&s, slide, 0.42f);
    float before = spd(&s);
    tick(&s, hop);
    CHECK(s.st.slide_jumped && spd(&s) >= before - 0.05f, "a settled slide hop keeps its speed");
    CHECK(near(s.st.vel[2], HU(273.9f), 0.2f), "slide jump height");

    sim_init(&s, 120);
    s.st.vel[1] = HU(320.0f);
    s.st.slide_cooldown = 2.0f;
    run(&s, slide, 0.05f);
    tick(&s, hop);
    CHECK(near(spd(&s), HU(350.0f), 0.05f), "slightly slow slide hops are raised to the hop speed");

    /* Hopping again and again keeps far more speed than running it off on the ground */
    ctl_t air = { 0, 0, 0, 0, 1, 0 };
    ctl_t air_hop = { 0, 0, 0, 1, 1, 0 };
    sim_init(&s, 120);
    s.st.vel[1] = 12.0f;
    s.st.duck_sec = 1.0f;
    s.st.slide_cooldown = 2.0f;
    int hops = 0;
    for (int i = 0; i < 480; ++i) {
        int land = s.st.pos[2] <= 0.0f && s.st.vel[2] <= 0.0f && s.st.sliding;
        tick(&s, land ? air_hop : air);
        hops += s.st.slide_jumped;
    }
    CHECK(hops >= 3 && spd(&s) > 11.0f, "slide hops carry momentum");
}

static void test_air_control(void) {
    sim_t s;
    ctl_t right = { 0, 1, 0, 0, 0, 0 };
    sim_init(&s, 120);
    s.w.floor = 0;
    s.st.vel[1] = 8.0f;
    s.st.air_sec = 1.0f;
    run(&s, right, 0.05f);
    CHECK(near(s.st.vel[0], HU(25.0f), 0.05f), "air acceleration 500 units/s^2");
    run(&s, right, 0.5f);
    CHECK(s.st.vel[0] > HU(59.0f) && s.st.vel[0] < HU(63.0f), "limited to 60 units/s of sideways push");
    CHECK(near(s.st.vel[1], 8.0f, 0.1f), "without braking the heading");

    /* Keyboard lurch: a fresh key soon after a jump bends the path, up to 182 units/s of change */
    ctl_t press = { 1, 0, 0, 1, 0, 1 }, fwd = { 1, 0, 0, 0, 0, 1 };
    sim_init(&s, 120);
    run(&s, fwd, 1.0f);
    tick(&s, press);
    run(&s, fwd, 0.05f);
    float before = spd(&s);
    tick(&s, right);
    CHECK(s.st.tap_strafed && s.st.vel[0] > 3.0f, "lurch turns toward the key");
    CHECK(spd(&s) <= before + 0.1f, "lurch adds no speed");
}

static void test_wall_attach(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 };
    sim_beside_wall(&s, 120, 6.6f);
    tick(&s, fwd);
    CHECK(s.st.wall_running && s.st.wall_run_started && s.st.mode == QM_MODE_WALLRUN, "right wall attach");
    CHECK(near(s.st.wall_normal[0], -1.0f, 1e-4f), "outward normal");
    CHECK(s.st.vel[2] > HU(200.0f), "lift on contact");
    run(&s, fwd, 0.4f);
    CHECK(s.st.view_roll_deg < -8.0f, "right wall leans the camera left");

    sim_init(&s, 120);
    add_wall(&s, 1.0f, 0.0f, -1.0f, -1000.0f, 1000.0f);
    s.st.pos[0] = -0.95f; s.st.pos[2] = 3.0f;
    s.st.vel[0] = -1.0f; s.st.vel[1] = 6.6f; s.st.air_sec = 0.5f;
    run(&s, fwd, 0.4f);
    CHECK(s.st.wall_running && s.st.view_roll_deg > 8.0f, "left wall is the mirror image");

    /* Rejections */
    ctl_t crouch = fwd;
    crouch.crouch = 1;
    sim_beside_wall(&s, 120, 6.6f);
    tick(&s, crouch);
    CHECK(!s.st.wall_running, "crouched players do not attach");

    sim_beside_wall(&s, 120, 6.6f);
    s.st.vel[0] = -2.0f;
    tick(&s, fwd);
    CHECK(!s.st.wall_running, "moving away does not attach");

    ctl_t idle = { 0, 0, 0, 0, 0, 0 };
    sim_beside_wall(&s, 120, 0.5f);
    s.st.vel[0] = 0.2f;
    tick(&s, idle);
    CHECK(!s.st.wall_running, "too slow to attach");

    sim_beside_wall(&s, 120, 6.6f);
    s.st.air_sec = 0.0f;
    tick(&s, fwd);
    CHECK(!s.st.wall_running, "not in the first instant off the ground");

    sim_beside_wall(&s, 120, 6.6f);
    s.st.pos[0] = 0.4f;
    s.st.vel[0] = 0.0f;
    tick(&s, fwd);
    CHECK(!s.st.wall_running, "out of reach");

    sim_beside_wall(&s, 120, 6.6f);
    s.st.pos[2] = 0.0f; s.st.vel[2] = 0.0f;
    tick(&s, fwd);
    CHECK(!s.st.wall_running, "running past a wall on the ground does not attach");
}

static void test_wall_speed(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, idle = { 0, 0, 0, 0, 0, 0 }, back = { -1, 0, 0, 0, 0, 0 };
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, fwd, 1.0f);
    CHECK(s.st.wall_running && near(fabsf(s.st.vel[1]), HU(375.0f), 0.15f), "speeds up to 1500/4 units/s");
    sim_beside_wall(&s, 120, 14.0f);
    run(&s, fwd, 1.0f / 30.0f);
    CHECK(s.st.vel[1] > HU(425.0f) && s.st.vel[1] < 14.0f, "fast entries bleed off, they are not clamped");
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, idle, 0.5f);
    CHECK(fabsf(s.st.vel[1]) < 1.5f, "letting go of the stick slows down");
    sim_beside_wall(&s, 120, -6.6f);
    run(&s, back, 0.8f);
    CHECK(s.st.wall_running && fabsf(s.st.vel[1]) < HU(70.0f), "backwards is slow");

    /* Follows a gentle bend, refuses a hard corner */
    sim_beside_wall(&s, 120, 6.6f);
    tick(&s, fwd);
    s.w.walls[0].nx = -cosf(0.3f); s.w.walls[0].ny = -sinf(0.3f);
    s.w.walls[0].d = s.st.pos[0] * s.w.walls[0].nx + s.st.pos[1] * s.w.walls[0].ny - 0.01f;
    float before = spd(&s);
    tick(&s, fwd);
    CHECK(s.st.wall_running && spd(&s) > before * 0.95f, "gentle bends keep the run and the speed");
}

static void test_wall_gravity_and_limit(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 };
    sim_beside_wall(&s, 120, 6.6f);
    tick(&s, fwd);
    float z0 = s.st.pos[2], peak = z0, t = 0.0f;
    while (s.st.wall_running && t < 4.0f) {
        tick(&s, fwd);
        peak = fmaxf(peak, s.st.pos[2]);
        t += s.dt;
    }
    CHECK(near(t, 1.75f, 0.03f), "lets go at the time limit");
    CHECK(s.st.wall_run_ended && s.st.wall_weak, "timeout is a fall, not a jump");
    CHECK(near(s.st.vel[0], -HU(70.0f), 0.15f), "nudged off the wall");
    CHECK(peak > z0 + 1.0f && peak < z0 + 4.0f, "rises first");
    CHECK(s.st.pos[2] < peak - 1.0f && s.st.vel[2] < -1.0f, "then sinks as grip goes");

    /* Next wall without a jump in between has no lift */
    s.st.has_last_wall = 0;
    s.st.pos[0] = 0.95f; s.st.vel[0] = 1.0f; s.st.vel[2] = -2.0f;
    tick(&s, fwd);
    CHECK(s.st.wall_running && s.st.vel[2] < -1.0f, "no lift after falling off");
}

static void test_wall_fall_off(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, away = { 0, -1, 0, 0, 0, 0 }, crouch = { 1, 0, 0, 0, 1, 0 };
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, fwd, 0.3f);
    tick(&s, away);
    CHECK(s.st.wall_running, "a brief tap away holds");
    run(&s, away, 0.08f);
    CHECK(!s.st.wall_running, "steering away lets go");
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, fwd, 0.3f);
    tick(&s, crouch);
    CHECK(!s.st.wall_running && s.st.wall_weak, "crouch drops off");
    sim_beside_wall(&s, 120, 6.6f);
    s.w.walls[0].s0 = -2.0f; /* tangent runs towards -Y, so the wall ends at y = 2 */
    run(&s, fwd, 0.6f);
    CHECK(!s.st.wall_running && s.st.pos[1] > 2.0f && s.st.vel[1] > 7.0f, "running off the end keeps speed");
    sim_beside_wall(&s, 120, 6.6f);
    s.w.walls[0].top = 5.2f;
    run(&s, fwd, 0.8f);
    CHECK(s.st.pos[2] < 5.2f, "does not pop over the wall top");
}

static void test_wall_jump(void) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, jump = { 1, 0, 0, 1, 0, 1 };
    sim_beside_wall(&s, 120, 6.6f);
    s.st.air_jumps_used = 1;
    run(&s, fwd, 0.7f);
    CHECK(s.st.air_jumps_used == 0, "wall contact restores the double jump");
    float along = s.st.vel[1];
    tick(&s, jump);
    CHECK(s.st.wall_jumped && !s.st.wall_running && !s.st.air_jumped, "jump on a wall is a wall jump");
    CHECK(near(s.st.vel[0], -HU(205.0f), 0.1f), "outward push");
    CHECK(near(s.st.vel[1], along + HU(80.0f), 0.15f), "adds speed along the input");
    CHECK(near(s.st.vel[2], HU(230.0f), 0.2f), "upward push");
    tick(&s, jump);
    CHECK(s.st.air_jumped, "double jump still available afterwards");

    /* Same wall again: only from lower down */
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, fwd, 0.3f);
    tick(&s, jump);
    float z = s.st.last_wall_z;
    s.st.pos[0] = 0.95f; s.st.vel[0] = 1.0f; s.st.wall_repel_timer = 0.0f; s.st.pos[2] = z + 0.5f;
    tick(&s, fwd);
    CHECK(!s.st.wall_running, "same wall refuses from above the last height");
    s.st.pos[0] = 0.95f; s.st.vel[0] = 1.0f; s.st.pos[2] = z - 0.5f;
    tick(&s, fwd);
    CHECK(s.st.wall_running, "same wall accepts from below");
}

/* A run that ends by itself in one of five ways, then a jump `late` seconds after the end. */
enum { END_EDGE, END_TIMEOUT, END_AWAY, END_CROUCH, END_CORNER, END_COUNT };
static void end_run(sim_t* s, int how, float hz) {
    ctl_t c = { 1, 0, 0, 0, 0, 1 };
    sim_beside_wall(s, hz, 6.6f);
    s->st.pos[2] = 20.0f;
    if (how == END_EDGE || how == END_CORNER) s->w.walls[0].s0 = -4.0f;
    if (how == END_CORNER) add_wall(s, 0.0f, 1.0f, 4.0f, -1000.0f, -1.05f); /* turns away past the edge */
    run(s, c, 0.3f);
    if (how == END_AWAY) c.r = -1, c.f = 0;
    if (how == END_CROUCH) c.crouch = 1;
    for (int i = 0; i < (int)(3.0f * hz) && s->st.wall_running; ++i) tick(s, c);
}

static void test_wall_coyote(void) {
    static const char* const names[END_COUNT] = { "edge", "timeout", "steering away", "crouch", "corner" };
    static const float rates[] = { 30.0f, 60.0f, 120.0f, 240.0f };
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, jump = { 1, 0, 0, 1, 0, 1 };
    sim_t s;
    for (int r = 0; r < 4; ++r) {
        for (int how = 0; how < END_COUNT; ++how) {
            char msg[128];
            end_run(&s, how, rates[r]);
            int ended = !s.st.wall_running && s.st.wall_coyote_timer > 0.0f;
            sim_t late = s, none = s;
            run(&s, fwd, 0.14f);
            tick(&s, jump);
            snprintf(msg, sizeof(msg), "%s at %.0f Hz: jump 0.15 s later is a full wall jump", names[how], rates[r]);
            CHECK(ended && s.st.wall_jumped && !s.st.air_jumped && s.st.air_jumps_used == 0 &&
                  near(s.st.vel[0], -HU(205.0f), 0.4f) && near(s.st.vel[2], HU(230.0f), 0.7f), msg);
            tick(&s, jump);
            snprintf(msg, sizeof(msg), "%s at %.0f Hz: then one double jump, no second wall jump", names[how], rates[r]);
            int once = s.st.air_jumped && !s.st.wall_jumped;
            tick(&s, jump);
            CHECK(once && !s.st.air_jumped && !s.st.wall_jumped, msg);
            run(&late, fwd, 0.24f);
            tick(&late, jump);
            snprintf(msg, sizeof(msg), "%s at %.0f Hz: after the window it is a double jump", names[how], rates[r]);
            CHECK(late.st.air_jumped && !late.st.wall_jumped, msg);
            none.p.wall_coyote_sec = 0.0f;
            none.st.wall_coyote_timer = 0.0f;
            tick(&none, jump);
            CHECK(none.st.air_jumped && !none.st.wall_jumped, "without a window it is a double jump");
        }
    }

    /* A jump made on the wall leaves no window behind */
    sim_beside_wall(&s, 120, 6.6f);
    run(&s, fwd, 0.3f);
    tick(&s, jump);
    CHECK(s.st.wall_jumped && s.st.wall_coyote_timer == 0.0f, "a wall jump leaves no second one");

    /* Everything else that closes the window */
    end_run(&s, END_EDGE, 120);
    s.st.pos[2] = 0.0f; s.st.vel[2] = -1.0f;
    tick(&s, fwd);
    CHECK(s.st.wall_coyote_timer == 0.0f, "landing closes the window");
    tick(&s, jump);
    CHECK(s.st.jumped && !s.st.wall_jumped, "a jump after landing is a ground jump");

    end_run(&s, END_EDGE, 120);
    add_wall(&s, 1.0f, 0.0f, s.st.pos[0] - 0.05f, -1000.0f, 1000.0f);
    s.st.vel[0] = -1.0f;
    tick(&s, fwd);
    CHECK(s.st.wall_running && s.st.wall_coyote_timer == 0.0f, "the next wall replaces the old one");
    tick(&s, jump);
    CHECK(s.st.wall_jumped && s.st.vel[0] > 4.0f, "and is the one jumped off");

    end_run(&s, END_EDGE, 120);
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = s.dt;
    in.wish_forward = 1.0f;
    in.jump_pressed = in.leave_wall = 1;
    qm_step(&s.p, &in, &s.st, &s.st);
    CHECK(s.st.air_jumped && !s.st.wall_jumped, "a grapple pulling off the wall closes the window");

    end_run(&s, END_EDGE, 120);
    s.p.wall_run_enabled = 0;
    tick(&s, jump);
    CHECK(s.st.air_jumped && !s.st.wall_jumped, "switching wall running off closes the window");

    end_run(&s, END_EDGE, 120);
    qm_state_init(&s.st, &s.p);
    CHECK(s.st.wall_coyote_timer == 0.0f, "a reset closes the window");
}

/* Bounce between two facing walls 3.6 m apart, holding forward. Returns final along-wall speed. */
static float chain(float hz, int* walls, float* max_y, float* z) {
    sim_t s;
    sim_init(&s, hz);
    s.w.floor = 0;
    add_wall(&s, -1.0f, 0.0f, -1.8f, -1000.0f, 1000.0f);
    add_wall(&s, 1.0f, 0.0f, -1.8f, -1000.0f, 1000.0f);
    s.st.pos[0] = 1.7f; s.st.pos[2] = 5.0f;
    s.st.vel[0] = 2.0f; s.st.vel[1] = HU(260.0f); s.st.air_sec = 1.0f;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, jump = { 1, 0, 0, 1, 0, 1 };
    float speed = 0.0f;
    int n = (int)(5.0f * hz + 0.5f);
    *walls = 0;
    for (int i = 0; i < n; ++i) {
        tick(&s, s.st.wall_running && s.st.wall_run_sec >= 0.199f ? jump : fwd);
        *walls += s.st.wall_run_started;
        if (s.st.wall_jumped) speed = fabsf(s.st.vel[1]);
    }
    *max_y = s.st.pos[1];
    *z = s.st.pos[2];
    return speed;
}

static void test_wall_chain(void) {
    int walls = 0;
    float y = 0.0f, z = 0.0f;
    float v = chain(120, &walls, &y, &z);
    CHECK(walls >= 4, "alternating walls chain without touching the ground");
    CHECK(v > HU(420.0f), "chaining builds more speed than a single wall gives");
    CHECK(z > 4.0f, "and holds height");
}

/* A scripted mixed route compared across tick rates. */
static void route(float hz, float out[8]) {
    sim_t s;
    ctl_t fwd = { 1, 0, 0, 0, 0, 1 }, jump = { 1, 0, 0, 1, 0, 1 }, slide = { 1, 0, 0, 0, 1, 1 };
    sim_init(&s, hz);
    run(&s, fwd, 1.0f);
    out[0] = spd(&s);
    run(&s, slide, 0.6f);
    out[1] = spd(&s);
    tick(&s, jump);
    run(&s, fwd, 0.4f);
    tick(&s, jump);
    run(&s, fwd, 0.4f);
    out[2] = s.st.pos[2];
    out[3] = s.st.pos[1];
    sim_beside_wall(&s, hz, HU(260.0f));
    run(&s, fwd, 0.8f);
    out[4] = spd(&s);
    out[5] = s.st.pos[2];
    tick(&s, jump);
    run(&s, fwd, 0.4f);
    out[6] = s.st.pos[1];
    out[7] = s.st.pos[2];
}

static void test_tick_rates(void) {
    static const float rates[4] = { 30.0f, 60.0f, 120.0f, 240.0f };
    static const float tol[8] = { 0.15f, 0.30f, 0.35f, 0.90f, 0.15f, 0.35f, 0.60f, 0.45f };
    float ref[8];
    int ref_walls = 0;
    float ref_y = 0.0f, ref_z = 0.0f;
    route(240.0f, ref);
    float ref_v = chain(240.0f, &ref_walls, &ref_y, &ref_z);
    for (int i = 0; i < 4; ++i) {
        float got[8];
        route(rates[i], got);
        for (int k = 0; k < 8; ++k) {
            if (!near(got[k], ref[k], tol[k])) {
                fprintf(stderr, "  %g Hz value %d: %f vs %f\n", (double)rates[i], k, (double)got[k], (double)ref[k]);
            }
            CHECK(near(got[k], ref[k], tol[k]), "route matches across tick rates");
        }
        int walls = 0;
        float y = 0.0f, z = 0.0f;
        float v = chain(rates[i], &walls, &y, &z);
        if (abs(walls - ref_walls) > 1 || !near(v, ref_v, 0.5f) || !near(y, ref_y, 3.0f)) {
            fprintf(stderr, "  %g Hz chain: %d walls %.2f m/s y %.2f vs %d %.2f %.2f\n", (double)rates[i], walls,
                    (double)v, (double)y, ref_walls, (double)ref_v, (double)ref_y);
        }
        CHECK(abs(walls - ref_walls) <= 1 && near(v, ref_v, 0.5f) && near(y, ref_y, 3.0f), "chain matches across tick rates");
    }
}

int main(void) {
    test_preset();
    test_ground_speeds();
    test_double_jump();
    test_coyote_jump_is_not_a_double_jump();
    test_sprint_slide();
    test_crouch_slide();
    test_slide_boost_cooldown();
    test_slope_slide();
    test_slide_hop();
    test_air_control();
    test_wall_attach();
    test_wall_speed();
    test_wall_gravity_and_limit();
    test_wall_fall_off();
    test_wall_jump();
    test_wall_coyote();
    test_wall_chain();
    test_tick_rates();
    if (g_failures) {
        fprintf(stderr, "%d of %d pilot checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("All %d pilot movement checks passed.\n", g_checks);
    return 0;
}
