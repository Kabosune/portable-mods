#include "projectile.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabs((double)(a) - (double)(b)) <= (double)(eps))

#define IN 0.0254f
static const float kFps[] = {24.0f, 30.0f, 60.0f, 120.0f, 240.0f, 1000.0f};
#define FPS_COUNT ((int)(sizeof(kFps) / sizeof(kFps[0])))

/* A slab across the path (+y), the size it was hit with, and the gaps between pieces */
typedef struct wall { float y, thick, last[3], radius; int pieces, gaps; } wall;

static int sweep_wall(void *user, const prj_sweep *s, float *at) {
    wall *w = (wall *)user;
    if (w->pieces++ > 0) for (int i = 0; i < 3; ++i) w->gaps += s->from[i] != w->last[i];
    memcpy(w->last, s->to, sizeof(w->last));
    if (s->from[1] > w->y + w->thick || s->to[1] < w->y) return 0;
    *at = s->length * (w->y - s->from[1]) / (s->to[1] - s->from[1]);
    w->radius = s->radius;
    return 1;
}

/* Speed and downward acceleration in units per second, and the study's time and drop at 50 m */
static const struct { const char *name; float speed, fall, sec, drop_m; } kFlights[] = {
    {"3000 u/s", 3000.0f, 67.5f, 0.66f, 0.37f}, {"12000 u/s", 12000.0f, 187.5f, 0.16f, 0.06f},
    {"10000 u/s", 10000.0f, 187.5f, 0.20f, 0.09f}, {"10000 u/s, flat", 10000.0f, 67.5f, 0.20f, 0.03f}, {"3500 u/s", 3500.0f, 75.0f, 0.56f, 0.30f}};

static prj_desc bolt(float speed_u, float fall_u) {
    prj_desc d;
    memset(&d, 0, sizeof(d));
    d.speed = speed_u * IN;
    d.accel[2] = -fall_u * IN;
    return d;
}

static void test_flight_table(void) {
    const float from[3] = {1.0f, 0.0f, 2.0f}, dir[3] = {0.0f, 3.0f, 0.0f};
    for (int k = 0; k < (int)(sizeof(kFlights) / sizeof(kFlights[0])); ++k)
        for (int f = 0; f < FPS_COUNT; ++f) {
            const prj_desc d = bolt(kFlights[k].speed, kFlights[k].fall);
            wall w = {.y = 50.0f, .thick = 0.01f};
            prj_state st;
            CHECK(prj_launch(&d, from, dir, NULL, &st), "launch");
            int ev = 0;
            for (int n = 0; n < 5000 && !ev; ++n) ev = prj_step(&d, &st, 1.0f / kFps[f], sweep_wall, &w);
            CHECK(ev == PRJ_EV_HIT && !st.flying && NEAR(st.pos[1], 50.0f, 1e-3f) && st.pos[0] == 1.0f, "%s stops at the wall: %.3f", kFlights[k].name, st.pos[1]);
            CHECK(NEAR(st.age_sec, kFlights[k].sec, 0.006f) && NEAR(2.0f - st.pos[2], kFlights[k].drop_m, 0.006f),
                  "%s at %.0f fps: %.3f s, %.3f m", kFlights[k].name, kFps[f], st.age_sec, 2.0f - st.pos[2]);
            const float t = 50.0f / d.speed;
            CHECK(NEAR(st.age_sec, t, 1e-4f) && NEAR(2.0f - st.pos[2], 0.5f * -d.accel[2] * t * t, 1.5e-3f), "%s exact at %.0f fps", kFlights[k].name, kFps[f]);
            CHECK(w.gaps == 0 && NEAR(st.travelled, 50.0f, 0.01f), "%s: %d gaps, path %.3f", kFlights[k].name, w.gaps, st.travelled);
        }
}

/* Paper-thin walls at many distances, one long frame: always hit */
static void test_no_tunnelling(void) {
    const float zero[3] = {0.0f, 0.0f, 0.0f}, dir[3] = {0.0f, 1.0f, 0.0f};
    for (int f = 0; f < FPS_COUNT; ++f)
        for (float y = 0.05f; y < 60.0f; y += 0.37f) {
            const prj_desc d = bolt(12100.0f, 187.5f);
            wall w = {.y = y, .thick = 0.0f};
            prj_state st;
            prj_launch(&d, zero, dir, NULL, &st);
            int ev = 0;
            for (int n = 0; n < 1000 && !ev; ++n) ev = prj_step(&d, &st, 1.0f / kFps[f], sweep_wall, &w);
            CHECK(ev == PRJ_EV_HIT && NEAR(st.pos[1], y, 2e-3f), "wall at %.2f m, %.0f fps: %.3f", y, kFps[f], st.pos[1]);
        }
}

static void test_size(void) {
    prj_desc d = bolt(3000.0f, 0.0f);
    const float size[4] = {0.5f, 5.0f, 7.0f, 10.0f}, grow[3] = {0.055f, 0.1f, 0.18f};
    memcpy(d.size, size, sizeof(size));
    memcpy(d.grow_sec, grow, sizeof(grow));
    CHECK(prj_size(&d, 0.0f) == 0.5f && prj_size(&d, 0.054f) == 0.5f && prj_size(&d, 0.056f) == 5.0f && prj_size(&d, 0.099f) == 5.0f, "steps");
    CHECK(NEAR(prj_size(&d, 0.1f), 7.0f, 1e-4f) && NEAR(prj_size(&d, 0.14f), 8.5f, 1e-4f) && prj_size(&d, 0.18f) == 10.0f && prj_size(&d, 9.0f) == 10.0f, "ramp");
    /* The sweep uses the size of its own time at any frame rate, not that of the frame's start */
    const float zero[3] = {0.0f, 0.0f, 0.0f}, dir[3] = {0.0f, 1.0f, 0.0f};
    const struct { float at_sec, radius; } want[] = {{0.05f, 0.25f}, {0.06f, 2.5f}, {0.25f, 5.0f}};
    for (int f = 0; f < FPS_COUNT; ++f)
        for (int k = 0; k < 3; ++k) {
            wall w = {.y = want[k].at_sec * d.speed};
            prj_state st;
            prj_launch(&d, zero, dir, NULL, &st);
            while (st.flying) prj_step(&d, &st, 1.0f / kFps[f], sweep_wall, &w);
            CHECK(NEAR(w.radius, want[k].radius, 1e-4f), "radius after %.2f s at %.0f fps: %.3f", want[k].at_sec, kFps[f], w.radius);
        }
    d.grow_sec[2] = d.grow_sec[1]; /* no ramp */
    CHECK(prj_size(&d, 0.099f) == 5.0f && prj_size(&d, 0.1f) == 10.0f, "two equal times");
    d.grow_sec[0] = 0.0f;
    CHECK(prj_size(&d, 5.0f) == 0.5f, "a time of 0 turns the growth off");
}

static void test_life(void) {
    const float zero[3] = {0.0f, 0.0f, 0.0f}, dir[3] = {1.0f, 0.0f, 0.0f};
    for (int f = 0; f < FPS_COUNT; ++f) {
        prj_desc d = bolt(3000.0f, 67.5f);
        d.life_sec = 0.6543f;
        prj_state st;
        prj_launch(&d, zero, dir, NULL, &st);
        int ev = 0, steps = 0;
        for (; steps < 2000 && !ev; ++steps) ev = prj_step(&d, &st, 1.0f / kFps[f], NULL, NULL);
        CHECK(ev == PRJ_EV_EXPIRED && !st.flying && NEAR(st.age_sec, 0.6543f, 1e-4f) && NEAR(st.pos[0], 0.6543f * d.speed, 0.01f), "gone after %.4f s", st.age_sec);
        CHECK(prj_step(&d, &st, 0.1f, NULL, NULL) == 0 && NEAR(st.age_sec, 0.6543f, 1e-4f), "and stays gone");
    }
}

static void test_launch(void) {
    const float from[3] = {1.0f, 2.0f, 3.0f}, dir[3] = {0.0f, 0.0f, 0.5f}, owner[3] = {4.0f, -2.0f, 1.0f}, bad[3] = {NAN, 0.0f, 0.0f}, zero[3] = {0.0f, 0.0f, 0.0f};
    prj_desc d = bolt(1000.0f, 0.0f);
    prj_state st;
    CHECK(prj_launch(&d, from, dir, owner, &st) && st.vel[0] == 0.0f && NEAR(st.vel[2], 25.4f, 1e-4f), "nothing inherited by default");
    d.inherit = 0.5f;
    CHECK(prj_launch(&d, from, dir, owner, &st) && st.vel[0] == 2.0f && st.vel[1] == -1.0f && NEAR(st.vel[2], 25.9f, 1e-4f), "half inherited");
    d.max_speed = 10.0f;
    prj_launch(&d, from, dir, owner, &st);
    CHECK(NEAR(sqrtf(st.vel[0] * st.vel[0] + st.vel[1] * st.vel[1] + st.vel[2] * st.vel[2]), 10.0f, 1e-3f), "speed limit");
    CHECK(!prj_launch(&d, from, zero, NULL, &st) && !st.flying && !prj_launch(&d, from, bad, NULL, &st) && !prj_launch(&d, bad, dir, NULL, &st), "refused");
    prj_launch(&d, from, dir, bad, &st);
    CHECK(st.flying && isfinite(st.vel[0]), "a broken owner velocity is left out");
    const prj_state before = st;
    const float dts[] = {0.0f, -1.0f, NAN, INFINITY};
    for (int i = 0; i < 4; ++i) CHECK(prj_step(&d, &st, dts[i], NULL, NULL) == 0 && memcmp(&before, &st, sizeof(st)) == 0, "bad dt %d", i);
}

int main(void) {
    test_flight_table();
    test_no_tunnelling();
    test_size();
    test_life();
    test_launch();
    printf("projectile: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
