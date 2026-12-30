/* Optional C11 traversal. World-space feet positions, Z up, metres and seconds.
 * The host validates and sweeps the two segments and supplies input edges.
 * Call once per simulation tick. Terminal events are emitted exactly once. */
#ifndef QM_TRAVERSAL_H
#define QM_TRAVERSAL_H
#include <math.h>
#include <string.h>

typedef enum {
    QT_IDLE, QT_CLIMB, QT_MANTLE, QT_FINISH, QT_CANCEL, QT_BOOST, QT_SUPERGLIDE
} qt_event_t;

typedef struct {
    float max_rise, climb_speed, pull_sec, window_sec;
    float boost_speed, glide_speed, launch_z;
    /* Optional timing from game data; off while mantle_rise is 0. The part of a wall above mantle_rise is
     * climbed first, slowing from climb_speed to climb_end_speed over climb_fade_rise. The rest is one mantle
     * whose length depends on eye height above the ledge; pull_sec is then set to half of it. */
    float mantle_rise, climb_end_speed, climb_fade_rise, eye_height;
    float mantle_eye[3]; /* below [0], below [1], below [2], otherwise high */
    float mantle_sec[4];
    /* Optional game timing (Titanfall 2, Apex); off while ledge_full_rise is 0. With mantle_rise it replaces the
     * mantle after the climb, otherwise the whole move. One move whose progress runs from 0 to 1 at a
     * steady rate: the first ledge_full_rise / (ledge_full_rise + ledge_depth) of it goes up, the rest forward.
     * Lower ledges start further in. Uses eye_height, mantle_eye and mantle_sec for the length. */
    float ledge_full_rise, ledge_depth;
    float ledge_start[4]; /* share of the way up that each class of mantle_sec is timed from */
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
    float climb_sec, climb_rise, pull_sec; /* set by qt_begin */
    float progress0, progress_rate, progress_up; /* ledge_full_rise only: start, per second, where the way up ends */
} qt_state_t;

static inline qt_params_t qt_defaults(void) {
    qt_params_t p;
    memset(&p, 0, sizeof(p));
    p.max_rise = 3.f;
    p.climb_speed = 4.f;
    p.pull_sec = .30f;
    p.window_sec = .15f;
    p.boost_speed = 10.f;
    p.glide_speed = 13.f;
    p.launch_z = 4.f;
    return p;
}

/* Height climbed after t seconds of the slowing climb, and the time needed to climb a height */
static inline float qt_climb_height(const qt_params_t *p, float t) {
    float k = (p->climb_speed - p->climb_end_speed) / p->climb_fade_rise;
    float fade = logf(p->climb_speed / p->climb_end_speed) / k;
    if (t >= fade) return p->climb_fade_rise + (t - fade) * p->climb_end_speed;
    return p->climb_speed / k * (1.f - expf(-k * t));
}
static inline float qt_climb_time(const qt_params_t *p, float h) {
    float k = (p->climb_speed - p->climb_end_speed) / p->climb_fade_rise;
    if (h >= p->climb_fade_rise)
        return logf(p->climb_speed / p->climb_end_speed) / k + (h - p->climb_fade_rise) / p->climb_end_speed;
    return logf(p->climb_speed / (p->climb_speed - k * h)) / k;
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
    s->climb_sec = s->climb_rise = 0;
    s->pull_sec = p->pull_sec;
    if (p->mantle_rise > 0 && p->climb_end_speed > 0 && p->climb_end_speed < p->climb_speed && p->climb_fade_rise > 0) {
        s->climb_rise = fmaxf(0.f, rise - p->mantle_rise);
        s->climb_sec = s->climb_rise > 0 ? qt_climb_time(p, s->climb_rise) : 0.f;
        float eye = p->eye_height - (rise - s->climb_rise);
        int band = eye < p->mantle_eye[0] ? 0 : eye < p->mantle_eye[1] ? 1 : eye < p->mantle_eye[2] ? 2 : 3;
        s->pull_sec = .5f * p->mantle_sec[band];
        s->lift_sec = (double)s->climb_sec + s->pull_sec;
    }
    s->progress0 = s->progress_rate = s->progress_up = 0;
    if (p->ledge_full_rise > 0) {
        rise -= s->climb_rise;
        float eye = p->eye_height - rise;
        int band = eye < p->mantle_eye[0] ? 0 : eye < p->mantle_eye[1] ? 1 : eye < p->mantle_eye[2] ? 2 : 3;
        s->progress_up = p->ledge_full_rise / (p->ledge_full_rise + p->ledge_depth);
        s->progress0 = s->progress_up * fmaxf(0.f, 1.f - rise / p->ledge_full_rise);
        s->progress_rate = (1.f - s->progress_up * p->ledge_start[band]) / p->mantle_sec[band];
        s->lift_sec = (double)s->climb_sec + (s->progress_up - s->progress0) / s->progress_rate;
        s->pull_sec = (1.f - s->progress_up) / s->progress_rate;
    }
    for (int i = 0; i < 3; ++i) {
        s->pos[i] = path.start[i];
        s->vel[i] = 0;
    }
    return 1;
}

/* Progress of an active mantle with ledge_full_rise timing, 0..1 */
static inline float qt_progress(const qt_state_t *s) {
    return fminf(1.f, s->progress0 + fmaxf(0.f, (float)(s->elapsed - s->climb_sec)) * s->progress_rate);
}

static inline qt_event_t qt_step(qt_state_t *s, const qt_params_t *p, qt_input_t in) {
    if (!s->active || !isfinite(in.dt) || in.dt <= 0) return QT_IDLE;
    if (in.cancel) {
        s->active = s->armed = 0;
        return QT_CANCEL;
    }
    const int timed = p->mantle_rise > 0;
    const float pull_sec = timed || p->ledge_full_rise > 0 ? s->pull_sec : p->pull_sec;
    double end = s->lift_sec + pull_sec;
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
    double t = pull ? (s->elapsed - s->lift_sec) / pull_sec : s->elapsed / s->lift_sec;
    if (timed && !pull) {
        /* climb, then the lifting half of the mantle, as a share of the whole rise */
        float rise = s->path.lip[2] - s->path.start[2], since = (float)s->elapsed - s->climb_sec;
        float h = since < 0 ? fminf(qt_climb_height(p, (float)s->elapsed), s->climb_rise)
                            : s->climb_rise + (rise - s->climb_rise) * since / (float)(s->lift_sec - s->climb_sec);
        t = h / rise;
    }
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
