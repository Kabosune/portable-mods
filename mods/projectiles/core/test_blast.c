#include "blast.h"
#include "projectile.h"
#include "thrown.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabs((double)(a) - (double)(b)) <= (double)(eps))
static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
static float len(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

/* ---- Explosions, in the game's units ---- */
typedef struct cover { int body, eyes, asked; float near_side[3]; } cover;
static int is_clear(void *user, const float from[3], const float to[3], int id) {
    cover *c = (cover *)user;
    (void)from;
    (void)id;
    if (c->asked++ == 0) {
        memcpy(c->near_side, to, sizeof(c->near_side));
        return c->body;
    }
    return c->eyes;
}
static const prj_blast kFrag = {200, 800, 5, 320, 50000}, kSatchel = {125, 2200, 120, 250, 50000}, kEpg = {90, 700, 30, 150, 17500}, kStar = {25, 800, 160, 160, 50000};
static prj_body person(float x) {
    const prj_body b = {.id = 7, .mid = {x, 0, 36}, .half = {16, 16, 36}, .eyes = {x, 0, 60}};
    return b;
}

static void test_blast(void) {
    prj_blast_hit h;
    /* The study: a frag kills within 162 units, a satchel within 146; the EPG's blast never does */
    CHECK(prj_blast_share(&kFrag, 0) == 1 && prj_blast_share(&kFrag, 5) == 1 && prj_blast_share(&kFrag, 320) == 0 && prj_blast_share(&kFrag, 1e9f) == 0, "ends");
    CHECK(200 * prj_blast_share(&kFrag, 162) >= 100 && 200 * prj_blast_share(&kFrag, 163) < 100, "frag kills to 162");
    CHECK(125 * prj_blast_share(&kSatchel, 146) >= 100 && 125 * prj_blast_share(&kSatchel, 147) < 100, "satchel kills to 146");
    CHECK(prj_blast_share(&kStar, 160) == 1 && prj_blast_share(&kStar, 160.1f) == 0, "equal radii: all of it inside");
    CHECK(prj_blast_share(&kFrag, NAN) == 0 && prj_blast_share(&kFrag, -3) == 1, "odd distances");

    /* Distance to the near side along the line to the middle */
    const float at[3] = {0, 0, 36};
    prj_body b = person(116);
    CHECK(prj_blast_body(&kFrag, at, &b, NULL, NULL, &h) && NEAR(h.distance, 100, 1e-3f) && NEAR(h.damage, 200 * (320 - 100) / 315.0, 1e-3), "100 units: %.2f damage", h.damage);
    CHECK(NEAR(h.push[0], 500 * h.share, 1e-3f) && fabsf(h.push[2]) < 1e-4f, "pushed straight away, no upward part: %.1f", h.push[0]);
    b.armoured = 1;
    b.mass = 1000;
    CHECK(prj_blast_body(&kFrag, at, &b, NULL, NULL, &h) && NEAR(h.damage, 800 * h.share, 1e-3f) && NEAR(h.push[0], 50 * h.share, 1e-3f), "armour and mass");
    b = person(10);
    CHECK(prj_blast_body(&kEpg, at, &b, NULL, NULL, &h) && h.distance == 0 && h.damage == 90 && NEAR(h.push[0], 175, 1e-3f), "touching");
    const float feet[3] = {10, 0, 0};
    CHECK(prj_blast_body(&kEpg, feet, &b, NULL, NULL, &h) && NEAR(h.push[2], 175, 1e-3f), "at the feet it lifts: %.1f", h.push[2]);
    CHECK(prj_blast_body(&kEpg, b.mid, &b, NULL, NULL, &h) && len(h.push) == 0, "in the middle there is no direction");

    /* Cover: all or nothing, body first, then eyes */
    b = person(116);
    for (int k = 0; k < 4; ++k) {
        cover c = {k & 1, k >> 1, 0, {0}};
        const int hit = prj_blast_body(&kFrag, at, &b, is_clear, &c, &h);
        CHECK(hit == (k != 0) && (hit ? NEAR(h.damage, 139.68f, 0.01f) : h.damage == 0 && len(h.push) == 0) && c.asked == (k & 1 ? 1 : 2), "cover %d", k);
        CHECK(NEAR(c.near_side[0], 100, 1e-3f), "asked about the near side");
    }
    const float bad[3] = {NAN, 0, 0};
    CHECK(!prj_blast_body(&kFrag, bad, &b, NULL, NULL, &h) && h.damage == 0, "not a number");
}

static void test_push(void) {
    float v[3] = {300, 0, 0};
    const float p[3] = {0, 0, 500}, big[3] = {900, 0, 0}, nan3[3] = {NAN, 0, 0};
    prj_push(v, p, 1000);
    CHECK(v[0] == 300 && v[2] == 500, "added");
    prj_push(v, big, 1000);
    CHECK(NEAR(len(v), 1000, 1e-2f), "capped: %.1f", len(v));
    float fast[3] = {1400, 0, 0};
    prj_push(fast, p, 1000);
    CHECK(NEAR(len(fast), 1400, 1e-2f) && fast[2] > 0, "never slower than before, but turned");
    prj_push(fast, nan3, 1000);
    CHECK(isfinite(fast[0]), "broken push left out");
}

/* ---- Areas ---- */
static void test_area(void) {
    const prj_area fire = {0, 0.2f, 6}, smoke = {1, 0.1f, 5}, never = {0, 0, 5};
    for (int f = 0; f < 4; ++f) {
        int a = prj_area_due(&fire, 0, 0), b = 0, early = 0;
        CHECK(a == 1, "the first burst comes at once");
        float age = 0;
        for (int n = 0; n < (int)(7 * kFps[f]); ++n) {
            age += 1 / kFps[f];
            a += prj_area_due(&fire, age, a);
            b += prj_area_due(&smoke, age, b);
            if (age < 0.99f) early += b;
        }
        CHECK(a == 30 && b == 40 && early == 0, "%.0f fps: %d fire and %d smoke ticks", kFps[f], a, b);
    }
    CHECK(prj_area_due(&fire, 100, 0) == 30 && prj_area_due(&never, 3, 0) == 0 && prj_area_due(&fire, NAN, 0) == 0, "late, never, broken");
}

/* ---- The pull of a gravity star ---- */
static void test_pull(void) {
    const prj_pull strong = {150, 300, 32, 128, 2000, 400, 20000, 0}, gentle = {0, 300, 32, 128, 1500, 600, 20000, 0};
    const float at[3] = {0, 0, 0};
    float v[3] = {0}, far[3] = {301, 0, 0}, mid[3] = {225, 0, 0}, near3[3] = {140, 0, 0}, core[3] = {20, 0, 0};
    CHECK(prj_pull_step(&strong, at, far, v, 0.1f) == 0 && len(v) == 0, "none outside");
    CHECK(NEAR(prj_pull_step(&strong, at, mid, v, 0.01f), 0.5f, 1e-4f) && NEAR(v[0], -10, 0.01f), "half way: %.2f", v[0]);
    CHECK(NEAR(prj_pull_step(&gentle, at, mid, v, 1e-9f), 0.25f, 1e-4f), "the gentle one has no full core");
    v[0] = 0;
    prj_pull_step(&strong, at, near3, v, 0.2f);
    CHECK(NEAR(v[0], -400, 0.5f), "up to its top speed: %.1f", v[0]);
    v[0] = -900;
    prj_pull_step(&strong, at, near3, v, 0.1f);
    CHECK(v[0] == -900, "faster things are not slowed by the pull itself");
    v[0] = -400, v[1] = 300;
    prj_pull_step(&strong, at, core, v, 0.05f);
    CHECK(len(v) < 25, "held in the middle: %.1f", len(v));
    /* Someone at rest 200 units away is drawn in and hangs where the braking holds the pull, the same at every frame rate */
    float when[4] = {0};
    for (int f = 0; f < 4; ++f) {
        float p[3] = {200, 0, 0}, w[3] = {0};
        for (int n = 0; n < (int)(2 * kFps[f]); ++n) {
            prj_pull_step(&strong, at, p, w, 1 / kFps[f]);
            for (int i = 0; i < 3; ++i) p[i] += w[i] / kFps[f];
            if (when[f] == 0 && len(p) < 100) when[f] = (float)(n + 1) / kFps[f];
        }
        CHECK(len(p) < 100 && len(w) < 60 && NEAR(when[f], when[0], 0.05f), "%.0f fps: %.1f from the middle, there after %.2f s", kFps[f], len(p), when[f]);
    }
}

/* ---- Homing ---- */
static void test_homing(void) {
    prj_desc d;
    memset(&d, 0, sizeof(d));
    d.speed = 1200;
    const prj_homing h = {125, 200, 1400};
    const float zero[3] = {0}, dir[3] = {0, 1, 0}, target[3] = {900, 2000, 0};
    float first[3] = {0};
    for (int f = 0; f < 4; ++f) {
        prj_state st;
        prj_launch(&d, zero, dir, NULL, &st);
        float nearest = 1e9f;
        for (int n = 0; n < (int)(2.2f * kFps[f]); ++n) {
            prj_step_homing(&d, &h, &st, target, 1 / kFps[f], NULL, NULL);
            const float off[3] = {st.pos[0] - target[0], st.pos[1] - target[1], st.pos[2]};
            nearest = fminf(nearest, len(off));
            if (n == (int)kFps[f] - 1) {
                if (f == 0) memcpy(first, st.pos, sizeof(first));
                const float apart[3] = {st.pos[0] - first[0], st.pos[1] - first[1], 0};
                CHECK(len(apart) < 4, "%.0f fps: %.2f units apart after 1 s", kFps[f], len(apart));
                CHECK(NEAR(len(st.vel), 1400, 1), "top speed: %.0f", len(st.vel));
            }
        }
        CHECK(nearest < 50, "%.0f fps: passes at %.0f", kFps[f], nearest);
        prj_launch(&d, zero, dir, NULL, &st);
        prj_step_homing(&d, &h, &st, NULL, 0.25f, NULL, NULL);
        CHECK(st.pos[0] == 0 && NEAR(st.vel[1], 1250, 1), "no target: straight on");
    }
}

int main(void) {
    test_blast();
    test_push();
    test_area();
    test_pull();
    test_homing();
    printf("blast: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
