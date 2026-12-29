#include "thrown.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabs((double)(a) - (double)(b)) <= (double)(eps))
#define FPS_COUNT 5
static const float kFps[FPS_COUNT] = {30.0f, 60.0f, 120.0f, 144.0f, 240.0f};
static const float kUp[3] = {0, 0, 1};
static const prj_bounce kGame = {0.5f, 0.3f, 0.5f, 0.2f, 0.2f, 0.1f, 200, 20, 0.05f};
static float len(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

/* Endless planes, paper thin, hit from the side their normal points to */
typedef struct plane { float n[3], at; int action; } plane;
typedef struct room { plane p[8]; int count, touched; } room;
static int touch(void *user, const prj_sweep *s, prj_touch *out) {
    room *r = (room *)user;
    int hit = 0;
    out->at = s->length;
    for (int i = 0; i < r->count; ++i) {
        const plane *p = &r->p[i];
        float a = -p->at - s->radius, v = 0;
        for (int k = 0; k < 3; ++k) a += p->n[k] * s->from[k], v += p->n[k] * s->dir[k];
        if (v >= 0 || a < -1.0f) continue; /* moving away, or already behind it */
        const float t = fmaxf(0, a / -v);
        if (t > out->at) continue;
        out->at = t;
        memcpy(out->normal, p->n, sizeof(out->normal));
        out->action = p->action;
        out->id = i;
        hit = 1;
    }
    r->touched += hit;
    return hit;
}
static prj_desc grenade(float speed, float fall) {
    prj_desc d;
    memset(&d, 0, sizeof(d));
    d.speed = speed;
    d.accel[2] = -fall;
    return d;
}

static void test_wall(void) {
    /* The study: a frag thrown straight at a wall comes back with 15% of its speed */
    const prj_desc d = grenade(1100, 0);
    room r = {{{{0, -1, 0}, -500, PRJ_BOUNCES}}, 1, 0};
    const float zero[3] = {0}, dir[3] = {0, 1, 0}, skim[3] = {0.9995f, 0.0316f, 0};
    for (int f = 0; f < FPS_COUNT; ++f) {
        prj_thrown t;
        prj_throw(&d, zero, dir, NULL, -1, 1, &t);
        int ev = 0;
        for (int n = 0; n < 300 && !ev; ++n) ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
        CHECK(ev == PRJ_TEV_BOUNCE && NEAR(t.st.vel[1], -165, 0.5f) && NEAR(t.hit_speed, 1100, 0.5f), "head on: %.1f", t.st.vel[1]);
        prj_throw(&d, zero, skim, NULL, -1, 1, &t);
        for (ev = 0; !ev;) ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
        CHECK(NEAR(len(t.st.vel), 1100 * (0.5f - 0.2f * 0.0316f), 3), "skimming keeps half: %.0f", len(t.st.vel));
    }
}

/* A level throw from eye height onto the floor: same places, same times, comes to rest */
static void test_floor(void) {
    prj_desc d = grenade(1100, 750);
    room r = {{{{0, 0, 1}, 0, PRJ_BOUNCES}}, 1, 0};
    const float eye[3] = {0, 0, 60}, dir[3] = {0, 1, 0};
    float aim[3], rest_y = 0, rest_sec = 0;
    prj_lift(dir, kUp, 8, aim);
    for (int f = 0; f < FPS_COUNT; ++f) {
        prj_thrown t;
        prj_throw(&d, eye, aim, NULL, -1, 42, &t);
        int bounces = 0, rested = 0;
        float lowest = 1e9f, at = 0, first = 0;
        for (int n = 0; n < (int)(9 * kFps[f]) && !rested; ++n) {
            const int ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
            if (ev & PRJ_TEV_BOUNCE && !bounces++) first = t.last.at >= 0 ? t.st.age_sec : 0;
            rested = ev & PRJ_TEV_REST;
            lowest = fminf(lowest, t.st.pos[2]);
            at = t.st.age_sec;
        }
        /* 1100 u/s, 8 degrees up, from 60: lands after (v + sqrt(v^2 + 2 g h)) / g */
        const float vz = 1100 * sinf(8 * 3.14159265f / 180), land = (vz + sqrtf(vz * vz + 2 * 750 * 60)) / 750;
        CHECK(NEAR(first, land, 1.01f / kFps[f] + 1e-3f), "lands after %.3f s, not %.3f", land, first);
        CHECK(rested && t.mode == PRJ_RESTING && len(t.st.vel) == 0 && lowest > -0.01f && t.st.pos[2] < 0.3f, "%.0f fps: mode %d, height %.2f, lowest %.3f", kFps[f], t.mode, t.st.pos[2], lowest);
        if (f == 0) rest_y = t.st.pos[1], rest_sec = at;
        CHECK(NEAR(t.st.pos[1], rest_y, 0.02f * rest_y) && NEAR(at, rest_sec, 0.12f), "%.0f fps: rests at %.1f after %.2f s, at 30 fps %.1f after %.2f", kFps[f], t.st.pos[1], at, rest_y, rest_sec);
        CHECK(bounces >= 2 && bounces < 20, "%d contacts", bounces);
    }
}

static void test_slope_and_edge(void) {
    /* It does not come to rest on a slope, and falls off an edge */
    const prj_desc d = grenade(50, 750);
    const float s = sinf(0.5f), c = cosf(0.5f);
    room slope = {{{{s, 0, c}, 0, PRJ_BOUNCES}}, 1, 0};
    const float from[3] = {0, 0, 5}, dir[3] = {0, 1, 0};
    float x0 = 0;
    for (int f = 0; f < FPS_COUNT; ++f) {
        prj_thrown t;
        prj_throw(&d, from, dir, NULL, -1, 3, &t);
        int rested = 0;
        for (int n = 0; n < (int)(3 * kFps[f]); ++n) rested |= prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &slope) & PRJ_TEV_REST;
        if (f == 0) x0 = t.st.pos[0];
        CHECK(!rested && t.st.pos[0] > 100 && NEAR(t.st.pos[0], x0, 0.04f * x0), "%.0f fps: rolled %.0f, at 30 fps %.0f", kFps[f], t.st.pos[0], x0);
        CHECK(fabsf(s * t.st.pos[0] + c * t.st.pos[2]) < 1, "stays on it");
        room none = {{{{0, 0, 1}, -1e6f, 0}}, 1, 0};
        const float z = t.st.pos[2];
        for (int n = 0; n < 10; ++n) prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &none);
        CHECK(t.mode == PRJ_FLYING && t.st.pos[2] < z - 0.5f, "no ground: it falls");
    }
}

static void test_fuse(void) {
    const prj_desc d = grenade(1100, 750);
    const float zero[3] = {0, 0, 60}, dir[3] = {0, 1, 0};
    for (int f = 0; f < FPS_COUNT; ++f)
        for (int cook = 0; cook < 3; ++cook) {
            room r = {{{{0, 0, 1}, 0, PRJ_BOUNCES}, {{0, -1, 0}, -700, PRJ_BOUNCES}}, 2, 0};
            const float fuse = 3.25f - 1.1f * (float)cook;
            prj_thrown t;
            prj_throw(&d, zero, dir, NULL, fuse, 9, &t);
            int ev = 0;
            for (int n = 0; n < 2000 && !(ev & PRJ_TEV_FUSE); ++n) ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
            CHECK(t.mode == PRJ_GONE && NEAR(t.st.age_sec, fuse, 1e-3f), "%.0f fps: goes off after %.3f s, not %.3f", kFps[f], fuse, t.st.age_sec);
            CHECK(prj_thrown_step(&d, &kGame, &t, 0.1f, NULL, touch, &r) == 0, "and only once");
        }
    prj_thrown t;
    prj_throw(&d, zero, dir, NULL, 0.001f, 1, &t);
    CHECK(prj_thrown_step(&d, &kGame, &t, 0.25f, NULL, NULL, NULL) == PRJ_TEV_FUSE && len(t.st.pos) < 62, "cooked to the end: in the hand");
}

static void test_stick(void) {
    const prj_desc d = grenade(2500, 750);
    const float zero[3] = {0, 0, 60}, dir[3] = {0, 1, 0};
    for (int f = 0; f < FPS_COUNT; ++f) {
        room r = {{{{0, -1, 0}, -400, PRJ_STICKS}}, 1, 0};
        prj_thrown t;
        prj_throw(&d, zero, dir, NULL, -1, 5, &t);
        t.stick_fuse_sec = 0.5f;
        float sum = 0, stuck_at = -1;
        int ev = 0;
        for (int n = 0; n < 2000 && !(ev & PRJ_TEV_FUSE); ++n) {
            ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
            sum += 1 / kFps[f];
            if (ev & PRJ_TEV_STUCK) stuck_at = sum;
        }
        CHECK(stuck_at > 0 && NEAR(t.st.age_sec, 400.0f / 2500 + 0.5f, 2e-3f) && NEAR(t.st.pos[1], 400, 0.1f), "%.0f fps: %.4f s, at %.2f", kFps[f], t.st.age_sec, t.st.pos[1]);
        prj_throw(&d, zero, dir, NULL, -1, 5, &t);
        t.stick_fuse_sec = 0;
        for (ev = 0; !ev;) ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
        CHECK(ev == (PRJ_TEV_STUCK | PRJ_TEV_FUSE), "0 goes off on contact");
        prj_throw(&d, zero, dir, NULL, -1, 5, &t);
        for (int n = 0; n < 200; ++n) prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
        CHECK(t.mode == PRJ_STUCK && t.st.vel[2] == 0, "without one it stays");
        const float z = t.st.pos[2];
        prj_let_go(&t);
        prj_thrown_step(&d, &kGame, &t, 0.1f, NULL, NULL, NULL);
        CHECK(t.st.pos[2] < z, "until it is let go");
        r.p[0].action = PRJ_BURSTS;
        prj_throw(&d, zero, dir, NULL, 5, 5, &t);
        for (ev = 0; !ev;) ev = prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
        CHECK(ev == PRJ_TEV_BURST && t.mode == PRJ_GONE && t.last.id == 0, "bursts on touch");
    }
}

/* Paper-thin box, all speeds and directions, at every frame rate: nothing gets out */
static void test_no_tunnelling(void) {
    const plane box[6] = {{{1, 0, 0}, -200, 0}, {{-1, 0, 0}, -200, 0}, {{0, 1, 0}, -200, 0}, {{0, -1, 0}, -200, 0}, {{0, 0, 1}, 0, 0}, {{0, 0, -1}, -150, 0}};
    for (int f = 0; f < FPS_COUNT; ++f)
        for (int k = 0; k < 60; ++k) {
            const prj_desc d = grenade(400.0f + 190.0f * (float)k, k % 2 ? 750.0f : 1500.0f);
            room r;
            memcpy(r.p, box, sizeof(box));
            r.count = 6;
            r.touched = 0;
            const float mid[3] = {0, 0, 60}, dir[3] = {sinf((float)k * 1.3f), cosf((float)k * 1.3f), sinf((float)k * 0.7f)};
            prj_thrown t;
            prj_throw(&d, mid, dir, NULL, -1, (uint32_t)k + 1, &t);
            int out = 0, finite = 1;
            for (int n = 0; n < (int)(5 * kFps[f]); ++n) {
                prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], NULL, touch, &r);
                for (int i = 0; i < 2; ++i) out |= fabsf(t.st.pos[i]) > 200.2f;
                out |= t.st.pos[2] < -0.2f || t.st.pos[2] > 150.2f;
                finite &= isfinite(t.st.pos[0]) != 0;
            }
            CHECK(!out && finite, "throw %d at %.0f fps left the box: %.1f %.1f %.1f", k, kFps[f], t.st.pos[0], t.st.pos[1], t.st.pos[2]);
        }
}

static void test_magnet(void) {
    const prj_desc d = grenade(1200, 0);
    const float zero[3] = {0}, dir[3] = {0, 1, 0};
    const prj_magnet m = {{120, 600, 0}, 400, 1600}, off = {{120, 600, 0}, 400, 0};
    float side0 = 0;
    for (int f = 0; f < FPS_COUNT; ++f) {
        prj_thrown t;
        prj_throw(&d, zero, dir, NULL, -1, 1, &t);
        for (int n = 0; n < (int)(0.5f * kFps[f]); ++n) prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], &m, NULL, NULL);
        if (f == 0) side0 = t.st.pos[0];
        CHECK(t.st.pos[0] > 15 && NEAR(t.st.pos[0], side0, 1.5f), "%.0f fps: pulled %.2f aside", kFps[f], t.st.pos[0]);
        prj_throw(&d, zero, dir, NULL, -1, 1, &t);
        for (int n = 0; n < 60; ++n) prj_thrown_step(&d, &kGame, &t, 1 / kFps[f], &off, NULL, NULL);
        CHECK(t.st.pos[0] == 0, "no magnet");
    }
}

static void test_aim(void) {
    float out[3];
    const float level[3] = {0, 1, 0}, up[3] = {0, 0, 1}, down[3] = {0, 0.6f, -0.8f}, half[3] = {0, 0.70710678f, 0.70710678f};
    prj_lift(level, kUp, 8, out);
    CHECK(NEAR(asinf(out[2]) * 57.29578f, 8, 1e-3f) && NEAR(len(out), 1, 1e-5f), "level: 8 degrees up");
    prj_lift(down, kUp, 8, out);
    CHECK(NEAR(asinf(out[2]) * 57.29578f, -53.1301f + 8, 1e-3f), "down: all of it");
    prj_lift(half, kUp, 8, out);
    CHECK(NEAR(asinf(out[2]) * 57.29578f, 49, 1e-3f), "half way up: half of it");
    prj_lift(up, kUp, 8, out);
    CHECK(out[2] == 1, "straight up: none");
    const float v[3] = {200, 300, -500}, back[3] = {0, -300, 0};
    prj_forward_speed(v, level, kUp, out);
    CHECK(out[0] == 0 && NEAR(out[1], 300, 1e-3f) && out[2] == 0, "forward only, no strafing or falling");
    prj_forward_speed(v, half, kUp, out);
    CHECK(NEAR(len(out), 300, 1e-2f) && NEAR(out[2], 212.13f, 0.01f), "along the whole aim direction");
    prj_forward_speed(back, level, kUp, out);
    CHECK(len(out) == 0, "never less than 0");
    prj_thrown t;
    const prj_desc d = grenade(1100, 750);
    const float bad[3] = {NAN, 0, 0};
    CHECK(!prj_throw(&d, bad, level, NULL, 1, 1, &t) && prj_thrown_step(&d, &kGame, &t, 0.1f, NULL, NULL, NULL) == 0, "refused");
    prj_throw(&d, level, level, NULL, 1, 1, &t);
    const prj_thrown before = t;
    CHECK(prj_thrown_step(&d, &kGame, &t, NAN, NULL, NULL, NULL) == 0 && prj_thrown_step(&d, &kGame, &t, 0, NULL, NULL, NULL) == 0 && memcmp(&before, &t, sizeof(t)) == 0, "bad dt");
}

int main(void) {
    test_wall();
    test_floor();
    test_slope_and_edge();
    test_fuse();
    test_stick();
    test_no_tunnelling();
    test_magnet();
    test_aim();
    printf("thrown: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
