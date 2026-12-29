/* Unit tests for pilot_guns. Exits non-zero on the first summary with failures. */
#include "pilot_guns.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))

#define MAX_LOG 512
typedef struct run_log {
    int   n;
    float t[MAX_LOG];
    float cam[2], peak_up, end_up, side;
    float reload_start, reload_done;
    float shot_dir[MAX_LOG][2]; /* against the starting aim, camera kick included */
} run_log;

/* Runs for `sec` at `fps`, holding or tapping the trigger. tap_hz 0 = hold. */
static void run(pg_state *st, pg_input in, float sec, float fps, int hold, float tap_hz, run_log *log) {
    const int frames = (int)lroundf(sec * fps);
    pg_output out;
    memset(log, 0, sizeof(*log));
    log->reload_start = log->reload_done = -1.0f;
    float next_tap = 0.0f;
    for (int f = 0; f < frames; ++f) {
        const float t0 = (float)f / fps;
        in.dt_sec = 1.0f / fps;
        in.locked = 1;
        in.fire_held = hold;
        in.fire_pressed = hold && f == 0;
        if (tap_hz > 0.0f && t0 + 1e-5f >= next_tap) {
            in.fire_pressed = 1;
            next_tap += 1.0f / tap_hz;
        }
        pg_step(st, &in, &out);
        in.reload_pressed = 0;
        for (int i = 0; i < out.shot_count && log->n < MAX_LOG; ++i) {
            log->t[log->n] = t0 + out.shots[i].time_sec;
            log->shot_dir[log->n][0] = log->cam[0] + out.shots[i].offset_deg[0];
            log->shot_dir[log->n][1] = log->cam[1] + out.shots[i].offset_deg[1];
            log->n++;
        }
        log->cam[0] += out.cam_delta_deg[0];
        log->cam[1] += out.cam_delta_deg[1];
        if (log->cam[0] > log->peak_up) log->peak_up = log->cam[0];
        if (fabsf(log->cam[1]) > log->side) log->side = fabsf(log->cam[1]);
        if ((out.events & PG_EV_RELOAD_START) && log->reload_start < 0.0f) log->reload_start = t0;
        if ((out.events & PG_EV_RELOAD_DONE) && log->reload_done < 0.0f) log->reload_done = t0 + in.dt_sec;
    }
    log->end_up = log->cam[0];
}

static const float kFps[] = {24.0f, 30.0f, 60.0f, 144.0f, 240.0f, 500.0f};
#define FPS_COUNT ((int)(sizeof(kFps) / sizeof(kFps[0])))

/* Time from one shot to the next with the trigger held, `held` seconds after the first one */
static float gap_after(const pg_gun *g, float held) {
    const float up = g->fire_rate_max_per_sec > 0.0f ? fminf(held / g->speedup_sec, 1.0f) : 0.0f;
    return 1.0f / (g->fire_rate_per_sec + up * (g->fire_rate_max_per_sec - g->fire_rate_per_sec)) + g->rechamber_sec;
}
static int rounds_of(const pg_gun *g) { return g->clip_size / (g->ammo_per_shot > 1 ? g->ammo_per_shot : 1); }

static void test_data(void) {
    CHECK(pg_gun_get(-1) == pg_gun_get(0) && pg_gun_get(999) == pg_gun_get(0), "bad ids are clamped");
    CHECK(pg_gun_from_key("nope") == -1 && pg_gun_from_key(NULL) == -1, "unknown keys");
    int per_class[PG_CLASS_COUNT] = {0};
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        per_class[g->gun_class]++;
        CHECK(pg_gun_from_key(g->key) == i, "%s key round trip", g->name);
        CHECK(g->damage_near >= g->damage_far && g->near_u <= g->far_u, "%s falloff order", g->name);
        if (!g->no_magazine) CHECK(g->reload_late_sec[0] < g->reload_sec && g->reload_empty_late_sec[0] <= g->reload_empty_sec &&
              g->reload_sec <= g->reload_empty_sec, "%s reload order", g->name);
        for (int s = 1; s < PG_RELOAD_STAGES; ++s) {
            CHECK((g->reload_late_sec[s] < g->reload_late_sec[s - 1] || g->reload_late_sec[s] == 0.0f) &&
                  (g->reload_empty_late_sec[s] < g->reload_empty_late_sec[s - 1] || g->reload_empty_late_sec[s] == 0.0f), "%s checkpoint %d", g->name, s);
        }
        CHECK((g->clip_size % g->ammo_min_to_fire == 0 || g->refill_per_sec > 0.0f) && g->clip_size % (g->ammo_per_shot > 1 ? g->ammo_per_shot : 1) == 0 && (g->burst_count == 1 || g->clip_size % g->burst_count == 0), "%s magazine", g->name);
        for (int a = 0; a < 3; ++a) CHECK(g->spring_hip[a].constant > 0 && g->spring_ads[a].damping > 0, "%s springs", g->name);
    }
    static const int want[PG_CLASS_COUNT] = {4, 6, 5, 3, 2, 4, 7}; /* SMGs, pistols, rifles, machine guns, shotguns, snipers, launchers */
    for (int c = 0; c < PG_CLASS_COUNT; ++c) CHECK(per_class[c] == want[c], "class %d has %d guns", c, per_class[c]);
    CHECK(NEAR(pg_zoom_magnification(pg_gun_get(PG_RE45)), 1.0f, 1e-4f), "RE-45 does not zoom");
    CHECK(NEAR(pg_zoom_magnification(pg_gun_get(PG_CAR)), 1.690f, 0.002f), "45 deg against 70 deg");
}

static void test_cadence(void) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        if (g->fire_mode == PG_FIRE_BURST || g->charge_sec > 0.0f) continue;
        const int rounds = rounds_of(g);
        float sec = 0.05f;
        for (int n = 1; n < rounds; ++n) sec += gap_after(g, sec - 0.05f);
        for (int f = 0; f < FPS_COUNT; ++f) {
            pg_state st;
            run_log log;
            pg_init(&st, i, 7);
            pg_input in = {0};
            if (g->needs_aim) st.zoom = 1.0f, in.aim_held = 1;
            if (g->fire_mode == PG_FIRE_AUTO) run(&st, in, sec, kFps[f], 1, 0.0f, &log);
            else run(&st, in, sec + 0.4f, kFps[f], 0, 60.0f, &log); /* clicking faster than the gun */
            CHECK(log.n >= rounds, "%s fired %d at %.0f fps", g->name, log.n, kFps[f]);
            CHECK(NEAR(log.t[0], 0.0f, 1e-6f), "%s first shot is immediate", g->name);
            /* Semi pulls wait in the press buffer, so only a slow frame can add a gap */
            const float slack = g->fire_mode == PG_FIRE_AUTO ? 3e-4f : 1.0f / kFps[f] + 0.002f;
            for (int s = 1; s < log.n && s < rounds; ++s) {
                const float gap = log.t[s] - log.t[s - 1], want = gap_after(g, log.t[s - 1] - log.t[0]);
                CHECK(gap >= want - 3e-4f && gap <= want + slack, "%s gap %d = %.4f, want %.4f, at %.0f fps", g->name, s, gap, want, kFps[f]);
            }
        }
    }
    /* Holding a semi-auto fires once */
    pg_state st;
    run_log log;
    pg_input in = {0};
    pg_init(&st, PG_G2A5, 1);
    run(&st, in, 2.0f, 60.0f, 1, 0.0f, &log);
    CHECK(log.n == 1, "held G2A5 fired %d", log.n);
    /* A tap on an automatic fires once, and tapping fast does not beat its rate */
    pg_init(&st, PG_CAR, 1);
    run(&st, in, 1.0f, 240.0f, 0, 60.0f, &log);
    CHECK(log.n <= 15 && log.n >= 14, "tapped CAR fired %d in 1 s", log.n);
}

static void test_burst(void) {
    const pg_gun *g = pg_gun_get(PG_HEMLOK);
    for (int f = 0; f < FPS_COUNT; ++f) {
        pg_state st;
        run_log log;
        pg_input in = {0};
        pg_init(&st, PG_HEMLOK, 3);
        run(&st, in, 0.36f, kFps[f], 0, 0.5f, &log); /* one tap */
        CHECK(log.n == 3, "one pull = %d shots at %.0f fps", log.n, kFps[f]);
        CHECK(NEAR(log.t[1] - log.t[0], 1.0f / 15.5f, 2e-4f) && NEAR(log.t[2] - log.t[1], 1.0f / 15.5f, 2e-4f), "burst spacing");
        pg_init(&st, PG_HEMLOK, 3);
        run(&st, in, 2.0f, kFps[f], 0, 60.0f, &log); /* mashing */
        CHECK(log.n > 12 && log.t[3] - log.t[2] >= g->burst_delay_sec - 2e-4f &&
              log.t[3] - log.t[2] <= g->burst_delay_sec + 1.0f / kFps[f] + 0.002f, "gap between bursts %.3f", log.t[3] - log.t[2]);
    }
    pg_state st;
    run_log log;
    pg_input in = {0};
    pg_init(&st, PG_HEMLOK, 3);
    run(&st, in, 2.0f, 60.0f, 1, 0.0f, &log);
    CHECK(log.n == 3, "held trigger = one burst (%d)", log.n);
    CHECK(NEAR(pg_sustained_rate(g), 3.0f / (2.0f / 15.5f + 0.25f), 1e-3f), "sustained rate");
    /* Below the minimum it reloads instead of firing */
    pg_init(&st, PG_HEMLOK, 3);
    st.ammo = 2;
    run(&st, in, 0.5f, 60.0f, 1, 0.0f, &log);
    CHECK(log.n == 0 && log.reload_start >= 0.0f, "2 rounds left reloads");
}

/* One pull can fire several rounds, for a lock-on: all at the gun's rate, at the same times at any frame rate */
static void test_volley(void) {
    for (int f = 0; f < FPS_COUNT; ++f) {
        pg_state st;
        pg_output out;
        pg_input in = {0};
        float t[16];
        int n = 0, order_ok = 1;
        pg_init(&st, PG_SMART_PISTOL, 3);
        in.volley = 5;
        for (int i = 0; i < (int)(2.0f * kFps[f]); ++i) {
            in.dt_sec = 1.0f / kFps[f];
            in.fire_held = in.fire_pressed = i == 0;
            pg_step(&st, &in, &out);
            in.volley = 0; /* the count is read at the pull, not later */
            for (int s = 0; s < out.shot_count && n < 16; ++s) {
                if (out.shots[s].burst_index != n) order_ok = 0;
                t[n++] = (float)i * in.dt_sec + out.shots[s].time_sec;
            }
        }
        CHECK(n == 5 && order_ok && st.burst_left == 0, "volley fired %d at %.0f fps", n, kFps[f]);
        for (int s = 1; s < n; ++s) CHECK(NEAR(t[s] - t[s - 1], 0.125f, 1e-3f), "volley gap %d is %.4f at %.0f fps", s, t[s] - t[s - 1], kFps[f]);
    }
    /* It stops with the magazine, and a pull without locks fires one */
    pg_state st;
    run_log log;
    pg_input in = {0};
    pg_init(&st, PG_SMART_PISTOL, 3);
    st.ammo = 2;
    in.volley = 5;
    run(&st, in, 1.0f, 120.0f, 0, 0.9f, &log);
    CHECK(log.n == 2, "2 rounds left, volley of 5 fired %d", log.n);
    pg_init(&st, PG_SMART_PISTOL, 3);
    in.volley = 0;
    run(&st, in, 1.0f, 120.0f, 1, 0.0f, &log);
    CHECK(log.n == 1, "held without locks fired %d", log.n);
    /* The Smart Pistol fires in a sprint at once and does not end it; the others do */
    for (int gun = PG_P2016; gun <= PG_SMART_PISTOL; gun += PG_SMART_PISTOL - PG_P2016) {
        pg_output out;
        pg_init(&st, gun, 3);
        in.sprinting = 1;
        run(&st, in, 1.0f, 120.0f, 0, 0.0f, &log);
        in.dt_sec = 1.0f / 120.0f;
        in.fire_held = in.fire_pressed = 1;
        pg_step(&st, &in, &out);
        in.fire_held = in.fire_pressed = 0;
        CHECK(out.shot_count == (gun == PG_SMART_PISTOL) && out.blocks_sprint == (gun != PG_SMART_PISTOL), "%s in a sprint: %d shots, blocks %d",
              pg_gun_get(gun)->name, out.shot_count, out.blocks_sprint);
    }
}

static void test_falloff(void) {
    const pg_gun *car = pg_gun_get(PG_CAR), *g2 = pg_gun_get(PG_G2A5);
    CHECK(NEAR(pg_damage(car, 0.0f, 0), 25.0f, 1e-3f) && NEAR(pg_damage(car, 25.4f, 0), 25.0f, 1e-3f), "CAR near");
    CHECK(NEAR(pg_damage(car, 31.75f, 0), 19.0f, 0.01f), "CAR halfway %.2f", pg_damage(car, 31.75f, 0));
    CHECK(NEAR(pg_damage(car, 38.1f, 0), 13.0f, 0.01f) && NEAR(pg_damage(car, 76.2f, 0), 10.0f, 0.01f) &&
          NEAR(pg_damage(car, 500.0f, 0), 10.0f, 0.01f), "CAR far and very far");
    CHECK(NEAR(pg_damage(g2, 500.0f, 0), 35.0f, 1e-3f), "G2A5 has no third step");
    CHECK(NEAR(pg_damage(car, 10.0f, 1), 37.5f, 1e-3f), "headshot");
    CHECK(NEAR(pg_damage(car, pg_headshot_range_m(car) + 1.0f, 1), 10.0f, 1e-3f), "no headshot past the range");
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        float last = 1e9f;
        for (float d = 0.0f; d < 120.0f; d += 0.5f) {
            const float v = pg_damage(pg_gun_get(i), d, 0);
            CHECK(v <= last + 1e-4f && v > 0.0f, "%s falloff rises at %.1f m", pg_gun_get(i)->name, d);
            last = v;
        }
    }
    CHECK(isfinite(pg_damage(car, NAN, 0)), "NaN distance");
}

/* Shell by shell, self-refilling and without a magazine: test_heavy_guns.c */
static int plain_reload(const pg_gun *g) { return !g->no_magazine && g->reload_round_sec <= 0.0f && g->refill_per_sec <= 0.0f; }

static void test_reload(void) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        if (!plain_reload(g)) continue;
        for (int f = 0; f < FPS_COUNT; ++f) {
            const float frame = 1.0f / kFps[f];
            pg_state st;
            run_log log;
            pg_input in = {0};
            pg_init(&st, i, 5);
            in.reload_pressed = 1;
            run(&st, in, 0.3f, kFps[f], 0, 0.0f, &log);
            CHECK(log.reload_start < 0.0f, "%s full magazine does not reload", g->name);
            pg_init(&st, i, 5);
            st.ammo = g->clip_size > g->ammo_min_to_fire ? g->ammo_min_to_fire : 0;
            const float want = st.ammo ? g->reload_sec : g->reload_empty_sec;
            in.reload_pressed = 1;
            run(&st, in, 5.0f, kFps[f], 0, 0.0f, &log);
            CHECK(NEAR(log.reload_done, want, frame + 1e-3f) && st.ammo == g->clip_size, "%s tactical %.3f", g->name, log.reload_done);
            pg_init(&st, i, 5);
            st.ammo = 0;
            in.reload_pressed = 0;
            run(&st, in, 5.0f, kFps[f], 0, 0.0f, &log);
            CHECK(NEAR(log.reload_done, g->reload_empty_sec, frame + 1e-3f) && st.ammo == g->clip_size, "%s empty %.3f", g->name, log.reload_done);
        }
        /* Cancelled just after any checkpoint, full or empty, it carries on from there */
        for (int empty = 0; empty < 2; ++empty) {
            const float *late = empty ? g->reload_empty_late_sec : g->reload_late_sec;
            for (int s = 0; s < PG_RELOAD_STAGES && late[s] > 0.0f; ++s) {
                pg_state st;
                run_log log;
                pg_input in = {0};
                pg_init(&st, i, 5);
                st.ammo = empty ? 0 : g->ammo_min_to_fire;
                in.reload_pressed = !empty;
                run(&st, in, (empty ? g->reload_empty_sec : g->reload_sec) - late[s] + 0.02f, 240.0f, 0, 0.0f, &log);
                in.reload_pressed = 0;
                const int left = st.ammo;
                const float away = pg_holster(&st);
                CHECK(NEAR(away, g->holster_sec, 1e-6f) && left < g->clip_size, "%s holster", g->name);
                pg_deploy(&st, 0.0f);
                /* An empty gun carries on by itself, the other one when asked. Ask once the gun is up. */
                float from = g->deploy_sec;
                if (!empty) {
                    run(&st, in, g->deploy_sec + 0.02f, 240.0f, 0, 0.0f, &log);
                    in.reload_pressed = 1;
                    from = 0.0f;
                }
                run(&st, in, 5.0f, 240.0f, 0, 0.0f, &log);
                CHECK(NEAR(log.reload_done, from + late[s], 0.02f), "%s resumed %s reload, checkpoint %d: %.3f", g->name,
                      empty ? "empty" : "normal", s, log.reload_done);
                CHECK(st.reload_stage == 0 && st.ammo == g->clip_size, "%s stage cleared", g->name);
            }
        }
    }
}

static void test_handling(void) {
    pg_state st;
    pg_output out;
    run_log log;
    pg_input in = {0};
    /* Swap: no shot until the old gun is away and this one is up */
    pg_init(&st, PG_CAR, 1);
    pg_deploy(&st, 0.5f);
    run(&st, in, 2.0f, 240.0f, 1, 0.0f, &log);
    CHECK(NEAR(log.t[0], 0.5f + 0.66f, 0.002f), "first shot after swap %.3f", log.t[0]);
    /* Sprint: lowered, then raise time before the first shot, even from a short tap */
    pg_init(&st, PG_CAR, 1);
    in.sprinting = 1;
    run(&st, in, 1.0f, 240.0f, 0, 0.0f, &log);
    CHECK(NEAR(st.lowered, 1.0f, 1e-4f), "lowered while sprinting");
    run(&st, in, 1.0f, 240.0f, 0, 0.9f, &log);
    CHECK(log.n >= 1 && NEAR(log.t[0], 0.3f, 0.006f), "raise before firing %.3f", log.n ? log.t[0] : -1.0f);
    in.sprinting = 0;
    /* Aim timing and move speed */
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        pg_init(&st, i, 1);
        in.aim_held = 1;
        in.dt_sec = 0.001f;
        int n = 0;
        do { pg_step(&st, &in, &out); n++; } while (out.zoom_frac < 1.0f && n < 1000);
        CHECK(NEAR(n * 0.001f, g->zoom_in_sec, 0.003f) && NEAR(out.move_scale, g->ads_move_scale, 1e-4f), "%s zoom in %d ms", g->name, n);
        in.aim_held = 0;
        n = 0;
        do { pg_step(&st, &in, &out); n++; } while (out.zoom_frac > 0.0f && n < 1000);
        CHECK(NEAR(n * 0.001f, g->zoom_out_sec, 0.003f), "%s zoom out %d ms", g->name, n);
    }
    /* Bad time is a no-op */
    pg_init(&st, PG_CAR, 1);
    pg_state before = st;
    in.fire_held = in.fire_pressed = 1;
    const float bad[] = {0.0f, -1.0f, NAN, INFINITY};
    for (int i = 0; i < 4; ++i) {
        in.dt_sec = bad[i];
        CHECK(pg_step(&st, &in, &out) == 0 && out.shot_count == 0 && memcmp(&before, &st, sizeof(st)) == 0, "bad dt %d", i);
    }
    in.dt_sec = 100.0f;
    CHECK(pg_step(&st, &in, &out) == 1 && out.shot_count <= PG_MAX_SHOTS, "huge dt");
}

static void test_spread(void) {
    pg_state st;
    pg_output out;
    run_log log;
    /* Aimed shots have no cone, except on the guns that say so */
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        pg_init(&st, i, 11);
        pg_input in = {0};
        in.aim_held = 1;
        run(&st, in, 0.5f, 60.0f, 0, 0.0f, &log);
        for (int k = 0; k < 60; ++k) {
            in.dt_sec = 1.0f / 60.0f;
            in.fire_held = 1;
            in.fire_pressed = k % 12 == 0;
            pg_step(&st, &in, &out);
            for (int s = 0; s < out.shot_count; ++s) CHECK(NEAR(out.shots[s].spread_deg, pg_gun_get(i)->spread_ads_deg[0], 1e-4f) || (pg_gun_get(i)->spread_kick_max_ads_deg[0] > 0.0f && k > 0), "%s aimed cone %.3f", pg_gun_get(i)->name, out.shots[s].spread_deg);
        }
    }
    /* Resting cones per stance */
    const struct { float speed; int crouch, air, wall; float want; } hemlok[] = {
        {0.0f, 0, 0, 0, 5.5f}, {4.4069f, 0, 0, 0, 8.0f}, {0.0f, 1, 0, 0, 4.5f}, {0.0f, 0, 1, 0, 11.0f}, {9.0f, 0, 1, 1, 9.9f}} /* on a wall: 0.9 of the air cone */;
    for (int i = 0; i < 5; ++i) {
        pg_input in = {0};
        in.speed_mps = hemlok[i].speed;
        in.crouched = hemlok[i].crouch;
        in.airborne = hemlok[i].air;
        in.wallrunning = hemlok[i].wall;
        pg_init(&st, PG_HEMLOK, 1);
        in.dt_sec = 0.02f;
        for (int k = 0; k < 60; ++k) pg_step(&st, &in, &out);
        CHECK(NEAR(out.spread_deg, hemlok[i].want, 0.01f), "Hemlok stance %d cone %.3f", i, out.spread_deg);
    }
    /* Growth stops at the cap, then waits and shrinks */
    pg_init(&st, PG_R97, 2);
    pg_input in = {0};
    run(&st, in, 1.0f, 60.0f, 1, 0.0f, &log);
    CHECK(NEAR(st.spread_kick_deg, 2.0f, 1e-4f), "R-97 cone cap %.3f", st.spread_kick_deg);
    pg_init(&st, PG_R201, 2);
    run(&st, in, 0.5f, 240.0f, 1, 0.0f, &log);
    const float grown = st.spread_kick_deg;
    run(&st, in, 0.2f, 240.0f, 0, 0.0f, &log);
    CHECK(grown > 1.5f && st.spread_kick_deg < grown && st.spread_kick_deg > 0.0f, "R-201 cone %.2f shrinks to %.2f", grown, st.spread_kick_deg);
    run(&st, in, 2.0f, 240.0f, 0, 0.0f, &log);
    CHECK(st.spread_kick_deg == 0.0f, "cone settles");
    /* Bullets scatter in a bell curve around the middle; the cone's edge is two standard deviations out */
    int inside = 0, half = 0, n = 0;
    double sum[2] = {0.0, 0.0};
    for (uint32_t seed = 1; seed <= 20000; ++seed) {
        pg_init(&st, PG_HEMLOK, seed);
        in.dt_sec = 0.004f;
        in.fire_pressed = 1;
        pg_step(&st, &in, &out);
        const float r = hypotf(out.shots[0].offset_deg[0], out.shots[0].offset_deg[1]) / 2.75f;
        inside += r < 1.0f;
        half += r < 0.5f;
        for (int a = 0; a < 2; ++a) sum[a] += out.shots[0].offset_deg[a];
        n++;
    }
    CHECK(fabs((double)inside / n - 0.8647) < 0.01 && fabs((double)half / n - 0.3935) < 0.015, "bell curve: %.3f in the cone, %.3f in its inner half",
          (double)inside / n, (double)half / n);
    CHECK(fabs(sum[0] / n) < 0.05 && fabs(sum[1] / n) < 0.05, "shots centre on the aim");
}

/* One shot from rest, stepped by next to no time: the spring still holds exactly what the kick added */
static pg_state one_kick(int gun, uint32_t seed, float zoom, float heat, int string_shots, pg_input in, pg_output *out) {
    pg_state st;
    pg_init(&st, gun, seed);
    st.zoom = zoom;
    st.heat = heat;
    st.string_shots = string_shots;
    st.crouch = in.crouched ? 1.0f : 0.0f;
    st.press_sec = 0.05f;
    in.fire_held = 1;
    in.aim_held = zoom > 0.0f;
    in.dt_sec = 1e-6f;
    in.locked = 1;
    if (pg_gun_get(gun)->charge_sec > 0.0f) { /* fires when let go */
        st.charge = 1.0f;
        in.fire_held = 0;
    }
    pg_step(&st, &in, out);
    return st;
}

static void test_kick(void) {
    const pg_input still = {0};
    pg_output out;
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        const float first = g->scale_first_ads != 0.0f ? g->scale_first_ads : (g->heat_start < g->heat_end ? g->scale_min_ads : g->scale_max_ads);
        float lo[3] = {99.0f, 99.0f, 99.0f}, hi[3] = {-99.0f, -99.0f, -99.0f};
        int same_side = 0, sides = 0;
        for (uint32_t seed = 1; seed <= 4000; ++seed) {
            const pg_state st = one_kick(i, seed, 1.0f, 0.0f, 0, still, &out);
            for (int a = 0; a < 3; ++a) {
                lo[a] = fminf(lo[a], st.kick_deg[a]);
                hi[a] = fmaxf(hi[a], st.kick_deg[a]);
            }
            /* Soft kick: 20 per second of the same random kick */
            const float hard[3] = {g->kick_pitch_hard, g->kick_yaw_hard, g->kick_roll_hard};
            const float soft[3] = {g->kick_pitch_soft, g->kick_yaw_soft, g->kick_roll_soft};
            if (seed <= 20) for (int a = 0; a < 3; ++a)
                CHECK(NEAR(st.kick_vel[a] * hard[a], st.kick_deg[a] * soft[a] * 20.0f, 0.06f), "%s soft kick, axis %d", g->name, a);
            const float yaw = st.kick_vel[1] - 20.0f * first * g->kick_yaw_deg * g->kick_yaw_soft;
            const float roll = st.kick_vel[2] - 20.0f * g->kick_roll_deg * g->kick_roll_soft;
            if (yaw != 0.0f && roll != 0.0f) { sides++; same_side += (yaw > 0.0f) == (roll > 0.0f); }
            /* Later in a string, in the air and crouched the roll kick is the same */
            if (seed <= 50) {
                pg_input odd = {0};
                odd.airborne = 1;
                odd.crouched = 1;
                odd.speed_mps = 6.0f;
                const pg_state late = one_kick(i, seed, 1.0f, g->heat_end, 5, odd, &out);
                CHECK(NEAR(late.kick_deg[2], st.kick_deg[2], 1e-4f), "%s roll is not scaled: %.3f, %.3f", g->name, late.kick_deg[2], st.kick_deg[2]);
            }
        }
        /* The random widths are full widths: half of them to each side. Roll's is not halved. */
        const float want[3][2] = {
            {first * g->kick_pitch_hard * (g->kick_pitch_deg - 0.5f * g->kick_pitch_random_deg), first * g->kick_pitch_hard * (g->kick_pitch_deg + 0.5f * g->kick_pitch_random_deg)},
            {first * g->kick_yaw_hard * (g->kick_yaw_deg - 0.5f * g->kick_yaw_random_deg), first * g->kick_yaw_hard * (g->kick_yaw_deg + 0.5f * g->kick_yaw_random_deg)},
            {g->kick_roll_hard * (g->kick_roll_deg - g->kick_roll_max_deg), g->kick_roll_hard * (g->kick_roll_deg + g->kick_roll_max_deg)}};
        for (int a = 0; a < 3; ++a)
            CHECK(NEAR(lo[a], want[a][0], 0.01f) && NEAR(hi[a], want[a][1], 0.01f), "%s axis %d kicks %.3f..%.3f, want %.3f..%.3f",
                  g->name, a, lo[a], hi[a], want[a][0], want[a][1]);
        if (sides) CHECK(fabsf((float)same_side / (float)sides - 0.5f) < 0.04f, "%s roll side is its own coin toss (%.3f)", g->name, (float)same_side / (float)sides);
    }
    /* R-201, aimed: 0.555 to 0.74 degrees of roll a shot, from the first to the last */
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        const float r = fabsf(one_kick(PG_R201, seed, 1.0f, 0.0f, 0, still, &out).kick_deg[2]);
        CHECK(r >= 0.554f && r <= 0.741f, "R-201 roll %.3f", r);
        CHECK(one_kick(PG_FLATLINE, seed, 1.0f, 0.0f, 0, still, &out).kick_deg[2] == 0.0f, "the Flatline has no hard roll kick");
    }
    /* A first-shot scale of 0 means none is given, not no kick: the Flatline's first aimed shot kicks at 1.5 */
    const pg_gun *fl = pg_gun_get(PG_FLATLINE);
    float most = 0.0f;
    for (uint32_t seed = 1; seed <= 2000; ++seed) most = fmaxf(most, fabsf(one_kick(PG_FLATLINE, seed, 1.0f, 0.0f, 0, still, &out).kick_deg[1]));
    CHECK(NEAR(most, 1.5f * fl->kick_yaw_hard * (fabsf(fl->kick_yaw_deg) + 0.5f * fl->kick_yaw_random_deg), 0.01f), "Flatline first kick %.3f", most);
    /* Camera and gun share one spring: together they are all of it, and bullets follow both */
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        const pg_state st = one_kick(i, 7, 0.0f, 0.0f, 0, still, &out);
        for (int a = 0; a < 2; ++a) {
            CHECK((NEAR(st.cam_deg[a] + out.gun_deg[a], st.kick_deg[a], 1e-4f) || g->drift_hip_pitch_speed > 0.0f) && NEAR(out.gun_deg[a], g->gun_fraction_hip * st.kick_deg[a], 1e-4f), "%s split", g->name);
            CHECK(NEAR(out.model_deg[a], out.gun_deg[a] * g->gun_model_scale_hip, 1e-3f), "%s drawn gun", g->name);
        }
        CHECK(out.cam_roll_deg == st.kick_deg[2] && out.model_deg[2] == -out.cam_roll_deg, "%s: all roll on the camera, the gun stays level", g->name);
    }
    /* Build-up stops at the end of its range */
    pg_state st;
    run_log log;
    pg_input in = {0};
    pg_init(&st, PG_R201, 1);
    run(&st, in, 1.0f, 60.0f, 1, 0.0f, &log);
    CHECK(st.heat <= pg_gun_get(PG_R201)->heat_end && st.string_shots == log.n, "build-up %.2f after %d shots", st.heat, log.n);
    run(&st, in, 1.0f, 60.0f, 0, 0.0f, &log);
    CHECK(st.heat == 0.0f && st.string_shots == 0, "let go: the next shot is a first shot again");
    /* Letting go in the middle of a burst is not a new string: only the burst's own first shot counts as one */
    for (int f = 0; f < FPS_COUNT; ++f) {
        pg_init(&st, PG_HEMLOK, 3);
        in.fire_held = in.fire_pressed = 0;
        run(&st, in, 0.1f, kFps[f], 0, 0.0f, &log);
        in.dt_sec = 1.0f / kFps[f];
        int shots = 0;
        for (int k = 0; k < (int)(0.2f * kFps[f]) + 2; ++k) {
            in.fire_pressed = k == 0;
            pg_step(&st, &in, &out);
            shots += out.shot_count;
            if (shots > 0 && shots < 3) CHECK(st.string_shots == shots, "burst shot %d counted as %d", shots, st.string_shots);
        }
        CHECK(shots == 3, "a tap fires the whole burst");
    }
}

/* The recoil spring against a plain small-step integration, and its rest */
static void test_spring(void) {
    for (int aim = 0; aim < 2; ++aim) {
        const pg_gun *g = pg_gun_get(PG_R201);
        const pg_spring *s = aim ? g->spring_ads : g->spring_hip;
        pg_state st;
        pg_output out;
        pg_input in = {0};
        pg_init(&st, PG_R201, 1);
        st.zoom = (float)aim;
        in.aim_held = aim;
        double x[3] = {2.0, -1.0, 0.7}, v[3] = {10.0, 30.0, -5.0};
        for (int a = 0; a < 3; ++a) { st.kick_deg[a] = (float)x[a]; st.kick_vel[a] = (float)v[a]; }
        int crossings = 0;
        for (int f = 0; f < 18; ++f) { /* 0.3 s at 60 fps */
            in.dt_sec = 1.0f / 60.0f;
            pg_step(&st, &in, &out);
            for (int n = 0; n < 200000 / 60; ++n) for (int a = 0; a < 3; ++a) {
                const double h = (1.0 / 60.0) / (200000 / 60), before = x[a];
                v[a] += (-(double)s[a].constant * x[a] - (double)s[a].damping * v[a]) * h;
                x[a] += v[a] * h;
                crossings += a == 2 && before * x[a] < 0.0;
            }
            for (int a = 0; a < 3; ++a) CHECK(NEAR(st.kick_deg[a], x[a], 0.01f), "spring %d at frame %d: %.4f, want %.4f", a, f, st.kick_deg[a], x[a]);
        }
        CHECK(NEAR((float)crossings / 0.6f, aim ? 22.5f : 17.8f, 1.7f), "R-201 roll swings %.1f times a second", (float)crossings / 0.6f);
        in.dt_sec = 2.0f / 60.0f;
        for (int f = 0; f < 90; ++f) pg_step(&st, &in, &out);
        for (int a = 0; a < 3; ++a) CHECK(st.kick_deg[a] == 0.0f && st.kick_vel[a] == 0.0f, "the spring comes to a full stop");
    }
}

/* SMGs wander a little while aimed; nothing else does, except the Charge Rifle, and that one from the hip too */
static void test_drift(void) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        for (int aim = 0; aim < 2; ++aim) {
            pg_state st;
            pg_output out;
            pg_input in = {0};
            float cam[2] = {0.0f, 0.0f}, most[2] = {0.0f, 0.0f}, jump = 0.0f;
            pg_init(&st, i, 1);
            in.aim_held = aim;
            in.dt_sec = 1.0f / 60.0f;
            for (int f = 0; f < 60 * 40; ++f) {
                in.airborne = (f / 90) % 3 == 1;
                pg_step(&st, &in, &out);
                for (int a = 0; a < 2; ++a) {
                    cam[a] += out.cam_delta_deg[a];
                    most[a] = fmaxf(most[a], fabsf(cam[a]));
                    jump = fmaxf(jump, fabsf(out.cam_delta_deg[a]));
                }
            }
            if (i == PG_CHARGE_RIFLE) {
                CHECK(most[0] > 0.15f && most[0] < 1.9f && most[1] > 0.05f && most[1] < 1.2f && jump < 0.18f, "%s aim %d drifts %.2f / %.2f, jumps %.3f", g->name, aim, most[0], most[1], jump);
                continue;
            }
            const int drifts = aim && g->gun_class == PG_CLASS_SMG;
            CHECK(drifts ? most[0] > 0.3f && most[0] < 1.2f && most[1] > 0.3f && most[1] < 1.1f && jump < 0.12f : most[0] == 0.0f && most[1] == 0.0f,
                  "%s aim %d drifts %.2f / %.2f, jumps %.3f", g->name, aim, most[0], most[1], jump);
            in.aim_held = 0;
            for (int f = 0; f < 60; ++f) { pg_step(&st, &in, &out); cam[0] += out.cam_delta_deg[0]; cam[1] += out.cam_delta_deg[1]; }
            CHECK(fabsf(cam[0]) < 1e-3f && fabsf(cam[1]) < 1e-3f, "%s gives the drift back", g->name);
        }
    }
}

static void test_recoil(void) {
    pg_input in = {0};
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        if (g->charge_sec > 0.0f) continue; /* does not fire in half a second */
        double up = 0.0, side = 0.0, permanent = 0.0;
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            pg_state st;
            run_log log, rest;
            pg_init(&st, i, seed);
            in.aim_held = 1;
            run(&st, in, 0.4f, 60.0f, 0, 0.0f, &log);
            const float drift = st.cam_deg[0]; /* already in the view when the string starts */
            if (g->fire_mode == PG_FIRE_AUTO) run(&st, in, 0.5f, 60.0f, 1, 0.0f, &log);
            else run(&st, in, 0.5f, 60.0f, 0, 60.0f, &log);
            up += log.peak_up;
            side += log.side;
            in.aim_held = 0; /* the drift ends with the aim */
            run(&st, in, 3.0f, 60.0f, 0, 0.0f, &rest);
            /* After a rest every spring is home: what is left is only the permanent part */
            for (int a = 0; a < 3; ++a) CHECK(st.kick_deg[a] == 0.0f, "%s spring %d home", g->name, a);
            const float left = log.end_up + rest.end_up + drift;
            permanent += left;
            if (g->perm_pitch_deg == 0.0f && g->perm_pitch_random_deg == 0.0f)
                CHECK(fabsf(left) < 0.001f, "%s view comes back (%.3f)", g->name, left);
        }
        CHECK((up / 200.0 + side / 200.0 > 0.1 || g->gun_fraction_ads >= 0.9f) && /* 1 = all of it turns the gun, none the camera */
              up / 200.0 < 20.0, "%s kicks (up %.3f, side %.3f)", g->name, up / 200.0, side / 200.0);
        if (i == PG_FLATLINE) CHECK(side > 5.0 * up, "the Flatline kicks sideways");
        if (i == PG_HEMLOK) CHECK(permanent / 200.0 > 0.2, "Hemlok climbs for good %.3f", permanent / 200.0);
        printf("  %-14s mean aimed peak in 0.5 s: %.2f up, %.2f sideways; left after rest: %+.2f up\n", g->name, up / 200.0, side / 200.0, permanent / 200.0);
    }
    in.aim_held = 0;
    /* At the hip part of the kick turns the gun, not the camera */
    pg_state st;
    pg_output out;
    pg_init(&st, PG_FLATLINE, 4);
    in.dt_sec = 1.0f / 60.0f;
    in.fire_held = 1;
    float gun = 0.0f;
    for (int k = 0; k < 30; ++k) { pg_step(&st, &in, &out); gun = fmaxf(gun, fabsf(out.gun_deg[1])); }
    CHECK(gun > 0.1f, "Flatline gun swing at the hip %.2f", gun);
}

/*
 * The camera's roll in sustained fire, whatever the stance or frame rate: never more than single kicks can add up to,
 * alike on the ground and in the air, and gone when the player turns it off, with nothing else changed.
 */
static void test_roll(void) {
    static const float fps[] = {30.0f, 60.0f, 90.0f, 144.0f, 240.0f};
    float mean[PG_GUN_COUNT][2];
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        if (g->charge_sec > 0.0f) continue;
        const float one = g->kick_roll_hard * (g->kick_roll_deg + g->kick_roll_max_deg);
        for (int aim = 0; aim < 2; ++aim) {
            float sum[2] = {0.0f, 0.0f}, most = 0.0f;
            for (int f = 0; f < (int)(sizeof(fps) / sizeof(fps[0])); ++f) for (int air = 0; air < 2; ++air) for (uint32_t seed = 1; seed <= 24; ++seed) {
                pg_state st, flat;
                pg_output out, out2;
                pg_input in = {0};
                pg_init(&st, i, seed);
                in.dt_sec = 1.0f / fps[f];
                in.aim_held = aim;
                in.airborne = air;
                float peak = 0.0f;
                for (int k = 0; k < (int)(1.9f * fps[f]); ++k) {
                    in.fire_held = (float)k > 0.4f * fps[f] && (g->fire_mode == PG_FIRE_AUTO || k % 2 == 0);
                    in.fire_pressed = in.fire_held && g->fire_mode != PG_FIRE_AUTO;
                    st.ammo = g->clip_size; /* never stop to reload */
                    flat = st;
                    in.roll_cut = 1.0f;
                    pg_step(&flat, &in, &out2);
                    in.roll_cut = 0.0f;
                    pg_step(&st, &in, &out);
                    peak = fmaxf(peak, fabsf(out.cam_roll_deg));
                    CHECK(fabsf(out2.cam_roll_deg) == 0.0f && memcmp(&flat, &st, sizeof(st)) == 0 && memcmp(out.shots, out2.shots, sizeof(out.shots)) == 0 &&
                          memcmp(out.cam_delta_deg, out2.cam_delta_deg, sizeof(out.cam_delta_deg)) == 0, "%s: turning the roll off changes nothing else", g->name);
                }
                sum[air] += peak / (24.0f * 5.0f);
                most = fmaxf(most, peak);
            }
            mean[i][aim] = sum[0];
            CHECK(most <= 2.6f * one + 0.4f, "%s aim %d rolls %.2f, one kick is %.2f", g->name, aim, most, one);
            CHECK(NEAR(sum[0], sum[1], 0.1f + 0.1f * sum[0]), "%s aim %d rolls %.2f standing, %.2f in the air", g->name, aim, sum[0], sum[1]);
        }
        printf("  %-14s mean peak camera roll in 1.5 s of fire: aimed %.2f deg, hip %.2f\n", g->name, mean[i][1], mean[i][0]);
    }
    CHECK(NEAR(mean[PG_R201][1], 0.99f, 0.12f) && mean[PG_FLATLINE][1] < 0.12f && mean[PG_CAR][1] == 0.0f, "R-201 %.2f, Flatline %.2f, CAR %.2f",
          mean[PG_R201][1], mean[PG_FLATLINE][1], mean[PG_CAR][1]);
}

static void test_frame_rate(void) {
    /* The same pull at any frame rate: same shots, same directions, same view */
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        for (int aim = 0; aim < 2; ++aim) {
            run_log ref = {0};
            for (int f = FPS_COUNT - 1; f >= 0; --f) {
                pg_state st;
                run_log log;
                pg_input in = {0};
                in.aim_held = aim;
                pg_init(&st, i, 99);
                run(&st, in, 0.5f, kFps[f], g->fire_mode == PG_FIRE_AUTO, g->fire_mode == PG_FIRE_AUTO ? 0.0f : 0.5f, &log);
                if (f == FPS_COUNT - 1) { ref = log; continue; }
                CHECK(log.n == ref.n, "%s %d shots at %.0f fps, %d at 500", g->name, log.n, kFps[f], ref.n);
                for (int s = 0; s < log.n && s < ref.n; ++s) {
                    CHECK(NEAR(log.t[s], ref.t[s], 5e-4f), "%s shot %d time", g->name, s);
                    CHECK(NEAR(log.shot_dir[s][0], ref.shot_dir[s][0], 0.03f) && NEAR(log.shot_dir[s][1], ref.shot_dir[s][1], 0.03f),
                          "%s aim %d shot %d dir (%.3f %.3f) vs (%.3f %.3f) at %.0f fps", g->name, aim, s, log.shot_dir[s][0],
                          log.shot_dir[s][1], ref.shot_dir[s][0], ref.shot_dir[s][1], kFps[f]);
                }
                CHECK(NEAR(log.cam[0], ref.cam[0], 0.03f) && NEAR(log.cam[1], ref.cam[1], 0.03f), "%s view at %.0f fps", g->name, kFps[f]);
            }
        }
    }
}

int main(void) {
    test_data();
    test_cadence();
    test_burst();
    test_volley();
    test_falloff();
    test_reload();
    test_handling();
    test_spread();
    test_kick();
    test_spring();
    test_drift();
    test_recoil();
    test_roll();
    test_frame_rate();
    printf("pilot_guns: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
