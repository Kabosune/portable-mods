#include "aim_assist.h"

#include <math.h>
#include <string.h>

#define DEG       (3.14159265358979f / 180.0f)
#define PIECE_SEC (1.0f / 240.0f)
#define STICK_USED 0.05f /* pushed this far, the look stick counts as the device in use */
/* Pointers. Our choice, tuned with simulated swipes */
/* Touch: a thumb needs help, but above 0.8 the follow would do more than half of the tracking. A trackpad is a thumb too.
 * Mouse and gyro are precise already. */
static const float kUsual[ASST_DEVICE_COUNT] = {1.0f, 0.8f, 0.5f, 0.8f, 0.5f};
#define SPEED_SEC   0.025f /* smooths a pointer's speed: mice and screens report less often than frames are drawn */
#define MOVING_DEG  2.0f   /* per second. Slower is a resting hand */
#define FLICK_START (1.0f / 3.0f) /* of flick_speed: the assist fades from here */

typedef struct { float x, y, z; } vec; /* x right, y forward and z up around the player, y level with the ground */

/* A target seen from the eye */
typedef struct {
    const asst_target *t;
    vec p, v;                /* its center, and its speed against the player's */
    float dist, outer;
    asst_region region;
} seen;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float ramp(float v, float from, float to) { return to > from ? clampf((v - from) / (to - from), 0.0f, 1.0f) : (v >= to ? 1.0f : 0.0f); }
static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static int   finite3(const float a[3]) { return isfinite(a[0]) && isfinite(a[1]) && isfinite(a[2]); }
static float finite0(float v) { return isfinite(v) ? v : 0.0f; }

static float vdot(vec a, vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float vlen(vec a) { return sqrtf(vdot(a, a)); }
static vec   vadd(vec a, vec b, float k) { return (vec){a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
static float yaw_of(vec a) { return atan2f(a.x, a.y) / DEG; }
static float pitch_of(vec a) { return atan2f(a.z, hypotf(a.x, a.y)) / DEG; }
static float wrap(float a) { return a - 360.0f * floorf((a + 180.0f) / 360.0f); }
static vec   dir_of(float yaw, float pitch) {
    return (vec){sinf(yaw * DEG) * cosf(pitch * DEG), cosf(yaw * DEG) * cosf(pitch * DEG), sinf(pitch * DEG)};
}
static float angle_between(vec dir, vec to) { return acosf(clampf(vdot(dir, to) / fmaxf(1e-6f, vlen(to)), -1.0f, 1.0f)) / DEG; }

/* How far the aim line passes from a point */
static float miss(vec dir, vec p) {
    const float along = vdot(dir, p);
    return along <= 0.0f ? vlen(p) : vlen(vadd(p, dir, -along));
}

void asst_defaults(asst_cfg *cfg, float unit) {
    *cfg = (asst_cfg){
        .strength = 1.0f, .device_strength = {[ASST_STICK] = kUsual[ASST_STICK], [ASST_TOUCH] = kUsual[ASST_TOUCH]},
        .flick_speed = 3.0f, .unit = unit, .slow_strength = 1.0f, .follow_strength = 1.0f, .pull_strength = 1.0f, .area_scale = 1.0f,
        .inner_scale = 0.6f, .inner_offset = 0.4f, .outer_fast_scale = 1.5f, .fast_from = 2.0f, .fast_to = 6.0f, .keep_scale = 1.1f,
        .min_size_hip_deg = 1.465f, .max_size_ground_deg = 23.5f, .max_size_air_deg = 15.0f, .max_size_wall_deg = 10.0f,
        .view_limit_deg = 30.0f, .look_up_deg = 50.0f, .look_down_deg = 60.0f, .look_fade_deg = 5.0f,
        .slow_factor = 0.65f, .slow_hold_sec = 0.1f, .slow_end_sec = 0.2f, .cutoff_hip_deg = 50.0f, .cutoff_aim_deg = 30.0f,
        .follow_share = 0.6f, .min_look = 0.03f, .min_move = 0.1f,
        .precise_inner = 1.0f, .precise_outer = 4.0f, .broad_inner = 1.5f, .broad_outer = 3.0f,
        .pull_limit_deg = 7.0f, .pull_again_sec = 0.6f,
        .pointer_off_sec = 2.0f, .pointer_counts = 10.0f,
    };
}

#define BODY_RADIUS 42.5f /* inches, half the diagonal of the game's player box: turns the smallest size into a distance */

static const asst_setting kSettings[ASSTS_COUNT] = {
    [ASSTS_SLOW]          = {"slow", "Slowdown", "%.2fx", "Looking around is slower while you aim at a target. 1 = as in the game.", 0, 2, 0},
    [ASSTS_FOLLOW]        = {"follow", "Follow", "%.2fx", "The view turns along with a moving target. 1 = as in the game.", 0, 1.65f, 0},
    [ASSTS_PULL]          = {"pull", "Pull When Aiming", "%.2fx", "The view closes in on the chest while you start to aim. 1 = as in the game.", 0, 2, 0},
    [ASSTS_HIP_RANGE]     = {"hip_range", "Range From the Hip", "%.0f m", "Not aiming, targets further away get no assist. While aiming there is no limit.", 5, 200, 1},
    [ASSTS_AREA]          = {"area", "Area Size", "%.2fx", "How near the crosshair must be to a target. 1 = as in the game.", 0.25f, 3, 1},
    [ASSTS_SLOW_HOLD]     = {"slow_hold", "Slowdown Stays For", "%.2f s", "Full slowdown for this long after you leave the target.", 0, 1, 1},
    [ASSTS_SLOW_END]      = {"slow_end", "Slowdown Gone After", "%.2f s", "It fades until then.", 0, 2, 1},
    [ASSTS_PRECISE_INNER] = {"pull_near_precise", "Pull Ends At (rifles, pistols)", "%.2fx", "How close to the chest the pull gets, in chest sizes. Smaller is closer.", 0.1f, 4, 1},
    [ASSTS_PRECISE_OUTER] = {"pull_far_precise", "Pull Starts At (rifles, pistols)", "%.2fx", "How far from the chest it can begin, in chest sizes.", 0.1f, 12, 1},
    [ASSTS_BROAD_INNER]   = {"pull_near_broad", "Pull Ends At (SMGs, Smart Pistol)", "%.2fx", "How close to the chest the pull gets, in chest sizes. Smaller is closer.", 0.1f, 4, 1},
    [ASSTS_BROAD_OUTER]   = {"pull_far_broad", "Pull Starts At (SMGs, Smart Pistol)", "%.2fx", "How far from the chest it can begin, in chest sizes.", 0.1f, 12, 1},
    [ASSTS_PULL_LIMIT]    = {"pull_limit", "Widest Pull", "%.1f deg", "The pull never starts further from the chest than this.", 0.5f, 30, 1},
    [ASSTS_PULL_AGAIN]    = {"pull_again", "Pull Again After", "%.2f s", "Not aiming for this long makes the pull ready again.", 0, 3, 1},
    [ASSTS_POINTER_OFF]   = {"pointer_off", "Stick Off After Other Device", "%.1f s", "Moving a device whose assist is off, such as the mouse, switches the stick's assist off for this long.", 0.1f, 10, 1},
    [ASSTS_FLICK]         = {"flick", "Flicks Are Free From", "%.1f screens/s", "Touch, mouse, trackpad and gyro: a move this fast gets no assist. It fades out before that. Counted in screen heights per second.", 1, 12, 1},
};

const asst_setting *asst_info(int id) { return id < 0 || id >= ASSTS_COUNT ? NULL : &kSettings[id]; }

/* The hip range is stored as an angle */
static float *field(asst_cfg *c, int id) {
    switch (id) {
    case ASSTS_SLOW:          return &c->slow_strength;
    case ASSTS_FOLLOW:        return &c->follow_strength;
    case ASSTS_PULL:          return &c->pull_strength;
    case ASSTS_HIP_RANGE:     return &c->min_size_hip_deg;
    case ASSTS_AREA:          return &c->area_scale;
    case ASSTS_SLOW_HOLD:     return &c->slow_hold_sec;
    case ASSTS_SLOW_END:      return &c->slow_end_sec;
    case ASSTS_PRECISE_INNER: return &c->precise_inner;
    case ASSTS_PRECISE_OUTER: return &c->precise_outer;
    case ASSTS_BROAD_INNER:   return &c->broad_inner;
    case ASSTS_BROAD_OUTER:   return &c->broad_outer;
    case ASSTS_PULL_LIMIT:    return &c->pull_limit_deg;
    case ASSTS_PULL_AGAIN:    return &c->pull_again_sec;
    case ASSTS_POINTER_OFF:   return &c->pointer_off_sec;
    case ASSTS_FLICK:         return &c->flick_speed;
    default:                  return NULL;
    }
}

float asst_get(const asst_cfg *cfg, int id) {
    asst_cfg c = *cfg;
    const float *v = field(&c, id);
    if (!v) return 0.0f;
    return id == ASSTS_HIP_RANGE ? BODY_RADIUS * 0.0254f / tanf(*v * DEG) : *v;
}

int asst_set(asst_cfg *cfg, int id, float value) {
    float *v = field(cfg, id);
    if (!v || !isfinite(value)) return 0;
    value = clampf(value, kSettings[id].lo, kSettings[id].hi);
    *v = id == ASSTS_HIP_RANGE ? atanf(BODY_RADIUS * 0.0254f / value) / DEG : value;
    return 1;
}

const char *asst_device_name(int device) {
    static const char *const names[ASST_DEVICE_COUNT] = {"Controller Stick", "Touch", "Mouse", "Trackpad", "Gyro"};
    return device < 0 || device >= ASST_DEVICE_COUNT ? "" : names[device];
}

float asst_device_usual(int device) { return device < 0 || device >= ASST_DEVICE_COUNT ? 0.0f : kUsual[device]; }

/* NaN counts as 0 */
static float share(float v) { return isfinite(v) ? clampf(v, 0.0f, 1.0f) : 0.0f; }

int asst_device_on(const asst_cfg *cfg, int device) {
    return device >= 0 && device < ASST_DEVICE_COUNT && share(cfg->strength) > 0.0f && share(cfg->device_strength[device]) > 0.0f;
}

void asst_reset(asst_state *st) {
    memset(st, 0, sizeof(*st));
    st->id = st->pull_id = st->device = -1;
    st->since_inner_sec = st->since_zoom_sec = 1e3f;
}

/* The player's own axes, whatever the host's are. Returns 0 when they make no sense. */
static int make_axes(const asst_input *in, float axis[3][3]) {
    if (!finite3(in->forward) || !finite3(in->right) || !finite3(in->world_up) || !finite3(in->eye)) return 0;
    const float *u = in->world_up;
    const float up = dot3(in->forward, u);
    float f = 0.0f, side = 0.0f;
    for (int i = 0; i < 3; ++i) {
        axis[1][i] = in->forward[i] - u[i] * up;
        axis[2][i] = u[i];
    }
    f = sqrtf(dot3(axis[1], axis[1]));
    if (f < 1e-3f) return 0;
    for (int i = 0; i < 3; ++i) axis[1][i] /= f;
    for (int i = 0; i < 3; ++i) axis[0][i] = in->right[i] - u[i] * dot3(in->right, u) - axis[1][i] * dot3(in->right, axis[1]);
    side = sqrtf(dot3(axis[0], axis[0]));
    if (side < 1e-3f) return 0;
    for (int i = 0; i < 3; ++i) axis[0][i] /= side;
    return 1;
}

static vec local(const float axis[3][3], const float a[3]) { return (vec){dot3(axis[0], a), dot3(axis[1], a), dot3(axis[2], a)}; }

static void pull_scales(const asst_cfg *c, int pull_class, float *inner, float *outer) {
    *inner = pull_class == ASST_PULL_PRECISE ? c->precise_inner : (pull_class == ASST_PULL_BROAD ? c->broad_inner : 0.0f);
    *outer = pull_class == ASST_PULL_PRECISE ? c->precise_outer : (pull_class == ASST_PULL_BROAD ? c->broad_outer : 0.0f);
}

static vec point_of(const float axis[3][3], const asst_input *in, const float p[3], vec v, float t) {
    const float to[3] = {p[0] - in->eye[0], p[1] - in->eye[1], p[2] - in->eye[2]};
    return vadd(local(axis, to), v, t);
}

/* Where the aim is on this target, `t` seconds into the frame */
static seen look_at(const asst_cfg *c, const asst_input *in, const float axis[3][3], const asst_target *tg, vec dir, float t, int held) {
    seen s = {.t = tg};
    if (!tg->visible || !(tg->radius > 0.0f) || !finite3(tg->center) || !finite3(tg->velocity)) return s;
    const float rel[3] = {tg->velocity[0] - finite0(in->velocity[0]), tg->velocity[1] - finite0(in->velocity[1]),
                          tg->velocity[2] - finite0(in->velocity[2])};
    s.v = local(axis, rel);
    s.p = point_of(axis, in, tg->center, s.v, t);
    s.dist = vlen(s.p);
    const float size = atan2f(tg->radius, s.dist) / DEG;
    const float most = in->wallrunning ? c->max_size_wall_deg : (in->airborne ? c->max_size_air_deg : c->max_size_ground_deg);
    if (size > most || (!in->aiming && size < c->min_size_hip_deg) || angle_between(dir, s.p) > c->view_limit_deg) return s;

    const vec across = vadd(s.v, s.p, -vdot(s.v, s.p) / (s.dist * s.dist));
    s.outer = tg->radius * c->area_scale * (1.0f + (c->outer_fast_scale - 1.0f) * ramp(vlen(across) / tg->radius, c->fast_from, c->fast_to)) *
              (held ? c->keep_scale : 1.0f);
    const float r = tg->radius * c->area_scale, up = c->inner_offset * r;
    const float near_miss = fminf(miss(dir, s.p), fminf(miss(dir, (vec){s.p.x, s.p.y, s.p.z + up}), miss(dir, (vec){s.p.x, s.p.y, s.p.z - up})));
    if (near_miss <= c->inner_scale * r) s.region = ASST_INNER;
    else if (miss(dir, s.p) <= s.outer) s.region = ASST_OUTER;
    else if (tg->chest_radius > 0.0f && finite3(tg->chest)) {
        float in_scale, out_scale;
        pull_scales(c, in->pull_class, &in_scale, &out_scale);
        if (miss(dir, point_of(axis, in, tg->chest, s.v, t)) <= tg->chest_radius * out_scale * c->area_scale * c->keep_scale) s.region = ASST_PULL_ONLY;
    }
    return s;
}

static seen choose(const asst_cfg *c, const asst_state *st, const asst_input *in, const float axis[3][3],
                   const asst_target *targets, int count, vec dir, float t) {
    seen best = {0};
    float best_far = 0.0f;
    for (int i = 0; i < count; ++i) {
        const int held = targets[i].id == st->id;
        const seen s = look_at(c, in, axis, &targets[i], dir, t, held);
        if (s.region == ASST_NONE) continue;
        /* The target already held stays. One that only the pull can reach stays only while it pulls. */
        if (held && (s.region > ASST_PULL_ONLY || st->pull_id == st->id)) return s;
        const float far = s.region == ASST_PULL_ONLY ? angle_between(dir, s.p) : s.dist;
        if (!best.t || s.region > best.region || (s.region == best.region && far < best_far)) {
            best = s;
            best_far = far;
        }
    }
    return best;
}

/* 0..1: how much of this turn is given back because it tracks a target that crosses fast */
static float tracking(const asst_cfg *c, const asst_input *in, const float deg[2], const seen *s, float yaw, float pitch) {
    const float cutoff = in->aiming ? c->cutoff_aim_deg : c->cutoff_hip_deg;
    if (s->region < ASST_OUTER || cutoff < 0.0f) return 0.0f;
    const vec across = vadd(s->v, s->p, -vdot(s->v, s->p) / (s->dist * s->dist));
    if (atan2f(vlen(across), s->dist) / DEG < cutoff) return 0.0f;
    if (s->t->radius < 0.1f * s->dist * tanf(0.5f * in->fovy_deg * DEG)) return 0.0f; /* 5% of the screen's height */
    const vec next = vadd(s->p, s->v, 0.01f);
    const float level = cosf(pitch * DEG);
    const float mx = wrap(yaw_of(next) - yaw_of(s->p)) * level, my = pitch_of(next) - pitch_of(s->p), m = hypotf(mx, my);
    const float k = hypotf(deg[0], deg[1]);
    if (m <= 0.0f || k <= 0.0f || fabsf(my) > m * sinf(20.0f * DEG)) return 0.0f;
    if (wrap(yaw_of(s->p) - yaw) * level * mx + (pitch_of(s->p) - pitch) * my <= 0.0f) return 0.0f; /* the aim is ahead of it */
    return fmaxf(0.0f, (deg[0] * mx + deg[1] * my) / (k * m));
}

/* The device in use is the last one the player touched. When two are used at once, the first of the list wins. */
static void pick_device(const asst_cfg *c, asst_state *st, const asst_input *in, float dt) {
    int used = in->look > STICK_USED ? ASST_STICK : -1;
    for (int d = ASST_STICK + 1; d < ASST_DEVICE_COUNT && used < 0; ++d) {
        const asst_pointer *p = &in->pointer[d];
        if (c->device_strength[d] > 0.0f && (p->held || hypotf(p->deg[0], p->deg[1]) > MOVING_DEG * dt)) used = d;
    }
    if (used >= 0) st->device = used;
}

/* 1 = slow enough to aim with .. 0 = a flick */
static float calm(const asst_cfg *c, const asst_input *in, const asst_state *st, int d) {
    const float speed = in->pointer[d].turning ? 1e6f : st->pointer[d].speed / in->fovy_deg;
    return 1.0f - ramp(speed, FLICK_START * c->flick_speed, c->flick_speed);
}

static float pull_radius(const asst_input *in, float outer, float inner, float zoom) {
    const float s = 0.5f - 0.5f * cosf(180.0f * DEG * ramp(zoom, in->pull_from, in->pull_to));
    return outer + (inner - outer) * s;
}

/* Turn of the pull for a zoom that rises from z0 to z1. `first` = the zoom-in starts now. */
static void pull(const asst_cfg *c, asst_state *st, const asst_input *in, const float axis[3][3], const seen *s, float yaw,
                 float pitch, float t, float z0, float z1, int first, float steady, float turn[2]) {
    float in_scale, out_scale;
    pull_scales(c, in->pull_class, &in_scale, &out_scale);
    if (z1 <= z0 || !s->t || out_scale <= 0.0f || !(s->t->chest_radius > 0.0f) || !finite3(s->t->chest) ||
        (!first && st->pull_id != s->t->id)) {
        st->pull_id = -1;
        return;
    }
    const vec dir = dir_of(yaw, pitch), chest = point_of(axis, in, s->t->chest, s->v, t);
    const float d = vlen(chest), inner = s->t->chest_radius * in_scale, off = angle_between(dir, chest);
    if (first) {
        st->pull_radius = fminf(s->t->chest_radius * out_scale * c->area_scale, d * tanf(c->pull_limit_deg * DEG));
        st->pull_idle = off <= atan2f(inner, d) / DEG || inner >= st->pull_radius;
        if (s->t->head_radius > 0.0f && finite3(s->t->head)) {
            const vec head = point_of(axis, in, s->t->head, s->v, t);
            st->pull_idle |= angle_between(dir, head) <= atan2f(s->t->head_radius, vlen(head)) / DEG;
        }
    }
    if (off > fminf(c->pull_limit_deg, atan2f(st->pull_radius, d) / DEG) + 1e-3f) {
        st->pull_id = -1;
        return;
    }
    st->pull_id = s->t->id;
    if (st->pull_idle) return;
    const float keep = fminf(1.0f, powf(pull_radius(in, st->pull_radius, inner, z1) / pull_radius(in, st->pull_radius, inner, z0), c->strength * c->pull_strength * steady));
    turn[0] = wrap(yaw_of(chest) - yaw) * (1.0f - keep);
    turn[1] = (pitch_of(chest) - pitch) * (1.0f - keep);
}

int asst_step(const asst_cfg *cfg, asst_state *st, const asst_input *input, const asst_target *targets, int count, asst_output *out) {
    asst_input in = *input;
    memset(out, 0, sizeof(*out));
    out->target = -1;
    out->slow = 1.0f;
    out->device = st->device;
    for (int i = 0; i < 2; ++i) out->stick_deg[i] = in.stick_deg[i] = finite0(in.stick_deg[i]);
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d)
        for (int i = 0; i < 2; ++i) out->pointer_deg[d][i] = in.pointer[d].deg[i] = finite0(in.pointer[d].deg[i]);
    if (!isfinite(in.dt_sec) || in.dt_sec <= 0.0f) return 0;
    const float dt = fminf(in.dt_sec, ASST_MAX_DT);
    asst_cfg c = *cfg;
    c.strength = isfinite(c.strength) ? clampf(c.strength, 0.0f, ASST_MAX_STRENGTH) : 0.0f;
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) c.device_strength[d] = c.strength > 0.0f ? share(c.device_strength[d]) : 0.0f;
    c.flick_speed = isfinite(c.flick_speed) ? clampf(c.flick_speed, 0.5f, 100.0f) : 3.0f;
    float *const own[3] = {&c.slow_strength, &c.follow_strength, &c.pull_strength};
    for (int i = 0; i < 3; ++i) *own[i] = isfinite(*own[i]) ? clampf(*own[i], 0.0f, 2.0f) : 1.0f;
    c.area_scale = isfinite(c.area_scale) ? clampf(c.area_scale, 0.1f, 4.0f) : 1.0f;
    in.zoom = clampf(finite0(in.zoom), 0.0f, 1.0f);
    in.view_pitch_deg = finite0(in.view_pitch_deg);
    in.fovy_deg = isfinite(in.fovy_deg) ? clampf(in.fovy_deg, 1.0f, 170.0f) : 60.0f;

    /* A clear movement of a pointer without assist is one of so many counts in a 60th of a second. */
    st->pointer_wait_sec = fmaxf(0.0f, st->pointer_wait_sec - dt);
    const float part = fminf(1.0f, 1.0f / (60.0f * dt)); /* a longer frame counts by its average */
    st->pointer_sum = fmaxf(0.0f, st->pointer_sum - 60.0f * c.pointer_counts * dt) + part * fabsf(finite0(in.pointer_counts));
    const int off = st->pointer_sum > c.pointer_counts;
    if (off) {
        st->device = -1;
        st->pointer_wait_sec = c.pointer_off_sec;
        st->pointer_sum = 0.0f;
    }
    if (off) in.look = 0.0f; /* the stick has to be used again after it */
    pick_device(&c, st, &in, dt);
    in.look = input->look;
    out->device = st->device;

    float axis[3][3];
    if (in.blocked || c.strength <= 0.0f || !make_axes(&in, axis)) {
        st->id = st->pull_id = -1;
        memset(st->pointer, 0, sizeof(st->pointer));
        st->since_inner_sec = 1e3f;
        st->since_zoom_sec = in.zoom > st->zoom || in.zoom >= 1.0f ? 0.0f : st->since_zoom_sec + dt;
        st->zoom = in.zoom;
        return 1;
    }

    /* The device in use picks the target and sets the strength of follow and pull */
    const int dev = st->device, stick = dev == ASST_STICK;
    const int usable = dev >= 0 && c.device_strength[dev] > 0.0f && (!stick || st->pointer_wait_sec <= 0.0f);
    const float all = c.strength;
    if (usable) c.strength *= c.device_strength[dev];
    const int pieces = (int)ceilf(dt / PIECE_SEC - 1e-3f);
    const float h = dt / (float)pieces, zoom0 = st->zoom;
    const float pitch0 = pitch_of(local(axis, in.forward));
    float yaw = 0.0f, pitch = pitch0, lost[ASST_DEVICE_COUNT][2] = {{0.0f, 0.0f}};
    const float smooth = expf(-h / SPEED_SEC);
    int first = in.zoom > zoom0 && st->since_zoom_sec >= c.pull_again_sec;
    out->stick_deg[0] = out->stick_deg[1] = 0.0f;
    for (int n = 0; n < pieces; ++n) {
        const float t = h * (float)n;
        const float z0 = zoom0 + (in.zoom - zoom0) * (float)n / (float)pieces, z1 = zoom0 + (in.zoom - zoom0) * (float)(n + 1) / (float)pieces;
        const float steep = in.view_pitch_deg + pitch - pitch0;
        const float fade = 1.0f - ramp(-steep, c.look_down_deg, c.look_down_deg + c.look_fade_deg);
        seen s = {0};
        if (usable && steep <= c.look_up_deg && fade > 0.0f)
            s = choose(&c, st, &in, axis, targets, count, dir_of(yaw, pitch), t);
        st->id = s.t ? s.t->id : -1;

        /* Slowdown */
        st->since_inner_sec = s.region == ASST_INNER ? 0.0f : st->since_inner_sec + h;
        float slow = c.slow_factor + (1.0f - c.slow_factor) * ramp(st->since_inner_sec, c.slow_hold_sec, c.slow_end_sec);
        const float base = slow;
        if (s.t) slow += (1.0f - slow) * tracking(&c, &in, in.stick_deg, &s, yaw, pitch);
        slow = usable && stick ? fmaxf(0.1f, 1.0f - (1.0f - slow) * c.strength * c.slow_strength) : 1.0f; /* never stuck */

        /* The same for the pointers, less the faster they move. `steady` does that to follow and pull: a pointer without
         * assist counts there too, unless the stick is in use */
        float steady = 1.0f, by[ASST_DEVICE_COUNT][2] = {{0.0f, 0.0f}}, slow_in_use = slow;
        for (int d = ASST_STICK + 1; d < ASST_DEVICE_COUNT; ++d) {
            asst_pointer_state *p = &st->pointer[d];
            const float *deg = in.pointer[d].deg;
            p->speed = p->speed * smooth + hypotf(deg[0], deg[1]) / dt * (1.0f - smooth);
            const float near_still = calm(&c, &in, st, d);
            if (near_still < 0.5f) p->flicked = 1; /* it must slow down on a target before that one slows it */
            else if (s.region == ASST_INNER && near_still >= 1.0f) p->flicked = 0;
            const int on = usable && c.device_strength[d] > 0.0f;
            if (on || (usable && !stick)) steady = fminf(steady, near_still);
            if (!on) continue;
            float f = p->flicked ? 1.0f : 1.0f - (1.0f - base) * near_still;
            if (s.t) f += (1.0f - f) * tracking(&c, &in, deg, &s, yaw, pitch);
            f = fmaxf(0.1f, 1.0f - (1.0f - f) * all * c.device_strength[d] * c.slow_strength);
            if (d == dev) slow_in_use = f;
            for (int i = 0; i < 2; ++i) {
                by[d][i] = deg[i] / (float)pieces * f;
                lost[d][i] += deg[i] / (float)pieces * (1.0f - f);
            }
        }

        /* Pull, then follow */
        float pulled[2] = {0.0f, 0.0f}, follow[2] = {0.0f, 0.0f};
        pull(&c, st, &in, axis, &s, yaw, pitch, t, z0, z1, first, steady, pulled);
        first = 0;
        const int own_input = stick ? in.look > c.min_look || in.move > c.min_move || in.airborne || in.wallrunning
                                    : usable && (in.pointer[dev].held || st->pointer[dev].speed > MOVING_DEG || in.pointer[dev].move > c.min_move);
        if (s.region >= ASST_OUTER && own_input) {
            const vec next = vadd(s.p, s.v, h);
            const float part_of = fminf(1.0f, c.follow_share * c.strength * c.follow_strength) * fade * steady, speed = vlen(s.v);
            follow[0] = part_of * wrap(yaw_of(next) - yaw_of(s.p));
            if (speed > 0.0f && fabsf(vdot(s.v, dir_of(yaw, pitch))) <= 0.95f * speed) follow[1] = part_of * (pitch_of(next) - pitch_of(s.p));
        }
        for (int i = 0; i < 2; ++i) {
            float look = in.stick_deg[i] / (float)pieces * slow;
            out->stick_deg[i] += look;
            for (int d = ASST_STICK + 1; d < ASST_DEVICE_COUNT; ++d) look += by[d][i];
            out->pull_deg[i] += pulled[i];
            out->follow_deg[i] += follow[i];
            if (i == 0) yaw += look + pulled[i] + follow[i];
            else pitch = clampf(pitch + look + pulled[i] + follow[i], -89.9f, 89.9f);
        }
        st->since_zoom_sec = z1 > z0 || z1 >= 1.0f ? 0.0f : st->since_zoom_sec + h;
        out->slow = slow_in_use;
        out->region = s.region;
        out->outer_radius = s.outer;
    }
    st->zoom = in.zoom;
    for (int i = 0; i < 2; ++i) out->turn_deg[i] = out->pull_deg[i] + out->follow_deg[i];
    for (int d = ASST_STICK + 1; d < ASST_DEVICE_COUNT; ++d)
        for (int i = 0; i < 2; ++i) out->pointer_deg[d][i] = in.pointer[d].deg[i] - lost[d][i];
    out->active = usable;
    out->target = st->id;
    return 1;
}
