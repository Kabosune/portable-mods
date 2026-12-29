// SPDX-License-Identifier: GPL-3.0-only
/* test_web_swing_fx.c - Webs, wall threads, dust and sounds: usable numbers, no overflow, and they end. */
#include "web_swing_fx.h"
#include "web_swing_sound.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails;
#define CHECK(c) do { if (!(c) && g_fails++ < 40) printf("  FAIL line %d: %s\n", __LINE__, #c); } while (0)

static wsf_line_t g_line[WSF_STRAND_LINES + 1];

/* a wall at y = 30 and a floor at z = 0 */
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

static int usable(const float* v, int n) {
    for (int i = 0; i < n; i++) {
        if (!isfinite(v[i])) {
            return 0;
        }
    }
    return 1;
}
static void check_lines(int n, int max) {
    CHECK(n >= 0 && n <= max);
    for (int i = 0; i < n; i++) {
        CHECK(usable(g_line[i].a, 3) && usable(g_line[i].b, 3) && g_line[i].ra >= 0 && g_line[i].rb >= 0 && g_line[i].ra < 1);
        CHECK(g_line[i].shade >= 0 && g_line[i].shade <= 1.001f);
    }
}
static float apart(const float a[3], const float b[3]) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void fly(float fps, const wsf_params_t* params, int bad) {
    ws_state_t swing;
    ws_input_t in;
    ws_output_t out;
    wsf_state_t fx;
    static wsf_scene_t scene;
    int webs = 0, loose = 0, splats = 0, dust = 0, marks = 0;
    memset(&in, 0, sizeof in);
    ws_state_init(&swing);
    wsf_state_init(&fx);
    in.pos[2] = 20;
    in.fwd[1] = 1;
    in.body_height_m = 1.8f;
    in.cam_fwd[1] = 0.8f;
    in.cam_fwd[2] = 0.6f;
    in.cam_right[0] = 1;
    in.cam_up[1] = -0.6f;
    in.cam_up[2] = 0.8f;
    in.cam_fov_y_rad = 0.87f;
    in.allowed = 1;
    in.raycast = ray;
    in.toggle_pressed = 1;
    for (int i = 0; i < (int)(14 * fps); i++) {
        float t = (float)i / fps;
        for (int k = 0; k < 3; k++) {
            in.cam_pos[k] = in.pos[k] - in.cam_fwd[k] * 4 + (k == 2 ? 1.9f : 0);
        }
        in.dt_sec = 1 / fps;
        if (bad && i % 9 == 4) {
            static const float BAD[4] = { 0, NAN, -1, INFINITY };
            in.dt_sec = BAD[i / 9 % 4];
        }
        in.fire_held = t > 0.3f && t < 6 && fmodf(t, 1.4f) < 0.9f;
        ws_step(0, &in, &swing, &out);
        in.toggle_pressed = 0;
        const float hands[2][3] = { { in.pos[0] + 0.2f, in.pos[1], in.pos[2] + 2 }, { in.pos[0] - 0.2f, in.pos[1], in.pos[2] + 2 } };
        wsf_step(params, &in, &swing, &out, i & 1 && bad ? 0 : hands, &fx, &scene);
        for (int s = 0; s < 2; s++) {
            if (scene.strand[s].on) {
                CHECK(usable(&scene.strand[s].p[0][0], WSF_POINTS * 3));
                check_lines(wsf_strand_lines(&scene.strand[s], in.cam_pos, g_line, WSF_STRAND_LINES), WSF_STRAND_LINES);
                check_lines(wsf_strand_lines(&scene.strand[s], in.pos, g_line, 7), 7);
            }
        }
        if (out.web_on && scene.strand[0].on && !bad) {
            const float both[3] = { in.pos[0], in.pos[1], in.pos[2] + 2 }; /* web_hand 1: two hands, the web starts between them */
            CHECK(apart(scene.strand[0].p[0], out.web_hand ? both : hands[0]) < 0.01f);
            CHECK(out.web_age_sec < 0.2f || apart(scene.strand[0].p[WSF_POINTS - 1], out.web_anchor) < 0.01f);
        }
        webs += scene.strand[0].on;
        loose += scene.strand[1].on;
        for (int s = 0; s < WSF_SPLATS; s++) {
            splats += scene.splat[s].on;
            if (scene.splat[s].on) {
                check_lines(wsf_splat_lines(&scene.splat[s], g_line, WSF_SPLAT_LINES), WSF_SPLAT_LINES);
            }
        }
        CHECK(scene.puffs >= 0 && scene.puffs <= WSF_PUFFS && (scene.puffs == 0 || usable(scene.puff[0].at, scene.puffs * 5)));
        dust += scene.puffs;
        marks += scene.aim_on;
        for (int k = 0; k < 6; k++) {
            CHECK(scene.loop[k] >= 0 && scene.loop[k] <= 1);
        }
        if (out.holds_player) {
            memcpy(in.pos, out.pos, sizeof in.pos);
            memcpy(in.vel, out.vel, sizeof in.vel);
            memcpy(in.fwd, out.fwd, sizeof in.fwd);
        }
    }
    wsf_params_t p;
    wsf_params_defaults(&p);
    p = params ? *params : p;
    CHECK(p.webs ? webs > 30 && loose > 10 && splats > 30 : !webs && !loose && !splats);
    CHECK(p.dust ? dust > 0 : !dust);
    CHECK(p.aim_marker ? marks > 0 : !marks);
    CHECK(!scene.strand[0].on && !scene.strand[1].on && !scene.puffs); /* all gone in the end */
    for (int s = 0; s < WSF_SPLATS; s++) {
        CHECK(!scene.splat[s].on);
    }
}

static void test_scene(void) {
    static const float FPS[3] = { 30, 60, 120 };
    const wsf_params_t none = { 0, 0, 0, 0 };
    for (int i = 0; i < 3; i++) {
        fly(FPS[i], 0, 0);
        fly(FPS[i], 0, 1);
    }
    fly(60, &none, 0);
    wsf_step(0, 0, 0, 0, 0, 0, 0);
    CHECK(wsf_strand_lines(0, 0, g_line, 5) == 0 && wsf_splat_lines(0, g_line, 5) == 0);
    const float hand[3] = { 0, 0, 1 }, elbow[3] = { 0, 0, 1.26f }, top[3] = { 0, 1, 0 };
    check_lines(wsf_cuff_lines(hand, elbow, top, g_line, WSF_CUFF_LINES), WSF_CUFF_LINES);
    CHECK(wsf_cuff_lines(hand, elbow, top, g_line, WSF_CUFF_LINES) == WSF_CUFF_LINES);
    check_lines(wsf_cuff_lines(hand, hand, top, g_line, WSF_CUFF_LINES), WSF_CUFF_LINES);
}

static int loudest(wss_state_t* s, float seconds, float volume) {
    int16_t b[512];
    int top = 0;
    for (int left = (int)(seconds * 48000); left > 0; left -= 256) {
        wss_render(s, b, 256, volume);
        for (int i = 0; i < 512; i++) {
            top = abs(b[i]) > top ? abs(b[i]) : top;
        }
    }
    return top;
}

static void test_sound(void) {
    static wss_state_t s;
    wss_init(&s, 48000);
    CHECK(loudest(&s, 0.2f, 1) == 0 && !wss_sounding(&s));
    static const uint32_t HEARD[] = { WS_EV_EQUIP, WS_EV_UNEQUIP, WS_EV_FIRE, WS_EV_SWING_START, WS_EV_CANNOT, WS_EV_RELEASE, WS_EV_LAND, WS_EV_HIT };
    for (unsigned i = 0; i < sizeof HEARD / sizeof *HEARD; i++) {
        wss_init(&s, 48000);
        wss_events(&s, HEARD[i]);
        int top = loudest(&s, 0.5f, 1);
        CHECK(top > 200 && top <= 32767);
        loudest(&s, 6, 1);
        CHECK(!wss_sounding(&s) && loudest(&s, 0.1f, 1) == 0);
    }
    for (int l = 0; l < WSS_LOOPS; l++) {
        float loop[WSS_LOOPS] = { 0 };
        loop[l] = 1;
        wss_init(&s, 44100);
        wss_loops(&s, loop);
        CHECK(loudest(&s, 1.5f, 1) > 100);
        wss_loops(&s, 0);
        loudest(&s, 4, 1);
        CHECK(!wss_sounding(&s));
    }
    float wild[WSS_LOOPS] = { NAN, INFINITY, -5, 100, 1, 1 };
    wss_init(&s, -7);
    CHECK(s.rate == 48000);
    for (int i = 0; i < 40; i++) {
        wss_events(&s, 0xffffffffu);
        wss_loops(&s, wild);
        loudest(&s, 0.05f, i & 1 ? 2 : NAN);
    }
    CHECK(isfinite(s.loop[0].vol) && isfinite(s.loop[1].vol));
    wss_init(&s, 48000);
    wss_events(&s, WS_EV_FIRE);
    CHECK(loudest(&s, 0.5f, 0) == 0);
    wss_render(0, 0, 10, 1);
    wss_events(0, 1);
}

int main(void) {
    int before = g_fails;
    test_scene();
    printf("%s webs, wall threads, dust, marker, cuffs\n", g_fails == before ? "PASS" : "FAIL");
    before = g_fails;
    test_sound();
    printf("%s sounds\n", g_fails == before ? "PASS" : "FAIL");
    return g_fails != 0;
}
