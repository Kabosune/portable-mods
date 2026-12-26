// SPDX-License-Identifier: GPL-3.0-only
/* test_pad.c - Simulated controllers for the test page's mapping, and one that is pulled out in the middle of a swing. */
#include "pad.h"
#include "../core/web_swing.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fails;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s\n", __LINE__, #c); g_fails++; } } while (0)

static const pad_settings_t SET = { 1, 0 };

static pad_report_t plugged(int layout, int axes, int buttons) {
    pad_report_t r;
    memset(&r, 0, sizeof r);
    r.connected = 1;
    r.layout = layout;
    r.axes = axes;
    r.buttons = buttons;
    return r;
}
static pad_out_t feed(pad_state_t* s, const pad_report_t* r, float dt) {
    pad_raw_t raw;
    pad_out_t o;
    pad_read(r, &raw);
    pad_step(&SET, &raw, dt, s, &o);
    return o;
}

static void test_dead_zones(void) {
    CHECK(pad_stick_axis(0.09f) == 0 && pad_stick_axis(-0.0999f) == 0);
    CHECK(fabsf(pad_stick_axis(0.55f) - 0.5f) < 1e-6f && fabsf(pad_stick_axis(-0.55f) + 0.5f) < 1e-6f);
    CHECK(pad_stick_axis(1) == 1 && pad_stick_axis(-1) == -1 && pad_stick_axis(7) == 1);
    CHECK(pad_stick_axis(NAN) == 0 && pad_stick_axis(INFINITY) == 0);
    float last = -2;
    for (int i = -1000; i <= 1000; i++) { /* never back, never a jump */
        float v = pad_stick_axis((float)i / 1000);
        CHECK(v >= last && (i == -1000 || v - last < 0.002f));
        last = v;
    }
    pad_state_t s = { 0 };
    pad_report_t r = plugged(PAD_STANDARD, 4, 17);
    r.axis[2] = r.axis[3] = 0.08f; /* a worn stick, 0.113 from the middle */
    pad_out_t o = feed(&s, &r, 0.016f);
    CHECK(o.look_right == 0 && o.look_up == 0 && !o.used);
    r.axis[1] = -1; /* pushed away from the player */
    o = feed(&s, &r, 0.016f);
    CHECK(o.stick_forward == 1 && o.stick_right == 0 && o.used);
}

static void test_look(void) {
    float turned[3];
    for (int i = 0; i < 3; i++) { /* the same angle in a second at every frame rate */
        static const int FPS[3] = { 30, 60, 144 };
        pad_state_t s = { 0 };
        pad_report_t r = plugged(PAD_STANDARD, 4, 17);
        r.axis[2] = 0.7f;
        r.axis[3] = -0.3f;
        turned[i] = 0;
        for (int f = 0; f < FPS[i]; f++) {
            pad_out_t o = feed(&s, &r, 1.0f / (float)FPS[i]);
            CHECK(o.look_right > 0 && o.look_up > 0);
            turned[i] += o.look_right;
        }
    }
    CHECK(fabsf(turned[0] - turned[1]) < 1e-3f && fabsf(turned[2] - turned[1]) < 1e-3f);

    pad_state_t s = { 0 };
    pad_raw_t raw;
    pad_out_t a, b;
    pad_report_t r = plugged(PAD_STANDARD, 4, 17);
    r.axis[3] = -1;
    pad_read(&r, &raw);
    pad_step(&SET, &raw, 0.01f, &s, &a);
    pad_settings_t other = { 2, 1 };
    pad_step(&other, &raw, 0.01f, &s, &b);
    CHECK(a.look_up > 0 && fabsf(b.look_up + 2 * a.look_up) < 1e-6f);
    const float bad[4] = { 0, -1, NAN, INFINITY };
    for (int i = 0; i < 4; i++) {
        pad_step(&SET, &raw, bad[i], &s, &a);
        CHECK(a.look_up == 0 && a.look_right == 0);
    }
    pad_step(&SET, &raw, 5, &s, &a); /* a long stutter doesn't spin the player round */
    CHECK(a.look_up < 0.3f);
}

static void test_trigger(void) {
    pad_state_t s = { 0 };
    pad_report_t r = plugged(PAD_STANDARD, 4, 17);
    static const struct { float pull; int held; } STEP[] = {
        { 1, 0 }, { 0.25f, 0 }, { 1, 0 },          /* held while it was plugged in: not before it has been let go */
        { 0.1f, 0 }, { 0.3f, 0 }, { 0.36f, 1 }, { 0.3f, 1 }, { 0.21f, 1 }, { 0.19f, 0 }, { 0.3f, 0 }, { 1, 1 }, { NAN, 0 }
    };
    for (unsigned i = 0; i < sizeof STEP / sizeof *STEP; i++) {
        r.button[PAD_RT] = STEP[i].pull;
        if (feed(&s, &r, 0.016f).fire != STEP[i].held) {
            printf("  FAIL trigger step %u\n", i);
            g_fails++;
        }
    }
}

static void test_buttons(void) {
    pad_state_t s = { 0 };
    pad_report_t r = plugged(PAD_STANDARD, 4, 17);
    feed(&s, &r, 0.016f);
    r.button[PAD_SOUTH] = 1;
    CHECK(feed(&s, &r, 0.016f).jump);
    CHECK(!feed(&s, &r, 0.016f).jump); /* once a press */
    r.button[PAD_SOUTH] = 0;
    r.button[PAD_RIGHT] = 1;
    pad_out_t o = feed(&s, &r, 0.016f);
    CHECK(!o.toggle && !o.jump && o.nav == 8);
    r.button[PAD_RIGHT] = 0;
    feed(&s, &r, 0.016f);
    r.button[PAD_L] = 1;
    feed(&s, &r, 0.016f);
    r.button[PAD_RIGHT] = 1;
    o = feed(&s, &r, 0.016f);
    CHECK(o.toggle && !o.camera);
    r.button[PAD_RIGHT] = 0;
    r.button[PAD_LEFT] = 1;
    o = feed(&s, &r, 0.016f);
    CHECK(o.camera && !o.toggle);
    r.button[PAD_START] = r.button[PAD_BACK] = 1;
    o = feed(&s, &r, 0.016f);
    CHECK(o.menu && o.restart);

    r = plugged(PAD_STANDARD, 4, 17); /* Nintendo: A is the right one */
    r.nintendo = 1;
    feed(&s, &r, 0.016f);
    r.button[PAD_SOUTH] = 1;
    o = feed(&s, &r, 0.016f);
    CHECK(!o.jump && o.cancel);
    r.button[PAD_EAST] = 1;
    o = feed(&s, &r, 0.016f);
    CHECK(o.jump && o.confirm && !o.cancel);

    r = plugged(PAD_STANDARD, 4, 17); /* a direction held in the settings: once, a pause, then again and again */
    feed(&s, &r, 0.016f);
    r.button[PAD_DOWN] = 1;
    int n = 0;
    for (int i = 0; i < 60; i++) {
        n += feed(&s, &r, 1 / 60.0f).nav == 2;
    }
    CHECK(n >= 6 && n <= 8);
}

static void test_layouts(void) {
    pad_state_t s = { 0 };
    pad_report_t r = plugged(PAD_XPAD, 8, 11);
    CHECK(!feed(&s, &r, 0.016f).fire); /* its triggers say "half way" until they are touched */
    r.axis[2] = r.axis[5] = -1;
    CHECK(!feed(&s, &r, 0.016f).fire);
    r.axis[5] = 0.5f;
    r.axis[3] = 1;
    r.axis[6] = 1;
    r.button[4] = 1;
    pad_out_t o = feed(&s, &r, 0.016f);
    CHECK(o.fire && o.look_right > 0 && o.look_up == 0 && o.toggle);
    r.button[7] = 1;
    CHECK(feed(&s, &r, 0.016f).menu);

    memset(&s, 0, sizeof s);
    r = plugged(PAD_SONY, 10, 14);
    r.axis[3] = r.axis[4] = -1; /* triggers, also there as buttons */
    r.axis[9] = 1.28571f;       /* d-pad at rest */
    o = feed(&s, &r, 0.016f);
    CHECK(o.nav == 0 && o.look_right == 0 && o.look_up == 0);
    r.button[1] = 1; /* cross */
    r.button[7] = 1;
    r.axis[5] = 1;
    r.axis[9] = 0.14286f; /* down */
    o = feed(&s, &r, 0.016f);
    CHECK(o.jump && o.fire && o.look_up < 0 && o.nav == 2);
    r.axis[9] = 0; /* never touched */
    CHECK(feed(&s, &r, 0.016f).nav == 0);

    r = plugged(PAD_UNKNOWN, 99, -3); /* nonsense about its size stays inside the arrays */
    feed(&s, &r, 0.016f);
    r = plugged(PAD_XPAD, 2, 4);
    feed(&s, &r, 0.016f);
}

/* ---- one wall to hang on, one floor, and a controller that goes away ---- */
static int ray(const float a[3], const float b[3], ws_ray_kind_t kind, ws_raycast_hit_t* hit, void* ctx) {
    (void)kind, (void)ctx;
    float t = 2;
    int axis = 1;
    if (a[1] < 30 && b[1] > 30) {
        t = (30 - a[1]) / (b[1] - a[1]);
    }
    if (a[2] > 0 && b[2] < 0 && a[2] / (a[2] - b[2]) < t) {
        t = a[2] / (a[2] - b[2]);
        axis = 2;
    }
    if (t > 1) {
        return 0;
    }
    memset(hit, 0, sizeof *hit);
    for (int i = 0; i < 3; i++) {
        hit->point[i] = a[i] + (b[i] - a[i]) * t;
    }
    hit->normal[axis] = axis == 1 ? -1.0f : 1.0f;
    return 1;
}

static void test_unplugged_on_a_web(void) {
    ws_state_t swing;
    ws_input_t in;
    ws_output_t out;
    pad_state_t s = { 0 };
    pad_report_t r = plugged(PAD_STANDARD, 4, 17);
    memset(&in, 0, sizeof in);
    ws_state_init(&swing);
    in.pos[2] = 20;
    in.fwd[1] = 1;
    in.body_height_m = 1.8f;
    in.cam_pos[1] = -4;
    in.cam_pos[2] = 22;
    in.cam_fwd[1] = 0.8f;
    in.cam_fwd[2] = 0.6f;
    in.cam_right[0] = 1;
    in.cam_up[1] = -0.6f;
    in.cam_up[2] = 0.8f;
    in.cam_fov_y_rad = 0.87f;
    in.allowed = 1;
    in.raycast = ray;
    in.dt_sec = 1 / 60.0f;
    in.toggle_pressed = 1;
    int swung = 0, let_go = 0, unplugged = 0;
    for (int i = 0; i < 90; i++) {
        r.button[PAD_RT] = i > 5 ? 0.9f : 0;
        r.axis[1] = -1;
        if (i == 60) {
            memset(&r, 0, sizeof r); /* the cable */
        }
        pad_out_t o = feed(&s, &r, in.dt_sec);
        unplugged += o.unplugged;
        in.fire_held = o.fire;
        in.stick_forward = o.stick_forward;
        in.stick_right = o.stick_right;
        ws_step(0, &in, &swing, &out);
        in.toggle_pressed = 0;
        if (i >= 60) {
            CHECK(!o.fire && o.stick_forward == 0 && !out.web_on);
            let_go += (out.events & WS_EV_RELEASE) != 0;
            i = i > 60 ? 90 : i;
        } else {
            swung += out.web_on;
        }
        if (out.holds_player) {
            memcpy(in.pos, out.pos, sizeof in.pos);
            memcpy(in.vel, out.vel, sizeof in.vel);
            memcpy(in.fwd, out.fwd, sizeof in.fwd);
        }
    }
    CHECK(swung > 30 && let_go == 1 && unplugged == 1);
    r = plugged(PAD_STANDARD, 4, 17); /* back again with the trigger down */
    r.button[PAD_RT] = 1;
    CHECK(!feed(&s, &r, 0.016f).fire);
}

int main(void) {
    static const struct { const char* name; void (*run)(void); } T[] = {
        { "dead zones", test_dead_zones }, { "looking", test_look }, { "trigger", test_trigger }, { "buttons", test_buttons },
        { "layouts", test_layouts }, { "unplugged on a web", test_unplugged_on_a_web }
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        int before = g_fails;
        T[i].run();
        printf("%s %s\n", g_fails == before ? "PASS" : "FAIL", T[i].name);
    }
    return g_fails != 0;
}
