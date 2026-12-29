#include "smart_lock.h"

#include <math.h>
#include <string.h>

#define DEG (3.14159265358979f / 180.0f)
#define MAX_DT 0.25f
#define EPS 1e-5f

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len3(const float a[3]) { return sqrtf(dot3(a, a)); }
static int finite3(const float a[3]) { return isfinite(a[0]) && isfinite(a[1]) && isfinite(a[2]); }

void sl_cfg_smart_pistol(sl_cfg *cfg, float unit) {
    *cfg = (sl_cfg){
        .range = 1250.0f * unit, .keep_range = 50.0f * unit, .angle_deg = 35.0f, .start_share = 0.85f,
        .near_sec = 0.25f, .far_sec = 0.45f, .weak_near_sec = 0.1f, .weak_far_sec = 0.2f,
        .new_target_sec = 0.1f, .hold_sec = 0.15f, .max_charging = 5, .max_burst = 12,
        .damage = 40.0f, .weak_damage_scale = 2.0f,
    };
}

float sl_keep_angle_deg(const sl_cfg *cfg) {
    return cfg->angle_deg * tanf(0.5f * cfg->angle_deg * DEG) / tanf(cfg->angle_deg * DEG);
}

float sl_start_angle_deg(const sl_cfg *cfg) { return cfg->start_share * sl_keep_angle_deg(cfg); }

int sl_locks_needed(const sl_cfg *cfg, float max_health, int weak) {
    const float hit = cfg->damage * (weak ? cfg->weak_damage_scale : 1.0f);
    if (!(hit > 0.0f) || !isfinite(max_health)) return 1;
    return (int)clampf(ceilf(max_health / hit - 1e-4f), 1.0f, (float)SL_MAX_BURST);
}

float sl_lock_sec(const sl_cfg *cfg, float distance, int weak) {
    const float t = clampf(distance / cfg->range, 0.0f, 1.0f);
    const float a = weak ? cfg->weak_near_sec : cfg->near_sec, b = weak ? cfg->weak_far_sec : cfg->far_sec;
    return a + (b - a) * t;
}

/* Time for all locks to drain. Runs the other way with distance: far targets are lost sooner. */
static float drain_sec(const sl_cfg *cfg, float distance, int weak) {
    return sl_lock_sec(cfg, cfg->range - clampf(distance, 0.0f, cfg->range), weak);
}

void sl_clear(sl_state *st) {
    const float wait = st->wait_sec; /* the time since the last new target still counts */
    memset(st, 0, sizeof(*st));
    st->wait_sec = wait;
}

/* What the target looks like from here. Returns 0 when it is behind the player. */
static int look_at(const sl_view *v, const sl_target *t, float *edge_deg, float *point_deg, float *edge_dist, float *dist) {
    float to[3], lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, gap[3];
    for (int i = 0; i < 3; ++i) {
        to[i] = t->box_center[i] - v->eye[i];
        gap[i] = fmaxf(0.0f, fabsf(to[i]) - t->box_half[i]);
    }
    *dist = len3(to);
    *edge_dist = len3(gap);
    if (dot3(to, v->forward) <= 0.0f) return 0;
    for (int c = 0; c < 8; ++c) {
        float p[3];
        for (int i = 0; i < 3; ++i) p[i] = to[i] + ((c >> i) & 1 ? t->box_half[i] : -t->box_half[i]);
        const float x = dot3(p, v->right), y = fmaxf(EPS, dot3(p, v->forward)), z = dot3(p, v->up);
        const float a[2] = {atan2f(x, y) / DEG, atan2f(z, hypotf(x, y)) / DEG};
        for (int i = 0; i < 2; ++i) {
            lo[i] = fminf(lo[i], a[i]);
            hi[i] = fmaxf(hi[i], a[i]);
        }
    }
    *edge_deg = hypotf(clampf(0.0f, lo[0], hi[0]), clampf(0.0f, lo[1], hi[1]));
    for (int i = 0; i < 3; ++i) to[i] = t->lock_point[i] - v->eye[i];
    *point_deg = acosf(clampf(dot3(to, v->forward) / fmaxf(EPS, len3(to)), -1.0f, 1.0f)) / DEG;
    return 1;
}

static int is_full(const sl_lock *l) { return l->progress >= (float)l->need - EPS; }

/* Finished ones first, then the nearest to the crosshair, then the nearest */
static int before(const sl_lock *a, const sl_lock *b) {
    if (is_full(a) != is_full(b)) return is_full(a);
    if (a->angle_deg != b->angle_deg) return a->angle_deg < b->angle_deg;
    if (a->distance != b->distance) return a->distance < b->distance;
    return a->id < b->id;
}

/* Keeps the list in order; the worst falls off the end */
static void insert(sl_state *st, const sl_lock *l) {
    int i = st->count;
    while (i > 0 && before(l, &st->lock[i - 1])) --i;
    if (i >= SL_MAX_TRACKED) return;
    const int last = st->count < SL_MAX_TRACKED ? st->count++ : SL_MAX_TRACKED - 1;
    for (int k = last; k > i; --k) st->lock[k] = st->lock[k - 1];
    st->lock[i] = *l;
}

int sl_step(const sl_cfg *cfg, sl_state *st, const sl_input *in, const sl_target *targets, int count) {
    if (!isfinite(in->dt_sec) || in->dt_sec <= 0.0f) return 0;
    const float dt = fminf(in->dt_sec, MAX_DT);
    const float wait = st->wait_sec; /* measured from the start of this frame */
    st->wait_sec = fmaxf(0.0f, wait - dt);
    if (!in->searching || !finite3(in->view.eye) || !finite3(in->view.forward)) {
        st->count = 0;
        return 0;
    }

    const float keep = sl_keep_angle_deg(cfg), start = sl_start_angle_deg(cfg);
    sl_state old = *st;
    sl_lock fresh[SL_MAX_TRACKED];
    int fresh_count = 0, charging = 0, events = 0;
    st->count = 0;

    for (int n = 0; n < count; ++n) {
        const sl_target *t = &targets[n];
        if (!finite3(t->box_center) || !finite3(t->box_half) || !finite3(t->lock_point)) continue;
        const sl_lock *had = NULL;
        for (int i = 0; i < old.count; ++i) if (old.lock[i].id == t->id) had = &old.lock[i];
        sl_lock l = had ? *had : (sl_lock){.id = t->id};
        float point_deg, edge_dist;
        if (!look_at(&in->view, t, &l.angle_deg, &point_deg, &edge_dist, &l.distance)) continue; /* behind: gone at once */
        l.need = sl_locks_needed(cfg, t->max_health, t->weak);
        const int held = had && had->seen;
        l.seen = t->visible && point_deg <= cfg->angle_deg && l.angle_deg <= (had ? keep : start) &&
                 edge_dist <= cfg->range + (held ? cfg->keep_range : 0.0f);
        if (!had) {
            if (!l.seen) continue;
            /* The best few of the new ones wait for their turn below */
            int i = fresh_count < SL_MAX_TRACKED ? fresh_count++ : SL_MAX_TRACKED;
            while (i > 0 && before(&l, &fresh[i - 1])) {
                if (i < SL_MAX_TRACKED) fresh[i] = fresh[i - 1];
                --i;
            }
            if (i < SL_MAX_TRACKED) fresh[i] = l;
            continue;
        }
        const float was = l.progress;
        if (l.seen) {
            l.unseen_sec = 0.0f;
            const float sec = sl_lock_sec(cfg, l.distance, t->weak);
            l.progress = sec > 0.0f ? fminf((float)l.need, was + dt / sec) : (float)l.need;
        } else {
            const float before_sec = l.unseen_sec;
            l.unseen_sec += dt;
            const float drain = fmaxf(0.0f, l.unseen_sec - cfg->hold_sec) - fmaxf(0.0f, before_sec - cfg->hold_sec);
            if (!(in->trigger_waiting && is_full(&l))) {
                const float sec = drain_sec(cfg, l.distance, t->weak);
                l.progress = sec > 0.0f ? was - (float)l.need * drain / sec : 0.0f;
            }
            if (l.progress <= 0.0f) continue;
        }
        if (floorf(l.progress + EPS) > floorf(was + EPS)) events |= is_full(&l) ? SL_EV_LOCK | SL_EV_FULL : SL_EV_LOCK;
        charging += !is_full(&l);
        insert(st, &l);
    }

    /* New targets start one after another, each at its exact moment inside the frame */
    float at = wait;
    for (int i = 0; i < fresh_count && charging < cfg->max_charging && at < dt; ++i) {
        const sl_target *t = NULL;
        for (int n = 0; n < count; ++n) if (targets[n].id == fresh[i].id) t = &targets[n];
        const float sec = sl_lock_sec(cfg, fresh[i].distance, t->weak);
        fresh[i].progress = sec > 0.0f ? fminf((float)fresh[i].need, (dt - at) / sec) : (float)fresh[i].need;
        if (floorf(fresh[i].progress + EPS) >= 1.0f) events |= is_full(&fresh[i]) ? SL_EV_LOCK | SL_EV_FULL : SL_EV_LOCK;
        insert(st, &fresh[i]);
        charging++;
        at += cfg->new_target_sec;
        st->wait_sec = fmaxf(0.0f, at - dt);
    }
    return events;
}

/* Finished locks in list order: A A A B B */
static int hand_out(const sl_cfg *cfg, const sl_state *st, int ids[SL_MAX_BURST]) {
    const int most = cfg->max_burst < SL_MAX_BURST ? cfg->max_burst : SL_MAX_BURST;
    int n = 0, used = 0;
    for (int i = 0; i < st->count && used < cfg->max_charging; ++i) {
        const int locks = (int)floorf(st->lock[i].progress + EPS);
        used += locks > 0;
        for (int k = 0; k < locks && n < most; ++k) ids[n++] = st->lock[i].id;
    }
    return n;
}

int sl_shots(const sl_cfg *cfg, const sl_state *st) {
    int ids[SL_MAX_BURST];
    return hand_out(cfg, st, ids);
}

int sl_begin_burst(const sl_cfg *cfg, sl_state *st) { return st->burst_count = hand_out(cfg, st, st->burst); }

int sl_burst_target(const sl_state *st, int index) { return index >= 0 && index < st->burst_count ? st->burst[index] : -1; }
