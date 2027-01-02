/*
 * test_weighty_aim.c - Standalone pure-C11 unit tests for weighty_aim.
 */

#include "weighty_aim.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static int approx(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static void test_curves_and_bezier(void) {
    wa_stick_cfg_t cfg;
    wa_stick_cfg_defaults(&cfg);

    /* Classic is default and passes deflection * sensitivity */
    CHECK(cfg.curve == WA_CURVE_CLASSIC, "Default curve is Classic");
    CHECK(approx(wa_curve_output(&cfg, 0.5f), 0.5f, 1e-4f), "Classic at 0.5 with sens 1.0");
    cfg.sensitivity = 1.5f;
    CHECK(approx(wa_curve_output(&cfg, 0.5f), 0.75f, 1e-4f), "Classic still applies sensitivity");

    /* Linear, Steady (n^1.5), and Balanced (cubic Bezier 0.16, 0.00, 1.00, 0.84: ease-in with a steep edge) */
    cfg.sensitivity = 1.0f;
    cfg.inner_deadzone = 0.0f;
    cfg.outer_deadzone = 1.0f;
    cfg.curve = WA_CURVE_LINEAR;
    CHECK(approx(wa_curve_output(&cfg, 0.25f), 0.25f, 1e-4f), "Linear curve output");

    cfg.curve = WA_CURVE_STEADY;
    CHECK(strcmp(wa_curve_name(WA_CURVE_STEADY), "Steady") == 0, "Steady curve name");
    CHECK(!wa_is_custom_curve(WA_CURVE_STEADY), "Steady is a built-in curve");
    CHECK(approx(wa_curve_output(&cfg, 0.25f), 0.125f, 1e-4f), "Steady curve is n^1.5 (0.25^1.5 = 0.125)");
    CHECK(approx(wa_curve_output(&cfg, 1.0f), 1.0f, 1e-5f), "Steady curve reaches 1.0 at full deflection");

    cfg.curve = WA_CURVE_BALANCED;
    const float bal_pts[4] = { 0.16f, 0.00f, 1.00f, 0.84f };
    CHECK(strcmp(wa_curve_name(WA_CURVE_BALANCED), "Balanced") == 0, "Balanced curve name");
    CHECK(!wa_is_custom_curve(WA_CURVE_BALANCED), "Balanced is a built-in curve");
    CHECK(approx(wa_curve_output(&cfg, 0.0f), 0.0f, 1e-5f) && approx(wa_curve_output(&cfg, 1.0f), 1.0f, 1e-5f),
          "Balanced curve endpoints (0,0) and (1,1)");
    CHECK(approx(wa_curve_output(&cfg, 0.56f), 0.44f, 1e-4f),
          "Balanced curve passes through Bezier t=0.5 point (0.56, 0.44)");
    CHECK(approx(wa_curve_output(&cfg, 0.25f), wa_bezier_eval(bal_pts, 0.25f), 1e-5f) &&
          approx(wa_curve_output(&cfg, 0.50f), wa_bezier_eval(bal_pts, 0.50f), 1e-5f) &&
          approx(wa_curve_output(&cfg, 0.75f), wa_bezier_eval(bal_pts, 0.75f), 1e-5f),
          "Balanced curve matches cubic Bezier (0.16, 0.00, 1.00, 0.84)");

    /* Glide presets (appended after Steady so saved values keep their meaning) */
    CHECK(WA_CURVE_STEADY == 6 && WA_CURVE_GLIDE_PRECISE == 7 && WA_CURVE_GLIDE == 8 &&
          WA_CURVE_GLIDE_BALANCED == 9 && WA_CURVE_GLIDE_RESPONSIVE == 10 && WA_CURVE_COUNT == 11,
          "Glide presets are appended after Steady");
    CHECK(strcmp(wa_curve_name(WA_CURVE_GLIDE_PRECISE), "Glide Precise") == 0 &&
          strcmp(wa_curve_name(WA_CURVE_GLIDE), "Glide") == 0 &&
          strcmp(wa_curve_name(WA_CURVE_GLIDE_BALANCED), "Glide Balanced") == 0 &&
          strcmp(wa_curve_name(WA_CURVE_GLIDE_RESPONSIVE), "Glide Responsive") == 0,
          "Glide preset names");
    CHECK(!wa_is_custom_curve(WA_CURVE_GLIDE) && !wa_is_custom_curve(WA_CURVE_GLIDE_RESPONSIVE),
          "Glide presets are built-in curves");
    {
        /* Normalized curve after the deadzone rescale: n = (d - inner) / (outer - inner) */
        wa_stick_cfg_t g;
        wa_stick_cfg_defaults(&g);
        g.inner_deadzone = 0.05f;
        g.outer_deadzone = 0.95f;
        const float lo = 0.05f, span = 0.90f;
        static const float glide_n[5]   = { 0.10f, 0.25f, 0.50f, 0.75f, 0.90f };
        static const float glide_out[5] = { 0.046f, 0.136f, 0.339f, 0.616f, 0.830f };
        static const float gbal_n[5]    = { 0.10f, 0.30f, 0.50f, 0.70f, 0.90f };
        static const float gbal_out[5]  = { 0.051f, 0.194f, 0.369f, 0.575f, 0.828f };
        for (int i = 0; i < 5; ++i) {
            g.curve = WA_CURVE_GLIDE;
            CHECK(approx(wa_curve_output(&g, lo + glide_n[i] * span), glide_out[i], 0.005f),
                  "Glide preset reference values");
            g.curve = WA_CURVE_GLIDE_BALANCED;
            CHECK(approx(wa_curve_output(&g, lo + gbal_n[i] * span), gbal_out[i], 0.001f),
                  "Glide Balanced preset reference values");
        }
        static const float pts[4][4] = {
            { 0.40f, 0.16f, 0.70f, 0.40f }, { 0.30f, 0.12f, 0.70f, 0.45f },
            { 0.22f, 0.08f, 0.81f, 0.60f }, { 0.25f, 0.15f, 0.70f, 0.60f },
        };
        for (int c = 0; c < 4; ++c) {
            g.curve = (wa_curve_t)(WA_CURVE_GLIDE_PRECISE + c);
            CHECK(approx(wa_curve_output(&g, lo + 0.4f * span), wa_bezier_eval(pts[c], 0.4f), 1e-5f) &&
                  approx(wa_curve_output(&g, 1.0f), 1.0f, 1e-5f) &&
                  wa_curve_output(&g, lo + 0.02f * span) > 0.0f,
                  "Glide presets follow their Bezier points, reach 1.0, and never start flat");
        }
    }

    /* Bezier identity (0,0)-(1,1) with linear control points */
    float lin_pts[4] = { 0.25f, 0.25f, 0.75f, 0.75f };
    CHECK(approx(wa_bezier_eval(lin_pts, 0.0f), 0.0f, 1e-5f), "Bezier at 0");
    CHECK(approx(wa_bezier_eval(lin_pts, 0.5f), 0.5f, 1e-4f), "Linear Bezier at 0.5");
    CHECK(approx(wa_bezier_eval(lin_pts, 1.0f), 1.0f, 1e-5f), "Bezier at 1");

    /* New configs seed the active custom curve and all three slots with Glide */
    {
        wa_stick_cfg_t d;
        wa_stick_cfg_defaults(&d);
        static const float glide[4] = { 0.30f, 0.12f, 0.70f, 0.45f };
        int seeded = 1;
        for (int k = 0; k < 4; ++k) {
            seeded &= approx(d.bezier[k], glide[k], 1e-6f);
            for (int s = 0; s < WA_NUM_CUSTOM_CURVES; ++s) {
                seeded &= approx(d.bezier_profiles[s][k], glide[k], 1e-6f);
            }
        }
        CHECK(seeded, "Custom curve and slots default to Glide (0.30, 0.12, 0.70, 0.45)");
    }

    /* Custom slots remember independent points */
    wa_select_curve(&cfg, WA_CURVE_CUSTOM1);
    cfg.bezier[0] = 0.2f;
    cfg.bezier[1] = 0.8f;
    wa_curve_points_changed(&cfg);

    wa_select_curve(&cfg, WA_CURVE_CUSTOM2);
    CHECK(approx(cfg.bezier[0], 0.30f, 1e-5f) && approx(cfg.bezier[1], 0.12f, 1e-5f) &&
          approx(cfg.bezier[2], 0.70f, 1e-5f) && approx(cfg.bezier[3], 0.45f, 1e-5f),
          "Custom 2 retains its Glide seed points independently of Custom 1");
    cfg.bezier[0] = 0.9f;
    cfg.bezier[1] = 0.1f;
    wa_curve_points_changed(&cfg);

    wa_select_curve(&cfg, WA_CURVE_CUSTOM1);
    CHECK(approx(cfg.bezier[0], 0.2f, 1e-5f) && approx(cfg.bezier[1], 0.8f, 1e-5f),
          "Switching back to Custom 1 restores its saved points");
}

static void test_radial_deadzone_and_diagonals(void) {
    wa_stick_cfg_t cfg;
    wa_stick_state_t st;
    wa_stick_cfg_defaults(&cfg);
    wa_stick_state_init(&st);

    cfg.curve = WA_CURVE_LINEAR;
    cfg.inner_deadzone = 0.20f;
    cfg.outer_deadzone = 0.80f;
    cfg.sensitivity = 1.0f;
    cfg.vertical_sens = 1.0f;
    cfg.boost_mode = WA_BOOST_OFF;

    /* Inside inner deadzone -> zero */
    float out[2];
    wa_process_stick(&cfg, &st, 0.10f, 0.10f, 0.016f, 0, out);
    CHECK(approx(out[0], 0.0f, 1e-5f) && approx(out[1], 0.0f, 1e-5f),
          "Radial deadzone zeroes stick inside inner radius");

    /* Diagonal at 45 deg preserves exact angle (no axis-snap) */
    float d = 0.50f / sqrtf(2.0f); /* mag = 0.50, midpoint of [0.20, 0.80] -> n = 0.50 */
    wa_process_stick(&cfg, &st, d, d, 0.016f, 0, out);
    CHECK(approx(out[0], out[1], 1e-4f), "Diagonal stick output stays symmetric on 45 deg");
    CHECK(approx(hypotf(out[0], out[1]), 0.50f, 1e-3f), "Radial deadzone remaps magnitude linearly");

    /* Outer deadzone clamps to inner + 0.05 minimum */
    cfg.inner_deadzone = 0.40f;
    cfg.outer_deadzone = 0.20f;
    CHECK(approx(wa_curve_output(&cfg, 0.425f), 0.50f, 1e-3f),
          "Outer deadzone is clamped to at least inner + 0.05");
}

static void test_look_accel_ramp_decay_and_vertical(void) {
    wa_stick_cfg_t cfg;
    wa_stick_state_t st;
    wa_stick_cfg_defaults(&cfg);
    wa_stick_state_init(&st);

    cfg.curve = WA_CURVE_LINEAR;
    cfg.inner_deadzone = 0.0f;
    cfg.outer_deadzone = 1.0f;
    cfg.sensitivity = 1.0f;
    cfg.vertical_sens = 1.0f;
    cfg.boost_mode = WA_BOOST_RAMPED;
    cfg.boost_threshold = 0.9f;
    cfg.boost_delay = 0.10f;
    cfg.boost_time = 0.25f;
    cfg.boost_amount = 2.0f;
    cfg.boost_vertical = 0.35f;

    float out[2];
    /* During delay (< 0.10s), look acceleration stays 0 */
    wa_process_stick(&cfg, &st, 1.0f, 0.0f, 0.05f, 0, out);
    CHECK(approx(st.boost_level, 0.0f, 1e-4f) && approx(out[0], 1.0f, 1e-4f),
          "Ramped look acceleration waits through delay");

    /* Halfway through ramp (0.05 + 0.175 = 0.225s -> t = 0.5 -> smoothstep = 0.5) */
    wa_process_stick(&cfg, &st, 1.0f, 0.0f, 0.175f, 0, out);
    CHECK(approx(st.boost_level, 0.5f, 1e-3f) && approx(out[0], 1.5f, 1e-3f),
          "Ramped look acceleration smoothsteps at midpoint");

    /* Full ramp reached; check vertical share (0.35 of +1.0 = 1.35x) */
    wa_process_stick(&cfg, &st, 0.0f, 1.0f, 0.20f, 0, out);
    CHECK(approx(st.boost_level, 1.0f, 1e-4f), "Ramped look acceleration reaches 1.0");
    CHECK(approx(out[1], 1.35f, 1e-3f), "Vertical axis gets only boost_vertical share");

    /* Release decays over ~0.1s rather than 1 frame */
    wa_process_stick(&cfg, &st, 0.2f, 0.0f, 0.05f, 0, out);
    CHECK(approx(st.boost_level, 0.5f, 1e-3f), "Look acceleration decays smoothly over ~0.1s on release");

    /* Instant mode jumps to full immediately */
    wa_stick_state_init(&st);
    cfg.boost_mode = WA_BOOST_INSTANT;
    wa_process_stick(&cfg, &st, 1.0f, 0.0f, 0.016f, 0, out);
    CHECK(approx(st.boost_level, 1.0f, 1e-4f) && approx(out[0], 2.0f, 1e-3f),
          "Instant look acceleration reaches full amount immediately");
}

static void test_curve_graph_helper(void) {
    wa_stick_cfg_t cfg;
    wa_stick_cfg_defaults(&cfg);
    wa_select_curve(&cfg, WA_CURVE_CUSTOM1);
    cfg.sensitivity = 2.0f;
    cfg.inner_deadzone = 0.10f;
    cfg.outer_deadzone = 0.90f;

    wa_curve_graph_t g;
    wa_build_curve_graph(&cfg, 0.50f, 33, &g);

    CHECK(approx(g.y_max, 2.0f, 1e-5f), "Graph y_max scales to max(sens, 1.0)");
    CHECK(approx(g.inner_deadzone_x, 0.10f, 1e-5f), "Graph inner deadzone band");
    CHECK(approx(g.outer_deadzone_x, 0.90f, 1e-5f), "Graph outer deadzone band");
    CHECK(g.sample_count == 33, "Graph sample count matches request");
    CHECK(approx(g.curve_norm[0], 0.0f, 1e-5f) && approx(g.curve_norm[32], 1.0f, 1e-4f),
          "Graph endpoints span 0..1 normalized");
    CHECK(g.has_custom_handles == 1, "Graph exposes custom Bezier handles");
    CHECK(g.has_live_marker == 1 && approx(g.live_x, 0.50f, 1e-5f), "Graph includes live stick marker");
}

static void test_gyro_pipeline_and_calibration(void) {
    wa_gyro_cfg_t cfg;
    wa_gyro_state_t st;
    wa_gyro_cfg_defaults(&cfg);
    wa_gyro_state_init(&st);

    CHECK(approx(cfg.vertical, 0.75f, 1e-5f), "Gyro vertical (pitch) share defaults to 75% of horizontal");

    /* Initial status before any sample */
    CHECK(wa_gyro_status(&st) == WA_GYRO_STATUS_NOT_FOUND, "Status is NOT_FOUND initially");
    CHECK(strcmp(wa_gyro_status_text(&st), "No gyro found on this controller") == 0, "Exact NOT_FOUND text");

    wa_gyro_sensor_t sensor;
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[0] = 0.5f; /* constant bias */
    sensor.gyro_deg_s[1] = -1.0f;
    sensor.gyro_deg_s[2] = 0.25f;
    sensor.accel[1] = 1.0f; /* gravity along +Y (flat controller) */

    /* Menu tick detects gyro */
    wa_gyro_menu_tick(&cfg, &st, &sensor, 0.0f); /* dt=0 falls back to 1/60s */
    CHECK(wa_gyro_status(&st) == WA_GYRO_STATUS_UNCALIBRATED, "Detected gyro is UNCALIBRATED");
    CHECK(strcmp(wa_gyro_status_text(&st), "Gyro found - calibrate for best results") == 0, "Exact UNCALIBRATED text");

    /* Manual calibration over 1.5s */
    wa_gyro_start_calibration(&st);
    CHECK(wa_gyro_status(&st) == WA_GYRO_STATUS_CALIBRATING, "Status is CALIBRATING");
    CHECK(strcmp(wa_gyro_status_text(&st), "Calibrating... keep the controller still") == 0, "Exact CALIBRATING text");

    cfg.mode = WA_GYRO_ALWAYS;
    float out[2];
    for (int i = 0; i < 95; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 1.0f / 60.0f, 0, out);
        if (st.calib_time > 0.0f) {
            CHECK(out[0] == 0.0f && out[1] == 0.0f, "Gyro outputs 0 while calibrating");
        }
    }
    CHECK(wa_gyro_status(&st) == WA_GYRO_STATUS_READY, "Calibration finishes -> READY");
    CHECK(strcmp(wa_gyro_status_text(&st), "Gyro ready (calibrated)") == 0, "Exact READY text");
    CHECK(approx(st.bias[0], 0.5f, 1e-3f) && approx(st.bias[1], -1.0f, 1e-3f) && approx(st.bias[2], 0.25f, 1e-3f),
          "Manual calibration measures exact bias");

    /* Auto-calibration settles small drift after >1s still */
    wa_gyro_state_init(&st);
    sensor.gyro_deg_s[0] = 0.8f;
    sensor.gyro_deg_s[1] = 0.0f;
    sensor.gyro_deg_s[2] = 0.0f;
    for (int i = 0; i < 180; ++i) { /* 3 seconds still */
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.calibrated == 1 && st.bias[0] > 0.5f, "Auto-calibrate settles bias when held still");

    /* Local space + exact deg/s -> deg scaling + invert_y */
    wa_gyro_cfg_defaults(&cfg);
    wa_gyro_state_init(&st);
    cfg.mode = WA_GYRO_ALWAYS;
    cfg.space = WA_GYRO_SPACE_LOCAL;
    cfg.sensitivity = 2.0f;
    cfg.vertical = 0.5f;
    cfg.smoothing = 0.0f;
    cfg.tightening = 0.0f;
    cfg.accel_preset = WA_GYRO_ACCEL_NONE;
    cfg.auto_calibrate = 0;

    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[0] = 20.0f;  /* +pitch */
    sensor.gyro_deg_s[1] = -30.0f; /* turning right in SDL (-y) */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 6.0f, 1e-3f), "Local yaw: -(-30) * 2.0 * 0.1 = +6.0 deg");
    CHECK(approx(out[1], 2.0f, 1e-3f), "Local pitch: 20 * 2.0 * 0.5 * 0.1 = +2.0 deg");

    cfg.invert_y = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[1], -2.0f, 1e-3f), "Invert vertical flips pitch sign");

    /* Player space uses roll when tilted (gravity along +Z) */
    wa_gyro_state_init(&st);
    cfg.space = WA_GYRO_SPACE_PLAYER;
    cfg.invert_y = 0;
    sensor.gyro_deg_s[0] = 0.0f;
    sensor.gyro_deg_s[1] = 0.0f;
    sensor.gyro_deg_s[2] = -20.0f; /* pure roll */
    sensor.accel[0] = 0.0f;
    sensor.accel[1] = 0.0f;
    sensor.accel[2] = 1.0f; /* gravity along +Z */
    for (int i = 0; i < 30; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.02f, 0, out);
    }
    CHECK(out[0] > 0.5f, "Player space maps roll along gravity into yaw");

    /* Local (Yaw) ignores roll and gravity */
    wa_gyro_state_init(&st);
    cfg.space = WA_GYRO_SPACE_LOCAL_YAW;
    cfg.sensitivity = 1.0f;
    cfg.vertical = 1.0f;
    sensor.gyro_deg_s[0] = 0.0f;
    sensor.gyro_deg_s[1] = 0.0f;
    sensor.gyro_deg_s[2] = -30.0f;
    sensor.accel[1] = 0.0f;
    sensor.accel[2] = 1.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 0.0f, 1e-5f), "Local (Yaw) ignores pure roll even with +Z gravity");

    /* Local (Roll) uses roll for horizontal aim and ignores yaw & gravity */
    wa_gyro_state_init(&st);
    cfg.space = WA_GYRO_SPACE_LOCAL_ROLL;
    sensor.gyro_deg_s[1] = -40.0f; /* yaw should be ignored */
    sensor.gyro_deg_s[2] = -20.0f; /* steering right (-roll) -> +out[0] */
    sensor.accel[1] = 1.0f;        /* upright gravity should be ignored */
    sensor.accel[2] = 0.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 2.0f, 1e-3f), "Local (Roll) maps -20 deg/s CW roll to +2.0 deg right and ignores yaw");

    sensor.gyro_deg_s[1] = -40.0f;
    sensor.gyro_deg_s[2] = 0.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 0.0f, 1e-5f), "Local (Roll) ignores pure yaw");

    /* Local (Yaw + Roll) gives full speed on pure yaw, pure roll, clamps combined, cancels opposite */
    wa_gyro_state_init(&st);
    cfg.space = WA_GYRO_SPACE_LOCAL_BOTH;
    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = 0.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 2.0f, 1e-3f), "Local (Yaw + Roll) preserves 100% pure yaw speed");

    sensor.gyro_deg_s[1] = 0.0f;
    sensor.gyro_deg_s[2] = -20.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 2.0f, 1e-3f), "Local (Yaw + Roll) preserves 100% pure roll speed");

    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = -20.0f; /* hypot = 28.284 deg/s, not 40 */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], hypotf(20.0f, 20.0f) * 0.1f, 1e-2f),
          "Local (Yaw + Roll) clamps simultaneous yaw+roll to true angular speed");

    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = 20.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 0.0f, 1e-5f), "Local (Yaw + Roll) cancels equal opposite yaw and roll");

    /* Per-axis inversion: yaw/roll flip source axes, composing with the space mapping */
    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = 20.0f; /* opposite: cancels without inversion */
    cfg.invert_roll = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], hypotf(20.0f, 20.0f) * 0.1f, 1e-2f),
          "invert_roll makes opposite yaw+roll agree in Local (Yaw + Roll)");
    cfg.invert_roll = 0;

    cfg.space = WA_GYRO_SPACE_LOCAL_YAW;
    sensor.gyro_deg_s[0] = 10.0f;
    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = -20.0f;
    cfg.invert_yaw = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], -2.0f, 1e-3f), "invert_yaw flips Local (Yaw) horizontal output");
    CHECK(approx(out[1], 1.0f, 1e-3f), "invert_yaw leaves pitch untouched");
    cfg.space = WA_GYRO_SPACE_LOCAL_ROLL;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 2.0f, 1e-3f), "invert_yaw does not affect Local (Roll)");
    cfg.invert_yaw = 0;
    cfg.invert_roll = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], -2.0f, 1e-3f), "invert_roll flips Local (Roll) horizontal output");
    cfg.invert_roll = 0;
    sensor.gyro_deg_s[0] = 0.0f;

    CHECK(strcmp(wa_gyro_space_name(WA_GYRO_SPACE_PLAYER), "Player (Auto)") == 0 &&
          strcmp(wa_gyro_space_name(WA_GYRO_SPACE_LOCAL_YAW), "Local (Yaw)") == 0 &&
          strcmp(wa_gyro_space_name(WA_GYRO_SPACE_LOCAL_ROLL), "Local (Roll)") == 0 &&
          strcmp(wa_gyro_space_name(WA_GYRO_SPACE_LOCAL_BOTH), "Local (Yaw + Roll)") == 0,
          "wa_gyro_space_name returns clear labels for all 4 spaces");

    /* Tightening + soft tiered smoothing + acceleration ordering */
    wa_gyro_cfg_defaults(&cfg);
    wa_gyro_state_init(&st);
    cfg.mode = WA_GYRO_ALWAYS;
    cfg.space = WA_GYRO_SPACE_LOCAL;
    cfg.sensitivity = 1.0f;
    cfg.tightening = 10.0f;
    cfg.smoothing = 0.0f;
    cfg.auto_calibrate = 0;
    sensor.gyro_deg_s[0] = 0.0f;
    sensor.gyro_deg_s[1] = -5.0f; /* half of tightening -> scaled by 0.5 -> -2.5 deg/s */
    sensor.gyro_deg_s[2] = 0.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 0.25f, 1e-3f), "Tightening scales sub-threshold speed by speed/threshold");

    /* Acceleration at full threshold (2x at 100 deg/s) */
    cfg.tightening = 0.0f;
    cfg.accel_preset = WA_GYRO_ACCEL_CUSTOM;
    cfg.accel_start = 0.0f;
    cfg.sensitivity_fast = 2.0f;
    cfg.accel_threshold = 100.0f;
    sensor.gyro_deg_s[1] = -100.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 20.0f, 1e-2f), "Custom accel reaches fast sensitivity (2x) at Full At");

    /* Smoothing resets when paused by stick or not aiming in While Aiming mode */
    cfg.smoothing = 10.0f;
    cfg.accel_preset = WA_GYRO_ACCEL_NONE;
    cfg.pause_with_stick = 1;
    sensor.gyro_deg_s[1] = -3.0f;
    wa_process_gyro(&cfg, &st, &sensor, 1, 0, 0, 0.05f, 0, out);
    CHECK(fabsf(st.smooth[0]) > 0.01f, "Smoothing state accumulates for small motion");
    wa_process_gyro(&cfg, &st, &sensor, 1, 1, 0, 0.05f, 0, out);
    CHECK(out[0] == 0.0f && st.smooth[0] == 0.0f && st.smooth[1] == 0.0f,
          "Pause While Using Look Stick zeroes output and resets smoothing state");

    cfg.mode = WA_GYRO_AIMING;
    cfg.pause_with_stick = 0;
    wa_process_gyro(&cfg, &st, &sensor, 1, 0, 0, 0.05f, 0, out);
    CHECK(fabsf(st.smooth[0]) > 0.01f, "While Aiming works when aiming");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.05f, 0, out);
    CHECK(out[0] == 0.0f && st.smooth[0] == 0.0f, "While Aiming resets smoothing when not aiming");
}

static void test_resets_force_original_and_safety(void) {
    wa_player_t p;
    wa_player_init(&p);

    /* Modify stick, look acceleration, custom profile, and gyro */
    wa_select_curve(&p.stick_cfg, WA_CURVE_CUSTOM1);
    p.stick_cfg.bezier[0] = 0.15f;
    wa_curve_points_changed(&p.stick_cfg);
    p.stick_cfg.sensitivity = 2.0f;
    p.stick_cfg.boost_amount = 3.5f;
    p.stick_cfg.game_builtin_deadzone = 0;

    p.gyro_cfg.mode = WA_GYRO_ALWAYS;
    p.gyro_cfg.sensitivity = 8.0f;
    p.gyro_cfg.vertical = 1.5f;

    /* Separate resets */
    wa_reset_stick_response(&p.stick_cfg);
    CHECK(p.stick_cfg.curve == WA_CURVE_CLASSIC && approx(p.stick_cfg.sensitivity, 1.0f, 1e-5f),
          "wa_reset_stick_response restores stick response defaults");
    CHECK(approx(p.stick_cfg.boost_amount, 3.5f, 1e-5f),
          "wa_reset_stick_response does not reset look acceleration");
    CHECK(approx(p.stick_cfg.bezier_profiles[0][0], 0.15f, 1e-5f),
          "wa_reset_stick_response preserves custom curve profiles");

    wa_reset_boost(&p.stick_cfg);
    CHECK(approx(p.stick_cfg.boost_amount, 2.0f, 1e-5f), "wa_reset_boost restores look acceleration defaults");

    wa_reset_gyro(&p.gyro_cfg);
    CHECK(p.gyro_cfg.mode == WA_GYRO_ALWAYS && approx(p.gyro_cfg.sensitivity, 2.5f, 1e-5f),
          "wa_reset_gyro restores tuning defaults while keeping current mode");
    CHECK(approx(p.gyro_cfg.vertical, 0.75f, 1e-5f), "wa_reset_gyro restores gyro vertical share to 75%");

    /* Force Original Aim: 1:1 pass-through, forces builtin deadzone, blocks gyro, preserves settings */
    p.stick_cfg.curve = WA_CURVE_BALANCED;
    p.stick_cfg.sensitivity = 2.0f;
    p.stick_cfg.game_builtin_deadzone = 0;
    float out[2];
    wa_process_stick(&p.stick_cfg, &p.stick_state, 0.4f, -0.3f, 0.016f, 1, out);
    CHECK(approx(out[0], 0.4f, 1e-5f) && approx(out[1], -0.3f, 1e-5f),
          "Force Original Aim yields 1:1 stick pass-through");
    CHECK(wa_game_builtin_deadzone_wanted(&p.stick_cfg, 1) == 1,
          "Force Original Aim forces game's built-in deadzone on");
    CHECK(p.stick_cfg.curve == WA_CURVE_BALANCED && p.stick_cfg.game_builtin_deadzone == 0,
          "Force Original Aim does not mutate saved settings");

    wa_gyro_sensor_t sensor;
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[1] = -50.0f;
    wa_process_gyro(&p.gyro_cfg, &p.gyro_state, &sensor, 1, 0, 0, 0.05f, 1, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "Force Original Aim disables gyro output");

    /* dt <= 0 and NaN safety */
    p.stick_state.boost_level = 0.75f;
    wa_process_stick(&p.stick_cfg, &p.stick_state, 1.0f, 0.0f, 0.0f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f && approx(p.stick_state.boost_level, 0.75f, 1e-5f),
          "Stick dt == 0 returns zero and preserves state");

    wa_process_stick(&p.stick_cfg, &p.stick_state, NAN, NAN, 0.016f, 0, out);
    CHECK(isfinite(out[0]) && isfinite(out[1]), "Stick NaN input yields finite output");

    p.gyro_state.smooth[0] = 1.25f;
    wa_process_gyro(&p.gyro_cfg, &p.gyro_state, &sensor, 1, 0, 0, -0.01f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f && approx(p.gyro_state.smooth[0], 1.25f, 1e-5f),
          "Gyro dt < 0 returns zero and preserves state");

    sensor.gyro_deg_s[0] = NAN;
    sensor.gyro_deg_s[1] = NAN;
    sensor.accel[0] = NAN;
    wa_process_gyro(&p.gyro_cfg, &p.gyro_state, &sensor, 1, 0, 0, 0.016f, 0, out);
    CHECK(isfinite(out[0]) && isfinite(out[1]), "Gyro NaN sensor yields finite output");
}

/* Bare Local-space config: no smoothing/tightening/accel so each stage is tested in isolation */
static void gyro_plain_cfg(wa_gyro_cfg_t* cfg) {
    wa_gyro_cfg_defaults(cfg);
    cfg->mode = WA_GYRO_ALWAYS;
    cfg->space = WA_GYRO_SPACE_LOCAL;
    cfg->sensitivity = 1.0f;
    cfg->vertical = 1.0f;
    cfg->tightening = 0.0f;
    cfg->smoothing = 0.0f;
    cfg->auto_calibrate = 0;
}

static void test_gyro_settings_set(void) {
    wa_gyro_cfg_t cfg;
    wa_gyro_state_t st;
    wa_gyro_sensor_t sensor;
    float out[2];

    /* Defaults for the full settings set */
    wa_gyro_cfg_defaults(&cfg);
    CHECK(cfg.mode == WA_GYRO_OFF && approx(cfg.sensitivity, 2.5f, 1e-5f) && approx(cfg.vertical, 0.75f, 1e-5f),
          "Defaults: gyro master Off, sensitivity 2.5, vertical 75%");
    CHECK(cfg.auto_calibrate == 1 && cfg.pause_with_stick == 0, "Defaults: auto-calibrate ON, pause-on-stick OFF");
    CHECK(cfg.space == WA_GYRO_SPACE_PLAYER && cfg.button_mode == WA_GYRO_BUTTON_TOGGLE,
          "Defaults: Player space, button mode Toggle (starts ON)");
    CHECK(cfg.invert_x == 0 && cfg.invert_y == 0 && cfg.invert_yaw == 0 && cfg.invert_roll == 0,
          "Defaults: all inverts off");
    CHECK(approx(cfg.smoothing, 3.0f, 1e-5f) && approx(cfg.tightening, 2.5f, 1e-5f),
          "Defaults: smoothing 3 deg/s, tightening 2.5 deg/s");
    CHECK(cfg.accel_preset == WA_GYRO_ACCEL_NONE && approx(cfg.sensitivity_fast, 5.0f, 1e-5f) &&
          approx(cfg.accel_start, 0.0f, 1e-5f) && approx(cfg.accel_threshold, 75.0f, 1e-5f) && approx(cfg.player_relax, 1.41f, 1e-5f),
          "Defaults: accel None, Custom fast 5.0 (2x slow), Start 0, Full 75, relax 1.41");
    CHECK(strcmp(wa_gyro_space_name(WA_GYRO_SPACE_WORLD), "World") == 0 &&
          strcmp(wa_gyro_button_mode_name(WA_GYRO_BUTTON_ALWAYS_ON), "Always On") == 0 &&
          strcmp(wa_gyro_button_mode_name(WA_GYRO_BUTTON_OFF_WHILE_HELD), "Off While Held") == 0 &&
          strcmp(wa_gyro_button_mode_name(WA_GYRO_BUTTON_ON_WHILE_HELD), "On While Held") == 0 &&
          strcmp(wa_gyro_button_mode_name(WA_GYRO_BUTTON_TOGGLE), "Toggle") == 0,
          "World space and button mode labels");

    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[0] = 40.0f;  /* +pitch up */
    sensor.gyro_deg_s[1] = -40.0f; /* turning right */

    /* Vertical % applies to pitch only */
    gyro_plain_cfg(&cfg);
    wa_gyro_state_init(&st);
    cfg.vertical = 0.75f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f) && approx(out[1], 3.0f, 1e-3f),
          "Vertical 75%: yaw 40*0.1 = 4.0, pitch 40*0.75*0.1 = 3.0");

    /* Invert X / Invert Y flip final outputs independently */
    cfg.invert_x = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], -4.0f, 1e-3f) && approx(out[1], 3.0f, 1e-3f), "Invert X flips yaw only");
    cfg.invert_x = 0;
    cfg.invert_y = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f) && approx(out[1], -3.0f, 1e-3f), "Invert Y flips pitch only");
    cfg.invert_y = 0;
    cfg.space = WA_GYRO_SPACE_LOCAL_ROLL;
    sensor.gyro_deg_s[2] = -40.0f;
    cfg.invert_x = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], -4.0f, 1e-3f), "Invert X also flips Local (Roll) output");
    cfg.invert_x = 0;
    cfg.space = WA_GYRO_SPACE_LOCAL;
    sensor.gyro_deg_s[2] = 0.0f;

    /* Button modes */
    cfg.button_mode = WA_GYRO_BUTTON_ALWAYS_ON;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "Always On ignores the gyro button");
    cfg.button_mode = WA_GYRO_BUTTON_OFF_WHILE_HELD;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "Off While Held: active while released");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "Off While Held: zero while held");
    cfg.button_mode = WA_GYRO_BUTTON_ON_WHILE_HELD;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "On While Held: zero while released");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "On While Held: active while held");
    cfg.button_mode = WA_GYRO_BUTTON_ALWAYS_ON;

    /* Pause While Using Look Stick */
    cfg.pause_with_stick = 0;
    wa_process_gyro(&cfg, &st, &sensor, 0, 1, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "Pause-on-stick OFF: stick movement does not block gyro");
    cfg.pause_with_stick = 1;
    wa_process_gyro(&cfg, &st, &sensor, 0, 1, 0, 0.1f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "Pause-on-stick ON: gyro ignored while stick moves");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "Pause-on-stick ON: gyro resumes when stick released");
    cfg.pause_with_stick = 0;

    /* Tightening: linear scale-down below threshold, untouched above */
    sensor.gyro_deg_s[0] = 0.0f;
    cfg.tightening = 2.5f;
    sensor.gyro_deg_s[1] = -1.25f; /* half threshold -> 0.5 scale -> 0.625 deg/s */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 1.0f, 0, out);
    CHECK(approx(out[0], 0.625f, 1e-4f), "Tightening halves output at half the threshold");
    sensor.gyro_deg_s[1] = -10.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 1.0f, 1e-4f), "Tightening leaves above-threshold motion untouched");
    cfg.tightening = 0.0f;

    /* Smoothing: below thresh/2 output follows the smoothed average (first frame < raw),
     * at/above thresh output is direct */
    cfg.smoothing = 3.0f;
    wa_gyro_state_init(&st);
    sensor.gyro_deg_s[1] = -1.0f; /* < 1.5 deg/s: fully smoothed */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.01f, 0, out);
    CHECK(out[0] > 0.0f && out[0] < 1.0f * 0.01f * 0.5f, "Smoothing: slow motion is low-passed");
    for (int i = 0; i < 200; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.01f, 0, out);
    }
    CHECK(approx(out[0], 0.01f, 1e-4f), "Smoothing: steady slow motion converges to raw rate");
    wa_gyro_state_init(&st);
    sensor.gyro_deg_s[1] = -6.0f; /* >= 3 deg/s: direct */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.01f, 0, out);
    CHECK(approx(out[0], 0.06f, 1e-5f), "Smoothing: fast motion passes through directly");
    cfg.smoothing = 0.0f;

    /* Acceleration (JibbSmart): lerp(slow, fast) on |(yaw, pitch)| between Start At and Full At */
    cfg.accel_preset = WA_GYRO_ACCEL_CUSTOM;
    cfg.sensitivity = 1.0f;       /* slow */
    cfg.sensitivity_fast = 3.0f;  /* fast */
    cfg.accel_start = 15.0f;
    cfg.accel_threshold = 75.0f;
    sensor.gyro_deg_s[1] = -10.0f; /* below Start At: slow sens */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 1.0f, 1e-4f), "Accel: below Start At uses slow sensitivity");
    sensor.gyro_deg_s[1] = -45.0f; /* halfway -> lerp(1, 3, 0.5) = 2 */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 45.0f * 2.0f * 0.1f, 1e-3f), "Accel: halfway between Start and Full interpolates linearly");
    sensor.gyro_deg_s[1] = -150.0f; /* beyond Full At -> fast */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 45.0f, 1e-3f), "Accel: at/above Full At uses fast sensitivity");

    /* Speed is the combined yaw/pitch magnitude: 27 + 36 -> 45 deg/s (halfway) */
    sensor.gyro_deg_s[0] = 27.0f;
    sensor.gyro_deg_s[1] = -36.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 36.0f * 2.0f * 0.1f, 1e-3f) && approx(out[1], 27.0f * 2.0f * cfg.vertical * 0.1f, 1e-3f),
          "Accel: speed uses combined yaw/pitch vector magnitude");
    sensor.gyro_deg_s[0] = 0.0f;

    /* Presets: off by default; Standard = 2x slow, Start 0, Full 75 */
    sensor.gyro_deg_s[1] = -150.0f;
    cfg.accel_preset = WA_GYRO_ACCEL_NONE;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 15.0f, 1e-3f), "Accel preset None: slow sensitivity only");
    {
        float slow, fast, start, full;
        cfg.sensitivity = 2.5f;
        cfg.accel_preset = WA_GYRO_ACCEL_STANDARD;
        CHECK(wa_gyro_accel_curve(&cfg, &slow, &fast, &start, &full) == 1 && approx(fast, 5.0f, 1e-5f) &&
              approx(start, 0.0f, 1e-5f) && approx(full, 75.0f, 1e-5f), "Standard preset: fast 2x slow, 0..75 deg/s");
        cfg.accel_preset = WA_GYRO_ACCEL_LOW;
        wa_gyro_accel_curve(&cfg, &slow, &fast, &start, &full);
        CHECK(approx(fast, 3.75f, 1e-5f), "Low preset: fast 1.5x slow");
        cfg.accel_preset = WA_GYRO_ACCEL_HIGH;
        wa_gyro_accel_curve(&cfg, &slow, &fast, &start, &full);
        CHECK(approx(fast, 7.5f, 1e-5f), "High preset: fast 3x slow");
        CHECK(wa_gyro_accel_curve(&cfg, &slow, &fast, &start, &full) == 1 &&
              strcmp(wa_gyro_accel_preset_name(WA_GYRO_ACCEL_STANDARD), "Standard") == 0, "Preset names");

        /* Switching High -> Custom seeds raw values from the preset curve */
        wa_gyro_set_accel_preset(&cfg, WA_GYRO_ACCEL_CUSTOM);
        CHECK(cfg.accel_preset == WA_GYRO_ACCEL_CUSTOM && approx(cfg.sensitivity_fast, 7.5f, 1e-5f) &&
              approx(cfg.accel_start, 0.0f, 1e-5f) && approx(cfg.accel_threshold, 75.0f, 1e-5f),
              "Switching to Custom seeds raw values from the active preset");
        /* None -> Custom seeds fast = 2x slow */
        cfg.accel_preset = WA_GYRO_ACCEL_NONE;
        cfg.sensitivity = 1.5f;
        wa_gyro_set_accel_preset(&cfg, WA_GYRO_ACCEL_CUSTOM);
        CHECK(approx(cfg.sensitivity_fast, 3.0f, 1e-5f), "None -> Custom seeds fast = 2x slow");
        cfg.accel_preset = WA_GYRO_ACCEL_NONE;
        cfg.sensitivity = 1.0f;
    }

    /* Start < Full enforced */
    cfg.accel_start = 90.0f;
    cfg.accel_threshold = 60.0f;
    wa_gyro_sanitize_accel(&cfg);
    CHECK(approx(cfg.accel_threshold, 60.0f, 1e-5f) && approx(cfg.accel_start, 60.0f - WA_GYRO_ACCEL_MIN_SPAN, 1e-5f),
          "wa_gyro_sanitize_accel keeps Start At below Full At");
    cfg.accel_threshold = 1.0f;
    wa_gyro_sanitize_accel(&cfg);
    CHECK(cfg.accel_threshold >= WA_GYRO_ACCEL_MIN_SPAN && cfg.accel_start >= 0.0f &&
          cfg.accel_start < cfg.accel_threshold, "wa_gyro_sanitize_accel handles tiny Full At");

    /* World space */
    gyro_plain_cfg(&cfg);
    cfg.space = WA_GYRO_SPACE_WORLD;
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;

    /* No accelerometer: falls back to Player (which degrades to local yaw) */
    wa_gyro_state_init(&st);
    sensor.gyro_deg_s[1] = -20.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(wa_gyro_has_gravity(&st) == 0 && approx(out[0], 2.0f, 1e-3f),
          "World without gravity falls back to Player/local yaw");

    /* Flat controller (gravity +Y): world == local */
    wa_gyro_state_init(&st);
    sensor.accel[1] = 9.81f;
    sensor.gyro_deg_s[0] = 10.0f;
    sensor.gyro_deg_s[1] = -20.0f;
    for (int i = 0; i < 60; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.02f, 0, out);
    }
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(wa_gyro_has_gravity(&st) && approx(out[0], 2.0f, 1e-2f) && approx(out[1], 1.0f, 1e-2f),
          "World with flat controller matches local yaw/pitch");

    /* Controller rolled 90 deg (gravity along +X): local yaw axis is horizontal, so pure
     * local yaw gives no world yaw, while local pitch (about gravity) becomes world yaw */
    wa_gyro_state_init(&st);
    sensor.accel[0] = 9.81f;
    sensor.accel[1] = 0.0f;
    sensor.gyro_deg_s[0] = 0.0f;
    sensor.gyro_deg_s[1] = -20.0f;
    for (int i = 0; i < 60; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.02f, 0, out);
    }
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(fabsf(out[0]) < 0.05f, "World ignores rotation about a horizontal axis for yaw");
    sensor.gyro_deg_s[0] = -20.0f;
    sensor.gyro_deg_s[1] = 0.0f;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 2.0f, 1e-2f), "World yaw follows rotation about gravity regardless of grip");

    /* Tilted 45 deg toward +Z: world yaw = dot(rate, up); Player would differ (relax factor) */
    wa_gyro_state_init(&st);
    sensor.accel[0] = 0.0f;
    sensor.accel[1] = 9.81f * 0.70710678f;
    sensor.accel[2] = 9.81f * 0.70710678f;
    sensor.gyro_deg_s[0] = 0.0f;
    sensor.gyro_deg_s[1] = -20.0f;
    sensor.gyro_deg_s[2] = 0.0f;
    for (int i = 0; i < 60; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.02f, 0, out);
    }
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 20.0f * 0.70710678f * 0.1f, 1e-2f), "World yaw projects local rate onto world up");

    /* Reset restores the whole set (mode preserved) */
    cfg.mode = WA_GYRO_ALWAYS;
    cfg.button_mode = WA_GYRO_BUTTON_ON_WHILE_HELD;
    cfg.invert_x = 1;
    cfg.accel_preset = WA_GYRO_ACCEL_HIGH;
    cfg.player_relax = 1.9f;
    cfg.accel_start = 40.0f;
    cfg.smoothing = 20.0f;
    wa_reset_gyro(&cfg);
    CHECK(cfg.mode == WA_GYRO_ALWAYS && cfg.space == WA_GYRO_SPACE_PLAYER &&
          cfg.button_mode == WA_GYRO_BUTTON_TOGGLE && cfg.invert_x == 0 && cfg.accel_preset == WA_GYRO_ACCEL_NONE &&
          approx(cfg.accel_start, 0.0f, 1e-5f) && approx(cfg.smoothing, 3.0f, 1e-5f) && approx(cfg.player_relax, 1.41f, 1e-5f),
          "wa_reset_gyro restores the full settings set and keeps mode");

    /* Natural units: sensitivity 1.0 -> rotating 90 real degrees over 1 s turns 90 in-game degrees */
    gyro_plain_cfg(&cfg);
    wa_gyro_state_init(&st);
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[1] = -90.0f;
    {
        float total = 0.0f;
        for (int i = 0; i < 120; ++i) {
            wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 1.0f / 120.0f, 0, out);
            total += out[0];
        }
        CHECK(approx(total, 90.0f, 1e-2f), "Natural units: sens 1.0 maps 90 real deg to 90 in-game deg");
        cfg.sensitivity = 2.5f;
        total = 0.0f;
        for (int i = 0; i < 120; ++i) {
            wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 1.0f / 120.0f, 0, out);
            total += out[0];
        }
        CHECK(approx(total, 225.0f, 5e-2f), "Natural units: sens 2.5 maps 90 real deg to 225 in-game deg");
        cfg.sensitivity = 0.0f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
        CHECK(out[0] == 0.0f, "Natural units: sensitivity 0 is allowed and yields no motion");
    }

    /* Soft-tiered smoothing tiers with threshold T = 4 (lower tier 2): steady-state output is
     * always the raw rate, but below 2 the response lags fully, between 2..4 partially, >= 4 not at all */
    gyro_plain_cfg(&cfg);
    cfg.smoothing = 4.0f;
    {
        const float speeds[3] = { 1.0f, 3.0f, 6.0f };      /* full / half / direct tiers */
        const float expect_w[3] = { 0.0f, 0.5f, 1.0f };    /* direct weight */
        for (int k = 0; k < 3; ++k) {
            wa_gyro_state_init(&st);
            sensor.gyro_deg_s[1] = -speeds[k];
            const float dt = 0.01f;
            wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
            const float a = 1.0f - expf(-dt / 0.1f);
            const float first = speeds[k] * (expect_w[k] + (1.0f - expect_w[k]) * a) * dt;
            CHECK(approx(out[0], first, 1e-6f), "Smoothing tier: first frame = direct part + smoothed remainder");
            for (int i = 0; i < 300; ++i) {
                wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
            }
            CHECK(approx(out[0], speeds[k] * dt, 1e-5f), "Smoothing tier: steady input converges to raw rate");
        }
        cfg.smoothing = 0.0f;
        wa_gyro_state_init(&st);
        sensor.gyro_deg_s[1] = -1.0f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.01f, 0, out);
        CHECK(approx(out[0], 0.01f, 1e-6f), "Smoothing 0 disables smoothing entirely");
    }

    /* Player relax factor: 1.0 = strict world yaw, larger lets leaning count more */
    gyro_plain_cfg(&cfg);
    cfg.space = WA_GYRO_SPACE_PLAYER;
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.accel[1] = 9.81f * 0.70710678f; /* tilted 45 deg */
    sensor.accel[2] = 9.81f * 0.70710678f;
    sensor.gyro_deg_s[1] = -20.0f;
    {
        float relaxed, strict;
        wa_gyro_state_init(&st);
        cfg.player_relax = 1.0f;
        for (int i = 0; i < 60; ++i) wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.02f, 0, out);
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
        strict = out[0];
        cfg.player_relax = 1.41f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
        relaxed = out[0];
        CHECK(approx(strict, 20.0f * 0.70710678f * 0.1f, 1e-2f) && approx(relaxed, 2.0f, 1e-2f),
              "Player relax 1.0 gives strict world yaw; 1.41 recovers full speed at a 45 deg lean");
        cfg.player_relax = 5.0f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
        CHECK(out[0] <= 2.0f + 1e-3f, "Player relax is clamped (<= 2.0) and never exceeds true speed");
    }

    /* Auto-calibration averages a ~1 s still window (noisy samples -> mean), never a single sample */
    gyro_plain_cfg(&cfg);
    cfg.auto_calibrate = 1;
    wa_gyro_state_init(&st);
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    for (int i = 0; i < 59; ++i) { /* just under 1 s */
        sensor.gyro_deg_s[1] = (i % 2) ? 1.5f : 0.5f; /* mean 1.0 with +-0.5 noise */
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.calibrated == 0 && st.bias[1] == 0.0f, "Auto-calibrate waits for a full ~1 s window");
    for (int i = 59; i < 61; ++i) {
        sensor.gyro_deg_s[1] = (i % 2) ? 1.5f : 0.5f;
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.calibrated == 1 && approx(st.bias[1], 1.0f, 0.02f), "Auto-calibrate sets bias to the window average");

    /* Motion restarts the window; real rotation (mean > drift cap) is never absorbed */
    wa_gyro_state_init(&st);
    for (int i = 0; i < 100; ++i) {
        sensor.gyro_deg_s[1] = (i == 50) ? 30.0f : 0.8f; /* bump at 0.83 s; < 1 s of stillness after it */
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.calibrated == 0, "A bump mid-window restarts the still window");
    for (int i = 0; i < 120; ++i) {
        sensor.gyro_deg_s[1] = 25.0f; /* steady pan, far above drift */
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.bias[1] == 0.0f, "Steady fast rotation is not mistaken for drift");
    cfg.auto_calibrate = 0;
    wa_gyro_state_init(&st);
    for (int i = 0; i < 180; ++i) {
        sensor.gyro_deg_s[1] = 0.8f;
        wa_gyro_menu_tick(&cfg, &st, &sensor, 1.0f / 60.0f);
    }
    CHECK(st.calibrated == 0, "Auto-calibrate can be switched off");

    /* Calibrate Now averages over ~1 s */
    wa_gyro_state_init(&st);
    wa_gyro_start_calibration(&st);
    CHECK(approx(st.calib_time, 1.0f, 1e-5f), "Calibrate Now uses a ~1 s averaging window");
}

static float flick_run(const wa_flick_cfg_t* cfg, wa_flick_state_t* st,
                       float x, float y, int frames, float dt) {
    float sum = 0.0f;
    for (int i = 0; i < frames; ++i) {
        sum += wa_process_flick(cfg, st, x, y, dt, 0);
    }
    return sum;
}

static void test_flick_stick(void) {
    const float PI_F = 3.14159265f;
    const float R2D = 57.2957795f;
    const float dt = 1.0f / 60.0f;
    wa_flick_cfg_t cfg;
    wa_flick_state_t st;
    float sum;

    /* Defaults: off, 0.9 threshold, 0.1 s, 0.1 rad smoothing, no snap */
    wa_flick_cfg_defaults(&cfg);
    CHECK(cfg.enabled == 0, "Flick Stick defaults OFF");
    CHECK(approx(cfg.threshold, 0.9f, 1e-6f) && approx(cfg.flick_time, 0.1f, 1e-6f) &&
          approx(cfg.turn_smooth, 0.1f, 1e-6f) && cfg.snap == WA_FLICK_SNAP_NONE,
          "Flick Stick default tuning");

    /* Angle mapping: up = 0, right = +90, down = 180, left = -90 (clockwise positive) */
    CHECK(approx(wa_flick_stick_angle(0.0f, 1.0f), 0.0f, 1e-6f), "Stick up maps to 0");
    CHECK(approx(wa_flick_stick_angle(1.0f, 0.0f), PI_F * 0.5f, 1e-5f), "Stick right maps to +pi/2");
    CHECK(approx(wa_flick_stick_angle(-1.0f, 0.0f), -PI_F * 0.5f, 1e-5f), "Stick left maps to -pi/2");
    CHECK(approx(fabsf(wa_flick_stick_angle(0.0f, -1.0f)), PI_F, 1e-5f), "Stick down maps to 180");
    CHECK(approx(wa_flick_stick_angle(0.7071f, 0.7071f), PI_F * 0.25f, 1e-4f), "Up-right maps to +45");
    CHECK(wa_flick_stick_angle(0.0f, 0.0f) == 0.0f, "Centred stick maps to 0");

    /* Wrap to [-pi, pi) */
    CHECK(approx(wa_flick_wrap_pi(PI_F * 1.5f), -PI_F * 0.5f, 1e-5f), "Wrap 270 -> -90");
    CHECK(approx(wa_flick_wrap_pi(-PI_F * 1.5f), PI_F * 0.5f, 1e-5f), "Wrap -270 -> +90");
    CHECK(wa_flick_wrap_pi(PI_F) < PI_F, "Wrap excludes +pi");
    CHECK(approx(wa_flick_wrap_pi(0.1f), 0.1f, 1e-6f), "Wrap keeps small angles");

    /* Ease-out */
    CHECK(wa_flick_ease_out(0.0f) == 0.0f && wa_flick_ease_out(1.0f) == 1.0f, "Ease-out endpoints");
    CHECK(approx(wa_flick_ease_out(0.5f), 0.75f, 1e-6f), "Ease-out is quadratic 1-(1-t)^2");

    /* Snap */
    CHECK(approx(wa_flick_snap_angle(WA_FLICK_SNAP_4WAY, 1.2f), PI_F * 0.5f, 1e-5f), "4-way snaps 69 deg to 90");
    CHECK(approx(wa_flick_snap_angle(WA_FLICK_SNAP_8WAY, 0.5f), PI_F * 0.25f, 1e-5f), "8-way snaps 29 deg to 45");
    CHECK(approx(wa_flick_snap_angle(WA_FLICK_SNAP_8WAY, 0.3f), 0.0f, 1e-5f), "8-way snaps 17 deg to 0");
    CHECK(wa_flick_snap_angle(WA_FLICK_SNAP_NONE, 1.2f) == 1.2f, "No snap keeps the angle");

    /* Disabled: no output and state stays clear */
    wa_flick_state_init(&st);
    CHECK(flick_run(&cfg, &st, 1.0f, 0.0f, 10, dt) == 0.0f && st.engaged == 0, "Disabled flick stick outputs nothing");

    cfg.enabled = 1;

    /* Flick right: eases out over 0.1 s and sums to exactly +90 deg */
    wa_flick_state_init(&st);
    float first = wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 0);
    CHECK(st.engaged == 1 && wa_flick_is_flicking(&st), "Crossing the threshold starts a flick");
    float second = wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 0);
    CHECK(first > second && second > 0.0f, "Flick eases out (front-loaded deltas)");
    float rest = flick_run(&cfg, &st, 1.0f, 0.0f, 20, dt);
    CHECK(approx(first + second + rest, 90.0f, 1e-3f), "Flick right sums to exactly +90 deg");
    CHECK(!wa_flick_is_flicking(&st), "Flick finishes after flick time");
    {
        /* 0.1 s at 60 Hz = 6 frames */
        wa_flick_state_t s2;
        wa_flick_state_init(&s2);
        float six = flick_run(&cfg, &s2, 1.0f, 0.0f, 6, dt);
        CHECK(approx(six, 90.0f, 1e-3f) && !wa_flick_is_flicking(&s2), "Flick completes within Flick Time");
    }

    /* Uneven dt: still sums exactly; the flick keeps playing after release */
    wa_flick_state_init(&st);
    sum = wa_process_flick(&cfg, &st, -0.95f, 0.0f, 0.007f, 0);
    sum += flick_run(&cfg, &st, 0.0f, 0.0f, 40, 0.013f);
    CHECK(approx(sum, -90.0f, 1e-3f), "Flick left completes to -90 even after release, uneven dt");

    /* Flick down = 180 */
    wa_flick_state_init(&st);
    sum = flick_run(&cfg, &st, 0.0f, -1.0f, 30, dt);
    CHECK(approx(fabsf(sum), 180.0f, 1e-3f), "Flick down turns 180 deg");

    /* Flick up = 0; Flick Time 0 is instant */
    cfg.flick_time = 0.0f;
    wa_flick_state_init(&st);
    CHECK(approx(wa_process_flick(&cfg, &st, 0.0f, 1.0f, dt, 0), 0.0f, 1e-4f), "Flick up is 0 deg");
    wa_flick_state_init(&st);
    CHECK(approx(wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 0), 90.0f, 1e-3f), "Flick Time 0 is instant");
    cfg.flick_time = 0.1f;

    /* Snap applies to the flick */
    cfg.snap = WA_FLICK_SNAP_4WAY;
    wa_flick_state_init(&st);
    sum = flick_run(&cfg, &st, 0.94f, 0.34f, 10, dt); /* ~70 deg */
    CHECK(approx(sum, 90.0f, 1e-3f), "4-way snap flicks a 70 deg push to 90");
    cfg.snap = WA_FLICK_SNAP_NONE;

    /* Turn: rotating the held stick adds the angle change, crossing +-180 the short way */
    cfg.turn_smooth = 0.0f; /* direct turning for exact checks */
    cfg.flick_time = 0.0f;
    wa_flick_state_init(&st);
    (void)wa_process_flick(&cfg, &st, 0.0f, -1.0f, dt, 0); /* flick to straight down (+-180) */
    {
        float a = 170.0f / R2D;
        float b = -170.0f / R2D;
        (void)wa_process_flick(&cfg, &st, sinf(a), cosf(a), dt, 0);
        float turn = wa_process_flick(&cfg, &st, sinf(b), cosf(b), dt, 0);
        CHECK(approx(turn, 20.0f, 1e-2f), "Turn across 180 wraps to +20 deg, not -340");
        turn = wa_process_flick(&cfg, &st, sinf(a), cosf(a), dt, 0);
        CHECK(approx(turn, -20.0f, 1e-2f), "Turn back across 180 wraps to -20 deg");
    }

    /* Full clockwise circle while held sums to +360 */
    wa_flick_state_init(&st);
    (void)wa_process_flick(&cfg, &st, 0.0f, 1.0f, dt, 0);
    sum = 0.0f;
    for (int i = 1; i <= 36; ++i) {
        float ang = (float)i * 10.0f / R2D;
        sum += wa_process_flick(&cfg, &st, sinf(ang), cosf(ang), dt, 0);
    }
    CHECK(approx(sum, 360.0f, 1e-2f), "A full held circle turns 360 deg");

    /* Smoothing: slow changes are softened but displacement is kept */
    cfg.turn_smooth = 0.1f;
    wa_flick_state_init(&st);
    (void)wa_process_flick(&cfg, &st, 0.0f, 1.0f, dt, 0);
    {
        const float step = 0.02f; /* rad/frame at 60 Hz, below the lower tier: fully smoothed */
        float out1 = wa_process_flick(&cfg, &st, sinf(step), cosf(step), dt, 0);
        CHECK(out1 > 0.0f && out1 < step * R2D * 0.5f, "Slow turn is smoothed");
        float total = out1;
        for (int i = 2; i <= 4; ++i) {
            total += wa_process_flick(&cfg, &st, sinf(step * (float)i), cosf(step * (float)i), dt, 0);
        }
        for (int i = 0; i < 12; ++i) { /* hold still: buffer drains */
            total += wa_process_flick(&cfg, &st, sinf(step * 4.0f), cosf(step * 4.0f), dt, 0);
        }
        CHECK(approx(total, step * 4.0f * R2D, 1e-2f), "Smoothed turn keeps the total displacement");

        /* Fast change is direct; release clears the buffer and leaves no residual turning */
        const float big = 0.5f;
        wa_flick_state_init(&st);
        (void)wa_process_flick(&cfg, &st, 0.0f, 1.0f, dt, 0);
        CHECK(approx(wa_process_flick(&cfg, &st, sinf(big), cosf(big), dt, 0), big * R2D, 1e-2f),
              "Fast turn is applied directly");
        (void)wa_process_flick(&cfg, &st, sinf(big + step), cosf(big + step), dt, 0);
        int nonzero = 0;
        for (int i = 0; i < WA_FLICK_SMOOTH_SAMPLES; ++i) {
            nonzero = nonzero || st.smooth_buf[i] != 0.0f;
        }
        CHECK(nonzero, "Slow turn filled the smoothing buffer");
        (void)wa_process_flick(&cfg, &st, 0.0f, 0.0f, dt, 0); /* release */
        int clear = (st.engaged == 0);
        for (int i = 0; i < WA_FLICK_SMOOTH_SAMPLES; ++i) {
            clear = clear && st.smooth_buf[i] == 0.0f;
        }
        CHECK(clear, "Release clears the turn smoothing buffer");
        CHECK(approx(flick_run(&cfg, &st, 0.0f, 0.0f, 10, dt), 0.0f, 1e-6f), "No residual turning after release");
    }

    /* Hysteresis: dipping just under the threshold does not re-flick */
    cfg.flick_time = 0.1f;
    wa_flick_state_init(&st);
    (void)flick_run(&cfg, &st, 0.95f, 0.0f, 10, dt);
    CHECK(!wa_flick_is_flicking(&st), "First flick done");
    (void)wa_process_flick(&cfg, &st, 0.88f, 0.0f, dt, 0); /* inside 0.9 but above 0.85 */
    CHECK(st.engaged == 1, "Dip within the release margin stays engaged");
    sum = flick_run(&cfg, &st, 0.95f, 0.0f, 10, dt);
    CHECK(approx(sum, 0.0f, 1e-4f) && !wa_flick_is_flicking(&st), "Jitter around the threshold does not re-flick");
    (void)wa_process_flick(&cfg, &st, 0.80f, 0.0f, dt, 0); /* below threshold - margin */
    CHECK(st.engaged == 0, "Dropping below threshold - margin releases");
    (void)wa_process_flick(&cfg, &st, 0.89f, 0.0f, dt, 0);
    CHECK(st.engaged == 0 && !wa_flick_is_flicking(&st), "Below threshold does not flick");
    sum = flick_run(&cfg, &st, 0.95f, 0.0f, 10, dt);
    CHECK(approx(sum, 90.0f, 1e-3f), "Crossing the threshold again flicks again");

    /* New flick mid-flick finishes the old one first: total = both flick angles */
    wa_flick_state_init(&st);
    sum = wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 0); /* start +90 */
    sum += wa_process_flick(&cfg, &st, 0.0f, 0.0f, dt, 0); /* release */
    sum += flick_run(&cfg, &st, 1.0f, 0.0f, 10, dt);      /* re-flick +90 */
    CHECK(approx(sum, 180.0f, 1e-3f), "Re-flicking mid-flick lands both flicks exactly");

    /* Paused dt keeps state; force original aim clears it; non-finite input is safe */
    wa_flick_state_init(&st);
    (void)wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 0);
    CHECK(wa_process_flick(&cfg, &st, 1.0f, 0.0f, 0.0f, 0) == 0.0f && wa_flick_is_flicking(&st),
          "dt 0 preserves the flick");
    CHECK(wa_process_flick(&cfg, &st, 1.0f, 0.0f, dt, 1) == 0.0f && !st.engaged && !wa_flick_is_flicking(&st),
          "Force original aim clears flick state");
    CHECK(wa_process_flick(&cfg, &st, NAN, INFINITY, dt, 0) == 0.0f, "Non-finite stick is ignored");

    /* Reset keeps enabled */
    cfg.threshold = 0.6f;
    cfg.flick_time = 0.3f;
    cfg.turn_smooth = 0.0f;
    cfg.snap = WA_FLICK_SNAP_8WAY;
    wa_reset_flick(&cfg);
    CHECK(cfg.enabled == 1 && approx(cfg.threshold, 0.9f, 1e-6f) && approx(cfg.flick_time, 0.1f, 1e-6f) &&
          approx(cfg.turn_smooth, 0.1f, 1e-6f) && cfg.snap == WA_FLICK_SNAP_NONE,
          "Reset flick tuning keeps the on/off switch");
    CHECK(strcmp(wa_flick_snap_name(WA_FLICK_SNAP_4WAY), "4-Way") == 0, "Snap names");

    {
        wa_player_t pl;
        wa_player_init(&pl);
        CHECK(pl.flick_cfg.enabled == 0 && pl.flick_state.engaged == 0, "Player init sets flick defaults");
    }
}

/* Regression: a slow steady deliberate pan must not be learned as drift by auto-calibrate
 * (it used to be, and the learned bias then dragged the crosshair back as soon as the hand
 * stopped). Real drift changes still apply: small ones at once, larger ones once confirmed. */
static void test_autocal_ignores_slow_pans(void) {
    const float dt = 1.0f / 144.0f;
    wa_gyro_cfg_t cfg;
    wa_gyro_state_t st;
    wa_gyro_sensor_t sensor;
    float out[2];

    gyro_plain_cfg(&cfg);
    cfg.auto_calibrate = 1;
    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.accel[1] = 9.81f; /* yaw about gravity: the accelerometer cannot see the pan */

    static const float pans[] = { 1.0f, 3.0f, 8.0f };
    for (size_t p = 0; p < sizeof(pans) / sizeof(pans[0]); ++p) {
        wa_gyro_state_init(&st);
        st.calibrated = 1;
        float min_out = 1e9f;
        for (int i = 0; i < 3 * 144; ++i) { /* 3 s steady pan with light tremor */
            sensor.gyro_deg_s[1] = pans[p] + ((i & 1) ? 0.1f : -0.1f);
            wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
            if (i > 144 && fabsf(out[0]) / dt < min_out) min_out = fabsf(out[0]) / dt;
        }
        CHECK(fabsf(st.bias[1]) < 0.05f, "Steady slow pan is not learned as gyro bias");
        CHECK(min_out > pans[p] * 0.5f, "Gyro keeps turning through a long slow pan");
        float back = 0.0f;
        for (int i = 0; i < 2 * 144; ++i) { /* hand stops */
            sensor.gyro_deg_s[1] = (i & 1) ? 0.1f : -0.1f;
            wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
            back += out[0];
        }
        CHECK(fabsf(back) < 0.05f, "No reverse creep after a slow pan stops");
    }

    /* Small real drift change applies after one still window */
    wa_gyro_state_init(&st);
    st.calibrated = 1;
    for (int i = 0; i < 160; ++i) {
        sensor.gyro_deg_s[1] = 0.2f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
    }
    CHECK(approx(st.bias[1], 0.2f, 0.02f), "Small drift change is corrected by one still window");

    /* Larger real drift change applies once it repeats for ~5 s of stillness */
    wa_gyro_state_init(&st);
    st.calibrated = 1;
    for (int i = 0; i < 4 * 144 + 100; ++i) {
        sensor.gyro_deg_s[1] = 1.5f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
    }
    CHECK(st.bias[1] == 0.0f, "Larger bias change waits for confirmation");
    for (int i = 0; i < 2 * 144; ++i) {
        sensor.gyro_deg_s[1] = 1.5f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
    }
    CHECK(approx(st.bias[1], 1.5f, 0.02f), "Persistent larger drift is learned after ~5 still windows");

    /* Uncalibrated first window still calibrates at once */
    wa_gyro_state_init(&st);
    for (int i = 0; i < 160; ++i) {
        sensor.gyro_deg_s[1] = 1.5f;
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, dt, 0, out);
    }
    CHECK(st.calibrated && approx(st.bias[1], 1.5f, 0.02f), "First auto-calibration applies immediately");
}

static void test_ads_stick_multiplier(void) {
    wa_stick_cfg_t cfg;
    wa_stick_cfg_defaults(&cfg);
    CHECK(fabsf(cfg.ads_sensitivity - 0.75f) < 1e-6f, "ADS stick sensitivity defaults to 75%");
    CHECK(fabsf(wa_stick_ads_multiplier(&cfg, 0.0f) - 1.0f) < 1e-6f, "ADS multiplier is 100% at the hip");
    CHECK(fabsf(wa_stick_ads_multiplier(&cfg, 1.0f) - 0.75f) < 1e-6f, "ADS multiplier is 75% at full ADS");
    CHECK(fabsf(wa_stick_ads_multiplier(&cfg, 0.5f) - 0.875f) < 1e-6f, "ADS multiplier blends linearly with the ADS amount");

    /* Same stick input, hip vs ADS: ADS output = 0.75x hip output on both axes */
    wa_stick_state_t hip_st, ads_st;
    wa_stick_state_init(&hip_st);
    wa_stick_state_init(&ads_st);
    float hip[2] = {0, 0}, ads[2] = {0, 0};
    for (int i = 0; i < 30; ++i) {
        wa_process_stick_ads(&cfg, &hip_st, 0.6f, -0.4f, 0.0f, 1.0f / 60.0f, 0, hip);
        wa_process_stick_ads(&cfg, &ads_st, 0.6f, -0.4f, 1.0f, 1.0f / 60.0f, 0, ads);
    }
    float plain[2] = {0, 0};
    wa_stick_state_t plain_st;
    wa_stick_state_init(&plain_st);
    for (int i = 0; i < 30; ++i) wa_process_stick(&cfg, &plain_st, 0.6f, -0.4f, 1.0f / 60.0f, 0, plain);
    CHECK(fabsf(hip[0] - plain[0]) < 1e-6f && fabsf(hip[1] - plain[1]) < 1e-6f,
          "Hip (ads_amount 0) stick output equals plain wa_process_stick (100%)");
    CHECK(fabsf(ads[0] - 0.75f * hip[0]) < 1e-5f && fabsf(ads[1] - 0.75f * hip[1]) < 1e-5f && fabsf(hip[0]) > 0.1f,
          "Full ADS scales both stick axes by 75%");

    cfg.ads_sensitivity = 5.0f;
    CHECK(fabsf(wa_stick_ads_multiplier(&cfg, 1.0f) - 2.0f) < 1e-6f, "ADS multiplier clamps to 200%");
    cfg.ads_sensitivity = 0.0f;
    CHECK(fabsf(wa_stick_ads_multiplier(&cfg, 1.0f) - 0.10f) < 1e-6f, "ADS multiplier clamps to 10%");
    CHECK(fabsf(wa_stick_ads_multiplier(NULL, 1.0f) - 1.0f) < 1e-6f, "ADS multiplier is 1 without a config");

    /* Force Original Aim: unscaled 1:1 pass-through even while aiming */
    cfg.ads_sensitivity = 0.5f;
    float fo[2] = {0, 0};
    wa_process_stick_ads(&cfg, &ads_st, 0.3f, 0.2f, 1.0f, 1.0f / 60.0f, 1, fo);
    CHECK(fabsf(fo[0] - 0.3f) < 1e-6f && fabsf(fo[1] - 0.2f) < 1e-6f, "Force Original Aim ignores the ADS multiplier");

    /* Reset Stick Response restores 75% */
    wa_reset_stick_response(&cfg);
    CHECK(fabsf(cfg.ads_sensitivity - 0.75f) < 1e-6f, "Reset Stick Response restores ADS sensitivity to 75%");
}

static void test_gyro_button_toggle(void) {
    wa_gyro_cfg_t cfg;
    wa_gyro_state_t st;
    wa_gyro_sensor_t sensor;
    float out[2];

    gyro_plain_cfg(&cfg);
    cfg.button_mode = WA_GYRO_BUTTON_TOGGLE;
    wa_gyro_state_init(&st);

    memset(&sensor, 0, sizeof(sensor));
    sensor.available = 1;
    sensor.gyro_deg_s[0] = 20.0f;  /* +pitch */
    sensor.gyro_deg_s[1] = -40.0f; /* +right yaw */

    /* Default initial state: toggled ON */
    CHECK(wa_gyro_toggle_active(&st) == 1, "Toggle mode defaults to ON after init");
    CHECK(wa_gyro_toggle_active(NULL) == 0, "Null state safely reports inactive");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f) && approx(out[1], 2.0f, 1e-3f),
          "Toggle mode initial state (unpressed) passes gyro output");

    /* First press (rising edge): toggles OFF immediately */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 0 && out[0] == 0.0f && out[1] == 0.0f,
          "First press toggles gyro OFF on rising edge");

    /* Holding the button for multiple frames must NOT rapidly re-toggle */
    for (int i = 0; i < 10; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
        CHECK(wa_gyro_toggle_active(&st) == 0 && out[0] == 0.0f && out[1] == 0.0f,
              "Holding button stays OFF without re-toggling");
    }

    /* Releasing the button must NOT flip state */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 0 && out[0] == 0.0f && out[1] == 0.0f,
          "Releasing button keeps gyro OFF");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 0 && out[0] == 0.0f && out[1] == 0.0f,
          "Subsequent unpressed frames stay OFF");

    /* Second press (rising edge): toggles back ON immediately */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 1 && approx(out[0], 4.0f, 1e-3f) && approx(out[1], 2.0f, 1e-3f),
          "Second press toggles gyro back ON");

    /* Holding and releasing again keeps gyro ON */
    for (int i = 0; i < 5; ++i) {
        wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.1f, 0, out);
        CHECK(wa_gyro_toggle_active(&st) == 1 && approx(out[0], 4.0f, 1e-3f),
              "Holding after toggle ON stays ON");
    }
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 1 && approx(out[0], 4.0f, 1e-3f),
          "Releasing after toggle ON stays ON");

    /* Paused frame (dt <= 0) preserves toggle state and edge tracker */
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 1, 0.0f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 1 && out[0] == 0.0f && st.button_prev_held == 0,
          "dt=0 preserves toggle state and previous held edge");

    /* Host helper wa_gyro_set_toggle overrides state cleanly */
    wa_gyro_set_toggle(&st, 0);
    CHECK(wa_gyro_toggle_active(&st) == 0, "wa_gyro_set_toggle(0) switches toggle OFF");
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "Explicitly toggled OFF suppresses gyro");
    wa_gyro_set_toggle(&st, 1);
    CHECK(wa_gyro_toggle_active(&st) == 1, "wa_gyro_set_toggle(1) switches toggle ON");

    /* Composes cleanly with WA_GYRO_AIMING */
    cfg.mode = WA_GYRO_AIMING;
    wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out);
    CHECK(out[0] == 0.0f, "While Aiming + Toggle ON: hip still blocked");
    wa_process_gyro(&cfg, &st, &sensor, 1, 0, 0, 0.1f, 0, out);
    CHECK(approx(out[0], 4.0f, 1e-3f), "While Aiming + Toggle ON: ADS active");
    wa_process_gyro(&cfg, &st, &sensor, 1, 0, 1, 0.1f, 0, out);
    CHECK(wa_gyro_toggle_active(&st) == 0 && out[0] == 0.0f,
          "While Aiming + Toggle press: toggles OFF even while ADS");
    wa_process_gyro(&cfg, &st, &sensor, 1, 0, 0, 0.1f, 0, out);
    CHECK(out[0] == 0.0f, "While Aiming + Toggle OFF: stays blocked while ADS");
}

static void test_anti_deadzone(void) {
    wa_stick_cfg_t cfg;
    wa_stick_cfg_defaults(&cfg);
    CHECK(cfg.anti_deadzone == 0.0f, "Anti-deadzone defaults to 0 (off)");

    /* Default 0 gives the exact old output for every non-Classic curve */
    static const float old_balanced[4] = { 0.16f, 0.00f, 1.00f, 0.84f };
    cfg.inner_deadzone = 0.10f;
    cfg.outer_deadzone = 0.90f;
    cfg.sensitivity = 1.5f;
    cfg.curve = WA_CURVE_BALANCED;
    int exact = 1;
    for (int i = 0; i <= 20; ++i) {
        float d = (float)i / 20.0f;
        float n = (d - 0.10f) / (0.90f - 0.10f); /* same expression as the core */
        n = n < 0.0f ? 0.0f : (n > 1.0f ? 1.0f : n);
        exact &= wa_curve_output(&cfg, d) == wa_bezier_eval(old_balanced, n) * 1.5f;
    }
    CHECK(exact, "anti_deadzone = 0 is bit-identical to the old Balanced output");

    /* 0.1: just past the inner deadzone reads ~0.1, full deflection still reads 1 * sens */
    cfg.anti_deadzone = 0.10f;
    cfg.sensitivity = 1.0f;
    CHECK(wa_curve_output(&cfg, 0.10f) == 0.0f && wa_curve_output(&cfg, 0.05f) == 0.0f,
          "Anti-deadzone: still 0 inside the inner deadzone");
    CHECK(approx(wa_curve_output(&cfg, 0.1001f), 0.10f, 1e-3f), "Anti-deadzone: output starts at 0.1 just past inner");
    CHECK(approx(wa_curve_output(&cfg, 1.0f), 1.0f, 1e-5f), "Anti-deadzone: full deflection still reads 1");
    cfg.sensitivity = 2.0f;
    CHECK(approx(wa_curve_output(&cfg, 0.95f), 2.0f, 1e-5f), "Anti-deadzone: full deflection reads 1 * sensitivity");
    cfg.sensitivity = 1.0f;
    {
        float n = 0.5f;
        float expect = 0.10f + 0.90f * wa_bezier_eval(old_balanced, n);
        CHECK(approx(wa_curve_output(&cfg, 0.10f + n * 0.80f), expect, 1e-5f),
              "Anti-deadzone scales the curve into [ad, 1]");
    }

    /* Radial stick path uses it too (diagonal, direction preserved) */
    wa_stick_state_t st;
    wa_stick_state_init(&st);
    cfg.boost_mode = WA_BOOST_OFF;
    float out[2];
    wa_process_stick(&cfg, &st, 0.0715f, 0.0715f, 1.0f / 60.0f, 0, out);
    CHECK(approx(hypotf(out[0], out[1] / cfg.vertical_sens), 0.10f, 2e-3f) && out[0] > 0.0f,
          "Anti-deadzone applies to wa_process_stick just past the inner deadzone");
    wa_process_stick(&cfg, &st, 0.05f, 0.0f, 1.0f / 60.0f, 0, out);
    CHECK(out[0] == 0.0f && out[1] == 0.0f, "Anti-deadzone: process_stick is 0 inside the inner deadzone");

    /* Clamped to 0.40, and not applied to Classic */
    cfg.anti_deadzone = 0.9f;
    CHECK(approx(wa_curve_output(&cfg, 0.1001f), 0.40f, 1e-3f), "Anti-deadzone clamps to 0.40");
    cfg.curve = WA_CURVE_CLASSIC;
    cfg.anti_deadzone = 0.2f;
    CHECK(approx(wa_curve_output(&cfg, 0.05f), 0.05f, 1e-6f), "Anti-deadzone is not applied to Classic");

    /* Graph exposes the step, and custom handles start at it */
    wa_select_curve(&cfg, WA_CURVE_CUSTOM1);
    cfg.anti_deadzone = 0.2f;
    cfg.sensitivity = 1.0f;
    wa_curve_graph_t g;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(approx(g.anti_deadzone_y, 0.2f, 1e-6f) && approx(g.anchor0[1], 0.2f, 1e-6f) &&
          approx(g.anchor0[0], 0.10f, 1e-6f), "Graph reports the anti-deadzone step at the inner deadzone");
    cfg.curve = WA_CURVE_CLASSIC;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.anti_deadzone_y == 0.0f, "Graph: no anti-deadzone step for Classic");

    /* Reset Stick Response clears it */
    cfg.anti_deadzone = 0.3f;
    wa_reset_stick_response(&cfg);
    CHECK(cfg.anti_deadzone == 0.0f, "Reset Stick Response clears the anti-deadzone");
}

static void test_curve_slopes(void) {
    wa_stick_cfg_t cfg;
    wa_stick_cfg_defaults(&cfg);
    wa_curve_graph_t g;

    cfg.curve = WA_CURVE_CLASSIC;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == 0.0f && g.end_slope == 0.0f && g.peak_slope == 0.0f &&
          !g.warn_dead_start && !g.warn_steep_edge, "Classic: slopes 0, no warnings");

    cfg.curve = WA_CURVE_LINEAR;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == 1.0f && g.end_slope == 1.0f && g.peak_slope == 1.0f &&
          !g.warn_dead_start && !g.warn_steep_edge, "Linear: slopes 1/1/1, no warnings");

    cfg.curve = WA_CURVE_STEADY;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == 0.0f && approx(g.end_slope, 1.5f, 1e-6f) && approx(g.peak_slope, 1.5f, 1e-6f) &&
          g.warn_dead_start && !g.warn_steep_edge, "Steady: slopes 0/1.5/1.5, dead-start warning");

    /* Balanced (0.16, 0, 1, 0.84): flat start and a vertical edge, so both warnings */
    cfg.curve = WA_CURVE_BALANCED;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == 0.0f && g.end_slope == WA_SLOPE_INFINITE && g.warn_dead_start && g.warn_steep_edge &&
          g.peak_slope > WA_SLOPE_STEEP_EDGE && g.peak_slope < WA_SLOPE_INFINITE,
          "Balanced: start 0, infinite end, both warnings, finite sampled peak");

    /* Glide presets: start = y1/x1, end = (1-y2)/(1-x2), no warnings */
    static const float expect[4][2] = { { 0.40f, 2.0f }, { 0.40f, 1.8333f }, { 0.3636f, 2.1053f }, { 0.60f, 1.3333f } };
    for (int c = 0; c < 4; ++c) {
        cfg.curve = (wa_curve_t)(WA_CURVE_GLIDE_PRECISE + c);
        wa_build_curve_graph(&cfg, 0.0f, 65, &g);
        CHECK(approx(g.start_slope, expect[c][0], 1e-3f) && approx(g.end_slope, expect[c][1], 1e-3f) &&
              !g.warn_dead_start && !g.warn_steep_edge && g.peak_slope >= g.end_slope - 0.05f &&
              g.peak_slope < WA_SLOPE_STEEP_EDGE,
              "Glide presets: slope readout and no warnings");
    }

    /* Custom: thresholds and sentinels */
    wa_select_curve(&cfg, WA_CURVE_CUSTOM1);
    const float old_seed[4] = { 0.40f, 0.00f, 0.75f, 1.00f };
    memcpy(cfg.bezier, old_seed, sizeof(old_seed));
    wa_curve_points_changed(&cfg);
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == 0.0f && g.end_slope == 0.0f && g.warn_dead_start && !g.warn_steep_edge,
          "Old custom seed reads as a dead start that levels off at the top");

    const float vert[4] = { 0.00f, 0.30f, 1.00f, 0.70f };
    memcpy(cfg.bezier, vert, sizeof(vert));
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(g.start_slope == WA_SLOPE_INFINITE && g.end_slope == WA_SLOPE_INFINITE &&
          !g.warn_dead_start && g.warn_steep_edge, "x1 = 0 / x2 = 1 give the infinite sentinel");

    const float steep[4] = { 0.30f, 0.07f, 0.80f, 0.40f };
    memcpy(cfg.bezier, steep, sizeof(steep));
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(approx(g.start_slope, 0.2333f, 1e-3f) && !g.warn_dead_start &&
          approx(g.end_slope, 3.0f, 1e-4f) && g.warn_steep_edge,
          "Start slope 0.23 is not dead; end slope 3.0 is steep");

    const float degenerate[4] = { 0.00f, 0.00f, 1.00f, 1.00f };
    memcpy(cfg.bezier, degenerate, sizeof(degenerate));
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(approx(g.start_slope, 1.0f, 1e-6f) && approx(g.end_slope, 1.0f, 1e-6f) && g.warn_steep_edge,
          "Handles on both anchors: straight line slopes, x2 = 1 still warns");

    /* Slopes ignore sensitivity, deadzones and anti-deadzone */
    cfg.curve = WA_CURVE_GLIDE;
    cfg.sensitivity = 2.0f;
    cfg.inner_deadzone = 0.2f;
    cfg.anti_deadzone = 0.3f;
    wa_build_curve_graph(&cfg, 0.0f, 65, &g);
    CHECK(approx(g.start_slope, 0.40f, 1e-4f) && approx(g.end_slope, 1.8333f, 1e-3f),
          "Slope readout is of the unit curve");
}

/* The 24-step bisection wa_bezier_eval used before the Newton-Raphson solver (reference) */
static float old_bezier_eval(const float pts[4], float x) {
    float target = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
    if (target <= 0.0f) return 0.0f;
    if (target >= 1.0f) return 1.0f;
    float x1 = pts[0], y1 = pts[1], x2 = pts[2], y2 = pts[3];
    float lo = 0.0f, hi = 1.0f, t = target;
    for (int i = 0; i < 24; ++i) {
        float u = 1.0f - t;
        float xt = 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t;
        if (xt < target) lo = t; else hi = t;
        t = 0.5f * (lo + hi);
    }
    float u = 1.0f - t;
    return 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t;
}

static void test_bezier_newton_matches_bisection(void) {
    static const float presets[][4] = {
        { 0.16f, 0.00f, 1.00f, 0.84f }, /* Balanced */
        { 0.40f, 0.16f, 0.70f, 0.40f }, { 0.30f, 0.12f, 0.70f, 0.45f },
        { 0.22f, 0.08f, 0.81f, 0.60f }, { 0.25f, 0.15f, 0.70f, 0.60f }, /* Glide */
        { 0.40f, 0.00f, 0.75f, 1.00f }, /* old custom seed */
        { 0.25f, 0.25f, 0.75f, 0.75f }, /* straight line */
    };
    float worst = 0.0f;
    for (size_t p = 0; p < sizeof(presets) / sizeof(presets[0]); ++p) {
        for (int i = 0; i <= 2000; ++i) {
            float x = (float)i / 2000.0f;
            float d = fabsf(wa_bezier_eval(presets[p], x) - old_bezier_eval(presets[p], x));
            if (d > worst) worst = d;
        }
    }
    CHECK(worst <= 1e-4f, "Newton Bezier matches the old bisection for presets and edge cases");

    /* Random valid control points (deterministic LCG) */
    unsigned int seed = 12345u;
    float worst_rand = 0.0f;
    for (int c = 0; c < 2000; ++c) {
        float pts[4];
        for (int k = 0; k < 4; ++k) {
            seed = seed * 1664525u + 1013904223u;
            pts[k] = (float)(seed >> 8) / 16777215.0f;
        }
        for (int i = 0; i <= 200; ++i) {
            seed = seed * 1664525u + 1013904223u;
            float x = (i % 2) ? (float)(seed >> 8) / 16777215.0f : (float)i / 200.0f;
            float d = fabsf(wa_bezier_eval(pts, x) - old_bezier_eval(pts, x));
            if (d > worst_rand) worst_rand = d;
        }
    }
    CHECK(worst_rand <= 1e-4f, "Newton Bezier matches the old bisection for random control points");

    /* Degenerate handles with flat or vertical tangents: compare with a double-precision
     * solve (the old 24-step bisection itself is ~2.5e-3 off at the flat inflection of
     * (1, 0, 0, 1), which Newton with the bisection fallback resolves). */
    static const float edges[][4] = {
        { 0.00f, 0.00f, 1.00f, 1.00f }, { 0.00f, 1.00f, 1.00f, 0.00f },
        { 1.00f, 0.00f, 0.00f, 1.00f }, { 0.00f, 0.50f, 0.00f, 0.50f },
        { 1.00f, 0.50f, 1.00f, 0.50f }, { 1.00f, 1.00f, 1.00f, 1.00f },
    };
    float worst_edge = 0.0f;
    for (size_t p = 0; p < sizeof(edges) / sizeof(edges[0]); ++p) {
        for (int i = 0; i <= 2000; ++i) {
            double x = (double)i / 2000.0;
            double lo = 0.0, hi = 1.0, t = x;
            for (int k = 0; k < 100; ++k) {
                t = 0.5 * (lo + hi);
                double u = 1.0 - t;
                double xt = 3.0 * u * u * t * edges[p][0] + 3.0 * u * t * t * edges[p][2] + t * t * t;
                if (xt < x) lo = t; else hi = t;
            }
            double u = 1.0 - t;
            double y = (i == 0) ? 0.0 : (i == 2000) ? 1.0
                     : 3.0 * u * u * t * edges[p][1] + 3.0 * u * t * t * edges[p][3] + t * t * t;
            float d = (float)fabs((double)wa_bezier_eval(edges[p], (float)x) - y);
            if (d > worst_edge) worst_edge = d;
        }
    }
    CHECK(worst_edge <= 1e-4f, "Newton Bezier is accurate for degenerate control points");
    if (worst > 1e-4f || worst_rand > 1e-4f || worst_edge > 1e-4f) {
        fprintf(stderr, "  worst diffs: preset %.3g, random %.3g, degenerate %.3g\n",
                (double)worst, (double)worst_rand, (double)worst_edge);
    }
}

int main(void) {
    test_curves_and_bezier();
    test_radial_deadzone_and_diagonals();
    test_look_accel_ramp_decay_and_vertical();
    test_curve_graph_helper();
    test_gyro_pipeline_and_calibration();
    test_resets_force_original_and_safety();
    test_gyro_settings_set();
    test_flick_stick();
    test_autocal_ignores_slow_pans();
    test_ads_stick_multiplier();
    test_gyro_button_toggle();
    test_anti_deadzone();
    test_curve_slopes();
    test_bezier_newton_matches_bisection();

    if (g_failures > 0) {
        fprintf(stderr, "weighty_aim tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("weighty_aim tests: ALL PASSED (14 suites)\n");
    return 0;
}
