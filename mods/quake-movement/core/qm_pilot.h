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
    float fwd[2];   /* horizontal view direction the keys refer to */
    float right[2];
    int   has_wish;
    float key_f, key_r; /* input in that frame, -1..1 */
    float pitch;        /* view pitch that steers a wall run */
    float view_fwd[2];  /* real view, for the camera lean */
    float view_right[2];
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
static int qm_pilot_probe_lean(const qm_input_t* in, const float pos[3], float z_offset, float dir_x, float dir_y,
                               float dist, float max_lean, float out_n[2], float* out_nz, float* out_d) {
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
    if (flat < 1e-4f || hit.normal[2] < -QM_PILOT_MAX_WALL_NZ * len || hit.normal[2] > max_lean * len) {
        return 0;
    }
    if (out_nz) {
        *out_nz = hit.normal[2] / len;
    }
    out_n[0] = hit.normal[0] / flat;
    out_n[1] = hit.normal[1] / flat;
    if (out_d) {
        *out_d = isfinite(hit.distance_m) ? hit.distance_m : 0.0f;
    }
    return 1;
}

static int qm_pilot_probe(const qm_input_t* in, const float pos[3], float z_offset,
                          float dir_x, float dir_y, float dist, float out_n[2], float* out_d) {
    return qm_pilot_probe_lean(in, pos, z_offset, dir_x, dir_y, dist, QM_PILOT_MAX_WALL_NZ, out_n, NULL, out_d);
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
    return st->wall_repel_timer > 0.0f || st->pos[2] >= st->last_wall_z ||
           (p->wall_run_crouch_hold && st->wall_crouch == QM_WALL_CROUCH_SPENT);
}

/* 1 = crouch ends the run on this tick. With wall_run_crouch_hold only a press made on the wall does. */
static int qm_pilot_crouch_lets_go(const qm_params_t* p, const qm_input_t* in, qm_state_t* st) {
    if (!p->wall_run_crouch_hold) {
        return in->crouch_held != 0;
    }
    const int kept = st->wall_crouch == QM_WALL_CROUCH_KEPT;
    /* A toggle button may report the press that switches crouch off */
    const int go = in->crouch_held ? in->crouch_pressed || !kept : in->crouch_pressed && kept;
    st->wall_crouch = !in->crouch_held ? QM_WALL_CROUCH_NONE : go ? QM_WALL_CROUCH_SPENT : QM_WALL_CROUCH_KEPT;
    return go;
}

static void qm_pilot_leave_wall(const qm_params_t* p, qm_state_t* st) {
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
    st->last_wall_z = p->wall_run_game_rules ? st->wall_start_z : st->pos[2];
}

/* The run is about to end without a jump: remember what a wall jump right now would start from. */
static void qm_pilot_start_coyote(const qm_params_t* p, qm_state_t* st) {
    st->wall_coyote_timer = p->wall_coyote_sec;
    st->wall_coyote_vz = st->vel[2];
    st->wall_coyote_weak = st->wall_weak;
}

/* Letting go (timeout, steering away, crouch): nudged off, and the next run has no lift until a jump. */
static void qm_pilot_fall_off(const qm_params_t* p, qm_state_t* st) {
    qm_pilot_leave_wall(p, st);
    st->vel[0] += st->wall_normal[0] * p->wall_run_fall_push;
    st->vel[1] += st->wall_normal[1] * p->wall_run_fall_push;
    st->wall_weak = 1;
}

/* ---- Game rules (wall_run_game_rules) ---- */

/* The game sweeps boxes against the wall; a few rays over the same span of heights stand in for them.
 * Heights are above the feet, the host's own probe origin is QM_PILOT_HOST_PROBE_Z up. */
#define QM_PILOT_HOST_PROBE_Z 0.95f
#define QM_PILOT_CONTACT_GAP  0.04f

static int qm_pilot_probe_span(const qm_params_t* p, const qm_input_t* in, const qm_state_t* st, float lo, float hi,
                               float dx, float dy, float reach, float out_n[2], float* out_nz, float* out_d) {
    const float lean = p->wall_run_max_lean > 0.0f ? p->wall_run_max_lean : QM_PILOT_MAX_WALL_NZ;
    for (int i = 0; i < 3; ++i) {
        const float z = lo + 0.04f + (hi - lo - 0.08f) * 0.5f * (float)i;
        if (qm_pilot_probe_lean(in, st->pos, z - QM_PILOT_HOST_PROBE_Z, dx, dy, reach, lean, out_n, out_nz, out_d)) {
            return 1;
        }
    }
    return 0;
}

/* Touching a wall while moving into it starts a run. No input, speed or air time is needed. */
static int qm_pilot_try_contact(const qm_params_t* p, const qm_input_t* in, const qm_pilot_wish_t* w, qm_state_t* st) {
    if (!p->wall_run_enabled || !in->wall_probe || st->wall_running || in->leave_wall) {
        return 0;
    }
    /* The host may already have stopped the player at the wall, or nudged them back a little, so the
     * velocity of the last step counts too */
    const float* tries[2] = { st->vel, st->last_vel };
    for (int k = 0; k < 2; ++k) {
        const float speed = hypotf(tries[k][0], tries[k][1]);
        if (speed < 1e-3f) {
            continue;
        }
        const float vx = tries[k][0] / speed, vy = tries[k][1] / speed;
        const float dirs[3][2] = { { vx, vy }, { vy, -vx }, { -vy, vx } };
        for (int i = 0; i < 3; ++i) {
            float n[2], nz = 0.0f, d = 0.0f;
            if (!qm_pilot_probe_span(p, in, st, 0.0f, QM_HU(32.0f), dirs[i][0], dirs[i][1], p->wall_run_probe_dist, n, &nz, &d)) {
                continue;
            }
            const float into = -(tries[k][0] * n[0] + tries[k][1] * n[1]);
            float n2[2], nz2 = 0.0f, gap = 0.0f;
            if (into < 1e-3f ||
                !qm_pilot_probe_span(p, in, st, 0.0f, QM_HU(32.0f), -n[0], -n[1], p->wall_run_probe_dist, n2, &nz2, &gap) ||
                gap > QM_PILOT_CONTACT_GAP ||
                !qm_pilot_probe_span(p, in, st, QM_HU(36.0f), QM_HU(68.0f), -n[0], -n[1], p->wall_run_probe_dist, n2, NULL, NULL)) {
                continue;
            }
            /* Facing and pushing at a wall with little of it left overhead is left to the mantle */
            if (w->dir[0] * n[0] + w->dir[1] * n[1] < -0.643f && w->fwd[0] * n[0] + w->fwd[1] * n[1] < -0.643f &&
                !qm_pilot_probe_span(p, in, st, QM_HU(40.0f), QM_HU(72.0f), -n[0], -n[1], p->wall_run_probe_dist, n2, NULL, NULL)) {
                continue;
            }
            /* A slope the player slid onto is not a wall; a jump makes it one */
            if (nz > QM_PILOT_MAX_WALL_NZ && st->wall_weak && !st->has_last_wall) {
                continue;
            }
            if (qm_pilot_wall_blocked(p, st, n)) {
                continue;
            }
            const float flat = sqrtf(fmaxf(1.0f - nz * nz, 0.0f));
            const float vn = st->vel[0] * n[0] + st->vel[1] * n[1];
            /* Speed up the wall face, measured before the part into the wall is lost */
            float up = st->vel[2] * flat - vn * nz;
            const float along = -st->vel[0] * n[1] + st->vel[1] * n[0];
            if (!st->wall_weak && up < p->wall_run_up_boost) {
                up += p->wall_run_up_boost - fmaxf(up, 0.0f);
            }
            if (st->has_last_wall && n[0] * st->last_wall_normal[0] + n[1] * st->last_wall_normal[1] > p->wall_run_same_wall_dot) {
                st->wall_weak = 1; /* back on the same wall: one lift, then full gravity */
            }
            st->wall_running = 1;
            st->wall_run_started = 1;
            st->wall_run_sec = 0.0f;
            st->wall_away_timer = 0.0f;
            st->wall_normal[0] = n[0];
            st->wall_normal[1] = n[1];
            st->wall_nz = nz;
            st->wall_start_z = st->pos[2];
            st->vel[0] = -n[1] * along - n[0] * nz * up;
            st->vel[1] = n[0] * along - n[1] * nz * up;
            st->vel[2] = flat * up;
            st->air_jumps_used = 0;
            st->tap_strafe_timer = 0.0f;
            ++st->wall_run_count;
            return 1;
        }
    }
    return 0;
}

/* Wanted direction in the wall plane as (along the tangent, up the wall), length 0..1.
 * Looking along the wall, forward follows the view up and down and always leans into a climb a little;
 * the key toward the wall climbs more. Facing the wall, forward climbs; facing away, it descends. */
static void qm_pilot_wall_wish(const qm_params_t* p, const qm_pilot_wish_t* w, const float n[2], float nz, float out[2]) {
    const float flat = sqrtf(fmaxf(1.0f - nz * nz, 1e-4f));
    const float tx = -n[1], ty = n[0];
    const float cp = cosf(w->pitch), sp = sinf(w->pitch);
    const float right_n = w->right[0] * n[0] + w->right[1] * n[1];
    float f = w->key_f, s = w->key_r;
    float fa[2], sa[2]; /* where the forward and side input point: (along, up) */
    if (fabsf(right_n) * flat < 0.7f) {
        fa[0] = 0.0f;
        fa[1] = w->fwd[0] * n[0] + w->fwd[1] * n[1] < 0.0f ? 1.0f : -1.0f;
        sa[0] = w->right[0] * tx + w->right[1] * ty < 0.0f ? -1.0f : 1.0f;
        sa[1] = 0.0f;
    } else {
        fa[0] = (w->fwd[0] * tx + w->fwd[1] * ty) * cp;
        fa[1] = sp * flat - (w->fwd[0] * n[0] + w->fwd[1] * n[1]) * cp * nz;
        const float len = fmaxf(hypotf(fa[0], fa[1]), 1e-4f);
        fa[0] /= len;
        fa[1] /= len;
        const float turn = fa[0] < 0.0f ? -1.0f : 1.0f;
        sa[0] = -fa[1] * turn;
        sa[1] = fa[0] * turn;
        const float level = sa[1];
        s = right_n < 0.0f ? s : -s; /* positive = toward the wall */
        const float into = fmaxf(s * level, 0.0f);
        s = fmaxf(s + fmaxf(f, 0.0f) * level * p->wall_run_auto_climb, 0.0f);
        f *= 1.0f + into;
    }
    float len = hypotf(f, s);
    if (len > 1.0f) {
        f /= len;
        s /= len;
    } else {
        f *= 2.0f - len;
        s *= 2.0f - len;
    }
    out[0] = fa[0] * f + sa[0] * s;
    out[1] = fa[1] * f + sa[1] * s;
}

static void qm_pilot_limit(float* a, float* b, float limit) {
    const float len = hypotf(*a, *b);
    if (len > limit && len > 1e-4f) {
        *a *= limit / len;
        *b *= limit / len;
    }
}

/* Use the same support check on a jump tick, which skips wall movement. */
static int qm_pilot_wall_support(const qm_params_t* p, const qm_input_t* in, const qm_state_t* st,
                                 float n[2], float* nz, float* dist) {
    return qm_pilot_probe_span(p, in, st, 0.0f, QM_HU(32.0f), -st->wall_normal[0], -st->wall_normal[1],
                               p->wall_run_probe_dist + 0.05f, n, nz, dist);
}

/* One tick along the wall. Leaves st->wall_running at 0 when the run ends. */
static void qm_pilot_wall_move_game(const qm_params_t* p, const qm_input_t* in, const qm_pilot_wish_t* w, float dt,
                                    qm_state_t* st) {
    float n[2], nz = 0.0f, dist = 0.0f;
    const float reach = p->wall_run_probe_dist + 0.05f;
    const float ox = st->wall_normal[0], oy = st->wall_normal[1];
    if (in->leave_wall) {
        qm_pilot_leave_wall(p, st);
        return;
    }
    const int found = qm_pilot_wall_support(p, in, st, n, &nz, &dist);
    if (found && n[0] * ox + n[1] * oy < p->wall_run_turn_dot) {
        qm_pilot_start_coyote(p, st); /* a sharp corner lets go without a shove */
        qm_pilot_leave_wall(p, st);
        return;
    }
    st->wall_run_sec += dt;
    const float away = (w->dir[0] * ox + w->dir[1] * oy) * w->scale * (2.0f - w->scale);
    st->wall_away_timer = away > p->wall_run_away_dot ? st->wall_away_timer + dt : 0.0f;
    const int crouched_off = qm_pilot_crouch_lets_go(p, in, st);
    if (!found || crouched_off || st->wall_run_sec > p->wall_run_time_limit ||
        st->wall_away_timer > p->wall_run_away_sec) {
        if (!crouched_off) {
            qm_pilot_start_coyote(p, st);
            st->wall_boost = found ? QM_WALL_BOOST_END : QM_WALL_BOOST_EDGE;
        }
        qm_pilot_fall_off(p, st);
        return;
    }

    const float flat = sqrtf(fmaxf(1.0f - nz * nz, 1e-4f));
    const float old_flat = sqrtf(fmaxf(1.0f - st->wall_nz * st->wall_nz, 1e-4f));
    const float tx = -n[1], ty = n[0];
    float along = st->vel[0] * -oy + st->vel[1] * ox;
    float up = st->vel[2] * old_flat - (st->vel[0] * ox + st->vel[1] * oy) * st->wall_nz;
    st->wall_normal[0] = n[0];
    st->wall_normal[1] = n[1];
    st->wall_nz = nz;

    float wish[2];
    qm_pilot_wall_wish(p, w, n, nz, wish);
    const float push_dir = wish[0] < 0.0f ? -1.0f : 1.0f;
    const float push_mag = fminf(fabsf(wish[0]), 1.0f);
    const float facing = (w->fwd[0] * tx + w->fwd[1] * ty) * push_dir * cosf(w->pitch);
    const float top = (facing > -0.6f || p->wall_run_free_look ? p->wall_run_max_speed : p->wall_run_back_speed) * push_mag;

    float slip = p->wall_run_slip_sec > 0.0f
        ? qm_pilot_clamp((st->wall_run_sec - p->wall_run_slip_start) / p->wall_run_slip_sec, 0.0f, 1.0f) : 0.0f;
    if (fabsf(w->key_f) < 0.1f && fabsf(w->key_r) < 0.1f) {
        slip = fmaxf(slip, p->wall_run_idle_slip);
    }
    float grip = 1.0f;
    if (!st->wall_weak && p->wall_run_gravity_ramp > 0.0f) {
        grip = qm_pilot_clamp((st->wall_run_sec - 0.5f * dt) / p->wall_run_gravity_ramp, 0.0f, 1.0f);
    }

    /* Friction on the whole velocity, then the climb push, then the push along the wall. Each push has its own
     * target speed and may not raise the total past that target or past the speed there was before it. */
    const float drag = p->wall_run_friction;
    const float fall = -p->gravity * grip * flat;
    const float up_drag = up < 0.0f ? drag * (1.0f - slip) : drag;
    const float climb_dir = wish[1] < 0.0f ? -1.0f : 1.0f;
    const float climb_top = p->wall_run_max_climb * fabsf(wish[1]);
    const float coast = qm_pilot_drag_step(along, 0.0f, drag, dt);
    const float driven = qm_pilot_drag_step(along, push_dir * p->wall_run_accel, drag, dt);
    const float sink = qm_pilot_drag_step(up, fall, up_drag, dt);
    const int climbing = fabsf(wish[1]) > 1e-3f && up * climb_dir < climb_top;
    float limit = hypotf(coast, sink);
    float next = coast;
    up = climbing ? qm_pilot_drag_step(up, fall + climb_dir * p->wall_run_climb_accel * (1.0f - slip), up_drag, dt) : sink;
    if (climbing) {
        limit = fmaxf(limit, climb_top);
        qm_pilot_limit(&next, &up, limit);
    }
    if (push_mag > 1e-3f && next * push_dir < top) {
        limit = fmaxf(hypotf(next, up), top);
        next = push_dir * fminf(next * push_dir + (driven - coast) * push_dir, top);
        qm_pilot_limit(&next, &up, limit);
    }
    float m[2];
    if (up > 0.0f && !qm_pilot_probe_span(p, in, st, QM_HU(16.0f), QM_HU(48.0f), -n[0], -n[1], reach, m, NULL, NULL)) {
        up = fmaxf(0.0f, up - p->wall_run_top_decel * dt);
    }

    const float close = qm_pilot_clamp(dist / dt, 0.0f, QM_PILOT_STICK_SPEED);
    st->vel[0] = tx * next - n[0] * (close + nz * up);
    st->vel[1] = ty * next - n[1] * (close + nz * up);
    st->vel[2] = flat * up;
}

static int qm_pilot_try_attach(const qm_params_t* p, const qm_input_t* in,
                               const qm_pilot_wish_t* w, qm_state_t* st) {
    if (p->wall_run_game_rules) {
        return qm_pilot_try_contact(p, in, w, st);
    }
    if (!p->wall_run_enabled || !in->wall_probe || st->wall_running || in->leave_wall ||
        (in->crouch_held && !(p->wall_run_crouch_hold && st->wall_crouch != QM_WALL_CROUCH_NONE)) ||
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
        qm_pilot_leave_wall(p, st);
        weak = weak && !p->wall_run_game_rules; /* a jump clears it before the launch is worked out */
    } else if (p->wall_run_game_rules) {
        weak = 0; /* late jump: the same launch on top of whatever speed is left */
    } else {
        /* Late jump: undo the letting-go shove and the drop since, so it matches one made on the wall. */
        float vn = qm_pilot_clamp(st->vel[0] * nx + st->vel[1] * ny, 0.0f, p->wall_jump_out);
        st->vel[0] -= vn * nx;
        st->vel[1] -= vn * ny;
        st->vel[2] = fmaxf(st->vel[2], st->wall_coyote_vz);
        weak = st->wall_coyote_weak;
    }
    st->wall_coyote_timer = 0.0f;

    const float size = p->wall_run_game_rules ? w->scale * (2.0f - w->scale) : w->scale;
    float kick_x = w->dir[0] * size * p->wall_jump_input;
    float kick_y = w->dir[1] * size * p->wall_jump_input;
    /* Facing and pushing into the wall softens the shove so a straight-up hop stays close to it. */
    float view_in = fminf(w->fwd[0] * nx + w->fwd[1] * ny, 0.0f);
    float wish_in = fminf(w->dir[0] * nx + w->dir[1] * ny, 0.0f);
    if (p->wall_run_game_rules) {
        view_in *= cosf(w->pitch);
        wish_in *= size;
    }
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

/* One tick of motion along the wall at full speed. Leaves st->wall_running at 0 when the run ends. */
static void qm_pilot_wall_move_full(const qm_params_t* p, const qm_input_t* in,
                               const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    if (p->wall_run_game_rules) {
        qm_pilot_wall_move_game(p, in, w, dt, st);
        return;
    }
    float n[2], dist = 0.0f;
    const float reach = p->wall_run_probe_dist + 0.05f;
    const float ox = st->wall_normal[0], oy = st->wall_normal[1];
    int high = qm_pilot_probe(in, st->pos, QM_PILOT_PROBE_HALF_SPAN, -ox, -oy, reach, n, &dist);
    if (in->leave_wall) {
        qm_pilot_leave_wall(p, st);
        return;
    }
    if ((!high && !qm_pilot_probe(in, st->pos, -QM_PILOT_PROBE_HALF_SPAN, -ox, -oy, reach, n, &dist)) ||
        n[0] * ox + n[1] * oy < p->wall_run_turn_dot) {
        qm_pilot_start_coyote(p, st); /* ran off the end or a sharp corner: keep everything, no shove */
        qm_pilot_leave_wall(p, st);
        return;
    }

    st->wall_run_sec += dt;
    float wn = w->dir[0] * n[0] + w->dir[1] * n[1];
    st->wall_away_timer = wn > p->wall_run_away_dot ? st->wall_away_timer + dt : 0.0f;
    if (qm_pilot_crouch_lets_go(p, in, st) || st->wall_run_sec > p->wall_run_time_limit ||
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
    if ((w->fwd[0] * tx + w->fwd[1] * ty) * push_dir < -0.6f && !p->wall_run_free_look) {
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

/* ---- Slower while looking back (wall_run_look_back_speed, our own addition) ----
 * The run itself is always worked out at full speed, so its height, its time limit and every way of leaving it stay the same.
 * Only the motion along the wall is scaled, and that share changes smoothly, at the pace of the wall's friction.
 * Leaving the wall keeps the speed the player really has. */
#define QM_LOOK_BACK_FROM 0.785f /* angle between view and run, seen from above: full speed up to here (rad) ... */
#define QM_LOOK_BACK_TO   3.142f /* ... and the chosen share here */
#define QM_LOOK_BACK_MIN  0.10f

static void qm_pilot_scale_along(qm_state_t* st, const float n[2], float scale) {
    const float along = st->vel[0] * -n[1] + st->vel[1] * n[0];
    st->vel[0] += -n[1] * along * (scale - 1.0f);
    st->vel[1] += n[0] * along * (scale - 1.0f);
}

static void qm_pilot_wall_move(const qm_params_t* p, const qm_input_t* in,
                               const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    const float old_n[2] = { st->wall_normal[0], st->wall_normal[1] };
    const float was = st->wall_look_slow;
    if (was > 0.0f) qm_pilot_scale_along(st, old_n, 1.0f / (1.0f - was));
    qm_pilot_wall_move_full(p, in, w, dt, st);
    if (!st->wall_running) {
        if (was > 0.0f) qm_pilot_scale_along(st, old_n, 1.0f - was);
        st->wall_look_slow = 0.0f;
        return;
    }
    const float share = p->wall_run_look_back_speed;
    float target = 0.0f;
    if (p->wall_run_free_look && share > 0.0f && share < 1.0f) {
        const float tx = -st->wall_normal[1], ty = st->wall_normal[0];
        const float push = (w->dir[0] * tx + w->dir[1] * ty) * w->scale;
        const float run = fabsf(push) > 0.05f ? push : st->vel[0] * tx + st->vel[1] * ty;
        const float ahead = (w->view_fwd[0] * tx + w->view_fwd[1] * ty) * (run < 0.0f ? -1.0f : 1.0f);
        const float turned = qm_pilot_clamp((acosf(qm_pilot_clamp(ahead, -1.0f, 1.0f)) - QM_LOOK_BACK_FROM) /
                                            (QM_LOOK_BACK_TO - QM_LOOK_BACK_FROM), 0.0f, 1.0f);
        target = (1.0f - fmaxf(share, QM_LOOK_BACK_MIN)) * turned * turned * (3.0f - 2.0f * turned);
    }
    if (was <= 0.0f && target <= 0.0f) return;
    float slow = target + (was - target) * expf(-p->wall_run_friction * dt);
    if (target <= 0.0f && slow < 1e-4f) slow = 0.0f;
    st->wall_look_slow = slow;
    qm_pilot_scale_along(st, st->wall_normal, 1.0f - slow);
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
    st->slide_roll_deg = -p->slide_tilt_deg * (st->slide_lean[0] * w->view_fwd[0] + st->slide_lean[1] * w->view_fwd[1]);
}

/* Camera lean, degrees. Positive rolls the view clockwise; walls lean the player away from them. */
static void qm_pilot_update_lean(const qm_params_t* p, const qm_input_t* in,
                                 const qm_pilot_wish_t* w, float dt, qm_state_t* st) {
    float target = 0.0f;
    float wall = st->view_roll_deg - st->slide_roll_deg;
    const float rate = p->wall_run_tilt_rate;
    const float speed = hypotf(st->vel[0], st->vel[1]);
    if (st->wall_running) {
        target = p->wall_run_tilt_deg * (st->wall_normal[0] * w->view_right[0] + st->wall_normal[1] * w->view_right[1]);
    } else if (p->wall_run_enabled && !in->on_ground && !in->crouch_held && speed > p->wall_run_min_speed &&
               p->wall_run_tilt_lead_sec > 0.0f) {
        /* Start leaning just before contact. */
        float n[2], d = 0.0f;
        float range = speed * p->wall_run_tilt_lead_sec;
        if (qm_pilot_probe(in, st->pos, 0.0f, st->vel[0] / speed, st->vel[1] / speed, range, n, &d) &&
            !qm_pilot_wall_blocked(p, st, n)) {
            target = p->wall_run_tilt_deg * (n[0] * w->view_right[0] + n[1] * w->view_right[1]) *
                     qm_pilot_clamp(1.0f - d / range, 0.0f, 1.0f);
        }
    }
    wall = rate > 0.0f ? wall + (target - wall) * (1.0f - expf(-rate * dt)) : 0.0f;
    qm_pilot_update_slide_lean(p, w, dt, st);
    st->view_roll_deg = wall + st->slide_roll_deg;
}

/* ---- Looking around during a wall run (wall_run_free_look) ----
 * Every held key remembers the view it was steering with, so turning the camera away does not turn the run.
 * A view that lines the key up better with the run replaces the remembered one; pressing a key again always
 * uses the view of that moment, which is how the player brakes, turns round or steers off on purpose.
 * After a wall jump the memory lasts until the view comes back, the key is let go, or the player lands. */
#define QM_LOOK_KEY_ON     0.10f
#define QM_LOOK_BACK_ANGLE 0.785f /* in the air: the view is back once it is this close (rad) */
#define QM_LOOK_PITCH_FULL 0.52f  /* view pitch still steers the run up to here, and fades out by the next (rad) */
#define QM_LOOK_PITCH_NONE 1.05f

static float qm_pilot_angle_between(float a, float b) {
    return fabsf(atan2f(sinf(a - b), cosf(a - b)));
}

/* How well a key pushes along the run when it refers to this yaw */
static float qm_pilot_look_score(const qm_state_t* st, int axis, int sign, float yaw) {
    float d[2], other[2];
    qm_yaw_basis(yaw, axis ? other : d, axis ? d : other);
    const float tx = -st->wall_normal[1], ty = st->wall_normal[0];
    const float push = (d[0] * tx + d[1] * ty) * (float)sign;
    const float along = st->vel[0] * tx + st->vel[1] * ty;
    return fabsf(along) < 1.0f - st->wall_look_slow ? fabsf(push) : push * (along < 0.0f ? -1.0f : 1.0f);
}

/* Turns view and keys into the frame the movement uses. Returns its yaw; wf, wr and pitch are rewritten to match. */
static float qm_pilot_free_look(const qm_params_t* p, int on_ground, float yaw, float* wf, float* wr, float* pitch,
                                qm_state_t* st) {
    if (!p->wall_run_free_look || on_ground || !(st->wall_running || st->look_active)) {
        st->look_active = st->look_held[0] = st->look_held[1] = 0;
        return yaw;
    }
    const float keys[2] = { *wf, *wr };
    int away = 0;
    for (int i = 0; i < 2; ++i) {
        const int sign = keys[i] > QM_LOOK_KEY_ON ? 1 : keys[i] < -QM_LOOK_KEY_ON ? -1 : 0;
        if (sign == 0 || sign != st->look_held[i] || !st->look_active ||
            (st->wall_running && qm_pilot_look_score(st, i, sign, yaw) >= qm_pilot_look_score(st, i, sign, st->look_yaw[i]))) {
            st->look_yaw[i] = yaw;
        }
        st->look_held[i] = sign;
        away |= sign != 0 && qm_pilot_angle_between(yaw, st->look_yaw[i]) > QM_LOOK_BACK_ANGLE;
    }
    st->look_active = st->wall_running || away;
    if (!st->look_active) {
        st->look_held[0] = st->look_held[1] = 0;
        return yaw;
    }
    const float used = st->look_held[0] ? st->look_yaw[0] : st->look_held[1] ? st->look_yaw[1] : yaw;
    float f0[2], r0[2], f1[2], r1[2], f[2], r[2];
    qm_yaw_basis(st->look_yaw[0], f0, r0);
    qm_yaw_basis(st->look_yaw[1], f1, r1);
    qm_yaw_basis(used, f, r);
    const float x = f0[0] * keys[0] + r1[0] * keys[1], y = f0[1] * keys[0] + r1[1] * keys[1];
    *wf = x * f[0] + y * f[1];
    *wr = x * r[0] + y * r[1];
    *pitch *= qm_pilot_clamp((QM_LOOK_PITCH_NONE - qm_pilot_angle_between(yaw, used)) /
                             (QM_LOOK_PITCH_NONE - QM_LOOK_PITCH_FULL), 0.0f, 1.0f);
    return used;
}

/* The wall turned under the player (a curve): what the keys refer to turns with it. */
static void qm_pilot_free_look_follow(qm_state_t* st, const float old_n[2]) {
    if (st->look_active && st->wall_running) {
        const float turn = atan2f(old_n[0] * st->wall_normal[1] - old_n[1] * st->wall_normal[0],
                                  old_n[0] * st->wall_normal[0] + old_n[1] * st->wall_normal[1]);
        st->look_yaw[0] += turn;
        st->look_yaw[1] += turn;
    }
}

#endif /* QM_PILOT_H */
