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

static void test_data(void) {
    CHECK(pg_gun_get(-1) == pg_gun_get(0) && pg_gun_get(999) == pg_gun_get(0), "bad ids are clamped");
    CHECK(pg_gun_from_key("nope") == -1 && pg_gun_from_key(NULL) == -1, "unknown keys");
    int per_class[PG_CLASS_COUNT] = {0};
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        per_class[g->gun_class]++;
        CHECK(pg_gun_from_key(g->key) == i, "%s key round trip", g->name);
        CHECK(g->damage_near >= g->damage_far && g->near_u < g->far_u, "%s falloff order", g->name);
        CHECK(g->reload_late_sec[0] < g->reload_sec && g->reload_empty_late_sec[1] < g->reload_empty_late_sec[0] &&
              g->reload_sec <= g->reload_empty_sec, "%s reload order", g->name);
        CHECK(g->clip_size % g->ammo_min_to_fire == 0 && (g->burst_count == 1 || g->clip_size % g->burst_count == 0), "%s magazine", g->name);
        for (int a = 0; a < 3; ++a) CHECK(g->spring_hip[a].constant > 0 && g->spring_ads[a].damping > 0, "%s springs", g->name);
    }
    CHECK(per_class[0] == 4 && per_class[1] == 3 && per_class[2] == 4, "class sizes");
    CHECK(NEAR(pg_zoom_magnification(pg_gun_get(PG_RE45)), 1.0f, 1e-4f), "RE-45 does not zoom");
    CHECK(NEAR(pg_zoom_magnification(pg_gun_get(PG_CAR)), 1.690f, 0.002f), "45 deg against 70 deg");
}

static void test_cadence(void) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        if (g->fire_mode == PG_FIRE_BURST) continue;
        for (int f = 0; f < FPS_COUNT; ++f) {
            pg_state st;
            run_log log;
            pg_init(&st, i, 7);
            pg_input in = {0};
            const float sec = (float)(g->clip_size - 1) / g->fire_rate_per_sec + 0.02f;
            if (g->fire_mode == PG_FIRE_AUTO) run(&st, in, sec, kFps[f], 1, 0.0f, &log);
            else run(&st, in, sec + 0.4f, kFps[f], 0, 60.0f, &log); /* clicking faster than the gun */
            CHECK(log.n >= g->clip_size - 1, "%s fired %d at %.0f fps", g->name, log.n, kFps[f]);
            CHECK(NEAR(log.t[0], 0.0f, 1e-6f), "%s first shot is immediate", g->name);
            /* Semi pulls wait in the press buffer, so only a slow frame can add a gap */
            const float slack = g->fire_mode == PG_FIRE_AUTO ? 2e-4f : 1.0f / kFps[f] + 0.002f;
            for (int s = 1; s < log.n; ++s) {
                const float gap = log.t[s] - log.t[s - 1];
                CHECK(gap >= 1.0f / g->fire_rate_per_sec - 2e-4f && gap <= 1.0f / g->fire_rate_per_sec + slack,
                      "%s gap %d = %.4f at %.0f fps", g->name, s, gap, kFps[f]);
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

static void test_reload(void) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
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
            st.ammo = g->ammo_min_to_fire;
            in.reload_pressed = 1;
            run(&st, in, 4.0f, kFps[f], 0, 0.0f, &log);
            CHECK(NEAR(log.reload_done, g->reload_sec, frame + 1e-3f) && st.ammo == g->clip_size, "%s tactical %.3f", g->name, log.reload_done);
            pg_init(&st, i, 5);
            st.ammo = 0;
            in.reload_pressed = 0;
            run(&st, in, 4.0f, kFps[f], 0, 0.0f, &log);
            CHECK(NEAR(log.reload_done, g->reload_empty_sec, frame + 1e-3f) && st.ammo == g->clip_size, "%s empty %.3f", g->name, log.reload_done);
        }
        /* Cancelled after the first checkpoint, it carries on from there */
        pg_state st;
        run_log log;
        pg_input in = {0};
        pg_init(&st, i, 5);
        st.ammo = 0;
        run(&st, in, g->reload_empty_sec - g->reload_empty_late_sec[0] + 0.02f, 240.0f, 0, 0.0f, &log);
        const float away = pg_holster(&st);
        CHECK(NEAR(away, g->holster_sec, 1e-6f) && st.ammo == 0, "%s holster", g->name);
        pg_deploy(&st, 0.0f);
        run(&st, in, 5.0f, 240.0f, 0, 0.0f, &log);
        CHECK(NEAR(log.reload_done, g->deploy_sec + g->reload_empty_late_sec[0], 0.02f), "%s resumed reload took %.3f", g->name, log.reload_done);
        CHECK(st.reload_stage == 0 && st.ammo == g->clip_size, "%s stage cleared", g->name);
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
    /* Aimed shots have no cone, on any gun */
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
            for (int s = 0; s < out.shot_count; ++s) CHECK(out.shots[s].spread_deg <= 1e-4f, "%s aimed cone %.3f", pg_gun_get(i)->name, out.shots[s].spread_deg);
        }
    }
    /* Resting cones per stance */
    const struct { float speed; int crouch, air, wall; float want; } hemlok[] = {
        {0.0f, 0, 0, 0, 5.5f}, {4.4069f, 0, 0, 0, 8.0f}, {0.0f, 1, 0, 0, 4.5f}, {0.0f, 0, 1, 0, 11.0f}, {9.0f, 0, 1, 1, 11.0f}};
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
    /* Bullets stay inside the cone and fill it evenly: half of them inside r = 0.707 */
    int inside = 0, n = 0;
    for (uint32_t seed = 1; seed <= 4000; ++seed) {
        pg_init(&st, PG_HEMLOK, seed);
        in.dt_sec = 0.004f;
        in.fire_pressed = 1;
        pg_step(&st, &in, &out);
        const float r = hypotf(out.shots[0].offset_deg[0], out.shots[0].offset_deg[1]) / 2.75f;
        CHECK(out.shot_count == 1 && r <= 1.0001f, "inside the cone");
        inside += r < 0.70711f;
        n++;
    }
    CHECK(fabsf((float)inside / (float)n - 0.5f) < 0.03f, "even cone %.3f", (float)inside / (float)n);
}

static void test_recoil(void) {
    pg_input in = {0};
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        double up = 0.0, side = 0.0, permanent = 0.0;
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            pg_state st;
            run_log log, rest;
            pg_init(&st, i, seed);
            in.aim_held = 1;
            run(&st, in, 0.4f, 60.0f, 0, 0.0f, &log);
            if (g->fire_mode == PG_FIRE_AUTO) run(&st, in, 0.5f, 60.0f, 1, 0.0f, &log);
            else run(&st, in, 0.5f, 60.0f, 0, 60.0f, &log);
            up += log.peak_up;
            side += log.side;
            run(&st, in, 3.0f, 60.0f, 0, 0.0f, &rest);
            /* After a rest every spring is home: what is left is only the permanent part */
            for (int a = 0; a < 3; ++a) CHECK(fabsf(st.cam_deg[a]) < 0.01f && fabsf(st.gun_deg[a]) < 0.01f, "%s spring %d home", g->name, a);
            permanent += log.end_up + rest.end_up;
            if (g->perm_pitch_deg == 0.0f && g->perm_pitch_random_deg == 0.0f)
                CHECK(fabsf(log.end_up + rest.end_up) < 0.02f, "%s view comes back (%.3f)", g->name, log.end_up + rest.end_up);
        }
        CHECK(up / 200.0 + side / 200.0 > 0.1 && up / 200.0 < 20.0, "%s kicks (up %.3f, side %.3f)", g->name, up / 200.0, side / 200.0);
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
    CHECK(gun > 0.2f, "Flatline gun swing at the hip %.2f", gun);
}

/* Sustained fire must not shake the screen: the camera's roll stays small, whatever the gun, stance or frame rate */
static void test_roll(void) {
    static const float fps[] = {30.0f, 60.0f, 90.0f, 144.0f, 240.0f};
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun *g = pg_gun_get(i);
        float most[2][2] = {{0.0f}}; /* [aimed][in the air] */
        for (int f = 0; f < (int)(sizeof(fps) / sizeof(fps[0])); ++f) {
            for (int way = 0; way < 16; ++way) { /* aimed, in the air, running, crouched */
                for (uint32_t seed = 1; seed <= 8; ++seed) {
                    pg_state st;
                    pg_output out;
                    pg_input in = {0};
                    pg_init(&st, i, seed);
                    in.dt_sec = 1.0f / fps[f];
                    in.aim_held = way & 1;
                    in.airborne = (way >> 1) & 1;
                    in.speed_mps = (way & 4) ? 5.0f : 0.0f;
                    in.crouched = (way >> 3) & 1;
                    float fired = 0.0f;
                    for (int k = 0; k < (int)(3.0f * fps[f]); ++k) {
                        in.fire_held = (float)k > 0.4f * fps[f];
                        in.fire_pressed = in.fire_held && g->fire_mode != PG_FIRE_AUTO && k % 2 == 0;
                        st.ammo = g->clip_size; /* never stop to reload */
                        pg_step(&st, &in, &out);
                        fired += (float)out.shot_count;
                        float *m = &most[in.aim_held][in.airborne];
                        *m = fmaxf(*m, fabsf(out.cam_roll_deg));
                    }
                    CHECK(fired >= 5.0f, "%s keeps firing", g->name);
                }
            }
        }
        /* Hip fire may lean further on the SMGs: their hip spring returns without swinging */
        CHECK(most[1][0] < 0.20f && most[1][1] < 0.35f, "%s aimed rolls the camera %.2f, in the air %.2f", g->name, most[1][0], most[1][1]);
        CHECK(most[0][0] < 0.35f && most[0][1] < 0.35f, "%s at the hip rolls the camera %.2f, in the air %.2f", g->name, most[0][0], most[0][1]);
        printf("  %-14s most camera roll in 3 s of fire: aimed %.2f deg, in the air %.2f; hip %.2f, in the air %.2f\n",
               g->name, most[1][0], most[1][1], most[0][0], most[0][1]);
    }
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
    test_falloff();
    test_reload();
    test_handling();
    test_spread();
    test_recoil();
    test_roll();
    test_frame_rate();
    printf("pilot_guns: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
