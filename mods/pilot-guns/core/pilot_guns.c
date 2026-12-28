#include "pilot_guns.h"

#include <math.h>
#include <string.h>

/* A soft kick is a push: kick degrees * soft scale * this = degrees per second. */
#define SOFT_KICK_PER_SEC 20.0f
/* A trigger pull this early still counts once the gun can fire. */
#define PRESS_BUFFER_SEC  0.08f
/* How fast the resting cone follows a stance change (exponential, per second). */
#define STANCE_RATE       14.0f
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

/* -amount..amount, leaving out the middle -exclude..exclude */
static float rnd_signed(pg_state *st, float amount, float exclude) {
    const float r = rnd01(st) * 2.0f - 1.0f;
    const float mag = mixf(fabsf(exclude), fabsf(amount), fabsf(r));
    return r < 0.0f ? -mag : mag;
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
    for (int i = 0; i < 3; ++i) {
        const float k = mixf(g->spring_hip[i].constant, g->spring_ads[i].constant, st->zoom);
        const float c = mixf(g->spring_hip[i].damping, g->spring_ads[i].damping, st->zoom);
        spring_step(&st->cam_deg[i], &st->cam_vel[i], k, c, dt);
        spring_step(&st->gun_deg[i], &st->gun_vel[i], k, c, dt);
    }
}

/* ---- Spread ---- */
static int stance_index(const pg_input *in) {
    return (in->airborne || in->wallrunning) ? 2 : (in->crouched ? 1 : 0);
}

static float hip_cone(const pg_gun *g, const pg_state *st, const pg_input *in) {
    if (in->wallrunning) return g->spread_wallrun_deg >= 0.0f ? g->spread_wallrun_deg : g->spread_air_deg;
    if (in->airborne) return g->spread_air_deg;
    if (in->crouched) return g->spread_crouch_deg;
    const float run = clampf(in->speed_mps / (PG_RUN_SPEED_U * PG_METERS_PER_UNIT), 0.0f, 1.0f);
    return mixf(mixf(g->spread_stand_deg, g->spread_run_deg, run), g->spread_sprint_deg, st->lowered);
}

static float cone_now(const pg_gun *g, const pg_state *st) {
    return mixf(st->spread_base_deg, g->spread_ads_deg, st->zoom) + st->spread_kick_deg;
}

/* ---- Firing ---- */
static float kick_scale(const pg_gun *g, const pg_state *st, const pg_input *in) {
    float hip, ads;
    if (st->heat <= 0.0f) {
        hip = g->scale_first_hip;
        ads = g->scale_first_ads;
    } else {
        const float t = clampf((st->heat - g->heat_start) / fmaxf(1e-6f, g->heat_end - g->heat_start), 0.0f, 1.0f);
        hip = mixf(g->scale_min_hip, g->scale_max_hip, t);
        ads = mixf(g->scale_min_ads, g->scale_max_ads, t);
    }
    const float run = clampf(in->speed_mps / (PG_RUN_SPEED_U * PG_METERS_PER_UNIT), 0.0f, 1.0f);
    float s = mixf(hip, ads, st->zoom) * mixf(1.0f, g->scale_move, run);
    if (in->airborne || in->wallrunning) s *= mixf(1.0f, g->scale_air_ads, st->zoom);
    else if (in->crouched)               s *= g->scale_duck;
    return s;
}

static void fire_one(pg_state *st, const pg_gun *g, const pg_input *in, float time_sec,
                     const float cam_start[2], float perm[2], pg_output *out) {
    const float cone = cone_now(g, st);
    if (out->shot_count < PG_MAX_SHOTS) {
        /* Uniform over the disc */
        const float r = 0.5f * cone * sqrtf(rnd01(st));
        const float a = 2.0f * PI_F * rnd01(st);
        pg_shot *s = &out->shots[out->shot_count++];
        s->time_sec = time_sec;
        s->offset_deg[0] = st->cam_deg[0] - cam_start[0] + perm[0] + st->gun_deg[0] + r * sinf(a);
        s->offset_deg[1] = st->cam_deg[1] - cam_start[1] + perm[1] + st->gun_deg[1] + r * cosf(a);
        s->spread_deg = cone;
        s->burst_index = g->fire_mode == PG_FIRE_BURST ? g->burst_count - st->burst_left : 0;
    }

    /* The bullet leaves first, then the gun kicks */
    const float scale = in->recoil_off ? 0.0f : kick_scale(g, st, in);
    const float share = mixf(g->gun_fraction_hip, g->gun_fraction_ads, st->zoom);
    const float roll_side = rnd01(st) < 0.5f ? -1.0f : 1.0f;
    const float kick[3] = {
        scale * (g->kick_pitch_deg + rnd_signed(st, g->kick_pitch_random_deg, 0.0f)),
        scale * (g->kick_yaw_deg + rnd_signed(st, g->kick_yaw_random_deg, g->kick_yaw_exclude_deg)),
        scale * (g->kick_roll_deg + roll_side * mixf(g->kick_roll_min_deg, g->kick_roll_max_deg, rnd01(st))),
    };
    const float soft[3] = {g->kick_pitch_soft, g->kick_yaw_soft, g->kick_roll_soft};
    const float hard[3] = {g->kick_pitch_hard, g->kick_yaw_hard, g->kick_roll_hard * PG_FEEL_HARD_ROLL_SCALE};
    for (int i = 0; i < 3; ++i) {
        st->cam_deg[i] += (1.0f - share) * kick[i] * hard[i];
        st->cam_vel[i] += (1.0f - share) * kick[i] * soft[i] * SOFT_KICK_PER_SEC;
        st->gun_deg[i] += share * kick[i] * hard[i];
        st->gun_vel[i] += share * kick[i] * soft[i] * SOFT_KICK_PER_SEC;
    }
    perm[0] += scale * (g->perm_pitch_deg + rnd_signed(st, g->perm_pitch_random_deg, 0.0f));
    perm[1] += scale * (g->perm_yaw_deg + rnd_signed(st, g->perm_yaw_random_deg, g->perm_yaw_exclude_deg));

    const int stance = stance_index(in);
    const float grow = mixf(g->spread_kick_deg[stance], g->spread_kick_ads_deg[stance], st->zoom);
    const float most = mixf(g->spread_kick_max_deg[stance], g->spread_kick_max_ads_deg[stance], st->zoom);
    st->spread_kick_deg = fminf(st->spread_kick_deg + grow, most);
    st->spread_idle_sec = 0.0f;
    st->heat += g->heat_per_shot;
    st->heat_idle_sec = 0.0f;

    st->ammo--;
    st->total_shots++;
    st->press_sec = 0.0f;
    st->cooldown_sec = 1.0f / g->fire_rate_per_sec;
    if (g->fire_mode == PG_FIRE_BURST) {
        st->burst_left--;
        if (st->burst_left <= 0 || st->ammo <= 0) {
            st->burst_left = 0;
            st->cooldown_sec = fmaxf(st->cooldown_sec, g->burst_delay_sec);
        }
    }
    if (st->ammo <= 0) out->events |= PG_EV_EMPTY;
}

/* ---- Reload ---- */
static void start_reload(pg_state *st, const pg_gun *g, pg_output *out) {
    if (st->reload_stage == 0) st->reload_empty = st->ammo <= 0;
    const float *late = st->reload_empty ? g->reload_empty_late_sec : g->reload_late_sec;
    st->reload_left_sec = st->reload_stage > 0 ? late[st->reload_stage - 1]
                                               : (st->reload_empty ? g->reload_empty_sec : g->reload_sec);
    st->burst_left = 0;
    st->press_sec = 0.0f;
    out->events |= PG_EV_RELOAD_START;
}

static void step_reload(pg_state *st, const pg_gun *g, float dt, pg_output *out) {
    if (st->reload_left_sec <= 0.0f) return;
    const float *late = st->reload_empty ? g->reload_empty_late_sec : g->reload_late_sec;
    st->reload_left_sec = tickf(st->reload_left_sec, dt);
    while (st->reload_stage < 2 && late[st->reload_stage] > 0.0f &&
           st->reload_left_sec <= late[st->reload_stage] + TIME_EPS) st->reload_stage++;
    if (st->reload_left_sec <= 0.0f) {
        st->ammo = g->clip_size;
        st->reload_stage = 0;
        out->events |= PG_EV_RELOAD_DONE;
    }
}

/* ---- Public ---- */
void pg_init(pg_state *st, int gun, uint32_t seed) {
    memset(st, 0, sizeof(*st));
    st->gun = gun < 0 || gun >= PG_GUN_COUNT ? 0 : gun;
    st->ammo = pg_gun_get(st->gun)->clip_size;
    st->spread_base_deg = pg_gun_get(st->gun)->spread_stand_deg;
    st->rng = seed * 2654435761u ^ 0x5BD1E995u;
}

float pg_holster(pg_state *st) {
    const float drawn = st->swap_sec > 0.0f ? 0.0f : pg_gun_get(st->gun)->holster_sec;
    st->reload_left_sec = 0.0f; /* reload_stage stays: the next reload carries on from it */
    st->burst_left = 0;
    st->press_sec = 0.0f;
    st->zoom = 0.0f;
    st->lowered = 0.0f;
    st->heat = 0.0f;
    st->spread_kick_deg = 0.0f;
    memset(st->cam_deg, 0, sizeof(st->cam_deg));
    memset(st->cam_vel, 0, sizeof(st->cam_vel));
    memset(st->gun_deg, 0, sizeof(st->gun_deg));
    memset(st->gun_vel, 0, sizeof(st->gun_vel));
    return drawn;
}

void pg_deploy(pg_state *st, float delay_sec) {
    st->swap_sec = (delay_sec > 0.0f ? delay_sec : 0.0f) + pg_gun_get(st->gun)->deploy_sec;
    st->cooldown_sec = 0.0f;
}

int pg_step(pg_state *st, const pg_input *input, pg_output *out) {
    memset(out, 0, sizeof(*out));
    out->reload_frac = -1.0f;
    out->move_scale = 1.0f;
    if (!isfinite(input->dt_sec) || input->dt_sec <= 0.0f) return 0;

    const pg_gun *g = pg_gun_get(st->gun);
    pg_input in = *input;
    if (!isfinite(in.speed_mps) || in.speed_mps < 0.0f) in.speed_mps = 0.0f;

    const float total = fminf(in.dt_sec, PG_MAX_DT);
    const float cam_start[2] = {st->cam_deg[0], st->cam_deg[1]};
    float perm[2] = {0.0f, 0.0f};
    float now = 0.0f;

    if (in.fire_pressed && st->reload_left_sec <= 0.0f) st->press_sec = PRESS_BUFFER_SEC;
    if (in.reload_pressed && st->reload_left_sec <= 0.0f && st->swap_sec <= 0.0f &&
        st->burst_left == 0 && st->ammo < g->clip_size) start_reload(st, g, out);

    for (;;) {
        /* 1. Fire everything that is due at this moment */
        const int trigger = st->press_sec > 0.0f || (g->fire_mode == PG_FIRE_AUTO && in.fire_held);
        const int wants = trigger || st->burst_left > 0;
        const int can_act = st->swap_sec <= 0.0f && st->reload_left_sec <= 0.0f && st->cooldown_sec <= 0.0f;
        if (can_act && st->burst_left == 0 && st->ammo < g->ammo_min_to_fire) {
            start_reload(st, g, out);
        } else if (can_act && wants && st->lowered <= 0.0f) {
            if (g->fire_mode == PG_FIRE_BURST && st->burst_left == 0) st->burst_left = g->burst_count;
            fire_one(st, g, &in, now, cam_start, perm, out);
        }
        if (total - now <= TIME_EPS) break;

        /* 2. Walk to the next moment something can happen */
        float h = fminf(total - now, MAX_PIECE_SEC);
        if (st->cooldown_sec > 0.0f)    h = fminf(h, st->cooldown_sec);
        if (st->swap_sec > 0.0f)        h = fminf(h, st->swap_sec);
        if (st->reload_left_sec > 0.0f) h = fminf(h, st->reload_left_sec);

        const int busy = trigger || st->burst_left > 0;
        const int down = in.sprinting && !busy && !in.aim_held;
        if (!down && st->lowered > 0.0f) h = fminf(h, st->lowered * g->raise_sec);
        h = fmaxf(h, TIME_EPS);

        st->cooldown_sec = tickf(st->cooldown_sec, h);
        if (st->swap_sec > 0.0f) {
            st->swap_sec = tickf(st->swap_sec, h);
            if (st->swap_sec <= 0.0f) out->events |= PG_EV_READY;
        }
        step_reload(st, g, h, out);

        /* A pull made while the gun is still coming up waits for it */
        if (st->lowered <= 0.0f) st->press_sec = tickf(st->press_sec, h);
        st->lowered = down ? fminf(1.0f, st->lowered + h / g->lower_sec)
                           : fmaxf(0.0f, st->lowered - (h + TIME_EPS) / g->raise_sec);

        const int zooming = in.aim_held && st->swap_sec <= 0.0f;
        st->zoom = clampf(st->zoom + (zooming ? h / g->zoom_in_sec : -h / g->zoom_out_sec), 0.0f, 1.0f);

        st->spread_base_deg += (hip_cone(g, st, &in) - st->spread_base_deg) * (1.0f - expf(-STANCE_RATE * h));
        const float cone_wait = clampf(g->spread_decay_delay_sec - st->spread_idle_sec, 0.0f, h);
        st->spread_idle_sec += h;
        st->spread_kick_deg = fmaxf(0.0f, st->spread_kick_deg - g->spread_decay_per_sec * (h - cone_wait));
        const float heat_wait = clampf(g->heat_decay_delay_sec - st->heat_idle_sec, 0.0f, h);
        st->heat_idle_sec += h;
        st->heat = fmaxf(0.0f, st->heat - g->heat_decay_per_sec * (h - heat_wait));

        springs_step(st, g, h);
        now += h;
    }

    const float model = mixf(g->gun_model_scale_hip, g->gun_model_scale_ads, st->zoom);
    for (int i = 0; i < 2; ++i) {
        out->cam_delta_deg[i] = st->cam_deg[i] - cam_start[i] + perm[i];
        out->gun_deg[i] = st->gun_deg[i];
    }
    for (int i = 0; i < 3; ++i) out->model_deg[i] = st->gun_deg[i] * model;
    out->cam_roll_deg = st->cam_deg[2];
    out->spread_deg = cone_now(g, st);
    out->zoom_frac = st->zoom;
    out->move_scale = mixf(1.0f, g->ads_move_scale, st->zoom);
    out->blocks_sprint = in.aim_held || in.fire_held || st->press_sec > 0.0f || st->burst_left > 0;
    if (st->reload_left_sec > 0.0f) {
        const float full = st->reload_empty ? g->reload_empty_sec : g->reload_sec;
        out->reload_frac = clampf(1.0f - st->reload_left_sec / full, 0.0f, 1.0f);
    }
    return 1;
}

float pg_damage(const pg_gun *g, float distance_m, int headshot) {
    const float d = isfinite(distance_m) && distance_m > 0.0f ? distance_m / PG_METERS_PER_UNIT : 0.0f;
    float dmg;
    if (d <= g->near_u)           dmg = g->damage_near;
    else if (d < g->far_u)        dmg = mixf(g->damage_near, g->damage_far, (d - g->near_u) / (g->far_u - g->near_u));
    else if (g->very_far_u <= g->far_u) dmg = g->damage_far;
    else dmg = mixf(g->damage_far, g->damage_very_far,
                    clampf((d - g->far_u) / (g->very_far_u - g->far_u), 0.0f, 1.0f));
    return headshot && distance_m <= pg_headshot_range_m(g) ? dmg * g->headshot_scale : dmg;
}

float pg_headshot_range_m(const pg_gun *g) {
    return fmaxf(g->far_u, g->very_far_u) * PG_METERS_PER_UNIT;
}

float pg_zoom_magnification(const pg_gun *g) {
    return tanf(PG_BASE_FOV_DEG * PI_F / 360.0f) / tanf(g->zoom_fov_deg * PI_F / 360.0f);
}

float pg_sustained_rate(const pg_gun *g) {
    if (g->fire_mode != PG_FIRE_BURST) return g->fire_rate_per_sec;
    const float cycle = (float)(g->burst_count - 1) / g->fire_rate_per_sec +
                        fmaxf(g->burst_delay_sec, 1.0f / g->fire_rate_per_sec);
    return (float)g->burst_count / cycle;
}

int pg_gun_from_key(const char *key) {
    if (!key) return -1;
    for (int i = 0; i < PG_GUN_COUNT; ++i)
        if (strcmp(key, pg_gun_get(i)->key) == 0) return i;
    return -1;
}
