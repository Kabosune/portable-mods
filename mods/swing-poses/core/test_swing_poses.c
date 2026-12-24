// SPDX-License-Identifier: MIT
/* test_swing_poses.c - Unit tests of swing_poses. */
#include "swing_poses.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failed;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { if (failed++ < 25) { printf("line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static const char* name_of(int clip) {
    static sp_clip_info_t c;
    return sp_clip_info(clip, &c) ? c.name : "none";
}
static float norm_off(const float* q) { return fabsf(sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]) - 1); }
static float angle(const float* a, const float* b) { /* from the chord: exact also when it is small */
    float same = 0, off = 0;
    for (int i = 0; i < 4; i++) {
        same += a[i] * b[i];
    }
    for (int i = 0; i < 4; i++) {
        float d = a[i] - (same < 0 ? -b[i] : b[i]);
        off += d * d;
    }
    return 4 * asinf(fminf(sqrtf(off) / 2, 1));
}
static float apart(const float* a, const float* b) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}
static void rotate(const float* q, float x, float y, float z, float* o) {
    float tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
    o[0] = x + q[3] * tx + q[1] * tz - q[2] * ty;
    o[1] = y + q[3] * ty + q[2] * tx - q[0] * tz;
    o[2] = z + q[3] * tz + q[0] * ty - q[1] * tx;
}
static int sane(const sp_output_t* o) {
    for (int j = 0; j < SP_JOINTS; j++) {
        if (!(norm_off(o->rot[j]) < 1e-3f) || !(norm_off(o->world[j]) < 1e-3f) || !isfinite(o->pos[j][0] + o->pos[j][1] + o->pos[j][2])) {
            return 0;
        }
    }
    for (int s = 0; s < 2; s++) {
        for (int f = 0; f < 5; f++) {
            if (!(o->finger[s][f][0] >= 0 && o->finger[s][f][0] < 2 && o->finger[s][f][1] >= 0 && o->finger[s][f][1] < 2)) {
                return 0;
            }
        }
        if (!(o->spread[s] >= 0 && o->spread[s] <= 1.001f)) {
            return 0;
        }
    }
    return isfinite(o->load) != 0;
}
static sp_input_t upright(void) {
    sp_input_t in;
    memset(&in, 0, sizeof in);
    in.forward[1] = in.up[2] = 1;
    in.hips[2] = .95f;
    return in;
}
static float noise(unsigned* seed) { *seed = *seed * 1103515245u + 12345u; return (float)(*seed >> 16 & 32767) / 32767; }

static void clips(void) {
    sp_clip_info_t c;
    CHECK(SP_CLIPS == 37, "%d clips", SP_CLIPS);
    CHECK(!sp_clip_info(-1, &c) && !sp_clip_info(SP_CLIPS, &c) && sp_clip_find("no such") == -1 && sp_clip_find(NULL) == -1, "no such clip");
    CHECK(sp_clip_find("land_roll") == SP_LAND_ROLL, "find");
    for (int i = 0; i < SP_CLIPS; i++) {
        sp_clip_info(i, &c);
        CHECK(sp_clip_find(c.name) == i && c.seconds > 0 && c.holds >= 0 && c.holds <= 2, "%s", c.name);
        sp_pose_t was, now, back;
        const int steps = 1200;
        float fastest = 0;
        for (int n = 0; n <= steps; n++) {
            sp_clip_sample(i, c.seconds * (float)n / (float)steps, 0, &now);
            for (int j = 0; j < SP_JOINTS; j++) {
                CHECK(norm_off(now.rot[j]) < 1e-4f, "%s joint %d at %d", c.name, j, n);
                fastest = n ? fmaxf(fastest, angle(was.rot[j], now.rot[j]) * (float)steps / c.seconds) : 0;
            }
            CHECK(now.grip[0] >= 0 && now.grip[0] <= 1 && now.grip[1] >= 0 && now.grip[1] <= 1 && fabsf(now.move[0]) + fabsf(now.move[1]) + fabsf(now.move[2]) < 1.5f, "%s", c.name);
            was = now;
        }
        CHECK(fastest < 40, "%s turns at %.1f rad/s", c.name, fastest);
        if (c.kind == SP_CLIP_LOOP) {
            sp_clip_sample(i, 0, 0, &was);
            for (int j = 0; j < SP_JOINTS; j++) {
                CHECK(angle(was.rot[j], now.rot[j]) < 1e-2f, "%s does not close", c.name);
            }
        }
        sp_clip_sample(i, c.seconds * .37f, 0, &now);
        sp_clip_sample(i, c.seconds * .37f, 1, &back);
        sp_pose_mirror(&back);
        CHECK(!memcmp(&now, &back, sizeof now) || angle(now.rot[SP_THIGH_L], back.rot[SP_THIGH_L]) < 1e-3f, "%s mirrored twice", c.name);
        const float bad[4] = { NAN, INFINITY, -1e30f, 1e30f };
        for (int b = 0; b < 4; b++) {
            sp_clip_sample(i, bad[b], 0, &now);
            for (int j = 0; j < SP_JOINTS; j++) {
                CHECK(norm_off(now.rot[j]) < 1e-3f, "%s at a bad time", c.name);
            }
        }
    }
}

/* One clip through the player at a frame rate; what it looks like at the end and halfway. */
static void run(int clip, float fps, int uneven, sp_output_t* half, sp_output_t* end) {
    sp_clip_info_t c;
    sp_state_t s;
    sp_output_t o, was;
    sp_input_t in = upright();
    sp_params_t p;
    unsigned seed = 7;
    sp_clip_info(clip, &c);
    sp_params_default(&p);
    p.life = 0;
    sp_state_init(&s);
    int got = 0;
    float t = 0, whole = c.kind == SP_CLIP_LOOP ? 1.f : c.seconds;
    for (int n = 0; t < whole + 1e-4f; n++) {
        float dt = 1 / fps * (uneven ? .3f + 1.4f * noise(&seed) : 1);
        sp_layer_t l = { clip, t, 1, 0 };
        in.layer = &l;
        in.layers = 1;
        sp_step(&p, NULL, &in, dt, &s, &o);
        CHECK(sane(&o), "%s at %.0f fps, %.2f s", c.name, fps, t);
        for (int j = 0; n && j < SP_JOINTS; j++) {
            float most = (j == SP_HIPS ? p.turn_rate : p.joint_rate) * dt;
            CHECK(angle(was.rot[j], o.rot[j]) < most * 1.02f + 2e-3f, "%s: joint %d jumps by %.2f at %.0f fps", c.name, j, angle(was.rot[j], o.rot[j]), fps);
        }
        if (!got && t >= whole / 2) {
            got = 1;
            *half = o;
        }
        was = o;
        t += dt;
    }
    *end = o;
}
static void frame_rates(void) {
    float worst = 0;
    const char* where = "";
    for (int i = 0; i < SP_CLIPS; i++) {
        sp_output_t h[4], e[4];
        run(i, 120, 0, &h[0], &e[0]);
        run(i, 60, 0, &h[1], &e[1]);
        run(i, 30, 0, &h[2], &e[2]);
        run(i, 60, 1, &h[3], &e[3]);
        for (int r = 1; r < 3; r++) {
            for (int j = 0; j < SP_JOINTS; j++) {
                float d = apart(e[0].pos[j], e[r].pos[j]);
                if (d > worst) {
                    worst = d;
                    where = name_of(i);
                }
            }
        }
    }
    printf("30, 60 and 120 fps end at most %.1f cm apart (%s)\n", worst * 100, where);
    CHECK(worst < .10f, "%.2f m in %s", worst, where);
}

/* From every clip to every other, taking hold of a line and letting go of it, with a body that moves. */
static void changes(void) {
    float worst = 0;
    int from = 0, to = 0;
    for (int a = 0; a < SP_CLIPS; a++) {
        for (int b = 0; b < SP_CLIPS; b++) {
            sp_state_t s;
            sp_track_t t;
            sp_output_t o, was;
            sp_state_init(&s);
            sp_track_init(&t);
            sp_track_play(&t, a, 0, 1, 0);
            const float dt = 1 / 60.f;
            for (int n = 0; n < 60; n++) {
                sp_input_t in = upright();
                if (n == 25) {
                    sp_track_play(&t, b, .2f, 1, a & 1);
                }
                sp_track_step(&t, dt);
                sp_track_place(&t, (float)n / 60);
                float sum = 0, x = (float)n * dt;
                for (int i = 0; i < t.count; i++) {
                    sum += t.layer[i].weight;
                }
                CHECK(sum < 1.0001f && sum > .9999f, "weights add up to %f", sum);
                in.layer = t.layer;
                in.layers = t.count;
                in.velocity[1] = 12;
                in.velocity[2] = 8 - 14 * x;
                in.hand[1].kind = SP_HOLD_LINE;
                in.hand[1].weight = fminf(fmaxf(fminf((float)(n - 8) / 6, (float)(40 - n) / 6), 0), 1);
                in.hand[1].pos[1] = .2f;
                in.hand[1].pos[2] = 2.1f;
                in.hand[1].dir[2] = 1;
                sp_step(NULL, NULL, &in, dt, &s, &o);
                CHECK(sane(&o), "%d to %d", a, b);
                for (int j = 0; n && j < SP_JOINTS; j++) {
                    float d = apart(was.pos[j], o.pos[j]);
                    if (d > worst) {
                        worst = d;
                        from = a, to = b;
                    }
                }
                was = o;
            }
        }
    }
    printf("fastest joint in %d changes: %.0f cm in a frame at 60 fps (%s", SP_CLIPS * SP_CLIPS, worst * 100, name_of(from));
    printf(" to %s)\n", name_of(to));
    CHECK(worst < .70f, "%.2f m", worst); /* one flip into another: the whole body and a leg, both at their top rate, make .7 m */
}

static void bad_numbers(void) {
    sp_state_t s, copy;
    sp_output_t o, was;
    sp_layer_t l = { SP_FALL_PEDAL, .3f, 1, 0 };
    sp_input_t in = upright();
    in.layer = &l;
    in.layers = 1;
    sp_state_init(&s);
    sp_step(NULL, NULL, &in, 0, &s, &o);
    CHECK(sane(&o) && !s.ready, "before the first step");
    for (int n = 0; n < 20; n++) {
        l.time += .016f;
        sp_step(NULL, NULL, &in, .016f, &s, &was);
    }
    const float bad[] = { 0, -1, -.016f, NAN, INFINITY, -INFINITY };
    l.clip = SP_LAND_ROLL;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        memcpy(&copy, &s, sizeof s);
        sp_step(NULL, NULL, &in, bad[i], &s, &o);
        CHECK(!memcmp(&copy, &s, sizeof s) && !memcmp(&was, &o, sizeof o), "dt %f changes something", bad[i]);
    }
    sp_step(NULL, NULL, &in, 5, &s, &o);
    CHECK(sane(&o), "a very long frame");
    unsigned seed = 3;
    const float odd[] = { NAN, INFINITY, -INFINITY, 0, 1e30f, -1e30f, FLT_MIN };
    for (int n = 0; n < 4000; n++) { /* any number of the input may be nonsense for a frame */
        sp_input_t x = in;
        sp_layer_t y = l;
        sp_params_t p;
        sp_params_default(&p);
        x.layer = &y;
        x.hand[0].kind = SP_HOLD_LINE;
        x.hand[1].kind = x.foot[0].kind = x.foot[1].kind = SP_HOLD_FLAT;
        x.hand[0].weight = x.hand[1].weight = x.foot[0].weight = x.look_weight = 1;
        x.solids = 1;
        float* number[] = { &y.time, &y.weight, x.forward, x.up, x.velocity, x.hand[0].pos, x.hand[0].dir, &x.hand[1].weight, x.foot[0].pos, x.solid[0].normal, x.look, &x.look_weight, x.hand[1].dir, &p.looseness, &p.life, &p.pull };
        float v = odd[(int)(noise(&seed) * 6.99f)];
        int which = (int)(noise(&seed) * 15.99f);
        if (!(fabsf(v) > 1e20f && isfinite(v) && (which == 5 || which == 8 || which == 10))) { /* places that far away overflow any body */
            number[which][0] = v;
        }
        sp_step(&p, NULL, &x, .016f, &s, &o);
        CHECK(sane(&o), "input %d = %f", which, v);
        if (failed) {
            sp_state_init(&s);
        }
    }
    sp_step(NULL, NULL, NULL, .016f, &s, &o);
    sp_step(NULL, NULL, &in, .016f, NULL, &o);
}

static void contacts(void) {
    /* hands on a line through a whole arc, for three sizes of body and two frame rates */
    float gap = 0;
    for (int size = 0; size < 3; size++) {
        for (int rate = 30; rate <= 120; rate *= 4) {
            sp_skeleton_t k;
            sp_state_t s;
            sp_output_t o;
            float m = size == 0 ? 1.f : size == 1 ? 1.8f : 2.4f, u = m / 1.8f, dt = 1.f / (float)rate;
            sp_skeleton_default(&k, m);
            sp_state_init(&s);
            for (int clip = SP_HANG_ARCH_KICK; clip <= SP_REACH_UP_BOTH; clip++) {
                sp_clip_info_t c;
                sp_clip_info(clip, &c);
                for (int n = 0; n < 2 * rate; n++) {
                    float t = (float)n * dt, a = (t / 2 - .5f) * 2;
                    sp_layer_t l = { clip, c.kind == SP_CLIP_SWEEP ? t / 2 : t, 1, 0 };
                    sp_input_t in = upright();
                    in.layer = &l;
                    in.layers = 1;
                    in.up[1] = -sinf(a);
                    in.up[2] = in.forward[1] = cosf(a);
                    in.forward[2] = sinf(a);
                    in.velocity[1] = 10 * cosf(a);
                    in.velocity[2] = 10 * sinf(a);
                    for (int h = c.holds == 2 ? 0 : 1; h < 2; h++) {
                        in.hand[h].kind = SP_HOLD_LINE;
                        in.hand[h].weight = 1;
                        for (int i = 0; i < 3; i++) {
                            in.hand[h].dir[i] = in.up[i];
                            in.hand[h].pos[i] = (i == 2 ? .95f : 0) + in.up[i] * (h ? 1.12f : 1.0f) * u;
                        }
                    }
                    sp_step(NULL, &k, &in, dt, &s, &o);
                    for (int h = c.holds == 2 ? 0 : 1; h < 2 && n * 5 > rate; h++) { /* after a fifth of a second to change over */
                        float d = apart(o.palm[h], in.hand[h].pos);
                        gap = fmaxf(gap, d);
                        CHECK(d < .02f * u, "%s, %.1f m, %d fps: hand %d is %.1f cm off the line", c.name, m, rate, h, d * 100);
                        CHECK(o.finger[h][2][0] > 1.1f, "%s: open hand on the line", c.name);
                    }
                }
            }
        }
    }
    printf("hands stay within %.1f mm of the line\n", gap * 1000);

    /* a line out of reach draws the body after it, no further than allowed */
    sp_input_t in = upright();
    sp_state_t s;
    sp_output_t o;
    sp_params_t p;
    sp_params_default(&p);
    sp_state_init(&s);
    in.hand[1].kind = SP_HOLD_LINE;
    in.hand[1].weight = 1;
    in.hand[1].pos[2] = 5;
    in.hand[1].dir[2] = 1;
    for (int n = 0; n < 60; n++) {
        sp_step(&p, NULL, &in, 1 / 60.f, &s, &o);
    }
    CHECK(o.pos[SP_HIPS][2] > 1.1f && o.pos[SP_HIPS][2] < .95f + p.pull + .02f && sane(&o), "drawn to %.2f", o.pos[SP_HIPS][2]);

    /* flat hands on a wall ahead, feet on a slope */
    const float slope[3] = { .1961f, 0, .9806f };
    float off = 0;
    sp_state_init(&s);
    in = upright();
    in.hips[2] = .80f;
    for (int i = 0; i < 2; i++) {
        float x = i ? .16f : -.16f;
        in.hand[i].kind = in.foot[i].kind = SP_HOLD_FLAT;
        in.hand[i].weight = in.foot[i].weight = 1;
        in.hand[i].pos[0] = x * 1.4f, in.hand[i].pos[1] = .42f, in.hand[i].pos[2] = 1.35f;
        in.hand[i].dir[1] = -1;
        in.foot[i].pos[0] = x * .8f, in.foot[i].pos[1] = i ? .1f : -.1f, in.foot[i].pos[2] = -x * .8f * .2f;
        memcpy(in.foot[i].dir, slope, sizeof slope);
    }
    for (int n = 0; n < 90; n++) {
        sp_step(NULL, NULL, &in, 1 / 60.f, &s, &o);
        for (int i = 0; i < 2 && n > 30; i++) {
            float sole[3], up[3], palm[3];
            rotate(o.world[SP_FOOT_L + i], 0, 0, -.08f, sole);
            for (int m = 0; m < 3; m++) {
                sole[m] += o.pos[SP_FOOT_L + i][m];
            }
            rotate(o.world[SP_FOOT_L + i], 0, 0, 1, up);
            rotate(o.world[SP_HAND_L + i], 0, 0, 1, palm);
            off = fmaxf(off, fmaxf(apart(sole, in.foot[i].pos), apart(o.palm[i], in.hand[i].pos)));
            CHECK(apart(sole, in.foot[i].pos) < .005f, "foot %d %.1f mm off", i, apart(sole, in.foot[i].pos) * 1000);
            CHECK(apart(up, slope) < .02f, "foot %d is not flat", i);
            CHECK(apart(o.palm[i], in.hand[i].pos) < .005f, "palm %d %.1f mm off", i, apart(o.palm[i], in.hand[i].pos) * 1000);
            CHECK(palm[1] < -.99f, "palm %d is not flat", i);
        }
    }
    printf("flat hands and feet stay within %.1f mm\n", off * 1000);

    /* the ground and a wall are solid for hands and feet, whatever plays */
    float deepest = 0;
    for (int clip = 0; clip < SP_CLIPS; clip++) {
        sp_state_init(&s);
        for (int n = 0; n < 90; n++) {
            sp_layer_t l = { clip, (float)n / 90, 1, 0 };
            in = upright();
            in.layer = &l;
            in.layers = 1;
            in.solids = 2;
            in.solid[0].normal[2] = 1;
            in.solid[1].pos[1] = .5f;
            in.solid[1].normal[1] = -1;
            sp_clip_info_t c;
            sp_clip_info(clip, &c);
            if (c.floor || (c.kind == SP_CLIP_ONCE && !c.holds) || clip == SP_FALL_SPREAD || clip == SP_DIVE_ARMS_AHEAD) {
                continue; /* the whole body is in the wall there */
            }
            sp_step(NULL, NULL, &in, 1 / 60.f, &s, &o);
            for (int i = 0; i < 2 && n > 5; i++) {
                float toe[3], tip[3];
                rotate(o.world[SP_FOOT_L + i], 0, .16f, -.08f, toe);
                rotate(o.world[SP_HAND_L + i], i ? .15f : -.15f, 0, 0, tip);
                deepest = fmaxf(deepest, fmaxf(-(o.pos[SP_FOOT_L + i][2] + toe[2]), o.pos[SP_FOOT_L + i][1] + toe[1] - .5f));
                deepest = fmaxf(deepest, o.pos[SP_HAND_L + i][1] + tip[1] - .5f);
            }
        }
    }
    printf("deepest into the ground or a wall: %.1f cm\n", deepest * 100);
    CHECK(deepest < .06f, "%.2f m", deepest);

    /* clips made for the ground lie on it */
    float worst = 0;
    for (int clip = SP_LAND_SOFT; clip <= SP_LAND_ROLL; clip++) {
        for (int rate = 30; rate <= 120; rate *= 2) {
            sp_clip_info_t c;
            sp_clip_info(clip, &c);
            sp_state_init(&s);
            for (float t = 0; t < c.seconds; t += 1.f / (float)rate) {
                sp_layer_t l = { clip, t, 1, 0 };
                in = upright();
                in.layer = &l;
                in.layers = 1;
                sp_step(NULL, NULL, &in, 1.f / (float)rate, &s, &o);
                float low = 1;
                for (int j = 0; j < SP_JOINTS; j++) {
                    float r = j == SP_HEAD ? .1f : j == SP_NECK ? .09f : j == SP_CHEST ? .13f : j <= SP_SPINE ? .12f : j == SP_SHIN_L || j == SP_SHIN_R ? .06f : j <= SP_CLAVICLE_R ? -.2f : j <= SP_UPPER_ARM_R ? .065f : j <= SP_FOREARM_R ? .045f : j <= SP_HAND_R ? .03f : -.2f, e[3];
                    low = fminf(low, o.pos[j][2] - r);
                    for (int m = 0; m < 2 && j >= SP_FOOT_L; m++) {
                        rotate(o.world[j], 0, m ? .16f : -.06f, -.08f, e);
                        low = fminf(low, o.pos[j][2] + e[2]);
                    }
                    if (j == SP_HAND_L || j == SP_HAND_R) {
                        rotate(o.world[j], j == SP_HAND_L ? -.152f : .152f, 0, 0, e);
                        low = fminf(low, o.pos[j][2] + e[2] - .015f);
                    }
                }
                worst = fmaxf(worst, fabsf(low));
            }
        }
    }
    printf("landings: the lowest point is within %.1f cm of the ground\n", worst * 100);
    CHECK(worst < .02f, "%.3f m", worst);
}

static void small_things(void) {
    sp_pose_t a, b;
    sp_pose_stand(&a);
    sp_clip_sample(SP_AIR_FLOAT, 1, 0, &b);
    sp_pose_t c = a;
    sp_pose_blend(&c, &b, 0);
    CHECK(!memcmp(&c, &a, sizeof a), "a blend of nothing");
    sp_pose_blend(&c, &b, 1);
    CHECK(angle(c.rot[SP_SHIN_R], b.rot[SP_SHIN_R]) < 1e-3f, "a whole blend");
    for (int j = 1; j < SP_JOINTS; j++) {
        CHECK(sp_joint_parent(j) >= 0 && sp_joint_parent(j) < j && sp_joint_name(j)[0], "joint %d", j);
    }
    CHECK(sp_joint_parent(SP_HIPS) == -1 && sp_joint_parent(99) == -1 && !sp_joint_name(-1)[0], "joints");

    /* no looseness: exactly the clip */
    sp_params_t p;
    sp_state_t s;
    sp_output_t o;
    sp_params_default(&p);
    p.looseness = p.life = p.joint_rate = p.turn_rate = 0;
    sp_state_init(&s);
    for (int n = 0; n < 50; n++) {
        sp_layer_t l = { SP_FLIP_BACK_STRAIGHT, (float)n / 30, 1, 0 };
        sp_input_t in = upright();
        in.layer = &l;
        in.layers = 1;
        sp_step(&p, NULL, &in, 1 / 30.f, &s, &o);
        sp_clip_sample(l.clip, l.time, 0, &b);
        for (int j = 0; j < SP_JOINTS; j++) {
            CHECK(angle(o.rot[j], b.rot[j]) < .025f, "joint %d is %.3f off its clip", j, angle(o.rot[j], b.rot[j]));
        }
    }
    /* it looks where it is told, and not behind itself */
    sp_state_init(&s);
    for (int side = 0; side < 2; side++) {
        float ahead[3];
        for (int n = 0; n < 90; n++) {
            sp_input_t in = upright();
            in.look_weight = 1;
            in.look[0] = side ? 0 : 3;
            in.look[1] = side ? -5 : 3;
            in.look[2] = 1.6f;
            sp_step(NULL, NULL, &in, 1 / 60.f, &s, &o);
        }
        rotate(o.world[SP_HEAD], 0, 1, 0, ahead);
        CHECK(side ? fabsf(ahead[0]) < .15f : ahead[0] > .55f && ahead[0] < .85f, "looks to %.2f", ahead[0]);
    }
    /* a one-shot ends */
    sp_track_t t;
    sp_track_init(&t);
    CHECK(sp_track_done(&t, 0), "an empty track");
    sp_track_play(&t, SP_HOP_KNEE_UP, .1f, 1, 0);
    CHECK(!sp_track_done(&t, 0), "just begun");
    for (int n = 0; n < 60; n++) {
        sp_track_step(&t, 1 / 60.f);
        sp_track_step(&t, NAN);
        sp_track_step(&t, -1);
    }
    CHECK(sp_track_done(&t, 0) && t.count == 1 && t.layer[0].weight == 1, "ended");
}

int main(void) {
    clips();
    frame_rates();
    changes();
    bad_numbers();
    contacts();
    small_things();
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
