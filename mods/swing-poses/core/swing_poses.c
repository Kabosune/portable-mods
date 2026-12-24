// SPDX-License-Identifier: MIT
/* swing_poses.c - See swing_poses.h. */
#include "swing_poses.h"
#include "sp_clips_data.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f

/* ---- numbers ---- */

typedef struct vec { float x, y, z; } vec;
typedef struct quat { float x, y, z, w; } quat;

static const quat SAME = { 0, 0, 0, 1 };

static vec v3(float x, float y, float z) { vec v = { x, y, z }; return v; }
static vec plus(vec a, vec b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static vec minus(vec a, vec b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static vec scaled(vec a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static float dot(vec a, vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static vec cross(vec a, vec b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float length(vec a) { return sqrtf(dot(a, a)); }
static vec unit(vec a, vec otherwise) { float l = length(a); return l > 1e-5f ? scaled(a, 1 / l) : otherwise; }
static vec at_most(vec a, float most) { float l = length(a); return l > most ? scaled(a, most / l) : a; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float part(float v) { return clampf(v, 0, 1); }
static float step3(float v) { v = part(v); return v * v * (3 - 2 * v); }
static float follow(float rate, float dt) { return 1 - expf(-rate * dt); }
static float finite0(float v) { return isfinite(v) ? v : 0; }

static vec get(const float a[3]) { return v3(finite0(a[0]), finite0(a[1]), finite0(a[2])); }
static void put(float o[3], vec v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }
static quat getq(const float a[4]) { quat q = { a[0], a[1], a[2], a[3] }; return q; }
static void putq(float o[4], quat q) { o[0] = q.x; o[1] = q.y; o[2] = q.z; o[3] = q.w; }

static quat inverse(quat q) { quat r = { -q.x, -q.y, -q.z, q.w }; return r; }
static quat times(quat a, quat b) {
    quat q = { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
               a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
    return q;
}
static quat unitq(quat q) {
    float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-6f) || !isfinite(l)) {
        return SAME;
    }
    quat r = { q.x / l, q.y / l, q.z / l, q.w / l };
    return r;
}
static vec turn(quat q, vec v) {
    vec u = v3(q.x, q.y, q.z), t = scaled(cross(u, v), 2);
    return plus(plus(v, scaled(t, q.w)), cross(u, t));
}
static quat about(vec axis, float angle) {
    float s = sinf(angle * .5f);
    quat q = { axis.x * s, axis.y * s, axis.z * s, cosf(angle * .5f) };
    return q;
}
static quat turn_by(vec r) { /* by |r| about r */
    float l = length(r);
    return l > 1e-6f ? about(scaled(r, 1 / l), l) : SAME;
}
static vec turn_of(quat q) { /* the other way around, the short way */
    if (q.w < 0) {
        q.x = -q.x, q.y = -q.y, q.z = -q.z, q.w = -q.w;
    }
    vec v = v3(q.x, q.y, q.z);
    float s = length(v);
    return s > 1e-6f ? scaled(v, 2 * atan2f(s, q.w) / s) : scaled(v, 2);
}
static quat mixq(quat a, quat b, float t) {
    float k = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, h = 1 - t;
    quat q = { a.x * h + b.x * k, a.y * h + b.y * k, a.z * h + b.z * k, a.w * h + b.w * k };
    return unitq(q);
}
static quat between(vec a, vec b, float most) { /* turns direction a towards b, by at most this much */
    vec axis = cross(a, b);
    float s = length(axis), angle = atan2f(s, dot(a, b));
    return s > 1e-5f ? about(scaled(axis, 1 / s), fminf(angle, most)) : SAME;
}
static quat limited(quat from, quat to, float most) {
    vec r = turn_of(times(to, inverse(from)));
    float l = length(r);
    return l > most ? unitq(times(turn_by(scaled(r, most / l)), from)) : to;
}
/* A damped spring towards `to` that never blows up; small steps, so that it looks the same at every frame rate. */
static void spring(float* x, float* v, float to, float stiff, float damping, float dt) {
    int n = (int)(dt * 240) + 1;
    float h = dt / (float)n;
    for (int i = 0; i < n; i++) {
        *v = (*v + (to - *x) * stiff * stiff * h) / (1 + 2 * damping * stiff * h);
        *x += *v * h;
    }
}

/* ---- skeleton ---- */

static const int PARENT[SP_JOINTS] = { -1, SP_HIPS, SP_SPINE, SP_CHEST, SP_NECK, SP_CHEST, SP_CHEST, SP_CLAVICLE_L, SP_CLAVICLE_R, SP_UPPER_ARM_L, SP_UPPER_ARM_R,
                                       SP_FOREARM_L, SP_FOREARM_R, SP_HIPS, SP_HIPS, SP_THIGH_L, SP_THIGH_R, SP_SHIN_L, SP_SHIN_R };
static const char* const JOINT_NAME[SP_JOINTS] = { "hips", "spine", "chest", "neck", "head", "clavicle_l", "clavicle_r", "upper_arm_l", "upper_arm_r", "forearm_l", "forearm_r",
                                                   "hand_l", "hand_r", "thigh_l", "thigh_r", "shin_l", "shin_r", "foot_l", "foot_r" };

int sp_joint_parent(int j) { return j >= 0 && j < SP_JOINTS ? PARENT[j] : -1; }
const char* sp_joint_name(int j) { return j >= 0 && j < SP_JOINTS ? JOINT_NAME[j] : ""; }

void sp_skeleton_default(sp_skeleton_t* k, float height) {
    static const float REST[SP_JOINTS][3] = { /* 1.8 m; the same numbers are in tools/body.py */
        { 0, 0, .95f }, { 0, 0, .06f }, { 0, 0, .20f }, { 0, 0, .27f }, { 0, .01f, .10f }, { -.03f, 0, .235f }, { .03f, 0, .235f }, { -.16f, 0, .02f }, { .16f, 0, .02f },
        { -.29f, 0, 0 }, { .29f, 0, 0 }, { -.26f, 0, 0 }, { .26f, 0, 0 }, { -.095f, 0, -.02f }, { .095f, 0, -.02f }, { 0, 0, -.43f }, { 0, 0, -.43f }, { 0, 0, -.42f }, { 0, 0, -.42f } };
    if (!k) {
        return;
    }
    float s = height > 0 && isfinite(height) ? height / 1.8f : 1;
    for (int j = 0; j < SP_JOINTS; j++) {
        put(k->offset[j], scaled(get(REST[j]), s));
    }
    k->palm = .08f * s;
    k->sole = .08f * s;
    k->heel = .06f * s;
    k->toe = .16f * s;
}

static int is_elbow(int j) { return j == SP_FOREARM_L || j == SP_FOREARM_R; }
static int is_knee(int j) { return j == SP_SHIN_L || j == SP_SHIN_R; }
static int is_hinge(int j) { return is_elbow(j) || is_knee(j); }
static quat hinge(int j, float bend) { return is_knee(j) ? about(v3(1, 0, 0), -bend) : about(v3(0, 0, 1), j == SP_FOREARM_L ? -bend : bend); }
static float hinge_of(int j, quat q) {
    float s = is_knee(j) ? -q.x : j == SP_FOREARM_L ? -q.z : q.z, a = 2 * atan2f(s, q.w);
    return clampf(a > PI ? a - 2 * PI : a < -PI ? a + 2 * PI : a, .02f, 2.6f);
}

/* ---- poses ---- */

void sp_pose_rest(sp_pose_t* p) {
    memset(p, 0, sizeof *p);
    for (int j = 0; j < SP_JOINTS; j++) {
        p->rot[j][3] = 1;
    }
}
void sp_pose_stand(sp_pose_t* p) {
    sp_pose_rest(p);
    for (int s = 0; s < 2; s++) {
        float side = s ? 1.f : -1.f;
        putq(p->rot[SP_UPPER_ARM_L + s], times(about(v3(1, 0, 0), .06f), about(v3(0, 1, 0), side * 1.40f)));
        putq(p->rot[SP_FOREARM_L + s], hinge(SP_FOREARM_L + s, .28f));
        putq(p->rot[SP_THIGH_L + s], times(about(v3(0, 1, 0), -side * .05f), about(v3(1, 0, 0), .04f)));
        putq(p->rot[SP_SHIN_L + s], hinge(SP_SHIN_L + s, .08f));
        putq(p->rot[SP_FOOT_L + s], about(v3(1, 0, 0), .04f));
        p->grip[s] = .3f;
    }
    p->move[2] = -.002f;
}
void sp_pose_mirror(sp_pose_t* p) {
    sp_pose_t was = *p;
    for (int j = 0; j < SP_JOINTS; j++) {
        const float* q = was.rot[j < SP_CLAVICLE_L ? j : j % 2 ? j + 1 : j - 1]; /* left ones are odd */
        p->rot[j][0] = q[0];
        p->rot[j][1] = -q[1];
        p->rot[j][2] = -q[2];
        p->rot[j][3] = q[3];
    }
    p->move[0] = -was.move[0];
    p->grip[0] = was.grip[1];
    p->grip[1] = was.grip[0];
}
void sp_pose_blend(sp_pose_t* p, const sp_pose_t* o, float t) {
    t = part(finite0(t));
    if (t <= 0) {
        return;
    }
    for (int j = 0; j < SP_JOINTS; j++) {
        putq(p->rot[j], mixq(getq(p->rot[j]), getq(o->rot[j]), t));
    }
    for (int i = 0; i < 3; i++) {
        p->move[i] += (o->move[i] - p->move[i]) * t;
    }
    for (int s = 0; s < 2; s++) {
        p->grip[s] += (o->grip[s] - p->grip[s]) * t;
    }
}

/* ---- clips ---- */

static int is_clip(int c) { return c >= 0 && c < SP_CLIPS; }

int sp_clip_find(const char* name) {
    for (int i = 0; name && i < SP_CLIPS; i++) {
        if (!strcmp(name, sp_clip_data[i].name)) {
            return i;
        }
    }
    return -1;
}
int sp_clip_info(int c, sp_clip_info_t* out) {
    if (!is_clip(c) || !out) {
        return 0;
    }
    const sp_clip_data_t* d = &sp_clip_data[c];
    out->name = d->name;
    out->seconds = d->seconds;
    out->kind = d->kind;
    out->holds = d->holds;
    out->floor = d->floor;
    return 1;
}

/* Smooth curves through the keys (Catmull-Rom); every four numbers of a joint are one rotation. */
void sp_clip_sample(int c, float time, int mirrored, sp_pose_t* out) {
    if (!is_clip(c)) {
        sp_pose_stand(out);
        return;
    }
    const sp_clip_data_t* d = &sp_clip_data[c];
    int loop = d->kind == SP_CLIP_LOOP, spans = loop ? d->keys : d->keys - 1, k[4];
    float x = finite0(time) / d->seconds;
    x = loop ? x - floorf(x) : part(x);
    x *= (float)spans;
    int at = (int)x < spans ? (int)x : spans - 1;
    x = clampf(x - (float)at, 0, 1);
    for (int i = 0; i < 4; i++) {
        int n = at + i - 1;
        k[i] = d->first + (loop ? (n + d->keys) % d->keys : n < 0 ? 0 : n >= d->keys ? d->keys - 1 : n);
    }
    const float x2 = x * x, x3 = x2 * x;
    const float w[4] = { .5f * (-x3 + 2 * x2 - x), .5f * (3 * x3 - 5 * x2 + 2), .5f * (-3 * x3 + 4 * x2 + x), .5f * (x3 - x2) };
    float v[SP_KEY_VALUES] = { 0 };
    for (int i = 0; i < 4; i++) {
        const int16_t *key = sp_clip_key[k[i]], *near = sp_clip_key[k[1]];
        for (int j = 0; j < SP_JOINTS; j++) {
            float same = 0;
            for (int n = j * 4; n < j * 4 + 4; n++) {
                same += (float)key[n] * (float)near[n];
            }
            for (int n = j * 4; n < j * 4 + 4; n++) {
                v[n] += (same < 0 ? -w[i] : w[i]) * (float)key[n];
            }
        }
        for (int n = SP_JOINTS * 4; n < SP_KEY_VALUES; n++) {
            v[n] += w[i] * (float)key[n] / 8192.f;
        }
    }
    for (int j = 0; j < SP_JOINTS; j++) {
        quat q = { v[j * 4], v[j * 4 + 1], v[j * 4 + 2], v[j * 4 + 3] };
        putq(out->rot[j], unitq(q));
    }
    memcpy(out->move, v + SP_JOINTS * 4, sizeof out->move);
    out->grip[0] = part(v[SP_KEY_VALUES - 2]);
    out->grip[1] = part(v[SP_KEY_VALUES - 1]);
    if (mirrored) {
        sp_pose_mirror(out);
    }
}

/* ---- track ---- */

void sp_track_init(sp_track_t* t) { memset(t, 0, sizeof *t); }

void sp_track_play(sp_track_t* t, int clip, float fade, float rate, int mirrored) {
    if (t->count == SP_TRACK_LAYERS) { /* the oldest makes room */
        t->count--;
    }
    for (int i = t->count; i > 0; i--) {
        t->layer[i] = t->layer[i - 1];
        t->rate[i] = t->rate[i - 1];
        t->fade[i] = t->fade[i - 1];
    }
    t->count++;
    memset(&t->layer[0], 0, sizeof t->layer[0]);
    t->layer[0].clip = is_clip(clip) ? clip : -1;
    t->layer[0].mirrored = mirrored;
    t->rate[0] = isfinite(rate) ? rate : 1;
    t->fade[0] = fade > 0 && isfinite(fade) ? fade : 0;
    if (t->fade[0] <= 0) {
        t->layer[0].weight = 1;
        t->count = 1;
    }
}
void sp_track_step(sp_track_t* t, float dt) {
    if (!(dt > 0) || !isfinite(dt) || t->count < 1) {
        return;
    }
    float was = t->layer[0].weight, now = t->fade[0] > 0 ? fminf(was + dt / t->fade[0], 1) : 1;
    for (int i = 0; i < t->count; i++) {
        sp_clip_info_t c;
        if (sp_clip_info(t->layer[i].clip, &c) && c.kind != SP_CLIP_SWEEP) {
            float at = t->layer[i].time + dt * t->rate[i];
            t->layer[i].time = c.kind == SP_CLIP_LOOP ? fmodf(at, c.seconds) : clampf(at, 0, c.seconds);
        }
        if (i > 0) { /* what is older makes way, in the same proportions */
            t->layer[i].weight *= was < 1 ? (1 - now) / (1 - was) : 0;
        }
    }
    t->layer[0].weight = now;
    if (now >= 1) {
        t->count = 1;
    }
}
void sp_track_place(sp_track_t* t, float place) {
    if (t->count > 0 && is_clip(t->layer[0].clip) && sp_clip_data[t->layer[0].clip].kind == SP_CLIP_SWEEP) {
        t->layer[0].time = part(finite0(place));
    }
}
int sp_track_done(const sp_track_t* t, float early) {
    if (t->count < 1 || !is_clip(t->layer[0].clip)) {
        return 1;
    }
    const sp_clip_data_t* d = &sp_clip_data[t->layer[0].clip];
    return d->kind == SP_CLIP_ONCE && t->layer[0].time >= d->seconds - finite0(early);
}

/* ---- the body as it stands in the world ---- */

typedef struct body {
    const sp_skeleton_t* k;
    quat local[SP_JOINTS], world[SP_JOINTS];
    vec  pos[SP_JOINTS];
} body_t;

static void place(body_t* b, int from) { /* everything from this joint on */
    for (int j = from > 0 ? from : 1; j < SP_JOINTS; j++) {
        int p = PARENT[j];
        b->world[j] = unitq(times(b->world[p], b->local[j]));
        b->pos[j] = plus(b->pos[p], turn(b->world[p], get(b->k->offset[j])));
    }
}
static void turn_joint(body_t* b, int j, quat by) { /* by a turn in the world */
    b->local[j] = unitq(times(inverse(b->world[PARENT[j]]), times(by, b->world[j])));
    place(b, j);
}

/* Shoulder or hip a, elbow or knee a + 2, end a + 4: the hinge gives the distance, then the whole limb is swung over.
 * So the elbow stays on the side where the pose has it. */
static void reach(body_t* b, int a, vec goal, float weight) {
    if (weight <= 1e-4f) {
        return;
    }
    int mid = a + 2, end = a + 4;
    goal = plus(b->pos[end], scaled(minus(goal, b->pos[end]), part(weight)));
    float l1 = length(get(b->k->offset[mid])), l2 = length(get(b->k->offset[end])), d = length(minus(goal, b->pos[a]));
    if (l1 < 1e-4f || l2 < 1e-4f) {
        return;
    }
    b->local[mid] = hinge(mid, clampf(acosf(clampf((d * d - l1 * l1 - l2 * l2) / (2 * l1 * l2), -1, 1)), .02f, 2.75f));
    place(b, mid);
    vec from = unit(minus(b->pos[end], b->pos[a]), v3(0, 0, -1)), to = unit(minus(goal, b->pos[a]), from);
    if (dot(from, to) < -.9999f) { /* exactly behind: over the hinge */
        turn_joint(b, a, about(turn(b->world[a], is_knee(mid) ? v3(1, 0, 0) : v3(0, 0, 1)), 2));
        from = unit(minus(b->pos[end], b->pos[a]), from);
    }
    turn_joint(b, a, between(from, to, PI));
}
static void set_world(body_t* b, int j, quat q) {
    b->local[j] = unitq(times(inverse(b->world[PARENT[j]]), q));
    place(b, j);
}

/* ---- the player ---- */

void sp_params_default(sp_params_t* p) {
    p->looseness = 1;
    p->life = 1;
    p->gravity = 9.81f;
    p->pull = .3f;
    p->turn_rate = 22;
    p->joint_rate = 24;
}
void sp_state_init(sp_state_t* s) { memset(s, 0, sizeof *s); }

static vec direction(const float a[3], vec otherwise) { /* also when the numbers are huge */
    vec v = get(a);
    float most = fmaxf(fabsf(v.x), fmaxf(fabsf(v.y), fabsf(v.z)));
    return most > 1e-6f ? unit(scaled(v, 1 / most), otherwise) : otherwise;
}
static quat frame(const float forward[3], const float up[3]) {
    vec z = direction(up, v3(0, 0, 1)), f = direction(forward, v3(0, 1, 0)), x = cross(f, z);
    if (length(x) < 1e-3f) {
        x = cross(fabsf(z.y) < .9f ? v3(0, 1, 0) : v3(0, 0, -1), z);
    }
    x = unit(x, v3(1, 0, 0));
    vec y = cross(z, x);
    float t = x.x + y.y + z.z;
    quat q;
    if (t > 0) {
        quat r = { y.z - z.y, z.x - x.z, x.y - y.x, 1 + t };
        q = r;
    } else if (x.x > y.y && x.x > z.z) {
        quat r = { 1 + x.x - y.y - z.z, y.x + x.y, z.x + x.z, y.z - z.y };
        q = r;
    } else if (y.y > z.z) {
        quat r = { y.x + x.y, 1 + y.y - x.x - z.z, z.y + y.z, z.x - x.z };
        q = r;
    } else {
        quat r = { z.x + x.z, z.y + y.z, 1 + z.z - x.x - y.y, x.y - y.x };
        q = r;
    }
    return unitq(q);
}

static float weight_of(float w) { w = part(finite0(w)); return w < 1e-4f ? 0 : w; }

/* How much of the result lies on the ground is returned. */
static float blend_layers(const sp_input_t* in, sp_pose_t* p) {
    float sum = 0, floor = 0;
    for (int i = 0; in->layer && i < in->layers; i++) {
        sum += is_clip(in->layer[i].clip) ? weight_of(in->layer[i].weight) : 0;
    }
    if (in->base) {
        *p = *in->base;
        for (int j = 0; j < SP_JOINTS; j++) {
            putq(p->rot[j], unitq(getq(p->rot[j])));
        }
        put(p->move, at_most(get(p->move), 10));
        p->grip[0] = part(finite0(p->grip[0]));
        p->grip[1] = part(finite0(p->grip[1]));
    } else {
        sp_pose_stand(p);
    }
    float so_far = fmaxf(1 - sum, 0);
    for (int i = 0; in->layer && i < in->layers; i++) {
        float w = is_clip(in->layer[i].clip) ? weight_of(in->layer[i].weight) : 0;
        if (w > 0) {
            sp_pose_t q;
            sp_clip_sample(in->layer[i].clip, in->layer[i].time, in->layer[i].mirrored, &q);
            sp_pose_blend(p, &q, w / (so_far + w));
            so_far += w;
            floor += sp_clip_data[in->layer[i].clip].floor ? w : 0;
        }
    }
    return floor / so_far;
}

/* How a joint follows its pose: stiff in the middle of the body, later and looser towards the ends. push: how much forces swing
 * what hangs on it. */
static const struct { float stiff, damping, push; } FEEL[SP_JOINTS] = {
    { 0, 1, 0 }, { 32, .9f, .06f }, { 28, .85f, .06f }, { 24, .85f, 0 }, { 22, .8f, 0 }, { 30, .85f, 0 }, { 30, .85f, 0 }, { 23, .68f, .32f }, { 23, .68f, .32f }, { 20, .62f, .26f },
    { 20, .62f, .26f }, { 17, .55f, .4f }, { 17, .55f, .4f }, { 23, .72f, .26f }, { 23, .72f, .26f }, { 20, .66f, .36f }, { 20, .66f, .36f }, { 17, .6f, .28f }, { 17, .6f, .28f } };

static float wave(float t, float speed, float shift) { return sinf(fmodf(t * speed + shift, 2 * PI)); }

/* Breath and small movements, the load on a body that hangs, and what inertia and wind do to loose limbs. */
static void weight(const sp_params_t* pr, sp_state_t* s, const body_t* b, sp_pose_t* p, float hang, float dt) {
    const float t = s->clock, life = part(finite0(pr->life)), loose = part(finite0(pr->looseness)), heavy = part(s->load / 1.5f) * hang * loose, light = part(-s->load) * hang * loose;
    vec add[SP_JOINTS];
    memset(add, 0, sizeof add);
    add[SP_CHEST].x += .02f * life * wave(t, 1.9f, 0);
    add[SP_SPINE].x += .09f * heavy - .08f * light; /* long under load, folded without */
    add[SP_CHEST].x += .06f * heavy - .06f * light;
    for (int i = 0; i < 2; i++) {
        float k = i ? 2.3f : 0, side = i ? 1.f : -1.f;
        add[SP_CLAVICLE_L + i].y -= side * .016f * life * wave(t, 1.9f, -.4f);
        add[SP_UPPER_ARM_L + i].y += .035f * life * wave(t, 1.33f, 1 + k);
        add[SP_FOREARM_L + i].z += side * .05f * life * wave(t, 1.71f, k);
        add[SP_HAND_L + i].y += .07f * life * wave(t, 2.17f, .5f + k);
        add[SP_THIGH_L + i].x += .035f * life * wave(t, 1.57f, k) - .12f * heavy + .18f * light;
        add[SP_SHIN_L + i].x += -.05f * life * wave(t, 1.57f, k - .8f) + .3f * heavy - .25f * light;
        add[SP_FOOT_L + i].x += .06f * life * wave(t, 1.57f, k - 1.6f);
    }
    /* seen from the hips: what is not gravity pulls the other way, and the wind */
    vec v = get(s->vel), force = scaled(get(s->acc), -1 / fmaxf(pr->gravity, 1));
    float speed = length(v);
    force = plus(force, scaled(v, -.7f / (speed + 25)));
    force = turn(inverse(b->world[SP_HIPS]), force);
    force = scaled(force, loose / (1 + .4f * length(force)));

    quat now[SP_JOINTS];
    now[SP_HIPS] = SAME;
    for (int j = 1; j < SP_JOINTS; j++) {
        quat parent = now[PARENT[j]], to = getq(p->rot[j]);
        vec r = add[j];
        if (FEEL[j].push > 0) {
            vec along = j >= SP_FOOT_L ? v3(0, 1, 0) : j >= SP_THIGH_L ? v3(0, 0, -1) : j >= SP_CLAVICLE_L ? v3(j % 2 ? -1.f : 1.f, 0, 0) : v3(0, 0, 1);
            r = plus(r, at_most(scaled(cross(turn(to, along), turn(inverse(parent), force)), FEEL[j].push), .45f));
        }
        float* w = s->turn_v[j];
        if (is_hinge(j)) { /* one number, on its own axis */
            float bend = hinge_of(j, to), more = is_knee(j) ? -r.x : j == SP_FOREARM_L ? -r.z : r.z, x = s->turn[j][0];
            bend = clampf(bend + more, .02f, 2.6f);
            if (loose > 0 && s->ready) {
                spring(&x, w, bend, FEEL[j].stiff / fmaxf(loose, .1f), FEEL[j].damping, dt);
                if (x < .02f || x > 2.6f) {
                    x = clampf(x, .02f, 2.6f);
                    *w = 0;
                }
            } else {
                x = bend, *w = 0;
            }
            s->turn[j][0] = x;
            now[j] = times(parent, hinge(j, x));
            putq(p->rot[j], hinge(j, x));
            continue;
        }
        to = unitq(times(turn_by(r), to));
        quat q = s->ready ? getq(s->turn[j]) : to;
        if (loose > 0 && s->ready) {
            const float stiff = FEEL[j].stiff / fmaxf(loose, .1f);
            const int n = (int)(dt * 240) + 1;
            const float h = dt / (float)n;
            vec spin = get(w);
            for (int i = 0; i < n; i++) {
                vec off = turn_of(times(q, inverse(to)));
                spin = scaled(minus(spin, scaled(off, stiff * stiff * h)), 1 / (1 + 2 * FEEL[j].damping * stiff * h));
                q = unitq(times(turn_by(scaled(at_most(spin, 40), h)), q));
            }
            put(w, spin);
        } else {
            q = to;
            put(w, v3(0, 0, 0));
        }
        putq(s->turn[j], q);
        if (j == SP_THIGH_L || j == SP_THIGH_R) { /* a hip does not go far back, whatever pushes */
            vec d = turn(q, v3(0, 0, -1));
            float back = atan2f(-d.y, fmaxf(-d.z, .05f));
            if (back > .65f) {
                q = unitq(times(about(v3(1, 0, 0), (back - .65f) * .8f), q));
            }
        }
        now[j] = times(parent, q);
        putq(p->rot[j], q);
    }
}

/* The height of the lowest point of the body over the hips, along up. The same points as lowest() in tools/body.py. */
static float lowest(const body_t* b, const sp_pose_t* p, vec up) {
    static const struct { int joint; float r; } ROUND[] = { { SP_HEAD, .1f }, { SP_NECK, .09f }, { SP_CHEST, .13f }, { SP_SPINE, .12f }, { SP_HIPS, .12f }, { SP_UPPER_ARM_L, .065f }, { SP_UPPER_ARM_R, .065f },
        { SP_FOREARM_L, .045f }, { SP_FOREARM_R, .045f }, { SP_HAND_L, .03f }, { SP_HAND_R, .03f }, { SP_SHIN_L, .06f }, { SP_SHIN_R, .06f } };
    const sp_skeleton_t* k = b->k;
    body_t t = *b;
    float low = 1e9f, size = k->offset[SP_HIPS][2] / .95f;
    for (int j = 1; j < SP_JOINTS; j++) {
        t.local[j] = getq(p->rot[j]);
    }
    place(&t, 1);
    for (int i = 0; i < (int)(sizeof ROUND / sizeof *ROUND); i++) {
        low = fminf(low, dot(t.pos[ROUND[i].joint], up) - ROUND[i].r * size);
    }
    for (int s = 0; s < 2; s++) {
        quat foot = t.world[SP_FOOT_L + s];
        low = fminf(low, dot(plus(t.pos[SP_FOOT_L + s], turn(foot, v3(0, -k->heel, -k->sole))), up));
        low = fminf(low, dot(plus(t.pos[SP_FOOT_L + s], turn(foot, v3(0, k->toe, -k->sole))), up));
        low = fminf(low, dot(plus(t.pos[SP_HAND_L + s], turn(t.world[SP_HAND_L + s], v3(s ? k->palm * 1.9f : -k->palm * 1.9f, 0, 0))), up) - .015f * size);
    }
    return low - dot(t.pos[SP_HIPS], up);
}

static void look(const sp_input_t* in, sp_state_t* s, body_t* b, float dt) {
    float want = weight_of(in->look_weight);
    quat chest = b->world[SP_CHEST];
    vec d = turn(inverse(chest), unit(minus(get(in->look), b->pos[SP_HEAD]), turn(chest, v3(0, 1, 0))));
    float level = sqrtf(d.x * d.x + d.y * d.y), yaw = atan2f(-d.x, d.y), pitch = atan2f(d.z, level);
    want *= step3((2.6f - fabsf(yaw)) / .8f) * step3(level / .35f) * (1 - step3((s->spin - 3) / 3)); /* behind, overhead, or in a flip: the pose's own */
    yaw = clampf(yaw, -1.2f, 1.2f);
    pitch = clampf(pitch, -.8f, .7f);
    if (!s->ready || s->gaze_on < .01f) {
        s->gaze[0] = yaw, s->gaze[1] = pitch, s->gaze_v[0] = s->gaze_v[1] = 0;
    }
    spring(&s->gaze[0], &s->gaze_v[0], yaw, 10, 1, dt);
    spring(&s->gaze[1], &s->gaze_v[1], pitch, 10, 1, dt);
    s->gaze_on += (want - s->gaze_on) * follow(8, dt);
    if (s->gaze_on < 1e-4f) {
        return;
    }
    quat neck = times(about(v3(0, 0, 1), s->gaze[0] * .4f), about(v3(1, 0, 0), s->gaze[1] * .4f)), head = times(about(v3(0, 0, 1), s->gaze[0] * .6f), about(v3(1, 0, 0), s->gaze[1] * .6f));
    b->local[SP_NECK] = mixq(b->local[SP_NECK], neck, s->gaze_on);
    b->local[SP_HEAD] = mixq(b->local[SP_HEAD], head, s->gaze_on);
    place(b, SP_NECK);
}

static float hold_weight(const sp_hold_t* h) { return h->kind == SP_HOLD_LINE || h->kind == SP_HOLD_FLAT ? weight_of(h->weight) : 0; }
static vec palm_of(const sp_skeleton_t* k, int side, int flat) { return v3(side ? k->palm : -k->palm, 0, flat ? -.025f : -.03f); }

static void hand_to(body_t* b, int side, const sp_hold_t* h) {
    float w = hold_weight(h);
    if (w <= 0) {
        return;
    }
    int arm = SP_UPPER_ARM_L + side, hand = SP_HAND_L + side, flat = h->kind == SP_HOLD_FLAT;
    vec goal = get(h->pos), dir = direction(h->dir, v3(0, 0, 1)), palm = palm_of(b->k, side, flat);
    reach(b, arm, minus(goal, turn(b->world[hand], palm)), w);
    /* around a line the thumb's side goes up it as far as a wrist does; on a surface the palm lies flat */
    quat own = b->world[hand], held = flat ? times(between(turn(own, v3(0, 0, 1)), dir, 2.0f), own) : times(between(turn(own, v3(0, 1, 0)), dir, .6f), own);
    held = mixq(own, held, w);
    reach(b, arm, minus(goal, turn(held, palm)), w);
    set_world(b, hand, held);
}
static void foot_to(body_t* b, int side, const sp_hold_t* h) {
    float w = hold_weight(h);
    if (w <= 0) {
        return;
    }
    int foot = SP_FOOT_L + side;
    vec sole = v3(0, 0, -b->k->sole);
    quat own = b->world[foot], flat = mixq(own, times(between(turn(own, v3(0, 0, 1)), direction(h->dir, v3(0, 0, 1)), 1.6f), own), w);
    reach(b, SP_THIGH_L + side, minus(get(h->pos), turn(flat, sole)), w);
    set_world(b, foot, flat);
}
/* Out of the ground and out of walls, by as much as the deepest point is in. */
static void keep_out(body_t* b, const sp_input_t* in) {
    const sp_skeleton_t* k = b->k;
    for (int i = 0; i < in->solids && i < SP_PLANES; i++) {
        vec n = direction(in->solid[i].normal, v3(0, 0, 1)), at = get(in->solid[i].pos);
        for (int e = 0; e < 4; e++) {
            int side = e % 2, foot = e >= 2, end = (foot ? SP_FOOT_L : SP_HAND_L) + side;
            float sx = side ? 1.f : -1.f, r = foot ? 0 : .02f;
            const vec point[3] = { foot ? v3(0, -k->heel, -k->sole) : v3(0, 0, 0), foot ? v3(0, k->toe, -k->sole) : v3(sx * k->palm, 0, 0), foot ? v3(0, 0, -k->sole) : v3(sx * k->palm * 1.9f, 0, 0) };
            float in_by = 0;
            for (int m = 0; m < 3; m++) {
                in_by = fmaxf(in_by, r - dot(minus(plus(b->pos[end], turn(b->world[end], point[m])), at), n));
            }
            if (in_by > 0) {
                quat was = b->world[end];
                reach(b, (foot ? SP_THIGH_L : SP_UPPER_ARM_L) + side, plus(b->pos[end], scaled(n, fminf(in_by, 1.2f))), 1);
                set_world(b, end, was);
            }
        }
    }
}

/* A hand that cannot reach its line takes the body along. */
static vec drawn(const sp_params_t* pr, const body_t* b, const sp_input_t* in) {
    vec by = v3(0, 0, 0);
    float sum = 0;
    for (int s = 0; s < 2; s++) {
        float w = in->hand[s].kind == SP_HOLD_LINE ? hold_weight(&in->hand[s]) : 0;
        vec d = minus(get(in->hand[s].pos), b->pos[SP_UPPER_ARM_L + s]);
        float arm = length(get(b->k->offset[SP_FOREARM_L + s])) + length(get(b->k->offset[SP_HAND_L + s])) + b->k->palm * .8f, far = length(d) - arm * .97f;
        if (w > 0 && far > 0) {
            by = plus(by, scaled(d, w * far / length(d)));
        }
        sum += w;
    }
    return at_most(scaled(by, 1 / fmaxf(sum, 1)), fmaxf(finite0(pr->pull), 0));
}

static void fingers(const sp_input_t* in, const sp_pose_t* p, sp_state_t* s, sp_output_t* out, float dt) {
    for (int h = 0; h < 2; h++) {
        float w = hold_weight(&in->hand[h]), flat = in->hand[h].kind == SP_HOLD_FLAT, grip = part(p->grip[h] + ((flat ? 0 : 1) - p->grip[h]) * w);
        for (int f = 0; f < 5; f++) { /* the little finger closes first */
            float bend = part(grip * 1.1f + (f ? .035f * (float)(f - 1) * (1 - w) : 0));
            if (s->ready) {
                spring(&s->finger[h][f], &s->finger_v[h][f], bend, 16 + 2.5f * (float)f + 14 * w, .9f, dt);
            } else {
                s->finger[h][f] = bend;
            }
            bend = part(s->finger[h][f]);
            out->finger[h][f][0] = bend * (f ? 1.45f : .65f);
            out->finger[h][f][1] = (.1f + .9f * bend) * (f ? 1.65f : .95f);
        }
        float wide = part(1 - grip * 3);
        s->spread[h] += (wide - s->spread[h]) * (s->ready ? follow(14, dt) : 1);
        out->spread[h] = s->spread[h];
    }
}

static void step(const sp_params_t* pr, const sp_skeleton_t* k, const sp_input_t* in, float dt, sp_state_t* s, sp_output_t* out) {
    sp_pose_t p;
    float floor = blend_layers(in, &p);

    vec vel = at_most(get(in->velocity), 1000), acc = s->ready ? scaled(minus(vel, get(s->vel)), 1 / dt) : v3(0, 0, 0);
    acc = scaled(acc, 1 / (1 + length(acc) / 80)); /* a crash is not a hundred times a turn */
    put(s->acc, plus(get(s->acc), scaled(minus(acc, get(s->acc)), follow(14, dt))));
    put(s->vel, vel);
    s->clock = fmodf(s->clock + dt, 3600);

    body_t b;
    b.k = k;
    quat own = frame(in->forward, in->up), hips = unitq(times(own, getq(p.rot[SP_HIPS])));
    if (s->ready) {
        quat was = getq(s->hips);
        hips = pr->turn_rate > 0 ? limited(was, hips, pr->turn_rate * dt) : hips;
        s->spin += (length(turn_of(times(hips, inverse(was)))) / dt - s->spin) * follow(12, dt);
    }
    putq(s->hips, hips);
    b.world[SP_HIPS] = hips;
    b.local[SP_HIPS] = times(inverse(own), hips);
    b.pos[SP_HIPS] = plus(get(in->hips), turn(own, scaled(get(p.move), k->offset[SP_HIPS][2])));

    float felt = dot(get(s->acc), turn(own, v3(0, 0, 1))) / fmaxf(pr->gravity, 1) + turn(own, v3(0, 0, 1)).z - 1;
    s->load += (clampf(felt, -1, 3) - s->load) * (s->ready ? follow(12, dt) : 1);
    float hang = 0;
    for (int i = 0; i < 2; i++) {
        hang = in->hand[i].kind == SP_HOLD_LINE ? fmaxf(hang, hold_weight(&in->hand[i])) : hang;
    }
    const vec up = turn(own, v3(0, 0, 1));
    weight(pr, s, &b, &p, hang, dt);
    if (floor > 0) { /* exactly on the ground, also between two keys and with joints that lag behind */
        float high = k->offset[SP_HIPS][2];
        b.pos[SP_HIPS] = plus(b.pos[SP_HIPS], scaled(up, -(high + p.move[2] * high + lowest(&b, &p, up)) * floor));
    }
    for (int j = 1; j < SP_JOINTS; j++) {
        b.local[j] = getq(p.rot[j]);
    }
    place(&b, 1);
    look(in, s, &b, dt);

    b.pos[SP_HIPS] = plus(b.pos[SP_HIPS], drawn(pr, &b, in));
    place(&b, 1);
    for (int side = 0; side < 2; side++) {
        hand_to(&b, side, &in->hand[side]);
        foot_to(&b, side, &in->foot[side]);
    }
    keep_out(&b, in);
    if (s->ready && pr->joint_rate > 0) { /* whatever happened above: nothing snaps */
        for (int j = 1; j < SP_JOINTS; j++) {
            b.local[j] = limited(getq(s->shown[j]), b.local[j], pr->joint_rate * (j == SP_NECK || j == SP_HEAD ? .5f : 1) * dt);
        }
        place(&b, 1);
        keep_out(&b, in);
    }

    for (int j = 0; j < SP_JOINTS; j++) {
        putq(s->shown[j], b.local[j]);
        putq(out->rot[j], unitq(b.local[j]));
        putq(out->world[j], b.world[j]);
        put(out->pos[j], b.pos[j]);
    }
    for (int side = 0; side < 2; side++) {
        put(out->palm[side], plus(b.pos[SP_HAND_L + side], turn(b.world[SP_HAND_L + side], palm_of(k, side, in->hand[side].kind == SP_HOLD_FLAT))));
    }
    fingers(in, &p, s, out, dt);
    out->load = s->load;
}

void sp_step(const sp_params_t* params, const sp_skeleton_t* skeleton, const sp_input_t* in, float dt, sp_state_t* s, sp_output_t* out) {
    sp_params_t pr;
    sp_skeleton_t k;
    if (!s || !in || !out) {
        return;
    }
    int still = !(dt > 0) || !isfinite(dt);
    if (still && s->ready) {
        *out = s->last;
        return;
    }
    if (params) {
        pr = *params;
        pr.gravity = pr.gravity > 0 && isfinite(pr.gravity) ? pr.gravity : 9.81f;
    } else {
        sp_params_default(&pr);
    }
    if (!skeleton) {
        sp_skeleton_default(&k, 1.8f);
        skeleton = &k;
    }
    if (still) { /* nothing yet to repeat: the pose, without starting the clock */
        sp_state_t fresh;
        sp_state_init(&fresh);
        step(&pr, skeleton, in, 1 / 60.f, &fresh, out);
        return;
    }
    step(&pr, skeleton, in, fminf(dt, .25f), s, out);
    s->ready = 1;
    s->last = *out;
}
