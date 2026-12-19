/* Optional C11 traversal. World-space feet positions, Z up, metres and seconds.
 * The host validates and sweeps the two segments and supplies input edges.
 * Call once per simulation tick. Terminal events are emitted exactly once. */
#ifndef QM_TRAVERSAL_H
#define QM_TRAVERSAL_H
#include <math.h>

typedef enum {
    QT_IDLE, QT_CLIMB, QT_MANTLE, QT_FINISH, QT_CANCEL, QT_BOOST, QT_SUPERGLIDE
} qt_event_t;

typedef struct {
    float max_rise, climb_speed, pull_sec, window_sec;
    float boost_speed, glide_speed, launch_z;
} qt_params_t;

typedef struct {
    float start[3], lip[3], top[3]; /* vertical lift then level pull */
} qt_path_t;

typedef struct {
    float dt, wish_x, wish_y; /* world horizontal direction, zero follows path */
    int cancel, sprint, jump_pressed, crouch_pressed, boost_pressed;
} qt_input_t;

typedef struct {
    qt_path_t path;
    float pos[3], vel[3];
    double elapsed, lift_sec;
    int active, armed;
} qt_state_t;

static inline qt_params_t qt_defaults(void) {
    qt_params_t p = {3.f, 4.f, .30f, .15f, 10.f, 13.f, 4.f};
    return p;
}

/* Start from a zeroed or inactive state. Pass finite, metre-scale paths. */
static inline int qt_begin(qt_state_t *s, const qt_params_t *p, qt_path_t path) {
    float rise = path.lip[2] - path.start[2];
    if (s->active || !(rise > 0 && rise <= p->max_rise) ||
        !(p->climb_speed > 0 && p->pull_sec > 0) ||
        path.lip[2] != path.top[2] ||
        !(hypotf(path.top[0]-path.lip[0], path.top[1]-path.lip[1]) > 1e-5f))
        return 0;
    s->path = path;
    s->active = 1;
    s->armed = 0;
    s->elapsed = 0;
    s->lift_sec = rise / p->climb_speed;
    for (int i = 0; i < 3; ++i) {
        s->pos[i] = path.start[i];
        s->vel[i] = 0;
    }
    return 1;
}

static inline qt_event_t qt_step(qt_state_t *s, const qt_params_t *p, qt_input_t in) {
    if (!s->active || !isfinite(in.dt) || in.dt <= 0) return QT_IDLE;
    if (in.cancel) {
        s->active = s->armed = 0;
        return QT_CANCEL;
    }
    double end = s->lift_sec + p->pull_sec;
    double left = end - s->elapsed;
    int eligible = s->elapsed + 1e-7 >= s->lift_sec && left <= p->window_sec + 1e-7;
    int glide = s->armed && in.crouch_pressed;
    int boost = eligible && in.boost_pressed;
    s->armed = eligible && in.sprint && in.jump_pressed && !in.crouch_pressed;
    if (glide || boost) {
        float x = in.wish_x, y = in.wish_y;
        if (hypotf(x, y) < 1e-5f) {
            x = s->path.top[0] - s->path.lip[0];
            y = s->path.top[1] - s->path.lip[1];
        }
        float scale = (glide ? p->glide_speed : p->boost_speed) / hypotf(x, y);
        s->vel[0] = x * scale;
        s->vel[1] = y * scale;
        s->vel[2] = p->launch_z;
        s->active = s->armed = 0;
        return glide ? QT_SUPERGLIDE : QT_BOOST;
    }
    s->elapsed += in.dt;
    int pull = s->elapsed >= s->lift_sec;
    const float *a = pull ? s->path.lip : s->path.start;
    const float *b = pull ? s->path.top : s->path.lip;
    double t = pull ? (s->elapsed - s->lift_sec) / p->pull_sec : s->elapsed / s->lift_sec;
    if (s->elapsed + 1e-7 >= end) s->active = 0;
    for (int i = 0; i < 3; ++i) {
        float next = s->active ? a[i] + (b[i] - a[i]) * (float)t : s->path.top[i];
        s->vel[i] = (next - s->pos[i]) / in.dt;
        s->pos[i] = next;
    }
    if (!s->active) {
        s->armed = 0;
        return QT_FINISH;
    }
    return pull ? QT_MANTLE : QT_CLIMB;
}
#endif
