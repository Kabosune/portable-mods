// SPDX-License-Identifier: MIT
/* test_courier.c - Unit tests of the courier. */
#include "courier.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failed;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { if (failed++ < 20) { printf("line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static void run(float fps, float speed, float* slide, float* sunk) {
    courier_t c;
    sp_state_t s;
    sp_skeleton_t k;
    courier_init(&c);
    sp_state_init(&s);
    sp_skeleton_default(&k, 1.8f);
    float y = 0, dt = 1 / fps, was[2][3];
    int stands[2] = { 0, 0 };
    *slide = *sunk = 0;
    for (int n = 0; (float)n < 6 * fps; n++) {
        float t = (float)n * dt, z = 0;
        float vel[3] = { 0, t > 1 && t < 4 ? speed : 0, 0 };
        int ground = 1;
        if (t > 4.5f && t < 5.1f) { /* a jump */
            z = 2.94f * (t - 4.5f) - 4.9f * (t - 4.5f) * (t - 4.5f);
            vel[2] = 2.94f - 9.8f * (t - 4.5f);
            ground = 0;
        }
        y += vel[1] * dt;
        sp_pose_t base;
        sp_output_t o;
        sp_input_t in;
        sp_params_t p;
        courier_part_t part[COURIER_PARTS];
        courier_pose(&c, &k, vel, ground, z, dt, &base);
        memset(&in, 0, sizeof in);
        sp_params_default(&p);
        p.looseness = 0; /* its feet are placed exactly */
        in.base = &base;
        in.forward[1] = in.up[2] = 1;
        in.hips[1] = y;
        in.hips[2] = z + k.offset[SP_HIPS][2];
        memcpy(in.velocity, vel, sizeof vel);
        sp_step(&p, &k, &in, dt, &s, &o);
        courier_scarf(&c, &o, vel, dt);
        int parts = courier_parts(&c, &o, part);
        CHECK(parts > 60 && parts <= COURIER_PARTS, "%d parts", parts);
        for (int i = 0; i < parts; i++) {
            float sum = part[i].ra + part[i].rb + part[i].flat, far = 0;
            for (int m = 0; m < 3; m++) {
                sum += part[i].a[m] + part[i].b[m] + part[i].side[m];
                far = fmaxf(far, fabsf(part[i].a[m] - o.pos[SP_HIPS][m]));
            }
            CHECK(isfinite(sum) && far < 1.8f, "part %d at %.2f s", i, t);
        }
        for (int f = 0; f < 2; f++) {
            float* foot = o.pos[SP_FOOT_L + f];
            stands[f] = foot[2] < k.sole + .0008f ? stands[f] + 1 : 0;
            if (t > 2 && t < 3.9f && stands[f] > 2) {
                *slide = fmaxf(*slide, fabsf(foot[1] - was[f][1]) * fps);
            }
            *sunk = ground ? fmaxf(*sunk, k.sole - foot[2]) : *sunk;
            memcpy(was[f], foot, sizeof was[f]);
        }
    }
}

int main(void) {
    static const float FPS[3] = { 30, 60, 120 }, SPEED[2] = { 1.4f, 5.5f };
    for (int i = 0; i < 6; i++) {
        float slide, sunk;
        run(FPS[i % 3], SPEED[i / 3], &slide, &sunk);
        printf("%.1f m/s at %.0f fps: a standing foot slides at most %.2f m/s, sinks %.1f cm\n", SPEED[i / 3], FPS[i % 3], slide, sunk * 100);
        CHECK(slide < SPEED[i / 3] * .12f, "slides");
        CHECK(sunk < .03f, "sinks");
    }
    courier_t c, copy;
    sp_pose_t a, b;
    sp_skeleton_t k;
    const float vel[3] = { 0, 3, 0 }, bad[3] = { NAN, 0, 0 };
    sp_skeleton_default(&k, 1.8f);
    courier_init(&c);
    for (int n = 0; n < 40; n++) {
        courier_pose(&c, &k, vel, 1, 0, .016f, &a);
    }
    copy = c;
    const float DT[4] = { 0, -1, NAN, INFINITY };
    for (int i = 0; i < 5; i++) {
        courier_pose(&c, &k, i < 4 ? vel : bad, 1, 0, i < 4 ? DT[i] : .016f, &b);
        CHECK(!memcmp(&a, &b, sizeof a) && !memcmp(&c, &copy, sizeof c), "bad input %d changes something", i);
    }
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
