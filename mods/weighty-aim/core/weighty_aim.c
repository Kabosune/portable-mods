/*
 * weighty_aim.c - Pure-C11 stick response, look acceleration, curve graph data, and GyroWiki gyro aim.
 */

#include "weighty_aim.h"

#include <math.h>
#include <string.h>

#define WA_GYRO_CALIB_SECONDS   1.0f  /* Calibrate Now averaging window */
#define WA_GYRO_STILL_WINDOW    1.0f  /* Auto-calibrate averaging window */
#define WA_GYRO_STILL_DEG       2.0f  /* Max per-axis deviation from the window mean (deg/s) */
#define WA_GYRO_STILL_MAX_DRIFT 10.0f /* Window mean above this is real motion, not drift (deg/s) */
#define WA_GYRO_STILL_GRAV_DOT  0.9997f /* Gravity must stay within ~1.4 deg of the window start */
#define WA_GYRO_RECAL_MAX_DELTA 0.3f  /* Once calibrated, a window may move the bias by <= this (deg/s) */
#define WA_GYRO_RECAL_CONFIRM   5     /* ...or by more only after this many agreeing windows (~5 s) */
#define WA_GYRO_YAW_RELAX       1.41f
#define WA_BOOST_RELEASE_SEC  0.1f

static float wa_clampf(float v, float lo, float hi) {
    if (!isfinite(v)) {
        return lo;
    }
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static float wa_finite_or(float v, float fallback) {
    return isfinite(v) ? v : fallback;
}

static void wa_effective_deadzones(const wa_stick_cfg_t* cfg, float* out_inner, float* out_outer) {
    float inner = wa_clampf(cfg->inner_deadzone, 0.0f, 0.40f);
    float outer = wa_clampf(cfg->outer_deadzone, 0.10f, 1.00f);
    if (outer < inner + 0.05f) {
        outer = inner + 0.05f;
        if (outer > 1.0f) {
            outer = 1.0f;
        }
    }
    *out_inner = inner;
    *out_outer = outer;
}

static float wa_effective_anti_deadzone(const wa_stick_cfg_t* cfg) {
    if (cfg->curve == WA_CURVE_CLASSIC) {
        return 0.0f;
    }
    return wa_clampf(cfg->anti_deadzone, 0.0f, 0.40f);
}

const char* wa_curve_name(wa_curve_t curve) {
    switch (curve) {
    case WA_CURVE_CLASSIC:  return "Classic";
    case WA_CURVE_LINEAR:   return "Linear";
    case WA_CURVE_BALANCED: return "Balanced";
    case WA_CURVE_STEADY:   return "Steady";
    case WA_CURVE_CUSTOM1:  return "Custom 1";
    case WA_CURVE_CUSTOM2:  return "Custom 2";
    case WA_CURVE_CUSTOM3:  return "Custom 3";
    case WA_CURVE_GLIDE_PRECISE:    return "Glide Precise";
    case WA_CURVE_GLIDE:            return "Glide";
    case WA_CURVE_GLIDE_BALANCED:   return "Glide Balanced";
    case WA_CURVE_GLIDE_RESPONSIVE: return "Glide Responsive";
    default:                return "Classic";
    }
}

const char* wa_boost_mode_name(wa_boost_mode_t mode) {
    switch (mode) {
    case WA_BOOST_OFF:     return "Off";
    case WA_BOOST_INSTANT: return "Instant";
    case WA_BOOST_RAMPED:  return "Ramped";
    default:               return "Off";
    }
}

const char* wa_gyro_mode_name(wa_gyro_mode_t mode) {
    switch (mode) {
    case WA_GYRO_OFF:    return "Off";
    case WA_GYRO_ALWAYS: return "Always On";
    case WA_GYRO_AIMING: return "While Aiming";
    default:             return "Off";
    }
}

const char* wa_gyro_space_name(wa_gyro_space_t space) {
    switch (space) {
    case WA_GYRO_SPACE_PLAYER:     return "Player (Auto)";
    case WA_GYRO_SPACE_LOCAL:      return "Local (Yaw)";
    case WA_GYRO_SPACE_LOCAL_ROLL: return "Local (Roll)";
    case WA_GYRO_SPACE_LOCAL_BOTH: return "Local (Yaw + Roll)";
    case WA_GYRO_SPACE_WORLD:      return "World";
    default:                       return "Player (Auto)";
    }
}

const char* wa_gyro_button_mode_name(wa_gyro_button_mode_t mode) {
    switch (mode) {
    case WA_GYRO_BUTTON_ALWAYS_ON:      return "Always On";
    case WA_GYRO_BUTTON_OFF_WHILE_HELD: return "Off While Held";
    case WA_GYRO_BUTTON_ON_WHILE_HELD:  return "On While Held";
    case WA_GYRO_BUTTON_TOGGLE:         return "Toggle";
    default:                            return "Always On";
    }
}

const char* wa_gyro_accel_preset_name(wa_gyro_accel_preset_t preset) {
    switch (preset) {
    case WA_GYRO_ACCEL_NONE:     return "None";
    case WA_GYRO_ACCEL_LOW:      return "Low";
    case WA_GYRO_ACCEL_STANDARD: return "Standard";
    case WA_GYRO_ACCEL_HIGH:     return "High";
    case WA_GYRO_ACCEL_CUSTOM:   return "Custom";
    default:                     return "None";
    }
}

void wa_gyro_sanitize_accel(wa_gyro_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    cfg->sensitivity_fast = wa_clampf(cfg->sensitivity_fast, 0.0f, 40.0f);
    cfg->accel_threshold = wa_clampf(cfg->accel_threshold, WA_GYRO_ACCEL_MIN_SPAN, 500.0f);
    cfg->accel_start = wa_clampf(cfg->accel_start, 0.0f, cfg->accel_threshold - WA_GYRO_ACCEL_MIN_SPAN);
}

int wa_gyro_accel_curve(const wa_gyro_cfg_t* cfg, float* slow, float* fast, float* start, float* full) {
    float s = cfg ? wa_clampf(cfg->sensitivity, 0.0f, 20.0f) : 1.0f;
    float f = s;
    float a = 0.0f;
    float b = WA_GYRO_ACCEL_PRESET_FULL;
    int on = 1;

    switch (cfg ? cfg->accel_preset : WA_GYRO_ACCEL_NONE) {
    case WA_GYRO_ACCEL_LOW:      f = s * 1.5f; break;
    case WA_GYRO_ACCEL_STANDARD: f = s * 2.0f; break;
    case WA_GYRO_ACCEL_HIGH:     f = s * 3.0f; break;
    case WA_GYRO_ACCEL_CUSTOM: {
        wa_gyro_cfg_t c = *cfg;
        wa_gyro_sanitize_accel(&c);
        f = c.sensitivity_fast;
        a = c.accel_start;
        b = c.accel_threshold;
        break;
    }
    case WA_GYRO_ACCEL_NONE:
    default:
        on = 0;
        break;
    }

    if (slow)  *slow = s;
    if (fast)  *fast = f;
    if (start) *start = a;
    if (full)  *full = b;
    return on;
}

void wa_gyro_set_accel_preset(wa_gyro_cfg_t* cfg, wa_gyro_accel_preset_t preset) {
    if (!cfg) {
        return;
    }
    if (preset < 0 || preset >= WA_GYRO_ACCEL_COUNT) {
        preset = WA_GYRO_ACCEL_NONE;
    }
    if (preset == WA_GYRO_ACCEL_CUSTOM && cfg->accel_preset != WA_GYRO_ACCEL_CUSTOM) {
        float slow, fast, start, full;
        if (wa_gyro_accel_curve(cfg, &slow, &fast, &start, &full)) {
            cfg->sensitivity_fast = fast;
            cfg->accel_start = start;
            cfg->accel_threshold = full;
        } else {
            cfg->sensitivity_fast = slow * 2.0f;
            cfg->accel_start = 0.0f;
            cfg->accel_threshold = WA_GYRO_ACCEL_PRESET_FULL;
        }
        wa_gyro_sanitize_accel(cfg);
    }
    cfg->accel_preset = preset;
}

int wa_gyro_has_gravity(const wa_gyro_state_t* state) {
    if (!state) {
        return 0;
    }
    return (state->grav[0] != 0.0f || state->grav[1] != 0.0f || state->grav[2] != 0.0f) ? 1 : 0;
}

int wa_is_custom_curve(wa_curve_t curve) {
    return curve >= WA_CURVE_CUSTOM1 && curve <= WA_CURVE_CUSTOM3;
}

void wa_stick_cfg_defaults(wa_stick_cfg_t* cfg) {
    /* Custom slots start from Glide: gentle start, quick but bounded edge */
    static const float default_bezier[4] = { 0.30f, 0.12f, 0.70f, 0.45f };
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->curve = WA_CURVE_CLASSIC;
    cfg->inner_deadzone = 0.01f;
    cfg->outer_deadzone = 0.95f;
    memcpy(cfg->bezier, default_bezier, sizeof(default_bezier));
    for (int i = 0; i < WA_NUM_CUSTOM_CURVES; ++i) {
        memcpy(cfg->bezier_profiles[i], default_bezier, sizeof(default_bezier));
    }
    cfg->last_custom_curve = 0;
    cfg->game_builtin_deadzone = 1;
    cfg->sensitivity = 1.0f;
    cfg->vertical_sens = 0.80f;
    cfg->ads_sensitivity = 0.75f;
    cfg->anti_deadzone = 0.0f;

    cfg->boost_mode = WA_BOOST_RAMPED;
    cfg->boost_amount = 2.0f;
    cfg->boost_threshold = 0.9f;
    cfg->boost_delay = 0.1f;
    cfg->boost_time = 0.25f;
    cfg->boost_vertical = 0.35f;
}

void wa_gyro_cfg_defaults(wa_gyro_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->mode = WA_GYRO_OFF;
    cfg->sensitivity = 2.5f;
    cfg->vertical = 0.75f;
    cfg->space = WA_GYRO_SPACE_PLAYER;
    cfg->button_mode = WA_GYRO_BUTTON_TOGGLE;
    cfg->invert_x = 0;
    cfg->invert_y = 0;
    cfg->invert_yaw = 0;
    cfg->invert_roll = 0;
    cfg->accel_preset = WA_GYRO_ACCEL_NONE;
    cfg->sensitivity_fast = 5.0f; /* 2x default slow sensitivity */
    cfg->accel_start = 0.0f;
    cfg->accel_threshold = WA_GYRO_ACCEL_PRESET_FULL;
    cfg->tightening = 2.5f;
    cfg->smoothing = 3.0f;
    cfg->player_relax = WA_GYRO_YAW_RELAX;
    cfg->auto_calibrate = 1;
    cfg->pause_with_stick = 0;
}

void wa_stick_state_init(wa_stick_state_t* st) {
    if (!st) {
        return;
    }
    memset(st, 0, sizeof(*st));
}

void wa_gyro_state_init(wa_gyro_state_t* st) {
    if (!st) {
        return;
    }
    memset(st, 0, sizeof(*st));
}

void wa_player_init(wa_player_t* player) {
    if (!player) {
        return;
    }
    wa_stick_cfg_defaults(&player->stick_cfg);
    wa_stick_state_init(&player->stick_state);
    wa_gyro_cfg_defaults(&player->gyro_cfg);
    wa_gyro_state_init(&player->gyro_state);
    wa_flick_cfg_defaults(&player->flick_cfg);
    wa_flick_state_init(&player->flick_state);
}

void wa_reset_stick_response(wa_stick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    wa_stick_cfg_t defaults;
    wa_stick_cfg_defaults(&defaults);

    /* Reset curve, deadzones, and sensitivity; preserve look acceleration and custom profiles */
    cfg->curve = defaults.curve;
    cfg->inner_deadzone = defaults.inner_deadzone;
    cfg->outer_deadzone = defaults.outer_deadzone;
    cfg->sensitivity = defaults.sensitivity;
    cfg->vertical_sens = defaults.vertical_sens;
    cfg->ads_sensitivity = defaults.ads_sensitivity;
    cfg->game_builtin_deadzone = defaults.game_builtin_deadzone;
    cfg->anti_deadzone = defaults.anti_deadzone;
}

void wa_reset_boost(wa_stick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    wa_stick_cfg_t defaults;
    wa_stick_cfg_defaults(&defaults);

    cfg->boost_mode = defaults.boost_mode;
    cfg->boost_amount = defaults.boost_amount;
    cfg->boost_threshold = defaults.boost_threshold;
    cfg->boost_delay = defaults.boost_delay;
    cfg->boost_time = defaults.boost_time;
    cfg->boost_vertical = defaults.boost_vertical;
}

void wa_reset_gyro(wa_gyro_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    /* Keep current mode so resetting tuning does not switch gyro off */
    wa_gyro_mode_t mode = cfg->mode;
    wa_gyro_cfg_defaults(cfg);
    cfg->mode = mode;
}

void wa_select_curve(wa_stick_cfg_t* cfg, wa_curve_t curve) {
    if (!cfg) {
        return;
    }
    cfg->curve = curve;
    if (wa_is_custom_curve(curve)) {
        int slot = (int)(curve - WA_CURVE_CUSTOM1);
        memcpy(cfg->bezier, cfg->bezier_profiles[slot], sizeof(cfg->bezier));
        cfg->last_custom_curve = slot;
    }
}

void wa_curve_points_changed(wa_stick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    for (int i = 0; i < 4; ++i) {
        cfg->bezier[i] = wa_clampf(cfg->bezier[i], 0.0f, 1.0f);
    }
    if (!wa_is_custom_curve(cfg->curve)) {
        int slot = cfg->last_custom_curve;
        if (slot < 0 || slot >= WA_NUM_CUSTOM_CURVES) {
            slot = 0;
        }
        cfg->curve = (wa_curve_t)(WA_CURVE_CUSTOM1 + slot);
    }
    int slot = (int)(cfg->curve - WA_CURVE_CUSTOM1);
    memcpy(cfg->bezier_profiles[slot], cfg->bezier, sizeof(cfg->bezier));
    cfg->last_custom_curve = slot;
}

float wa_bezier_eval(const float pts[4], float x) {
    if (!pts) {
        return wa_clampf(x, 0.0f, 1.0f);
    }
    float target = wa_clampf(x, 0.0f, 1.0f);
    if (target <= 0.0f) {
        return 0.0f;
    }
    if (target >= 1.0f) {
        return 1.0f;
    }
    float x1 = wa_clampf(pts[0], 0.0f, 1.0f);
    float y1 = wa_clampf(pts[1], 0.0f, 1.0f);
    float x2 = wa_clampf(pts[2], 0.0f, 1.0f);
    float y2 = wa_clampf(pts[3], 0.0f, 1.0f);

    /* Solve x(t) = target for t with Newton-Raphson inside a bracket [lo, hi] that shrinks every
     * step. x(t) is non-decreasing for control x in [0, 1], so the bracket always holds the root.
     * When the slope is flat (x1 = 0 near t = 0, x2 = 1 near t = 1) or a Newton step would leave
     * the bracket, take a bisection step instead. Usually converges in 3-5 iterations. */
    const float ax = 1.0f + 3.0f * x1 - 3.0f * x2; /* x(t) = ((ax t + bx) t + cx) t */
    const float bx = 3.0f * x2 - 6.0f * x1;
    const float cx = 3.0f * x1;

    float lo = 0.0f;
    float hi = 1.0f;
    float t = target;

    for (int i = 0; i < 32; ++i) {
        float f = ((ax * t + bx) * t + cx) * t - target;
        if (f == 0.0f) {
            break;
        }
        if (f < 0.0f) {
            lo = t;
        } else {
            hi = t;
        }
        float dxdt = (3.0f * ax * t + 2.0f * bx) * t + cx;
        float next;
        if (dxdt > 1e-6f) {
            next = t - f / dxdt;
            if (!(next > lo && next < hi)) {
                next = 0.5f * (lo + hi);
            }
        } else {
            next = 0.5f * (lo + hi);
        }
        float step = fabsf(next - t);
        t = next;
        if (step < 1e-7f || hi - lo < 1e-7f) {
            break;
        }
    }

    float u = 1.0f - t;
    return 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t;
}

/* Bezier control points of the active curve (built-in preset or custom slot), or NULL when the
 * curve is not a Bezier (Linear, Steady). Classic and unknown values fall back to Balanced, the
 * same as wa_eval_curve_unit has always done for them. */
static const float* wa_curve_bezier_points(const wa_stick_cfg_t* cfg) {
    static const float balanced_bezier[4]         = { 0.16f, 0.00f, 1.00f, 0.84f };
    static const float glide_precise_bezier[4]    = { 0.40f, 0.16f, 0.70f, 0.40f };
    static const float glide_bezier[4]            = { 0.30f, 0.12f, 0.70f, 0.45f };
    static const float glide_balanced_bezier[4]   = { 0.22f, 0.08f, 0.81f, 0.60f };
    static const float glide_responsive_bezier[4] = { 0.25f, 0.15f, 0.70f, 0.60f };
    switch (cfg->curve) {
    case WA_CURVE_LINEAR:
    case WA_CURVE_STEADY:
        return NULL;
    case WA_CURVE_CUSTOM1:
    case WA_CURVE_CUSTOM2:
    case WA_CURVE_CUSTOM3:
        return cfg->bezier;
    case WA_CURVE_GLIDE_PRECISE:    return glide_precise_bezier;
    case WA_CURVE_GLIDE:            return glide_bezier;
    case WA_CURVE_GLIDE_BALANCED:   return glide_balanced_bezier;
    case WA_CURVE_GLIDE_RESPONSIVE: return glide_responsive_bezier;
    case WA_CURVE_BALANCED:
    default:
        return balanced_bezier;
    }
}

static float wa_eval_curve_unit(const wa_stick_cfg_t* cfg, float n) {
    switch (cfg->curve) {
    case WA_CURVE_LINEAR:
        return n;
    case WA_CURVE_STEADY:
        return n * sqrtf(n);
    default:
        return wa_bezier_eval(wa_curve_bezier_points(cfg), n);
    }
}

/* Curve output in [0, 1] for normalized deflection n, with the anti-deadzone applied:
 * 0 inside the inner deadzone (n <= 0), ad + (1 - ad) * curve(n) past it. */
static float wa_eval_response_unit(const wa_stick_cfg_t* cfg, float n) {
    if (n <= 0.0f) {
        return 0.0f;
    }
    float ad = wa_effective_anti_deadzone(cfg);
    float c = wa_eval_curve_unit(cfg, n);
    return (ad > 0.0f) ? ad + (1.0f - ad) * c : c;
}

/* Slope readout for wa_curve_graph_t (see the header for the exact definitions) */
static void wa_curve_slopes(const wa_stick_cfg_t* cfg, wa_curve_graph_t* g) {
    if (cfg->curve == WA_CURVE_CLASSIC) {
        return; /* all 0, no warnings */
    }
    if (cfg->curve == WA_CURVE_LINEAR) {
        g->start_slope = 1.0f;
        g->end_slope = 1.0f;
        g->peak_slope = 1.0f;
        return;
    }
    if (cfg->curve == WA_CURVE_STEADY) {
        g->start_slope = 0.0f; /* d/dn n^1.5 = 1.5 * sqrt(n) */
        g->end_slope = 1.5f;
        g->peak_slope = 1.5f;
        g->warn_dead_start = 1;
        return;
    }

    const float* pts = wa_curve_bezier_points(cfg);
    float x1 = wa_clampf(pts[0], 0.0f, 1.0f);
    float y1 = wa_clampf(pts[1], 0.0f, 1.0f);
    float x2 = wa_clampf(pts[2], 0.0f, 1.0f);
    float y2 = wa_clampf(pts[3], 0.0f, 1.0f);

    /* Start tangent points at P1, or at P2 when P1 sits on the (0,0) anchor */
    float sx = x1, sy = y1;
    if (sx <= 0.0f && sy <= 0.0f) {
        sx = x2;
        sy = y2;
    }
    if (sx > 0.0f) {
        g->start_slope = sy / sx;
    } else {
        g->start_slope = (sy > 0.0f) ? WA_SLOPE_INFINITE : 1.0f;
    }

    /* End tangent comes from P2, or from P1 when P2 sits on the (1,1) anchor */
    float ex = 1.0f - x2, ey = 1.0f - y2;
    if (ex <= 0.0f && ey <= 0.0f) {
        ex = 1.0f - x1;
        ey = 1.0f - y1;
    }
    if (ex > 0.0f) {
        g->end_slope = ey / ex;
    } else {
        g->end_slope = (ey > 0.0f) ? WA_SLOPE_INFINITE : 1.0f;
    }
    if (g->start_slope > WA_SLOPE_INFINITE) {
        g->start_slope = WA_SLOPE_INFINITE;
    }
    if (g->end_slope > WA_SLOPE_INFINITE) {
        g->end_slope = WA_SLOPE_INFINITE;
    }

    enum { STEPS = 256 };
    float prev = 0.0f;
    float peak = 0.0f;
    for (int i = 1; i <= STEPS; ++i) {
        float n = (float)i / (float)STEPS;
        float y = wa_bezier_eval(pts, n);
        float s = (y - prev) * (float)STEPS;
        if (s > peak) {
            peak = s;
        }
        prev = y;
    }
    g->peak_slope = peak;

    g->warn_dead_start = (g->start_slope < WA_SLOPE_DEAD_START) ? 1 : 0;
    g->warn_steep_edge = (g->end_slope > WA_SLOPE_STEEP_EDGE || x2 >= 1.0f) ? 1 : 0;
}

float wa_curve_output(const wa_stick_cfg_t* cfg, float deflection) {
    if (!cfg) {
        return 0.0f;
    }
    float d = wa_clampf(deflection, 0.0f, 1.0f);
    float sens = wa_clampf(cfg->sensitivity, 0.25f, 2.5f);

    if (cfg->curve == WA_CURVE_CLASSIC) {
        return d * sens;
    }

    float lo, hi;
    wa_effective_deadzones(cfg, &lo, &hi);
    float n = wa_clampf((d - lo) / (hi - lo), 0.0f, 1.0f);
    return wa_eval_response_unit(cfg, n) * sens;
}

int wa_game_builtin_deadzone_wanted(const wa_stick_cfg_t* cfg, int force_original_aim) {
    if (force_original_aim) {
        return 1;
    }
    if (!cfg) {
        return 1;
    }
    return cfg->game_builtin_deadzone != 0 ? 1 : 0;
}

static void wa_apply_boost(
    const wa_stick_cfg_t* cfg,
    wa_stick_state_t*     st,
    float                 deflection,
    float                 dt_sec,
    float                 out[2])
{
    if (cfg->boost_mode == WA_BOOST_OFF) {
        st->boost_held = 0.0f;
        st->boost_level = 0.0f;
        return;
    }

    float thresh = wa_clampf(cfg->boost_threshold, 0.3f, 1.0f);
    if (deflection >= thresh - 0.0001f) {
        float goal = 1.0f;
        st->boost_held += dt_sec;

        if (cfg->boost_mode == WA_BOOST_RAMPED) {
            float delay = wa_clampf(cfg->boost_delay, 0.0f, 5.0f);
            float ramp_time = wa_clampf(cfg->boost_time, 0.01f, 5.0f);
            goal = wa_clampf((st->boost_held - delay) / ramp_time, 0.0f, 1.0f);
            goal = goal * goal * (3.0f - 2.0f * goal); /* smoothstep */
        }

        if (goal > st->boost_level) {
            st->boost_level = goal;
        }
    } else {
        st->boost_held = 0.0f;
        st->boost_level = wa_clampf(st->boost_level - dt_sec / WA_BOOST_RELEASE_SEC, 0.0f, 1.0f);
    }

    float amount = wa_clampf(cfg->boost_amount, 1.0f, 4.0f);
    float extra = (amount - 1.0f) * st->boost_level;
    float vert_share = wa_clampf(cfg->boost_vertical, 0.0f, 1.0f);

    out[0] *= 1.0f + extra;
    out[1] *= 1.0f + extra * vert_share;
}

void wa_process_stick(
    const wa_stick_cfg_t* cfg,
    wa_stick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 dt_sec,
    int                   force_original_aim,
    float                 out_rate[2])
{
    if (!out_rate) {
        return;
    }
    out_rate[0] = 0.0f;
    out_rate[1] = 0.0f;

    if (!cfg || !state) {
        return;
    }
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) {
        /* Paused: return zero output and preserve state */
        return;
    }

    float rx = wa_finite_or(stick_x, 0.0f);
    float ry = wa_finite_or(stick_y, 0.0f);

    if (force_original_aim) {
        /* 1:1 unmodded pass-through without mutating saved settings */
        state->boost_held = 0.0f;
        state->boost_level = 0.0f;
        out_rate[0] = rx;
        out_rate[1] = ry;
        return;
    }

    float sens = wa_clampf(cfg->sensitivity, 0.25f, 2.5f);
    float vert = wa_clampf(cfg->vertical_sens, 0.25f, 2.0f);
    float mag = hypotf(rx, ry);

    if (cfg->curve == WA_CURVE_CLASSIC) {
        out_rate[0] = rx * sens;
        out_rate[1] = ry * sens * vert;
        wa_apply_boost(cfg, state, wa_clampf(mag, 0.0f, 1.0f), dt_sec, out_rate);
        return;
    }

    if (mag < 1e-4f) {
        out_rate[0] = 0.0f;
        out_rate[1] = 0.0f;
        wa_apply_boost(cfg, state, 0.0f, dt_sec, out_rate);
        return;
    }

    float lo, hi;
    wa_effective_deadzones(cfg, &lo, &hi);
    float n = wa_clampf((mag - lo) / (hi - lo), 0.0f, 1.0f);
    float o = wa_eval_response_unit(cfg, n) * sens;

    out_rate[0] = (rx / mag) * o;
    out_rate[1] = (ry / mag) * o * vert;
    wa_apply_boost(cfg, state, n, dt_sec, out_rate);
}

float wa_stick_ads_multiplier(const wa_stick_cfg_t* cfg, float ads_amount) {
    if (!cfg) {
        return 1.0f;
    }
    const float ads = wa_clampf(wa_finite_or(cfg->ads_sensitivity, 1.0f), 0.10f, 2.00f);
    const float a = wa_clampf(wa_finite_or(ads_amount, 0.0f), 0.0f, 1.0f);
    return 1.0f + (ads - 1.0f) * a;
}

void wa_process_stick_ads(
    const wa_stick_cfg_t* cfg,
    wa_stick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 ads_amount,
    float                 dt_sec,
    int                   force_original_aim,
    float                 out_rate[2])
{
    wa_process_stick(cfg, state, stick_x, stick_y, dt_sec, force_original_aim, out_rate);
    if (!out_rate || force_original_aim) {
        return;
    }
    const float m = wa_stick_ads_multiplier(cfg, ads_amount);
    out_rate[0] *= m;
    out_rate[1] *= m;
}

void wa_build_curve_graph(
    const wa_stick_cfg_t* cfg,
    float                 current_stick_mag,
    int                   sample_count,
    wa_curve_graph_t*     out_graph)
{
    if (!cfg || !out_graph) {
        return;
    }
    memset(out_graph, 0, sizeof(*out_graph));

    if (sample_count < 2) {
        sample_count = 2;
    } else if (sample_count > WA_GRAPH_MAX_SAMPLES) {
        sample_count = WA_GRAPH_MAX_SAMPLES;
    }

    float sens = wa_clampf(cfg->sensitivity, 0.25f, 2.5f);
    float y_max = (sens > 1.0f) ? sens : 1.0f;
    int classic = (cfg->curve == WA_CURVE_CLASSIC);

    float lo = 0.0f;
    float hi = 1.0f;
    if (!classic) {
        wa_effective_deadzones(cfg, &lo, &hi);
    }

    out_graph->y_max = y_max;
    out_graph->inner_deadzone_x = lo;
    out_graph->outer_deadzone_x = hi;
    out_graph->grid_ticks[0] = 0.25f;
    out_graph->grid_ticks[1] = 0.50f;
    out_graph->grid_ticks[2] = 0.75f;
    out_graph->sample_count = sample_count;

    for (int i = 0; i < sample_count; ++i) {
        float x = (float)i / (float)(sample_count - 1);
        float raw = wa_curve_output(cfg, x);
        out_graph->curve_raw[i] = raw;
        out_graph->curve_norm[i] = wa_clampf(raw / y_max, 0.0f, 1.0f);
        out_graph->linear_norm[i] = wa_clampf(x / y_max, 0.0f, 1.0f);
    }

    /* Anti-deadzone: the curve starts at (inner, ad) and the Bezier is scaled into [ad, 1] */
    float ad = wa_effective_anti_deadzone(cfg);
    out_graph->anti_deadzone_y = wa_clampf(ad * sens / y_max, 0.0f, 1.0f);

    if (wa_is_custom_curve(cfg->curve)) {
        float cy1 = ad + (1.0f - ad) * wa_clampf(cfg->bezier[1], 0.0f, 1.0f);
        float cy2 = ad + (1.0f - ad) * wa_clampf(cfg->bezier[3], 0.0f, 1.0f);
        out_graph->has_custom_handles = 1;
        out_graph->anchor0[0] = lo;
        out_graph->anchor0[1] = out_graph->anti_deadzone_y;
        out_graph->control1[0] = lo + wa_clampf(cfg->bezier[0], 0.0f, 1.0f) * (hi - lo);
        out_graph->control1[1] = wa_clampf(cy1 * sens / y_max, 0.0f, 1.0f);
        out_graph->control2[0] = lo + wa_clampf(cfg->bezier[2], 0.0f, 1.0f) * (hi - lo);
        out_graph->control2[1] = wa_clampf(cy2 * sens / y_max, 0.0f, 1.0f);
        out_graph->anchor1[0] = hi;
        out_graph->anchor1[1] = wa_clampf(sens / y_max, 0.0f, 1.0f);
    }

    wa_curve_slopes(cfg, out_graph);

    float live = wa_clampf(current_stick_mag, 0.0f, 1.0f);
    if (live > 0.02f) {
        out_graph->has_live_marker = 1;
        out_graph->live_x = live;
        out_graph->live_y = wa_clampf(wa_curve_output(cfg, live) / y_max, 0.0f, 1.0f);
    }
}

void wa_gyro_start_calibration(wa_gyro_state_t* state) {
    if (!state) {
        return;
    }
    state->calib_time = WA_GYRO_CALIB_SECONDS;
    state->calib_sum[0] = 0.0f;
    state->calib_sum[1] = 0.0f;
    state->calib_sum[2] = 0.0f;
    state->calib_count = 0;
}

wa_gyro_status_t wa_gyro_status(const wa_gyro_state_t* state) {
    if (!state || !state->available) {
        return WA_GYRO_STATUS_NOT_FOUND;
    }
    if (state->calib_time > 0.0f) {
        return WA_GYRO_STATUS_CALIBRATING;
    }
    return state->calibrated ? WA_GYRO_STATUS_READY : WA_GYRO_STATUS_UNCALIBRATED;
}

const char* wa_gyro_status_text(const wa_gyro_state_t* state) {
    switch (wa_gyro_status(state)) {
    case WA_GYRO_STATUS_NOT_FOUND:
        return "No gyro found on this controller";
    case WA_GYRO_STATUS_CALIBRATING:
        return "Calibrating... keep the controller still";
    case WA_GYRO_STATUS_READY:
        return "Gyro ready (calibrated)";
    case WA_GYRO_STATUS_UNCALIBRATED:
    default:
        return "Gyro found - calibrate for best results";
    }
}

int wa_gyro_toggle_active(const wa_gyro_state_t* state) {
    if (!state) {
        return 0;
    }
    return state->button_toggled_off ? 0 : 1;
}

void wa_gyro_set_toggle(wa_gyro_state_t* state, int active) {
    if (!state) {
        return;
    }
    state->button_toggled_off = active ? 0 : 1;
}

static int wa_gyro_sample(
    const wa_gyro_cfg_t*    cfg,
    wa_gyro_state_t*        st,
    const wa_gyro_sensor_t* sensor,
    float                   dt_sec,
    float                   out_rate[3])
{
    if (!sensor || !sensor->available) {
        st->available = 0;
        return 0;
    }

    st->available = 1;

    float raw[3] = {
        wa_finite_or(sensor->gyro_deg_s[0], 0.0f),
        wa_finite_or(sensor->gyro_deg_s[1], 0.0f),
        wa_finite_or(sensor->gyro_deg_s[2], 0.0f)
    };
    float accel[3] = {
        wa_finite_or(sensor->accel[0], 0.0f),
        wa_finite_or(sensor->accel[1], 0.0f),
        wa_finite_or(sensor->accel[2], 0.0f)
    };

    /* Smoothed gravity vector (tau = 0.1 s) for Player space */
    float alen = sqrtf(accel[0] * accel[0] + accel[1] * accel[1] + accel[2] * accel[2]);
    if (alen > 0.1f) {
        float k = 1.0f - expf(-dt_sec / 0.1f);
        for (int i = 0; i < 3; ++i) {
            st->grav[i] += (accel[i] / alen - st->grav[i]) * k;
        }
    }

    /* Manual calibration: average raw gyro over 1.5 s */
    if (st->calib_time > 0.0f) {
        for (int i = 0; i < 3; ++i) {
            st->calib_sum[i] += raw[i];
        }
        st->calib_count++;
        st->calib_time -= dt_sec;

        if (st->calib_time <= 0.0f) {
            st->calib_time = 0.0f;
            if (st->calib_count > 0) {
                for (int i = 0; i < 3; ++i) {
                    st->bias[i] = st->calib_sum[i] / (float)st->calib_count;
                }
                st->calibrated = 1;
                st->recal_count = 0;
            }
        }
    } else if (cfg->auto_calibrate) {
        /* Auto-Calibrate When Still: average a ~1 s window of samples that stay within
         * 2 deg/s of the window mean (and, with an accelerometer, keep gravity steady).
         * A full window replaces the bias with its average, then a new window starts. */
        int still = 1;
        if (st->still_count > 0) {
            for (int i = 0; i < 3; ++i) {
                float mean = st->still_sum[i] / (float)st->still_count;
                if (fabsf(raw[i] - mean) >= WA_GYRO_STILL_DEG) {
                    still = 0;
                }
            }
            if (wa_gyro_has_gravity(st) &&
                (st->still_grav[0] != 0.0f || st->still_grav[1] != 0.0f || st->still_grav[2] != 0.0f)) {
                float g = st->grav[0] * st->still_grav[0] + st->grav[1] * st->still_grav[1] + st->grav[2] * st->still_grav[2];
                float gl = sqrtf(st->grav[0] * st->grav[0] + st->grav[1] * st->grav[1] + st->grav[2] * st->grav[2]);
                float sl = sqrtf(st->still_grav[0] * st->still_grav[0] + st->still_grav[1] * st->still_grav[1] +
                                 st->still_grav[2] * st->still_grav[2]);
                if (gl > 1e-4f && sl > 1e-4f && g / (gl * sl) < WA_GYRO_STILL_GRAV_DOT) {
                    still = 0;
                }
            }
        }

        if (!still) {
            /* Restart the window from this sample */
            st->still_time = 0.0f;
            st->still_count = 0;
            st->still_sum[0] = st->still_sum[1] = st->still_sum[2] = 0.0f;
        }
        if (st->still_count == 0) {
            for (int i = 0; i < 3; ++i) {
                st->still_grav[i] = st->grav[i];
            }
        }
        for (int i = 0; i < 3; ++i) {
            st->still_sum[i] += raw[i];
        }
        st->still_count++;
        st->still_time += dt_sec;

        if (st->still_time >= WA_GYRO_STILL_WINDOW) {
            float mean[3];
            for (int i = 0; i < 3; ++i) {
                mean[i] = st->still_sum[i] / (float)st->still_count;
            }
            if (fabsf(mean[0]) < WA_GYRO_STILL_MAX_DRIFT &&
                fabsf(mean[1]) < WA_GYRO_STILL_MAX_DRIFT &&
                fabsf(mean[2]) < WA_GYRO_STILL_MAX_DRIFT) {
                /* A slow, steady deliberate turn (e.g. a 1-3 deg/s pan about gravity, which leaves
                 * the accelerometer unchanged) looks exactly like a still window. Once calibrated,
                 * only small bias corrections apply at once; a larger one must repeat for
                 * WA_GYRO_RECAL_CONFIRM consecutive windows, otherwise a pan would be learned as
                 * drift and pull the aim back the other way as soon as the hand stops. */
                float delta = 0.0f;
                float pend_delta = 0.0f;
                for (int i = 0; i < 3; ++i) {
                    float d = fabsf(mean[i] - st->bias[i]);
                    float p = fabsf(mean[i] - st->recal_pending[i]);
                    if (d > delta) delta = d;
                    if (p > pend_delta) pend_delta = p;
                }
                int accept = 1;
                if (st->calibrated && delta > WA_GYRO_RECAL_MAX_DELTA) {
                    if (st->recal_count > 0 && pend_delta <= WA_GYRO_RECAL_MAX_DELTA) {
                        st->recal_count++;
                    } else {
                        st->recal_count = 1;
                    }
                    for (int i = 0; i < 3; ++i) {
                        st->recal_pending[i] = mean[i];
                    }
                    accept = (st->recal_count >= WA_GYRO_RECAL_CONFIRM);
                }
                if (accept) {
                    for (int i = 0; i < 3; ++i) {
                        st->bias[i] = mean[i];
                    }
                    st->calibrated = 1;
                    st->recal_count = 0;
                }
            }
            st->still_time = 0.0f;
            st->still_count = 0;
            st->still_sum[0] = st->still_sum[1] = st->still_sum[2] = 0.0f;
        }
    }

    for (int i = 0; i < 3; ++i) {
        out_rate[i] = raw[i] - st->bias[i];
    }
    return 1;
}

void wa_gyro_menu_tick(
    const wa_gyro_cfg_t*    cfg,
    wa_gyro_state_t*        state,
    const wa_gyro_sensor_t* sensor,
    float                   real_dt_sec)
{
    if (!cfg || !state) {
        return;
    }
    float dt = real_dt_sec;
    if (!isfinite(dt) || dt <= 0.0f || dt > 0.25f) {
        dt = 1.0f / 60.0f;
    }
    float rate[3];
    (void)wa_gyro_sample(cfg, state, sensor, dt, rate);
}

void wa_process_gyro(
    const wa_gyro_cfg_t*    cfg,
    wa_gyro_state_t*        state,
    const wa_gyro_sensor_t* sensor,
    int                     aiming,
    int                     stick_moving,
    int                     button_held,
    float                   dt_sec,
    int                     force_original_aim,
    float                   out_deg[2])
{
    if (!out_deg) {
        return;
    }
    out_deg[0] = 0.0f;
    out_deg[1] = 0.0f;

    if (!cfg || !state) {
        return;
    }
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) {
        /* Paused: return zero output and preserve state */
        return;
    }

    const int held_now = button_held ? 1 : 0;
    const int rising_edge = held_now && !state->button_prev_held;
    state->button_prev_held = held_now;

    if (force_original_aim || cfg->mode == WA_GYRO_OFF) {
        state->smooth[0] = 0.0f;
        state->smooth[1] = 0.0f;
        return;
    }

    if (cfg->button_mode == WA_GYRO_BUTTON_TOGGLE && rising_edge) {
        state->button_toggled_off = state->button_toggled_off ? 0 : 1;
    }

    float rate[3];
    if (!wa_gyro_sample(cfg, state, sensor, dt_sec, rate)) {
        state->smooth[0] = 0.0f;
        state->smooth[1] = 0.0f;
        return;
    }

    int button_blocks = 0;
    if (cfg->button_mode == WA_GYRO_BUTTON_OFF_WHILE_HELD) {
        button_blocks = held_now;
    } else if (cfg->button_mode == WA_GYRO_BUTTON_ON_WHILE_HELD) {
        button_blocks = held_now ? 0 : 1;
    } else if (cfg->button_mode == WA_GYRO_BUTTON_TOGGLE) {
        button_blocks = state->button_toggled_off ? 1 : 0;
    }

    if (state->calib_time > 0.0f ||
        (cfg->mode == WA_GYRO_AIMING && !aiming) ||
        (cfg->pause_with_stick && stick_moving) ||
        button_blocks) {
        state->smooth[0] = 0.0f;
        state->smooth[1] = 0.0f;
        return;
    }

    /* Per-axis yaw/roll inversion is applied to the source axes (after bias
     * removal) so it composes with every Gyro Space mapping below. Pitch
     * inversion (invert_y) is applied at the output stage. */
    if (cfg->invert_yaw)  rate[1] = -rate[1];
    if (cfg->invert_roll) rate[2] = -rate[2];

    /* Pitch is always the controller's local pitch */
    float pitch = rate[0];
    float yaw = rate[1];

    switch (cfg->space) {
    case WA_GYRO_SPACE_LOCAL:
        /* Controller's local yaw axis only */
        yaw = rate[1];
        break;
    case WA_GYRO_SPACE_LOCAL_ROLL:
        /* Controller's local roll axis only (steering-wheel) */
        yaw = rate[2];
        break;
    case WA_GYRO_SPACE_LOCAL_BOTH: {
        /* Combined local yaw + roll: full sensitivity on either axis, clamped to true speed */
        float sum = rate[1] + rate[2];
        float len = hypotf(rate[1], rate[2]);
        float mag = fabsf(sum);
        float clamped = (mag < len) ? mag : len;
        if (sum > 0.0f) {
            yaw = clamped;
        } else if (sum < 0.0f) {
            yaw = -clamped;
        } else {
            yaw = 0.0f;
        }
        break;
    }
    case WA_GYRO_SPACE_WORLD:
        if (wa_gyro_has_gravity(state)) {
            /* World: yaw about world up (smoothed gravity, accel points up at rest),
             * pitch about the controller's X axis projected onto the horizontal plane. */
            float g0 = state->grav[0], g1 = state->grav[1], g2 = state->grav[2];
            float glen = sqrtf(g0 * g0 + g1 * g1 + g2 * g2);
            if (glen > 1e-4f) {
                g0 /= glen;
                g1 /= glen;
                g2 /= glen;
                yaw = rate[0] * g0 + rate[1] * g1 + rate[2] * g2;

                float px = 1.0f - g0 * g0;
                float py = -g0 * g1;
                float pz = -g0 * g2;
                float plen = sqrtf(px * px + py * py + pz * pz);
                if (plen > 1e-3f) {
                    pitch = (rate[0] * px + rate[1] * py + rate[2] * pz) / plen;
                }
                break;
            }
        }
        /* No gravity estimate yet (no accelerometer): fall back to Player */
        /* fall through */
    case WA_GYRO_SPACE_PLAYER:
    default:
        if (wa_gyro_has_gravity(state)) {
            float world_yaw = rate[1] * state->grav[1] + rate[2] * state->grav[2];
            float len = hypotf(rate[1], rate[2]);
            float mag = fabsf(world_yaw) * wa_clampf(cfg->player_relax, 1.0f, 2.0f);
            float clamped = (mag < len) ? mag : len;
            if (world_yaw > 0.0f) {
                yaw = clamped;
            } else if (world_yaw < 0.0f) {
                yaw = -clamped;
            } else {
                yaw = 0.0f;
            }
        }
        break;
    }

    float speed = hypotf(yaw, pitch);

    /* (a) Tightening: linear scale down below threshold (no hard cutoff) */
    float tightening = wa_clampf(cfg->tightening, 0.0f, 30.0f);
    if (tightening > 0.0f && speed < tightening) {
        float k = speed / tightening;
        yaw *= k;
        pitch *= k;
    }

    /* (b) GyroWiki soft-tiered smoothing with one threshold T (lower tier = T/2):
     * direct weight w = clamp((speed - T/2) / (T - T/2), 0, 1);
     * output = input * w + smoothed(input * (1 - w))  -> fully smoothed below T/2, direct at/above T */
    float smoothing = wa_clampf(cfg->smoothing, 0.0f, 30.0f);
    if (smoothing > 0.0f) {
        float half = smoothing * 0.5f;
        float direct = wa_clampf((speed - half) / half, 0.0f, 1.0f);
        float k = 1.0f - expf(-dt_sec / 0.1f); /* ~0.1 s averaging window */

        state->smooth[0] += (yaw * (1.0f - direct) - state->smooth[0]) * k;
        state->smooth[1] += (pitch * (1.0f - direct) - state->smooth[1]) * k;

        yaw = yaw * direct + state->smooth[0];
        pitch = pitch * direct + state->smooth[1];
    }

    /* (c) Acceleration (JibbSmart): sensitivity = lerp(slow, fast, t) where
     * t = clamp((speed - Start At) / (Full At - Start At), 0, 1), speed = |(yaw, pitch)| */
    float sens, fast, start, full;
    if (wa_gyro_accel_curve(cfg, &sens, &fast, &start, &full)) {
        float t = wa_clampf((speed - start) / (full - start), 0.0f, 1.0f);
        sens = sens + (fast - sens) * t;
    }

    /* (d) Output degrees: +yaw = right (SDL +y is left), +pitch = up */
    float vert = wa_clampf(cfg->vertical, 0.0f, 2.0f);
    float inv_x = cfg->invert_x ? -1.0f : 1.0f;
    float inv_y = cfg->invert_y ? -1.0f : 1.0f;

    out_deg[0] = -yaw * sens * dt_sec * inv_x;
    out_deg[1] = pitch * sens * vert * dt_sec * inv_y;
}

/* ---- Flick Stick (JibbSmart, GyroWiki "Good Gyro Controls Part 2: The Flick Stick") ---- */

#define WA_PI          3.14159265358979323846f
#define WA_TWO_PI      6.28318530717958647692f
#define WA_RAD_TO_DEG  57.2957795130823208768f

const char* wa_flick_snap_name(wa_flick_snap_t snap) {
    switch (snap) {
    case WA_FLICK_SNAP_NONE: return "None";
    case WA_FLICK_SNAP_4WAY: return "4-Way";
    case WA_FLICK_SNAP_8WAY: return "8-Way";
    default:                 return "None";
    }
}

void wa_flick_cfg_defaults(wa_flick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->enabled = 0;
    cfg->threshold = 0.9f;
    cfg->flick_time = 0.1f;
    cfg->turn_smooth = 0.1f;
    cfg->snap = WA_FLICK_SNAP_NONE;
}

void wa_flick_state_init(wa_flick_state_t* st) {
    if (!st) {
        return;
    }
    memset(st, 0, sizeof(*st));
}

void wa_reset_flick(wa_flick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    /* Keep the on/off switch so resetting tuning does not toggle flick stick */
    int enabled = cfg->enabled;
    wa_flick_cfg_defaults(cfg);
    cfg->enabled = enabled;
}

float wa_flick_stick_angle(float stick_x, float stick_y) {
    float x = wa_finite_or(stick_x, 0.0f);
    float y = wa_finite_or(stick_y, 0.0f);
    if (x == 0.0f && y == 0.0f) {
        return 0.0f;
    }
    /* From up/forward, clockwise positive: right = +pi/2, left = -pi/2, down = pi */
    return atan2f(x, y);
}

float wa_flick_wrap_pi(float angle_rad) {
    if (!isfinite(angle_rad)) {
        return 0.0f;
    }
    float r = fmodf(angle_rad + WA_PI, WA_TWO_PI);
    if (r < 0.0f) {
        r += WA_TWO_PI;
    }
    r -= WA_PI;
    if (r >= WA_PI) {
        r -= WA_TWO_PI; /* float rounding can land exactly on +pi */
    }
    return r;
}

float wa_flick_ease_out(float t) {
    float c = wa_clampf(t, 0.0f, 1.0f);
    float flipped = 1.0f - c;
    return 1.0f - flipped * flipped;
}

float wa_flick_snap_angle(wa_flick_snap_t snap, float angle_rad) {
    float step;
    switch (snap) {
    case WA_FLICK_SNAP_4WAY: step = WA_PI * 0.5f;  break;
    case WA_FLICK_SNAP_8WAY: step = WA_PI * 0.25f; break;
    case WA_FLICK_SNAP_NONE:
    default:
        return angle_rad;
    }
    return roundf(angle_rad / step) * step;
}

int wa_flick_is_flicking(const wa_flick_state_t* state) {
    return (state && state->flicking) ? 1 : 0;
}

static void wa_flick_clear_smoothing(wa_flick_state_t* st) {
    memset(st->smooth_buf, 0, sizeof(st->smooth_buf));
    st->smooth_index = 0;
}

/* GyroWiki soft-tiered smoothing of the per-frame stick angle change. The threshold is a
 * rate referenced to a 60 Hz frame (rad per 1/60 s) so behaviour does not change with fps.
 * Below threshold/2 the change is fully smoothed (buffer average), above threshold it is
 * applied directly, linear blend between. Total displacement matches the input. */
static float wa_flick_tiered_turn(const wa_flick_cfg_t* cfg, wa_flick_state_t* st, float input, float dt_sec) {
    float thr = wa_clampf(cfg->turn_smooth, 0.0f, 0.5f);
    if (thr <= 0.0f) {
        return input;
    }
    float thr2 = thr * (dt_sec / WA_FLICK_REF_DT);
    float thr1 = thr2 * 0.5f;
    float direct = wa_clampf((fabsf(input) - thr1) / (thr2 - thr1), 0.0f, 1.0f);

    st->smooth_index = (st->smooth_index + 1) % WA_FLICK_SMOOTH_SAMPLES;
    st->smooth_buf[st->smooth_index] = input * (1.0f - direct);
    float sum = 0.0f;
    for (int i = 0; i < WA_FLICK_SMOOTH_SAMPLES; ++i) {
        sum += st->smooth_buf[i];
    }
    return input * direct + sum / (float)WA_FLICK_SMOOTH_SAMPLES;
}

float wa_process_flick(
    const wa_flick_cfg_t* cfg,
    wa_flick_state_t*     state,
    float                 stick_x,
    float                 stick_y,
    float                 dt_sec,
    int                   force_original_aim)
{
    if (!cfg || !state) {
        return 0.0f;
    }
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) {
        /* Paused: return zero output and preserve state */
        return 0.0f;
    }
    if (!cfg->enabled || force_original_aim) {
        wa_flick_state_init(state);
        return 0.0f;
    }

    float x = wa_finite_or(stick_x, 0.0f);
    float y = wa_finite_or(stick_y, 0.0f);
    float mag = hypotf(x, y);
    float thr = wa_clampf(cfg->threshold, 0.5f, 1.0f);
    float flick_time = wa_clampf(cfg->flick_time, 0.0f, 0.5f);
    float result = 0.0f;

    if (!state->engaged) {
        if (mag >= thr) {
            /* Flick start (stick crossed the threshold from inside) */
            if (state->flicking && flick_time > 0.0f) {
                /* Finish the unfinished flick at once so every flick lands exactly */
                result += (1.0f - wa_flick_ease_out(state->flick_elapsed / flick_time)) * state->flick_size;
            }
            float angle = wa_flick_stick_angle(x, y);
            state->flick_size = wa_flick_snap_angle(cfg->snap, angle);
            state->flick_elapsed = 0.0f;
            state->flicking = 1;
            state->engaged = 1;
            state->last_angle = angle;
            wa_flick_clear_smoothing(state);
        }
    } else if (mag < thr - WA_FLICK_RELEASE_MARGIN) {
        /* Release: drop any smoothed remainder rather than turning after the stick let go */
        state->engaged = 0;
        wa_flick_clear_smoothing(state);
    } else {
        /* Turn: follow the change in stick angle, shortest way round */
        float angle = wa_flick_stick_angle(x, y);
        float change = wa_flick_wrap_pi(angle - state->last_angle);
        state->last_angle = angle;
        result += wa_flick_tiered_turn(cfg, state, change, dt_sec);
    }

    /* Advance the flick: ease-out deltas telescope to exactly flick_size */
    if (state->flicking) {
        if (flick_time <= 0.0f) {
            result += state->flick_size;
            state->flicking = 0;
            state->flick_elapsed = 0.0f;
        } else {
            float last = state->flick_elapsed;
            float now = last + dt_sec;
            if (now > flick_time) {
                now = flick_time;
            }
            state->flick_elapsed = now;
            result += (wa_flick_ease_out(now / flick_time) - wa_flick_ease_out(last / flick_time)) * state->flick_size;
            if (now >= flick_time) {
                state->flicking = 0;
            }
        }
    }

    return result * WA_RAD_TO_DEG;
}
