/* Unit tests for aim_assist. Exits non-zero when a check fails. */
#include "aim_assist.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))
#define DEG (3.14159265358979f / 180.0f)

static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
static asst_cfg cfg; /* inches: x right, y forward, z up; the eye is at 0 */

/* A small world: a view, a player and up to 4 targets, stepped at any frame rate */
typedef struct {
    asst_state st;
    asst_input in;
    asst_output out;
    asst_target t[4];
    int   n;
    float yaw, pitch, recoil;
    float stick[2];     /* degrees per second */
    float zoom_rate;    /* per second */
    float pushed[2], turned[2]; /* totals of stick_deg and turn_deg */
    int   dev;          /* a pointer that moves at swipe[] degrees per second. 0 = none */
    float swipe[2], swiped[2]; /* and the total of its pointer_deg */
} world;

/* A standing pilot whose center is `yaw` degrees right of straight ahead, level with the eye */
static asst_target pilot(int id, float dist, float yaw, float vx) {
    asst_target t = {.id = id, .visible = 1, .radius = 42.5f, .chest_radius = 11.0f, .head_radius = 13.0f, .velocity = {vx, 0, 0}};
    t.center[0] = t.chest[0] = t.head[0] = dist * sinf(yaw * DEG);
    t.center[1] = t.chest[1] = t.head[1] = dist * cosf(yaw * DEG);
    t.head[2] = 30.0f;
    return t;
}

static world start(void) {
    world w = {0};
    asst_reset(&w.st);
    w.st.device = ASST_STICK;
    w.in = (asst_input){.fovy_deg = 55.0f, .world_up = {0, 0, 1}, .pull_from = 0.2f, .pull_to = 1.0f, .pull_class = ASST_PULL_PRECISE};
    return w;
}

static void frame(world *w, float dt) {
    const float y = w->yaw * DEG, p = (w->pitch + w->recoil) * DEG;
    w->in.dt_sec = dt;
    w->in.forward[0] = sinf(y) * cosf(p); w->in.forward[1] = cosf(y) * cosf(p); w->in.forward[2] = sinf(p);
    w->in.right[0] = cosf(y); w->in.right[1] = -sinf(y); w->in.right[2] = 0.0f;
    w->in.view_pitch_deg = w->pitch;
    w->in.zoom = fminf(1.0f, fmaxf(0.0f, w->in.zoom + w->zoom_rate * dt));
    for (int i = 0; i < 2; ++i) w->in.stick_deg[i] = w->stick[i] * dt;
    for (int i = 0; i < 2 && w->dev; ++i) w->in.pointer[w->dev].deg[i] = w->swipe[i] * dt;
    asst_step(&cfg, &w->st, &w->in, w->t, w->n, &w->out);
    for (int i = 0; i < 2; ++i) w->swiped[i] += w->out.pointer_deg[w->dev][i];
    w->yaw += w->out.pointer_deg[w->dev][0];
    w->pitch += w->out.pointer_deg[w->dev][1];
    for (int i = 0; i < 2; ++i) { w->pushed[i] += w->out.stick_deg[i]; w->turned[i] += w->out.turn_deg[i]; }
    w->yaw += w->out.stick_deg[0] + w->out.turn_deg[0];
    w->pitch += w->out.stick_deg[1] + w->out.turn_deg[1];
    for (int k = 0; k < w->n; ++k)
        for (int i = 0; i < 3; ++i) {
            const float d = (w->t[k].velocity[i] - w->in.velocity[i]) * dt; /* the eye stays at 0 */
            w->t[k].center[i] += d; w->t[k].chest[i] += d; w->t[k].head[i] += d;
        }
}

static void run(world *w, float fps, float sec) {
    const int n = (int)lroundf(sec * fps);
    for (int i = 0; i < n; ++i) frame(w, 1.0f / fps);
}

static void test_untouched(void) {
    for (int k = 0; k < 7; ++k) {
        world w = start();
        w.t[0] = pilot(1, 500.0f, 0.0f, 250.0f);
        w.n = 1;
        w.stick[0] = 60.0f; w.in.look = 0.5f; w.in.move = 1.0f; w.zoom_rate = 4.0f; w.in.aiming = 1;
        asst_defaults(&cfg, 1.0f);
        if (k == 0) w.n = 0;
        if (k == 1) cfg.strength = 0.0f;
        if (k == 2) w.t[0].visible = 0; /* behind a wall */
        if (k == 3) w.in.blocked = 1;
        if (k == 4) w.in.pointer_counts = 50.0f;
        if (k == 5) cfg.strength = NAN;
        if (k == 6) w.t[0].center[0] = NAN;
        run(&w, 60.0f, 1.0f);
        CHECK(NEAR(w.pushed[0], 60.0f, 1e-3f) && w.turned[0] == 0.0f && w.turned[1] == 0.0f && w.out.target == -1, "case %d changed the view: %f %f", k, w.pushed[0], w.turned[0]);
    }
    asst_defaults(&cfg, 1.0f);

    /* No input at all: a standing player's view does not move, whatever the target does */
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0.0f, 250.0f);
    w.n = 1;
    run(&w, 60.0f, 0.2f);
    CHECK(w.yaw == 0.0f && w.pitch == 0.0f, "moved without input: %f %f", w.yaw, w.pitch);
    CHECK(w.out.target == 1, "the target is still seen");

    /* Bad frame times leave the stick as it was */
    const float bad[] = {0.0f, -1.0f, NAN, INFINITY};
    for (int i = 0; i < 4; ++i) {
        w.in.dt_sec = bad[i];
        w.in.stick_deg[0] = 3.0f;
        CHECK(asst_step(&cfg, &w.st, &w.in, w.t, 1, &w.out) == 0 && w.out.stick_deg[0] == 3.0f && w.out.turn_deg[0] == 0.0f, "dt %f", bad[i]);
    }
    memset(w.in.forward, 0, sizeof(w.in.forward));
    w.in.dt_sec = 0.01f;
    asst_step(&cfg, &w.st, &w.in, w.t, 1, &w.out);
    CHECK(w.out.stick_deg[0] == 3.0f && w.out.target == -1, "a view without a direction");
}

/* Where the regions end at 500 units: worked out by hand from the rules */
static asst_region region_at(float yaw, float pitch, float vx, int held) {
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0.0f, vx);
    w.t[0].chest_radius = 0.0f;
    w.n = 1;
    if (held) w.st.id = 1;
    w.yaw = yaw; w.pitch = pitch;
    frame(&w, 1.0f / 1000.0f);
    return w.out.region;
}

static void test_regions(void) {
    CHECK(region_at(2.88f, 0, 0, 0) == ASST_INNER && region_at(2.97f, 0, 0, 0) == ASST_OUTER, "inner region sideways: 2.9 degrees");
    CHECK(region_at(0, 4.8f, 0, 0) == ASST_INNER && region_at(0, -4.8f, 0, 0) == ASST_INNER, "inner region up and down: 4.9 degrees");
    CHECK(region_at(4.8f, 0, 0, 0) == ASST_OUTER && region_at(4.95f, 0, 0, 0) == ASST_NONE, "outer region: 4.9 degrees");
    CHECK(region_at(5.3f, 0, 0, 1) == ASST_OUTER && region_at(5.45f, 0, 0, 1) == ASST_NONE, "outer region of the held target: 5.4 degrees");
    CHECK(region_at(-7.2f, 0, 250.0f, 0) == ASST_OUTER && region_at(-7.4f, 0, 250.0f, 0) == ASST_NONE, "outer region of a fast target: x1.49");

    /* Range: too small from the hip, any size while aiming; too close */
    struct { float dist; int aiming, air, wall, want; } c[] = {
        {1650, 0, 0, 0, 1}, {1675, 0, 0, 0, 0}, {4000, 1, 0, 0, 1}, {99, 0, 0, 0, 1}, {96, 0, 0, 0, 0},
        {160, 0, 1, 0, 1}, {156, 0, 1, 0, 0}, {243, 0, 0, 1, 1}, {239, 0, 0, 1, 0}};
    for (int i = 0; i < (int)(sizeof(c) / sizeof(c[0])); ++i) {
        world w = start();
        w.t[0] = pilot(1, c[i].dist, 0, 0);
        w.n = 1;
        w.in.aiming = c[i].aiming; w.in.airborne = c[i].air; w.in.wallrunning = c[i].wall;
        frame(&w, 0.001f);
        CHECK((w.out.target == 1) == c[i].want, "range case %d", i);
    }

    /* Recoil moves the regions but not the steep-look limit */
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.recoil = 6.5f;
    frame(&w, 0.001f);
    CHECK(w.out.target == -1, "recoil carries the aim off the target");
    w.pitch = -6.5f;
    frame(&w, 0.001f);
    CHECK(w.out.region == ASST_INNER, "and back on");
}

static void test_slowdown(void) {
    for (int f = 0; f < 4; ++f) {
        world w = start();
        w.t[0] = pilot(1, 500.0f, 0, 0);
        w.n = 1;
        w.stick[0] = 10.0f; w.in.look = 0.3f;
        w.yaw = -1.0f;
        run(&w, kFps[f], 0.2f);
        CHECK(NEAR(w.pushed[0], 1.3f, 1e-3f), "x0.65 on the target at %.0f fps: %f", kFps[f], w.pushed[0]);
        w.t[0].visible = 0;
        w.pushed[0] = 0.0f;
        run(&w, kFps[f], 0.1f);
        CHECK(NEAR(w.pushed[0], 0.65f, 0.02f), "stays 0.1 s: %f", w.pushed[0]);
        w.pushed[0] = 0.0f;
        run(&w, kFps[f], 0.1f);
        CHECK(NEAR(w.pushed[0], 0.825f, 0.02f), "gone over the next 0.1 s: %f", w.pushed[0]);
        w.pushed[0] = 0.0f;
        run(&w, kFps[f], 0.1f);
        CHECK(NEAR(w.pushed[0], 1.0f, 0.01f), "then the stick is free: %f", w.pushed[0]);
    }
    cfg.strength = 10.0f;
    world boosted = start();
    boosted.t[0] = pilot(1, 500.0f, 0, 0);
    boosted.n = 1;
    boosted.stick[1] = 10.0f;
    boosted.in.look = 0.3f;
    run(&boosted, 60.0f, 0.1f);
    CHECK(NEAR(boosted.pushed[1], 0.1f, 1e-3f), "10x still allows movement: %f", boosted.pushed[1]);
    /* Half strength is half the slowdown */
    cfg.strength = 0.5f;
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.stick[1] = 10.0f; w.in.look = 0.3f;
    run(&w, 60.0f, 0.1f);
    CHECK(NEAR(w.pushed[1], 0.825f, 1e-3f), "strength 0.5: %f", w.pushed[1]);
    asst_defaults(&cfg, 1.0f);
}

static void test_follow(void) {
    for (int f = 0; f < 4; ++f) {
        world w = start();
        w.t[0] = pilot(1, 500.0f, 0, 250.0f);
        w.n = 1;
        w.in.move = 1.0f;
        run(&w, kFps[f], 0.1f);
        CHECK(NEAR(w.yaw, 0.6f * atan2f(25.0f, 500.0f) / DEG, 0.01f), "60%% of the target's motion at %.0f fps: %f", kFps[f], w.yaw);
    }
    /* A weak device distinguishes 10x from both 1x and an unbounded multiplier. */
    for (int i = 0; i < 3; ++i) {
        cfg.strength = i == 2 ? 20.0f : 10.0f;
        cfg.device_strength[ASST_STICK] = i ? 0.05f : 1.0f;
        world boosted = start();
        boosted.t[0] = pilot(1, 500.0f, 0, 250.0f);
        boosted.n = 1;
        boosted.in.move = 1.0f;
        run(&boosted, 60.0f, 0.1f);
        CHECK(NEAR(boosted.yaw, (i ? 0.3f : 1.0f) * atan2f(25.0f, 500.0f) / DEG, 0.01f), "bounded follow: %f", boosted.yaw);
    }
    asst_defaults(&cfg, 1.0f);
    /* The player's own strafe counts the same way */
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.in.move = 1.0f; w.in.velocity[0] = 250.0f;
    frame(&w, 0.01f);
    CHECK(NEAR(w.yaw, -0.6f * atan2f(2.5f, 500.0f) / DEG, 1e-3f), "own strafe: %f", w.yaw);
    /* A mover's height change turns the view up too; airborne needs no stick */
    w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.t[0].velocity[2] = 100.0f;
    w.n = 1;
    frame(&w, 0.01f);
    CHECK(w.pitch == 0.0f, "standing still without a stick");
    w.in.airborne = 1;
    frame(&w, 0.01f);
    CHECK(NEAR(w.pitch, 0.6f * atan2f(1.0f, 500.0f) / DEG, 1e-3f), "up: %f", w.pitch);

    /* Steep looks: follow fades from 60 to 65 degrees down, all is off beyond, and above 50 up */
    const float pitch[] = {-55.0f, -62.5f, -66.0f, 49.0f, 51.0f}, share[] = {0.6f, 0.3f, 0.0f, 0.6f, 0.0f};
    for (int i = 0; i < 5; ++i) {
        w = start();
        w.t[0] = pilot(1, 500.0f, 0, 0);
        w.t[0].center[1] = 500.0f * cosf(pitch[i] * DEG);
        w.t[0].center[2] = 500.0f * sinf(pitch[i] * DEG);
        w.t[0].velocity[0] = 100.0f;
        w.n = 1;
        w.pitch = pitch[i]; w.in.move = 1.0f;
        frame(&w, 0.001f);
        const float all = atan2f(0.1f, w.t[0].center[1]) / DEG;
        CHECK(NEAR(w.turned[0], share[i] * all, 0.02f * all), "pitch %.1f: %f of %f", pitch[i], w.turned[0], all);
        CHECK((w.out.target == 1) == (share[i] > 0.0f), "pitch %.1f: target", pitch[i]);
    }
}

/* The stick is given back when it tracks along with a target that crosses fast */
static void test_tracking(void) {
    struct { float vx, sx, sy, yaw; int aiming; float want; } c[] = {
        {700.0f, 50, 0, -1, 0, 1.0f},     /* 54 degrees: along, target ahead */
        {500.0f, 50, 0, -1, 0, 0.65f},    /* 45 degrees: under the hip cutoff */
        {500.0f, 50, 0, -1, 1, 1.0f},     /* but over the aimed one */
        {700.0f, -50, 0, -1, 0, 0.65f},   /* against it */
        {700.0f, 50, 0, 1, 0, 0.65f},     /* aim already ahead of the target */
        {700.0f, 50, 50, -1, 0, 0.8975f}, /* 45 degrees off: 0.71 of the way */
    };
    for (int i = 0; i < 6; ++i) {
        world w = start();
        w.t[0] = pilot(1, 500.0f, 0, c[i].vx);
        w.n = 1;
        w.yaw = c[i].yaw; w.stick[0] = c[i].sx; w.stick[1] = c[i].sy; w.in.look = 1.0f; w.in.aiming = c[i].aiming;
        frame(&w, 0.001f);
        CHECK(NEAR(w.out.slow, c[i].want, 2e-3f), "tracking case %d: %f", i, w.out.slow);
    }
    cfg.cutoff_hip_deg = -1.0f;
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 700.0f);
    w.n = 1;
    w.yaw = -1.0f; w.stick[0] = 50.0f; w.in.look = 1.0f;
    frame(&w, 0.001f);
    CHECK(NEAR(w.out.slow, 0.65f, 1e-4f), "a negative cutoff never lets go");
    asst_defaults(&cfg, 1.0f);
}

static world zoom_in(float yaw, float fps, int pull_class) {
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.yaw = yaw;
    w.in.aiming = 1; w.in.pull_class = pull_class;
    w.zoom_rate = 1.0f / 0.2f;
    run(&w, fps, 0.3f);
    return w;
}

static void test_pull(void) {
    for (int f = 0; f < 4; ++f) {
        world w = zoom_in(3.0f, kFps[f], ASST_PULL_PRECISE);
        CHECK(NEAR(w.yaw, 0.75f, 0.01f), "3 degrees become 0.75 at %.0f fps: %f", kFps[f], w.yaw);
        w = zoom_in(3.0f, kFps[f], ASST_PULL_BROAD);
        CHECK(NEAR(w.yaw, 1.5f, 0.01f), "broad: 1.5 at %.0f fps: %f", kFps[f], w.yaw);
    }
    CHECK(NEAR(zoom_in(4.95f, 60, ASST_PULL_PRECISE).yaw, 4.95f / 4.0f, 0.02f), "starts within 5.0 degrees");
    CHECK(zoom_in(5.2f, 60, ASST_PULL_PRECISE).yaw == 5.2f, "not further out");
    CHECK(zoom_in(1.2f, 60, ASST_PULL_PRECISE).yaw == 1.2f, "already on the chest");
    CHECK(zoom_in(3.0f, 60, ASST_PULL_NONE).yaw == 3.0f, "a weapon without it");
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.pitch = 3.2f; /* on the head */
    w.in.aiming = 1; w.zoom_rate = 5.0f;
    run(&w, 60.0f, 0.3f);
    CHECK(w.pitch == 3.2f, "already on the head: %f", w.pitch);

    /* Again only after 0.6 s */
    for (int k = 0; k < 2; ++k) {
        w = zoom_in(3.0f, 60.0f, ASST_PULL_PRECISE);
        w.zoom_rate = -5.0f;
        run(&w, 60.0f, k ? 0.65f : 0.4f);
        w.yaw = 3.0f;
        w.zoom_rate = 5.0f;
        run(&w, 60.0f, 0.3f);
        CHECK(NEAR(w.yaw, k ? 0.75f : 3.0f, 0.01f), "second zoom %d: %f", k, w.yaw);
    }
    cfg.strength = 0.5f;
    CHECK(NEAR(zoom_in(3.0f, 60, ASST_PULL_PRECISE).yaw, 1.5f, 0.01f), "strength 0.5 is half as many halvings");
    cfg.strength = 10.0f;
    w = zoom_in(3.0f, 60, ASST_PULL_PRECISE);
    CHECK(w.yaw >= -0.001f && w.yaw < 0.01f, "10x closes the gap without crossing: %f", w.yaw);
    asst_defaults(&cfg, 1.0f);
}

static void test_choice(void) {
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.t[1] = pilot(2, 400.0f, 1.0f, 0);
    w.t[2] = pilot(3, 300.0f, -7.0f, 0);
    w.n = 3;
    frame(&w, 0.01f);
    CHECK(w.out.target == 2, "the nearest of those in the inner region: %d", w.out.target);
    w.yaw = -4.0f; /* outer of 1 and held 2, inner of 3 */
    frame(&w, 0.01f);
    CHECK(w.out.target == 2, "the held one stays: %d", w.out.target);
    w.t[1].visible = 0;
    frame(&w, 0.01f);
    CHECK(w.out.target == 3 && w.out.region == ASST_INNER, "then inner before outer: %d", w.out.target);
}

static void test_devices(void) {
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    w.n = 1;
    w.in.look = 0.5f;
    frame(&w, 1.0f / 60.0f);
    CHECK(w.out.active && w.out.target == 1, "stick");
    w.in.pointer_counts = 9.0f;
    run(&w, 60.0f, 1.0f);
    CHECK(w.out.active, "a mouse that is only nudged");
    w.in.pointer_counts = 30.0f;
    frame(&w, 1.0f / 60.0f);
    CHECK(!w.out.active, "a clear mouse movement");
    w.in.pointer_counts = 0.0f;
    run(&w, 60.0f, 1.9f);
    CHECK(!w.out.active, "off for 2 s");
    run(&w, 60.0f, 0.2f);
    CHECK(w.out.active, "then back, with the stick in use");
    w.in.look = 0.0f;
    w.in.pointer_counts = 30.0f;
    frame(&w, 1.0f / 60.0f);
    w.in.pointer_counts = 0.0f;
    run(&w, 60.0f, 3.0f);
    CHECK(!w.out.active, "not before the stick is used again");
    w.in.look = 0.5f;
    frame(&w, 1.0f / 60.0f);
    CHECK(w.out.active, "now it is");
    /* The same movement at any frame rate: 540 counts a second is a nudge, 900 is clear */
    for (int f = 0; f < 4; ++f)
        for (int k = 0; k < 2; ++k) {
            w = start();
            w.in.look = 0.5f;
            w.in.pointer_counts = (k ? 900.0f : 540.0f) / kFps[f];
            run(&w, kFps[f], 1.0f);
            CHECK(w.out.active == (k == 0), "%.0f fps, %s", kFps[f], k ? "clear" : "nudge");
        }
}

/* A whole fight, the same at every frame rate: strafing both ways, stick sweep, zoom in and out, a target that hides,
   another that takes over. No frame may turn the view further than the stick and the target's own motion explain. */
static void test_scene(void) {
    float end[4][2];
    for (int f = 0; f < 4; ++f) {
        world w = start();
        w.t[0] = pilot(1, 600.0f, -3.0f, 150.0f);
        w.t[1] = pilot(2, 450.0f, 14.0f, -120.0f);
        w.n = 2;
        w.in.move = 1.0f; w.in.look = 0.4f; w.in.velocity[0] = 60.0f;
        float jump = 0.0f, last = -1.0f, now;
        const float dt = 1.0f / kFps[f];
        const int frames = (int)lroundf(1.6f * kFps[f]);
        for (int i = 0; i < frames; ++i) {
            const float t = (float)i * dt + 1e-4f;
            w.stick[0] = t < 0.8f ? 12.0f : -9.0f;
            w.stick[1] = 1.0f;
            w.zoom_rate = t >= 0.4f && t < 0.6f ? 5.0f : (t >= 1.0f ? -5.0f : 0.0f);
            w.in.aiming = t >= 0.4f && t < 1.0f;
            w.t[0].visible = t < 1.2f;
            const float before = w.yaw;
            frame(&w, dt);
            now = (w.yaw - before) / dt;
            /* the zoom pull is the one part meant to be quick */
            if (last >= -900.0f && w.zoom_rate <= 0.0f && fabsf(now) > jump) jump = fabsf(now);
            last = now;
        }
        end[f][0] = w.yaw; end[f][1] = w.pitch;
        CHECK(jump < 12.0f + 0.6f * 30.0f, "%.0f fps: turned %.1f degrees/s", kFps[f], jump);
        CHECK(NEAR(end[f][0], end[0][0], 0.06f) && NEAR(end[f][1], end[0][1], 0.06f), "%.0f fps ends at %f %f, 30 fps at %f %f", kFps[f],
              end[f][0], end[f][1], end[0][0], end[0][1]);
    }
}

/* Any scale and any axes */
static void test_units(void) {
    world a = zoom_in(3.0f, 60.0f, ASST_PULL_PRECISE);
    asst_defaults(&cfg, 0.0254f);
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0, 0);
    for (int i = 0; i < 3; ++i) { w.t[0].center[i] *= 0.0254f; w.t[0].chest[i] *= 0.0254f; w.t[0].head[i] *= 0.0254f; }
    w.t[0].radius *= 0.0254f; w.t[0].chest_radius *= 0.0254f; w.t[0].head_radius *= 0.0254f;
    w.n = 1;
    w.yaw = 3.0f; w.in.aiming = 1; w.zoom_rate = 5.0f;
    run(&w, 60.0f, 0.3f);
    CHECK(NEAR(w.yaw, a.yaw, 1e-3f), "meters: %f against %f", w.yaw, a.yaw);
    asst_defaults(&cfg, 1.0f);

    /* y up, -z forward */
    asst_state st;
    asst_output out;
    asst_reset(&st);
    st.device = ASST_STICK;
    asst_target t = {.id = 5, .visible = 1, .radius = 42.5f, .center = {0, 0, -500}, .velocity = {250, 0, 0}};
    asst_input in = {.dt_sec = 0.01f, .forward = {0, 0, -1}, .right = {1, 0, 0}, .world_up = {0, 1, 0}, .fovy_deg = 55, .move = 1};
    asst_step(&cfg, &st, &in, &t, 1, &out);
    CHECK(NEAR(out.turn_deg[0], 0.6f * atan2f(2.5f, 500.0f) / DEG, 1e-3f), "y up: %f", out.turn_deg[0]);
}

/* Total turn across a standing target, and the pull, with one setting at each end */
static void test_settings(void) {
    asst_defaults(&cfg, 1.0f);
    const asst_cfg game = cfg;
    for (int i = 0; i < ASSTS_COUNT; ++i) {
        const asst_setting *s = asst_info(i);
        const float def = asst_get(&game, i);
        CHECK(s && s->hi > s->lo && def >= s->lo && def <= s->hi, "setting %d: %f", i, def);
        CHECK(!asst_set(&cfg, i, NAN) && memcmp(&cfg, &game, sizeof(cfg)) == 0, "%s took a NaN", s->key);
        CHECK(asst_set(&cfg, i, 1e9f) && NEAR(asst_get(&cfg, i), s->hi, 1e-3f * s->hi) && asst_set(&cfg, i, -1e9f) && NEAR(asst_get(&cfg, i), s->lo, 1e-3f), "%s clamps", s->key);
        cfg = game;
    }
    CHECK(asst_info(-1) == NULL && asst_info(ASSTS_COUNT) == NULL && !asst_set(&cfg, ASSTS_COUNT, 1.0f), "bad ids");
    CHECK(NEAR(asst_get(&game, ASSTS_HIP_RANGE), 42.2f, 0.2f), "range %.2f m", asst_get(&game, ASSTS_HIP_RANGE));

    for (int f = 0; f < 4; f += 3)
        for (int i = -1; i < ASSTS_COUNT; ++i)
            for (int end = 0; end < 2; ++end)
                for (int kind = 1; kind <= 2; ++kind) {
                    cfg = game;
                    for (int k = 0; k < ASSTS_COUNT; ++k) if (i < 0 || i == k) asst_set(&cfg, k, end ? asst_info(k)->hi : asst_info(k)->lo);
                    world w = start();
                    w.t[0] = pilot(1, 500.0f, 2.0f, 120.0f);
                    w.n = 1;
                    w.in.look = 0.5f; w.stick[0] = 25.0f; w.in.aiming = 1; w.zoom_rate = 4.0f; w.in.pull_class = kind;
                    float most = 0.0f;
                    for (int n = 0; n < (int)(2.0f * kFps[f]); ++n) {
                        const float yaw = w.yaw;
                        frame(&w, 1.0f / kFps[f]);
                        most = fmaxf(most, fabsf(w.yaw - yaw) * kFps[f]);
                    }
                    CHECK(isfinite(w.yaw) && isfinite(w.pitch) && most < 90.0f && fabsf(w.pitch) < 10.0f, "%s %s at %.0f fps: %.1f deg/s, %.1f / %.1f", i < 0 ? "all" : asst_info(i)->key, end ? "high" : "low", kFps[f], most, w.yaw, w.pitch);
                }

    /* Each part has its own strength and leaves the others alone */
    for (int part = 0; part < 3; ++part) {
        cfg = game;
        asst_set(&cfg, ASSTS_SLOW + part, 0.0f);
        world w = start();
        w.t[0] = pilot(1, 500.0f, 1.8f, 60.0f);
        w.n = 1;
        w.in.look = 0.5f; w.stick[0] = 5.0f; w.in.aiming = 1; w.zoom_rate = 4.0f;
        float pull = 0.0f, follow = 0.0f, slow = 1.0f;
        for (int n = 0; n < 60; ++n) {
            frame(&w, 1.0f / 120.0f);
            pull += fabsf(w.out.pull_deg[0]); follow += fabsf(w.out.follow_deg[0]); slow = fminf(slow, w.out.slow);
        }
        CHECK((slow < 1.0f) == (part != 0) && (follow > 0.0f) == (part != 1) && (pull > 0.0f) == (part != 2), "part %d off: slow %.2f follow %.2f pull %.2f", part, slow, follow, pull);
    }
    /* Random changes at every frame of a fight */
    unsigned r = 5;
    cfg = game;
    world w = start();
    w.t[0] = pilot(1, 500.0f, 0.0f, 60.0f);
    w.n = 1;
    w.in.look = 0.5f; w.in.aiming = 1;
    for (int n = 0; n < 4000; ++n) {
        r = r * 1664525u + 1013904223u;
        const int id = (int)((r >> 8) % ASSTS_COUNT);
        asst_set(&cfg, id, asst_info(id)->lo + (asst_info(id)->hi - asst_info(id)->lo) * (float)(r >> 24) / 255.0f);
        w.zoom_rate = (n / 40) % 2 ? 6.0f : -6.0f;
        if (n % 200 == 0) w.t[0] = pilot(1, 500.0f, w.yaw + 1.0f, 60.0f);
        const float yaw = w.yaw;
        frame(&w, 1.0f / 60.0f);
        CHECK(isfinite(w.yaw) && fabsf(w.yaw - yaw) < 8.0f && w.out.slow > 0.0f && w.out.slow <= 1.0f, "random changes: %f", w.yaw - yaw);
    }
    cfg = game;
}

/* Touch and mouse, both with assist, in front of a target `yaw` degrees to the right */
static world pointer_world(int dev, float yaw, float vx) {
    world w = start();
    cfg.device_strength[dev] = asst_device_usual(dev);
    w.st.device = -1;
    w.dev = dev;
    w.in.pointer[dev].held = dev == ASST_TOUCH;
    w.t[0] = pilot(1, 500.0f, yaw, vx);
    w.n = 1;
    return w;
}

static void test_pointers(void) {
    const asst_cfg game = cfg;
    for (int dev = ASST_TOUCH; dev < ASST_DEVICE_COUNT; ++dev) {
        const float power = asst_device_usual(dev);
        float first = 0.0f;
        for (int f = 0; f < 4; ++f) {
            const float fps = kFps[f], dt = 1.0f / fps;
            /* A slow pass: the same swipe turns less, and as much at every frame rate */
            world w = pointer_world(dev, 6.0f, 0.0f);
            w.swipe[0] = 24.0f;
            run(&w, fps, 0.5f);
            if (f == 0) first = w.yaw;
            CHECK(w.yaw < 12.0f - 0.2f * power * 12.0f * 0.5f && w.yaw > 12.0f * (1.0f - 0.35f * power) - 0.01f, "slow swipe of 12 deg: %f", w.yaw);
            CHECK(NEAR(w.yaw, first, 0.25f), "at %.0f fps %f, at 30 %f", fps, w.yaw, first);
            CHECK(w.turned[0] == 0.0f && w.out.active && w.out.device == dev && w.out.target == 1, "nothing added (%f)", w.turned[0]);

            /* A flick across it, and one that starts on it: not a hair of difference in the first, hardly any in the second */
            w = pointer_world(dev, 10.0f, 0.0f);
            w.swipe[0] = 500.0f;
            for (int i = 0; i < (int)(0.1f * fps + 0.5f); ++i) {
                frame(&w, dt);
                CHECK(w.out.pointer_deg[dev][0] == 500.0f * dt && w.out.turn_deg[0] == 0.0f, "flick at %.0f fps: %f", fps, w.out.pointer_deg[dev][0]);
            }
            w = pointer_world(dev, 0.0f, 200.0f);
            run(&w, fps, 0.2f);
            const float from = w.yaw;
            w.swipe[0] = -500.0f;
            run(&w, fps, 0.1f);
            CHECK(from - w.yaw > 0.95f * 50.0f, "a flick away from a target at %.0f fps: %f of 50", fps, from - w.yaw);
            /* What is left of a flick is not slowed behind the target */
            w = pointer_world(dev, 10.0f, 0.0f);
            w.swipe[0] = 400.0f; run(&w, fps, 1.0f / 15.0f);
            const float after = w.swiped[0];
            w.swipe[0] = 60.0f; run(&w, fps, 0.1f);
            CHECK(NEAR(w.swiped[0] - after, 6.0f, 0.001f), "behind the target %f of 6", w.swiped[0] - after);

            /* A target running past */
            w = pointer_world(dev, 0.0f, 150.0f);
            w.swipe[0] = 5.0f;
            run(&w, fps, 0.2f);
            const float moved = 150.0f * 0.2f / 500.0f / DEG;
            CHECK(NEAR(w.turned[0], 0.6f * power * moved, 0.12f * moved), "follow at %.0f fps: %f of %f", fps, w.turned[0], moved);
            w.swipe[0] = 0.0f;
            w.in.pointer[dev].held = 0;
            run(&w, fps, 0.4f); /* let go: the speed dies away, then nothing moves */
            const float rest = w.yaw;
            run(&w, fps, 0.2f);
            CHECK(w.yaw == rest && w.pitch == 0.0f, "hands off, nothing moves (%f)", w.yaw - rest);
            /* Walking is enough; so is a resting finger, but not a resting mouse */
            w = pointer_world(dev, 0.0f, 150.0f);
            w.st.device = dev;
            run(&w, fps, 0.1f);
            CHECK((w.turned[0] > 0.1f) == (dev == ASST_TOUCH), "at rest: %f", w.turned[0]);
            w = pointer_world(dev, 0.0f, 150.0f);
            w.st.device = dev;
            w.in.pointer[dev].held = 0;
            w.in.pointer[dev].move = 1.0f;
            run(&w, fps, 0.1f);
            CHECK(w.turned[0] > 0.1f, "walking: %f", w.turned[0]);

            /* Lifting the finger on a target: no jump in the frames after */
            w = pointer_world(dev, 1.0f, 60.0f);
            w.swipe[0] = 20.0f;
            run(&w, fps, 0.15f);
            w.swipe[0] = 0.0f;
            w.in.pointer[dev].held = 0;
            const float lifted = w.yaw;
            run(&w, fps, 0.3f);
            CHECK(fabsf(w.yaw - lifted) < (dev == ASST_TOUCH ? 0.35f : 0.35f), "lifted: %f", w.yaw - lifted);

            /* Aiming down sights: the pull, by this device's strength */
            w = pointer_world(dev, 3.0f, 0.0f);
            w.st.device = dev;
            w.in.aiming = 1;
            w.zoom_rate = 5.0f;
            run(&w, fps, 0.3f);
            CHECK(NEAR(3.0f - w.yaw, 3.0f * powf(0.25f, power), 0.1f), "pull at %.0f fps leaves %f", fps, 3.0f - w.yaw);

            /* A wall in between: exactly the same turn as without assist */
            w = pointer_world(dev, 3.0f, 60.0f);
            w.t[0].visible = 0;
            w.in.aiming = 1;
            w.zoom_rate = 5.0f;
            w.in.pointer[dev].move = 1.0f;
            w.swipe[0] = 20.0f;
            for (int i = 0; i < (int)(0.4f * fps); ++i) {
                frame(&w, dt);
                CHECK(w.out.pointer_deg[dev][0] == 20.0f * dt && w.out.turn_deg[0] == 0.0f, "wall: %f", w.out.pointer_deg[dev][0]);
            }

            /* Edge turning goes past the assist */
            w = pointer_world(dev, 3.0f, 0.0f);
            w.swipe[0] = 60.0f;
            w.in.pointer[dev].turning = 1;
            run(&w, fps, 0.1f);
            CHECK(NEAR(w.yaw, 6.0f, 0.001f), "edge turning: %f of 6", w.yaw);
        }
        cfg = game;
    }

    /* Changing the device: one with assist leaves the stick's alone, one without pauses it */
    for (int on = 0; on < 2; ++on) {
        world w = pointer_world(ASST_MOUSE, 0.0f, 0.0f);
        cfg.device_strength[ASST_MOUSE] = on ? 0.5f : 0.0f;
        w.in.look = 0.5f;
        w.stick[0] = 10.0f;
        run(&w, 60.0f, 0.1f);
        CHECK(w.out.slow < 0.66f && w.out.device == ASST_STICK, "stick first (%f)", w.out.slow);
        w.in.look = 0.0f; w.stick[0] = 0.0f; w.swipe[0] = 30.0f;
        w.in.pointer_counts = on ? 0.0f : 30.0f; /* what the host reports: only pointers without assist */
        run(&w, 60.0f, 0.1f);
        CHECK(w.out.active == on && w.out.device == (on ? ASST_MOUSE : -1) && w.out.target == (on ? 1 : -1), "then the mouse (%d %d)", w.out.active, w.out.device);
        w.in.look = 0.5f; w.stick[0] = -10.0f; w.swipe[0] = 0.0f; w.in.pointer_counts = 0.0f;
        run(&w, 60.0f, 0.1f);
        CHECK((w.out.slow < 0.66f) == on && w.out.device == ASST_STICK, "the stick again (%f)", w.out.slow);
        w.dev = ASST_TOUCH; w.in.look = 0.0f; w.stick[0] = 0.0f; w.swipe[0] = 10.0f; w.in.pointer[ASST_TOUCH].held = 1;
        run(&w, 60.0f, 0.1f);
        CHECK(w.out.active && w.out.device == ASST_TOUCH && w.out.slow < 0.75f, "touch does not wait for that (%f)", w.out.slow);
        run(&w, 60.0f, 2.0f);
        cfg = game;
    }

    /* Two at once: each by its own strength, a pointer without assist not at all */
    world w = pointer_world(ASST_GYRO, 0.0f, 0.0f);
    w.in.look = 0.5f;
    w.stick[0] = 4.0f;
    w.swipe[0] = -4.0f;
    run(&w, 60.0f, 0.2f);
    CHECK(NEAR(w.pushed[0], 0.8f * 0.65f, 1e-3f) && NEAR(w.swiped[0], -0.8f * (1.0f - 0.35f * 0.5f), 1e-3f), "stick and gyro: %f %f", w.pushed[0], w.swiped[0]);
    cfg.device_strength[ASST_GYRO] = 0.0f;
    frame(&w, 1.0f / 60.0f);
    CHECK(w.out.pointer_deg[ASST_GYRO][0] == w.in.pointer[ASST_GYRO].deg[0] && w.out.slow < 0.66f, "gyro off: %f", w.out.pointer_deg[ASST_GYRO][0]);

    /* The switches */
    cfg = game;
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) CHECK(asst_device_on(&cfg, d) == (d <= ASST_TOUCH) && *asst_device_name(d) && asst_device_usual(d) > 0.0f, "device %d", d);
    CHECK(!asst_device_on(&cfg, -1) && !asst_device_on(&cfg, ASST_DEVICE_COUNT) && !*asst_device_name(99) && asst_device_usual(-1) == 0.0f, "bad ids");
    cfg.strength = 0.0f;
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) CHECK(!asst_device_on(&cfg, d), "all off, device %d", d);
    w = pointer_world(ASST_TOUCH, 0.0f, 100.0f);
    w.swipe[0] = 7.0f;
    frame(&w, 1.0f / 60.0f);
    CHECK(w.out.pointer_deg[ASST_TOUCH][0] == w.in.pointer[ASST_TOUCH].deg[0] && w.out.turn_deg[0] == 0.0f, "off is off for touch");
    cfg = game;
    cfg.device_strength[ASST_TOUCH] = NAN;
    cfg.flick_speed = NAN;
    w = pointer_world(ASST_TOUCH, 0.0f, 100.0f);
    cfg.device_strength[ASST_TOUCH] = NAN;
    w.swipe[0] = INFINITY;
    run(&w, 60.0f, 0.1f);
    CHECK(isfinite(w.yaw) && w.yaw == 0.0f, "bad numbers: %f", w.yaw);
    cfg = game;
}

int main(void) {
    asst_defaults(&cfg, 1.0f);
    test_untouched();
    test_regions();
    test_slowdown();
    test_follow();
    test_tracking();
    test_pull();
    test_choice();
    test_devices();
    test_pointers();
    test_scene();
    test_units();
    test_settings();
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
