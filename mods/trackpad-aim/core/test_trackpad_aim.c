/*
 * test_trackpad_aim.c - Standalone pure-C11 unit tests for trackpad_aim (and the shared
 * tc_look_accel curve it reuses from touch-controls).
 */

#include "trackpad_aim.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
            g_failures++;                                                     \
        }                                                                     \
    } while (0)

static int approx(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

/* Linear (no accel, no smoothing, no inertia) context on a device */
static void make_linear(tpa_ctx_t* ctx, int pads, float aspect, float sens) {
    tpa_init(ctx);
    tpa_set_device(ctx, pads, aspect);
    ctx->cfg.accel.accel = 0.0f;
    ctx->cfg.sens_x      = sens;
    ctx->cfg.sens_y      = sens;
}

static void test_defaults_and_pad_pick(void) {
    tpa_ctx_t ctx;
    tpa_init(&ctx);
    CHECK(ctx.cfg.enabled == 1 && ctx.cfg.inertia == 0, "Defaults: enabled, no inertia");
    CHECK(ctx.cfg.single_pad_area == TPA_AREA_WHOLE && ctx.cfg.multi_pad == TPA_PAD_RIGHT, "Defaults: whole pad, right pad");
    CHECK(ctx.cfg.accel.accel > 0.0f, "Defaults: acceleration on");
    CHECK(ctx.cfg.sens_x == 100.0f && ctx.cfg.sens_y == 100.0f, "Defaults: 100 deg per pad height on X and Y");
    CHECK(tpa_aim_pad(&ctx) == -1, "No device: no aim pad");

    tpa_set_device(&ctx, 1, 0.0f);
    CHECK(tpa_aim_pad(&ctx) == 0 && approx(ctx.aspect, TPA_ASPECT_DUALSHOCK, 1e-6f), "One pad: pad 0, DualShock aspect");
    tpa_set_device(&ctx, 2, 0.0f);
    CHECK(tpa_aim_pad(&ctx) == 1 && approx(ctx.aspect, TPA_ASPECT_SQUARE, 1e-6f), "Steam Deck: right pad (1) aims, square");
    ctx.cfg.multi_pad = TPA_PAD_LEFT;
    CHECK(tpa_aim_pad(&ctx) == 0, "Multi pad Left option picks pad 0");
    tpa_set_device(&ctx, 9, 1.0f);
    CHECK(ctx.num_pads == TPA_MAX_PADS, "Pad count is clamped");
}

static void test_linear_swipe_units_and_signs(void) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 1, 2.0f, 100.0f);
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.20f, 0.50f) == 1, "Down claims the aim finger");
    CHECK(tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.30f, 0.40f) == 1, "Move drives aim");
    const tpa_output_t* o = tpa_update(&ctx, 1.0f / 60.0f);
    /* x: 0.1 pad widths * aspect 2 = 0.2 pad heights * 100; y: 0.1 up = +10 */
    CHECK(approx(o->dx, 20.0f, 1e-4f) && approx(o->dy, 10.0f, 1e-4f), "Travel in pad heights; +x right, +y up");
    CHECK(o->touching && o->any_down && approx(o->gain, 1.0f, 1e-6f), "Touching, gain 1 with accel off");

    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(o->dx == 0.0f && o->dy == 0.0f, "Travel consumed once");

    ctx.cfg.invert_y = 1;
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.30f, 0.30f);
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(approx(o->dy, -10.0f, 1e-4f), "Invert Y flips pitch");

    /* Lift with the final position counted, then motion of the lifted finger is ignored */
    tpa_touch(&ctx, 0, 0, TPA_UP, 0.35f, 0.30f);
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.90f, 0.30f);
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(approx(o->dx, 10.0f, 1e-4f) && !o->touching, "UP position counts; stray motion after UP ignored");

    /* Paused frame keeps travel for the next real frame */
    tpa_touch(&ctx, 0, 1, TPA_DOWN, 0.50f, 0.50f);
    tpa_touch(&ctx, 0, 1, TPA_MOVE, 0.55f, 0.50f);
    o = tpa_update(&ctx, 0.0f);
    CHECK(o->dx == 0.0f, "dt 0: no output");
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(approx(o->dx, 10.0f, 1e-4f), "dt 0: travel preserved for the next frame");
}

static void test_single_pad_area_and_second_finger(void) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 1, 2.0f, 100.0f);
    ctx.cfg.single_pad_area = TPA_AREA_RIGHT_HALF;
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.30f, 0.5f) == 0, "Right half: left-half finger does not aim");
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.40f, 0.5f);
    CHECK(tpa_touch(&ctx, 0, 1, TPA_DOWN, 0.70f, 0.5f) == 1, "Right half: right-half finger aims");
    tpa_touch(&ctx, 0, 1, TPA_MOVE, 0.40f, 0.5f); /* May roam into the left half once claimed */
    const tpa_output_t* o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(approx(o->dx, -60.0f, 1e-3f), "Only the claimed finger turns, and it keeps tracking across the midline");
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.80f, 0.5f) == 0, "A second finger never steals the aim");

    ctx.cfg.single_pad_area = TPA_AREA_WHOLE;
    tpa_reset(&ctx);
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.10f, 0.5f) == 1, "Whole pad: anywhere aims");
}

static void test_steam_deck_pads_and_any_down(void) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 2, TPA_ASPECT_SQUARE, 100.0f);
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.5f, 0.5f) == 0, "Deck: left pad does not aim by default");
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.9f, 0.5f);
    const tpa_output_t* o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(o->dx == 0.0f && o->any_down && !o->touching, "Deck: left pad finger reported as any_down only");
    CHECK(tpa_touch(&ctx, 1, 0, TPA_DOWN, 0.5f, 0.5f) == 1, "Deck: right pad aims");
    tpa_touch(&ctx, 1, 0, TPA_MOVE, 0.6f, 0.5f);
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(approx(o->dx, 10.0f, 1e-4f), "Deck: square pad, x travel is unscaled");
    tpa_touch(&ctx, 0, 0, TPA_UP, 0.9f, 0.5f);
    tpa_touch(&ctx, 1, 0, TPA_UP, 0.6f, 0.5f);
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(!o->any_down && !o->touching, "All fingers up");
    CHECK(tpa_touch(&ctx, 2, 0, TPA_DOWN, 0.5f, 0.5f) == 0 && tpa_touch(&ctx, 1, 99, TPA_DOWN, 0.5f, 0.5f) == 0,
          "Out-of-range pad / finger ignored");
}

/* Swipe at constant pad speed for `secs`, sampled at hz; returns total yaw */
static float swipe_total(float hz, float speed_pad_w, float secs, int with_accel) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 2, 1.0f, 100.0f);
    if (with_accel) {
        tpa_cfg_t d;
        tpa_cfg_defaults(&d);
        ctx.cfg.accel = d.accel;
    }
    const float dt    = 1.0f / hz;
    const int   steps = (int)(secs * hz + 0.5f);
    float       x = 0.05f, total = 0.0f;
    tpa_touch(&ctx, 1, 0, TPA_DOWN, x, 0.5f);
    for (int i = 0; i < steps; ++i) {
        x += speed_pad_w * dt;
        tpa_touch(&ctx, 1, 0, TPA_MOVE, x, 0.5f);
        total += tpa_update(&ctx, dt)->dx;
    }
    return total;
}

static void test_acceleration(void) {
    /* Slow swipe (1 pad-h/s, below the 3 pad-h/s threshold): exactly linear */
    const float slow_lin = swipe_total(60.0f, 1.0f, 0.5f, 0);
    const float slow_acc = swipe_total(60.0f, 1.0f, 0.5f, 1);
    CHECK(approx(slow_acc, slow_lin, 1e-3f) && approx(slow_lin, 50.0f, 1e-2f), "Slow swipe: 1:1 below threshold");

    /* Fast swipe (12 pad-h/s): boosted, and capped */
    const float fast_lin = swipe_total(60.0f, 12.0f, 0.07f, 0);
    const float fast_acc = swipe_total(60.0f, 12.0f, 0.07f, 1);
    CHECK(fast_acc > fast_lin * 1.3f && fast_acc <= fast_lin * TPA_ACCEL_MAX + 1e-3f, "Fast swipe: accelerated, capped");

    /* Frame-rate independence of the accelerated turn (shared Simpson-averaged curve) */
    const float a30  = swipe_total(30.0f, 10.0f, 0.1f, 1);
    const float a144 = swipe_total(144.0f, 10.0f, 0.1f, 1);
    CHECK(fabsf(a30 - a144) / a144 < 0.05f, "Accelerated turn within 5% at 30 vs 144 Hz");

    /* Shared curve sanity: gain is 1 at threshold, monotonic, capped */
    tpa_cfg_t c;
    tpa_cfg_defaults(&c);
    CHECK(tc_accel_gain(&c.accel, c.accel.threshold) == 1.0f, "Gain exactly 1 at threshold");
    CHECK(tc_accel_gain(&c.accel, 8.0f) > tc_accel_gain(&c.accel, 5.0f), "Gain rises with speed");
    CHECK(tc_accel_gain(&c.accel, 1e6f) == c.accel.accel_max, "Gain capped");
    float gy = 0.0f, sp = 0.0f;
    const float gx = tc_accel_step(&c.accel, &sp, 0.5f, 1.0f / 60.0f, &gy);
    CHECK(gx > 1.0f && approx(gy, 1.0f + (gx - 1.0f) * c.accel.y_scale, 1e-6f), "Vertical gets y_scale of the extra gain");
}

static void test_inertia(void) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 1, 1.0f, 100.0f);
    ctx.cfg.inertia  = 1;
    ctx.cfg.friction = 4.0f;
    const float dt   = 1.0f / 120.0f;
    /* Flick at 3 pad-h/s = 300 deg/s, then lift */
    float x = 0.1f;
    tpa_touch(&ctx, 0, 0, TPA_DOWN, x, 0.5f);
    for (int i = 0; i < 20; ++i) {
        x += 3.0f * dt;
        tpa_touch(&ctx, 0, 0, TPA_MOVE, x, 0.5f);
        tpa_update(&ctx, dt);
    }
    tpa_touch(&ctx, 0, 0, TPA_UP, x, 0.5f);
    const tpa_output_t* o = tpa_update(&ctx, dt);
    CHECK(o->rolling, "Flick release starts rolling");
    const float v0 = ctx.roll[0];
    CHECK(v0 > 250.0f && v0 <= 300.5f, "Roll starts near the release speed");

    float coast = 0.0f, prev = 1e9f;
    int   mono  = 1, frames = 0;
    while (tpa_update(&ctx, dt)->rolling && frames < 2000) {
        if (ctx.out.dx > prev + 1e-5f) mono = 0;
        prev = ctx.out.dx;
        coast += ctx.out.dx;
        frames++;
    }
    coast += ctx.out.dx; /* Last (stopping) frame */
    CHECK(mono && frames > 10 && frames < 2000, "Roll decays smoothly and stops");
    /* Exponential coast distance v0 / f, minus the tail below the 10% stop speed */
    CHECK(coast > 0.85f * v0 / 4.0f && coast <= v0 / 4.0f + 1e-2f, "Coast distance ~ v0 / friction");

    /* Catch: a new touch stops the roll at once */
    x = 0.1f;
    tpa_touch(&ctx, 0, 0, TPA_DOWN, x, 0.5f);
    for (int i = 0; i < 20; ++i) {
        x += 3.0f * dt;
        tpa_touch(&ctx, 0, 0, TPA_MOVE, x, 0.5f);
        tpa_update(&ctx, dt);
    }
    tpa_touch(&ctx, 0, 0, TPA_UP, x, 0.5f);
    tpa_update(&ctx, dt);
    tpa_update(&ctx, dt);
    CHECK(ctx.rolling, "Rolling again");
    tpa_touch(&ctx, 0, 1, TPA_DOWN, 0.5f, 0.5f);
    o = tpa_update(&ctx, dt);
    CHECK(!o->rolling && o->dx == 0.0f, "Touching the pad catches the trackball");
    tpa_touch(&ctx, 0, 1, TPA_UP, 0.5f, 0.5f);
    o = tpa_update(&ctx, dt);
    CHECK(!o->rolling, "Lifting a still finger does not roll");

    /* Slow release does not roll; inertia off never rolls */
    x = 0.1f;
    tpa_touch(&ctx, 0, 0, TPA_DOWN, x, 0.5f);
    for (int i = 0; i < 20; ++i) {
        x += 0.3f * dt; /* 30 deg/s < 60 deg/s minimum */
        tpa_touch(&ctx, 0, 0, TPA_MOVE, x, 0.5f);
        tpa_update(&ctx, dt);
    }
    tpa_touch(&ctx, 0, 0, TPA_UP, x, 0.5f);
    CHECK(!tpa_update(&ctx, dt)->rolling, "Slow release does not roll");

    ctx.cfg.inertia = 0;
    x = 0.1f;
    tpa_touch(&ctx, 0, 0, TPA_DOWN, x, 0.5f);
    for (int i = 0; i < 20; ++i) {
        x += 3.0f * dt;
        tpa_touch(&ctx, 0, 0, TPA_MOVE, x, 0.5f);
        tpa_update(&ctx, dt);
    }
    tpa_touch(&ctx, 0, 0, TPA_UP, x, 0.5f);
    tpa_update(&ctx, dt);
    CHECK(!tpa_update(&ctx, dt)->rolling && ctx.out.dx == 0.0f, "Inertia off: stops dead on release");
}

static void test_disabled_and_safety(void) {
    tpa_ctx_t ctx;
    make_linear(&ctx, 1, 2.0f, 100.0f);
    ctx.cfg.enabled = 0;
    CHECK(tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.5f, 0.5f) == 0, "Disabled: fingers do not aim");
    const tpa_output_t* o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(o->dx == 0.0f && o->any_down, "Disabled: zero output, any_down still reported");

    make_linear(&ctx, 1, 2.0f, 100.0f);
    tpa_touch(&ctx, 0, 0, TPA_DOWN, 0.5f, 0.5f);
    tpa_touch(&ctx, 0, 0, TPA_MOVE, NAN, 0.5f);
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 2.0f, -1.0f); /* Clamped to the pad */
    ctx.cfg.sens_x = INFINITY;
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(isfinite(o->dx) && isfinite(o->dy) && approx(o->dx, 2000.0f, 1e-2f), "NaN ignored, coords and sens clamped");
    ctx.cfg.enabled = 0;
    o = tpa_update(&ctx, 1.0f / 60.0f);
    ctx.cfg.enabled = 1;
    tpa_touch(&ctx, 0, 0, TPA_MOVE, 0.9f, 0.0f);
    tpa_reset(&ctx);
    o = tpa_update(&ctx, 1.0f / 60.0f);
    CHECK(o->dx == 0.0f && !o->any_down && !o->touching, "Reset drops fingers and pending travel");
}

int main(void) {
    test_defaults_and_pad_pick();
    test_linear_swipe_units_and_signs();
    test_single_pad_area_and_second_finger();
    test_steam_deck_pads_and_any_down();
    test_acceleration();
    test_inertia();
    test_disabled_and_safety();

    if (g_failures == 0) {
        printf("test_trackpad_aim: ALL TESTS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_trackpad_aim: %d FAILURE(S)\n", g_failures);
    return 1;
}
