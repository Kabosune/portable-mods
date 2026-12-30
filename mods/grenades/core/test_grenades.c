#include "gn_tune.h"
#include "grenades.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabs((double)(a) - (double)(b)) <= (double)(eps))
#define FPS_COUNT 4
static const float kFps[FPS_COUNT] = {30.0f, 60.0f, 120.0f, 240.0f};
#define EACH_FPS(f) for (int f = 0; f < FPS_COUNT; ++f)
static const float kZero[3] = {0, 0, 0}, kAhead[3] = {0, 1, 0}, kEye[3] = {0, 0, 1.5f};
static float len(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

/* Floor at 0, a wall at y = wall_y, a ceiling, all paper thin */
typedef struct room { float wall_y, top; int wall_is; } room;
static int touch(void *user, const prj_sweep *s, prj_touch *out) {
    const room *r = (const room *)user;
    const struct { int axis; float sign, at; int is; } p[3] = {{2, 1, 0, GN_ON_WORLD}, {1, -1, r->wall_y, r->wall_is}, {2, -1, r->top, GN_ON_WORLD}};
    int hit = 0;
    out->at = s->length;
    for (int i = 0; i < 3; ++i) {
        const float a = p[i].sign * (s->from[p[i].axis] - p[i].at) - s->radius, v = p[i].sign * s->dir[p[i].axis];
        if (v >= 0 || a < -0.2f) continue;
        const float t = fmaxf(0, a / -v);
        if (t > out->at) continue;
        out->at = t;
        memset(out->normal, 0, sizeof(out->normal));
        out->normal[p[i].axis] = p[i].sign;
        out->action = p[i].is;
        out->id = 40 + i;
        hit = 1;
    }
    return hit;
}
static const room kOpen = {1e6f, 1e6f, 0};

typedef struct life { int events, ticks, frames, blasts; float start, stuck, blast, gone, pull_from, pull_to, first_scale; float at[3], pull_at[3]; float top; } life;
static life live_through(const gn_type *g, int kind, float fps, float fuse, room r, float sec) {
    life f;
    memset(&f, 0, sizeof(f));
    f.start = f.stuck = f.blast = f.gone = f.pull_from = f.pull_to = -1;
    gn_live l;
    CHECK(gn_throw(g, kind, kEye, kAhead, NULL, fuse, 5, &l), "%s thrown", g->name);
    for (int n = 1; n <= (int)(sec * fps) && f.gone < 0; ++n) {
        gn_report rep;
        const float now = (float)n / fps;
        gn_step(g, &l, 1 / fps, touch, &r, &rep);
        f.events |= rep.events;
        if (rep.events & GN_EV_START) f.start = now;
        if (rep.events & GN_EV_STUCK) f.stuck = now;
        if (rep.events & GN_EV_BLAST) f.blast = now, f.blasts++, memcpy(f.at, rep.at, sizeof(f.at));
        if (rep.events & GN_EV_TICK) { if (!f.ticks) f.first_scale = rep.first_scale; f.ticks += rep.ticks; }
        if (rep.pulling) { if (f.pull_from < 0) f.pull_from = now; f.pull_to = now; memcpy(f.pull_at, rep.pull_at, sizeof(f.pull_at)); }
        if (rep.events & GN_EV_GONE) f.gone = now;
        f.top = fmaxf(f.top, l.t.st.pos[2]);
        CHECK(isfinite(l.t.st.pos[0]) && l.t.st.pos[2] > -0.01f, "%s stays above the floor", g->name);
    }
    return f;
}

static void test_data(void) {
    /* The study's own summary: how many, seconds for one more, kill radius in units */
    static const struct { const char *key; int carried; float recharge; } want[GN_COUNT] = {{"frag", 2, 15}, {"arc", 1, 12.5f}, {"firestar", 1, 22.2f}, {"gravity", 1, 18.2f}, {"smoke", 1, 18.2f}, {"satchel", 2, 20}};
    for (int k = 0; k < GN_COUNT; ++k) {
        const gn_type *g = gn_get(k);
        CHECK(gn_from_key(want[k].key) == k && g->carried == want[k].carried && NEAR(g->recharge_sec, want[k].recharge, 0.05f), "%s", g->name);
    }
    CHECK(gn_from_key("nope") == -1 && gn_from_key(NULL) == -1 && gn_get(99) == gn_get(0) && gn_get(-1) == gn_get(0), "bad keys and kinds");
    const gn_type *fire = gn_get(GN_FIRESTAR), *smoke = gn_get(GN_SMOKE);
    CHECK(NEAR(fire->blast_damage / fire->area_tick_sec, 150, 0.01f) && NEAR(smoke->blast_damage / smoke->area_tick_sec, 150, 0.01f) && NEAR(smoke->blast_damage_armour / smoke->area_tick_sec, 800, 0.01f), "150 per second");
}

static void test_hand(void) {
    EACH_FPS(f) {
        const float dt = 1 / kFps[f];
        /* A tap: pin after 0.35 s, out of the hand 0.33 s later, 2.92 s left */
        gn_hand h;
        gn_hand_output o;
        gn_hand_init(&h, NULL);
        CHECK(gn_hand_count(&h, GN_FRAG) == 2 && gn_hand_count(&h, GN_ARC) == 1 && gn_hand_count(&h, 77) == 0, "full at first");
        float now = 0, thrown = -1, fuse = 0;
        for (int n = 0; n < (int)(2 * kFps[f]); ++n) {
            const gn_hand_input in = {.dt_sec = dt, .held = n == 0, .pressed = n == 0};
            gn_hand_step(&h, NULL, &in, &o);
            now += dt;
            if (o.events & GN_HEV_THROW) thrown = now - o.left_in_frame_sec, fuse = o.fuse_left_sec;
        }
        CHECK(NEAR(thrown, 0.68f, 1e-3f) && NEAR(fuse, 3.25f - 0.33f, 1e-3f), "%.0f fps: leaves after %.4f s with %.4f s left", kFps[f], thrown, fuse);
        /* Cooked for a while: thrown when let go, the fuse shortened by just that */
        const float hold = 1.5f;
        now = 0, thrown = -1;
        for (int n = 0; n < (int)(3 * kFps[f]); ++n) {
            const gn_hand_input in = {.dt_sec = dt, .held = now < 0.35f + hold - 1e-4f, .pressed = n == 0};
            gn_hand_step(&h, NULL, &in, &o);
            now += dt;
            if (o.events & GN_HEV_THROW) thrown = now - o.left_in_frame_sec, fuse = o.fuse_left_sec;
        }
        CHECK(NEAR(thrown, 0.35f + hold + 0.33f, dt + 1e-3f) && NEAR(fuse + thrown, 3.25f + 0.35f, 2e-3f), "%.0f fps: cooked, leaves after %.3f with %.3f left", kFps[f], thrown, fuse);
        CHECK(gn_hand_count(&h, GN_FRAG) == 0, "two thrown");
        const gn_hand_input press = {.dt_sec = dt, .held = 1, .pressed = 1};
        gn_hand_step(&h, NULL, &press, &o);
        CHECK((o.events & GN_HEV_NONE_LEFT) && h.phase == GN_READY, "none left");
        /* One more after 15 s, both after 30 */
        const gn_hand_input wait = {.dt_sec = dt};
        now = 5 - 0.68f; /* since the first throw */
        float first = -1;
        for (int n = 0; n < (int)(32 * kFps[f]) && gn_hand_count(&h, GN_FRAG) < 2; ++n) {
            gn_hand_step(&h, NULL, &wait, &o);
            now += dt;
            if (first < 0 && gn_hand_count(&h, GN_FRAG) == 1) first = now;
        }
        CHECK(NEAR(first, 15, 0.1f) && NEAR(now, 30, 0.1f), "%.0f fps: back after %.2f and %.2f s", kFps[f], first, now);
        /* Held to the end: thrown by force, and it goes off in the hand */
        now = 0, thrown = -1;
        int forced = 0;
        for (int n = 0; n < (int)(5 * kFps[f]); ++n) {
            const gn_hand_input in = {.dt_sec = dt, .held = 1, .pressed = n == 0, .unlimited = 1};
            gn_hand_step(&h, NULL, &in, &o);
            now += dt;
            forced |= o.events & GN_HEV_FORCED;
            if (o.events & GN_HEV_THROW && thrown < 0) thrown = now - o.left_in_frame_sec, fuse = o.fuse_left_sec;
        }
        CHECK(forced && NEAR(thrown, 0.35f + 3.25f + 0.33f, 2e-3f) && NEAR(fuse, 0.001f, 1e-5f), "forced after %.3f, %.4f left", thrown, fuse);
        CHECK(gn_hand_count(&h, GN_FRAG) == 2, "endless takes nothing");
        /* Put back */
        const gn_hand_input stop = {.dt_sec = dt, .held = 1, .pressed = 1, .stop = 1};
        gn_hand_step(&h, NULL, &press, &o);
        gn_hand_step(&h, NULL, &stop, &o);
        CHECK(h.phase == GN_READY && gn_hand_count(&h, GN_FRAG) == 2, "put back");
        h.kind = GN_ARC;
        for (int n = 0; n < (int)kFps[f]; ++n) {
            const gn_hand_input in = {.dt_sec = dt, .held = 0, .pressed = n == 0};
            gn_hand_step(&h, NULL, &in, &o);
            if (o.events & GN_HEV_THROW) CHECK(o.fuse_left_sec < 0, "no fuse in the hand");
            CHECK(o.cook_frac == 0, "an arc grenade does not cook");
        }
        const gn_hand before = h;
        const gn_hand_input bad = {.dt_sec = NAN, .pressed = 1};
        gn_hand_step(&h, NULL, &bad, &o);
        CHECK(memcmp(&before, &h, sizeof(h)) == 0, "bad dt");
    }
}

static void test_lives(void) {
    EACH_FPS(f) {
        const float dt = 1 / kFps[f], late = dt + 2e-3f;
        life a = live_through(gn_get(GN_FRAG), GN_FRAG, kFps[f], 3.25f, kOpen, 6);
        CHECK(a.blasts == 1 && NEAR(a.blast, 3.25f, late) && (a.events & GN_EV_CONTACT) && !(a.events & GN_EV_STUCK) && a.at[1] > 10 && a.at[2] < 0.5f, "frag: %.3f s, %.1f m away", a.blast, a.at[1]);
        const life cooked = live_through(gn_get(GN_FRAG), GN_FRAG, kFps[f], 0.3f, kOpen, 6);
        CHECK(NEAR(cooked.blast, 0.3f, late) && cooked.at[2] > 1.4f, "cooked: goes off in the air");

        const room wall = {5, 1e6f, GN_ON_WORLD};
        a = live_through(gn_get(GN_ARC), GN_ARC, kFps[f], -1, wall, 6);
        CHECK(NEAR(a.blast - a.stuck, 0.75f, late) && (a.events & GN_EV_SHOCK) && NEAR(a.at[1], 4.9f, 0.06f), "arc: %.3f s after it stuck", a.blast - a.stuck);
        const room person = {5, 1e6f, GN_ON_PERSON};
        a = live_through(gn_get(GN_ARC), GN_ARC, kFps[f], -1, person, 6);
        CHECK(a.blasts == 1 && a.at[1] < 4.7f, "arc bounces off people: goes off at %.2f", a.at[1]);

        a = live_through(gn_get(GN_FIRESTAR), GN_FIRESTAR, kFps[f], -1, wall, 9);
        CHECK(a.ticks == 30 && a.first_scale == 1.2f && a.start == a.stuck && NEAR(a.gone - a.start, 6, late) && a.blasts == 0, "fire: %d ticks in %.2f s", a.ticks, a.gone - a.start);

        a = live_through(gn_get(GN_SMOKE), GN_SMOKE, kFps[f], -1, person, 9);
        CHECK(a.ticks == 40 && NEAR(a.gone - a.start, 5, late), "smoke: %d ticks in %.2f s", a.ticks, a.gone - a.start);

        /* Gravity star on the floor: pulls to 2.8 s, blast at 2.9 s, 60 units up */
        const room near_floor = {3, 1e6f, GN_ON_WORLD};
        a = live_through(gn_get(GN_GRAVITY_STAR), GN_GRAVITY_STAR, kFps[f], -1, near_floor, 9);
        CHECK(NEAR(a.pull_to - a.pull_from, 2.8f, 2 * late) && NEAR(a.blast - a.stuck, 2.9f, late) && a.blasts == 1, "star: pulls %.2f s, blast after %.2f", a.pull_to - a.pull_from, a.blast - a.stuck);
        CHECK(NEAR(a.pull_at[1], 3 - 0.0254f - 1.524f, 0.03f) && NEAR(a.at[1], a.pull_at[1], 0.01f), "it rises off the wall: %.3f", a.at[1]);
        a = live_through(gn_get(GN_GRAVITY_STAR), GN_GRAVITY_STAR, kFps[f], -1, person, 9);
        CHECK(NEAR(a.at[1], 5, 0.1f), "on a person it stays: %.2f", a.at[1]);

        a = live_through(gn_get(GN_SATCHEL), GN_SATCHEL, kFps[f], -1, wall, 60);
        CHECK(a.blasts == 0 && a.gone < 0 && a.stuck > 0, "a satchel waits");
    }
    /* A low ceiling stops the rise */
    gn_live l;
    gn_report rep;
    const room low = {1e6f, 1.0f, GN_ON_WORLD};
    room lowr = low;
    const float down[3] = {0, 0, -1}, half[3] = {0, 0, 0.5f};
    gn_throw(gn_get(GN_GRAVITY_STAR), GN_GRAVITY_STAR, half, down, NULL, -1, 1, &l);
    for (int n = 0; n < 150; ++n) gn_step(gn_get(GN_GRAVITY_STAR), &l, 1 / 60.0f, touch, &lowr, &rep);
    CHECK(l.t.st.pos[2] > 0.7f && l.t.st.pos[2] < 1.0f, "under a ceiling: %.2f", l.t.st.pos[2]);
}

static void test_satchels(void) {
    EACH_FPS(f) {
        const gn_type *g = gn_get(GN_SATCHEL);
        room r = {4, 1e6f, GN_ON_WORLD};
        gn_live l[4], *p[4];
        for (int i = 0; i < 4; ++i) {
            gn_throw(i == 3 ? gn_get(GN_ARC) : g, i == 3 ? GN_ARC : GN_SATCHEL, kEye, kAhead, NULL, -1, (uint32_t)i, &l[i]);
            p[i] = &l[i];
        }
        gn_report rep;
        /* Two have landed, the third is still in the air when they are set off */
        for (int n = 0; n < (int)kFps[f]; ++n) for (int i = 0; i < 2; ++i) gn_step(g, &l[i], 1 / kFps[f], touch, &r, &rep);
        CHECK(gn_set_off(NULL, p, 4) == 3, "three satchels, not the arc grenade");
        float at[3] = {-1, -1, -1};
        for (int n = 1; n < (int)(2 * kFps[f]); ++n)
            for (int i = 0; i < 3; ++i) if (at[i] < 0 && gn_step(g, &l[i], 1 / kFps[f], touch, &r, &rep) & GN_EV_BLAST) at[i] = (float)n / kFps[f];
        CHECK(at[0] > 0 && at[0] < 0.04f && NEAR(at[1] - at[0], 0.25f, 1.1f / kFps[f]) && at[2] >= 0.5f - 1e-3f, "%.0f fps: %.3f %.3f %.3f", kFps[f], at[0], at[1], at[2]);
        /* Shot at: 15 health, and then it goes off no more */
        gn_throw(g, GN_SATCHEL, kEye, kAhead, NULL, -1, 1, &l[0]);
        CHECK(!gn_damage(&l[0], 14) && gn_damage(&l[0], 1) && gn_step(g, &l[0], 0.1f, touch, &r, &rep) == GN_EV_GONE && !gn_damage(&l[0], 5), "shot");
        CHECK(!gn_damage(&l[3], 1000), "others cannot be shot");
    }
}

static void test_throw(void) {
    gn_live l;
    const float run[3] = {3, 5, -8};
    gn_throw(gn_get(GN_FRAG), GN_FRAG, kZero, kAhead, run, 3, 1, &l);
    CHECK(NEAR(len(l.t.st.vel), hypotf(0, 27.94f) + 5, 0.1f) && l.t.st.vel[0] == 0, "forward speed only: %.2f", len(l.t.st.vel));
    CHECK(NEAR(l.t.st.vel[2], 27.94f * sinf(0.13963f), 0.05f), "8 degrees up");
    gn_throw(gn_get(GN_SMOKE), GN_SMOKE, kZero, kAhead, run, 3, 1, &l);
    CHECK(NEAR(len(l.t.st.vel), 27.94f, 0.01f), "smoke takes no speed along");
    const float bad[3] = {NAN, 0, 0};
    CHECK(!gn_throw(gn_get(0), 0, kZero, bad, NULL, 1, 1, &l) && !gn_throw(gn_get(0), 0, bad, kAhead, NULL, 1, 1, &l) && !gn_throw(gn_get(0), 0, kZero, kZero, NULL, 1, 1, &l), "refused");
    gn_report rep;
    CHECK(gn_step(gn_get(0), &l, 0.1f, NULL, NULL, &rep) == GN_EV_GONE, "and it is not there");
}

static void test_shock(void) {
    const gn_type *g = gn_get(GN_ARC);
    gn_shock s;
    const float r = 350 * GN_METERS_PER_UNIT;
    CHECK(gn_shock_at(g, 0, &s) && s.sec == 2.5f && NEAR(s.screen, 0.4f, 1e-6f) && s.turn == 0.35f && s.walk == 0.5f, "close");
    CHECK(gn_shock_at(g, 0.5f * r, &s) && NEAR(s.sec, 2.5f, 1e-4f), "all of it up to half the radius");
    CHECK(gn_shock_strength(&s, 1.4f) == 1 && NEAR(gn_shock_strength(&s, 2.0f), 0.5f, 1e-3f) && gn_shock_strength(&s, 2.6f) == 0 && gn_shock_strength(&s, -1) == 0, "fades out in the last second");
    CHECK(gn_shock_at(g, 0.999f * r, &s) && NEAR(s.sec, 1.5f, 0.01f) && NEAR(s.screen, 0.15f, 0.01f), "edge");
    CHECK(!gn_shock_at(g, r, &s) && !gn_shock_at(gn_get(GN_FRAG), 0, &s), "none outside, none from a frag");
}

static void test_settings(void) {
    for (int k = 0; k < GN_COUNT; ++k) {
        float v[GNT_COUNT];
        gn_type g;
        gnt_defaults(k, v);
        const gnt_all one = {1, 1};
        gnt_apply(k, v, &one, &g);
        CHECK(memcmp(&g, gn_get(k), sizeof(g)) == 0, "%s changed by its defaults", g.name);
        int shown = 0;
        for (int i = 0; i < GNT_COUNT; ++i) {
            const gnt_setting *s = gnt_info(i);
            CHECK(s && s->key && s->label && s->help && s->format && s->hi > s->lo, "setting %d", i);
            for (int o = 0; o < i; ++o) CHECK(strcmp(s->key, gnt_info(o)->key) != 0, "%s twice", s->key);
            if (!gnt_has(k, i)) { CHECK(!gnt_set(k, v, i, s->hi), "%s has no %s", g.name, s->key); continue; }
            shown++;
            CHECK(v[i] >= s->lo && v[i] <= s->hi, "%s %s: %f", g.name, s->key, v[i]);
            CHECK(gnt_label(k, i)[0] != 0, "label");
            /* Each one alone at both ends: thrown and over at every setting, and nothing breaks */
            for (int end = 0; end < 2; ++end) {
                gnt_set(k, v, i, end ? s->hi : s->lo);
                gnt_apply(k, v, NULL, &g);
                const room r = {6, 1e6f, GN_ON_WORLD};
                const life a = live_through(&g, k, end ? 30.0f : 60.0f, g.fuse_sec > 0 ? g.fuse_sec : -1, r, 45);
                CHECK((a.gone > 0) != (g.by_hand != 0), "%s %s %s ends", g.name, s->key, end ? "high" : "low");
            }
            CHECK(gnt_set(k, v, i, gnt_default(k, i) * (1 + 1e-5f)) && v[i] == gnt_default(k, i), "%s returns", s->key);
            CHECK(!gnt_set(k, v, i, NAN) && !gnt_set(k, v, GNT_COUNT, 1) && !gnt_set(k, v, -1, 1), "refused");
        }
        CHECK(shown >= 14, "%s has %d settings", g.name, shown);
    }
    float v[GNT_COUNT];
    gn_type g;
    gnt_defaults(GN_FRAG, v);
    gnt_set(GN_FRAG, v, GNT_BLAST_RADIUS, 4.064f);
    gnt_set(GN_FRAG, v, GNT_BLAST_DAMAGE, 100);
    gnt_set(GN_FRAG, v, GNT_FUSE, 2);
    const gnt_all all = {2, 0};
    gnt_apply(GN_FRAG, v, &all, &g);
    CHECK(NEAR(g.blast_outer_u, 160, 0.01f) && g.blast_damage == 200 && g.blast_damage_armour == 800 && g.blast_force == 0 && g.max_cook_sec == 2 && g.fuse_sec == 2, "meaning");
}

/* Many at once, any direction, in a small room: nothing breaks */
static void test_many(void) {
    static gn_live l[200];
    room r = {5, 3, GN_ON_WORLD};
    for (int i = 0; i < 200; ++i) {
        const float dir[3] = {sinf((float)i), cosf((float)i) + 0.01f, sinf(2.3f * (float)i)};
        gn_throw(gn_get(i % GN_COUNT), i % GN_COUNT, kEye, dir, NULL, 3, (uint32_t)i, &l[i]);
    }
    int gone = 0, bad = 0;
    for (int n = 0; n < 60 * 12; ++n)
        for (int i = 0; i < 200; ++i) {
            gn_report rep;
            gone += gn_step(gn_get(l[i].kind), &l[i], 1 / 60.0f, touch, &r, &rep) & GN_EV_GONE && n == 60 * 12 - 1;
            bad += !isfinite(l[i].t.st.pos[0]) || l[i].t.st.pos[2] < -0.05f || l[i].t.st.pos[2] > 3.05f || l[i].t.st.pos[1] > 5.05f;
        }
    CHECK(bad == 0 && gone == 200 - 33, "%d bad, %d over (all but the satchels)", bad, gone);
}

int main(void) {
    test_data();
    test_hand();
    test_lives();
    test_satchels();
    test_throw();
    test_shock();
    test_settings();
    test_many();
    printf("grenades: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
