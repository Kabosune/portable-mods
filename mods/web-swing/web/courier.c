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

/* ---- on foot ----
 * The feet lead: each one has a path, still on the floor while it stands there and carried through the air to the next
 * place, and the legs are worked out from the hips to them. So they do not slide, whatever the speed. */

static float wrap(float x) { return x - floorf(x); }
static float ease(float t) { t = unit01(t); return t * t * (3 - 2 * t); }

/* One leg from the hip to an ankle at (ahead, height) from the hip; pitch: of the sole, toes down < 0. */
static void leg(const wsa_skeleton_t* k, wsa_host_pose_t* out, int right, float ahead, float height, float aside, float pitch) {
    float a = -k->offset[WSA_SHIN_L + right][2], b = -k->offset[WSA_FOOT_L + right][2];
    float d = fminf(fmaxf(sqrtf(ahead * ahead + height * height), fabsf(a - b) + 0.12f), (a + b) * 0.998f);
    float knee = 3.1415927f - acosf((a * a + b * b - d * d) / (2 * a * b)), thigh = atan2f(ahead, -height) + acosf((a * a + d * d - b * b) / (2 * a * d));
    set(out, WSA_THIGH_L + right, times(about(1, aside), about(0, thigh)));
    set(out, WSA_SHIN_L + right, about(0, -knee));
    set(out, WSA_FOOT_L + right, times(about(0, pitch - thigh + knee), about(1, -aside)));
}
static void arm(wsa_host_pose_t* out, int right, float forward, float hang, float elbow, float inward) {
    float side = right ? 1.0f : -1.0f;
    set(out, WSA_UPPER_ARM_L + right, times(about(0, forward), about(1, side * hang)));
    set(out, WSA_FOREARM_L + right, times(about(0, inward), about(2, side * elbow)));
}

static void spring(float* x, float* v, float to, float speed, float damping, float dt) {
    int n = (int)(dt * 120) + 1;
    for (int i = 0; i < n; i++) {
        *v = (*v + (to - *x) * speed * speed * dt / (float)n) / (1 + 2 * damping * speed * dt / (float)n);
        *x += *v * dt / (float)n;
    }
}

void courier_pose(courier_t* c, const wsa_skeleton_t* k, const float vel[3], int on_ground, float ground, float dt, wsa_host_pose_t* out) {
    float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]), hip = k->offset[WSA_HIPS][2], size = hip / 0.95f;
    dt = dt > 0 ? fminf(dt, 0.1f) : 0;
    if (on_ground && c->air > 0.5f && !c->down) { /* touched down: the knees take it */
        c->dip_v -= fminf(fmaxf(-c->fall, 0) * 0.16f, 3.2f);
    }
    if (!on_ground && c->down && vel[2] > 3) {
        c->dip_v += 1.2f;
    }
    c->down = on_ground;
    spring(&c->dip, &c->dip_v, 0, 13, 0.75f, dt);
    c->dip = fminf(fmaxf(c->dip, -0.42f), 0.06f);
    c->fall += (vel[2] - c->fall) * (1 - expf(-14 * dt));
    float was = c->speed;
    c->speed += (speed - c->speed) * (1 - expf(-10 * dt));
    if (dt > 0) { /* leaning into it, back when it brakes */
        spring(&c->lean, &c->lean_v, fminf(fmaxf((c->speed - was) / dt * 0.022f, -0.3f), 0.25f), 9, 0.7f, dt);
    }
    c->air += ((on_ground ? 0.0f : 1.0f) - c->air) * (1 - expf(-(on_ground ? 22.0f : 13.0f) * dt));
    c->breath = fmodf(c->breath + dt, 1000);
    c->still = on_ground && speed < 0.3f ? fmodf(c->still + dt, 36) : 0;
    float run = unit01((c->speed - 1.5f) / 4), go = ease(c->speed / 1.1f), air = ease(c->air), t = c->breath;
    float stride = mix(1.25f, 3.0f, run) * size, duty = mix(0.62f, 0.28f, run); /* a whole cycle's way; how much of it a foot stands */
    c->phase = fmod(c->phase + dt * speed / stride, 1.0);

    memset(out, 0, sizeof *out);
    for (int j = 0; j < WSA_JOINTS; j++) {
        out->rot[j][3] = 1;
    }
    /* standing: the weight goes from one leg to the other; now and then something else to do */
    float calm = (1 - go) * (1 - air), shift = sinf(t * 0.52f) * 0.032f * calm, breath = sinf(t * 1.75f) * (0.018f + 0.02f * run);
    float when = c->still, look = 0, stretch = 0, glove = 0;
    if (when > 4) {
        float s = fmodf(when - 4, 32);
        look = ease(s / 0.5f) * ease((3.4f - s) / 0.7f) * sinf(s * 1.9f) * 0.75f;                    /* over both shoulders */
        stretch = ease((s - 9) / 0.7f) * ease((12.2f - s) / 0.8f);                                      /* arms up, a long back */
        glove = ease((s - 18) / 0.5f) * ease((21.0f - s) / 0.6f);                                       /* a glove is pulled tight */
        look += ease((s - 25) / 0.5f) * ease((28 - s) / 0.7f) * -0.5f;
    }
    float ph = (float)c->phase, two = ph * 12.566371f, one = ph * 6.2831853f, high, bob;
    bob = mix(-0.018f - 0.014f * cosf(two - 0.8f), -0.085f + 0.040f * cosf(two - duty * 12.566371f - 1.3f), run) * go;
    high = hip - 0.012f + bob * size + c->dip * size + stretch * 0.01f;
    out->hips[0] = shift + sinf(one + 1.2f) * 0.022f * go * (1 - run);
    out->hips[2] = mix(high, hip, air);

    /* in the air by how fast it goes up or down: a knee leads up, then the legs reach for the ground and the arms row */
    /* a long fall: flat on the wind, arms and legs wide, and upright again in time */
    float flat = on_ground || ground < -c->fall * 0.55f ? 0 : unit01((-c->fall - 15) / 12);
    c->fly += fminf(fmaxf(flat - c->fly, -dt / 0.36f), dt / 0.9f);
    float fly = ease(c->fly);
    float up = ease((c->fall - 0.5f) / 4), drop = ease((-c->fall - 3) / 9), row = sinf(t * 7.4f), row2 = cosf(t * 7.4f);
    float swing_arm[2];
    for (int right = 0; right < 2; right++) {
        float p = wrap(ph + (right ? 0.5f : 0)), side = right ? 1.0f : -1.0f, reach = stride * duty, y, z = 0, pitch = 0;
        float ankle = -k->heel[2] * hip, ahead = mix(0.5f, 0.36f, run) * reach;
        if (p < duty) { /* on the floor; the heel comes up at the end */
            float s = p / duty, off = ease((s - mix(0.62f, 0.42f, run)) / 0.5f);
            y = ahead - reach * s;
            pitch = mix(0.22f, 0.05f, run) * ease(1 - s * 6) - mix(0.55f, 0.85f, run) * off;
            z = sinf(fmaxf(-pitch, 0)) * k->toe[1] * hip * 0.95f;
        } else {
            float s = (p - duty) / (1 - duty), e = ease(s);
            y = ahead - reach + reach * mix(s, e, 0.6f);
            z = sinf(powf(s, 0.8f) * 3.1415927f) * mix(0.10f, 0.44f, run) * size + (1 - s) * 0.10f * size * mix(0.7f, 1, run) * (1 - s);
            y += sinf(s * 3.1415927f) * 0.10f * run * size;
            pitch = mix(-mix(0.55f, 0.95f, run), mix(0.22f, 0.05f, run), ease(s * 1.25f)) - 0.35f * run * sinf(s * 3.1415927f);
        }
        float stand_y = (right ? -0.045f : 0.055f) * size, wide = side * 0.03f;
        float fy = mix(stand_y, y, go), fz = ankle + z * go, fx = wide * (1 - go) - out->hips[0];
        pitch *= go;
        float drop_z = fz - (out->hips[2] + k->offset[WSA_THIGH_L + right][2]);
        /* flying */
        float air_y = right ? mix(0.10f, 0.30f, up) - 0.05f * drop + 0.13f * drop * row : -0.16f * up + 0.10f * drop - 0.13f * drop * row;
        float air_z = (right ? -mix(0.66f, 0.50f, up) : -mix(0.72f, 0.80f, up)) - 0.03f * drop + 0.05f * drop * (right ? row2 : -row2);
        air_y = mix(air_y, -0.30f + 0.05f * (right ? row : -row), fly);
        air_z = mix(air_z, -0.62f, fly);
        leg(k, out, right, mix(fy, air_y * size, air), mix(drop_z, air_z * size, air), mix(-asinf(fminf(fmaxf(fx / 0.86f / size, -0.3f), 0.3f)), -side * mix(0.10f, 0.32f, fly), air), mix(pitch, -0.45f + 0.3f * drop, air));

        /* the arm goes with the other leg, the forearm a little later */
        float s = sinf(one + (right ? 0 : 3.1415927f) - 0.5f), late = sinf(one + (right ? 0 : 3.1415927f) - 1.0f);
        swing_arm[right] = s;
        float forward = mix(0.05f, mix(0.32f, 0.72f, run) * s - 0.12f * run, go), hang = 1.34f + breath, elbow = 0.22f + (0.16f + 1.25f * run + (0.12f + 0.2f * run) * late) * go;
        float air_f = mix(right ? -0.35f : 0.55f, 0.35f + 0.4f * (right ? row : -row), drop), air_h = mix(0.95f, -0.10f + 0.28f * (right ? row2 : -row2), drop);
        forward = mix(forward, air_f, air);
        hang = mix(hang, air_h, air) - 0.9f * fminf(fabsf(c->dip), 0.3f) * (1 - air);
        elbow = mix(elbow, 0.5f, air);
        forward = mix(forward, 0.25f, stretch);
        hang = mix(hang, -1.32f, stretch);
        elbow = mix(elbow, 0.35f, stretch);
        forward = mix(forward, right ? 0.75f : 0.62f, glove);
        hang = mix(hang, right ? 1.05f : 1.15f, glove);
        elbow = mix(elbow, right ? 1.75f : 1.55f, glove);
        forward = mix(forward, 0.30f + 0.10f * (right ? row2 : -row2), fly);
        hang = mix(hang, -0.28f + 0.10f * (right ? row : -row), fly);
        elbow = mix(elbow, 0.75f, fly);
        arm(out, right, forward, hang, elbow, glove * (right ? 0.1f : 0.2f));
        set(out, WSA_HAND_L + right, times(about(1, side * (0.10f + 0.12f * late * go)), about(2, side * 0.08f)));
        set(out, WSA_CLAVICLE_L + right, about(1, -side * (0.10f * stretch + 0.35f * breath)));
        out->grip[right] = mix(mix(0.32f, 0.72f, run * go), 0.12f, air) * (1 - 0.8f * stretch) + 0.5f * glove;
    }
    float twist = (swing_arm[1] - swing_arm[0]) * 0.5f * mix(0.10f, 0.20f, run) * go * (1 - air), roll = sinf(one + 1.2f) * mix(0.05f, 0.035f, run) * go * (1 - air) + shift * 1.6f;
    float lean = (0.03f + 0.15f * run) * go * (1 - air) + c->lean * (1 - air) + mix(-0.10f, 0.16f, drop) * air + fmaxf(-c->dip, 0) * 1.5f;
    set(out, WSA_HIPS, times(about(2, 0.10f * sinf(t * 0.9f) * fly), times(about(1, 0.12f * sinf(t * 1.6f) * fly), about(0, -(1.25f + 0.06f * row2) * fly))));
    lean -= 0.34f * fly;
    /* the hips stay level under the legs' sums; the back does the leaning */
    set(out, WSA_SPINE, times(about(2, twist * 0.6f), times(about(1, roll), about(0, -lean * 0.55f + stretch * 0.14f))));
    set(out, WSA_CHEST, times(about(2, twist * 0.9f + look * 0.15f), times(about(1, -roll * 1.3f), about(0, -lean * 0.45f - breath + stretch * 0.12f))));
    set(out, WSA_NECK, times(about(2, -twist * 0.7f + look * 0.4f), about(0, lean * 0.35f + stretch * 0.1f - glove * 0.2f)));
    set(out, WSA_HEAD, times(about(2, -twist * 0.6f + look * 0.6f + sinf(t * 0.37f) * 0.08f * calm), about(0, lean * 0.45f + stretch * 0.12f - glove * 0.3f - 0.02f - drop * air * 0.25f * (1 - fly) + 0.75f * fly)));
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

/* One loose chain: points in the world, in still air; the player runs away from them. */
static void chain(float (*pt)[3], float (*v)[3], int n, float link, const float top[3], const wsa_output_t* body, const float vel[3], float weight, float flutter, float dt) {
    float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]), much = speed / (speed + 18);
    memcpy(pt[0], top, sizeof pt[0]);
    for (int i = 1; i < n; i++) {
        float *p = pt[i], *q = pt[i - 1], was[3], d[3], l = 0, w = flutter - (float)i * 1.15f;
        const float push[3] = { sinf(w) * 9 * much, cosf(w * 0.83f) * 9 * much, sinf(w * 1.21f + 1) * 11 * much - weight };
        memcpy(was, p, sizeof was);
        for (int k = 0; k < 3; k++) {
            v[i][k] = v[i][k] * expf(-6 * dt) + push[k] * dt;
            p[k] += v[i][k] * dt;
            d[k] = p[k] - q[k];
            l += d[k] * d[k];
        }
        l = sqrtf(l);
        for (int k = 0; k < 3; k++) {
            p[k] = l > 1e-4f ? q[k] + d[k] / l * link : q[k] - (k == 2 ? link : 0);
        }
        /* out of the back and the helmet */
        for (int ball = 0; ball < 3; ball++) {
            static const struct { int j; float at[3], r; } BALL[3] = { { WSA_CHEST, { 0, -.05f, .08f }, .21f }, { WSA_HEAD, { 0, 0, .09f }, .165f }, { WSA_SPINE, { 0, -.02f, .02f }, .17f } };
            float o[3], e[3], r = 0;
            at(body, BALL[ball].j, BALL[ball].at[0], BALL[ball].at[1], BALL[ball].at[2], o);
            for (int k = 0; k < 3; k++) {
                e[k] = p[k] - o[k];
                r += e[k] * e[k];
            }
            r = sqrtf(r);
            for (int k = 0; k < 3 && r > 1e-3f && r < BALL[ball].r; k++) {
                p[k] = o[k] + e[k] / r * BALL[ball].r;
            }
        }
        for (int k = 0; k < 3; k++) {
            v[i][k] = fminf(fmaxf((p[k] - was[k]) / dt, -120), 120);
        }
    }
}

/* The scarf's two ends, and the parcel bag that swings on its straps. */
void courier_scarf(courier_t* c, const wsa_output_t* body, const float vel[3], float dt) {
    static const float LINK[SCARVES] = { 0.092f, 0.074f };
    float top[SCARVES][3], chest[3], far = 0;
    at(body, WSA_NECK, 0.035f, -0.082f, 0.030f, top[0]);
    at(body, WSA_NECK, -0.030f, -0.085f, 0.022f, top[1]);
    at(body, WSA_CHEST, 0, 0, 0, chest);
    for (int i = 0; i < 3; i++) {
        far += fabsf(top[0][i] - c->scarf[0][0][i]);
    }
    int fresh = !c->scarf_ready || !(far < 12);
    if (fresh) {
        for (int s = 0; s < SCARVES; s++) {
            for (int i = 0; i < SCARF_POINTS; i++) {
                at(body, WSA_NECK, s ? -0.05f : 0.05f, -0.09f - 0.05f * (float)i, 0.02f - LINK[s] * 0.8f * (float)i, c->scarf[s][i]);
            }
        }
        memset(c->scarf_v, 0, sizeof c->scarf_v);
        memset(c->bag, 0, sizeof c->bag);
        memset(c->bag_v, 0, sizeof c->bag_v);
        memcpy(c->chest, chest, sizeof chest);
        memset(c->chest_v, 0, sizeof c->chest_v);
        c->scarf_ready = 1;
    }
    if (!(dt > 0)) {
        return;
    }
    dt = fminf(dt, 0.05f);
    c->flutter = fmodf(c->flutter + dt * 21, 6283.1853f);
    for (int s = 0; s < SCARVES; s++) {
        chain(c->scarf[s], c->scarf_v[s], SCARF_POINTS, LINK[s], top[s], body, vel, 7.5f, c->flutter + (float)s * 2.1f, dt);
    }
    /* the bag: a weight on a spring, thrown about by how the chest speeds up, in the chest's own axes */
    float push[3];
    quat q = { -body->world_rot[WSA_CHEST][0], -body->world_rot[WSA_CHEST][1], -body->world_rot[WSA_CHEST][2], body->world_rot[WSA_CHEST][3] };
    for (int i = 0; i < 3; i++) {
        float v = (chest[i] - c->chest[i]) / dt, a = (v - c->chest_v[i]) / dt;
        push[i] = fresh ? 0 : -160 * a / (160 + fabsf(a)) - (i == 2 ? 9 : 0);
        c->chest[i] = chest[i];
        c->chest_v[i] = v;
    }
    turn(q, push, push);
    for (int i = 0; i < 3; i++) {
        spring(&c->bag[i], &c->bag_v[i], fminf(fmaxf(push[i] / 520, -0.05f), 0.05f), 23, 0.32f, dt);
        c->bag[i] = fminf(fmaxf(c->bag[i], -0.06f), 0.06f);
    }
}

int courier_parts(const courier_t* c, const wsa_output_t* b, part_t* out) {
    static const float JACKET[3] = { 0.90f, 0.60f, 0.15f }, SEAM[3] = { 0.70f, 0.40f, 0.10f }, TROUSERS[3] = { 0.20f, 0.22f, 0.27f }, PAD[3] = { 0.30f, 0.33f, 0.39f }, SHOE[3] = { 0.93f, 0.93f, 0.90f },
                       SCARF[3] = { 0.10f, 0.58f, 0.55f }, DARK[3] = { 0.07f, 0.40f, 0.39f }, GLOVE[3] = { 0.16f, 0.17f, 0.20f }, HELMET[3] = { 0.93f, 0.91f, 0.86f }, SHELL[3] = { 0.78f, 0.76f, 0.72f },
                       VISOR[3] = { 0.06f, 0.09f, 0.13f }, GLINT[3] = { 0.45f, 0.75f, 0.85f }, BAG[3] = { 0.42f, 0.27f, 0.17f }, STRAP[3] = { 0.28f, 0.18f, 0.12f }, PAPER[3] = { 0.80f, 0.66f, 0.46f };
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

    /* hips, a narrow waist, a jacket that stands off a little at the hem */
    PART(WSA_PELVIS, 0, 0, -.045f, .096f, WSA_PELVIS, 0, 0, .045f, .098f, 1.42f, TROUSERS);
    PART(WSA_PELVIS, 0, 0, .055f, .100f, WSA_SPINE, 0, 0, .015f, .100f, 1.38f, STRAP); /* the belt */
    PART(WSA_SPINE, 0, .004f, .000f, .110f, WSA_SPINE, 0, .004f, .040f, .104f, 1.42f, SEAM);
    PART(WSA_SPINE, 0, 0, .040f, .103f, WSA_CHEST, 0, 0, .020f, .112f, 1.34f, JACKET);
    PART(WSA_CHEST, 0, 0, .020f, .112f, WSA_CHEST, 0, .006f, .150f, .110f, 1.46f, JACKET);
    PART(WSA_CHEST, 0, -.006f, .150f, .104f, WSA_CHEST, 0, -.012f, .195f, .078f, 1.70f, JACKET);
    PART(WSA_CHEST, 0, .108f, .00f, .0125f, WSA_CHEST, 0, .108f, .150f, .0125f, 1, SEAM); /* the zip */
    PART(WSA_CHEST, 0, -.010f, .21f, .064f, WSA_NECK, 0, 0, .06f, .050f, 1, TROUSERS);
    PART(WSA_NECK, -.014f, .014f, -.020f, .078f, WSA_NECK, .012f, .006f, .012f, .074f, 1.14f, SCARF);
    PART(WSA_NECK, .012f, .010f, .012f, .068f, WSA_NECK, -.010f, .004f, .036f, .062f, 1.10f, DARK);
    /* the helmet: shell, one wide visor, chin, ear caps, a ridge */
    PART(WSA_HEAD, 0, -.020f, .108f, .122f, WSA_HEAD, 0, -.004f, .098f, .116f, 1, HELMET);
    PART(WSA_HEAD, 0, .030f, .032f, .074f, WSA_HEAD, 0, .058f, .030f, .058f, 1.12f, SHELL);
    PART(WSA_HEAD, -.042f, .064f, .094f, .064f, WSA_HEAD, .042f, .064f, .094f, .064f, 1, VISOR);
    PART(WSA_HEAD, -.062f, .070f, .152f, .016f, WSA_HEAD, .062f, .070f, .152f, .016f, 1, SCARF);
    PART(WSA_HEAD, .034f, .118f, .112f, .0085f, WSA_HEAD, .062f, .104f, .108f, .0065f, 1, GLINT);
    PART(WSA_HEAD, 0, -.100f, .176f, .030f, WSA_HEAD, 0, .046f, .212f, .022f, 1, SCARF);
    PART(WSA_HEAD, -.122f, -.010f, .082f, .030f, WSA_HEAD, -.112f, -.010f, .082f, .038f, 1, SHELL);
    PART(WSA_HEAD, .122f, -.010f, .082f, .030f, WSA_HEAD, .112f, -.010f, .082f, .038f, 1, SHELL);
    /* the bag hangs from its straps and swings; a rolled map under the flap */
    float bx = c->bag[0], by = fminf(c->bag[1], 0.012f), bz = c->bag[2];
    PART(WSA_CHEST, -.062f + bx, -.168f + by, -.045f + bz, .062f, WSA_CHEST, .062f + bx, -.168f + by, -.045f + bz, .062f, 1, BAG);
    PART(WSA_CHEST, -.062f + bx, -.166f + by * .8f, .045f + bz, .062f, WSA_CHEST, .062f + bx, -.166f + by * .8f, .045f + bz, .062f, 1, BAG);
    PART(WSA_CHEST, -.064f + bx * .8f, -.160f + by * .6f, .110f + bz, .052f, WSA_CHEST, .064f + bx * .8f, -.160f + by * .6f, .110f + bz, .052f, 1, STRAP);
    PART(WSA_CHEST, -.150f + bx * .7f, -.150f + by * .6f, .168f + bz * 1.2f, .024f, WSA_CHEST, .150f + bx * .7f, -.150f + by * .6f, .168f + bz * 1.2f, .024f, 1, PAPER);
    PART(WSA_CHEST, bx, -.226f + by, .010f + bz, .016f, WSA_CHEST, bx, -.222f + by, -.020f + bz, .016f, 1.4f, SCARF);

    for (int right = 0; right < 2; right++) {
        float s = right ? 1.0f : -1.0f;
        int arm = WSA_UPPER_ARM_L + right, fore = WSA_FOREARM_L + right, hand = WSA_HAND_L + right;
        int thigh = WSA_THIGH_L + right, shin = WSA_SHIN_L + right, foot = WSA_FOOT_L + right;
        PART(WSA_CHEST, s * .085f, .085f, .035f, .016f, WSA_CHEST, s * .095f, .062f, .190f, .016f, 1.5f, STRAP);
        PART(WSA_CHEST, s * .095f, .062f, .190f, .016f, WSA_CHEST, s * .085f + bx * .5f, -.120f, .165f + bz * .5f, .016f, 1.5f, STRAP);
        PART(WSA_CHEST, s * .085f, -.005f, .185f, .078f, arm, 0, 0, -.004f, .066f, 1, JACKET);
        PART(arm, s * -.004f, 0, .002f, .068f, arm, s * .105f, 0, 0, .056f, 1, JACKET);
        PART(arm, s * .105f, 0, 0, .056f, fore, 0, 0, 0, .046f, 1, JACKET);
        PART(fore, s * -.012f, -.012f, 0, .043f, fore, s * .022f, -.012f, 0, .041f, 1, SEAM); /* the elbow */
        PART(fore, 0, 0, 0, .046f, fore, s * .135f, 0, 0, .042f, 1, JACKET);
        PART(fore, s * .135f, 0, 0, .044f, fore, s * .150f, 0, 0, .042f, 1, SEAM);
        PART(fore, s * .15f, 0, 0, .032f, hand, s * -.01f, 0, 0, .026f, 1, GLOVE);
        PART(fore, s * .205f, 0, 0, .033f, fore, s * .222f, 0, 0, .033f, 1, SCARF); /* the glove's strap */
        /* the hand: a flat palm, four fingers and a thumb in two pieces each */
        PART(hand, s * .022f, .012f, 0, .0225f, hand, s * .070f, .021f, .002f, .0190f, 1, GLOVE);
        PART(hand, s * .022f, -.010f, 0, .0225f, hand, s * .068f, -.019f, .000f, .0180f, 1, GLOVE);
        for (int f = 1; f < 5; f++) {
            static const float ROW[5] = { 0, .0295f, .0100f, -.0095f, -.0275f }, LONG[5] = { 0, .043f, .047f, .044f, .036f };
            float y = ROW[f], fan = b->spread[!right] * (.30f - .17f * (float)(f - 1)), g1 = b->finger[!right][f][0], g2 = g1 + b->finger[!right][f][1], len = LONG[f], r = f == 4 ? .0105f : .0120f;
            float x0 = .080f, x1 = x0 + len * cosf(g1), z1 = -len * sinf(g1), y1 = y + len * cosf(g1) * fan, x2 = x1 + len * .82f * cosf(g2), z2 = z1 - len * .82f * sinf(g2), y2 = y1 + len * .8f * cosf(g2) * fan;
            PART(hand, s * x0, y, 0, r, hand, s * x1, y1, z1, r * .95f, 1, GLOVE);
            PART(hand, s * x1, y1, z1, r * .95f, hand, s * x2, y2, z2, r * .82f, 1, GLOVE);
        }
        float t1 = b->finger[!right][0][0], t2 = b->finger[!right][0][1], fold = unit01(t1 / .66f), splay = .55f + .45f * b->spread[!right] - .5f * fold;
        float kx = .056f + .012f * fold, ky = .030f + .034f * splay, kz = -.010f - .024f * fold;
        PART(hand, s * .022f, .022f, -.004f, .0155f, hand, s * kx, ky, kz, .0135f, 1, GLOVE);
        PART(hand, s * kx, ky, kz, .0135f, hand, s * (kx + .030f), ky + .020f * splay - .032f * sinf(t2) * fold, kz - .024f * sinf(t2), .0110f, 1, GLOVE);

        PART(thigh, 0, .002f, .010f, .092f, thigh, 0, .006f, -.200f, .078f, 1, TROUSERS);
        PART(thigh, 0, .006f, -.200f, .078f, shin, 0, 0, .010f, .060f, 1, TROUSERS);
        PART(thigh, s * .078f, 0, -.160f, .030f, thigh, s * .070f, 0, -.245f, .030f, 1, PAD); /* a pocket */
        PART(shin, 0, .022f, .022f, .048f, shin, 0, .020f, -.050f, .042f, 1, PAD); /* the knee pad */
        PART(shin, 0, 0, 0, .060f, shin, 0, -.012f, -.130f, .061f, 1, TROUSERS);
        PART(shin, 0, -.012f, -.130f, .061f, shin, 0, 0, -.325f, .043f, 1, TROUSERS);
        PART(shin, 0, 0, -.330f, .046f, shin, 0, 0, -.345f, .045f, 1, PAD);
        PART(shin, 0, 0, -.350f, .037f, foot, 0, -.004f, -.010f, .039f, 1, SHOE);
        PART(foot, 0, -.026f, -.038f, .041f, foot, 0, .055f, -.040f, .038f, 1.02f, SHOE);
        PART(foot, 0, .055f, -.044f, .037f, foot, 0, .118f, -.052f, .027f, 1.32f, SHOE);
        PART(foot, 0, .050f, -.012f, .016f, foot, 0, .092f, -.024f, .014f, 1.5f, SCARF); /* the laces */
        PART(foot, 0, -.030f, -.064f, .0190f, foot, 0, .060f, -.064f, .0190f, 2.0f, SCARF);
        PART(foot, 0, .060f, -.064f, .0190f, foot, 0, .132f, -.062f, .0170f, 1.9f, SCARF); /* the sole */
    }
    for (int s = 0; s < SCARVES; s++) {
        for (int i = 1; i < SCARF_POINTS; i++) {
            part_t* p = &out[n++];
            memcpy(p->a, c->scarf[s][i - 1], sizeof p->a);
            memcpy(p->b, c->scarf[s][i], sizeof p->b);
            p->ra = i == 1 ? .022f : .013f;
            p->rb = i == SCARF_POINTS - 1 ? .016f : .013f;
            at(b, WSA_CHEST, 0, 0, 0, o);
            at(b, WSA_CHEST, 1, 0, 0, wide);
            for (int k = 0; k < 3; k++) {
                p->side[k] = wide[k] - o[k];
                p->color[k] = i == SCARF_POINTS - 1 ? HELMET[k] : (s ? DARK : SCARF)[k];
            }
            p->flat = i == 1 ? 1.8f : 3.4f;
            p->glow = 0;
        }
    }
#undef PART
    return n;
}
