/* Unit tests for smart_lock. Exits non-zero when a check fails. */
#include "smart_lock.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))
#define DEG (3.14159265358979f / 180.0f)

static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
static sl_cfg cfg; /* inches: x right, y forward, z up */

/* A pilot-sized box whose center is `yaw` degrees right and `dist` away */
static sl_target pilot(int id, float dist, float yaw) {
    sl_target t = {.id = id, .visible = 1, .max_health = 100.0f, .box_half = {16.0f, 16.0f, 36.0f}};
    t.box_center[0] = t.lock_point[0] = dist * sinf(yaw * DEG);
    t.box_center[1] = t.lock_point[1] = dist * cosf(yaw * DEG);
    t.lock_point[2] = 12.0f;
    return t;
}

static sl_input look(float fps) {
    return (sl_input){.dt_sec = 1.0f / fps, .searching = 1, .view = {.forward = {0, 1, 0}, .right = {1, 0, 0}, .up = {0, 0, 1}}};
}

/* Seconds until the target with this id has `locks`, or -1 */
static float time_to(sl_state *st, float fps, const sl_target *t, int n, int id, float locks, float limit) {
    const sl_input in = look(fps);
    for (int f = 1; (float)f / fps <= limit; ++f) {
        sl_step(&cfg, st, &in, t, n);
        for (int i = 0; i < st->count; ++i)
            if (st->lock[i].id == id && st->lock[i].progress >= locks - 1e-4f) return (float)f / fps;
    }
    return -1.0f;
}

static void run(sl_state *st, float fps, float sec, const sl_target *t, int n) {
    const sl_input in = look(fps);
    for (int f = 0; f < (int)lroundf(sec * fps); ++f) sl_step(&cfg, st, &in, t, n);
}

static void test_region(void) {
    CHECK(NEAR(sl_keep_angle_deg(&cfg), 15.76f, 0.02f) && NEAR(sl_start_angle_deg(&cfg), 13.4f, 0.02f), "circle %.2f / %.2f", sl_keep_angle_deg(&cfg), sl_start_angle_deg(&cfg));
    /* The nearest edge of the box counts: at 500 units its side is about 1.8 degrees from its center */
    const float edges[4] = {15.0f, 15.8f, 17.0f, 18.3f};
    for (int i = 0; i < 4; ++i) {
        sl_state st = {0};
        sl_target t = pilot(1, 500.0f, edges[i]);
        run(&st, 60.0f, 0.1f, &t, 1);
        CHECK(st.count == (i == 0), "a new target %.1f degrees off: %d", edges[i], st.count);
        t = pilot(1, 500.0f, 0.0f);
        run(&st, 60.0f, 0.1f, &t, 1);
        t = pilot(1, 500.0f, edges[i]);
        run(&st, 60.0f, 0.05f, &t, 1);
        CHECK(st.count == 1 && st.lock[0].seen == (i < 3), "a held target %.1f degrees off: %d", edges[i], st.lock[0].seen);
    }
    /* Range is measured to the box, with 50 more to keep a target */
    sl_state st = {0};
    sl_target t = pilot(1, 1270.0f, 0.0f);
    run(&st, 60.0f, 0.2f, &t, 1);
    CHECK(st.count == 0, "starts out of range");
    t = pilot(1, 1260.0f, 0.0f);
    run(&st, 60.0f, 0.2f, &t, 1);
    CHECK(st.count == 1, "does not start in range");
    t = pilot(1, 1300.0f, 0.0f);
    run(&st, 60.0f, 0.1f, &t, 1);
    CHECK(st.lock[0].seen, "does not keep a target a little further");
    t = pilot(1, 1330.0f, 0.0f);
    run(&st, 60.0f, 0.1f, &t, 1);
    CHECK(!st.lock[0].seen, "keeps a target too far");
    /* Behind: gone at once */
    t = pilot(1, 500.0f, 180.0f);
    run(&st, 60.0f, 1.0f / 60.0f, &t, 1);
    CHECK(st.count == 0, "keeps a target behind");
}

static void test_times(void) {
    const float dist[4] = {40.0f, 500.0f, 900.0f, 1250.0f};
    for (int f = 0; f < 4; ++f) {
        for (int d = 0; d < 4; ++d) {
            sl_state st = {0};
            const sl_target t = pilot(3, dist[d], 0.0f);
            const float each = 0.25f + 0.2f * dist[d] / 1250.0f, frame = 1.0f / kFps[f];
            for (int k = 1; k <= 3; ++k) {
                st = (sl_state){0};
                const float sec = time_to(&st, kFps[f], &t, 1, 3, (float)k, 3.0f);
                CHECK(sec >= each * (float)k - 1e-3f && sec <= each * (float)k + frame + 1e-3f, "%d locks at %.0f took %.3f, want %.3f, %.0f fps", k, dist[d], sec, each * (float)k, kFps[f]);
            }
            run(&st, kFps[f], 1.0f, &t, 1);
            CHECK(st.lock[0].progress == 3.0f && sl_shots(&cfg, &st) == 3, "a pilot takes 3 locks");
        }
        /* The same progress at the same moment */
        sl_state st = {0};
        const sl_target t = pilot(3, 500.0f, 0.0f);
        run(&st, kFps[f], 0.5f, &t, 1);
        CHECK(NEAR(st.lock[0].progress, 0.5f / 0.33f, 1e-3f), "%.4f locks after 0.5 s at %.0f fps", st.lock[0].progress, kFps[f]);
    }
    CHECK(sl_locks_needed(&cfg, 100, 0) == 3 && sl_locks_needed(&cfg, 100, 1) == 2 && sl_locks_needed(&cfg, 80, 0) == 2 &&
          sl_locks_needed(&cfg, 5000, 0) == 12 && sl_locks_needed(&cfg, 0, 0) == 1, "locks needed");
    /* A wall in between: nothing */
    sl_state st = {0};
    sl_target t = pilot(3, 500.0f, 0.0f);
    t.visible = 0;
    run(&st, 60.0f, 2.0f, &t, 1);
    CHECK(st.count == 0 && sl_shots(&cfg, &st) == 0, "locks through a wall");
}

static void test_loss(void) {
    for (int f = 0; f < 4; ++f) {
        sl_state st = {0};
        sl_target t = pilot(3, 500.0f, 0.0f);
        run(&st, kFps[f], 1.2f, &t, 1);
        t.visible = 0;
        run(&st, kFps[f], 0.1f, &t, 1);
        CHECK(st.lock[0].progress == 3.0f && !st.lock[0].seen, "held for a moment");
        run(&st, kFps[f], 0.2f, &t, 1); /* 0.15 s into the drain, which takes 0.37 s */
        CHECK(NEAR(st.lock[0].progress, 3.0f * (1.0f - 0.15f / 0.37f), 0.01f), "drained to %.3f at %.0f fps", st.lock[0].progress, kFps[f]);
        const float left = st.lock[0].progress;
        t.visible = 1;
        run(&st, kFps[f], 0.1f, &t, 1);
        CHECK(NEAR(st.lock[0].progress, left + 0.1f / 0.33f, 0.01f), "carries on when seen again");
        t.visible = 0;
        run(&st, kFps[f], 0.7f, &t, 1);
        CHECK(st.count == 0, "gone in the end");
    }
    /* A waiting trigger keeps a finished lock; a target that is no longer there is dropped */
    sl_state st = {0};
    sl_target t = pilot(3, 500.0f, 0.0f);
    run(&st, 60.0f, 1.2f, &t, 1);
    t.visible = 0;
    sl_input in = look(60.0f);
    in.trigger_waiting = 1;
    for (int i = 0; i < 60; ++i) sl_step(&cfg, &st, &in, &t, 1);
    CHECK(st.count == 1 && st.lock[0].progress == 3.0f, "a waiting trigger keeps the lock");
    sl_step(&cfg, &st, &in, &t, 0);
    CHECK(st.count == 0, "dead target dropped");
    t.visible = 1;
    run(&st, 60.0f, 1.2f, &t, 1);
    in.searching = 0;
    sl_step(&cfg, &st, &in, &t, 1);
    CHECK(st.count == 0, "a reload clears");
}

static void test_several(void) {
    for (int f = 0; f < 4; ++f) {
        sl_state st = {0};
        const sl_target t[3] = {pilot(7, 500.0f, 6.0f), pilot(8, 500.0f, 0.0f), pilot(9, 500.0f, -9.0f)};
        run(&st, kFps[f], 0.5f, t, 3); /* starts 0.1 s apart, nearest to the crosshair first */
        CHECK(st.count == 3 && st.lock[0].id == 8 && st.lock[1].id == 7 && st.lock[2].id == 9, "order");
        for (int i = 0; i < 3; ++i) CHECK(NEAR(st.lock[i].progress, (0.5f - 0.1f * (float)i) / 0.33f, 0.02f), "target %d has %.3f at %.0f fps", i, st.lock[i].progress, kFps[f]);
        CHECK(sl_shots(&cfg, &st) == 1 + 1 + 0, "only whole locks: %d", sl_shots(&cfg, &st));
        run(&st, kFps[f], 0.9f, t, 3);
        CHECK(sl_begin_burst(&cfg, &st) == 9, "burst of %d", st.burst_count);
        const int want[9] = {8, 8, 8, 7, 7, 7, 9, 9, 9};
        for (int i = 0; i < 9; ++i) CHECK(sl_burst_target(&st, i) == want[i], "shot %d goes to %d", i, sl_burst_target(&st, i));
        CHECK(sl_burst_target(&st, 9) == -1 && sl_burst_target(&st, -1) == -1, "outside the burst");
        run(&st, kFps[f], 0.2f, t, 0);
        CHECK(sl_burst_target(&st, 8) == 9, "the burst is written down");
        sl_clear(&st);
        CHECK(sl_shots(&cfg, &st) == 0 && sl_burst_target(&st, 0) == -1, "cleared");
    }
    /* Finished ones come first, wherever the crosshair is */
    sl_state st = {0};
    sl_target t[8];
    t[0] = pilot(1, 500.0f, 9.0f);
    run(&st, 60.0f, 1.2f, t, 1);
    t[1] = pilot(2, 300.0f, 0.0f);
    run(&st, 60.0f, 0.6f, t, 2);
    CHECK(st.lock[0].id == 1 && st.lock[1].id == 2, "finished first");
    /* Many: five charge at a time, 12 shots at most */
    st = (sl_state){0};
    for (int i = 0; i < 8; ++i) t[i] = pilot(i, 600.0f, (float)(i * 3 - 10));
    run(&st, 60.0f, 0.65f, t, 8);
    CHECK(st.count == 5, "%d charge at once", st.count);
    run(&st, 60.0f, 3.0f, t, 8);
    CHECK(st.count == 8 && sl_begin_burst(&cfg, &st) == 12, "burst of %d from %d", st.burst_count, st.count);
}

static void test_bad_input(void) {
    sl_state st = {0};
    sl_target t = pilot(3, 500.0f, 0.0f);
    run(&st, 60.0f, 0.5f, &t, 1);
    const sl_state was = st;
    sl_input in = look(60.0f);
    in.dt_sec = 0.0f;
    sl_step(&cfg, &st, &in, &t, 1);
    in.dt_sec = NAN;
    sl_step(&cfg, &st, &in, &t, 1);
    CHECK(memcmp(&st, &was, sizeof(st)) == 0, "a pause changes nothing");
    in.dt_sec = 1.0f / 60.0f;
    t.box_center[0] = NAN;
    sl_step(&cfg, &st, &in, &t, 1);
    CHECK(st.count == 0, "a broken target is ignored");
}

/* Every setting at both ends and at random, also while locks run */
static void test_settings(void) {
    const sl_cfg game = cfg;
    for (int i = 0; i < SLS_COUNT; ++i) {
        const sl_setting *s = sl_info(i);
        const float def = sl_get(&game, i, 1.0f);
        CHECK(s && s->hi > s->lo && def >= s->lo && def <= s->hi, "setting %d: %f", i, def);
        CHECK(!sl_set(&cfg, i, NAN, 1.0f) && memcmp(&cfg, &game, sizeof(cfg)) == 0, "%s took a NaN", s->key);
        CHECK(sl_set(&cfg, i, 1e9f, 1.0f) && NEAR(sl_get(&cfg, i, 1.0f), s->hi, 1e-3f * s->hi), "%s high", s->key);
        CHECK(sl_set(&cfg, i, -1e9f, 1.0f) && NEAR(sl_get(&cfg, i, 1.0f), s->lo, 1e-3f), "%s low", s->key);
        cfg = game;
    }
    CHECK(sl_info(-1) == NULL && sl_info(SLS_COUNT) == NULL && !sl_set(&cfg, SLS_COUNT, 1.0f, 1.0f), "bad ids");

    for (int f = 0; f < 4; f += 3)
        for (int i = -1; i < SLS_COUNT; ++i)
            for (int end = 0; end < 2; ++end) {
                cfg = game;
                for (int k = 0; k < SLS_COUNT; ++k) if (i < 0 || i == k) sl_set(&cfg, k, end ? sl_info(k)->hi : sl_info(k)->lo, 1.0f);
                sl_target t[10];
                for (int k = 0; k < 10; ++k) t[k] = pilot(k, 150.0f, -9.0f + 2.0f * (float)k);
                sl_state st = {0};
                const float need = (float)sl_locks_needed(&cfg, 100.0f, 0);
                int bad = 0, shots = 0;
                const sl_input in = look(kFps[f]);
                for (int n = 0; n < (int)(40.0f * kFps[f]); ++n) {
                    sl_step(&cfg, &st, &in, t, 10);
                    for (int k = 0; k < st.count; ++k) bad += !isfinite(st.lock[k].progress) || st.lock[k].progress < 0.0f || st.lock[k].progress > need;
                    shots = sl_shots(&cfg, &st);
                    bad += shots > cfg.max_burst || shots < 0;
                }
                CHECK(bad == 0 && shots > 0, "%s %s: %d bad, %d shots", i < 0 ? "all" : sl_info(i)->key, end ? "high" : "low", bad, shots);
            }

    /* Fewer locks asked for in the middle: never more shots than that */
    cfg = game;
    sl_set(&cfg, SLS_LOCKS, 6.0f, 1.0f);
    sl_target one = pilot(1, 200.0f, 0.0f);
    sl_state st = {0};
    CHECK(time_to(&st, 60.0f, &one, 1, 1, 6.0f, 5.0f) > 0.0f && sl_shots(&cfg, &st) == 6, "six locks: %d", sl_shots(&cfg, &st));
    sl_set(&cfg, SLS_LOCKS, 2.0f, 1.0f);
    one.visible = 0;
    run(&st, 60.0f, 1.0f / 60.0f, &one, 1);
    CHECK(sl_shots(&cfg, &st) == 2 && sl_begin_burst(&cfg, &st) == 2, "down to two: %d", sl_shots(&cfg, &st));
    unsigned r = 9;
    one.visible = 1;
    for (int n = 0; n < 3000; ++n) {
        r = r * 1664525u + 1013904223u;
        const int id = (int)((r >> 8) % SLS_COUNT);
        sl_set(&cfg, id, sl_info(id)->lo + (sl_info(id)->hi - sl_info(id)->lo) * (float)(r >> 24) / 255.0f, 1.0f);
        run(&st, 60.0f, 1.0f / 60.0f, &one, 1);
        CHECK(sl_shots(&cfg, &st) <= sl_locks_needed(&cfg, 100.0f, 0) && sl_shots(&cfg, &st) <= SL_MAX_BURST, "random changes");
    }
    cfg = game;
    CHECK(time_to(&st, 60.0f, &one, 1, 1, 3.0f, 3.0f) > 0.0f, "and it still locks afterwards");
}

int main(void) {
    sl_cfg_smart_pistol(&cfg, 1.0f);
    test_region();
    test_times();
    test_loss();
    test_several();
    test_bad_input();
    test_settings();
    printf("smart_lock: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
