#include "brush_stroke.h"

#include <math.h>
#include <string.h>

#define BS_PI      3.14159265358979323846f
#define BS_TWO_PI  6.28318530717958647692f
#define BS_DEG2RAD (BS_PI / 180.0f)

/* Controller constants */
#define BS_MAX_SUBSTEP   (1.0 / 600.0) /* integration sub-step (s) */
#define BS_TURN_SPEED    0.30f         /* fraction of the breathing range kept through U-turns */
#define BS_EASE_RATE     2.0f          /* 1/s: how fast speed eases into / out of U-turns */
#define BS_WAVE_FRAC     0.45f         /* vertical wave target spans +/- this fraction of the band */
#define BS_MAX_CLIMB_DEG 55.0f         /* steepest heading off horizontal during sweeps */
#define BS_K_Y           3.0f          /* 1/s: pitch wave tracking gain */
#define BS_K_HEADING     10.0f         /* 1/s: heading tracking gain */
#define BS_ROOM_USE      0.95f         /* U-turn arc may use this much of the vertical room */

static float bs_clampf(float v, float lo, float hi, float fallback) {
    if (!(v == v)) return fallback; /* NaN */
    return v < lo ? lo : (v > hi ? hi : v);
}

static float bs_wrap_pi(float a) {
    while (a > BS_PI) a -= BS_TWO_PI;
    while (a < -BS_PI) a += BS_TWO_PI;
    return a;
}

/* splitmix64 seeding + xorshift64* stream: tiny, portable, deterministic across compilers. */
typedef struct { uint64_t s; } bs_rng_t;

static void bs_rng_seed(bs_rng_t* r, uint32_t seed) {
    uint64_t z = (uint64_t)seed + 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z = z ^ (z >> 31);
    r->s = z ? z : 0x2545F4914F6CDD1Dull;
}

static float bs_rng_uniform(bs_rng_t* r) {
    r->s ^= r->s >> 12;
    r->s ^= r->s << 25;
    r->s ^= r->s >> 27;
    return (float)((r->s * 0x2545F4914F6CDD1Dull) >> 40) * (1.0f / 16777216.0f);
}

static float bs_rng_range(bs_rng_t* r, float lo, float hi) {
    return lo + (hi - lo) * bs_rng_uniform(r);
}

void bs_params_default(bs_params_t* p) {
    p->peak_speed_deg_s = 45.0f;
    p->min_speed_pct    = 55.0f;
    p->yaw_amp_deg      = 60.0f;
    p->pitch_amp_deg    = 12.0f;
    p->center_pitch_deg = 4.0f;
    p->smoothness       = 0.6f;
    p->seed             = 4242u;
}

void bs_params_sanitize(bs_params_t* p) {
    bs_params_t d;
    bs_params_default(&d);
    p->peak_speed_deg_s = bs_clampf(p->peak_speed_deg_s, BS_SPEED_MIN, BS_SPEED_MAX, d.peak_speed_deg_s);
    p->min_speed_pct    = bs_clampf(p->min_speed_pct, BS_MIN_SPEED_PCT_MIN, BS_MIN_SPEED_PCT_MAX, d.min_speed_pct);
    p->yaw_amp_deg      = bs_clampf(p->yaw_amp_deg, BS_YAW_AMP_MIN, BS_YAW_AMP_MAX, d.yaw_amp_deg);
    p->pitch_amp_deg    = bs_clampf(p->pitch_amp_deg, BS_PITCH_AMP_MIN, BS_PITCH_AMP_MAX, d.pitch_amp_deg);
    p->smoothness       = bs_clampf(p->smoothness, 0.0f, 1.0f, d.smoothness);
    const float lim = BS_PITCH_LIMIT - p->pitch_amp_deg;
    p->center_pitch_deg = bs_clampf(p->center_pitch_deg, -lim, lim, d.center_pitch_deg);
}

/* Preferred U-turn radius from smoothness, limited so a U-turn always fits the box. */
static float bs_pref_radius(const bs_params_t* p) {
    float r = 4.0f + 20.0f * p->smoothness;
    if (r > 0.4f * p->yaw_amp_deg) r = 0.4f * p->yaw_amp_deg;
    return r;
}

/* Smallest radius a U-turn can be forced into (vertical room is always >= the half band). */
static float bs_min_radius(const bs_params_t* p) {
    const float room_r = 0.5f * BS_ROOM_USE * p->pitch_amp_deg;
    const float r = bs_pref_radius(p);
    return r < room_r ? r : room_r;
}

static void bs_derive(const bs_params_t* p, float* lat_cap, float* tan_cap,
                      const float spd_w[2], float* min_speed) {
    const float vp = p->peak_speed_deg_s;
    const float vf = vp * p->min_speed_pct * 0.01f;
    *min_speed = vf;
    *lat_cap = vp * vp / bs_min_radius(p);
    /* v = vf + (vp-vf) * s(t) * (TURN + (1-TURN)*ease), s in [0,1], |ease'| <= EASE_RATE */
    const float s_rate = 0.5f * (0.6f * spd_w[0] + 0.4f * spd_w[1]);
    *tan_cap = (vp - vf) * (s_rate + (1.0f - BS_TURN_SPEED) * BS_EASE_RATE);
}

float bs_accel_cap(const bs_params_t* in) {
    bs_params_t p = *in;
    bs_params_sanitize(&p);
    /* Speed-breathing frequencies are seeded within fixed ranges; use their upper bounds. */
    const float w_hi[2] = {BS_TWO_PI / 5.0f, BS_TWO_PI / 2.5f};
    float lat, tan, vf;
    bs_derive(&p, &lat, &tan, w_hi, &vf);
    return sqrtf(lat * lat + tan * tan);
}

static void bs_reset(bs_path_t* s) {
    s->t = 0.0;
    s->x = 0.0f;
    s->y = 0.0f;
    s->heading = s->dir > 0 ? 0.0f : BS_PI;
    s->omega = 0.0f;
    s->ease = 1.0f;
    s->turning = 0;
    s->turn_sense = 1;
    s->turn_r = s->turn_radius;
    s->speed = s->min_speed;
    s->speed_rate = 0.0f;
}

void bs_path_init(bs_path_t* path, const bs_params_t* params) {
    memset(path, 0, sizeof(*path)); /* deterministic padding too (paths are memcmp-comparable) */
    path->params = *params;
    bs_params_sanitize(&path->params);
    const bs_params_t* p = &path->params;

    bs_rng_t rng;
    bs_rng_seed(&rng, p->seed);
    path->dir = bs_rng_uniform(&rng) < 0.5f ? -1 : 1;

    /* Speed breathing: two slow sines (periods 5-8 s and 2.5-4 s). */
    path->spd_w[0] = BS_TWO_PI / bs_rng_range(&rng, 5.0f, 8.0f);
    path->spd_w[1] = BS_TWO_PI / bs_rng_range(&rng, 2.5f, 4.0f);
    path->spd_ph[0] = bs_rng_range(&rng, 0.0f, BS_TWO_PI);
    path->spd_ph[1] = bs_rng_range(&rng, 0.0f, BS_TWO_PI);

    /* Vertical wave target: base period 1.8 s (busy) .. 4.5 s (smooth), plus a seeded overtone. */
    const float base_T = 1.8f + 2.7f * p->smoothness;
    path->wave_w[0] = BS_TWO_PI / (base_T * bs_rng_range(&rng, 0.85f, 1.15f));
    path->wave_w[1] = path->wave_w[0] * bs_rng_range(&rng, 1.6f, 2.4f);
    path->wave_ph[0] = bs_rng_range(&rng, 0.0f, BS_TWO_PI);
    path->wave_ph[1] = bs_rng_range(&rng, 0.0f, BS_TWO_PI);
    const float wave_total = BS_WAVE_FRAC * p->pitch_amp_deg;
    const float overtone = 0.45f * (1.0f - 0.8f * p->smoothness);
    path->wave_amp[0] = wave_total * (1.0f - overtone);
    path->wave_amp[1] = wave_total * overtone;

    float tan_cap;
    bs_derive(p, &path->lat_cap, &tan_cap, path->spd_w, &path->min_speed);
    path->accel_cap = bs_accel_cap(p); /* >= this path's own sqrt(lat^2 + tan^2) */
    path->accel_bound = path->accel_cap;
    path->speed_bound = p->peak_speed_deg_s;
    path->turn_radius = bs_pref_radius(p);
    bs_reset(path);
}

/* Breathing profile s(t) in [0,1] and its derivative. */
static void bs_breath(const bs_path_t* s, double t, float* val, float* rate) {
    const double a0 = s->spd_w[0] * t + s->spd_ph[0];
    const double a1 = s->spd_w[1] * t + s->spd_ph[1];
    *val = (float)(0.5 + 0.5 * (0.6 * sin(a0) + 0.4 * sin(a1)));
    *rate = (float)(0.5 * (0.6 * s->spd_w[0] * cos(a0) + 0.4 * s->spd_w[1] * cos(a1)));
}

static float bs_speed_at(const bs_path_t* s, double t, float ease, float ease_rate, float* rate) {
    const float vp = s->params.peak_speed_deg_s;
    const float vf = s->min_speed;
    float b, bd;
    bs_breath(s, t, &b, &bd);
    const float g = BS_TURN_SPEED + (1.0f - BS_TURN_SPEED) * ease;
    if (rate) *rate = (vp - vf) * (bd * g + b * (1.0f - BS_TURN_SPEED) * ease_rate);
    return vf + (vp - vf) * b * g;
}

/* Desired heading for a sweep in direction dir: track the vertical wave target. */
static float bs_sweep_heading(const bs_path_t* s, double t, int dir, float v) {
    float ys = 0.0f, ysd = 0.0f;
    for (int i = 0; i < 2; ++i) {
        const double a = s->wave_w[i] * t + s->wave_ph[i];
        ys  += s->wave_amp[i] * (float)sin(a);
        ysd += s->wave_amp[i] * s->wave_w[i] * (float)cos(a);
    }
    const float vy_max = v * sinf(BS_MAX_CLIMB_DEG * BS_DEG2RAD);
    float vy = ysd + BS_K_Y * (ys - s->y);
    vy = vy > vy_max ? vy_max : (vy < -vy_max ? -vy_max : vy);
    const float vx = sqrtf(v * v - vy * vy);
    return atan2f(vy, (float)dir * vx);
}

/* Yaw reached by a U-turn curling with sense sg (+1 up, -1 down) from the current state. */
static float bs_uturn_reach(const bs_path_t* s, int sg, float* radius) {
    const float P = s->params.pitch_amp_deg;
    const float phi = atan2f(sinf(s->heading), (float)s->dir * cosf(s->heading)); /* mirrored heading */
    const float room = P - (float)sg * s->y; /* vertical room on the curl side */
    float r = BS_ROOM_USE * (room > 0.0f ? room : 0.0f) / (1.0f + cosf(phi));
    if (r > s->turn_radius) r = s->turn_radius;
    *radius = r;
    return (float)s->dir * s->x + r * (1.0f - (float)sg * sinf(phi));
}

/* Plan a U-turn: curl away from the nearer pitch edge (room >= the half band). Returns the
 * worse reach of both senses so the trigger stays continuous when pitch crosses centre. */
static float bs_plan_uturn(const bs_path_t* s, int* sense, float* radius) {
    float r_up, r_dn;
    const float reach_up = bs_uturn_reach(s, 1, &r_up);
    const float reach_dn = bs_uturn_reach(s, -1, &r_dn);
    *sense = s->y >= 0.0f ? -1 : 1;
    *radius = *sense > 0 ? r_up : r_dn;
    return reach_up > reach_dn ? reach_up : reach_dn;
}

static void bs_substep(bs_path_t* s, double h) {
    const float Y = s->params.yaw_amp_deg;
    const float margin = s->params.peak_speed_deg_s * (float)BS_MAX_SUBSTEP + 0.05f;
    const float v = bs_speed_at(s, s->t, s->ease, 0.0f, NULL);
    float omega = 0.0f;

    if (!s->turning) {
        int sense;
        float r;
        const float reach = bs_plan_uturn(s, &sense, &r);
        if (reach >= Y - margin) {
            s->turning = 1;
            s->turn_sense = sense;
            s->turn_r = r;
        }
    }

    if (s->turning) {
        const int ndir = -s->dir;
        const float rot = (float)(s->turn_sense * s->dir);
        const float want = bs_sweep_heading(s, s->t, ndir, v);
        const int flipped = (float)ndir * cosf(s->heading) > 0.0f;
        if (flipped && rot * bs_wrap_pi(want - s->heading) <= 0.0f) {
            s->turning = 0;
            s->dir = ndir;
        } else {
            omega = rot * v / s->turn_r;
        }
    }
    if (!s->turning) {
        const float want = bs_sweep_heading(s, s->t, s->dir, v);
        const float lim = s->lat_cap / v;
        omega = BS_K_HEADING * bs_wrap_pi(want - s->heading);
        omega = omega > lim ? lim : (omega < -lim ? -lim : omega);
    }

    /* Ease the speed down approaching / through U-turns, back up on the open sweep. */
    float target = 1.0f;
    if (s->turning) {
        target = 0.0f;
    } else {
        int sense;
        float r;
        const float reach = bs_plan_uturn(s, &sense, &r);
        if (Y - margin - reach < 0.6f * v) target = 0.0f;
    }
    const float de_max = BS_EASE_RATE * (float)h;
    float de = target - s->ease;
    de = de > de_max ? de_max : (de < -de_max ? -de_max : de);

    const float mid = s->heading + 0.5f * omega * (float)h;
    s->x += v * cosf(mid) * (float)h;
    s->y += v * sinf(mid) * (float)h;
    s->heading = bs_wrap_pi(s->heading + omega * (float)h);
    s->omega = omega;
    s->ease += de;
    s->t += h;
    s->speed = bs_speed_at(s, s->t, s->ease, (float)(de / h), &s->speed_rate);
}

void bs_path_eval(bs_path_t* path, double t, bs_sample_t* out) {
    if (!(t >= 0.0)) t = 0.0;
    if (t < path->t) bs_reset(path);
    if (t == 0.0) path->speed = bs_speed_at(path, 0.0, path->ease, 0.0f, &path->speed_rate);
    const double span = t - path->t;
    if (span > 0.0) {
        const long n = (long)ceil(span / BS_MAX_SUBSTEP);
        const double h = span / (double)n;
        for (long i = 0; i < n; ++i) bs_substep(path, h);
        path->t = t; /* exact, independent of accumulated rounding */
    }
    const float c = cosf(path->heading), sn = sinf(path->heading);
    const float v = path->speed;
    out->yaw_deg   = path->x;
    out->pitch_deg = path->params.center_pitch_deg + path->y;
    out->vel_yaw   = v * c;
    out->vel_pitch = v * sn;
    out->acc_yaw   = path->speed_rate * c - v * path->omega * sn;
    out->acc_pitch = path->speed_rate * sn + v * path->omega * c;
}
