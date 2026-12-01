#include "zoom_sens.h"

#include <math.h>
#include <stdio.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (cond) {                                                      \
            g_pass++;                                                    \
        } else {                                                         \
            g_fail++;                                                    \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
        }                                                                \
    } while (0)

static int nearf(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static void test_true_magnification(void) {
    float hip = 75.0f;
    float f1 = zs_magnified_fov(hip, 2.0f, 0.0f);
    float f2 = zs_magnified_fov(hip, 2.0f, 1.0f);
    float f5 = zs_magnified_fov(hip, 5.0f, 1.0f);

    CHECK(nearf(f1, hip, 1e-4f), "ads_blend=0 preserves hip FOV");
    CHECK(nearf(zs_effective_magnification(f2, hip), 2.0f, 1e-4f),
          "2x zoom achieves exact 2.0x tan-ratio magnification");
    CHECK(nearf(zs_effective_magnification(f5, hip), 5.0f, 1e-4f),
          "5x zoom achieves exact 5.0x tan-ratio magnification");

    /* True 2x at 75 deg vfov is ~41.98 deg, noticeably wider than naive 75/2 = 37.5 deg */
    CHECK(f2 > 41.5f && f2 < 42.5f, "true 2x at 75 deg vfov is ~41.98 deg (not naive 37.5 deg)");
    CHECK(f5 > 17.0f && f5 < 18.0f, "true 5x at 75 deg vfov is ~17.46 deg (not naive 15.0 deg)");

    /* Monotonicity & tangent-space linearity across mid-transition blend */
    float prev = hip;
    for (int i = 1; i <= 10; ++i) {
        float b = (float)i / 10.0f;
        float cur = zs_magnified_fov(hip, 5.0f, b);
        CHECK(cur < prev, "magnified FOV decreases monotonically as ads_blend increases");
        float expected_k = 1.0f + (1.0f / 5.0f - 1.0f) * b;
        float got_k = zs_focal_scale(cur, hip);
        CHECK(nearf(got_k, expected_k, 1e-4f),
              "tangent-space blend makes focal-length scale linear in ads_blend");
        prev = cur;
    }
}

static void test_focal_length_and_axis_invariance(void) {
    float hip_v = 75.0f;
    float aspect = 16.0f / 9.0f;
    float hip_h = ZS_RAD2DEG(2.0f * atanf(tanf(ZS_DEG2RAD(hip_v * 0.5f)) * aspect));

    float zoom_v = zs_magnified_fov(hip_v, 2.0f, 1.0f);
    float zoom_h = zs_magnified_fov(hip_h, 2.0f, 1.0f);

    float kv = zs_focal_scale(zoom_v, hip_v);
    float kh = zs_focal_scale(zoom_h, hip_h);
    CHECK(nearf(kv, 0.5f, 1e-4f), "focal-length scale at 2x zoom is exactly 0.5");
    CHECK(nearf(kv, kh, 1e-4f), "0% monitor-distance scale is identical for vertical and horizontal FOV");

    float zoom_5x = zs_magnified_fov(hip_v, 5.0f, 1.0f);
    CHECK(nearf(zs_sens_scale(zoom_5x, hip_v, 0.0f), 0.2f, 1e-4f),
          "focal-length scale at 5x zoom is exactly 0.2");
    CHECK(nearf(zs_sens_scale(hip_v, hip_v, 0.0f), 1.0f, 1e-5f),
          "scale at hip FOV is 1.0");
}

static void test_monitor_distance_coeff(void) {
    float hip = 75.0f;
    float z5 = zs_magnified_fov(hip, 5.0f, 1.0f);

    float k0   = zs_sens_scale(z5, hip, 0.0f);
    float k100 = zs_sens_scale(z5, hip, 1.0f);
    float k133 = zs_sens_scale(z5, hip, 1.333333f);

    /* Higher MD coefficient yields slightly faster sensitivity than 0% focal-length */
    CHECK(k0 < k100 && k100 < k133 && k133 < 1.0f,
          "monitor-distance scale increases smoothly with coefficient c while staying < 1.0");
    /* Continuity as c -> 0+ */
    float k_tiny = zs_sens_scale(z5, hip, 1e-3f);
    CHECK(nearf(k_tiny, k0, 1e-4f), "md_coeff -> 0+ converges continuously to focal-length scale");
    /* Identity at hip for any c */
    CHECK(nearf(zs_sens_scale(hip, hip, 1.3333f), 1.0f, 1e-5f),
          "scale at hip FOV is 1.0 for any md_coeff");
}

static void test_edge_and_nan_guards(void) {
    float nan_v = 0.0f / 0.0f;
    float f = zs_magnified_fov(nan_v, nan_v, nan_v);
    float k = zs_sens_scale(nan_v, nan_v, nan_v);
    CHECK(isfinite(f) && f >= 1.0f && f <= 175.0f, "NaN inputs to zs_magnified_fov stay finite and clamped");
    CHECK(isfinite(k) && k > 0.0f, "NaN inputs to zs_sens_scale stay finite and positive");
    CHECK(nearf(zs_magnified_fov(70.0f, 0.5f, 1.0f), 70.0f, 1e-4f),
          "magnification < 1 clamps safely to 1.0 (no zoom-out inversion)");
    CHECK(nearf(zs_magnified_fov(70.0f, 2.0f, -0.5f), 70.0f, 1e-4f),
          "negative ads_blend clamps to 0");
    CHECK(nearf(zs_magnified_fov(70.0f, 2.0f, 2.5f), zs_magnified_fov(70.0f, 2.0f, 1.0f), 1e-4f),
          "ads_blend > 1 clamps to 1");
}

int main(void) {
    test_true_magnification();
    test_focal_length_and_axis_invariance();
    test_monitor_distance_coeff();
    test_edge_and_nan_guards();

    if (g_fail == 0) {
        printf("zoom_sens tests: ALL PASSED (%d assertions)\n", g_pass);
        return 0;
    }
    fprintf(stderr, "zoom_sens tests: %d passed, %d FAILED\n", g_pass, g_fail);
    return 1;
}
