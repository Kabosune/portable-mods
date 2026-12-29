/* Unit tests for look_stick. Exits non-zero when a check fails. */
#include "look_stick.h"

#include <math.h>
#include <stdio.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))

static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
typedef struct turn { float base[2], extra[2]; } turn;

static turn push(ls_cfg cfg, float x, float y, float fps, float sec, int aiming, int held) {
    ls_state st = {0};
    turn t = {{0}, {0}};
    for (int i = 0; i < (int)lroundf(sec * fps); ++i) {
        float b[2], e[2];
        ls_step(&cfg, &st, x, y, 1.0f / fps, aiming, held, b, e);
        for (int k = 0; k < 2; ++k) { t.base[k] += b[k]; t.extra[k] += e[k]; }
    }
    return t;
}

int main(void) {
    ls_cfg cfg;
    ls_defaults(&cfg);
    for (int i = 0; i < 4; ++i) {
        const float fps = kFps[i];
        turn t = push(cfg, 1.0f, 0.0f, fps, 1.0f, 0, 0);
        /* 0.33 s of building up covers (0.3 * 0.075 + 0.3 * 0.275 + 0.4 * 0.7) ramps at full extra speed */
        const float want = 220.0f * (1.0f - 0.33f + 0.33f * (0.3f * 0.075f + 0.3f * 0.275f + 0.4f * 0.7f));
        CHECK(NEAR(t.base[0], 160.0f, 0.1f) && NEAR(t.extra[0], want, 0.2f) && t.base[1] == 0.0f && t.extra[1] == 0.0f, "hip at %.0f fps: %.2f + %.2f (%.2f)", fps, t.base[0], t.extra[0], want);
        t = push(cfg, 0.0f, -1.0f, fps, 1.0f, 0, 0);
        CHECK(NEAR(t.base[1], -120.0f, 0.1f) && t.extra[1] == 0.0f, "down: %.2f + %.2f", t.base[1], t.extra[1]);
        t = push(cfg, 1.0f, 0.0f, fps, 0.2f, 1, 0);
        CHECK(NEAR(t.base[0], 22.0f, 0.1f) && NEAR(t.extra[0], 0.0f, 1e-3f), "aimed, before the delay: %.2f + %.2f", t.base[0], t.extra[0]);
        t = push(cfg, 1.0f, 0.0f, fps, 2.5f, 1, 0);
        CHECK(NEAR(t.extra[0], 30.0f * (1.25f + 0.385f), 0.2f), "aimed, after it: %.2f", t.extra[0]);
        t = push(cfg, 1.0f, 0.0f, fps, 1.0f, 0, 1);
        CHECK(t.extra[0] == 0.0f && NEAR(t.base[0], 160.0f, 0.1f), "no extra speed on a target: %.2f", t.extra[0]);
        t = push(cfg, 0.98f, 0.0f, fps, 1.0f, 0, 0);
        CHECK(t.extra[0] == 0.0f && NEAR(t.base[0], 160.0f, 0.1f), "a push of 0.98 is full but gets no extra");
        t = push(cfg, 0.5f, 0.0f, fps, 1.0f, 0, 0);
        CHECK(NEAR(t.base[0], 160.0f * (0.425f / 0.925f) * (0.425f / 0.925f), 0.1f), "squared curve: %.2f", t.base[0]);
        t = push(cfg, 0.05f, 0.05f, fps, 1.0f, 0, 0);
        CHECK(t.base[0] == 0.0f && t.base[1] == 0.0f, "deadzone");
    }
    /* The build-up starts again after aiming, a target or a smaller push */
    ls_state st = {0};
    float b[2], e[2];
    for (int i = 0; i < 60; ++i) ls_step(&cfg, &st, 1, 0, 1.0f / 60.0f, 0, 0, b, e);
    const float top = e[0];
    ls_step(&cfg, &st, 1, 0, 1.0f / 60.0f, 0, 1, b, e);
    CHECK(e[0] == 0.0f, "a target stops it");
    ls_step(&cfg, &st, 1, 0, 1.0f / 60.0f, 0, 0, b, e);
    CHECK(NEAR(top, 220.0f / 60.0f, 1e-3f) && e[0] < 0.05f * top, "and it builds up again: %.3f of %.3f", e[0], top);

    /* Every level, bad configuration and bad input */
    for (int level = -3; level < LS_LEVELS + 3; ++level)
        for (int aim = 0; aim < 2; ++aim) {
            ls_cfg c = {level, level & 1 ? NAN : 5.0f, level & 1 ? -1.0f : NAN};
            const turn t = push(c, 1.0f, 0.5f, 60.0f, 2.0f, aim, 0);
            CHECK(isfinite(t.base[0]) && isfinite(t.extra[0]) && t.base[0] > 0.0f && t.base[0] <= 1001.0f, "level %d: %f", level, t.base[0]);
        }
    const float bad[] = {0.0f, -1.0f, NAN, INFINITY};
    for (int i = 0; i < 4; ++i) {
        ls_step(&cfg, &st, 1, 0, bad[i], 0, 0, b, e);
        CHECK(b[0] == 0.0f && e[0] == 0.0f, "dt %f", bad[i]);
    }
    ls_step(&cfg, &st, NAN, 1, 0.01f, 0, 0, b, e);
    CHECK(b[0] == 0.0f && b[1] == 0.0f, "stick that is not a number");
    printf("look_stick: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
