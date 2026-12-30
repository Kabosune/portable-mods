/*
 * test_qm_apex.c - Unit tests for the Apex Legends preset (values from the game's data, see
 * APEX_INTEGRATION.md), its climb and mantle timing, and the unchanged values of the original port ("apex_classic").
 */

#include "qm_physics.h"
#include "qm_traversal.h"

#include <math.h>
#include <stdio.h>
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

static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

typedef struct sim {
    qm_params_t p;
    qm_state_t  st;
    float       hz;
} sim_t;

typedef struct ctl {
    float f, r, yaw;
    int   jump, crouch;
} ctl_t;

static void sim_init(sim_t* s, float hz, float speed_hu) {
    memset(s, 0, sizeof(*s));
    qm_preset_defaults(QM_PRESET_APEX_LEGENDS, &s->p);
    qm_state_init(&s->st, &s->p);
    s->hz = hz;
    s->st.vel[1] = HU(speed_hu);
}

static float spd(const sim_t* s) { return qm_horiz_speed(s->st.vel) / 0.0254f; }

static void tick(sim_t* s, ctl_t c) {
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 1.0f / s->hz;
    in.wish_forward = c.f;
    in.wish_right = c.r;
    in.cam_yaw_rad = c.yaw;
    in.jump_pressed = in.jump_held = c.jump;
    in.crouch_held = c.crouch;
    in.sprint_held = !c.crouch;
    in.on_ground = s->st.pos[2] <= 0.0f && s->st.vel[2] <= 0.0f;
    qm_step(&s->p, &in, &s->st, &s->st);
    if (s->st.pos[2] < 0.0f) s->st.pos[2] = 0.0f;
}

static void run(sim_t* s, ctl_t c, float sec) {
    int n = (int)(sec * s->hz + 0.5f);
    for (int i = 0; i < n; ++i) tick(s, c);
}

/* Ticks until the feet are down again; returns the highest point in game units */
static float fly(sim_t* s, ctl_t c) {
    float top = 0.0f;
    for (int i = 0; i < (int)(3 * s->hz); ++i) {
        tick(s, c);
        top = fmaxf(top, s->st.pos[2]);
        if (s->st.pos[2] <= 0.0f && s->st.vel[2] <= 0.0f) break;
    }
    return top / 0.0254f;
}

static int height_ok(const sim_t* s, float got, float want) {
    return near(got, want, 0.3f + 66.0f / s->hz); /* recovering height: 65 units per second */
}

static const ctl_t RUN = { .f = 1 }, IDLE = { 0 }, DUCK = { .f = 1, .crouch = 1 }, HOP = { .f = 1, .jump = 1 };
static const float RATES[] = { 30, 60, 120, 240 };

static void test_presets(void) {
    qm_preset_id_t id = QM_PRESET_QUAKE_VQ3;
    CHECK(QM_PRESET_APEX_LEGENDS == 3 && QM_PRESET_CUSTOM == 5 && QM_PRESET_TITANFALL2 == 6 &&
          QM_PRESET_APEX_CLASSIC == 7, "saved preset numbers keep their meaning");
    CHECK(qm_preset_from_name("apex_classic", &id) && id == QM_PRESET_APEX_CLASSIC, "classic key");
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        const qm_preset_id_t preset = (qm_preset_id_t)p;
        const char* name = qm_preset_name(preset);
        const char* label = qm_preset_label(preset);
        const int estimate = preset == QM_PRESET_QUAKE_VQ3 || preset == QM_PRESET_QUAKE_CPMA || preset == QM_PRESET_HALF_LIFE || preset == QM_PRESET_DEADLOCK;
        CHECK(qm_preset_is_estimate(preset) == estimate && strncmp(label, name, strlen(name)) == 0 &&
              strcmp(label + strlen(name), estimate ? " (estimate)" : "") == 0, label);
        CHECK(strstr(name, "estimate") == NULL && qm_preset_from_name(qm_preset_key(preset), &id) && id == preset, "names and keys stay as they are");
    }
    CHECK(qm_preset_from_name("apex", &id) && id == QM_PRESET_APEX_LEGENDS, "apex still means Apex Legends");

    qm_params_t p;
    qm_preset_defaults(QM_PRESET_APEX_LEGENDS, &p);
    CHECK(!p.wall_run_enabled && !p.air_jump_count, "no wall running or double jump in Apex");

    /* Classic is a fixed set: the values it had before game data */
    qm_params_t c, e;
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &c);
    memset(&e, 0, sizeof(e));
    e.max_speed = 7.5f;            e.ground_accel = 11.0f;         e.air_accel = 45.0f;
    e.air_wish_cap = 1.10f;        e.friction = 5.5f;              e.stop_speed = 2.2f;
    e.gravity = 19.0f;             e.jump_speed = 6.8f;            e.coyote_time_sec = 0.10f;
    e.jump_buffer_sec = 0.12f;     e.slide_enabled = 1;            e.slide_min_speed = 4.5f;
    e.slide_exit_speed = 1.8f;     e.slide_boost = 3.8f;           e.slide_friction = 0.45f;
    e.slide_steer_accel = 2.5f;    e.slide_slope_accel = 22.0f;    e.slide_max_speed = 17.0f;
    e.slide_cooldown_sec = 1.2f;   e.slide_jump_boost = 1.8f;      e.tap_strafe_enabled = 1;
    e.tap_strafe_window_sec = .40f; e.tap_strafe_full_sec = .20f;  e.tap_strafe_strength = 0.55f;
    e.tap_strafe_retention = .97f; e.wall_bounce_enabled = 1;      e.wall_bounce_probe_dist = 0.90f;
    e.wall_bounce_push = 6.5f;     e.wall_bounce_up = 6.2f;        e.wall_bounce_cooldown = 0.35f;
    /* dash settings are filled in for every preset but switched off here */
    e.dash_max_stamina = 3;             e.dash_stamina_cost = 1.0f;        e.dash_recharge_sec = 5.0f;
    e.dash_impulse = 13.5f;             e.dash_duration_sec = 0.28f;       e.dash_jump_window_start_sec = 0.06f;
    e.dash_jump_window_end_sec = 0.36f; e.dash_jump_boost = 4.2f;          e.dash_jump_up_bonus = 1.0f;
    const float *a = (const float*)&c, *b = (const float*)&e;
    for (size_t i = 0; i < sizeof(c) / sizeof(float); ++i) {
        if (memcmp(a + i, b + i, sizeof(float))) fprintf(stderr, "classic word %d: %g, was %g\n", (int)i, a[i], b[i]);
    }
    CHECK(!memcmp(&c, &e, sizeof(c)), "classic keeps every old value and none of the new ones");
}

static void test_ground(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 0);
        /* 120/2500 + 53.5/450 = 0.167 s to walk speed, then 0.865 s to sprint speed */
        run(&s, RUN, 0.2f);
        CHECK(near(spd(&s), 173.5f + (0.2f - 0.1669f) * 100.0f, 1.5f), "quick start, slow build to sprint");
        run(&s, RUN, 1.0f);
        CHECK(near(spd(&s), 260.0f, 0.1f), "sprint speed");
        run(&s, IDLE, 0.1f);
        CHECK(near(spd(&s), 135.0f, 0.5f), "fixed braking without input");
        run(&s, IDLE, 0.2f);
        CHECK(spd(&s) < 0.01f, "full stop");
        run(&s, (ctl_t){ .f = 1, .crouch = 1 }, 0.5f);
        CHECK(near(spd(&s), 80.0f, 0.1f) && !s.st.sliding, "crouch walk");

        /* Crouched braking is stronger, and crouching while already running fast enough without a press does nothing */
        sim_init(&s, RATES[k], 190);
        run(&s, (ctl_t){ .crouch = 1 }, 0.1f);
        CHECK(near(spd(&s), 40.0f, 1.0f), "1500 while crouched");

        /* No sprint sideways: 173.5, but a diagonal is fine */
        sim_init(&s, RATES[k], 0);
        run(&s, (ctl_t){ .f = 0.5f, .r = 0.866f }, 2.0f);
        CHECK(near(spd(&s), 173.5f, 0.2f), "60 degrees off is a walk");
        run(&s, (ctl_t){ .f = 1, .r = 1 }, 2.0f);
        CHECK(near(spd(&s), 260.0f, 0.2f), "a diagonal sprints");
    }
}

/* A sharp turn costs speed: only the total speed picks the rate, so it does not start again at 2500 */
static void test_ground_turn(void) {
    float x[4], y[4];
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 260);
        run(&s, (ctl_t){ .f = 1, .yaw = -1.5707963f }, 0.0667f);
        x[k] = s.st.vel[0] / 0.0254f;
        y[k] = s.st.vel[1] / 0.0254f;
        CHECK(near(y[k], 260.0f - 1250.0f * 0.0667f, 2.0f) && near(x[k], 5.5f, 0.3f), "old direction brakes, the new one builds slowly");
        run(&s, (ctl_t){ .f = 1, .yaw = -1.5707963f }, 1.4f);
        CHECK(near(s.st.vel[0] / 0.0254f, 260.0f, 0.5f) && fabsf(s.st.vel[1]) < 0.01f, "then it is a full sprint again");
        sim_init(&s, RATES[k], 400);
        run(&s, RUN, 0.0667f);
        CHECK(near(spd(&s), 400.0f - 1250.0f * 0.0667f, 1.0f), "speed above the sprint brakes at the same rate");
    }
    CHECK(near(x[0], x[3], 0.5f) && near(y[0], y[3], 0.5f), "the same turn at every rate");
}

static void test_slide(void) {
    float dist[4];
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        CHECK(s.st.slide_started && spd(&s) > 390.0f && spd(&s) < 400.1f, "boost is capped at 400");
        run(&s, DUCK, 0.5f);
        CHECK(s.st.sliding, "still sliding");
        dist[k] = 0;
        while (s.st.sliding && dist[k] < 10) { tick(&s, DUCK); dist[k] += 1 / s.hz; }
        dist[k] = s.st.pos[1];
        CHECK(spd(&s) < 126.0f, "ends at 125");

        sim_init(&s, RATES[k], 195);
        tick(&s, DUCK);
        CHECK(!s.st.sliding, "too slow to slide");
        sim_init(&s, RATES[k], 260);
        tick(&s, (ctl_t){ .r = 1, .crouch = 1 });
        CHECK(!s.st.sliding, "not sideways");
        run(&s, DUCK, 0.1f);
        CHECK(!s.st.sliding, "only on the press");
        sim_init(&s, RATES[k], 210);
        tick(&s, DUCK);
        CHECK(s.st.sliding && near(spd(&s), 360.0f, 9.0f), "150 boost");

        /* Boost is back 2 s after the last slide started, and any slide restarts the wait */
        s.st.vel[1] = HU(260); s.st.sliding = 0;
        run(&s, RUN, 1.0f);
        tick(&s, DUCK);
        CHECK(s.st.slide_started && spd(&s) < 261.0f, "no boost during the cooldown");
        s.st.sliding = 0;
        run(&s, RUN, 1.5f);
        tick(&s, DUCK);
        CHECK(s.st.slide_started && spd(&s) < 261.0f, "the slide without boost restarted it");
        s.st.sliding = 0;
        run(&s, RUN, 2.1f);
        tick(&s, DUCK);
        CHECK(s.st.slide_started && spd(&s) > 385.0f, "boost is ready again");

        /* Letting go brakes; standing up at 350 */
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        run(&s, IDLE, 0.3f);
        CHECK(!s.st.sliding && spd(&s) < 350.0f, "release ends the slide");
    }
    CHECK(near(dist[0], dist[3], 0.25f) && near(dist[1], dist[3], 0.12f), "slide length does not depend on frame rate");
}

static void test_slope_slide(void) {
    float end[4];
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        qm_input_t in;
        sim_init(&s, RATES[k], 260);
        memset(&in, 0, sizeof(in));
        in.dt_sec = 1.0f / s.hz;
        in.wish_forward = 1.0f;
        in.crouch_held = in.on_ground = 1;
        in.slope_normal[1] = 0.5f; /* 30 degrees downhill along +Y */
        in.slope_normal[2] = 0.8660254f;
        for (int i = 0; i < (int)(0.75f * s.hz); ++i) qm_step(&s.p, &in, &s.st, &s.st);
        end[k] = spd(&s);
        CHECK(s.st.sliding && end[k] > 440.0f, "a downhill slide keeps gaining speed");
        for (int i = 0; i < (int)(20.0f * s.hz); ++i) qm_step(&s.p, &in, &s.st, &s.st);
        /* 750 * sin * cos = 324.8 against 100 + 0.3567 * speed */
        CHECK(near(spd(&s), 630.0f, 8.0f), "and settles where the slope and the decay balance, without a ceiling");
    }
    CHECK(near(end[0], end[3], 8.0f) && near(end[2], end[3], 3.0f), "at every rate");
}

static void test_landing_slide(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 120);
        s.st.pos[2] = 1.5f;
        fly(&s, DUCK);
        tick(&s, DUCK);
        CHECK(s.st.slide_started && spd(&s) > 250.0f, "a landing starts a slide from 90");
        sim_init(&s, RATES[k], 120);
        s.st.pos[2] = 0.2f;
        fly(&s, DUCK);
        tick(&s, DUCK);
        CHECK(!s.st.sliding, "not after a small step down");
    }
}

static void test_slide_jump(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        const ctl_t j = { .crouch = 1, .jump = 1 };
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        run(&s, DUCK, 0.1f);
        tick(&s, j);
        CHECK(s.st.slide_jumped && spd(&s) < 260.0f, "an early slide jump gives the boost back");
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        run(&s, DUCK, 0.5f);
        float before = spd(&s);
        tick(&s, j);
        CHECK(s.st.slide_jumped && near(spd(&s), before, 0.1f) && before < 297.0f, "a later one keeps the speed");
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        run(&s, DUCK, 0.25f);
        before = spd(&s);
        tick(&s, j);
        CHECK(near(spd(&s), before > 350.0f ? before : 350.0f, 0.5f), "fully crouched the boost stays, raised to 350");
        sim_init(&s, RATES[k], 260);
        s.st.slide_cooldown = 1.0f; /* no boost ready: no long jump either */
        s.st.vel[1] = HU(345);
        tick(&s, DUCK);
        run(&s, DUCK, 0.1f);
        before = spd(&s);
        tick(&s, j);
        CHECK(near(spd(&s), before, 0.1f) && before < 345.0f && before > 297.5f, "no raise without a ready boost");
        sim_init(&s, RATES[k], 260);
        tick(&s, DUCK);
        run(&s, DUCK, 0.5f);
        tick(&s, j);
        CHECK(height_ok(&s, fly(&s, IDLE), 50.0f), "slide jump height");
    }
}

static void test_landing_penalties(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 260);
        tick(&s, HOP);
        CHECK(height_ok(&s, fly(&s, RUN), 56.0f), "jump height");
        tick(&s, HOP);
        CHECK(height_ok(&s, fly(&s, RUN), 56.0f * 0.3f), "an instant second jump is low");
        run(&s, RUN, 0.8f);
        tick(&s, HOP);
        CHECK(height_ok(&s, fly(&s, RUN), 56.0f), "full height after a pause");
        run(&s, RUN, 0.45f);
        tick(&s, HOP);
        CHECK(height_ok(&s, fly(&s, RUN), 56.0f * 0.65f), "half way in between");

        sim_init(&s, RATES[k], 500);
        tick(&s, HOP);
        CHECK(near(spd(&s), 500.0f, 1.0f), "the first jump is free");
        fly(&s, IDLE);
        tick(&s, (ctl_t){ .jump = 1 });
        CHECK(near(spd(&s), 400.0f, 1.0f), "a hop costs 100");
        s.st.vel[1] = HU(300);
        fly(&s, IDLE);
        tick(&s, (ctl_t){ .jump = 1 });
        CHECK(near(spd(&s), 260.0f, 1.0f), "but not below sprint speed");

        /* Falling off an edge is not a jump */
        sim_init(&s, RATES[k], 200);
        tick(&s, RUN);
        s.st.pos[2] = 1.0f;
        fly(&s, RUN);
        tick(&s, HOP);
        CHECK(height_ok(&s, fly(&s, RUN), 56.0f), "full height after a plain drop");
    }
}

static void test_early_and_late_jump(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 260);
        s.st.pos[2] = HU(10);
        tick(&s, HOP);
        fly(&s, RUN);
        run(&s, RUN, 0.1f);
        CHECK(!s.st.jumped && s.st.pos[2] <= 0.0f, "a press in the air is not kept");

        sim_init(&s, RATES[k], 260);
        tick(&s, RUN);
        s.st.pos[2] = HU(300);
        const int ticks = (int)(0.1f * s.hz + 0.5f);
        for (int i = 0; i < ticks; ++i) tick(&s, RUN);
        tick(&s, HOP);
        CHECK(s.st.jumped, "a late jump works");
        CHECK(near((s.st.vel[2] - s.st.gravity_owed) / 0.0254f, 289.8f - 750.0f * (0.1f + 1.5f / s.hz), 20.0f / s.hz * 30.0f),
              "and is added to the falling speed");
        run(&s, RUN, 0.25f);
        sim_init(&s, RATES[k], 260);
        tick(&s, RUN);
        s.st.pos[2] = HU(300);
        run(&s, RUN, 0.25f);
        tick(&s, HOP);
        CHECK(!s.st.jumped, "not after 0.2 s");
    }
}

/* Only turns: strafing never adds speed above 60 */
static void test_air_limit(void) {
    float x[4];
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 400);
        s.st.pos[2] = 50.0f;
        s.p.gravity = 1e-6f;
        run(&s, (ctl_t){ .r = 1 }, 0.5f);
        x[k] = s.st.vel[0] / 0.0254f;
        CHECK(spd(&s) < 400.1f && spd(&s) > 398.0f && x[k] > 59.0f, "a strafe turns without gaining speed");
        sim_init(&s, RATES[k], 0);
        s.st.pos[2] = 50.0f;
        s.p.gravity = 1e-6f;
        run(&s, RUN, 0.5f);
        CHECK(near(spd(&s), 60.0f, 1.5f), "from standing it reaches 60");
    }
    CHECK(near(x[0], x[3], 1.0f), "at every rate");
}

/* The exact lurch, one press at 90 degrees to the travel direction */
static void test_lurch_numbers(void) {
    static const float want[][4] = { /* speed, time since the jump, left along the old direction, gained along the key */
        { 300, 0.1f, 199.8f, 151.9f }, { 300, 0.3f, 236.0f, 170.4f }, { 300, 0.4f, 287.0f, 87.3f },
        { 500, 0.1f, 399.8f, 151.9f }, { 500, 0.4f, 478.3f, 145.6f }, { 800, 0.1f, 699.8f, 151.9f },
    };
    for (int i = 0; i < 6; ++i) {
        sim_t s;
        sim_init(&s, 120, want[i][0]);
        s.p.air_wish_cap = 1e-5f; /* the lurch alone */
        s.p.air_turn_accel = 0.0f;
        s.st.pos[2] = 5.0f;
        s.st.tap_strafe_timer = 0.5f - want[i][1];
        const float vz = s.st.vel[2];
        tick(&s, (ctl_t){ .r = 1 });
        CHECK(near(s.st.vel[1] / 0.0254f, want[i][2], 0.3f) && near(s.st.vel[0] / 0.0254f, want[i][3], 0.3f), "lurch at 90 degrees");
        CHECK(near(s.st.vel[2] - s.st.gravity_owed, vz - s.p.gravity / 120.0f, 0.01f), "up and down is untouched");
    }
    /* Every new press counts in full */
    sim_t s;
    sim_init(&s, 240, 500);
    s.p.air_wish_cap = 1e-5f;
    s.p.air_accel_abs = 1e-5f;
    s.p.air_turn_accel = 0.0f;
    s.st.pos[2] = 5.0f;
    s.st.tap_strafe_timer = 0.5f;
    static const float speeds[] = { 428, 388, 381, 381 };
    for (int i = 0; i < 4; ++i) {
        tick(&s, (ctl_t){ .r = 1 });
        CHECK(near(spd(&s), speeds[i], 1.0f), "repeated presses");
        tick(&s, IDLE);
    }
}

static void test_hard_landing(void) {
    static const float want[][2] = { { 280, 260 }, { 550, 130 }, { 850, 0 } };
    for (int k = 0; k < 4; ++k) {
        for (int i = 0; i < 3; ++i) {
            sim_t s;
            const float drop = want[i][0];
            sim_init(&s, RATES[k], 260);
            s.st.pos[2] = HU(drop);
            s.st.air_sec = 0.2f;
            fly(&s, IDLE);
            tick(&s, (ctl_t){ .f = 1 });
            /* one landing tick of ground movement, and up to one tick less of falling */
            CHECK(near(spd(&s), want[i][1], 4.0f + 2600.0f / s.hz * (i > 0)), "a high fall takes speed, a very high one all of it");
            run(&s, RUN, 0.5f);
            const float x = i == 0 ? 0.0f : i == 1 ? 0.5f : 1.0f, share = 1.0f - 0.75f * x;
            CHECK(i == 0 ? spd(&s) > 259.0f : spd(&s) <= 173.5f * share * 1.12f + 3.0f, "slow feet and no sprint for a while");
            run(&s, RUN, 2.0f);
            CHECK(near(spd(&s), 260.0f, 0.1f), "then back to normal");
        }
    }
}

static void test_slide_steps(void) {
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        qm_input_t in;
        sim_init(&s, RATES[k], 260);
        memset(&in, 0, sizeof(in));
        in.dt_sec = 1.0f / s.hz;
        in.wish_forward = 1.0f;
        in.crouch_held = in.on_ground = 1;
        for (int i = 0; i < 3; ++i) qm_step(&s.p, &in, &s.st, &s.st);
        const float before = spd(&s);
        s.st.pos[2] += HU(8);
        qm_step(&s.p, &in, &s.st, &s.st);
        CHECK(near(spd(&s), before - 80.0f, 0.5f + 260.0f / s.hz), "a step of 8 units costs 80");
        CHECK(s.st.sliding, "and the slide goes on");
    }
}

/* Superglide: a mantle jump at sprint speed, then a slide start in the air */
static void test_air_slide(void) {
    sim_t s;
    sim_init(&s, 120, 260);
    s.st.vel[2] = HU(289.8f);
    CHECK(qm_start_air_slide(&s.p, &s.st) && near(spd(&s), 400.0f, 0.1f), "260 plus the boost, capped at 400");
    CHECK(near(s.st.vel[2], HU(289.8f), 1e-4f) && s.st.slide_cooldown > 1.9f, "keeps the jump and uses up the boost");
    s.st.vel[1] = HU(260);
    CHECK(qm_start_air_slide(&s.p, &s.st) && near(spd(&s), 260.0f, 0.1f), "no speed while the boost is on cooldown");
    s.p.slide_no_cooldown = 1;
    CHECK(qm_start_air_slide(&s.p, &s.st) && near(spd(&s), 400.0f, 0.1f), "unless the host turned the cooldown off");
    s.st.vel[1] = HU(173.5f);
    CHECK(!qm_start_air_slide(&s.p, &s.st), "a walk is too slow");
}

static void test_lurch(void) {
    float x[4], y[4];
    for (int k = 0; k < 4; ++k) {
        sim_t s;
        sim_init(&s, RATES[k], 300);
        tick(&s, HOP);
        run(&s, RUN, 0.1f);
        run(&s, (ctl_t){ .r = 1 }, 0.1f);
        x[k] = s.st.vel[0] / 0.0254f;
        y[k] = s.st.vel[1] / 0.0254f;
        CHECK(x[k] > 100.0f && x[k] < 260.0f, "tap strafe turns the jump");
        CHECK(spd(&s) < 305.0f, "without adding speed");
        sim_init(&s, RATES[k], 300);
        tick(&s, HOP);
        run(&s, RUN, 0.55f);
        s.st.pos[2] = 5.0f;
        run(&s, (ctl_t){ .r = 1 }, 0.1f);
        CHECK(s.st.vel[0] < HU(62), "no lurch after half a second");
    }
    CHECK(near(x[0], x[3], 12.0f) && near(y[0], y[3], 8.0f) && near(x[1], x[3], 6.0f), "same turn at every rate");
}

static int wall_ahead(const float pos[3], const float dir[3], float max_d, qm_wall_probe_result_t* out, void* ctx) {
    (void)ctx;
    if (dir[1] < 0.5f || 1.0f - pos[1] > max_d) return 0;
    memset(out, 0, sizeof(*out));
    out->hit = 1;
    out->normal[1] = -1.0f;
    out->distance_m = 1.0f - pos[1];
    return 1;
}

/* The jump tick next to a wall straight ahead (+Y) against the same tick in the open: speed the wall adds, in units/s */
static void wall_push(qm_preset_id_t preset, float hz, float forward, float right, float out[2]) {
    qm_state_t st[2];
    for (int i = 0; i < 2; ++i) {
        qm_params_t p;
        qm_input_t in;
        qm_preset_defaults(preset, &p);
        qm_state_init(&st[i], &p);
        st[i].pos[1] = 0.98f;
        memset(&in, 0, sizeof(in));
        in.dt_sec = 1.0f / hz;
        in.wish_forward = forward;
        in.wish_right = right;
        in.on_ground = in.jump_pressed = in.jump_held = 1;
        in.move_press = -1;
        in.wall_probe = i == 0 ? wall_ahead : NULL;
        qm_step(&p, &in, &st[i], &st[i]);
        CHECK(st[i].jumped, "jumped");
    }
    out[0] = (st[0].vel[0] - st[1].vel[0]) / 0.0254f;
    out[1] = (st[0].vel[1] - st[1].vel[1]) / 0.0254f;
}

static void test_wall_push(void) {
    static const float hz[4] = { 30.0f, 60.0f, 120.0f, 240.0f };
    for (int r = 0; r < 4; ++r) {
        float d[2];
        wall_push(QM_PRESET_APEX_LEGENDS, hz[r], 1.0f, 0.0f, d);
        CHECK(near(d[0], 0.0f, 0.5f) && near(d[1], 30.0f, 1.0f), "a jump while pushing into a wall adds 30 units/s towards it");
        wall_push(QM_PRESET_APEX_LEGENDS, hz[r], 1.0f, 1.0f, d);
        CHECK(near(d[0], 0.0f, 1.0f) && near(d[1], 30.0f, 1.0f), "at an angle too, straight towards the wall");
        wall_push(QM_PRESET_APEX_LEGENDS, hz[r], -1.0f, 0.0f, d);
        CHECK(near(d[1], 0.0f, 0.01f), "pulling away from the wall adds nothing");
    }
}

static float bounce(float yaw, float forward, float vz, float dist, float* up) {
    sim_t s;
    qm_input_t in;
    sim_init(&s, 120, 200);
    s.st.pos[1] = 1.0f - dist;
    s.st.pos[2] = 1.0f;
    s.st.vel[2] = vz;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 1.0f / 120.0f;
    in.cam_yaw_rad = yaw;
    in.wish_forward = forward;
    in.jump_pressed = 1;
    in.move_press = -1;
    in.wall_probe = wall_ahead;
    s.p.air_wish_cap = 1e-5f;
    s.p.air_accel_abs = 1e-5f;
    qm_step(&s.p, &in, &s.st, &s.st);
    if (up) *up = s.st.vel[2] / 0.0254f;
    return s.st.wall_bounced ? -s.st.vel[1] / 0.0254f : -1.0f;
}

static void test_wall_bounce(void) {
    float up = 0.0f;
    CHECK(near(bounce(0, 0, 0, 0.2f, &up), 188.0f, 0.5f) && near(up, 204.9f, 4.0f), "188 out and 204.9 up without input");
    CHECK(near(bounce(0, 1, 0, 0.2f, NULL), 37.6f, 0.5f), "only 37.6 out when looking and pushing in");
    CHECK(near(bounce(0, -1, 0, 0.2f, NULL), 188.0f, 0.5f), "pulling back adds nothing");
    CHECK(bounce(1.0f, 0, 0, 0.2f, NULL) < 0.0f, "not when looking along the wall");
    CHECK(bounce(0, 0, HU(150), 0.2f, NULL) < 0.0f, "not while still rising fast");
    CHECK(bounce(0, 0, 0, 0.6f, NULL) < 0.0f, "not out of reach");
}

/* Climb and mantle timing with the same numbers the sandbox uses */
static void test_climb_timing(void) {
    qt_params_t p = qt_defaults();
    qt_state_t s = {0};
    p.mantle_rise = HU(80);
    p.climb_fade_rise = HU(100);
    p.climb_speed = HU(200);
    p.climb_end_speed = HU(50);
    p.max_rise = HU(180);
    p.eye_height = HU(60);
    p.mantle_eye[0] = HU(-10); p.mantle_eye[1] = HU(10); p.mantle_eye[2] = HU(30);
    p.mantle_sec[0] = .70f; p.mantle_sec[1] = .60f; p.mantle_sec[2] = .50f; p.mantle_sec[3] = .35f;

    /* rise, whole time: 100 units of climbing take ln(4) / 1.5 = 0.924 s */
    const float cases[][2] = { { 25, .35f }, { 40, .50f }, { 60, .60f }, { 80, .70f }, { 180, .70f + .9242f } };
    for (int i = 0; i < 5; ++i) {
        for (int k = 0; k < 4; ++k) {
            float h = HU(cases[i][0]) - (i == 4 ? 1e-4f : 0.0f), last = 0, t = 0;
            qt_path_t path = { {0,0,0}, {0,0,h}, {0,.8f,h} };
            memset(&s, 0, sizeof(s));
            CHECK(qt_begin(&s, &p, path), "in reach");
            int up = 1;
            while (s.active && t < 5) {
                qt_input_t in = { .dt = 1.0f / RATES[k] };
                qt_step(&s, &p, in);
                up &= s.pos[2] >= last - 1e-5f;
                last = s.pos[2];
                t += in.dt;
            }
            CHECK(up && near(t, cases[i][1], 1.05f / RATES[k]), "climb and mantle time");
            CHECK(near(s.pos[2], h, 1e-5f) && near(s.pos[1], .8f, 1e-5f), "ends on the ledge");
        }
    }
    qt_path_t high = { {0,0,0}, {0,0,HU(181)}, {0,.8f,HU(181)} };
    memset(&s, 0, sizeof(s));
    CHECK(!qt_begin(&s, &p, high), "out of reach");
}

int main(void) {
    test_presets();
    test_ground();
    test_ground_turn();
    test_early_and_late_jump();
    test_air_limit();
    test_lurch_numbers();
    test_hard_landing();
    test_slide_steps();
    test_air_slide();
    test_slide();
    test_slope_slide();
    test_landing_slide();
    test_slide_jump();
    test_landing_penalties();
    test_lurch();
    test_wall_bounce();
    test_wall_push();
    test_climb_timing();
    if (g_failures) {
        fprintf(stderr, "%d of %d Apex checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("All %d Apex movement checks passed.\n", g_checks);
    return 0;
}
