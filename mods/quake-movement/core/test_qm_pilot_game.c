/*
 * test_qm_pilot_game.c - Unit tests for the Titanfall 2 preset with the game's own formulas
 * (../TITANFALL_INTEGRATION.md) and for looking around during a wall run.
 */

#include "test_pilot_world.h"

#define PI_F 3.14159265f

static const float k_rates[4] = { 30.0f, 60.0f, 120.0f, 240.0f };

static const ctl_t k_fwd = { 1, 0, 0, 0, 0, 1, 0 }, k_jump = { 1, 0, 0, 1, 0, 1, 0 }, k_idle = { 0, 0, 0, 0, 0, 0, 0 };

/* Running along +Y with the wall on the right (side 1) or left (side -1) */
static void on_wall(sim_t* s, float hz, int side, float speed) {
    sim_init(s, hz);
    add_wall(s, -(float)side, 0.0f, -1.0f, -1000.0f, 1000.0f);
    s->st.pos[0] = 0.98f * (float)side;
    s->st.pos[2] = 10.0f;
    s->st.vel[0] = 1.5f * (float)side;
    s->st.vel[1] = speed;
    s->st.air_sec = 0.5f;
}

static void check_f(int ok, const char* what, float hz, float got, float want) {
    char msg[200];
    snprintf(msg, sizeof(msg), "%s at %.0f Hz: %.3f, expected %.3f", what, (double)hz, (double)got, (double)want);
    CHECK(ok, msg);
}

static void test_ground(void) {
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        sim_t s;
        sim_init(&s, hz);
        run(&s, k_fwd, 0.5f);
        check_f(near(spd(&s), HU(260.0f), 0.01f), "sprint speed", hz, spd(&s), HU(260.0f));
        /* Letting go stops at 1500 units/s^2, whatever the speed */
        run(&s, k_idle, 0.1f);
        check_f(near(spd(&s), HU(110.0f), HU(2.0f)), "0.1 s after letting go", hz, spd(&s), HU(110.0f));
        run(&s, k_idle, 0.1f);
        CHECK(spd(&s) < 0.01f, "stopped within 0.2 s");
        /* Speed above the sprint is lost at the same rate while holding forward */
        sim_init(&s, hz);
        s.st.vel[1] = HU(500.0f);
        run(&s, k_fwd, 0.1f);
        check_f(near(spd(&s), HU(350.0f), HU(8.0f)), "over-speed after 0.1 s", hz, spd(&s), HU(350.0f));
    }
}

static void test_jumps(void) {
    float ref = 0.0f;
    for (int r = 3; r >= 0; --r) {
        const float hz = k_rates[r];
        sim_t s;
        sim_init(&s, hz);
        run(&s, k_idle, 0.1f);
        ctl_t up = k_idle;
        up.jump = 1;
        tick(&s, up);
        float peak = 0.0f, t = 0.0f;
        while (s.st.pos[2] > 0.0f && t < 3.0f) {
            peak = fmaxf(peak, s.st.pos[2]);
            tick(&s, k_idle);
            t += s.dt;
        }
        if (r == 3) ref = peak;
        /* 300^2 / (2 * 600) = 75 units */
        check_f(near(peak, HU(75.0f), HU(1.5f)) && near(peak, ref, HU(1.0f)), "jump height", hz, peak, HU(75.0f));

        /* Late jump off an edge: added to the fall */
        sim_init(&s, hz);
        run(&s, k_fwd, 0.3f);
        s.w.floor = 0;
        run(&s, k_fwd, 0.1f);
        const float falling = s.st.vel[2];
        tick(&s, k_jump);
        const float want = falling + HU(300.0f) - HU(600.0f) * 1.5f * s.dt;
        check_f(s.st.jumped && near(s.st.vel[2], want, 0.02f + HU(300.0f) * s.dt), "late jump keeps the fall", hz, s.st.vel[2], want);
        CHECK(s.st.air_jumps_used == 0, "and the double jump");

        /* A press in the air is spent there: nothing happens on landing */
        sim_init(&s, hz);
        s.st.pos[2] = 0.3f;
        s.st.vel[2] = -4.0f;
        s.st.air_sec = 1.0f;
        s.st.air_jumps_used = 1;
        tick(&s, up);
        run(&s, k_idle, 0.3f);
        CHECK(s.st.mode == QM_MODE_GROUND && !s.st.jumped, "no jump is stored for the landing");
        /* but a jump right after the landing is lower */
        s.st.since_land_sec = 0.02f;
        tick(&s, up);
        check_f(s.st.jumped && near(s.st.vel[2], HU(259.8f) - HU(300.0f) * s.dt, 0.02f), "hop right after landing", hz, s.st.vel[2], HU(259.8f));
    }
    sim_t s;
    sim_init(&s, 120);
    s.st.vel[1] = HU(600.0f);
    s.st.has_landed = 1;
    tick(&s, k_jump);
    CHECK(near(spd(&s), HU(588.0f), 0.05f), "and costs 12 units/s when very fast");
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
        wall_push(QM_PRESET_TITANFALL2, hz[r], 1.0f, 0.0f, d);
        CHECK(near(d[0], 0.0f, 0.5f) && near(d[1], 30.0f, 1.0f), "a jump while pushing into a wall adds 30 units/s towards it");
        wall_push(QM_PRESET_TITANFALL2, hz[r], 1.0f, 1.0f, d);
        CHECK(near(d[0], 0.0f, 1.0f) && near(d[1], 30.0f, 1.0f), "at an angle too, straight towards the wall");
        wall_push(QM_PRESET_TITANFALL2, hz[r], -1.0f, 0.0f, d);
        CHECK(near(d[1], 0.0f, 0.01f), "pulling away from the wall adds nothing");
    }
}

static void test_attach(void) {
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        for (int side = -1; side <= 1; side += 2) {
            sim_t s;
            on_wall(&s, hz, side, 6.6f);
            run(&s, k_idle, 0.05f);
            CHECK(s.st.wall_running, "touching a wall is enough, no input needed");
            on_wall(&s, hz, side, 0.0f);
            s.st.vel[0] = 0.4f * (float)side;
            run(&s, k_idle, 0.1f);
            CHECK(s.st.wall_running, "no minimum speed");
            on_wall(&s, hz, side, 6.6f);
            s.st.vel[0] = 0.0f;
            run(&s, k_idle, 0.2f);
            CHECK(!s.st.wall_running, "flying past without touching does not attach");
            /* The host stopped the player at the wall before the core saw it */
            on_wall(&s, hz, side, 6.6f);
            s.st.pos[0] = 0.999f * (float)side;
            s.st.last_vel[0] = s.st.vel[0];
            s.st.last_vel[1] = s.st.vel[1];
            s.st.vel[0] = -0.2f * (float)side;
            tick(&s, k_idle);
            CHECK(s.st.wall_running, "a collision the host already resolved counts, even with a small bounce");
        }
        /* Lift: falling at 300 becomes -50, rising at 100 becomes 250 */
        sim_t s;
        on_wall(&s, hz, 1, 6.6f);
        s.st.pos[0] = 0.999f;
        s.st.vel[2] = -HU(300.0f);
        tick(&s, k_idle);
        check_f(near(s.st.vel[2], -HU(50.0f), HU(360.0f) * s.dt + 0.05f), "lift while falling", hz, s.st.vel[2], -HU(50.0f));
        /* Walking off an edge into a wall: no lift, full gravity at once. A jump clears that. */
        sim_init(&s, hz);
        add_wall(&s, -1.0f, 0.0f, -1.0f, -1000.0f, 1000.0f);
        run(&s, k_fwd, 0.2f);
        s.w.floor = 0;
        s.st.pos[0] = 0.98f;
        s.st.vel[0] = 1.5f;
        tick(&s, k_idle);
        run(&s, k_idle, 0.1f);
        CHECK(s.st.wall_running && s.st.wall_weak && s.st.vel[2] < 0.0f, "walking off an edge into a wall gives no lift");
        sim_init(&s, hz);
        add_wall(&s, -1.0f, 0.0f, -1.0f, -1000.0f, 1000.0f);
        run(&s, k_fwd, 0.2f);
        tick(&s, k_jump);
        s.st.pos[0] = 0.98f;
        s.st.vel[0] = 1.5f;
        run(&s, k_fwd, 0.1f);
        CHECK(s.st.wall_running && !s.st.wall_weak, "jumping into it does");
    }
    /* Walls that lean away are fine up to a normal z of 0.7, walls that lean over only to 0.35 */
    static const struct { float nz; int ok; } lean[] = { { 0.6f, 1 }, { 0.68f, 1 }, { 0.73f, 0 }, { -0.3f, 1 }, { -0.4f, 0 } };
    for (int i = 0; i < 5; ++i) {
        sim_t s;
        on_wall(&s, 120, 1, 6.6f);
        s.w.walls[0].nz = lean[i].nz;
        s.st.pos[0] = 0.999f;
        tick(&s, k_fwd);
        CHECK(s.st.wall_running == lean[i].ok, "accepted lean of a wall");
    }
}

static void test_view_steers_run(void) {
    /* Direction of the settled wish by view pitch, from the study: level climbs a little, 29.5 degrees down is flat */
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        for (int side = -1; side <= 1; side += 2) {
            float z[4], v[4];
            static const float pitch[4] = { 0.0f, 0.7f, -0.515f, -0.9f };
            for (int i = 0; i < 4; ++i) {
                sim_t s;
                ctl_t c = k_fwd;
                c.pitch = pitch[i];
                on_wall(&s, hz, side, HU(300.0f));
                s.p.gravity = 0.0f;
                s.p.wall_run_time_limit = 100.0f;
                s.p.wall_run_slip_start = 100.0f;
                run(&s, c, 2.5f);
                CHECK(s.st.wall_running, "keeps running");
                v[i] = s.st.vel[1];
                z[i] = s.st.vel[2];
            }
            check_f(near(v[0], HU(352.0f), HU(12.0f)), "level view speed", hz, v[0], HU(352.0f));
            CHECK(z[0] > HU(60.0f) && z[1] > HU(30.0f) && v[1] < 0.6f * v[0], "looking up gives up speed along the wall");
            CHECK(fabsf(z[2]) < HU(4.0f) && v[2] > v[0], "30 degrees down runs level");
            CHECK(z[3] < -HU(20.0f), "further down descends");
        }
    }
    /* Facing the wall climbs, and the side key toward the wall climbs */
    sim_t s;
    ctl_t face = k_fwd, into = k_fwd;
    face.yaw = -PI_F * 0.5f;
    on_wall(&s, 120, 1, 0.0f);
    run(&s, face, 0.3f);
    CHECK(s.st.wall_running && fabsf(s.st.vel[1]) < 0.1f && s.st.vel[2] > HU(100.0f), "facing the wall climbs straight up");
    /* The climb push has one strength, so what more there is comes from keeping the lift on contact longer */
    float climb[3];
    for (int i = 0; i < 3; ++i) {
        into = k_fwd;
        into.pitch = i == 1 ? 1.2f : i == 2 ? -0.9f : 0.0f;
        on_wall(&s, 120, 1, 6.6f);
        run(&s, into, 0.6f);
        climb[i] = s.st.pos[2];
    }
    CHECK(climb[1] > climb[0] + 0.1f && climb[2] < climb[0] - 0.1f, "looking up reaches higher, looking down lower");
    into = k_fwd;
    into.f = 0;
    into.r = 1;
    on_wall(&s, 120, 1, 0.0f);
    run(&s, into, 0.3f);
    CHECK(s.st.wall_running && s.st.vel[2] > HU(100.0f), "the key toward the wall alone climbs too");
}

static void test_endings(void) {
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        sim_t s;
        /* time limit, wall end, steering away, crouch: the same shove, and no lift on the next wall */
        for (int how = 0; how < 4; ++how) {
            ctl_t c = k_fwd;
            on_wall(&s, hz, 1, 6.6f);
            if (how == 1) s.w.walls[0].s0 = -3.0f;
            run(&s, c, 0.2f);
            if (how == 2) { c.f = 0; c.r = -1; }
            if (how == 3) c.crouch = 1;
            float t = 0.2f;
            while (s.st.wall_running && t < 4.0f) { tick(&s, c); t += s.dt; }
            check_f(near(s.st.vel[0], -HU(70.0f), 0.05f) && s.st.wall_weak, "shove when a run ends", hz, s.st.vel[0], -HU(70.0f));
            if (how == 0) check_f(near(t, 1.75f, 0.08f), "time limit", hz, t, 1.75f);
            CHECK((s.st.wall_coyote_timer > 0.0f) == (how != 3), "a late wall jump is left, except after crouching off");
            /* The late jump adds to the shove instead of undoing it */
            if (how == 1) {
                run(&s, k_fwd, 0.1f);
                const float x = s.st.vel[0];
                tick(&s, k_jump);
                check_f(s.st.wall_jumped && near(s.st.vel[0], x - HU(205.0f), 0.1f), "late wall jump", hz, s.st.vel[0], x - HU(205.0f));
                CHECK(s.st.air_jumps_used == 0, "keeps the double jump");
                run(&s, k_fwd, 0.1f);
                tick(&s, k_jump);
                CHECK(s.st.air_jumped, "which comes next");
            }
        }
        /* Full launch even after a weak run */
        on_wall(&s, hz, 1, 6.6f);
        s.st.wall_weak = 1;
        run(&s, k_fwd, 0.3f);
        const float along = s.st.vel[1];
        CHECK(s.st.wall_running && s.st.wall_weak, "weak run");
        tick(&s, k_jump);
        check_f(near(s.st.vel[2], HU(230.0f), HU(300.0f) * s.dt + 0.02f), "jump off a weak run", hz, s.st.vel[2], HU(230.0f));
        check_f(near(s.st.vel[0], -HU(205.0f), 0.05f) && near(s.st.vel[1], along + HU(80.0f), 0.05f), "out and along", hz, s.st.vel[1], along + HU(80.0f));
        /* Same wall: only from below where the run started, not where it ended */
        s.st.pos[0] = 0.99f;
        s.st.vel[0] = 1.5f;
        s.st.pos[2] = 10.0f + 0.05f;
        tick(&s, k_fwd);
        CHECK(!s.st.wall_running, "same wall refuses from above the start of the last run");
        s.st.pos[0] = 0.99f;
        s.st.vel[0] = 1.5f;
        s.st.pos[2] = 9.7f;
        run(&s, k_fwd, 0.05f);
        CHECK(s.st.wall_running && s.st.wall_weak, "and accepts from below it, with full gravity");
    }
}

static float slope_speed(float deg, float hz, float start, float sec) {
    sim_t s;
    sim_init(&s, hz);
    s.st.vel[1] = start;
    s.st.sliding = 1;
    s.st.duck_sec = 1.0f;
    s.st.slide_cooldown = 2.0f;
    const float a = deg * PI_F / 180.0f;
    for (int i = 0; i < (int)(sec * hz + 0.5f); ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = s.dt;
        in.crouch_held = in.on_ground = 1;
        in.slope_normal[1] = sinf(a);
        in.slope_normal[2] = cosf(a);
        qm_step(&s.p, &in, &s.st, &s.st);
    }
    return s.st.vel[1];
}

static void test_slides(void) {
    ctl_t slide = { 1, 0, 0, 0, 1, 1, 0 };
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        /* One second down a slope: v' = 600 sin cos - 50 - 0.3567 v */
        for (int deg = 10; deg <= 40; deg += 15) {
            const float a = (float)deg * PI_F / 180.0f, k = 0.35667f, pull = 600.0f * sinf(a) * cosf(a) - 50.0f;
            const float want = HU(pull / k + (300.0f - pull / k) * expf(-k));
            const float got = slope_speed((float)deg, hz, HU(300.0f), 1.0f);
            check_f(near(got, want, HU(4.0f)), "slide down a slope", hz, got, want);
        }
        const float far = slope_speed(40.0f, hz, HU(300.0f), 8.0f);
        check_f(far > HU(630.0f), "no ceiling on a steep slope", hz, far, HU(680.0f));
        CHECK(slope_speed(-20.0f, hz, HU(400.0f), 0.5f) < slope_speed(0.0f, hz, HU(400.0f), 0.5f) - HU(60.0f), "uphill slows");

        sim_t s;
        ctl_t walk = { 1, 0, 0, 0, 0, 0, 0 };
        sim_init(&s, hz);
        run(&s, walk, 0.5f);
        slide.sprint = 0;
        run(&s, slide, 0.3f);
        CHECK(!s.st.sliding && near(spd(&s), HU(80.0f), 0.05f), "walking is too slow to slide");
        /* From a sprint: forward yes, sideways no, and not later while crouch is still held */
        sim_init(&s, hz);
        run(&s, k_fwd, 0.5f);
        tick(&s, slide);
        CHECK(s.st.sliding && s.st.slide_started, "sprint slides");
        sim_init(&s, hz);
        s.st.vel[1] = HU(300.0f);
        ctl_t side = { 0, 1, 0, 0, 1, 0, 0 };
        tick(&s, side);
        CHECK(!s.st.sliding, "not with the stick sideways");
        tick(&s, slide);
        tick(&s, slide);
        CHECK(!s.st.sliding, "only the crouch press starts one");
        /* Landing crouched slides in any direction */
        sim_init(&s, hz);
        s.st.pos[2] = 0.5f;
        s.st.vel[0] = HU(260.0f);
        s.st.air_sec = 0.5f;
        s.st.duck_sec = 0.5f;
        s.st.slide_cooldown = 5.0f;
        ctl_t crouch = { 0, 0, 0, 0, 1, 0, 0 };
        run(&s, crouch, 0.35f);
        CHECK(s.st.sliding, "landing crouched slides without input");
        /* A bump keeps the slide */
        s.w.floor = 0;
        run(&s, crouch, 0.07f);
        CHECK(!s.st.sliding, "in the air over a bump");
        s.w.floor = 1;
        s.st.pos[2] = 0.0f;
        s.st.vel[2] = 0.0f;
        tick(&s, crouch);
        CHECK(s.st.sliding && !s.st.slide_started, "and the same slide goes on");
        /* Holding forward does not prolong a slide */
        sim_t none, held;
        sim_init(&none, hz);
        none.st.vel[1] = HU(350.0f);
        none.st.sliding = 1;
        none.st.duck_sec = 1.0f;
        held = none;
        run(&none, crouch, 0.5f);
        run(&held, slide, 0.5f);
        check_f(near(spd(&none), spd(&held), 0.01f), "forward in a slide does nothing", hz, spd(&held), spd(&none));
        held = none;
        side.f = 0;
        run(&held, side, 0.5f);
        CHECK(near(held.st.vel[0], HU(25.0f), HU(4.0f)), "sideways steers at 50 units/s^2");
    }
}

static void test_rates_agree(void) {
    float ref[5] = { 0 };
    for (int r = 3; r >= 0; --r) {
        const float hz = k_rates[r];
        sim_t s;
        float got[5];
        on_wall(&s, hz, 1, 6.6f);
        s.st.pos[0] = 0.999f;
        run(&s, k_fwd, 1.5f);
        got[0] = s.st.pos[1];
        got[1] = s.st.pos[2];
        got[2] = s.st.vel[1];
        tick(&s, k_jump);
        run(&s, k_fwd, 0.5f);
        got[3] = s.st.pos[2];
        got[4] = s.st.pos[0];
        static const float tol[5] = { 0.35f, 0.25f, 0.1f, 0.3f, 0.2f };
        for (int i = 0; i < 5; ++i) {
            if (r == 3) ref[i] = got[i];
            char what[40];
            snprintf(what, sizeof(what), "wall route value %d", i);
            check_f(near(got[i], ref[i], tol[i]), what, hz, got[i], ref[i]);
        }
    }
}

/* ---- Looking around during a run ---- */

/* Turns the view through a full circle in two seconds while holding a key. Returns the lowest speed along the run. */
static float full_turn(qm_preset_id_t preset, float hz, int side, int spin, int look, float* wall_sec, float* off_dir) {
    sim_t s;
    on_wall(&s, hz, side, HU(350.0f));
    qm_preset_defaults(preset, &s.p);
    s.p.wall_run_free_look = look;
    s.p.wall_run_time_limit = 3.0f; /* room for the whole turn */
    s.p.wall_run_slip_start = 3.0f;
    run(&s, k_fwd, 0.4f);
    float low = 100.0f, t = 0.0f;
    ctl_t c = k_fwd;
    *off_dir = 0.0f;
    for (; t < 2.0f && s.st.wall_running; t += s.dt) {
        c.yaw = (float)spin * PI_F * t;
        tick(&s, c);
        if (s.st.wall_running) {
            low = fminf(low, s.st.vel[1]);
            *off_dir = fmaxf(*off_dir, fabsf(s.st.vel[2]));
        }
    }
    *wall_sec = t;
    return low;
}

static void test_look_back(void) {
    static const qm_preset_id_t both[2] = { QM_PRESET_TITANFALL2, QM_PRESET_TITANFALL2_CLASSIC };
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        for (int k = 0; k < 2; ++k) {
            for (int side = -1; side <= 1; side += 2) {
                for (int spin = -1; spin <= 1; spin += 2) {
                    float held = 0.0f, dz = 0.0f, off_held = 0.0f;
                    const float on = full_turn(both[k], hz, side, spin, 1, &held, &dz);
                    const float off = full_turn(both[k], hz, side, spin, 0, &off_held, &dz);
                    check_f(on > HU(335.0f) && held > 1.98f, "full turn with the option on keeps the speed", hz, on, HU(350.0f));
                    check_f(off < HU(120.0f) || off_held < 1.5f, "without it the run brakes or lets go", hz, off, 0.0f);
                }
            }
        }
        /* The game's halt: turned right round, forward pushes back along the wall */
        sim_t s;
        on_wall(&s, hz, 1, HU(350.0f));
        run(&s, k_fwd, 0.3f);
        ctl_t back = k_fwd;
        back.yaw = PI_F;
        run(&s, back, 0.2f);
        CHECK(s.st.wall_running && s.st.vel[1] < HU(60.0f), "off: looking back with forward held stops within 0.2 s");

        /* The same run with the option on or off is identical while the view stays along the wall */
        sim_t a, b;
        on_wall(&a, hz, 1, HU(300.0f));
        b = a;
        b.p.wall_run_free_look = 1;
        run(&a, k_fwd, 1.0f);
        run(&b, k_fwd, 1.0f);
        CHECK(memcmp(a.st.pos, b.st.pos, sizeof(a.st.pos)) == 0 && memcmp(a.st.vel, b.st.vel, sizeof(a.st.vel)) == 0, "no change when looking ahead");
        /* and looking back gives the same path as looking ahead: climb, gravity, time limit */
        back.yaw = PI_F;
        on_wall(&a, hz, 1, HU(300.0f));
        a.p.wall_run_free_look = 1;
        run(&a, k_fwd, 0.1f);
        b = a;
        float ta = 0.0f, tb = 0.0f;
        while (a.st.wall_running && ta < 3.0f) { tick(&a, k_fwd); ta += a.dt; }
        while (b.st.wall_running && tb < 3.0f) { tick(&b, back); tb += b.dt; }
        check_f(near(ta, tb, 1e-4f) && near(a.st.pos[1], b.st.pos[1], 0.01f) && near(a.st.pos[2], b.st.pos[2], 0.01f),
                "looking back, the run goes as far and lasts as long", hz, b.st.pos[1], a.st.pos[1]);

        /* Deliberate moves still work while looking back */
        on_wall(&a, hz, 1, HU(350.0f));
        a.p.wall_run_free_look = 1;
        run(&a, k_fwd, 0.3f);
        run(&a, back, 0.3f);
        CHECK(a.st.wall_running && a.st.vel[1] > HU(335.0f), "looking back at full speed");
        b = a;
        tick(&b, back);
        const float before = b.st.vel[1];
        ctl_t jump = back;
        jump.jump = 1;
        tick(&b, jump);
        check_f(b.st.wall_jumped && near(b.st.vel[1], before + HU(80.0f), 0.05f), "wall jump looking back still pushes along the run", hz, b.st.vel[1], before + HU(80.0f));
        run(&b, back, 0.5f);
        check_f(b.st.vel[1] > before + HU(75.0f), "and the held key does not brake in the air", hz, b.st.vel[1], before + HU(80.0f));
        tick(&b, k_idle);
        run(&b, back, 0.3f);
        CHECK(b.st.vel[1] < before, "until it is pressed again");
        b = a;
        ctl_t off_wall = back;
        off_wall.f = 0;
        off_wall.r = 1; /* looking back, the wall is on the left, so right steers off */
        run(&b, off_wall, 0.15f);
        CHECK(!b.st.wall_running && b.st.vel[0] < 0.0f, "steering off the wall lets go");
        b = a;
        off_wall.r = -1;
        run(&b, off_wall, 0.15f);
        CHECK(b.st.wall_running, "the key toward the wall does not");
        b = a;
        ctl_t crouch = back;
        crouch.crouch = 1;
        tick(&b, crouch);
        CHECK(!b.st.wall_running, "crouch lets go");
        b = a;
        tick(&b, k_idle);
        run(&b, back, 0.3f);
        CHECK(b.st.vel[1] < 0.0f, "pressing forward again goes where the player looks");
        b = a;
        ctl_t s_key = back;
        s_key.f = -1;
        tick(&b, k_idle);
        run(&b, s_key, 0.4f);
        CHECK(b.st.vel[1] > HU(330.0f), "back key while looking back carries on along the run");
        /* Landing ends it */
        b = a;
        b.w.count = 0;
        b.st.pos[2] = 0.0f;
        b.st.vel[2] = -1.0f;
        run(&b, back, 0.5f);
        CHECK(!b.st.look_active && b.st.vel[1] < -HU(200.0f), "on the ground forward is where the player looks");
    }

    /* Following a curve: the held key turns with the wall */
    sim_t s;
    on_wall(&s, 120, 1, HU(350.0f));
    s.p.wall_run_free_look = 1;
    s.p.wall_run_time_limit = 5.0f;
    run(&s, k_fwd, 0.2f);
    ctl_t back = k_fwd;
    back.yaw = PI_F;
    run(&s, back, 0.2f);
    for (int i = 1; i <= 120; ++i) {
        const float a = 0.02f * (float)i; /* 137 degrees in one second */
        wall_t* k = &s.w.walls[0];
        k->nx = -cosf(a);
        k->ny = -sinf(a);
        k->d = s.st.pos[0] * k->nx + s.st.pos[1] * k->ny - 0.005f;
        k->s0 = -1e6f;
        k->s1 = 1e6f;
        tick(&s, back);
    }
    CHECK(s.st.wall_running && spd(&s) > HU(335.0f), "looking back round a curve keeps the speed");
}

/* A run on both sides at once, one at full speed and one with wall_run_look_back_speed. The view goes the same way in both. */
typedef struct { sim_t full, slow; float step; int apart; } pair_t;

static void pair_start(pair_t* q, qm_preset_id_t preset, float hz, int side, float share, float entry) {
    on_wall(&q->full, hz, side, entry);
    qm_preset_defaults(preset, &q->full.p);
    q->full.p.wall_run_free_look = 1;
    q->slow = q->full;
    q->slow.p.wall_run_look_back_speed = share;
    q->step = 0.0f;
    q->apart = 0;
}

static void pair_tick(pair_t* q, ctl_t c) {
    const float before = q->slow.st.vel[1];
    const int ran = q->slow.st.wall_running;
    tick(&q->full, c);
    tick(&q->slow, c);
    if (ran && q->slow.st.wall_running) q->step = fmaxf(q->step, fabsf(q->slow.st.vel[1] - before) / q->slow.dt);
    q->apart |= q->full.st.wall_running != q->slow.st.wall_running || fabsf(q->full.st.pos[2] - q->slow.st.pos[2]) > 2e-3f;
}

static void test_look_back_speed(void) {
    static const qm_preset_id_t both[2] = { QM_PRESET_TITANFALL2, QM_PRESET_TITANFALL2_CLASSIC };
    static const float shares[2] = { 0.10f, 0.65f };
    ctl_t back = k_fwd;
    back.yaw = PI_F;
    for (int k = 0; k < 2; ++k) for (int side = -1; side <= 1; side += 2) {
        float far_at[2][4], end_at[2][4];
        for (int r = 0; r < 4; ++r) {
            const float hz = k_rates[r];
            pair_t q;
            /* 1, and not set at all, change nothing, bit for bit; neither does any value while free look is off */
            for (int way = 0; way < 3; ++way) {
                pair_start(&q, both[k], hz, side, way == 0 ? 1.0f : way == 1 ? 0.0f : 0.1f, HU(420.0f));
                if (way == 2) q.full.p.wall_run_free_look = q.slow.p.wall_run_free_look = 0;
                for (float t = 0.0f; t < 1.5f; t += q.full.dt) {
                    ctl_t c = k_fwd;
                    c.yaw = 2.5f * sinf(4.0f * t);
                    c.jump = t > 1.2f && t < 1.25f;
                    pair_tick(&q, c);
                    CHECK(memcmp(q.full.st.pos, q.slow.st.pos, sizeof(q.full.st.pos)) == 0 && memcmp(q.full.st.vel, q.slow.st.vel, sizeof(q.full.st.vel)) == 0, "neutral value: identical");
                }
            }
            for (int n = 0; n < 2; ++n) {
                const float share = shares[n];
                /* Look straight back: same height, same time on the wall, the speed eases down to the share */
                pair_start(&q, both[k], hz, side, share, HU(420.0f));
                for (int i = 0; i < (int)(0.2f * hz + 0.5f); ++i) pair_tick(&q, k_fwd);
                CHECK(q.slow.st.vel[1] == q.full.st.vel[1], "looking ahead: full speed");
                for (int i = 0; i < (int)(1.2f * hz + 0.5f); ++i) pair_tick(&q, back);
                float ratio = q.slow.st.vel[1] / q.full.st.vel[1];
                check_f(q.slow.st.wall_running && !q.apart && near(ratio, share, 0.012f), "share of the speed looking back", hz, ratio, share);
                check_f(q.step < 60.0f, "no jump in speed (m/s^2)", hz, q.step, 60.0f);
                far_at[n][r] = q.slow.st.pos[1];
                end_at[n][r] = q.slow.st.vel[1];
                check_f(near(far_at[n][r], far_at[n][0], 0.35f) && near(end_at[n][r], end_at[n][0], 0.05f), "the same at every rate", hz, far_at[n][r], far_at[n][0]);
                if (r == 2 && side == 1) printf("  %s, %.0f%%: %.2f m/s looking ahead, %.2f looking back (after 1.2 s)\n", qm_preset_name(both[k]), (double)(100.0f * share), (double)q.full.st.vel[1], (double)q.slow.st.vel[1]);

                /* Jump off while looking back: from the speed there is, and it is not cut in the air */
                pair_t j = q;
                ctl_t jump = back;
                jump.jump = 1;
                const float before = j.slow.st.vel[1], other = j.full.st.vel[1];
                pair_tick(&j, jump);
                check_f(j.slow.st.wall_jumped && near(j.slow.st.vel[1] - before, j.full.st.vel[1] - other, 0.05f), "a wall jump adds the same", hz, j.slow.st.vel[1] - before, j.full.st.vel[1] - other);
                float low = j.slow.st.vel[1];
                const float left = low;
                for (int i = 0; i < (int)(0.25f * hz); ++i) { pair_tick(&j, back); low = fminf(low, j.slow.st.vel[1]); }
                check_f(low > left - 0.01f && j.slow.st.wall_look_slow == 0.0f, "nothing is cut in the air", hz, low, left);
                const float at = j.slow.st.vel[1];
                pair_tick(&j, jump);
                check_f(j.slow.st.air_jumped && j.slow.st.vel[1] > at - 0.01f, "nor by the double jump", hz, j.slow.st.vel[1], at);

                /* Ahead again: back to full speed, as smoothly */
                pair_start(&q, both[k], hz, side, share, HU(420.0f));
                for (int i = 0; i < (int)(0.1f * hz + 0.5f); ++i) pair_tick(&q, k_fwd);
                for (int i = 0; i < (int)(0.4f * hz + 0.5f); ++i) pair_tick(&q, back);
                const float slowest = q.slow.st.vel[1];
                for (int i = 0; i < (int)(1.1f * hz + 0.5f); ++i) pair_tick(&q, k_fwd);
                ratio = q.slow.st.vel[1] / q.full.st.vel[1];
                check_f(q.slow.st.wall_running && !q.apart && slowest < 0.85f * q.full.st.vel[1] && ratio > 0.985f && q.step < 60.0f, "back to full speed", hz, ratio, 1.0f);

                /* Up to 45 degrees off the run nothing is taken; up and down do not count */
                pair_start(&q, both[k], hz, side, share, HU(420.0f));
                ctl_t c = k_fwd;
                c.yaw = 0.75f * (float)side; /* away from the wall is +yaw on the right side */
                for (int i = 0; i < (int)(0.8f * hz); ++i) pair_tick(&q, c);
                CHECK(q.slow.st.vel[1] == q.full.st.vel[1], "43 degrees off the run is still full speed");
                pair_start(&q, both[k], hz, side, share, HU(420.0f));
                for (int i = 0; i < (int)(0.1f * hz + 0.5f); ++i) pair_tick(&q, k_fwd);
                pair_t up = q;
                c = back;
                c.pitch = 1.3f;
                for (int i = 0; i < (int)(0.6f * hz); ++i) { pair_tick(&q, back); pair_tick(&up, c); }
                check_f(near(q.slow.st.vel[1] / q.full.st.vel[1], up.slow.st.vel[1] / up.full.st.vel[1], 0.01f), "looking up does not matter", hz, up.slow.st.vel[1], q.slow.st.vel[1]);

                /* Back and forth three times a second, and a run entered far too fast */
                pair_start(&q, both[k], hz, side, share, HU(620.0f));
                float least = 1.0f;
                for (int i = 0; i < (int)(1.4f * hz); ++i) {
                    c = k_fwd;
                    c.yaw = 0.5f * PI_F * (1.0f - cosf(6.0f * PI_F * (float)i / hz));
                    pair_tick(&q, c);
                    if (q.slow.st.wall_running) least = fminf(least, q.slow.st.vel[1] / q.full.st.vel[1]);
                }
                check_f(!q.apart && q.slow.st.wall_running && least > share && least < 0.95f && q.step < 110.0f, "turning back and forth", hz, least, share);
            }
        }
    }
    /* Round a curve, very slowly, the run still does not turn round */
    sim_t s;
    on_wall(&s, 120, 1, HU(350.0f));
    s.p.wall_run_free_look = 1;
    s.p.wall_run_look_back_speed = 0.1f;
    s.p.wall_run_time_limit = 5.0f;
    s.p.wall_run_max_speed = HU(300.0f); /* below 1 m/s at 10% */
    run(&s, k_fwd, 0.2f);
    float worst = 100.0f;
    for (int i = 0; i < 300 && s.st.wall_running; ++i) { tick(&s, back); worst = fminf(worst, s.st.vel[1]); }
    check_f(s.st.wall_running && worst > 0.5f && s.st.vel[1] < 0.9f, "a very slow run keeps its direction", 120, worst, 0.76f);
}

/* Bounce between two walls 3.6 m apart; look = turn the view right round at the first wall and leave it there */
static float chain(float hz, int look, int* walls) {
    sim_t s;
    sim_init(&s, hz);
    s.w.floor = 0;
    s.p.wall_run_free_look = look;
    add_wall(&s, -1.0f, 0.0f, -1.8f, -1000.0f, 1000.0f);
    add_wall(&s, 1.0f, 0.0f, -1.8f, -1000.0f, 1000.0f);
    s.st.pos[0] = 1.7f; s.st.pos[2] = 5.0f;
    s.st.vel[0] = 2.0f; s.st.vel[1] = HU(300.0f); s.st.air_sec = 1.0f;
    ctl_t c = k_fwd;
    *walls = 0;
    float v = 0.0f;
    for (int i = 0; i < (int)(3.0f * hz); ++i) {
        c.jump = s.st.wall_running && s.st.wall_run_sec >= 0.199f;
        if (look && s.st.wall_run_sec > 0.05f) c.yaw = PI_F;
        tick(&s, c);
        *walls += s.st.wall_run_started;
        if (s.st.wall_jumped) v = s.st.vel[1];
    }
    return v;
}

static void test_chain(void) {
    for (int r = 0; r < 4; ++r) {
        int ahead = 0, back = 0;
        const float a = chain(k_rates[r], 0, &ahead), b = chain(k_rates[r], 1, &back);
        check_f(ahead >= 4 && a > HU(400.0f), "chain speed", k_rates[r], a, HU(420.0f));
        check_f(back >= ahead - 1 && near(a, b, 0.6f), "chain looking back all the way", k_rates[r], b, a);
    }
}

static void test_crouch_kick(void) {
    ctl_t both = k_jump, duck = k_fwd;
    both.crouch = duck.crouch = 1;
    for (int r = 0; r < 4; ++r) {
        sim_t start;
        on_wall(&start, k_rates[r], 1, 6.6f);
        start.st.air_jumps_used = 1;
        for (int i = 0; i <= 7; ++i) {
            sim_t plain = start, kick = start, held = start, off = start;
            off.p.crouch_kick = 0;
            tick(&plain, k_jump);
            tick_edges(&kick, both, 1);
            tick(&held, both);
            tick_edges(&off, both, 1);
            const int early = i * 40 < (int)k_rates[r];
            CHECK(plain.st.wall_jumped && kick.st.wall_jumped && kick.st.crouch_kicked == early, "early contact window");
            CHECK(near(kick.st.vel[0], plain.st.vel[0] - (early ? HU(70) : 0), 0.002f) &&
                  near(kick.st.vel[1], plain.st.vel[1], 0.002f) && kick.st.vel[2] == plain.st.vel[2], "only the exit shove");
            CHECK(!off.st.crouch_kicked && !held.st.crouch_kicked && spd(&off) == spd(&plain) && spd(&held) == spd(&plain),
                  "switch off or crouch already held leaves the normal kick");
            CHECK(!kick.st.wall_running && !kick.st.wall_weak && !kick.st.air_jumps_used && !kick.st.wall_coyote_timer,
                  "one exit, double jump available");
            tick_edges(&kick, both, 1);
            CHECK(!kick.st.crouch_kicked && !kick.st.wall_jumped && kick.st.air_jumped, "another press spends the double jump");
            tick_edges(&plain, duck, 1);
            CHECK(!plain.st.crouch_kicked, "jump first");
            tick(&start, k_fwd);
        }
        on_wall(&start, k_rates[r], 1, 6.6f);
        tick_edges(&start, duck, 1);
        CHECK(start.st.wall_run_ended && !start.st.wall_jumped && near(start.st.vel[0], -HU(70), 0.001f), "bump");
        tick(&start, both);
        CHECK(start.st.air_jumped && !start.st.crouch_kicked, "crouch first");
    }
}

/* In the air beside the wall, crouch pressed `early` ticks before the contact (0 = with it) and held; stops on the contact tick */
static void crouch_into_wall(sim_t* s, float hz, int hold, int early) {
    on_wall(s, hz, 1, 6.6f);
    s->p.wall_run_crouch_hold = hold;
    s->st.pos[0] = 0.60f;
    sim_t probe_run = *s;
    int contact = 0;
    while (!probe_run.st.wall_run_started && contact < 1000) {
        tick(&probe_run, k_fwd);
        ++contact;
    }
    ctl_t duck = k_fwd;
    duck.crouch = 1;
    for (int i = 1; i <= contact; ++i) tick_edges(s, i >= contact - early ? duck : k_fwd, i == contact - early);
}

static void test_wall_crouch(void) {
    ctl_t duck = k_fwd, both = k_jump;
    duck.crouch = both.crouch = 1;
    {
        qm_params_t p;
        for (int i = 0; i < QM_PRESET_COUNT; ++i) {
            qm_preset_defaults((qm_preset_id_t)i, &p);
            CHECK(!p.wall_run_crouch_hold, "off in every preset");
        }
    }
    for (int r = 0; r < 4; ++r) {
        const float hz = k_rates[r];
        sim_t s, plain;

        /* Crouch held before the contact */
        crouch_into_wall(&s, hz, 0, 3);
        CHECK(!s.st.wall_running && s.st.wall_run_ended && near(s.st.vel[0], -HU(70), 0.001f), "off: touched and pushed off at once");
        crouch_into_wall(&s, hz, 1, 3);
        crouch_into_wall(&plain, hz, 1, -1);
        CHECK(s.st.wall_running && s.st.wall_run_started, "on: held crouch catches the wall");
        for (int i = 0; i < (int)hz; ++i) {
            tick(&s, duck);
            tick(&plain, k_fwd);
        }
        CHECK(s.st.wall_running && plain.st.wall_running && spd(&s) == spd(&plain) && s.st.pos[2] == plain.st.pos[2],
              "the run is the same as a standing one");

        /* Letting go of crouch changes nothing, a new press lets go */
        sim_t up = s;
        run(&up, k_fwd, 0.1f);
        CHECK(up.st.wall_running, "releasing crouch keeps the run");
        tick_edges(&up, duck, 1);
        CHECK(!up.st.wall_running && up.st.wall_run_ended && up.st.wall_boost == QM_WALL_BOOST_NONE && up.st.wall_coyote_timer <= 0.0f,
              "the next press lets go, without a late wall jump");
        /* The same without the edge flag, and a second button pressed while the first is held */
        up = s;
        tick(&up, k_fwd);
        tick(&up, duck);
        CHECK(!up.st.wall_running, "a new hold counts as a press");
        up = s;
        tick_edges(&up, duck, 1);
        CHECK(!up.st.wall_running, "an edge while held counts too");
        up = s;
        tick_edges(&up, k_fwd, 1);
        CHECK(!up.st.wall_running, "so does the press that switches a toggle off");

        /* That press does not catch the wall again further down, a new one may */
        up = s;
        tick_edges(&up, duck, 1);
        up.w.floor = 0;
        ctl_t back = duck;
        back.f = 0.0f;
        back.r = 1.0f;
        sim_t again = up;
        int caught = 0;
        for (int i = 0; i < (int)(1.5f * hz); ++i) {
            tick(&up, back);
            caught |= up.st.wall_run_started;
        }
        CHECK(!caught && up.st.pos[2] < up.st.last_wall_z - 1.0f && up.st.pos[0] > 0.95f, "slides down past the wall it let go of");
        tick_edges(&again, back, 1);
        for (int i = 0; i < (int)(1.5f * hz) && !caught; ++i) {
            tick(&again, back);
            caught |= again.st.wall_run_started && again.st.wall_running;
        }
        CHECK(caught, "a press made after letting go is a held one again");

        /* Pressed on the contact tick itself: a new press, on or off */
        for (int hold = 0; hold < 2; ++hold) {
            crouch_into_wall(&s, hz, hold, 0);
            CHECK(!s.st.wall_running && s.st.wall_run_ended, "crouch pressed with the contact lets go");
        }
        crouch_into_wall(&s, hz, 1, 1);
        CHECK(s.st.wall_running, "one tick earlier holds");

        /* Kicks: the same with the option on and off, a held crouch gives the normal one, and only one shove */
        for (int i = 0; i <= 7; ++i) {
            sim_t k[2][2];
            for (int hold = 0; hold < 2; ++hold) {
                crouch_into_wall(&s, hz, hold, -1);
                for (int j = 0; j < i; ++j) tick(&s, k_fwd);
                k[hold][0] = k[hold][1] = s;
                tick(&k[hold][0], k_jump);
                tick_edges(&k[hold][1], both, 1);
            }
            CHECK(k[0][0].st.wall_jumped && spd(&k[0][0]) == spd(&k[1][0]), "same wall kick");
            CHECK(k[0][1].st.crouch_kicked == ((i + 1) * 40 < (int)hz) && k[1][1].st.crouch_kicked == k[0][1].st.crouch_kicked &&
                  spd(&k[0][1]) == spd(&k[1][1]) && k[0][1].st.vel[2] == k[1][1].st.vel[2], "same crouch kick");
            crouch_into_wall(&s, hz, 1, 3);
            for (int j = 0; j < i; ++j) tick(&s, duck);
            sim_t held = s;
            tick(&held, both);
            CHECK(held.st.wall_jumped && !held.st.crouch_kicked && near(spd(&held), spd(&k[1][0]), 0.002f), "held crouch and jump: a normal wall kick");
            tick(&s, k_fwd);
            sim_t fresh = s;
            tick_edges(&fresh, both, 1);
            CHECK(fresh.st.wall_jumped && fresh.st.crouch_kicked == ((i + 2) * 40 < (int)hz), "crouch pressed anew with the jump: a crouch kick");
            tick(&fresh, duck);
            tick(&fresh, both);
            CHECK(!fresh.st.crouch_kicked && !fresh.st.wall_jumped, "once");
        }

        /* Runs that end by themselves with crouch held end like standing ones and land in a slide */
        crouch_into_wall(&s, hz, 1, 3);
        s.st.pos[2] = 3.0f;
        int ended = 0, slid = 0;
        for (int i = 0; i < (int)(5.0f * hz) && !slid; ++i) {
            tick(&s, duck);
            if (s.st.wall_run_ended && !ended) {
                ended = 1;
                CHECK(s.st.wall_boost == QM_WALL_BOOST_END && s.st.wall_coyote_timer > 0.0f, "timed out with a late wall jump left");
            }
            slid = s.st.sliding;
        }
        CHECK(ended && slid && s.st.mode == QM_MODE_SLIDE, "held crouch lands in a slide");

        /* A chain with crouch held all the way: the opposite wall is caught as well */
        crouch_into_wall(&s, hz, 1, 3);
        add_wall(&s, 1.0f, 0.0f, -2.0f, -1000.0f, 1000.0f);
        run(&s, duck, 0.2f);
        tick(&s, both);
        CHECK(s.st.wall_jumped, "jumps across");
        for (int i = 0; i < (int)(2.0f * hz) && !s.st.wall_run_started; ++i) tick(&s, duck);
        CHECK(s.st.wall_running && s.st.wall_normal[0] > 0.5f && s.st.wall_run_count == 2, "and catches the other wall");
    }
}

static void test_wall_kick_timing(void) {
    for (int r = 1; r < 4; ++r) {
        const float hz = k_rates[r];
        sim_t s;
        on_wall(&s, hz, 1, 15.0f);
        float previous = 100.0f;
        for (int i = 0; i <= (int)hz / 30; ++i) {
            sim_t jump = s;
            tick(&jump, k_jump);
            CHECK(jump.st.wall_jumped && near(jump.st.vel[1] - s.st.vel[1], HU(80), 0.001f) &&
                  near(jump.st.vel[0], -HU(205), 0.001f), "same kick impulse on later ticks");
            CHECK(spd(&jump) < previous, "above run speed, wall friction favors the first tick");
            previous = spd(&jump);
            tick(&s, k_fwd);
        }

        on_wall(&s, hz, 1, 6.6f);
        s.w.walls[0].s0 = -1.0f; /* right wall ends at y = 1 */
        while (s.st.pos[1] <= 1.0f && s.t < 1.0f) tick(&s, k_fwd);
        CHECK(s.st.wall_running && s.st.wall_run_sec > 0.1f, "run past the end before the next support check");
        sim_t plain = s, edge = s, off = s;
        ctl_t both = k_jump;
        both.crouch = 1;
        off.p.crouch_kick = 0;
        tick(&plain, k_jump);
        tick_edges(&off, both, 1);
        tick_edges(&edge, both, 1);
        CHECK(!plain.st.crouch_kicked && spd(&plain) == spd(&off), "ordinary jump on the edge");
        CHECK(edge.st.crouch_kicked && edge.st.wall_boost == QM_WALL_BOOST_EDGE &&
              near(edge.st.vel[0], plain.st.vel[0] - HU(70), 0.002f), "crouched edge boost");
        tick(&s, k_fwd);
        tick_edges(&s, both, 1);
        CHECK(s.st.wall_jumped && !s.st.crouch_kicked && s.st.wall_boost == QM_WALL_BOOST_EDGE &&
              near(s.st.vel[0], edge.st.vel[0], 0.002f), "late jump keeps just one shove");

        on_wall(&s, hz, 1, 6.6f);
        tick(&s, k_jump);
        ctl_t right = k_idle;
        right.r = 1;
        while (!s.st.wall_running && s.t < 2.0f) tick(&s, right);
        CHECK(s.st.wall_run_started && s.st.wall_start_z < 10.0f, "steering back regrabs below initial contact");
        tick(&s, k_jump);
        CHECK(s.st.wall_jumped && s.st.wall_run_count == 2 && !s.st.air_jumps_used, "a second wall kick");
    }
}

int main(void) {
    test_wall_kick_timing();
    test_crouch_kick();
    test_wall_crouch();
    test_ground();
    test_jumps();
    test_wall_push();
    test_attach();
    test_view_steers_run();
    test_endings();
    test_slides();
    test_rates_agree();
    test_look_back();
    test_look_back_speed();
    test_chain();
    if (g_failures) {
        fprintf(stderr, "%d of %d game-rule checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("All %d Titanfall 2 game-rule checks passed.\n", g_checks);
    return 0;
}
