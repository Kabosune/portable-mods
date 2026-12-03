/*
 * trackpad_aim.c - Controller-trackpad relative aiming (see trackpad_aim.h).
 */

#include "trackpad_aim.h"

#include <math.h>
#include <string.h>

static float tpa_clampf(float v, float lo, float hi) {
    if (!(v >= lo)) {
        return lo; /* Also maps NaN to lo */
    }
    return v > hi ? hi : v;
}

void tpa_cfg_defaults(tpa_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->enabled           = 1;
    cfg->sens_x            = TPA_DEFAULT_SENS;
    cfg->sens_y            = TPA_DEFAULT_SENS;
    cfg->invert_y          = 0;
    cfg->accel.accel       = TPA_ACCEL_RECOMMENDED;
    cfg->accel.accel_max   = TPA_ACCEL_MAX;
    cfg->accel.threshold   = TPA_ACCEL_THRESHOLD;
    cfg->accel.exponent    = TPA_ACCEL_EXPONENT;
    cfg->accel.y_scale     = TPA_ACCEL_Y_SCALE;
    cfg->accel.speed_tau   = TPA_ACCEL_SPEED_TAU;
    cfg->smoothing         = 0.0f;
    cfg->inertia           = 0;
    cfg->friction          = TPA_INERTIA_FRICTION;
    cfg->inertia_min_speed = TPA_INERTIA_MIN_SPEED;
    cfg->single_pad_area   = TPA_AREA_WHOLE;
    cfg->multi_pad         = TPA_PAD_RIGHT;
}

static void tpa_clear_motion(tpa_ctx_t* ctx) {
    ctx->acc[0] = ctx->acc[1] = 0.0f;
    ctx->speed                = 0.0f;
    ctx->smooth[0] = ctx->smooth[1] = 0.0f;
    ctx->vel[0] = ctx->vel[1] = 0.0f;
    ctx->roll[0] = ctx->roll[1] = 0.0f;
    ctx->rolling              = 0;
    ctx->release_pending      = 0;
}

void tpa_reset(tpa_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    memset(ctx->down_mask, 0, sizeof(ctx->down_mask));
    ctx->aim_finger = -1;
    tpa_clear_motion(ctx);
    memset(&ctx->out, 0, sizeof(ctx->out));
    ctx->out.gain = 1.0f;
}

void tpa_init(tpa_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    memset(ctx, 0, sizeof(*ctx));
    tpa_cfg_defaults(&ctx->cfg);
    ctx->aspect = TPA_ASPECT_SQUARE;
    tpa_reset(ctx);
}

void tpa_set_device(tpa_ctx_t* ctx, int num_pads, float aspect) {
    if (!ctx) {
        return;
    }
    ctx->num_pads = num_pads < 0 ? 0 : (num_pads > TPA_MAX_PADS ? TPA_MAX_PADS : num_pads);
    if (!(aspect > 0.0f) || !isfinite(aspect)) {
        aspect = (ctx->num_pads == 1) ? TPA_ASPECT_DUALSHOCK : TPA_ASPECT_SQUARE;
    }
    ctx->aspect = tpa_clampf(aspect, 0.25f, 4.0f);
    tpa_reset(ctx);
}

int tpa_aim_pad(const tpa_ctx_t* ctx) {
    if (!ctx || ctx->num_pads <= 0) {
        return -1;
    }
    if (ctx->num_pads == 1) {
        return 0;
    }
    return ctx->cfg.multi_pad == TPA_PAD_LEFT ? 0 : ctx->num_pads - 1;
}

static int tpa_in_area(const tpa_ctx_t* ctx, float x) {
    if (ctx->num_pads == 1 && ctx->cfg.single_pad_area == TPA_AREA_RIGHT_HALF) {
        return x >= 0.5f;
    }
    return 1;
}

/* Adds the aim finger's travel to (x, y): x scaled to pad heights, y flipped to +up */
static void tpa_track(tpa_ctx_t* ctx, float x, float y) {
    ctx->acc[0] += (x - ctx->last[0]) * ctx->aspect;
    ctx->acc[1] -= (y - ctx->last[1]);
    ctx->last[0] = x;
    ctx->last[1] = y;
}

int tpa_touch(tpa_ctx_t* ctx, int pad, int finger, tpa_phase_t phase, float x, float y) {
    if (!ctx || pad < 0 || pad >= ctx->num_pads || finger < 0 || finger >= TPA_MAX_FINGERS) {
        return 0;
    }
    const unsigned int bit = 1u << (unsigned int)finger;
    if (phase == TPA_UP) {
        ctx->down_mask[pad] &= ~bit;
    } else {
        ctx->down_mask[pad] |= bit;
    }
    if (!isfinite(x) || !isfinite(y)) {
        if (phase == TPA_UP && pad == tpa_aim_pad(ctx) && finger == ctx->aim_finger) {
            ctx->aim_finger      = -1;
            ctx->release_pending = 1;
        }
        return 0;
    }
    x = tpa_clampf(x, 0.0f, 1.0f);
    y = tpa_clampf(y, 0.0f, 1.0f);

    if (pad != tpa_aim_pad(ctx)) {
        return 0;
    }
    switch (phase) {
    case TPA_DOWN:
        if (ctx->aim_finger == finger) {
            ctx->last[0] = x; /* Repeated DOWN: re-anchor without a jump */
            ctx->last[1] = y;
            return 1;
        }
        if (ctx->aim_finger < 0 && ctx->cfg.enabled && tpa_in_area(ctx, x)) {
            ctx->aim_finger      = finger;
            ctx->last[0]         = x;
            ctx->last[1]         = y;
            ctx->speed           = 0.0f; /* Every new swipe starts from rest */
            ctx->vel[0]          = ctx->vel[1] = 0.0f;
            ctx->roll[0]         = ctx->roll[1] = 0.0f;
            ctx->rolling         = 0; /* Catch the trackball */
            ctx->release_pending = 0;
            return 1;
        }
        return 0;
    case TPA_MOVE:
        if (finger == ctx->aim_finger) {
            tpa_track(ctx, x, y);
            return 1;
        }
        return 0;
    case TPA_UP:
        if (finger == ctx->aim_finger) {
            tpa_track(ctx, x, y);
            ctx->aim_finger      = -1;
            ctx->release_pending = 1;
            return 1;
        }
        return 0;
    }
    return 0;
}

/* Sanitized copy of the user config (UI / ini values may be anything) */
static tpa_cfg_t tpa_sanitize(const tpa_cfg_t* in) {
    tpa_cfg_t c         = *in;
    c.sens_x            = tpa_clampf(c.sens_x, 0.0f, 2000.0f);
    c.sens_y            = tpa_clampf(c.sens_y, 0.0f, 2000.0f);
    c.accel.accel       = tpa_clampf(c.accel.accel, 0.0f, 10.0f);
    c.accel.accel_max   = tpa_clampf(c.accel.accel_max, 1.0f, 10.0f);
    c.accel.threshold   = tpa_clampf(c.accel.threshold, 0.0f, 50.0f);
    c.accel.exponent    = isfinite(c.accel.exponent) ? tpa_clampf(c.accel.exponent, 0.25f, 4.0f) : 1.0f;
    c.accel.y_scale     = tpa_clampf(c.accel.y_scale, 0.0f, 1.0f);
    c.accel.speed_tau   = tpa_clampf(c.accel.speed_tau, 0.0f, 0.2f);
    c.smoothing         = tpa_clampf(c.smoothing, 0.0f, 0.25f);
    c.friction          = tpa_clampf(c.friction, 0.1f, 20.0f);
    c.inertia_min_speed = tpa_clampf(c.inertia_min_speed, 0.0f, 10000.0f);
    return c;
}

const tpa_output_t* tpa_update(tpa_ctx_t* ctx, float dt_sec) {
    tpa_output_t* out = &ctx->out;
    int           any = 0;
    for (int p = 0; p < TPA_MAX_PADS; ++p) {
        any |= ctx->down_mask[p] != 0;
    }
    out->any_down = any;
    out->touching = ctx->aim_finger >= 0;
    out->dx       = 0.0f;
    out->dy       = 0.0f;
    out->gain     = 1.0f;
    out->rolling  = ctx->rolling;
    out->speed    = ctx->speed;
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) {
        return out; /* Paused: keep accumulated travel and the roll */
    }
    if (!ctx->cfg.enabled) {
        tpa_clear_motion(ctx);
        out->rolling = 0;
        out->speed   = 0.0f;
        return out;
    }
    const tpa_cfg_t c = tpa_sanitize(&ctx->cfg);

    const float rx = isfinite(ctx->acc[0]) ? ctx->acc[0] : 0.0f;
    const float ry = isfinite(ctx->acc[1]) ? ctx->acc[1] : 0.0f;
    ctx->acc[0] = ctx->acc[1] = 0.0f;
    const float travel = sqrtf(rx * rx + ry * ry);

    float gain = 1.0f, gain_y = 1.0f;
    if (out->touching || travel > 0.0f) {
        gain = tc_accel_step(&c.accel, &ctx->speed, travel, dt_sec, &gain_y);
    } else {
        ctx->speed = 0.0f;
    }
    float d[2] = {
        rx * c.sens_x * gain,
        ry * c.sens_y * gain_y * (c.invert_y ? -1.0f : 1.0f),
    };

    /* Release-velocity estimate from the shaped (pre-smoothing) output. A lift frame with no new
     * travel (UP at the last position) keeps the estimate instead of decaying it. */
    if (out->touching || (ctx->release_pending && travel > 0.0f)) {
        const float a = 1.0f - expf(-dt_sec / TPA_INERTIA_VEL_TAU);
        ctx->vel[0] += a * (d[0] / dt_sec - ctx->vel[0]);
        ctx->vel[1] += a * (d[1] / dt_sec - ctx->vel[1]);
        if (!isfinite(ctx->vel[0]) || !isfinite(ctx->vel[1])) {
            ctx->vel[0] = ctx->vel[1] = 0.0f;
        }
    }

    /* Trackball coast: exact exponential decay, distance = v (1 - e^(-f dt)) / f */
    if (ctx->rolling) {
        if (!c.inertia || out->touching) {
            ctx->rolling = 0;
        } else {
            const float k    = expf(-c.friction * dt_sec);
            const float dist = (1.0f - k) / c.friction;
            d[0] += ctx->roll[0] * dist;
            d[1] += ctx->roll[1] * dist;
            ctx->roll[0] *= k;
            ctx->roll[1] *= k;
            if (sqrtf(ctx->roll[0] * ctx->roll[0] + ctx->roll[1] * ctx->roll[1]) < 0.1f * c.inertia_min_speed ||
                !isfinite(ctx->roll[0]) || !isfinite(ctx->roll[1])) {
                ctx->rolling = 0;
            }
        }
        if (!ctx->rolling) {
            ctx->roll[0] = ctx->roll[1] = 0.0f;
        }
    }

    /* A lifted finger starts rolling from the next frame at its release velocity */
    if (ctx->release_pending && !out->touching) {
        const float v = sqrtf(ctx->vel[0] * ctx->vel[0] + ctx->vel[1] * ctx->vel[1]);
        if (c.inertia && v >= c.inertia_min_speed && v > 0.0f) {
            ctx->roll[0] = ctx->vel[0];
            ctx->roll[1] = ctx->vel[1];
            ctx->rolling = 1;
        }
        ctx->vel[0] = ctx->vel[1] = 0.0f;
        ctx->release_pending = 0;
    }

    tc_smooth_release(ctx->smooth, c.smoothing, dt_sec, d);
    out->dx      = d[0];
    out->dy      = d[1];
    out->gain    = gain;
    out->speed   = ctx->speed;
    out->rolling = ctx->rolling;
    return out;
}
