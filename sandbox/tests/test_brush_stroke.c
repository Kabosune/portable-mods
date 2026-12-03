/* Unit tests for the Brush Stroke tracking path (pure C11). */
#include "brush_stroke.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);                  \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

#define DT      (1.0 / 240.0)
#define FRAME   (1.0 / 60.0)

static float hypotf2(float a, float b) { return sqrtf(a * a + b * b); }

static void make_params(bs_params_t* p, float speed, float yaw_amp, float pitch_amp, float smooth, uint32_t seed) {
    bs_params_default(p);
    p->min_speed_pct = 30.0f + (float)(seed % 7) * 10.0f; /* 30..90 % */
    p->peak_speed_deg_s = speed;
    p->yaw_amp_deg = yaw_amp;
    p->pitch_amp_deg = pitch_amp;
    p->smoothness = smooth;
    p->seed = seed;
}

/* Range, analytic caps and finite-difference caps over a long run. */
static void check_bounds(const bs_params_t* in, int strict_pace) {
    bs_path_t path;
    bs_path_init(&path, in);
    const bs_params_t* p = &path.params;

    CHECK(path.speed_bound <= p->peak_speed_deg_s + 1e-3f, "speed_bound %.3f > cap %.3f", path.speed_bound, p->peak_speed_deg_s);
    CHECK(path.accel_bound <= path.accel_cap + 1e-3f, "accel_bound %.3f > cap %.3f", path.accel_bound, path.accel_cap);

    float max_v = 0.0f, max_a = 0.0f, max_fd_v = 0.0f, max_fd_a = 0.0f, max_abs_yaw = 0.0f;
    float min_v = 1e9f, min_fd_v = 1e9f;
    float min_p = 1e9f, max_p = -1e9f;
    double sum_v = 0.0;
    int n = 0;
    bs_sample_t prev;
    bs_path_eval(&path, 0.0, &prev);
    const double run_s = strict_pace ? 300.0 : 60.0;
    for (double t = DT; t <= run_s; t += DT) {
        bs_sample_t s;
        bs_path_eval(&path, t, &s);
        const float v = hypotf2(s.vel_yaw, s.vel_pitch);
        const float a = hypotf2(s.acc_yaw, s.acc_pitch);
        const float fd_v = hypotf2(s.yaw_deg - prev.yaw_deg, s.pitch_deg - prev.pitch_deg) / (float)DT;
        const float fd_a = hypotf2(s.vel_yaw - prev.vel_yaw, s.vel_pitch - prev.vel_pitch) / (float)DT;
        if (v > max_v) max_v = v;
        if (a > max_a) max_a = a;
        if (fd_v > max_fd_v) max_fd_v = fd_v;
        if (fd_a > max_fd_a) max_fd_a = fd_a;
        if (v < min_v) min_v = v;
        if (fd_v < min_fd_v) min_fd_v = fd_v;
        if (fabsf(s.yaw_deg) > max_abs_yaw) max_abs_yaw = fabsf(s.yaw_deg);
        if (s.pitch_deg < min_p) min_p = s.pitch_deg;
        if (s.pitch_deg > max_p) max_p = s.pitch_deg;
        sum_v += v;
        n++;
        prev = s;
    }
    const float cap_v = p->peak_speed_deg_s * 1.001f;
    const float cap_a = path.accel_cap * 1.001f;
    CHECK(max_v <= cap_v, "seed %u: analytic speed %.2f > cap %.2f", p->seed, max_v, p->peak_speed_deg_s);
    CHECK(max_fd_v <= cap_v, "seed %u: frame speed %.2f > cap %.2f", p->seed, max_fd_v, p->peak_speed_deg_s);
    /* Never crawls: speed stays at or above the floor for the whole run (no warmup needed). */
    CHECK(min_v >= path.min_speed * 0.999f, "seed %u: speed dropped to %.2f < floor %.2f", p->seed, min_v, path.min_speed);
    CHECK(min_fd_v >= path.min_speed * 0.99f, "seed %u: frame speed dropped to %.2f < floor %.2f", p->seed, min_fd_v, path.min_speed);
    CHECK(path.min_speed >= p->peak_speed_deg_s * p->min_speed_pct * 0.01f * 0.999f, "seed %u: floor %.2f", p->seed, path.min_speed);
    CHECK(max_a <= cap_a, "seed %u: analytic accel %.2f > cap %.2f", p->seed, max_a, path.accel_cap);
    CHECK(max_fd_a <= cap_a, "seed %u: frame accel %.2f > cap %.2f", p->seed, max_fd_a, path.accel_cap);
    CHECK(max_abs_yaw <= p->yaw_amp_deg + 1e-3f, "seed %u: |yaw| %.2f > amp %.2f", p->seed, max_abs_yaw, p->yaw_amp_deg);
    CHECK(min_p >= p->center_pitch_deg - p->pitch_amp_deg - 1e-3f, "seed %u: pitch %.2f below band", p->seed, min_p);
    CHECK(max_p <= p->center_pitch_deg + p->pitch_amp_deg + 1e-3f, "seed %u: pitch %.2f above band", p->seed, max_p);
    CHECK(min_p >= -BS_PITCH_LIMIT && max_p <= BS_PITCH_LIMIT, "seed %u: pitch left +/-%.0f", p->seed, BS_PITCH_LIMIT);
    /* It must actually be a drill: sweeps most of the arc and keeps moving at a useful pace. */
    CHECK(max_abs_yaw >= 0.5f * p->yaw_amp_deg, "seed %u: yaw only reached %.1f of %.1f", p->seed, max_abs_yaw, p->yaw_amp_deg);
    CHECK(max_p - min_p >= (strict_pace ? 0.6f : 0.4f) * p->pitch_amp_deg, "seed %u: pitch span only %.1f", p->seed, max_p - min_p);
    /* Default-like configs cruise near peak; tiny/fast configs spend more time easing into U-turns. */
    const float range = p->peak_speed_deg_s - path.min_speed;
    CHECK(sum_v / n >= (strict_pace ? 0.5 * p->peak_speed_deg_s : path.min_speed + 0.05 * range), "seed %u: mean speed %.1f too slow vs cap %.1f", p->seed, sum_v / n, p->peak_speed_deg_s);
    CHECK(max_v >= (strict_pace ? 0.9f * p->peak_speed_deg_s : path.min_speed + 0.2f * range), "seed %u: peak speed %.1f far under cap %.1f", p->seed, max_v, p->peak_speed_deg_s);
}

static void test_bounds_many_configs(void) {
    printf("test_bounds_many_configs\n");
    bs_params_t p;
    bs_params_default(&p);
    check_bounds(&p, 1);
    const float speeds[] = {10.0f, 45.0f, 120.0f};
    const float yaw_amps[] = {15.0f, 60.0f, 100.0f};
    const float pitch_amps[] = {4.0f, 12.0f, 25.0f};
    const float smooths[] = {0.0f, 0.6f, 1.0f};
    uint32_t seed = 1;
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            for (int c = 0; c < 3; ++c)
                for (int d = 0; d < 3; ++d) {
                    make_params(&p, speeds[a], yaw_amps[b], pitch_amps[c], smooths[d], seed++);
                    check_bounds(&p, 0);
                }
}

/* No large per-frame jumps in position, and heading turns gradually (no instant reversals). */
static void test_continuity(void) {
    printf("test_continuity\n");
    for (uint32_t seed = 100; seed < 140; ++seed) {
        bs_params_t p;
        make_params(&p, 45.0f, 60.0f, 12.0f, (float)(seed % 5) * 0.25f, seed);
        bs_path_t path;
        bs_path_init(&path, &p);
        bs_sample_t prev;
        bs_path_eval(&path, 0.0, &prev);
        float max_jump = 0.0f, max_turn_excess = 0.0f, max_turn_deg = 0.0f;
        for (double t = FRAME; t <= 120.0; t += FRAME) {
            bs_sample_t s;
            bs_path_eval(&path, t, &s);
            const float jump = hypotf2(s.yaw_deg - prev.yaw_deg, s.pitch_deg - prev.pitch_deg);
            if (jump > max_jump) max_jump = jump;
            const float v0 = hypotf2(prev.vel_yaw, prev.vel_pitch);
            const float v1 = hypotf2(s.vel_yaw, s.vel_pitch);
            if (v0 > 0.25f * p.peak_speed_deg_s && v1 > 0.25f * p.peak_speed_deg_s) {
                const float cr = prev.vel_yaw * s.vel_pitch - prev.vel_pitch * s.vel_yaw;
                const float dt = prev.vel_yaw * s.vel_yaw + prev.vel_pitch * s.vel_pitch;
                const float turn = fabsf(atan2f(cr, dt));
                /* Curvature bound: heading rate <= a_cap / v. */
                const float allowed = path.accel_cap * (float)FRAME / fminf(v0, v1) * 1.05f + 1e-4f;
                if (turn - allowed > max_turn_excess) max_turn_excess = turn - allowed;
                if (turn * 57.29578f > max_turn_deg) max_turn_deg = turn * 57.29578f;
            }
            prev = s;
        }
        CHECK(max_jump <= p.peak_speed_deg_s * (float)FRAME * 1.001f, "seed %u: frame jump %.3f deg", seed, max_jump);
        CHECK(max_turn_excess <= 0.0f, "seed %u: heading turned %.4f rad faster than curvature cap", seed, max_turn_excess);
        CHECK(max_turn_deg < 20.0f, "seed %u: %.1f deg heading change in one frame", seed, max_turn_deg);
    }
}

static void test_determinism(void) {
    printf("test_determinism\n");
    bs_params_t p;
    bs_params_default(&p);
    p.seed = 987654u;
    bs_path_t a, b, c;
    bs_path_init(&a, &p);
    bs_path_init(&b, &p);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0, "same params produced different paths");
    /* Rewinding (earlier t) replays the identical run. */
    bs_sample_t r0, r1;
    bs_path_eval(&a, 17.25, &r0);
    bs_path_eval(&a, 2.0, &r1);
    bs_path_eval(&a, 17.25, &r1);
    CHECK(memcmp(&r0, &r1, sizeof(r0)) == 0, "rewind replay diverged");
    bs_path_init(&a, &p);
    int same = 1;
    for (double t = 0.0; t <= 120.0; t += 0.37) {
        bs_sample_t sa, sb;
        bs_path_eval(&a, t, &sa);
        bs_path_eval(&b, t, &sb);
        if (memcmp(&sa, &sb, sizeof(sa)) != 0) same = 0;
    }
    CHECK(same, "same seed diverged");

    p.seed = 987655u;
    bs_path_init(&c, &p);
    float max_diff = 0.0f;
    for (double t = 0.0; t <= 60.0; t += 0.5) {
        bs_sample_t sa, sc;
        bs_path_eval(&a, t, &sa);
        bs_path_eval(&c, t, &sc);
        const float d = hypotf2(sa.yaw_deg - sc.yaw_deg, sa.pitch_deg - sc.pitch_deg);
        if (d > max_diff) max_diff = d;
    }
    CHECK(max_diff > 5.0f, "different seeds gave near-identical paths (max diff %.2f)", max_diff);
}

/* The stroke shouldn't be a single closed loop: no 20 s stretch replays an earlier one. */
static void test_not_single_loop(void) {
    printf("test_not_single_loop\n");
    bs_params_t p;
    bs_params_default(&p);
    bs_path_t path;
    bs_path_init(&path, &p);
    enum { N = 1200 }; /* 120 s at 10 Hz */
    static float yv[N], pv[N];
    for (int i = 0; i < N; ++i) {
        bs_sample_t s;
        bs_path_eval(&path, i * 0.1, &s);
        yv[i] = s.yaw_deg;
        pv[i] = s.pitch_deg;
    }
    float min_dev = 1e9f;
    for (int lag = 20; lag <= 1000; lag += 5) {
        for (int st = 0; st + lag + 200 <= N; st += 50) {
            float dev = 0.0f;
            for (int k = 0; k < 200; ++k) {
                const float d = hypotf2(yv[st + k] - yv[st + lag + k], pv[st + k] - pv[st + lag + k]);
                if (d > dev) dev = d;
            }
            if (dev < min_dev) min_dev = dev;
        }
    }
    CHECK(min_dev > 2.0f, "a 20 s stretch nearly repeats (max deviation %.2f deg)", min_dev);
}

static void test_starts_near_forward(void) {
    printf("test_starts_near_forward\n");
    for (uint32_t seed = 0; seed < 64; ++seed) {
        bs_params_t p;
        bs_params_default(&p);
        p.seed = seed;
        bs_path_t path;
        bs_path_init(&path, &p);
        bs_sample_t s;
        bs_path_eval(&path, 0.0, &s);
        CHECK(s.yaw_deg == 0.0f && s.pitch_deg == p.center_pitch_deg, "seed %u: start %.1f/%.1f", seed, s.yaw_deg, s.pitch_deg);
        CHECK(hypotf2(s.vel_yaw, s.vel_pitch) >= path.min_speed * 0.999f, "seed %u: starts below floor", seed);
    }
}

static void test_sanitize(void) {
    printf("test_sanitize\n");
    bs_params_t p;
    bs_params_default(&p);
    p.peak_speed_deg_s = NAN;
    p.yaw_amp_deg = -5.0f;
    p.min_speed_pct = 200.0f;
    p.pitch_amp_deg = 500.0f;
    p.center_pitch_deg = 40.0f;
    p.smoothness = 3.0f;
    bs_params_sanitize(&p);
    CHECK(p.peak_speed_deg_s == 45.0f, "NaN speed -> %.2f", p.peak_speed_deg_s);
    CHECK(p.yaw_amp_deg == BS_YAW_AMP_MIN, "yaw amp %.2f", p.yaw_amp_deg);
    CHECK(p.pitch_amp_deg == BS_PITCH_AMP_MAX, "pitch amp %.2f", p.pitch_amp_deg);
    CHECK(p.center_pitch_deg + p.pitch_amp_deg <= BS_PITCH_LIMIT, "pitch band top %.2f", p.center_pitch_deg + p.pitch_amp_deg);
    CHECK(p.smoothness == 1.0f, "smoothness %.2f", p.smoothness);
    CHECK(p.min_speed_pct == BS_MIN_SPEED_PCT_MAX, "min speed pct %.2f", p.min_speed_pct);

    /* Smoother => lower accel cap at the same speed (wide band so the U-turn radius isn't room-limited). */
    bs_params_t a, b;
    bs_params_default(&a);
    bs_params_default(&b);
    a.smoothness = 0.0f;
    b.smoothness = 1.0f;
    a.pitch_amp_deg = b.pitch_amp_deg = 25.0f;
    CHECK(bs_accel_cap(&b) < bs_accel_cap(&a), "smoothness did not lower accel cap");

    /* Negative time clamps to the start instead of extrapolating. */
    bs_path_t path;
    bs_path_init(&path, &a);
    bs_sample_t s0, sn;
    bs_path_eval(&path, 0.0, &s0);
    bs_path_eval(&path, -3.0, &sn);
    CHECK(memcmp(&s0, &sn, sizeof(s0)) == 0, "negative t not clamped");
}

int main(void) {
    printf("=== test_brush_stroke ===\n");
    test_bounds_many_configs();
    test_continuity();
    test_determinism();
    test_not_single_loop();
    test_starts_near_forward();
    test_sanitize();
    printf("%d checks, %d failures\n", g_checks, g_failures);
    if (g_failures) {
        printf("FAILED\n");
        return 1;
    }
    printf("ALL PASSED\n");
    return 0;
}
