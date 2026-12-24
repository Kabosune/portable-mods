/*
 * rope_line.c - One line between a fixed point and a moving body.
 */

#include "rope_line.h"

#include <math.h>
#include <string.h>

#define RL_EPS          1e-6f
#define RL_TAUT_SLOP    0.01f  /* Closer than this to full length counts as tight (m) */
#define RL_CATCH_START  0.05f  /* Outward speed below this needs no soft catch (m/s) */

/* Unit vector from the pivot to the body; returns the distance. */
static float rl_radial(const rl_line_t* line, const float body[3], float out[3]) {
    float d[3];
    float len;
    int i;
    for (i = 0; i < 3; ++i) {
        d[i] = body[i] - line->pivot[i];
    }
    len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < RL_EPS) {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = -1.0f;
        return 0.0f;
    }
    for (i = 0; i < 3; ++i) {
        out[i] = d[i] / len;
    }
    return len;
}

static float rl_dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float rl_approach(float value, float goal, float max_step) {
    if (value < goal) {
        return fminf(value + max_step, goal);
    }
    return fmaxf(value - max_step, goal);
}

void rl_params_defaults(rl_params_t* out) {
    if (!out) {
        return;
    }
    out->reel_speed    = 10.0f;
    out->reel_accel    = 40.0f;
    out->reel_power    = 0.25f;
    out->take_up_speed = 4.0f;
    out->catch_time    = 0.20f;
    out->catch_keep    = 0.85f;
    out->min_length    = 3.0f;
}

int rl_attach(rl_line_t* line, const float pivot[3], const float body[3]) {
    float n[3];
    float d;
    int i;
    if (!line || !pivot || !body) {
        return 0;
    }
    memset(line, 0, sizeof(*line));
    for (i = 0; i < 3; ++i) {
        if (!isfinite(pivot[i]) || !isfinite(body[i])) {
            return 0;
        }
        line->pivot[i] = pivot[i];
    }
    d = rl_radial(line, body, n);
    if (!isfinite(d) || d < 0.05f) {
        return 0;
    }
    line->active        = 1;
    line->length        = d;
    line->target_length = d;
    line->step_length   = d;
    return 1;
}

void rl_release(rl_line_t* line) {
    if (line) {
        line->active = 0;
        line->taut   = 0;
        line->rate   = 0.0f;
    }
}

void rl_reel_to(rl_line_t* line, float length) {
    if (line && line->active && isfinite(length)) {
        line->target_length = fminf(length, line->length);
    }
}

void rl_begin(rl_line_t* line, const rl_params_t* p, const float pos[3], float vel[3], float h) {
    float n[3];
    float d, out_speed, allowed, slack, soft, goal_rate, floor_len;
    int i;
    if (!line || !line->active || !(h > 0.0f)) {
        return;
    }
    line->step_length = line->length;
    line->taut = 0;
    line->pull = 0.0f;
    line->step_time = h;
    soft = fmaxf(p->catch_time, 1e-2f);
    d = rl_radial(line, pos, n);
    out_speed = rl_dot(vel, n);
    slack = fmaxf(0.0f, line->length - d);

    if (slack < RL_TAUT_SLOP && line->rate <= 0.0f && out_speed > RL_CATCH_START) {
        line->rate = out_speed; /* Already tight and moving away: pay out while it slows */
    }
    if (line->rate > 0.0f) {
        line->rate *= expf(-h / soft);
        if (line->rate < RL_CATCH_START) {
            line->rate = 0.0f;
        }
        line->length += line->rate * h;
        line->target_length = fminf(line->target_length, line->length);
    } else {
        floor_len = fmaxf(line->target_length, p->min_length);
        goal_rate = 0.0f;
        if (line->length > floor_len + 1e-3f) {
            /* Ease off near the goal so reeling ends without a tug. */
            goal_rate = -fminf(p->reel_speed, sqrtf(p->reel_accel * (line->length - floor_len)));
        }
        line->rate = rl_approach(line->rate, goal_rate, p->reel_accel * h);
        if (line->rate < 0.0f && line->length + line->rate * h < floor_len) {
            line->rate = fminf(0.0f, (floor_len - line->length) / h);
        }
        line->length += line->rate * h;
        if (slack > 0.05f && line->length > p->min_length) {
            const float gather = fminf(p->take_up_speed, 0.4f * slack / soft);
            line->length = fmaxf(fmaxf(d, p->min_length), line->length - gather * h);
            line->step_length = line->length; /* Gathering slack does no work */
        }
    }

    /* Cushion: the closer to the end of the line, the slower the body may still move away from the
       pivot. The energy taken from that motion goes into speed along the arc. */
    allowed = line->rate + slack / soft;
    if (out_speed > fmaxf(allowed, 0.0f) + RL_CATCH_START || (allowed < 0.0f && out_speed > allowed)) {
        const float had  = fmaxf(out_speed, 0.0f);
        const float left = fmaxf(allowed, 0.0f);
        float tan_v[3];
        float tan_sq = 0.0f;
        float gain = 1.0f;
        line->pull += (out_speed - allowed) / h;
        for (i = 0; i < 3; ++i) {
            tan_v[i] = vel[i] - n[i] * out_speed;
            tan_sq += tan_v[i] * tan_v[i];
        }
        if (tan_sq > 1.0f) {
            gain = sqrtf(1.0f + p->catch_keep * (had * had - left * left) / tan_sq);
        }
        for (i = 0; i < 3; ++i) {
            vel[i] = tan_v[i] * gain + n[i] * allowed;
        }
    }
}

void rl_solve_position(rl_line_t* line, const float pos[3], float next[3], float vel[3], float h) {
    float n0[3];
    float rel[3];
    float b, c, disc, push;
    int i;
    if (!line || !line->active || !(h > 0.0f)) {
        return;
    }
    for (i = 0; i < 3; ++i) {
        rel[i] = next[i] - line->pivot[i];
    }
    c = rl_dot(rel, rel) - line->length * line->length;
    if (c <= 0.0f) {
        return;
    }
    /* Pull along the line direction at the start of the step until |next - pivot| == length. */
    rl_radial(line, pos, n0);
    b = rl_dot(rel, n0);
    disc = b * b - c;
    if (b > 0.0f && disc >= 0.0f) {
        push = c / (b + sqrtf(disc)); /* Smaller root, written to keep precision */
        for (i = 0; i < 3; ++i) {
            next[i] -= n0[i] * push;
            vel[i]  -= n0[i] * push / h;
        }
        line->pull += push / (h * h);
    } else {
        /* Step far larger than the line: fall back to the nearest point on the sphere. */
        const float d = sqrtf(rl_dot(rel, rel));
        for (i = 0; i < 3; ++i) {
            const float fixed = line->pivot[i] + rel[i] * (line->length / d);
            vel[i] += (fixed - next[i]) / h;
            next[i] = fixed;
        }
        line->pull += (d - line->length) / (h * h);
    }
    line->taut = 1;
}

void rl_solve_velocity(rl_line_t* line, const float pos[3], float vel[3]) {
    float n[3];
    float d, out_speed;
    int i;
    if (!line || !line->active) {
        return;
    }
    d = rl_radial(line, pos, n);
    if (d < line->length - RL_TAUT_SLOP) {
        return;
    }
    out_speed = rl_dot(vel, n);
    if (line->taut && out_speed > line->rate) {
        for (i = 0; i < 3; ++i) {
            vel[i] -= n[i] * (out_speed - line->rate);
        }
        line->pull += (out_speed - line->rate) / fmaxf(line->step_time, 1e-6f);
    }
}

void rl_end(rl_line_t* line, const rl_params_t* p, const float pos[3], float vel[3]) {
    float n[3];
    float keep, out_speed;
    int i;
    if (!line || !line->active || !line->taut || line->step_length <= RL_EPS || line->length == line->step_length) {
        return;
    }
    /* A real line changes speed along the arc as 1/length: faster when it shortens, slower when it
       pays out. Keep the chosen share of the spin-up, and win back the kept share of the loss. */
    rl_radial(line, pos, n);
    keep = powf(line->length / line->step_length, line->rate > 0.0f ? p->catch_keep : 1.0f - p->reel_power);
    out_speed = rl_dot(vel, n);
    for (i = 0; i < 3; ++i) {
        vel[i] = n[i] * out_speed + (vel[i] - n[i] * out_speed) * keep;
    }
}
