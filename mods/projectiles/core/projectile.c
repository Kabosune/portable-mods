#include "projectile.h"

#include <math.h>
#include <string.h>

#define TIME_EPS 1e-6f
#define HOMING_PIECE (1.0f / 240.0f) /* short enough that the curve is the same at any frame rate */

static float length3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

static int grows(const prj_desc *d) { return d->grow_sec[0] > 0.0f && d->grow_sec[1] > 0.0f && d->grow_sec[2] > 0.0f; }

float prj_size(const prj_desc *d, float age) {
    if (!grows(d) || age < d->grow_sec[0]) return d->size[0];
    if (age < d->grow_sec[1]) return d->size[1];
    if (age < d->grow_sec[2]) return d->size[2] + (d->size[3] - d->size[2]) * (age - d->grow_sec[1]) / (d->grow_sec[2] - d->grow_sec[1]);
    return d->size[3];
}

int prj_launch(const prj_desc *d, const float origin[3], const float dir[3], const float owner_vel[3], prj_state *st) {
    memset(st, 0, sizeof(*st));
    if (!finite3(origin) || !finite3(dir) || !isfinite(d->speed) || !finite3(d->accel)) return 0;
    const float n = length3(dir);
    if (!(n > 0.0f) || !isfinite(n)) return 0;
    const int owner = owner_vel && finite3(owner_vel) && isfinite(d->inherit);
    for (int i = 0; i < 3; ++i) {
        st->pos[i] = origin[i];
        st->vel[i] = dir[i] / n * d->speed + (owner ? owner_vel[i] * d->inherit : 0.0f);
    }
    const float v = length3(st->vel);
    if (d->max_speed > 0.0f && v > d->max_speed)
        for (int i = 0; i < 3; ++i) st->vel[i] *= d->max_speed / v;
    st->flying = 1;
    return 1;
}

int prj_step(const prj_desc *d, prj_state *st, float dt_sec, prj_sweep_fn sweep, void *user) {
    if (!st->flying || !isfinite(dt_sec) || dt_sec <= 0.0f) return 0;
    float left = fminf(dt_sec, PRJ_MAX_DT);
    while (left > TIME_EPS) {
        /* A piece ends where the size changes, so each one has the size of its own time */
        float h = fminf(left, PRJ_MAX_PIECE);
        if (grows(d))
            for (int i = 0; i < 3; ++i)
                if (st->age_sec < d->grow_sec[i] - TIME_EPS) h = fminf(h, d->grow_sec[i] - st->age_sec);
        if (d->life_sec > 0.0f) h = fminf(h, fmaxf(0.0f, d->life_sec - st->age_sec));

        if (h > 0.0f) {
            prj_sweep s;
            float move[3];
            memset(&s, 0, sizeof(s));
            for (int i = 0; i < 3; ++i) {
                move[i] = h * (st->vel[i] + 0.5f * h * d->accel[i]);
                s.from[i] = st->pos[i];
                s.to[i] = st->pos[i] + move[i];
            }
            s.length = length3(move);
            s.radius = 0.5f * prj_size(d, st->age_sec + TIME_EPS);
            s.age_sec = st->age_sec;
            s.travelled = st->travelled;
            float at = s.length;
            int hit = 0;
            if (s.length > 0.0f) {
                for (int i = 0; i < 3; ++i) s.dir[i] = move[i] / s.length;
                hit = sweep && sweep(user, &s, &at);
                at = isfinite(at) ? fminf(fmaxf(at, 0.0f), s.length) : 0.0f;
            }
            const float part = s.length > 0.0f && hit ? at / s.length : 1.0f;
            for (int i = 0; i < 3; ++i) {
                st->pos[i] = hit ? s.from[i] + s.dir[i] * at : s.to[i];
                st->vel[i] += d->accel[i] * h * part;
            }
            st->age_sec += h * part;
            st->travelled += hit ? at : s.length;
            if (hit) {
                st->flying = 0;
                return PRJ_EV_HIT;
            }
        }
        if (d->life_sec > 0.0f && st->age_sec >= d->life_sec - TIME_EPS) {
            st->flying = 0;
            return PRJ_EV_EXPIRED;
        }
        left -= h;
    }
    return 0;
}

int prj_step_homing(const prj_desc *d, const prj_homing *h, prj_state *st, const float target[3], float dt_sec, prj_sweep_fn sweep, void *user) {
    if (!st->flying || !isfinite(dt_sec) || dt_sec <= 0.0f) return 0;
    int events = 0;
    for (float left = fminf(dt_sec, PRJ_MAX_DT); left > TIME_EPS && st->flying; left -= HOMING_PIECE) {
        const float dt = fminf(left, HOMING_PIECE), speed = length3(st->vel);
        float to[3], v[3];
        for (int i = 0; i < 3; ++i) to[i] = target ? target[i] - st->pos[i] : 0.0f;
        const float far = length3(to);
        for (int i = 0; i < 3; ++i) v[i] = st->vel[i] + (target && far > 1e-6f ? to[i] / far * h->turn * 60.0f * dt : 0.0f);
        const float n = length3(v), now = speed < h->top_speed ? fminf(h->top_speed, speed + h->speedup * dt) : speed;
        if (isfinite(n) && n > 1e-6f) for (int i = 0; i < 3; ++i) st->vel[i] = v[i] / n * now;
        events |= prj_step(d, st, dt, sweep, user);
    }
    return events;
}
