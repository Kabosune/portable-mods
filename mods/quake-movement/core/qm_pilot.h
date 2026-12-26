/*
 * qm_pilot.h - Titanfall 2 style pilot kit for the qm_physics solver:
 *              wall running, wall jumps, double jump and the camera lean.
 *
 * Header-only and private to qm_physics.c (hosts only need qm_physics.h).
 * Every mechanic is switched by qm_params_t and is off (zero) in the other presets.
 *
 * Written from scratch for this repo. Where a constant was measured, the source is listed in
 * ../TITANFALL_INTEGRATION.md. Values are kept in Source units (1 unit = 1 inch) through QM_HU()
 * so they can be compared with that table directly; everything stored in qm_params_t is metric.
 */

#ifndef QM_PILOT_H
#define QM_PILOT_H

#include "qm_physics.h"

#include <math.h>
#include <string.h>

#define QM_HU(units) ((units) * 0.0254f)

/* Probe heights around the host's own probe origin: attach needs a wall at both. */
#define QM_PILOT_PROBE_HALF_SPAN 0.45f
/* Walls may lean this much out of vertical (|normal.z|), same limit as the wall-bounce hook. */
#define QM_PILOT_MAX_WALL_NZ     0.35f
/* Speed used to close the last centimetres to the wall while attached (m/s). */
#define QM_PILOT_STICK_SPEED     1.5f

typedef struct qm_pilot_wish {
    float dir[2];   /* world-space unit wish direction, zero when idle */
    float scale;    /* 0..1 stick deflection */
    float fwd[2];   /* horizontal view direction */
    float right[2];
    int   has_wish;
} qm_pilot_wish_t;

static float qm_pilot_clamp(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Exact solution of v' = accel - drag * v over dt, so the result does not depend on tick rate. */
static float qm_pilot_drag_step(float v, float accel, float drag, float dt) {
    if (drag < 1e-4f) {
        return v + accel * dt;
    }
    float settled = accel / drag;
    return settled + (v - settled) * expf(-drag * dt);
}

/* One horizontal probe. Returns 1 and the flattened outward normal when a runnable wall is found. */
static int qm_pilot_probe(const qm_input_t* in, const float pos[3], float z_offset,
                          float dir_x, float dir_y, float dist, float out_n[2], float* out_d) {
    if (!in->wall_probe || dist <= 0.0f) {
        return 0;
    }
    const float from[3] = { pos[0], pos[1], pos[2] + z_offset };
    const float dir[3] = { dir_x, dir_y, 0.0f };
    qm_wall_probe_result_t hit;
    memset(&hit, 0, sizeof(hit));
    if (!in->wall_probe(from, dir, dist, &hit, in->wall_probe_ctx) || !hit.hit) {
        return 0;
    }
    if (!isfinite(hit.normal[0]) || !isfinite(hit.normal[1]) || !isfinite(hit.normal[2])) {
        return 0;
    }
    float flat = hypotf(hit.normal[0], hit.normal[1]);
    float len = hypotf(flat, hit.normal[2]);
    if (flat < 1e-4f || fabsf(hit.normal[2]) > QM_PILOT_MAX_WALL_NZ * len) {
        return 0;
    }
    out_n[0] = hit.normal[0] / flat;
    out_n[1] = hit.normal[1] / flat;
    if (out_d) {
        *out_d = isfinite(hit.distance_m) ? hit.distance_m : 0.0f;
    }
    return 1;
}

/* Same-wall rule: a wall facing the same way as the last one can only be re-used from lower down. */
static int qm_pilot_wall_blocked(const qm_params_t* p, const qm_state_t* st, const float n[2]) {
    if (!st->has_last_wall) {
        return 0;
    }
    float facing = n[0] * st->last_wall_normal[0] + n[1] * st->last_wall_normal[1];
    if (facing <= p->wall_run_same_wall_dot) {
        return 0;
    }
    return st->wall_repel_timer > 0.0f || st->pos[2] >= st->last_wall_z;
}

static void qm_pilot_leave_wall(qm_state_t* st) {
    /* Drop the small closing speed that kept the player against the surface. */
    float vn = st->vel[0] * st->wall_normal[0] + st->vel[1] * st->wall_normal[1];
    if (vn < 0.0f) {
        st->vel[0] -= vn * st->wall_normal[0];
        st->vel[1] -= vn * st->wall_normal[1];
    }
    st->wall_running = 0;
    st->wall_run_ended = 1;
    st->wall_away_timer = 0.0f;
    st->has_last_wall = 1;
    st->last_wall_normal[0] = st->wall_normal[0];
    st->last_wall_normal[1] = st->wall_normal[1];
    st->last_wall_z = st->pos[2];
}

/* The run is about to end without a jump: remember what a wall jump right now would start from. */
static void qm_pilot_start_coyote(const qm_params_t* p, qm_state_t* st) {
    st->wall_coyote_timer = p->wall_coyote_sec;
    st->wall_coyote_vz = st->vel[2];
    st->wall_coyote_weak = st->wall_weak;
}

/* Letting go (timeout, steering away, crouch): nudged off, and the next run has no lift until a jump. */
static void qm_pilot_fall_off(const qm_params_t* p, qm_state_t* st) {
    qm_pilot_leave_wall(st);
    st->vel[0] += st->wall_normal[0] * p->wall_run_fall_push;
    st->vel[1] += st->wall_normal[1] * p->wall_run_fall_push;
    st->wall_weak = 1;
}

static int qm_pilot_try_attach(const qm_params_t* p, const qm_input_t* in,
                               const qm_pilot_wish_t* w, qm_state_t* st) {
    if (!p->wall_run_enabled || !in->wall_probe || in->crouch_held || st->wall_running || in->leave_wall ||
        st->air_sec < p->wall_run_min_air_sec) {
        return 0;
    }
    float speed = hypotf(st->vel[0], st->vel[1]);
    if (speed < p->wall_run_min_speed && !w->has_wish) {
        return 0;
    }

    float dirs[4][2];
    int count = 0;
    if (speed > 0.25f) {
        dirs[count][0] = st->vel[0] / speed;
        dirs[count++][1] = st->vel[1] / speed;
    }
    if (w->has_wish) {
        dirs[count][0] = w->dir[0];
        dirs[count++][1] = w->dir[1];
    }
    dirs[count][0] = w->right[0];
    dirs[count++][1] = w->right[1];
    dirs[count][0] = -w->right[0];
    dirs[count++][1] = -w->right[1];

    for (int i = 0; i < count; ++i) {
        float n[2], n_other[2], d = 0.0f;
        if (!qm_pilot_probe(in, st->pos, QM_PILOT_PROBE_HALF_SPAN, dirs[i][0], dirs[i][1],
                            p->wall_run_probe_dist, n, &d) ||
            !qm_pilot_probe(in, st->pos, -QM_PILOT_PROBE_HALF_SPAN, dirs[i][0], dirs[i][1],
                            p->wall_run_probe_dist, n_other, NULL)) {
            continue;
        }
        float vn = st->vel[0] * n[0] + st->vel[1] * n[1];
        float wn = w->dir[0] * n[0] + w->dir[1] * n[1];
        int closing = vn < -0.05f || wn < -0.05f;
        if (!closing || vn > 0.5f || wn > p->wall_run_away_dot || qm_pilot_wall_blocked(p, st, n)) {
            continue;
        }
        /* Speed gate on what survives the turn along the wall; a head-on hit needs input instead. */
        float along = fabsf(-st->vel[0] * n[1] + st->vel[1] * n[0]);
        if (along < p->wall_run_min_speed && wn > -0.05f) {
            continue;
        }

        st->wall_running = 1;
        st->wall_run_started = 1;
        st->wall_run_sec = 0.0f;
        st->wall_away_timer = 0.0f;
        st->wall_normal[0] = n[0];
        st->wall_normal[1] = n[1];
        if (vn < 0.0f) {
            st->vel[0] -= vn * n[0];
            st->vel[1] -= vn * n[1];
        }
        if (!st->wall_weak && st->vel[2] < p->wall_run_up_boost) {
            st->vel[2] += p->wall_run_up_boost - fmaxf(st->vel[2], 0.0f);
        }
        st->air_jumps_used = 0;
        st->tap_strafe_timer = 0.0f;
        ++st->wall_run_count;
        return 1;
    }
    return 0;
}

static void qm_pilot_wall_jump(const qm_params_t* p, const qm_pilot_wish_t* w, qm_state_t* st) {
    const float nx = st->wall_normal[0], ny = st->wall_normal[1];
    int weak = st->wall_weak;
    if (st->wall_running) {
        qm_pilot_leave_wall(st);
    } else {
        /* Late jump: undo the letting-go shove and the drop since, so it matches one made on the wall. */
        float vn = qm_pilot_clamp(st->vel[0] * nx + st->vel[1] * ny, 0.0f, p->wall_jump_out);
        st->vel[0] -= vn * nx;
        st->vel[1] -= vn * ny;
        st->vel[2] = fmaxf(st->vel[2], st->wall_coyote_vz);
        weak = st->wall_coyote_weak;
    }
    st->wall_coyote_timer = 0.0f;

    float kick_x = w->dir[0] * w->scale * p->wall_jump_input;
    float kick_y = w->dir[1] * w->scale * p->wall_jump_input;
    /* Facing and pushing into the wall softens the shove so a straight-up hop stays close to it. */
    float view_in = fminf(w->fwd[0] * nx + w->fwd[1] * ny, 0.0f);
    float wish_in = fminf(w->dir[0] * nx + w->dir[1] * ny, 0.0f);
    float outward = p->wall_jump_out * (1.0f - 0.8f * view_in * wish_in);
    float kick_n = kick_x * nx + kick_y * ny;
    if (kick_n < outward) {
        kick_x += (outward - kick_n) * nx;
        kick_y += (outward - kick_n) * ny;
    }
    st->vel[0] += kick_x;
    st->vel[1] += kick_y;
    if (!weak && st->vel[2] < p->wall_jump_up) {
        st->vel[2] = fminf(st->vel[2] + 1.5f * p->wall_jump_up, p->wall_jump_up);
    }
    st->wall_weak = 0;
    st->wall_repel_timer = p->wall_jump_repel_sec;
    st->wall_jumped = 1;
}

static int qm_pilot_try_air_jump(const qm_params_t* p, const qm_pilot_wish_t* w, qm_state_t* st) {
    if (st->air_jumps_used >= p->air_jump_count) {
        return 0;
    }
    /* A jump while still rising fast only tops up; otherwise vertical speed is replaced. */
    const float full = p->air_jump_speed;
    const float up = fmaxf(st->vel[2], 0.0f);
    const float frac = qm_pilot_clamp(p->air_jump_min_fraction, 0.0f, 1.0f);
    if (up * up < (1.0f - frac) * full * full) {
        st->vel[2] = full;
    } else {
        st->vel[2] += full * sqrtf(frac);
    }
    /* Give up part of the old velocity for a fixed-size push toward the stick. Along the current
     * heading this is neutral, sideways it turns the player, backwards it brakes. */
    const float push = p->air_jump_redirect * w->scale;
    if (w->has_wish && push > 0.0f) {
        const float speed = hypotf(st->vel[0], st->vel[1]);
        const float keep = speed > push ? 1.0f - push / speed : 0.0f;
        st->vel[0] = st->vel[0] * keep + w->dir[0] * push;
        st->vel[1] = st->vel[1] * keep + w->dir[1] * push;
    }
    ++st->air_jumps_used;
    st->wall_weak = 0;
    st->air_jumped = 1;
    return 1;
}

/* One tick of motion along the wall. Leaves st->wall_running at 0 when the run ends. */
static void qm_pilot_wall_move(const qm_params_t* p, const qm_input_t* in,
                               const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    float n[2], dist = 0.0f;
    const float reach = p->wall_run_probe_dist + 0.05f;
    const float ox = st->wall_normal[0], oy = st->wall_normal[1];
    int high = qm_pilot_probe(in, st->pos, QM_PILOT_PROBE_HALF_SPAN, -ox, -oy, reach, n, &dist);
    if (in->leave_wall) {
        qm_pilot_leave_wall(st);
        return;
    }
    if ((!high && !qm_pilot_probe(in, st->pos, -QM_PILOT_PROBE_HALF_SPAN, -ox, -oy, reach, n, &dist)) ||
        n[0] * ox + n[1] * oy < p->wall_run_turn_dot) {
        qm_pilot_start_coyote(p, st); /* ran off the end or a sharp corner: keep everything, no shove */
        qm_pilot_leave_wall(st);
        return;
    }

    st->wall_run_sec += dt;
    float wn = w->dir[0] * n[0] + w->dir[1] * n[1];
    st->wall_away_timer = wn > p->wall_run_away_dot ? st->wall_away_timer + dt : 0.0f;
    if (in->crouch_held || st->wall_run_sec > p->wall_run_time_limit ||
        st->wall_away_timer > p->wall_run_away_sec) {
        qm_pilot_start_coyote(p, st);
        qm_pilot_fall_off(p, st);
        return;
    }

    /* Tangent points left when looking at the wall face from outside; carry speed around curves. */
    const float tx = -n[1], ty = n[0];
    float along = st->vel[0] * -oy + st->vel[1] * ox;
    st->wall_normal[0] = n[0];
    st->wall_normal[1] = n[1];

    float push = (w->dir[0] * tx + w->dir[1] * ty) * w->scale;
    float push_dir = push < 0.0f ? -1.0f : 1.0f;
    float push_mag = fabsf(push);
    float top = p->wall_run_max_speed;
    if ((w->fwd[0] * tx + w->fwd[1] * ty) * push_dir < -0.6f) {
        top = p->wall_run_back_speed;
    }
    float next = qm_pilot_drag_step(along, push_dir * p->wall_run_accel * push_mag, p->wall_run_friction, dt);
    float coast = qm_pilot_drag_step(along, 0.0f, p->wall_run_friction, dt);
    /* Input can take the player up to the cap, never past it; extra entry speed only bleeds off. */
    if (next * push_dir > top * push_mag) {
        next = push_dir * fmaxf(coast * push_dir, top * push_mag);
    }

    float slip = 0.0f;
    if (p->wall_run_slip_sec > 0.0f) {
        slip = qm_pilot_clamp((st->wall_run_sec - p->wall_run_slip_start) / p->wall_run_slip_sec, 0.0f, 1.0f);
    }
    if (!w->has_wish) {
        slip = fmaxf(slip, p->wall_run_idle_slip);
    }
    float grip = 1.0f;
    if (!st->wall_weak && p->wall_run_gravity_ramp > 0.0f) {
        grip = qm_pilot_clamp((st->wall_run_sec - 0.5f * dt) / p->wall_run_gravity_ramp, 0.0f, 1.0f);
    }
    float climb = 0.0f;
    if (!st->wall_weak) {
        climb = qm_pilot_clamp(p->wall_run_auto_climb * push_mag + fmaxf(-wn, 0.0f) * w->scale, 0.0f, 1.0f);
    }
    float vz = st->vel[2];
    float lift = vz < p->wall_run_max_climb * climb ? p->wall_run_climb_accel * climb * (1.0f - slip) : 0.0f;
    float drag = p->wall_run_friction * (vz < 0.0f ? 1.0f - slip : 1.0f);
    vz = qm_pilot_drag_step(vz, lift - p->gravity * grip, drag, dt);
    if (!high && vz > 0.0f) {
        /* Head is over the lip: stop climbing instead of popping over the wall top. */
        vz = fmaxf(0.0f, vz - p->wall_run_top_decel * dt);
    }

    float close = qm_pilot_clamp(dist / dt, 0.0f, QM_PILOT_STICK_SPEED);
    st->vel[0] = tx * next - n[0] * close;
    st->vel[1] = ty * next - n[1] * close;
    st->vel[2] = vz;
}

/* Slide lean (game data): nothing at the first speed, full at the second, eased per second in and out. */
#define QM_SLIDE_LEAN_MIN_SPEED  QM_HU(125.0f)
#define QM_SLIDE_LEAN_FULL_SPEED QM_HU(400.0f)
#define QM_SLIDE_LEAN_RATE_IN    5.0f
#define QM_SLIDE_LEAN_RATE_OUT   2.5f

/* The lean is stored as a world-space vector across the slide, so turning the view sweeps it smoothly:
 * level when looking along the slide, full when looking across it, tipped away from the slide's heading. */
static void qm_pilot_update_slide_lean(const qm_params_t* p, const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    float target[2] = { 0.0f, 0.0f };
    const float speed = hypotf(st->vel[0], st->vel[1]);
    if (st->sliding && speed > QM_SLIDE_LEAN_MIN_SPEED) {
        const float scale = qm_pilot_clamp((speed - QM_SLIDE_LEAN_MIN_SPEED) /
                                           (QM_SLIDE_LEAN_FULL_SPEED - QM_SLIDE_LEAN_MIN_SPEED), 0.0f, 1.0f);
        target[0] = -st->vel[1] / speed * scale;
        target[1] = st->vel[0] / speed * scale;
    }
    const float dx = target[0] - st->slide_lean[0], dy = target[1] - st->slide_lean[1];
    const float gap = hypotf(dx, dy);
    const float rate = hypotf(target[0], target[1]) > hypotf(st->slide_lean[0], st->slide_lean[1])
        ? QM_SLIDE_LEAN_RATE_IN : QM_SLIDE_LEAN_RATE_OUT;
    const float part = gap > rate * dt ? rate * dt / gap : 1.0f;
    st->slide_lean[0] += dx * part;
    st->slide_lean[1] += dy * part;
    st->slide_roll_deg = -p->slide_tilt_deg * (st->slide_lean[0] * w->fwd[0] + st->slide_lean[1] * w->fwd[1]);
}

/* Camera lean, degrees. Positive rolls the view clockwise; walls lean the player away from them. */
static void qm_pilot_update_lean(const qm_params_t* p, const qm_input_t* in,
                                 const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    float target = 0.0f;
    float wall = st->view_roll_deg - st->slide_roll_deg;
    const float rate = p->wall_run_tilt_rate;
    const float speed = hypotf(st->vel[0], st->vel[1]);
    if (st->wall_running) {
        target = p->wall_run_tilt_deg * (st->wall_normal[0] * w->right[0] + st->wall_normal[1] * w->right[1]);
    } else if (p->wall_run_enabled && !in->on_ground && !in->crouch_held && speed > p->wall_run_min_speed &&
               p->wall_run_tilt_lead_sec > 0.0f) {
        /* Start leaning just before contact. */
        float n[2], d = 0.0f;
        float range = speed * p->wall_run_tilt_lead_sec;
        if (qm_pilot_probe(in, st->pos, 0.0f, st->vel[0] / speed, st->vel[1] / speed, range, n, &d) &&
            !qm_pilot_wall_blocked(p, st, n)) {
            target = p->wall_run_tilt_deg * (n[0] * w->right[0] + n[1] * w->right[1]) *
                     qm_pilot_clamp(1.0f - d / range, 0.0f, 1.0f);
        }
    }
    wall = rate > 0.0f ? wall + (target - wall) * (1.0f - expf(-rate * dt)) : 0.0f;
    qm_pilot_update_slide_lean(p, w, dt, st);
    st->view_roll_deg = wall + st->slide_roll_deg;
}

#endif /* QM_PILOT_H */
