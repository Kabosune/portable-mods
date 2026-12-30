#include "thrown.h"

#include <math.h>
#include <string.h>

#define TIME_EPS     1e-6f
#define MAX_CONTACTS 24            /* in one step: more than that is a corner it cannot leave */
#define LEVEL        0.97f         /* ground flat enough to stop on */

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len3(const float v[3]) { return sqrtf(dot3(v, v)); }

static float rnd01(prj_thrown *t) {
    uint32_t x = t->rng ? t->rng : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    t->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void up_of(const prj_desc *d, float up[3]) {
    const float g = len3(d->accel);
    for (int i = 0; i < 3; ++i) up[i] = g > 0.0f ? -d->accel[i] / g : (i == 2 ? 1.0f : 0.0f);
}

int prj_throw(const prj_desc *d, const float origin[3], const float dir[3], const float owner_vel[3], float fuse_sec, uint32_t seed, prj_thrown *t) {
    memset(t, 0, sizeof(*t));
    t->fuse_sec = isfinite(fuse_sec) ? fuse_sec : -1.0f;
    t->stick_fuse_sec = t->first_contact_sec = -1.0f;
    t->rng = seed * 2654435761u ^ 0x5BD1E995u;
    if (!prj_launch(d, origin, dir, owner_vel, &t->st)) return 0;
    t->mode = PRJ_FLYING;
    return 1;
}

void prj_let_go(prj_thrown *t) {
    if (t->mode != PRJ_STUCK && t->mode != PRJ_RESTING && t->mode != PRJ_ROLLING) return;
    if (t->mode != PRJ_ROLLING) memset(t->st.vel, 0, sizeof(t->st.vel));
    t->mode = PRJ_FLYING;
    t->st.flying = 1;
}

/* One sweep for prj_step(), which only wants to know how far */
typedef struct seen { prj_touch_fn touch; void *user; prj_touch hit; } seen;
static int sweep_touch(void *user, const prj_sweep *s, float *at) {
    seen *n = (seen *)user;
    if (!n->touch || !n->touch(n->user, s, &n->hit)) return 0;
    *at = n->hit.at;
    return 1;
}

static void set_vel(prj_thrown *t, const float v[3]) { memcpy(t->st.vel, v, sizeof(t->st.vel)); }

/* Slides along the surface from now on: no speed into it or away from it */
static void lay_down(prj_thrown *t, const float n[3]) {
    const float into = dot3(t->st.vel, n);
    for (int i = 0; i < 3; ++i) t->st.vel[i] -= n[i] * into;
    memcpy(t->normal, n, sizeof(t->normal));
    t->mode = PRJ_ROLLING;
}

static void bounce(const prj_desc *d, const prj_bounce *b, prj_thrown *t, const float n[3]) {
    float up[3], v[3], along[3];
    up_of(d, up);
    memcpy(v, t->st.vel, sizeof(v));
    const float speed = len3(v), into = fmaxf(0.0f, -dot3(v, n));
    t->hit_speed = into;
    t->contacts++;
    if (speed <= 0.0f) {
        if (dot3(n, up) > 0.0f) lay_down(t, n);
        return;
    }
    const int rolls = dot3(n, up) > 0.0f && (speed < b->roll_speed || into < 0.1f * speed);
    const float keep = rolls ? powf(b->roll_per_sec, PRJ_MAX_PIECE) : b->shallow + (b->sharp - b->shallow) * into / speed;
    const float away = into * keep * b->along_normal;
    for (int i = 0; i < 3; ++i) {
        along[i] = (v[i] + n[i] * into) * keep;
        v[i] = along[i] + n[i] * away;
    }
    if (!rolls && t->contacts >= 3) {
        /* Sideways: any direction across the path */
        const float now = len3(v);
        float r[3] = {2.0f * rnd01(t) - 1.0f, 2.0f * rnd01(t) - 1.0f, 2.0f * rnd01(t) - 1.0f};
        const float amount = rnd01(t) * b->randomness * now, high = powf(rnd01(t), 6.0f) * b->extra_up * now;
        if (now > 0.0f) {
            const float ahead = dot3(r, v) / (now * now);
            for (int i = 0; i < 3; ++i) r[i] -= v[i] * ahead;
        }
        const float side = len3(r);
        for (int i = 0; i < 3; ++i) v[i] += (side > 1e-3f ? r[i] / side * amount : 0.0f) + up[i] * high;
        const float back = dot3(v, n);
        if (back < 0.0f) for (int i = 0; i < 3; ++i) v[i] -= n[i] * back;
    }
    set_vel(t, v);
    /* Hops lower than a frame of falling are rolling */
    if (rolls && away < len3(d->accel) * PRJ_MAX_PIECE) lay_down(t, n);
}

static void lift_off(prj_thrown *t, const prj_bounce *b, const float n[3]) {
    for (int i = 0; i < 3; ++i) t->st.pos[i] += n[i] * b->skin;
}

/* Contact with a surface. Returns the events; the mode says how it goes on */
static int meet(const prj_desc *d, const prj_bounce *b, prj_thrown *t, const prj_touch *hit) {
    t->last = *hit;
    t->st.flying = 1;
    if (t->first_contact_sec < 0.0f) t->first_contact_sec = t->st.age_sec;
    if (hit->action == PRJ_BURSTS) {
        t->hit_speed = fmaxf(0.0f, -dot3(t->st.vel, hit->normal));
        t->mode = PRJ_GONE;
        return PRJ_TEV_BURST;
    }
    if (hit->action == PRJ_STICKS) {
        t->hit_speed = fmaxf(0.0f, -dot3(t->st.vel, hit->normal));
        t->contacts++;
        t->mode = PRJ_STUCK;
        memcpy(t->normal, hit->normal, sizeof(t->normal));
        memset(t->st.vel, 0, sizeof(t->st.vel));
        if (t->stick_fuse_sec >= 0.0f) t->fuse_sec = t->stick_fuse_sec;
        return PRJ_TEV_STUCK;
    }
    t->mode = PRJ_FLYING;
    lift_off(t, b, hit->normal);
    bounce(d, b, t, hit->normal);
    return PRJ_TEV_BOUNCE;
}

static void sweep_piece(prj_sweep *s, const prj_desc *d, const prj_thrown *t, const float move[3]) {
    memset(s, 0, sizeof(*s));
    s->length = len3(move);
    for (int i = 0; i < 3; ++i) {
        s->from[i] = t->st.pos[i];
        s->to[i] = t->st.pos[i] + move[i];
        s->dir[i] = s->length > 0.0f ? move[i] / s->length : 0.0f;
    }
    s->radius = 0.5f * prj_size(d, t->st.age_sec);
    s->age_sec = t->st.age_sec;
    s->travelled = t->st.travelled;
}

/* One short piece along the ground */
static int roll(const prj_desc *d, const prj_bounce *b, prj_thrown *t, float h, prj_touch_fn touch, void *user) {
    float up[3], pull[3], move[3];
    up_of(d, up);
    const float level = dot3(t->normal, up), press = dot3(d->accel, t->normal);
    if (len3(t->st.vel) < b->rest_speed && level > LEVEL) {
        memset(t->st.vel, 0, sizeof(t->st.vel));
        t->mode = PRJ_RESTING;
        t->st.age_sec += h;
        return PRJ_TEV_REST;
    }
    const float keep = powf(b->roll_per_sec, h);
    for (int i = 0; i < 3; ++i) {
        pull[i] = d->accel[i] - t->normal[i] * press;
        move[i] = h * (t->st.vel[i] + 0.5f * h * pull[i]);
    }
    prj_sweep s;
    prj_touch hit;
    sweep_piece(&s, d, t, move);
    if (s.length > 0.0f && touch && touch(user, &s, &hit)) {
        const float at = isfinite(hit.at) ? fminf(fmaxf(hit.at, 0.0f), s.length) : 0.0f;
        for (int i = 0; i < 3; ++i) t->st.pos[i] = s.from[i] + s.dir[i] * at;
        t->st.travelled += at;
        t->st.age_sec += h;
        return meet(d, b, t, &hit);
    }
    for (int i = 0; i < 3; ++i) {
        t->st.pos[i] = s.to[i];
        t->st.vel[i] = (t->st.vel[i] + pull[i] * h) * keep;
    }
    t->st.travelled += s.length;
    t->st.age_sec += h;

    /* Is there still ground, and which way does it face now? */
    float down[3];
    const float reach = 4.0f * b->skin + 0.1f * s.length;
    for (int i = 0; i < 3; ++i) down[i] = -t->normal[i] * reach;
    sweep_piece(&s, d, t, down);
    if (!touch || !touch(user, &s, &hit) || dot3(hit.normal, up) <= 0.0f) {
        t->mode = PRJ_FLYING;
        return 0;
    }
    for (int i = 0; i < 3; ++i) t->st.pos[i] = s.from[i] + s.dir[i] * fmaxf(0.0f, hit.at) + hit.normal[i] * b->skin;
    if (dot3(hit.normal, t->normal) < 0.9999f) lay_down(t, hit.normal);
    return 0;
}

int prj_thrown_step(const prj_desc *d, const prj_bounce *b, prj_thrown *t, float dt_sec, const prj_magnet *magnet, prj_touch_fn touch, void *user) {
    if (t->mode == PRJ_GONE || !isfinite(dt_sec) || dt_sec <= 0.0f) return 0;
    int events = 0, contacts = 0;
    float left = fminf(dt_sec, PRJ_MAX_DT);
    seen look;
    memset(&look, 0, sizeof(look));
    look.touch = touch;
    look.user = user;
    while (left > TIME_EPS && t->mode != PRJ_GONE) {
        const int moves = t->mode == PRJ_FLYING || t->mode == PRJ_ROLLING;
        float h = moves ? fminf(left, PRJ_MAX_PIECE) : left;
        if (t->fuse_sec >= 0.0f) h = fminf(h, t->fuse_sec);
        float used = h;
        int fresh = 0; /* a fuse set by sticking starts now, not at the start of this piece */
        if (h > 0.0f) {
            if (t->mode == PRJ_FLYING) {
                prj_desc now = *d;
                now.life_sec = 0.0f;
                if (magnet && magnet->accel > 0.0f) {
                    float to[3];
                    for (int i = 0; i < 3; ++i) to[i] = magnet->at[i] - t->st.pos[i];
                    const float far = len3(to);
                    if (far > 1e-6f && far < magnet->range)
                        for (int i = 0; i < 3; ++i) now.accel[i] += to[i] / far * magnet->accel;
                }
                const float age = t->st.age_sec;
                t->st.flying = 1;
                if (prj_step(&now, &t->st, h, sweep_touch, &look) & PRJ_EV_HIT) {
                    used = fminf(h, fmaxf(0.0f, t->st.age_sec - age));
                    const int met = meet(d, b, t, &look.hit);
                    fresh = (met & PRJ_TEV_STUCK) && t->stick_fuse_sec >= 0.0f;
                    events |= met;
                    if (++contacts > MAX_CONTACTS && t->mode == PRJ_FLYING) {
                        memset(t->st.vel, 0, sizeof(t->st.vel));
                        t->mode = PRJ_RESTING;
                        events |= PRJ_TEV_REST;
                    }
                }
            } else if (t->mode == PRJ_ROLLING) {
                events |= roll(d, b, t, h, touch, user);
            } else {
                t->st.age_sec += h;
            }
        }
        left -= used;
        if (t->mode == PRJ_GONE || t->fuse_sec < 0.0f) continue;
        if (!fresh) t->fuse_sec = fmaxf(0.0f, t->fuse_sec - used);
        if (t->fuse_sec <= TIME_EPS) {
            t->mode = PRJ_GONE;
            events |= PRJ_TEV_FUSE;
        }
    }
    if (t->mode == PRJ_GONE) t->st.flying = 0;
    return events;
}

void prj_lift(const float dir[3], const float up[3], float lift_deg, float out[3]) {
    const float s = fmaxf(-1.0f, fminf(1.0f, dot3(dir, up))), pitch = asinf(s); /* + up */
    const float lift = lift_deg * 3.14159265f / 180.0f * fminf(1.0f, fmaxf(0.0f, 1.0f - pitch / 1.57079633f));
    float level[3];
    for (int i = 0; i < 3; ++i) level[i] = dir[i] - up[i] * s;
    const float n = len3(level), to = pitch + lift;
    if (n < 1e-6f) {
        memcpy(out, dir, 3 * sizeof(float));
        return;
    }
    for (int i = 0; i < 3; ++i) out[i] = level[i] / n * cosf(to) + up[i] * sinf(to);
}

void prj_forward_speed(const float vel[3], const float dir[3], const float up[3], float out[3]) {
    float level[3];
    const float s = dot3(dir, up);
    for (int i = 0; i < 3; ++i) level[i] = dir[i] - up[i] * s;
    const float n = len3(level), v = n > 1e-6f ? fmaxf(0.0f, dot3(vel, level) / n) : 0.0f;
    for (int i = 0; i < 3; ++i) out[i] = isfinite(v) ? dir[i] * v : 0.0f;
}
