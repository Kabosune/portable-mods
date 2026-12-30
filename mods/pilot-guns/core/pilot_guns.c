#include "pilot_guns.h"

#include <math.h>
#include <string.h>

/* A soft kick is a push: kick degrees * soft scale * this = degrees per second. */
#define SOFT_KICK_PER_SEC 20.0f
/* The recoil spring stops once angles and speeds are both this small (sum of squares over the three axes). */
#define REST_SQ           0.001f
/* A trigger pull this early still counts once the gun can fire. */
#define PRESS_BUFFER_SEC  0.08f
/* How fast the resting cone follows a stance change: 1.25 degrees per 60 Hz frame. */
#define STANCE_DEG_PER_SEC 75.0f
/* Springs and cone blend with the zoom, so walk them in short pieces. */
#define MAX_PIECE_SEC     (1.0f / 240.0f)
#define TIME_EPS          1e-6f
#define PI_F              3.14159265358979f

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float tickf(float v, float dt) { return v > dt + TIME_EPS ? v - dt : 0.0f; }

/* ---- Random numbers (xorshift32) ---- */
static float rnd01(pg_state *st) {
    uint32_t x = st->rng ? st->rng : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    st->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

/* A random side, then a size between half of `hole` and half of `width`: both are full widths around 0 */
static float rnd_around(pg_state *st, float width, float hole) {
    const float side = rnd01(st) < 0.5f ? -0.5f : 0.5f;
    return side * mixf(hole, width, rnd01(st));
}

/* ---- Spring, solved exactly for one piece of time ---- */
static void spring_step(float *x, float *v, float k, float c, float t) {
    const float a = 0.5f * c;
    const float d = a * a - k;
    const float e = expf(-a * t);
    const float x0 = *x, v0 = *v;
    float s, q; /* s = sin or sinh over the rate, q = cos or cosh */
    if (d < -1e-3f) {
        const float w = sqrtf(-d);
        s = sinf(w * t) / w;
        q = cosf(w * t);
    } else if (d > 1e-3f) {
        const float w = sqrtf(d);
        s = sinhf(w * t) / w;
        q = coshf(w * t);
    } else {
        s = t;
        q = 1.0f;
    }
    *x = e * (x0 * q + (v0 + a * x0) * s);
    *v = e * (v0 * q - (a * v0 + k * x0) * s);
}

static void springs_step(pg_state *st, const pg_gun *g, float dt) {
    float angle_sq = 0.0f, speed_sq = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float k = mixf(g->spring_hip[i].constant, g->spring_ads[i].constant, st->zoom);
        const float c = mixf(g->spring_hip[i].damping, g->spring_ads[i].damping, st->zoom);
        spring_step(&st->kick_deg[i], &st->kick_vel[i], k, c, dt);
        angle_sq += st->kick_deg[i] * st->kick_deg[i];
        speed_sq += st->kick_vel[i] * st->kick_vel[i];
    }
    if (angle_sq <= REST_SQ && speed_sq <= REST_SQ) {
        memset(st->kick_deg, 0, sizeof(st->kick_deg));
        memset(st->kick_vel, 0, sizeof(st->kick_vel));
    }
}

/* ---- Stance ---- */
static int off_ground(const pg_input *in) { return in->airborne || in->wallrunning; }
static float smooth01(float t) { return t * t * (3.0f - 2.0f * t); }
static float crouch_amount(const pg_state *st) { return smooth01(st->crouch); }

/* A value given for standing, crouched and in the air */
static float by_stance(const pg_state *st, const pg_input *in, const float v[3]) {
    return off_ground(in) ? v[2] : mixf(v[0], v[1], crouch_amount(st));
}

/* ---- Where the recoil is: one spring, seen as part camera and part gun ---- */
static float gun_share(const pg_gun *g, const pg_state *st) { return mixf(g->gun_fraction_hip, g->gun_fraction_ads, st->zoom); }

/* Slow wander, about -1..1: a few sines that do not repeat together */
static float wander(float x, float first) {
    return (first * sinf(1.11f * x) + 0.5f * sinf(3.0f * x + PI_F)) * (0.75f + 0.25f * sinf(3.33f * x + 0.23f)) +
           0.2f * sinf(2.72f * x + 0.3f);
}

static float drift_size(const pg_state *st, const float v[3], float share) {
    return share * mixf(mixf(v[0], v[1], crouch_amount(st)), v[2], smooth01(st->off_ground));
}

/* Pitch and yaw that the camera carries on top of the player's own aim */
static void camera_part(const pg_gun *g, const pg_state *st, const pg_input *in, float cam[2]) {
    const float share = 1.0f - gun_share(g, st);
    cam[0] = share * st->kick_deg[0];
    cam[1] = share * st->kick_deg[1];
    if (st->zoom > 0.0f && !in->recoil_off) {
        cam[0] += drift_size(st, g->drift_pitch_deg, st->zoom) * wander(st->drift_sec * g->drift_pitch_speed, 1.0f);
        cam[1] += drift_size(st, g->drift_yaw_deg, st->zoom) * wander(st->drift_sec * g->drift_yaw_speed, 0.5f);
    }
    if (g->drift_hip_pitch_speed > 0.0f && st->zoom < 1.0f && !in->recoil_off) {
        cam[0] += drift_size(st, g->drift_hip_pitch_deg, 1.0f - st->zoom) * wander(st->drift_sec * g->drift_hip_pitch_speed, 1.0f);
        cam[1] += drift_size(st, g->drift_hip_yaw_deg, 1.0f - st->zoom) * wander(st->drift_sec * g->drift_hip_yaw_speed, 0.5f);
    }
}

/* ---- Spread ---- */
static float hip_cone(const pg_gun *g, const pg_state *st, const pg_input *in) {
    if (in->wallrunning) return g->spread_wallrun_deg;
    if (in->airborne) return g->spread_air_deg;
    const float run = clampf(in->speed_mps / (PG_RUN_SPEED_U * PG_METERS_PER_UNIT), 0.0f, 1.0f);
    const float up = mixf(mixf(g->spread_stand_deg, g->spread_run_deg, run), g->spread_sprint_deg, st->lowered);
    return mixf(up, g->spread_crouch_deg, crouch_amount(st));
}

static float rest_cone(const pg_gun *g, const pg_state *st, const pg_input *in) {
    return mixf(hip_cone(g, st, in), by_stance(st, in, g->spread_ads_deg), st->zoom);
}

static float cone_now(const pg_state *st) {
    return st->spread_base_deg + mixf(st->spread_kick_deg, st->spread_kick_ads_deg, st->zoom);
}

/* Two independent normal numbers (polar method) */
static void rnd_normal2(pg_state *st, float n[2]) {
    float x, y, s;
    do {
        x = 2.0f * rnd01(st) - 1.0f;
        y = 2.0f * rnd01(st) - 1.0f;
        s = x * x + y * y;
    } while (s >= 1.0f || s < 1e-12f);
    const float m = sqrtf(-2.0f * logf(s) / s);
    n[0] = x * m;
    n[1] = y * m;
}

/* ---- Firing ---- */
static int shot_cost(const pg_gun *g) { return g->ammo_per_shot > 1 ? g->ammo_per_shot : 1; }

/* The rate climbs in a straight line, not the time between shots */
static float speedup(const pg_gun *g, const pg_state *st) {
    return g->fire_rate_max_per_sec > 0.0f && g->speedup_sec > 0.0f ? clampf(st->speedup_at_sec / g->speedup_sec, 0.0f, 1.0f) : 0.0f;
}
static float rate_now(const pg_gun *g, const pg_state *st) {
    return g->fire_rate_max_per_sec > 0.0f ? mixf(g->fire_rate_per_sec, g->fire_rate_max_per_sec, speedup(g, st)) : g->fire_rate_per_sec;
}

/* A gun that refills itself needs a few rounds to start a string, but fires it down to the last one */
static int enough_ammo(const pg_gun *g, const pg_state *st) {
    return st->ammo > 0 && (g->refill_per_sec <= 0.0f || st->string_shots > 0 || st->ammo >= g->ammo_min_to_fire);
}

/* Venting starts with a kick of its own, not scaled like the others except when aimed */
static void overheat(pg_state *st, const pg_gun *g, const pg_input *in, pg_output *out) {
    const float scale = in->recoil_off ? 0.0f : mixf(1.0f, g->overheat_ads_scale, st->zoom);
    const float kick[2] = {scale * (g->overheat_pitch_deg + rnd_around(st, g->overheat_pitch_random_deg, 0.0f)),
                           scale * (g->overheat_yaw_deg + rnd_around(st, g->overheat_yaw_random_deg, 0.0f))};
    for (int i = 0; i < 2; ++i) {
        st->kick_deg[i] += kick[i] * g->overheat_hard;
        st->kick_vel[i] += kick[i] * g->overheat_soft * SOFT_KICK_PER_SEC;
    }
    out->events |= PG_EV_OVERHEAT;
}

/* Size of the pitch and yaw kick. Roll does not use it. */
static float kick_scale(const pg_gun *g, const pg_state *st, const pg_input *in) {
    const float range = g->heat_end - g->heat_start;
    const float t = range != 0.0f ? clampf((st->heat - g->heat_start) / range, 0.0f, 1.0f) : 1.0f;
    float hip = mixf(g->scale_min_hip, g->scale_max_hip, t);
    float ads = mixf(g->scale_min_ads, g->scale_max_ads, t);
    if (st->string_shots == 0) {
        if (g->scale_first_hip != 0.0f) hip = g->scale_first_hip;
        if (g->scale_first_ads != 0.0f) ads = g->scale_first_ads;
    }
    float s = mixf(hip, ads, st->zoom) * mixf(1.0f, g->scale_duck, crouch_amount(st));
    if (off_ground(in)) s *= mixf(1.0f, g->scale_air_ads, st->zoom);
    if (in->speed_mps > 0.5f * PG_RUN_SPEED_U * PG_METERS_PER_UNIT) s *= g->scale_move;
    return s;
}

static void fire_one(pg_state *st, const pg_gun *g, const pg_input *in, float time_sec,
                     const float cam_start[2], float perm[2], pg_output *out) {
    const float cone = cone_now(st);
    if (out->shot_count < PG_MAX_SHOTS) {
        float n[2], cam[2];
        rnd_normal2(st, n);
        camera_part(g, st, in, cam);
        const float sigma = g->cone_scale > 0.0f ? 0.0f : 0.5f * tanf(0.5f * cone * PI_F / 180.0f); /* a cone blast fills its cone */
        const float share = gun_share(g, st);
        pg_shot *s = &out->shots[out->shot_count++];
        s->time_sec = time_sec;
        for (int i = 0; i < 2; ++i)
            s->offset_deg[i] = cam[i] - cam_start[i] + perm[i] + share * st->kick_deg[i] + atanf(sigma * n[i]) * 180.0f / PI_F;
        s->spread_deg = cone;
        s->burst_index = st->burst_size - st->burst_left;
        s->zoom = st->zoom;
        s->seed = st->rng;
    }

    /* The bullet leaves first, then the gun kicks */
    const float on = in->recoil_off ? 0.0f : 1.0f;
    const float scale = on * kick_scale(g, st, in);
    const float pitch = scale * (g->kick_pitch_deg + rnd_around(st, g->kick_pitch_random_deg, 0.0f));
    const float yaw = scale * (g->kick_yaw_deg + rnd_around(st, g->kick_yaw_random_deg, g->kick_yaw_exclude_deg));
    const float side = rnd01(st) < 0.5f ? -1.0f : 1.0f;
    const float roll = on * (g->kick_roll_deg + side * mixf(g->kick_roll_min_deg, g->kick_roll_max_deg, rnd01(st)));
    const float kick[3] = {pitch, yaw, roll};
    const float soft[3] = {g->kick_pitch_soft, g->kick_yaw_soft, g->kick_roll_soft};
    const float hard[3] = {g->kick_pitch_hard, g->kick_yaw_hard, g->kick_roll_hard};
    for (int i = 0; i < 3; ++i) {
        st->kick_deg[i] += kick[i] * hard[i];
        st->kick_vel[i] += kick[i] * soft[i] * SOFT_KICK_PER_SEC;
    }
    perm[0] += scale * (g->perm_pitch_deg + rnd_around(st, g->perm_pitch_random_deg, g->perm_pitch_exclude_deg));
    perm[1] += scale * (g->perm_yaw_deg + rnd_around(st, g->perm_yaw_random_deg, g->perm_yaw_exclude_deg));

    if (st->zoom < 0.5f)
        st->spread_kick_deg = fminf(st->spread_kick_deg + by_stance(st, in, g->spread_kick_deg), by_stance(st, in, g->spread_kick_max_deg));
    st->spread_kick_ads_deg = fminf(st->spread_kick_ads_deg + by_stance(st, in, g->spread_kick_ads_deg),
                                    by_stance(st, in, g->spread_kick_max_ads_deg));
    st->spread_idle_sec = 0.0f;
    st->heat = clampf(st->heat + g->heat_per_shot, 0.0f, g->heat_end);
    st->heat_idle_sec = 0.0f;
    st->string_shots++;

    if (in->unlimited) {
        /* nothing is used up */
    } else if (g->no_magazine) {
        if (g->spare_ammo > 0) st->ammo = --st->spare > 0;
    } else {
        st->ammo = st->ammo > shot_cost(g) ? st->ammo - shot_cost(g) : 0;
    }
    st->total_shots++;
    st->press_sec = 0.0f;
    st->charge = 0.0f;
    st->refill_idle_sec = st->refill_part = 0.0f;
    st->cooldown_sec = 1.0f / rate_now(g, st);
    if (st->ammo > 0) st->cooldown_sec += g->rechamber_sec; /* the reload of an empty gun closes the bolt */
    if (st->burst_left > 0) {
        st->burst_left--;
        if (st->burst_left <= 0 || st->ammo <= 0) {
            st->burst_left = 0;
            st->cooldown_sec = fmaxf(st->cooldown_sec, g->burst_delay_sec);
        }
    }
    if (st->ammo <= 0) {
        out->events |= PG_EV_EMPTY;
        if (g->refill_per_sec > 0.0f) overheat(st, g, in, out);
    }
}

/* ---- Reload ---- */
const pg_gun *pg_data(const pg_state *st) { return st->data ? st->data : pg_gun_get(st->gun); }

int pg_can_reload(const pg_state *st) {
    const pg_gun *g = pg_data(st);
    if (g->no_magazine || (g->refill_per_sec > 0.0f && st->ammo > 0)) return 0;
    return st->ammo < g->clip_size && (g->spare_ammo <= 0 || st->spare > 0);
}

static int by_shell(const pg_gun *g) { return g->reload_round_sec > 0.0f; }

/* How long the running part of the reload takes in all */
static float reload_part_sec(const pg_state *st, const pg_gun *g) {
    if (by_shell(g) && st->reload_phase == 1) return g->reload_round_sec;
    if (by_shell(g) && st->reload_phase == 2) return g->reload_end_sec;
    return st->reload_empty ? g->reload_empty_sec : g->reload_sec;
}

/* The host may hand in other numbers between two steps: keep the rounds and the running reload inside them */
static void follow_data(pg_state *st, const pg_gun *g) {
    if (st->seen_clip != g->clip_size) {
        if (st->ammo > g->clip_size || (st->ammo == st->seen_clip && st->seen_clip > 0)) st->ammo = g->clip_size;
        st->seen_clip = g->clip_size;
    }
    if (st->seen_spare != g->spare_ammo) st->spare = st->seen_spare = g->spare_ammo;
    if (g->no_magazine) st->ammo = g->spare_ammo <= 0 || st->spare > 0;
    if (st->reload_left_sec > 0.0f) st->reload_left_sec = fminf(st->reload_left_sec, reload_part_sec(st, g));
}

static void start_reload(pg_state *st, const pg_gun *g, pg_output *out) {
    if (st->reload_stage == 0) st->reload_empty = st->ammo <= 0;
    const float *late = st->reload_empty ? g->reload_empty_late_sec : g->reload_late_sec;
    st->reload_left_sec = st->reload_stage > 0 ? late[st->reload_stage - 1]
                                               : (st->reload_empty ? g->reload_empty_sec : g->reload_sec);
    st->reload_phase = 0;
    st->burst_left = 0;
    st->press_sec = 0.0f;
    out->events |= PG_EV_RELOAD_START;
}

/* Moves up to `rounds` from the spare ones into the magazine */
static void load(pg_state *st, const pg_gun *g, int rounds) {
    int take = g->clip_size - st->ammo < rounds ? g->clip_size - st->ammo : rounds;
    if (g->spare_ammo > 0) {
        if (take > st->spare) take = st->spare;
        st->spare -= take;
    }
    st->ammo += take;
}

static void step_shells(pg_state *st, const pg_gun *g, float dt, pg_output *out) {
    st->reload_left_sec = tickf(st->reload_left_sec, dt);
    if (st->reload_left_sec > 0.0f) return;
    if (st->reload_phase < 2) {
        load(st, g, 1);
        out->events |= PG_EV_ROUND_IN;
        st->reload_phase = pg_can_reload(st) ? 1 : 2;
        st->reload_left_sec = reload_part_sec(st, g);
        if (st->reload_left_sec > 0.0f) return;
    }
    st->reload_phase = 0;
    out->events |= PG_EV_RELOAD_DONE;
}

static void step_reload(pg_state *st, const pg_gun *g, float dt, pg_output *out) {
    if (st->reload_left_sec <= 0.0f) return;
    if (by_shell(g)) {
        step_shells(st, g, dt, out);
        return;
    }
    const float *late = st->reload_empty ? g->reload_empty_late_sec : g->reload_late_sec;
    st->reload_left_sec = tickf(st->reload_left_sec, dt);
    while (st->reload_stage < PG_RELOAD_STAGES && late[st->reload_stage] > 0.0f &&
           st->reload_left_sec <= late[st->reload_stage] + TIME_EPS) st->reload_stage++;
    if (st->reload_left_sec <= 0.0f) {
        load(st, g, g->clip_size);
        st->reload_stage = 0;
        out->events |= PG_EV_RELOAD_DONE;
    }
}

/* ---- Public ---- */
void pg_init(pg_state *st, int gun, uint32_t seed) {
    memset(st, 0, sizeof(*st));
    st->gun = gun < 0 || gun >= PG_GUN_COUNT ? 0 : gun;
    st->ammo = st->seen_clip = pg_gun_get(st->gun)->clip_size;
    st->spare = st->seen_spare = pg_gun_get(st->gun)->spare_ammo;
    st->spread_base_deg = pg_gun_get(st->gun)->spread_stand_deg;
    st->rng = seed * 2654435761u ^ 0x5BD1E995u;
}

void pg_refill(pg_state *st) {
    const pg_gun *g = pg_data(st);
    st->ammo = st->seen_clip = g->clip_size;
    st->spare = st->seen_spare = g->spare_ammo;
    st->reload_left_sec = 0.0f;
    st->reload_stage = st->reload_phase = 0;
    st->refill_part = 0.0f;
}

void pg_still(pg_state *st) {
    memset(st->kick_deg, 0, sizeof(st->kick_deg));
    memset(st->kick_vel, 0, sizeof(st->kick_vel));
    memset(st->cam_deg, 0, sizeof(st->cam_deg));
    st->drift_sec = 0.0f;
}

float pg_holster(pg_state *st) {
    const float drawn = st->swap_sec > 0.0f ? 0.0f : pg_data(st)->holster_sec;
    st->reload_left_sec = 0.0f; /* reload_stage stays: the next reload carries on from it */
    st->burst_left = 0;
    st->press_sec = 0.0f;
    st->zoom = 0.0f;
    st->lowered = 0.0f;
    st->heat = 0.0f;
    st->string_shots = 0;
    st->speedup_at_sec = 0.0f;
    st->charge = 0.0f;
    st->spread_kick_deg = st->spread_kick_ads_deg = 0.0f;
    pg_still(st);
    return drawn;
}

void pg_deploy(pg_state *st, float delay_sec) {
    st->swap_sec = (delay_sec > 0.0f ? delay_sec : 0.0f) + pg_data(st)->deploy_sec;
    if (pg_data(st)->rechamber_sec <= 0.0f) st->cooldown_sec = 0.0f; /* an open bolt still has to be closed */
}

int pg_step(pg_state *st, const pg_input *input, pg_output *out) {
    memset(out, 0, sizeof(*out));
    out->reload_frac = -1.0f;
    out->move_scale = 1.0f;
    if (!isfinite(input->dt_sec) || input->dt_sec <= 0.0f) return 0;

    const pg_gun *g = pg_data(st);
    follow_data(st, g);
    pg_input in = *input;
    if (in.unlimited) {
        if (st->reload_left_sec > 0.0f) out->events |= PG_EV_RELOAD_DONE;
        pg_refill(st);
    }
    if (!isfinite(in.speed_mps) || in.speed_mps < 0.0f) in.speed_mps = 0.0f;
    if (!isfinite(in.roll_cut)) in.roll_cut = 0.0f;

    const float total = fminf(in.dt_sec, PG_MAX_DT);
    const float cam_start[2] = {st->cam_deg[0], st->cam_deg[1]};
    float perm[2] = {0.0f, 0.0f};
    float now = 0.0f;

    /* A trigger let go starts a new string, except in the middle of a burst */
    if ((!in.fire_held || in.fire_pressed || st->reload_left_sec > 0.0f) && st->burst_left == 0) {
        st->string_shots = 0;
        if (g->speedup_cooldown_sec <= 0.0f) st->speedup_at_sec = 0.0f;
    }
    /* A shot breaks off loading shell by shell */
    if (in.fire_pressed && by_shell(g) && st->reload_left_sec > 0.0f && st->ammo > 0) {
        st->reload_left_sec = 0.0f;
        st->reload_phase = 0;
        in.reload_pressed = 0;
    }
    if (in.fire_pressed && st->reload_left_sec <= 0.0f) st->press_sec = PRESS_BUFFER_SEC;
    if (in.reload_pressed && st->reload_left_sec <= 0.0f && st->swap_sec <= 0.0f &&
        st->burst_left == 0 && pg_can_reload(st)) start_reload(st, g, out);

    for (;;) {
        /* 1. Fire everything that is due at this moment */
        const int charges = g->charge_sec > 0.0f, charged = charges && st->charge >= 1.0f;
        const int trigger = charges ? in.fire_held : st->press_sec > 0.0f || (g->fire_mode == PG_FIRE_AUTO && in.fire_held);
        const int wants = (charges ? charged && (!in.fire_held || g->charge_fires_itself) : trigger) || st->burst_left > 0;
        const int allowed = (!g->needs_aim || st->zoom >= 1.0f) && (!g->needs_lock || in.locked);
        const int can_act = st->swap_sec <= 0.0f && st->reload_left_sec <= 0.0f && st->cooldown_sec <= 0.0f;
        if (can_act && st->burst_left == 0 && st->ammo < g->ammo_min_to_fire && pg_can_reload(st)) {
            start_reload(st, g, out);
        } else if (can_act && wants && allowed && enough_ammo(g, st) && (st->lowered <= 0.0f || g->fires_sprinting)) {
            if (st->burst_left == 0) {
                const int rounds = in.volley > 1 ? in.volley : g->burst_count;
                st->burst_left = st->burst_size = rounds > 1 ? rounds : 0;
            }
            fire_one(st, g, &in, now, cam_start, perm, out);
        }
        if (total - now <= TIME_EPS) break;

        /* 2. Walk to the next moment something can happen */
        float h = fminf(total - now, MAX_PIECE_SEC);
        if (st->cooldown_sec > 0.0f)    h = fminf(h, st->cooldown_sec);
        if (st->swap_sec > 0.0f)        h = fminf(h, st->swap_sec);
        if (st->reload_left_sec > 0.0f) h = fminf(h, st->reload_left_sec);

        const int busy = trigger || st->burst_left > 0;
        if (g->needs_aim && st->zoom < 1.0f && in.aim_held && st->swap_sec <= 0.0f) h = fminf(h, fmaxf((1.0f - st->zoom) * g->zoom_in_sec, TIME_EPS));
        const int down = in.sprinting && (!busy || g->fires_sprinting) && !in.aim_held;
        if (!down && st->lowered > 0.0f) h = fminf(h, st->lowered * g->raise_sec);
        const int charging = charges && in.fire_held && enough_ammo(g, st) && st->swap_sec <= 0.0f && st->reload_left_sec <= 0.0f &&
                             st->cooldown_sec <= 0.0f && (st->lowered <= 0.0f || g->fires_sprinting);
        if (charging && st->charge < 1.0f) h = fminf(h, (1.0f - st->charge) * g->charge_sec);
        h = fmaxf(h, TIME_EPS);

        if (charging) {
            st->charge_idle_sec = 0.0f;
            if (st->charge < 1.0f) {
                st->charge += h / g->charge_sec;
                if (st->charge >= 1.0f - 1e-5f) {
                    st->charge = 1.0f;
                    out->events |= PG_EV_CHARGED;
                }
            }
        } else if (st->charge > 0.0f) {
            const float wait = clampf(g->charge_drain_delay_sec - st->charge_idle_sec, 0.0f, h);
            st->charge_idle_sec += h;
            st->charge = g->charge_drain_sec > 0.0f ? fmaxf(0.0f, st->charge - (h - wait) / g->charge_drain_sec) : 0.0f;
        }
        if (g->fire_rate_max_per_sec > 0.0f) {
            if (trigger && st->string_shots > 0 && st->reload_left_sec <= 0.0f) st->speedup_at_sec = fminf(st->speedup_at_sec + h, g->speedup_sec);
            else st->speedup_at_sec = g->speedup_cooldown_sec > 0.0f ? fmaxf(0.0f, st->speedup_at_sec - h * g->speedup_sec / g->speedup_cooldown_sec) : 0.0f;
        }
        if (g->refill_per_sec > 0.0f && st->ammo > 0 && st->ammo < g->clip_size) {
            const float wait = clampf(g->refill_delay_sec - st->refill_idle_sec, 0.0f, h);
            st->refill_idle_sec += h;
            st->refill_part += (h - wait) * g->refill_per_sec;
            while (st->refill_part >= 1.0f - 1e-4f && st->ammo < g->clip_size) {
                st->ammo++;
                st->refill_part = fmaxf(0.0f, st->refill_part - 1.0f);
            }
            if (st->ammo >= g->clip_size) st->refill_part = 0.0f;
        }

        st->cooldown_sec = tickf(st->cooldown_sec, h);
        if (st->swap_sec > 0.0f) {
            st->swap_sec = tickf(st->swap_sec, h);
            if (st->swap_sec <= 0.0f) out->events |= PG_EV_READY;
        }
        step_reload(st, g, h, out);

        /* A pull made while the gun is still coming up waits for it */
        if (st->lowered <= 0.0f || g->fires_sprinting) st->press_sec = tickf(st->press_sec, h);
        st->lowered = down ? fminf(1.0f, st->lowered + h / g->lower_sec)
                           : fmaxf(0.0f, st->lowered - (h + TIME_EPS) / g->raise_sec);

        const int zooming = in.aim_held && st->swap_sec <= 0.0f;
        st->zoom = clampf(st->zoom + (zooming ? h / g->zoom_in_sec : -h / g->zoom_out_sec), 0.0f, 1.0f);

        st->crouch = clampf(st->crouch + (in.crouched ? h : -h) / PG_CROUCH_SEC, 0.0f, 1.0f);
        st->off_ground = clampf(st->off_ground + (off_ground(&in) ? h : -h) / PG_CROUCH_SEC, 0.0f, 1.0f);
        st->drift_sec += h;

        const float turn = STANCE_DEG_PER_SEC * h;
        st->spread_base_deg += clampf(rest_cone(g, st, &in) - st->spread_base_deg, -turn, turn);
        const float cone_wait = clampf(g->spread_decay_delay_sec - st->spread_idle_sec, 0.0f, h);
        st->spread_idle_sec += h;
        const float close = g->spread_decay_per_sec * (h - cone_wait);
        st->spread_kick_deg = fmaxf(0.0f, st->spread_kick_deg - close);
        st->spread_kick_ads_deg = fmaxf(0.0f, st->spread_kick_ads_deg - close);
        const float heat_wait = clampf(g->heat_decay_delay_sec - st->heat_idle_sec, 0.0f, h);
        st->heat_idle_sec += h;
        st->heat = fmaxf(0.0f, st->heat - g->heat_decay_per_sec * (h - heat_wait));

        springs_step(st, g, h);
        now += h;
    }

    const float share = gun_share(g, st);
    const float model = share * mixf(g->gun_model_scale_hip, g->gun_model_scale_ads, st->zoom);
    camera_part(g, st, &in, st->cam_deg);
    for (int i = 0; i < 2; ++i) {
        out->cam_delta_deg[i] = st->cam_deg[i] - cam_start[i] + perm[i];
        out->gun_deg[i] = share * st->kick_deg[i];
        out->model_deg[i] = model * st->kick_deg[i];
    }
    out->cam_roll_deg = st->kick_deg[2] * (1.0f - clampf(in.roll_cut, 0.0f, 1.0f));
    out->model_deg[2] = -out->cam_roll_deg;
    out->spread_deg = cone_now(st);
    out->zoom_frac = st->zoom;
    out->move_scale = mixf(1.0f, g->ads_move_scale, st->zoom);
    out->blocks_sprint = in.aim_held || (!g->fires_sprinting && (in.fire_held || st->press_sec > 0.0f || st->burst_left > 0));
    if (st->reload_left_sec > 0.0f) {
        float full = st->reload_empty ? g->reload_empty_sec : g->reload_sec, left = st->reload_left_sec;
        if (by_shell(g)) {
            /* As if the whole magazine had been empty, so the bar never jumps back */
            const float rounds = (float)(g->clip_size - 1), missing = (float)(g->clip_size - st->ammo - (st->reload_phase < 2));
            if (st->reload_phase < 2) left += fmaxf(0.0f, missing) * g->reload_round_sec + g->reload_end_sec;
            full += rounds * g->reload_round_sec + g->reload_end_sec;
        }
        out->reload_frac = clampf(1.0f - left / full, 0.0f, 1.0f);
    }
    out->charge_frac = st->charge;
    out->speedup_frac = speedup(g, st);
    out->bolt_frac = -1.0f;
    if (g->rechamber_sec > 0.0f && st->cooldown_sec > 0.0f && st->ammo > 0 && st->reload_left_sec <= 0.0f)
        out->bolt_frac = clampf(1.0f - st->cooldown_sec / (1.0f / g->fire_rate_per_sec + g->rechamber_sec), 0.0f, 1.0f);
    if (g->refill_per_sec > 0.0f) out->heat_frac = clampf(1.0f - ((float)st->ammo + st->refill_part) / (float)g->clip_size, 0.0f, 1.0f);
    return 1;
}

float pg_damage(const pg_gun *g, float distance_m, int headshot) {
    const float d = isfinite(distance_m) && distance_m > 0.0f ? distance_m / PG_METERS_PER_UNIT : 0.0f;
    float dmg;
    if (d <= g->near_u)           dmg = g->damage_near;
    else if (d < g->far_u && g->inverse_u > 0.0f) dmg = clampf(g->damage_near * g->inverse_u / d, fminf(g->damage_far, g->damage_near), g->damage_near);
    else if (d < g->far_u)        dmg = mixf(g->damage_near, g->damage_far, (d - g->near_u) / (g->far_u - g->near_u));
    else if (g->very_far_u <= g->far_u) dmg = g->damage_far;
    else dmg = mixf(g->damage_far, g->damage_very_far,
                    clampf((d - g->far_u) / (g->very_far_u - g->far_u), 0.0f, 1.0f));
    dmg = floorf(dmg + 1e-3f); /* whole points only, before the headshot bonus */
    return headshot && distance_m <= pg_headshot_range_m(g) ? dmg * g->headshot_scale : dmg;
}

float pg_armour_damage(const pg_gun *g, float distance_m) {
    const float d = isfinite(distance_m) && distance_m > 0.0f ? distance_m / PG_METERS_PER_UNIT : 0.0f;
    if (g->far_u <= g->near_u) return d <= g->near_u ? g->armour_near : g->armour_far;
    return floorf(mixf(g->armour_near, g->armour_far, clampf((d - g->near_u) / (g->far_u - g->near_u), 0.0f, 1.0f)) + 1e-3f);
}

float pg_headshot_range_m(const pg_gun *g) {
    if (g->bolt_speed_u > 0.0f) return g->far_u * PG_METERS_PER_UNIT; /* bolts: the second distance, even where there is a third */
    return fmaxf(g->far_u, g->very_far_u) * PG_METERS_PER_UNIT;
}

int pg_shot_bolts(const pg_gun *g, const pg_shot *shot, pg_bolt out[PG_MAX_BOLTS]) {
    if (g->bolt_speed_u <= 0.0f) return 0;
    const int count = g->bolts < 1 ? 1 : (g->bolts > PG_MAX_BOLTS ? PG_MAX_BOLTS : g->bolts);
    const float k = mixf(g->pattern_hip, g->pattern_ads, shot->zoom);
    pg_state r;
    memset(&r, 0, sizeof(r));
    r.rng = shot->seed;
    for (int i = 0; i < count; ++i) {
        out[i].right = g->bolt_at[i][0] * k;
        out[i].up = g->bolt_at[i][1] * k;
        out[i].faint = (int)(g->faint_bolts >> i & 1u);
        out[i].life_sec = mixf(g->bolt_life_sec[0], g->bolt_life_sec[1], rnd01(&r));
        if (shot->zoom > 0.8f) out[i].life_sec *= g->bolt_life_ads_scale;
    }
    return count;
}

float pg_cone_half_deg(const pg_gun *g, float spread_deg) { return clampf(0.5f * spread_deg * g->cone_scale, 0.0f, 89.0f); }

float pg_cone_range_m(const pg_gun *g) { return g->far_u * PG_METERS_PER_UNIT; }

float pg_cone_damage(const pg_gun *g, float distance_m, int squarely, int headshot) {
    return pg_damage(g, distance_m + (squarely ? 0.0f : g->cone_graze_u * PG_METERS_PER_UNIT), headshot);
}

float pg_zoom_magnification(const pg_gun *g) {
    return tanf(PG_BASE_FOV_DEG * PI_F / 360.0f) / tanf(g->zoom_fov_deg * PI_F / 360.0f);
}

float pg_sustained_rate(const pg_gun *g) {
    if (g->fire_mode != PG_FIRE_BURST) {
        const float top = g->fire_rate_max_per_sec > 0.0f ? g->fire_rate_max_per_sec : g->fire_rate_per_sec;
        const float extra = g->rechamber_sec + g->charge_sec;
        return extra > 0.0f ? 1.0f / (1.0f / top + extra) : top;
    }
    const float cycle = (float)(g->burst_count - 1) / g->fire_rate_per_sec +
                        fmaxf(g->burst_delay_sec, 1.0f / g->fire_rate_per_sec) + g->charge_sec;
    return (float)g->burst_count / cycle;
}

int pg_gun_from_key(const char *key) {
    if (!key) return -1;
    for (int i = 0; i < PG_GUN_COUNT; ++i)
        if (strcmp(key, pg_gun_get(i)->key) == 0) return i;
    return -1;
}
