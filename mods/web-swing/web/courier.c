// SPDX-License-Identifier: GPL-3.0-only
/* courier.c - See courier.h. Joint axes: +X right, +Y forward, +Z up in the T pose. */
#include "courier.h"

#include <math.h>
#include <string.h>

typedef struct quat { float x, y, z, w; } quat;

static float mix(float a, float b, float t) { return a + (b - a) * t; }
static float unit01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static quat about(int axis, float angle) {
    float s = sinf(angle / 2), c = cosf(angle / 2);
    quat q = { axis == 0 ? s : 0, axis == 1 ? s : 0, axis == 2 ? s : 0, c };
    return q;
}
static quat times(quat a, quat b) {
    quat q = { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
               a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
    return q;
}
static void turn(quat q, const float v[3], float out[3]) {
    float t[3] = { 2 * (q.y * v[2] - q.z * v[1]), 2 * (q.z * v[0] - q.x * v[2]), 2 * (q.x * v[1] - q.y * v[0]) };
    float x = v[0] + q.w * t[0] + q.y * t[2] - q.z * t[1], y = v[1] + q.w * t[1] + q.z * t[0] - q.x * t[2];
    out[2] = v[2] + q.w * t[2] + q.x * t[1] - q.y * t[0];
    out[0] = x;
    out[1] = y;
}
static void set(wsa_host_pose_t* p, int j, quat q) {
    p->rot[j][0] = q.x;
    p->rot[j][1] = q.y;
    p->rot[j][2] = q.z;
    p->rot[j][3] = q.w;
}

/* The lowest point of one shoe below the hips. */
static float sole(const wsa_skeleton_t* k, const wsa_host_pose_t* p, int right) {
    const int chain[4] = { WSA_FOOT_L + right, WSA_SHIN_L + right, WSA_THIGH_L + right, WSA_HIPS };
    float low = 1e9f, hip = k->offset[WSA_HIPS][2];
    for (int end = 0; end < 2; end++) {
        const float* s = end ? k->toe : k->heel;
        float at[3] = { s[0] * hip, s[1] * hip, s[2] * hip };
        for (int i = 0; i < 4; i++) {
            const float* r = p->rot[chain[i]];
            quat q = { r[0], r[1], r[2], r[3] };
            turn(q, at, at);
            for (int n = 0; n < 3 && i < 3; n++) {
                at[n] += k->offset[chain[i]][n];
            }
        }
        low = fminf(low, at[2]);
    }
    return low;
}

void courier_pose(courier_t* c, const wsa_skeleton_t* k, const float vel[3], int on_ground, float dt, wsa_host_pose_t* out) {
    float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]);
    c->speed += (speed - c->speed) * (1 - expf(-10 * dt));
    c->air += ((on_ground ? 0.0f : 1.0f) - c->air) * (1 - expf(-(on_ground ? 16.0f : 9.0f) * dt));
    c->breath = fmodf(c->breath + dt * 1.7f, 6.2831853f);
    float run = unit01((c->speed - 1) / 5), go = unit01(c->speed / 1.2f), air = c->air;
    c->phase = fmod(c->phase + dt * c->speed / mix(1.3f, 3.9f, run) * 6.2831853f, 6.2831853);

    memset(out, 0, sizeof *out);
    for (int j = 0; j < WSA_JOINTS; j++) {
        out->rot[j][3] = 1;
    }
    float breath = sinf(c->breath) * 0.02f, lean = mix(mix(0.02f, 0.24f, run) * go, 0.06f, air);
    float ground_swing = mix(0.42f, 0.78f, run) * go, twist = 0;
    for (int right = 0; right < 2; right++) {
        float ph = (float)c->phase + (right ? 3.1415927f : 0), s = sinf(ph), side = right ? 1.0f : -1.0f;
        float up = 0.5f + 0.5f * cosf(ph - 0.35f);
        float thigh = mix(ground_swing * s + 0.16f * run * go, right ? 0.75f : 0.15f, air);
        float knee = mix(0.05f + (0.12f + 0.1f * run + mix(0.75f, 1.65f, run) * up * up) * go, right ? 1.15f : 0.55f, air);
        float foot = mix(-(thigh - knee) * 0.85f - 0.25f * run * go * unit01(-s), -0.45f, air);
        set(out, WSA_THIGH_L + right, times(about(0, thigh + lean * 0.5f), about(1, side * -mix(0.045f, 0.12f, air))));
        set(out, WSA_SHIN_L + right, about(0, -knee));
        set(out, WSA_FOOT_L + right, times(about(2, side * -0.10f), about(0, foot)));

        float arm = mix(-ground_swing * 0.85f * s + 0.03f, 0.35f, air), hang = mix(1.33f + breath, 0.62f, air);
        float elbow = mix(0.24f + (0.1f + 1.15f * run) * go, 0.55f, air);
        set(out, WSA_UPPER_ARM_L + right, times(about(0, arm), about(1, side * hang)));
        set(out, WSA_FOREARM_L + right, about(2, side * elbow));
        set(out, WSA_HAND_L + right, about(2, side * 0.08f));
        out->grip[right] = 0.3f + 0.5f * run * go; /* the same for both */
        twist = right ? twist : s * 0.16f * go * (1 - air);
    }
    set(out, WSA_HIPS, times(about(2, -twist * 0.5f), about(0, -lean * 0.5f)));
    set(out, WSA_SPINE, about(2, twist * 0.7f));
    set(out, WSA_CHEST, times(about(2, twist * 0.8f), about(0, -lean * 0.4f - breath)));
    set(out, WSA_NECK, about(2, -twist * 0.6f));
    set(out, WSA_HEAD, times(about(2, -twist * 0.4f), about(0, lean * 0.7f)));

    float stand = -fminf(sole(k, out, 0), sole(k, out, 1));
    stand += 0.05f * run * go * fabsf(cosf((float)c->phase)); /* running leaves the ground for a moment */
    out->hips[2] = mix(stand, k->offset[WSA_HIPS][2], air);
}

/* a place beside a joint, in the joint's own axes */
static void at(const wsa_output_t* b, int j, float x, float y, float z, float out[3]) {
    const float v[3] = { x, y, z };
    quat q = { b->world_rot[j][0], b->world_rot[j][1], b->world_rot[j][2], b->world_rot[j][3] };
    turn(q, v, out);
    for (int i = 0; i < 3; i++) {
        out[i] += b->world_pos[j][i];
    }
}

/* A chain of points behind the neck, pulled by the wind of the player's own speed. */
void courier_scarf(courier_t* c, const wsa_output_t* body, const float vel[3], float dt) {
    const float LINK = 0.10f;
    float top[3], back[3];
    at(body, WSA_NECK, 0.03f, -0.09f, 0.02f, top);
    at(body, WSA_NECK, 0.03f, -0.35f, -0.35f, back);
    float far = fabsf(top[0] - c->scarf[0][0]) + fabsf(top[1] - c->scarf[0][1]) + fabsf(top[2] - c->scarf[0][2]);
    if (!c->scarf_ready || !(far < 8)) {
        for (int i = 0; i < SCARF_POINTS; i++) {
            for (int n = 0; n < 3; n++) {
                c->scarf[i][n] = mix(top[n], back[n], (float)i / (SCARF_POINTS - 1));
                c->scarf_v[i][n] = 0;
            }
        }
        c->scarf_ready = 1;
    }
    memcpy(c->scarf[0], top, sizeof top);
    if (!(dt > 0)) {
        return;
    }
    dt = fminf(dt, 0.05f);
    float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    for (int i = 1; i < SCARF_POINTS; i++) {
        float *p = c->scarf[i], *q = c->scarf[i - 1], was[3], d[3], l = 0;
        float flutter = sinf((float)c->breath * 9 - (float)i * 1.3f) * fminf(speed, 25) * 0.2f;
        memcpy(was, p, sizeof was);
        /* the points live in the world, in still air: the player runs away from them */
        for (int n = 0; n < 3; n++) {
            float still = c->scarf_v[i][n] * expf(-7 * dt);
            c->scarf_v[i][n] = still + (n == 2 ? -7.0f + flutter : flutter * (n ? 0.5f : -0.5f)) * dt;
            p[n] += c->scarf_v[i][n] * dt;
        }
        for (int n = 0; n < 3; n++) {
            d[n] = p[n] - q[n];
            l += d[n] * d[n];
        }
        l = sqrtf(l);
        for (int n = 0; n < 3; n++) {
            p[n] = l > 1e-4f ? q[n] + d[n] / l * LINK : q[n] - (n == 2 ? LINK : 0);
        }
        for (int n = 0; n < 3; n++) {
            c->scarf_v[i][n] = fminf(fmaxf((p[n] - was[n]) / dt, -40), 40);
        }
        /* out of the back, without a push that would throw it up */
        float v[3] = { p[0] - body->world_pos[WSA_CHEST][0], p[1] - body->world_pos[WSA_CHEST][1], p[2] - body->world_pos[WSA_CHEST][2] };
        float r = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        for (int n = 0; n < 3 && r > 1e-3f && r < 0.23f; n++) {
            p[n] = body->world_pos[WSA_CHEST][n] + v[n] / r * 0.23f;
        }
    }
}

int courier_parts(const courier_t* c, const wsa_output_t* b, part_t* out) {
    static const float JACKET[3] = { 0.90f, 0.62f, 0.16f }, TROUSERS[3] = { 0.20f, 0.22f, 0.26f }, SHOE[3] = { 0.93f, 0.93f, 0.90f },
                       SCARF[3] = { 0.10f, 0.58f, 0.55f }, GLOVE[3] = { 0.16f, 0.17f, 0.20f }, HELMET[3] = { 0.93f, 0.91f, 0.86f },
                       VISOR[3] = { 0.07f, 0.09f, 0.12f }, BAG[3] = { 0.42f, 0.27f, 0.17f };
    int n = 0;
    float o[3], wide[3];
/* from a place on one joint to a place on another; the wider side is the first joint's own +X */
#define PART(j0, x0, y0, z0, r0, j1, x1, y1, z1, r1, k, c_) do { \
        part_t* p_ = &out[n++]; \
        at(b, j0, x0, y0, z0, p_->a); p_->ra = r0; \
        at(b, j1, x1, y1, z1, p_->b); p_->rb = r1; \
        at(b, j0, 0, 0, 0, o); at(b, j0, 1, 0, 0, wide); \
        for (int i_ = 0; i_ < 3; i_++) { p_->side[i_] = wide[i_] - o[i_]; p_->color[i_] = c_[i_]; } \
        p_->flat = k; p_->glow = 0; } while (0)

    PART(WSA_PELVIS, 0, 0, -.03f, .105f, WSA_SPINE, 0, 0, .02f, .112f, 1.32f, TROUSERS);
    PART(WSA_SPINE, 0, 0, .05f, .118f, WSA_CHEST, 0, 0, .04f, .122f, 1.28f, JACKET);
    PART(WSA_CHEST, 0, 0, .04f, .122f, WSA_CHEST, 0, -.005f, .17f, .108f, 1.42f, JACKET);
    PART(WSA_CHEST, 0, 0, .20f, .075f, WSA_NECK, 0, 0, .05f, .055f, 1, JACKET);
    PART(WSA_NECK, -.012f, .012f, -.012f, .074f, WSA_NECK, .012f, .006f, .018f, .070f, 1.12f, SCARF);
    PART(WSA_HEAD, 0, -.012f, .098f, .124f, WSA_HEAD, 0, .012f, .080f, .116f, 1, HELMET);
    PART(WSA_HEAD, -.050f, .066f, .084f, .068f, WSA_HEAD, .050f, .066f, .084f, .068f, 1, VISOR);
    PART(WSA_HEAD, 0, -.090f, .172f, .035f, WSA_HEAD, 0, .060f, .196f, .026f, 1, SCARF); /* the ridge */
    PART(WSA_CHEST, -.055f, -.155f, .02f, .062f, WSA_CHEST, .055f, -.155f, .02f, .062f, 1, BAG);
    PART(WSA_CHEST, -.055f, -.150f, .10f, .055f, WSA_CHEST, .055f, -.150f, .10f, .055f, 1, BAG);

    for (int right = 0; right < 2; right++) {
        float s = right ? 1.0f : -1.0f, curl = unit01(b->grip[right]);
        int arm = WSA_UPPER_ARM_L + right, fore = WSA_FOREARM_L + right, hand = WSA_HAND_L + right;
        int thigh = WSA_THIGH_L + right, shin = WSA_SHIN_L + right, foot = WSA_FOOT_L + right;
        PART(WSA_CHEST, s * .07f, 0, .19f, .082f, arm, 0, 0, -.008f, .068f, 1, JACKET);
        PART(arm, 0, 0, 0, .066f, fore, 0, 0, 0, .050f, 1, JACKET);
        PART(fore, 0, 0, 0, .050f, fore, s * .155f, 0, 0, .038f, 1, JACKET);
        PART(fore, s * .15f, 0, 0, .031f, hand, 0, 0, 0, .028f, 1, GLOVE);
        PART(hand, s * .012f, 0, 0, .032f, hand, s * .070f, 0, 0, .034f, 1, GLOVE);
        PART(hand, s * .045f, .018f, 0, .026f, hand, s * .045f, -.018f, 0, .026f, 1, GLOVE);
        /* fingers in two pieces, rolled in by the grip */
        float g1 = curl * 1.45f + .1f, g2 = curl * 3.0f + .25f, x1 = .078f + .042f * cosf(g1), z1 = -.042f * sinf(g1);
        float x2 = x1 + .042f * cosf(g2), z2 = z1 - .042f * sinf(g2);
        for (int f = 0; f < 2; f++) {
            float y = f ? .017f : -.017f;
            PART(hand, s * .078f, y, 0, .021f, hand, s * x1, y, z1, .019f, 1, GLOVE);
            PART(hand, s * x1, y, z1, .019f, hand, s * x2, y, z2, .016f, 1, GLOVE);
        }
        PART(hand, s * .025f, .028f, -.004f, .018f, hand, s * .072f, mix(.062f, .034f, curl), mix(-.012f, -.045f, curl), .015f, 1, GLOVE);

        PART(thigh, 0, 0, 0, .088f, shin, 0, 0, 0, .062f, 1, TROUSERS);
        PART(shin, 0, 0, 0, .062f, shin, 0, 0, -.34f, .047f, 1, TROUSERS);
        PART(shin, 0, 0, -.34f, .040f, foot, 0, 0, 0, .040f, 1, SHOE);
        PART(foot, 0, -.018f, -.040f, .040f, foot, 0, .115f, -.048f, .031f, 1.15f, SHOE);
        PART(foot, 0, -.020f, -.058f, .0225f, foot, 0, .128f, -.0585f, .0215f, 1.7f, SCARF); /* the sole */
    }
    for (int i = 1; i < SCARF_POINTS; i++) {
        part_t* p = &out[n++];
        memcpy(p->a, c->scarf[i - 1], sizeof p->a);
        memcpy(p->b, c->scarf[i], sizeof p->b);
        p->ra = i == 1 ? .024f : .017f;
        p->rb = .017f;
        at(b, WSA_CHEST, 0, 0, 0, o);
        at(b, WSA_CHEST, 1, 0, 0, wide);
        for (int k = 0; k < 3; k++) {
            p->side[k] = wide[k] - o[k];
            p->color[k] = SCARF[k];
        }
        p->flat = 2.6f;
        p->glow = 0;
    }
#undef PART
    return n;
}
