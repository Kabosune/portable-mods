// SPDX-License-Identifier: GPL-3.0-only
/*
 * test_web_swing_anim.c - The poses by themselves: usable numbers, no jumps, hands on the web, feet on the floor.
 * That they leave the swing alone, and match the original's choice of clips, is test_parity_with_layers.c.
 */
#include "web_swing_anim.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fails;
#define CHECK(c) do { if (!(c) && g_fails++ < 40) printf("  FAIL line %d: %s\n", __LINE__, #c); } while (0)

/* ---- a street: a floor and two walls 24 m apart ---- */
static int ray(const float a[3], const float b[3], ws_ray_kind_t kind, ws_raycast_hit_t* hit, void* ctx) {
    (void)kind, (void)ctx;
    static const struct { int axis; float at, normal; } PLANE[3] = { { 2, 0, 1 }, { 0, -12, 1 }, { 0, 12, -1 } };
    float best = 2;
    for (int i = 0; i < 3; i++) {
        int k = PLANE[i].axis;
        float da = (a[k] - PLANE[i].at) * PLANE[i].normal, db = (b[k] - PLANE[i].at) * PLANE[i].normal;
        if (da >= 0 && db < 0 && da / (da - db) < best) {
            float t = da / (da - db);
            if (i && a[2] + (b[2] - a[2]) * t > 60) {
                continue;
            }
            best = t;
            memset(hit, 0, sizeof *hit);
            hit->normal[k] = PLANE[i].normal;
            for (int n = 0; n < 3; n++) {
                hit->point[n] = a[n] + (b[n] - a[n]) * t;
            }
        }
    }
    return best <= 1;
}

typedef struct flight {
    ws_state_t swing;
    ws_input_t in;
    ws_output_t out;
    wsa_state_t anim;
    wsa_output_t body;
    wsa_params_t style;
    ws_params_t tune;
    unsigned dice;
    float left, yaw, stick[2];
} flight_t;

static float roll(flight_t* f) {
    f->dice = f->dice * 1103515245u + 12345u;
    return (float)(f->dice >> 8 & 0xffff) / 65535;
}

static void begin(flight_t* f, unsigned dice, wsa_style_t style) {
    memset(f, 0, sizeof *f);
    ws_state_init(&f->swing);
    wsa_state_init(&f->anim);
    wsa_params_defaults(&f->style);
    f->style.style = style;
    ws_params_defaults(&f->tune);
    f->dice = dice * 7919 + 17;
    f->in.pos[2] = 25;
    f->in.fwd[1] = 1;
    f->in.body_height_m = 1.8f;
    f->in.cam_fov_y_rad = 0.87f;
    f->in.allowed = 1;
    f->in.raycast = ray;
}

static void step(flight_t* f, float dt) {
    ws_input_t* in = &f->in;
    f->left -= dt > 0 && dt < 1 ? dt : 0;
    if (f->left <= 0) {
        static const float HOLD[6] = { 0.15f, 0.7f, 1.1f, 1.6f, 2.4f, 5 }, FREE[4] = { 0.4f, 0.8f, 1.5f, 4 };
        in->fire_held = !in->fire_held;
        f->left = in->fire_held ? HOLD[(int)(roll(f) * 5.99f)] : FREE[(int)(roll(f) * 3.99f)];
        f->yaw += (roll(f) - 0.5f) * 1.2f;
        f->stick[0] = roll(f) < 0.5f ? 0 : roll(f) * 2 - 1;
        f->stick[1] = roll(f) < 0.7f ? 1 : -0.5f;
    }
    float s = sinf(f->yaw), c = cosf(f->yaw), up = 0.35f, level = sqrtf(1 - up * up);
    const float fwd[3] = { -s * level, c * level, up }, right[3] = { c, s, 0 }, top[3] = { s * up, -c * up, level };
    memcpy(in->cam_fwd, fwd, sizeof fwd);
    memcpy(in->cam_right, right, sizeof right);
    memcpy(in->cam_up, top, sizeof top);
    for (int i = 0; i < 3; i++) {
        in->cam_pos[i] = in->pos[i] - fwd[i] * 4 + (i == 2 ? 1.9f : 0);
    }
    in->stick_right = f->stick[0];
    in->stick_forward = f->stick[1];
    in->toggle_pressed = !f->swing.on;
    in->dt_sec = dt;
    ws_step(&f->tune, in, &f->swing, &f->out);
    const ws_input_t given = *in;
    if (f->out.holds_player) {
        memcpy(in->pos, f->out.pos, sizeof in->pos);
        memcpy(in->vel, f->out.vel, sizeof in->vel);
        memcpy(in->fwd, f->out.fwd, sizeof in->fwd);
    } else if (dt > 0 && dt < 1) { /* on foot: along the street */
        in->pos[2] = fmaxf(in->pos[2] - 6 * dt, 0);
        in->vel[0] = in->vel[2] = 0;
        in->vel[1] = 5;
        in->pos[1] += 5 * dt;
        float to = -atan2f(in->fwd[0], in->fwd[1]) * expf(-6 * dt); /* turns towards the street, not at once */
        in->fwd[0] = -sinf(to);
        in->fwd[1] = cosf(to);
        in->fwd[2] = 0;
    }
    wsa_input_t a;
    memset(&a, 0, sizeof a);
    a.swing_input = &given;
    a.swing_state = &f->swing;
    a.swing = &f->out;
    memcpy(a.pos, in->pos, sizeof a.pos);
    memcpy(a.fwd, in->fwd, sizeof a.fwd);
    a.eye = given.cam_pos;
    wsa_step(&f->style, &a, &f->anim, &f->body);
}

static void check_numbers(const wsa_output_t* b) {
    int ok = isfinite(b->hips[0]) && isfinite(b->hips[1]) && isfinite(b->hips[2]) && isfinite(b->eye_yaw) && isfinite(b->eye_up);
    for (int j = 0; j < WSA_JOINTS; j++) {
        const float* sets[2] = { b->rot[j], b->world_rot[j] };
        for (int i = 0; i < 2; i++) {
            const float* q = sets[i];
            ok = ok && fabsf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] - 1) < 1e-3f; /* false for NaN too */
        }
        ok = ok && isfinite(b->world_pos[j][0]) && isfinite(b->world_pos[j][1]) && isfinite(b->world_pos[j][2]);
    }
    for (int h = 0; h < 2; h++) {
        ok = ok && b->grip[h] >= -0.001f && b->grip[h] <= 1.001f && b->spread[h] >= -0.001f && b->spread[h] <= 1.001f;
        for (int i = 0; i < 5; i++) {
            ok = ok && b->finger[h][i][0] >= -0.001f && b->finger[h][i][0] < 1.8f && b->finger[h][i][1] >= -0.001f && b->finger[h][i][1] < 2;
        }
        ok = ok && isfinite(b->web_hand[h][0]) && isfinite(b->web_hand[h][1]) && isfinite(b->web_hand[h][2]);
    }
    CHECK(ok);
}

static float turned(const float a[4], const float b[4]) { /* degrees */
    float d = fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
    return d >= 1 ? 0 : 2 * acosf(d) * 57.29578f;
}
static float apart(const float a[3], const float b[3]) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* Random flights: every number usable, and no joint further in one frame than a fast body goes. */
static void test_flights(void) {
    static const int FPS[3] = { 30, 60, 120 };
    int clips[80] = { 0 }, kinds = 0;
    for (int rate = 0; rate < 3; rate++) {
        float worst = 0, far = 0, landing = 0;
        const char *worst_clip = "", *far_clip = "";
        for (unsigned n = 0; n < 36; n++) {
            flight_t f;
            wsa_output_t was;
            ws_mode_t mode = WS_OFF;
            begin(&f, n, n % 6 == 3 ? WSA_MINIMAL : n % 6 == 5 ? WSA_CLASSIC : WSA_FULL);
            for (int i = 0; i < 25 * FPS[rate]; i++) {
                was = f.body;
                step(&f, 1.0f / (float)FPS[rate]);
                /* on the frame of a landing the floor stops the feet and nothing else, so the knees fold at once */
                int landed = mode == WS_AIR && f.out.mode != WS_AIR && f.out.mode != WS_SWING;
                mode = f.out.mode;
                check_numbers(&f.body);
                if (f.body.clip >= 0 && f.body.clip < 80) {
                    clips[f.body.clip] = 1;
                }
                if (i < 2) {
                    continue;
                }
                for (int j = 1; j < WSA_JOINTS; j++) {
                    float t = turned(was.rot[j], f.body.rot[j]), a[3], b[3];
                    for (int k = 0; k < 3; k++) {
                        a[k] = was.world_pos[j][k] - was.hips[k];
                        b[k] = f.body.world_pos[j][k] - f.body.hips[k];
                    }
                    if (landed) {
                        landing = fmaxf(landing, t);
                    } else if (t > worst) {
                        worst = t;
                        worst_clip = f.body.clip_name;
                    }
                    if (apart(a, b) > far) {
                        far = apart(a, b);
                        far_clip = f.body.clip_name;
                    }
                }
            }
        }
        printf("  %3d fps: in one frame at most %.1f degrees (%s), %.1f on a landing, and %.3f m from the hips (%s)\n",
               FPS[rate], worst, worst_clip, landing, far, far_clip);
        CHECK(worst < 1500.0f / (float)FPS[rate] + 4);
        CHECK(landing < 65);
        CHECK(far < 31.0f / (float)FPS[rate]);
    }
    for (int i = 0; i < 80; i++) {
        kinds += clips[i];
    }
    printf("  %d different clips\n", kinds);
    CHECK(kinds >= 40);
}

/* Far beyond the speeds the poses were made at: they stay calm, keep to the web, and every own move gets its turn. */
static void test_speed(void) {
    static const float TOP[3] = { 1, 3, WS_NO_TOP_SPEED };
    static const char* seen[80];
    int moves = 0;
    for (int k = 0; k < 3; k++) {
        float fastest = 0, worst = 0, gap = 0, step_ = 0;
        const char* worst_move = "";
        for (unsigned n = 0; n < 40; n++) {
            flight_t f;
            begin(&f, 700 + n, WSA_FULL);
            f.tune.top_speed = TOP[k];
            f.tune.accel = k ? 3.0f : 1;
            f.tune.carry = k ? 1.0f : 0;
            f.in.pos[2] = 60;
            ws_mode_t mode = WS_OFF;
            for (int i = 0; i < 1800; i++) {
                wsa_output_t was = f.body;
                step(&f, 1 / 60.0f);
                const wsa_output_t* b = &f.body;
                check_numbers(b);
                int landed = mode == WS_AIR && f.out.mode != WS_AIR && f.out.mode != WS_SWING;
                mode = f.out.mode;
                const float* v = f.out.vel;
                fastest = fmaxf(fastest, sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
                int m = 0;
                while (m < moves && strcmp(seen[m], b->move_name)) m++;
                if (m == moves && *b->move_name) seen[moves++] = b->move_name;
                for (int j = 1; i > 2 && !landed && j < WSA_JOINTS; j++) {
                    float t = turned(was.rot[j], b->rot[j]);
                    if (t > worst) worst = t, worst_move = b->move_name;
                }
                if (i > 2 && !landed) step_ = fmaxf(step_, turned(was.world_rot[WSA_CHEST], b->world_rot[WSA_CHEST]));
                if (f.out.web_on && f.out.web_hand == 0 && f.out.web_age_sec > 0.5f) { /* the web hand is on the line */
                    const float *s = b->world_pos[WSA_UPPER_ARM_R], *h = b->web_hand[0];
                    float d = apart(s, f.out.web_anchor), along = 0;
                    for (int a = 0; a < 3; a++) along += (h[a] - s[a]) * (f.out.web_anchor[a] - s[a]) / fmaxf(d, 0.01f);
                    float l = apart(h, s);
                    gap += d > 2 ? sqrtf(fmaxf(l * l - along * along, 0)) > 0.25f : 0;
                }
            }
        }
        printf("  up to %3.0f m/s: a joint turns at most %.1f degrees in a frame (%s), the chest %.1f; web hand off the line in %.0f of 72000 frames\n", fastest, worst, worst_move, step_, gap);
        CHECK(worst < 40 && step_ < 30 && gap < 2500);
        CHECK(k == 0 || fastest > 45);
    }
    printf("  %d own moves seen\n", moves);
    CHECK(moves >= 30);
}

/* Full's own numbers never reach the swing or the choice of clips; the same flight looks the same again. */
static void test_same_again(void) {
    for (unsigned n = 0; n < 6; n++) {
        flight_t a, b;
        begin(&a, 900 + n, WSA_FULL);
        begin(&b, 900 + n, WSA_FULL);
        for (int i = 0; i < 1200; i++) {
            step(&a, 1 / 60.0f);
            step(&b, 1 / 60.0f);
            CHECK(!memcmp(a.body.rot, b.body.rot, sizeof a.body.rot));
        }
    }
}

static void test_bad_time(void) {
    static const float BAD[6] = { 0, -1, NAN, INFINITY, -INFINITY, 1e30f };
    for (unsigned n = 0; n < 12; n++) {
        flight_t f;
        begin(&f, 100 + n, n & 1 ? WSA_FULL : WSA_MINIMAL);
        for (int i = 0; i < 600; i++) {
            step(&f, i % 7 == 3 ? 0.4f : i % 5 ? 1 / 60.0f : 0.002f);
            check_numbers(&f.body);
            wsa_output_t was = f.body;
            step(&f, BAD[i % 5]); /* paused: the same pose; an arm may follow a web thrown on the last step */
            check_numbers(&f.body);
            for (int j = 1; j < WSA_JOINTS; j++) {
                CHECK(turned(was.rot[j], f.body.rot[j]) < (j >= WSA_UPPER_ARM_L && j <= WSA_HAND_R ? 12 : 5));
            }
            if (i % 50 == 49) {
                step(&f, BAD[5]);
                check_numbers(&f.body);
            }
        }
    }
}

static void test_hands_and_feet(void) {
    int on_web = 0, near_web = 0, skids = 0, on_floor = 0, rolls = 0;
    float lowest = 1, under = 1;
    for (unsigned n = 0; n < 60; n++) {
        flight_t f;
        wsa_skeleton_t k;
        begin(&f, 300 + n, n % 4 == 0 ? WSA_MINIMAL : n % 4 == 3 ? WSA_CLASSIC : WSA_FULL);
        wsa_skeleton_default(&k, 1.8f);
        float hip = k.offset[WSA_HIPS][2], skid = 0;
        for (int i = 0; i < 1200; i++) {
            step(&f, 1 / 60.0f);
            const wsa_output_t* b = &f.body;
            if (f.out.web_on && f.out.web_age_sec > 0.35f) { /* the hand is on the line from the shoulder to the wall */
                int right = f.style.style == WSA_MINIMAL || f.out.web_hand == 0;
                const float *shoulder = b->world_pos[WSA_UPPER_ARM_L + right], *hand = b->web_hand[!right];
                float d = apart(shoulder, f.out.web_anchor), along = 0;
                for (int a = 0; a < 3; a++) {
                    along += (hand[a] - shoulder[a]) * (f.out.web_anchor[a] - shoulder[a]) / fmaxf(d, 0.01f);
                }
                on_web++;
                near_web += along > 0.1f;
                CHECK(apart(hand, b->world_pos[WSA_HAND_L + right]) < 0.2f);
            }
            skid = f.out.mode == WS_SKID ? skid + 1 / 60.0f : 0;
            if (!strcmp(b->move_name, "g_roll")) { /* over the shoulder: nothing of the body through the floor */
                rolls++;
                for (int j = 0; j < WSA_JOINTS; j++) {
                    under = fminf(under, b->world_pos[j][2]);
                }
            } else if (skid > 0.25f && strcmp(b->clip_name, "wall")) {
                float low = 1e9f;
                for (int e = 0; e < 4; e++) {
                    const float *s = e & 1 ? k.toe : k.heel, *q = b->world_rot[WSA_FOOT_L + e / 2];
                    float z = 2 * (q[0] * q[2] - q[1] * q[3]) * s[0] + 2 * (q[1] * q[2] + q[0] * q[3]) * s[1] + (1 - 2 * (q[0] * q[0] + q[1] * q[1])) * s[2];
                    low = fminf(low, b->world_pos[WSA_FOOT_L + e / 2][2] + z * hip);
                }
                skids++;
                on_floor += fabsf(low) < 0.06f;
                lowest = fminf(lowest, low);
            }
        }
    }
    printf("  hand towards the web in %d of %d frames; a sole on the floor in %d of %d skid frames, lowest %.3f m; %d frames of rolls, lowest joint %.3f m\n", near_web, on_web, on_floor, skids, lowest, rolls, under);
    CHECK(rolls > 20 && under > -0.02f);
    CHECK(on_web > 5000 && near_web > on_web * 0.95);
    CHECK(skids > 100 && on_floor > skids * 0.93 && lowest > -0.08f);
}

static void test_styles(void) {
    flight_t f;
    wsa_host_pose_t host;
    memset(&host, 0, sizeof host);
    for (int j = 0; j < WSA_JOINTS; j++) {
        host.rot[j][0] = sinf(0.02f * (float)j);
        host.rot[j][3] = cosf(0.02f * (float)j);
    }
    host.hips[2] = 0.9f;
    host.grip[0] = 0.5f;
    begin(&f, 5, WSA_OFF);
    for (int i = 0; i < 900; i++) {
        step(&f, 1 / 60.0f);
        CHECK(!f.body.active && f.body.upper == 0 && f.body.lower == 0);
        const ws_input_t given = f.in;
        wsa_input_t a;
        memset(&a, 0, sizeof a);
        a.swing_input = &given;
        a.swing_state = &f.swing;
        a.swing = &f.out;
        a.host = &host;
        memcpy(a.pos, f.in.pos, sizeof a.pos);
        memcpy(a.fwd, f.in.fwd, sizeof a.fwd);
        wsa_state_t copy = f.anim;
        wsa_output_t body;
        wsa_step(&f.style, &a, &copy, &body);
        for (int j = 1; j < WSA_JOINTS; j++) {
            CHECK(turned(body.rot[j], host.rot[j]) < 0.1f);
        }
        CHECK(body.grip[0] == 0.5f);
    }
    /* changing it mid-air blends */
    for (unsigned n = 0; n < 6; n++) {
        begin(&f, 40 + n, WSA_FULL);
        for (int i = 0; i < 1200; i++) {
            wsa_output_t was = f.body;
            f.style.style = (wsa_style_t)(i / 97 % 4);
            step(&f, 1 / 60.0f);
            check_numbers(&f.body);
            for (int j = 1; i > 2 && j < WSA_JOINTS; j++) {
                CHECK(turned(was.rot[j], f.body.rot[j]) < 60);
            }
        }
    }
}

static void test_skeleton(void) {
    static const float HEIGHT[4] = { 0.9f, 1.3f, 1.8f, 2.4f };
    for (int j = 0; j < WSA_JOINTS; j++) {
        CHECK(wsa_joint_parent((wsa_joint_t)j) < j && wsa_joint_name((wsa_joint_t)j)[0]);
    }
    for (int i = 0; i < 4; i++) { /* the bones keep their lengths, whatever the size */
        flight_t f;
        wsa_skeleton_t k;
        begin(&f, 77, WSA_FULL);
        f.in.body_height_m = HEIGHT[i];
        wsa_skeleton_default(&k, HEIGHT[i]);
        for (int n = 0; n < 900; n++) {
            step(&f, 1 / 60.0f);
            check_numbers(&f.body);
            for (int j = 1; j < WSA_JOINTS; j++) {
                const float* o = k.offset[j];
                float l = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
                CHECK(fabsf(apart(f.body.world_pos[j], f.body.world_pos[wsa_joint_parent((wsa_joint_t)j)]) - l) < 2e-3f);
            }
        }
    }
}

static void test_nothing(void) { /* missing pointers and nonsense do no harm */
    flight_t f;
    wsa_output_t out;
    wsa_input_t a;
    memset(&a, 0, sizeof a);
    begin(&f, 1, WSA_FULL);
    wsa_step(0, 0, &f.anim, &out);
    wsa_step(0, &a, &f.anim, &out);
    wsa_step(0, &a, 0, &out);
    wsa_state_init(0);
    wsa_params_defaults(0);
    wsa_skeleton_default(0, 1.8f);
    for (int i = 0; i < 300; i++) {
        step(&f, 1 / 60.0f);
    }
    a.swing_input = &f.in;
    a.swing_state = &f.swing;
    a.swing = &f.out;
    const float eye[3] = { NAN, INFINITY, 0 };
    a.eye = eye;
    a.pos[0] = NAN;
    a.fwd[1] = INFINITY;
    wsa_step(0, &a, &f.anim, 0);
    wsa_step(0, &a, &f.anim, &out);
    f.style.style = (wsa_style_t)99;
    for (int i = 0; i < 300; i++) {
        step(&f, 1 / 60.0f);
        check_numbers(&f.body);
    }
}

int main(void) {
    static const struct { const char* name; void (*run)(void); } T[] = {
        { "random flights at 30, 60 and 120 fps", test_flights }, { "bad delta time", test_bad_time },
        { "much faster than 0.1.1", test_speed }, { "the same flight again", test_same_again },
        { "hands on the web, feet on the floor", test_hands_and_feet }, { "Off, Full, Minimal, Classic", test_styles },
        { "skeleton", test_skeleton }, { "missing and broken input", test_nothing }
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        int before = g_fails;
        T[i].run();
        printf("%s %s\n", g_fails == before ? "PASS" : "FAIL", T[i].name);
        fflush(stdout);
    }
    return g_fails != 0;
}
