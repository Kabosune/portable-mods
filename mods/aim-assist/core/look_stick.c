#include "look_stick.h"

#include <math.h>

#define MAX_DT 0.25f
#define EXTRA_PUSH 0.99f /* game: the extra speed needs at least this much push */

/* Game data */
static const ls_speed kHip[LS_LEVELS] = {
    {50.0f, 50.0f, 60.0f, 0.0f, 0.05f, 0.5f, 20.0f},
    {80.0f, 50.0f, 150.0f, 120.0f, 0.0f, 0.3f, 30.0f},
    {160.0f, 120.0f, 220.0f, 0.0f, 0.0f, 0.33f, 50.0f},
    {240.0f, 200.0f, 220.0f, 0.0f, 0.0f, 0.3f, 55.0f},
    {380.0f, 240.0f, 0.0f, 0.0f, 0.0f, 0.0f, 60.0f},
    {450.0f, 300.0f, 0.0f, 0.0f, 0.0f, 0.0f, 60.0f},
    {500.0f, 500.0f, 0.0f, 0.0f, 0.0f, 0.0f, 60.0f},
};
static const ls_speed kAimed[LS_LEVELS] = {
    {35.0f, 35.0f, 20.0f, 0.0f, 0.05f, 0.5f, 20.0f},
    {60.0f, 50.0f, 35.0f, 35.0f, 0.0f, 0.5f, 20.0f},
    {110.0f, 75.0f, 30.0f, 30.0f, 0.25f, 1.0f, 30.0f},
    {150.0f, 80.0f, 0.0f, 0.0f, 0.0f, 0.0f, 35.0f},
    {200.0f, 90.0f, 0.0f, 0.0f, 0.0f, 0.0f, 50.0f},
    {450.0f, 300.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f},
    {500.0f, 500.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f},
};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void ls_defaults(ls_cfg *cfg) {
    cfg->level = LS_DEFAULT_LEVEL;
    cfg->deadzone = 0.075f; /* game data, default deadzone setting for most controllers */
    cfg->full = 0.98f;      /* the game uses 0.96 to 0.99, by controller */
}

const ls_speed *ls_speed_of(int level, int aiming) {
    level = level < 0 ? 0 : (level >= LS_LEVELS ? LS_LEVELS - 1 : level);
    return aiming ? &kAimed[level] : &kHip[level];
}

/* Integral of the extra speed's build-up from 0 to t (t in ramps): straight pieces through 0.3 -> 0.15, 0.6 -> 0.4, 1 -> 1 */
static float built_up(float t) {
    static const float at[4] = {0.0f, 0.3f, 0.6f, 1.0f}, v[4] = {0.0f, 0.15f, 0.4f, 1.0f};
    float sum = 0.0f;
    if (t <= 0.0f) return 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float x = clampf(t, at[i], at[i + 1]) - at[i];
        sum += x * (v[i] + 0.5f * x * (v[i + 1] - v[i]) / (at[i + 1] - at[i]));
    }
    return sum + fmaxf(0.0f, t - 1.0f);
}

void ls_step(const ls_cfg *cfg, ls_state *st, float x, float y, float dt_sec, int aiming, int target_held,
             float base_deg[2], float extra_deg[2]) {
    for (int i = 0; i < 2; ++i) base_deg[i] = extra_deg[i] = 0.0f;
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) return;
    if (!isfinite(x) || !isfinite(y)) x = y = 0.0f;
    const float dt = fminf(dt_sec, MAX_DT), push = hypotf(x, y);
    const float dz = isfinite(cfg->deadzone) ? clampf(cfg->deadzone, 0.0f, 0.9f) : 0.0f;
    const float full = isfinite(cfg->full) ? clampf(cfg->full, dz + 0.01f, 1.0f) : 1.0f;
    const ls_speed *s = ls_speed_of(cfg->level, aiming);
    if (st->aiming != (aiming != 0)) {
        st->aiming = aiming != 0;
        st->full_sec = 0.0f; /* another row, another build-up */
    }
    if (push < EXTRA_PUSH || target_held) st->full_sec = 0.0f;
    if (push <= dz) return;

    const float dir[2] = {x / push, y / push};
    const float m = push >= full ? 1.0f : (push - dz) / (1.0f - dz);
    base_deg[0] = dir[0] * m * m * s->yaw * dt;
    base_deg[1] = dir[1] * m * m * s->pitch * dt;
    if (push < EXTRA_PUSH || target_held) return;

    const float from = st->full_sec - s->extra_delay_sec, to = from + dt;
    st->full_sec = fminf(st->full_sec + dt, 1e3f);
    const float sec = s->extra_ramp_sec > 0.0f ? (built_up(to / s->extra_ramp_sec) - built_up(from / s->extra_ramp_sec)) * s->extra_ramp_sec
                                               : clampf(to, 0.0f, dt);
    extra_deg[0] = dir[0] * s->extra_yaw * sec;
    extra_deg[1] = dir[1] * s->extra_pitch * sec;
}
