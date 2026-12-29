/*
 * pogo_action.c - Pure-C11 third-person pogo-bounce action-platformer feel core.
 * See pogo_action.h for the coordinate frame and stepping contract.
 */

#include "pogo_action.h"

#include <math.h>
#include <string.h>

#define PA_PI  3.14159265358979323846f
#define PA_TAU 6.28318530717958647692f
#define PA_DEG2RAD (PA_PI / 180.0f)
#define PA_RAD2DEG (180.0f / PA_PI)

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static int pa_finite(float v) { return isfinite(v) ? 1 : 0; }

static float pa_sanitize(float v) { return pa_finite(v) ? v : 0.0f; }

static float pa_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float pa_signf(float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }

static float pa_lerpf(float a, float b, float w) { return a + (b - a) * w; }

float pa_move_toward(float from, float to, float delta) {
    if (fabsf(to - from) <= delta) {
        return to;
    }
    return from + pa_signf(to - from) * delta;
}

float pa_lerp_angle(float from, float to, float weight) {
    float diff = fmodf(to - from, PA_TAU);
    float dist = fmodf(2.0f * diff, PA_TAU) - diff;
    return from + dist * weight;
}

static void pa_normalize3(float v[3]) {
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 0.0f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    } else {
        v[0] = v[1] = v[2] = 0.0f;
    }
}

static void pa_facing_dir(float facing_rad, float out[3]) {
    out[0] = sinf(facing_rad);
    out[1] = 0.0f;
    out[2] = cosf(facing_rad);
}

void pa_camera_basis(float yaw_deg, float pitch_deg, float out_right[3], float out_up[3], float out_back[3]) {
    float y = yaw_deg * PA_DEG2RAD;
    float p = pitch_deg * PA_DEG2RAD;
    float sy = sinf(y), cy = cosf(y), sp = sinf(p), cp = cosf(p);
    if (out_right) {
        out_right[0] = cy;
        out_right[1] = 0.0f;
        out_right[2] = -sy;
    }
    if (out_up) {
        out_up[0] = sy * sp;
        out_up[1] = cp;
        out_up[2] = cy * sp;
    }
    if (out_back) {
        out_back[0] = sy * cp;
        out_back[1] = -sp;
        out_back[2] = cy * cp;
    }
}

/* Arm basis used to turn the move stick into a world direction. */
static void pa_move_basis(const pa_params_t* p, const pa_state_t* s, float bx[3], float bz[3]) {
    float pitch = p->quirk_move_basis_pitch ? s->cam_pitch_deg : 0.0f;
    pa_camera_basis(s->cam_yaw_deg, pitch, bx, NULL, bz);
}

int pa_move_direction(const pa_params_t* params, const pa_state_t* state, const float move[2], float out_dir[3]) {
    float bx[3], bz[3];
    float ix = pa_sanitize(move[0]);
    float iy = -pa_sanitize(move[1]); /* stick forward = -basis.z */
    out_dir[0] = out_dir[1] = out_dir[2] = 0.0f;
    if (ix == 0.0f && iy == 0.0f) {
        return 0;
    }
    pa_move_basis(params, state, bx, bz);
    for (int i = 0; i < 3; ++i) {
        out_dir[i] = bx[i] * ix + bz[i] * iy;
    }
    pa_normalize3(out_dir);
    out_dir[1] = 0.0f;
    pa_normalize3(out_dir);
    return (out_dir[0] != 0.0f || out_dir[2] != 0.0f) ? 1 : 0;
}

/* ------------------------------------------------------------------------- */
/* Presets                                                                   */
/* ------------------------------------------------------------------------- */

const char* pa_preset_name(pa_preset_id_t preset) {
    switch (preset) {
    case PA_PRESET_PROTOTYPE: return "Prototype";
    case PA_PRESET_FIXED:     return "Fixed";
    default:                  return "Unknown";
    }
}

const char* pa_preset_key(pa_preset_id_t preset) {
    switch (preset) {
    case PA_PRESET_PROTOTYPE: return "prototype";
    case PA_PRESET_FIXED:     return "fixed";
    default:                  return "unknown";
    }
}

int pa_preset_from_name(const char* name, pa_preset_id_t* out_preset) {
    if (!name || !out_preset) {
        return 0;
    }
    for (int i = 0; i < PA_PRESET_COUNT; ++i) {
        pa_preset_id_t id = (pa_preset_id_t)i;
        if (strcmp(name, pa_preset_key(id)) == 0 || strcmp(name, pa_preset_name(id)) == 0) {
            *out_preset = id;
            return 1;
        }
    }
    return 0;
}

void pa_preset_defaults(pa_preset_id_t preset, pa_params_t* p) {
    if (!p) {
        return;
    }
    memset(p, 0, sizeof(*p));

    /* Movement */
    p->max_speed             = 7.0f;
    p->acceleration          = 21.0f;
    p->air_control           = 0.8f;
    p->ground_friction       = 120.0f;
    p->air_friction          = 5.0f;
    p->sprint_multiplier     = 2.25f;
    p->sprint_boost          = 8.0f;
    p->sprint_burst_cooldown = 0.2f;
    p->sprint_stall_cooldown = 2.0f;
    p->facing_turn_rate      = 12.0f;

    /* Gravity & jump */
    p->gravity               = 20.0f;
    p->fall_gravity_mult     = 1.5f;
    p->low_jump_gravity_mult = 2.0f;
    p->jump_velocity         = 22.0f;
    p->jump_hold_time        = 0.3f;
    p->jump_cut_gravity_mult = 5.0f;
    p->jump_cut_time         = 0.1f;
    p->coyote_time           = 0.15f;

    /* Dash & dive */
    p->dash_speed            = 21.0f;
    p->dash_duration         = 0.15f;
    p->dive_down_speed       = 25.0f;
    p->dive_forward_speed    = 21.0f;

    /* Pogo */
    p->pogo_velocity         = 22.0f;
    p->pogo_gravity_mult     = 1.4f;
    p->pogo_hold_time        = 0.135f;

    /* Hit-stop */
    p->hitstop_time_scale    = 0.05f;
    p->pogo_hitstop          = 0.05f;
    p->hit_hitstop           = 0.1f;

    /* Normal attack hitbox */
    p->attack_window         = 0.1f;
    p->attack_box_offset[0]  = 0.0328f;
    p->attack_box_offset[1]  = -0.382f;
    p->attack_box_offset[2]  = 1.15f;
    p->attack_box_size[0]    = 3.776f;
    p->attack_box_size[1]    = 3.754f;
    p->attack_box_size[2]    = 4.074f;

    /* Combo */
    p->combo_hits            = 3;
    p->combo_window          = 0.8f;
    p->combo_attack_delay    = 0.2f;
    p->combo_cooldown        = 1.0f;
    p->combo_lunge_speed     = 10.0f;
    p->combo_air_float       = 4.0f;

    /* Camera */
    p->base_fov_deg           = 85.0f;
    p->sprint_fov_deg         = 95.0f;
    p->fov_lerp_rate          = 8.0f;
    p->tilt_deg               = 2.0f;
    p->tilt_lerp_rate         = 5.0f;
    p->turn_max               = 2.5f;
    p->turn_deg_per_unit      = 50.0f;
    p->turn_delay             = 0.2f;
    p->turn_ramp              = 3.0f;
    p->manual_override_time   = 0.3f;
    p->auto_pitch_speed       = 20.5f;
    p->pitch_neutral_low_deg  = -35.0f;
    p->pitch_neutral_high_deg = 22.0f;
    p->pitch_min_deg          = -86.0f;
    p->pitch_max_deg          = 86.0f;
    p->mouse_deg_per_px       = 0.05f;
    p->stick_look_deg         = 2.5f; /* 0.05 sensitivity * 50 per frame */
    p->stick_look_threshold_sq = 0.05f;
    p->cam_pivot_offset[0]    = 0.114f;
    p->cam_pivot_offset[1]    = 0.241f;
    p->cam_pivot_offset[2]    = 0.403f;
    p->cam_distance           = 6.0f;

    /* Lock-on */
    p->lock_range            = 20.0f;
    p->lock_min_alignment    = 0.5f;
    p->lock_toggle           = 1;
    p->lock_pitch_limit_deg  = 70.0f;
    p->lock_cam_lerp_rate    = 10.0f;
    p->lock_target_height    = 1.0f;

    /* Quirks */
    p->quirk_dash_double_move       = 1;
    p->quirk_hitstop_short          = 1;
    p->quirk_pogo_any_hit           = 1;
    p->quirk_pogo_double_on_damage  = 1;
    p->quirk_combo_dive_lock_always = 1;
    p->quirk_move_basis_pitch       = 1;
    p->quirk_stick_look_per_frame   = 1;
    p->quirk_dash_no_input_friction = 1;

    if (preset == PA_PRESET_FIXED) {
        p->quirk_dash_double_move       = 0;
        p->quirk_hitstop_short          = 0;
        p->quirk_pogo_any_hit           = 0;
        p->quirk_pogo_double_on_damage  = 0;
        p->quirk_combo_dive_lock_always = 0;
        p->quirk_move_basis_pitch       = 0;
        p->quirk_stick_look_per_frame   = 0;
        p->quirk_dash_no_input_friction = 0;
        p->dash_speed                   = 38.5f;  /* One move per tick: stick dash 6.10 m vs Prototype 6.07 m */
        p->dash_exit_speed              = 15.5f;  /* Prototype stick dash speed at the same point of its end tick */
        p->stick_look_deg               = 150.0f; /* 2.5 deg/frame at the prototype's 60 Hz */
    }
}

void pa_state_init(pa_state_t* s, const pa_params_t* p, float facing_rad, float cam_yaw_deg) {
    if (!s) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->facing_rad  = pa_sanitize(facing_rad);
    s->cam_yaw_deg = pa_sanitize(cam_yaw_deg);
    s->cam_fov_deg = p ? p->base_fov_deg : 85.0f;
    s->lock_id     = -1;
}

void pa_button_edges(uint32_t prev_held, uint32_t held, uint32_t* out_pressed, uint32_t* out_released) {
    if (out_pressed) {
        *out_pressed = held & ~prev_held;
    }
    if (out_released) {
        *out_released = prev_held & ~held;
    }
}

/* ------------------------------------------------------------------------- */
/* Hit-stop                                                                  */
/* ------------------------------------------------------------------------- */

static void pa_request_hitstop(const pa_params_t* p, pa_state_t* s, pa_output_t* out, float duration) {
    float real = p->quirk_hitstop_short ? duration * p->hitstop_time_scale : duration;
    out->events |= PA_EV_HITSTOP;
    out->hitstop_requests++;
    if (duration > out->hitstop_longest) {
        out->hitstop_longest = duration;
    }
    if (real <= 0.0f) {
        return;
    }
    s->hitstop_active = 1;
    if (s->hitstop_count < PA_HITSTOP_MAX_PENDING) {
        s->hitstop_pending[s->hitstop_count++] = real;
    } else {
        /* Full: keep the longest-lived slot list bounded by replacing the shortest. */
        int shortest = 0;
        for (int i = 1; i < s->hitstop_count; ++i) {
            if (s->hitstop_pending[i] < s->hitstop_pending[shortest]) {
                shortest = i;
            }
        }
        if (real > s->hitstop_pending[shortest]) {
            s->hitstop_pending[shortest] = real;
        }
    }
}

float pa_hitstop_update(const pa_params_t* p, pa_state_t* s, float real_dt) {
    if (!p || !s) {
        return 1.0f;
    }
    if (pa_finite(real_dt) && real_dt > 0.0f) {
        int kept = 0;
        int expired = 0;
        for (int i = 0; i < s->hitstop_count; ++i) {
            float left = s->hitstop_pending[i] - real_dt;
            if (left > 0.0f) {
                s->hitstop_pending[kept++] = left;
            } else {
                expired = 1;
            }
        }
        s->hitstop_count = kept;
        if (p->quirk_hitstop_short) {
            /* Each request restores scale 1 when it expires, even if newer ones are pending. */
            if (expired) {
                s->hitstop_active = 0;
            }
        } else if (kept == 0) {
            s->hitstop_active = 0;
        }
    }
    return s->hitstop_active ? p->hitstop_time_scale : 1.0f;
}

/* ------------------------------------------------------------------------- */
/* Lock-on                                                                   */
/* ------------------------------------------------------------------------- */

int pa_select_lock_target(const pa_params_t* p, const pa_state_t* s, const float pos[3],
                          const float move[2], const pa_target_t* targets, int target_count) {
    if (!p || !s || !pos || !targets || target_count <= 0) {
        return -1;
    }
    float bx[3], bz[3], search[3];
    float ix = move ? pa_sanitize(move[0]) : 0.0f;
    float iy = move ? -pa_sanitize(move[1]) : 0.0f;
    if (ix != 0.0f || iy != 0.0f) {
        pa_move_basis(p, s, bx, bz);
        for (int i = 0; i < 3; ++i) {
            search[i] = bx[i] * ix + bz[i] * iy;
        }
        pa_normalize3(search);
        search[1] = 0.0f;
        if (!p->quirk_move_basis_pitch) {
            pa_normalize3(search);
        }
    } else {
        /* No stick: the camera look direction, pitch included. */
        pa_camera_basis(s->cam_yaw_deg, s->cam_pitch_deg, NULL, NULL, bz);
        search[0] = -bz[0];
        search[1] = -bz[1];
        search[2] = -bz[2];
    }

    int   best = -1;
    float best_score = -1.0f;
    for (int i = 0; i < target_count; ++i) {
        if (targets[i].id < 0) continue;
        float d[3] = {targets[i].pos[0] - pos[0], targets[i].pos[1] - pos[1], targets[i].pos[2] - pos[2]};
        if (!pa_finite(d[0]) || !pa_finite(d[1]) || !pa_finite(d[2])) {
            continue;
        }
        float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist > p->lock_range) {
            continue;
        }
        pa_normalize3(d);
        float align = search[0] * d[0] + search[1] * d[1] + search[2] * d[2];
        if (align > p->lock_min_alignment && align > best_score) {
            best_score = align;
            best = i;
        }
    }
    return best;
}

static int pa_find_target(const pa_input_t* in, int32_t id) {
    if (!in->targets || id < 0) {
        return -1;
    }
    for (int i = 0; i < in->target_count; ++i) {
        const pa_target_t* t = &in->targets[i];
        if (t->id == id && pa_finite(t->pos[0]) && pa_finite(t->pos[1]) && pa_finite(t->pos[2])) {
            return i;
        }
    }
    return -1;
}

static void pa_unlock(pa_state_t* s, pa_output_t* out) {
    if (s->locked) {
        out->events |= PA_EV_LOCK_OFF;
    }
    s->locked  = 0;
    s->lock_id = -1;
}

static void pa_try_lock(const pa_params_t* p, const pa_input_t* in, pa_state_t* s, pa_output_t* out) {
    int idx = pa_select_lock_target(p, s, in->pos, in->move, in->targets, in->target_count);
    if (idx >= 0) {
        s->locked  = 1;
        s->lock_id = in->targets[idx].id;
        memcpy(s->lock_pos, in->targets[idx].pos, sizeof(s->lock_pos));
        out->events |= PA_EV_LOCK_ON;
    }
}

/* ------------------------------------------------------------------------- */
/* Physics tick                                                              */
/* ------------------------------------------------------------------------- */

static void pa_pogo(const pa_params_t* p, pa_state_t* s, pa_output_t* out) {
    pa_request_hitstop(p, s, out, p->pogo_hitstop);
    s->dive_locked        = 1;
    s->sprint_stall_timer = 0.0f;
    s->sprint_burst_timer = 0.0f;
    s->pogo_boosting      = 1;
    s->pogo_hold_timer    = p->pogo_hold_time;
    if (s->vel[1] < p->pogo_velocity) {
        s->vel[1] = p->pogo_velocity;
    }
    out->pogo_count++;
    out->events |= PA_EV_POGO;
}

static void pa_combo_attack(const pa_params_t* p, int on_floor, pa_state_t* s, pa_output_t* out) {
    if (p->quirk_combo_dive_lock_always) {
        s->dive_locked = 1;
    }
    if (s->combo_cooldown_timer > 0.0f || s->combo_delay_timer > 0.0f) {
        return;
    }
    s->dive_locked = 1;
    s->combo_count++;
    s->combo_timer       = p->combo_window;
    s->combo_delay_timer = p->combo_attack_delay;

    float f[3];
    pa_facing_dir(s->facing_rad, f);
    s->vel[0] = f[0] * p->combo_lunge_speed;
    s->vel[2] = f[2] * p->combo_lunge_speed;
    if (!on_floor) {
        s->vel[1] = p->combo_air_float;
    }

    out->events |= PA_EV_COMBO_STEP;
    out->combo_step = s->combo_count;
    if (s->combo_count >= p->combo_hits) {
        out->combo_step         = p->combo_hits;
        s->combo_cooldown_timer = p->combo_cooldown;
        s->combo_count          = 0;
    }
}

int pa_step(const pa_params_t* p, const pa_input_t* in, pa_state_t* s, pa_output_t* out) {
    pa_output_t scratch;
    if (!out) {
        out = &scratch;
    }
    memset(out, 0, sizeof(*out));
    if (!p || !in || !s || !pa_finite(in->dt) || in->dt <= 0.0f) {
        if (s) {
            memcpy(out->move_vel, s->vel, sizeof(out->move_vel));
            memcpy(out->kept_vel, s->vel, sizeof(out->kept_vel));
        }
        return 0;
    }
    for (int i = 0; i < 3; ++i) {
        s->vel[i] = pa_sanitize(s->vel[i]);
    }
    if (!pa_finite(s->facing_rad)) {
        s->facing_rad = 0.0f;
    }

    const float dt       = in->dt > 0.1f ? 0.1f : in->dt;
    const int   floor    = in->on_floor ? 1 : 0;
    const uint32_t held  = in->held;
    const uint32_t press = in->pressed;
    const uint32_t rel   = in->released;
    float move[2] = {pa_sanitize(in->move[0]), pa_sanitize(in->move[1])};

    /* 0. Hitbox contacts reported since the last tick (signals arrive before the tick). */
    for (int h = 0; in->hits && h < in->hit_count; ++h) {
        const pa_hit_t* hit = &in->hits[h];
        int first = !floor && (p->quirk_pogo_any_hit || hit->damageable || hit->pogoable);
        if (first) {
            pa_pogo(p, s, out);
        }
        if (hit->damageable) {
            out->events |= PA_EV_HIT_CONFIRM;
            pa_request_hitstop(p, s, out, p->hit_hitstop);
            if (!floor && p->quirk_pogo_double_on_damage) {
                pa_pogo(p, s, out);
            }
        }
    }

    /* 1. Gravity */
    float g = p->gravity;
    if (s->vel[1] < 0.0f) {
        g *= p->fall_gravity_mult;
        s->pogo_boosting = 0;
    } else if (s->vel[1] > 0.0f) {
        if (s->pogo_boosting) {
            s->pogo_hold_timer -= dt;
            int keep = (held & PA_BTN_ATTACK) && s->pogo_hold_timer > 0.0f;
            g *= p->pogo_gravity_mult;
            if (!keep) {
                g *= p->low_jump_gravity_mult;
            }
        } else {
            s->jump_hold_timer -= dt;
            int keep = (held & PA_BTN_JUMP) && s->jump_hold_timer > 0.0f;
            if (rel & PA_BTN_JUMP) {
                s->jump_cut_timer = p->jump_cut_time;
            }
            if (s->jump_cut_timer > 0.0f) {
                s->jump_cut_timer -= dt;
                g *= p->jump_cut_gravity_mult;
            } else if (!keep) {
                g *= p->low_jump_gravity_mult;
            }
        }
    }

    float friction;
    if (!floor && !s->dashing) {
        s->vel[1] -= g * dt;
        friction = p->air_friction;
    } else {
        friction         = p->ground_friction;
        s->pogo_boosting = 0;
        s->jump_cut_timer = 0.0f;
    }

    /* 2. Dash state (the prototype moves an extra time here while dashing) */
    int   double_move = 0;
    float first_vel[3] = {0.0f, 0.0f, 0.0f};
    if (s->dashing) {
        s->dash_timer -= dt;
        if (s->dash_timer <= 0.0f) {
            s->dashing = 0;
            s->vel[0] = pa_move_toward(s->vel[0], 0.0f, friction * dt);
            s->vel[2] = pa_move_toward(s->vel[2], 0.0f, friction * dt);
            if (p->dash_exit_speed > 0.0f) {
                float h = sqrtf(s->vel[0] * s->vel[0] + s->vel[2] * s->vel[2]);
                if (h > p->dash_exit_speed) {
                    float k = p->dash_exit_speed / h;
                    s->vel[0] *= k;
                    s->vel[2] *= k;
                }
            }
            out->events |= PA_EV_DASH_END;
        }
        if (p->quirk_dash_double_move) {
            double_move = 1;
            memcpy(first_vel, s->vel, sizeof(first_vel));
        }
    }

    /* 3. Timers */
    if (floor) {
        s->coyote_timer       = p->coyote_time;
        s->sprint_stall_timer = 0.0f;
        s->sprint_burst_timer = 0.0f;
    } else {
        s->coyote_timer -= dt;
    }
    if (s->sprint_stall_timer > 0.0f) s->sprint_stall_timer -= dt;
    if (s->sprint_burst_timer > 0.0f) s->sprint_burst_timer -= dt;
    if (s->attack_timer > 0.0f) s->attack_timer -= dt;

    if (s->locked) {
        int idx = pa_find_target(in, s->lock_id);
        if (idx < 0) {
            pa_unlock(s, out);
        } else {
            memcpy(s->lock_pos, in->targets[idx].pos, sizeof(s->lock_pos));
        }
    }

    /* 4. Actions */
    if ((press & PA_BTN_JUMP) && (floor || s->coyote_timer > 0.0f)) {
        s->vel[1]          = p->jump_velocity;
        s->coyote_timer    = 0.0f;
        s->jump_hold_timer = p->jump_hold_time;
        s->jump_cut_timer  = 0.0f;
        out->events |= PA_EV_JUMP;
    }

    if (!(held & PA_BTN_DIVE) || floor) {
        s->dive_locked = 0;
    }
    if ((held & PA_BTN_DIVE) && !floor && !s->dive_locked) {
        s->vel[1] = -p->dive_down_speed;
        if (move[0] != 0.0f || move[1] != 0.0f) {
            float f[3];
            pa_facing_dir(s->facing_rad, f);
            s->vel[0] = f[0] * p->dive_forward_speed;
            s->vel[2] = f[2] * p->dive_forward_speed;
        }
        out->events |= PA_EV_DIVE;
    }

    if ((press & PA_BTN_DASH) && !s->dashing) {
        float f[3];
        pa_facing_dir(s->facing_rad, f);
        s->vel[0]     = f[0] * p->dash_speed;
        s->vel[1]     = 0.0f;
        s->vel[2]     = f[2] * p->dash_speed;
        s->dashing    = 1;
        s->dash_timer = p->dash_duration;
        out->events |= PA_EV_DASH;
    }

    if (press & PA_BTN_ATTACK) {
        s->attack_timer = p->attack_window;
        out->events |= PA_EV_ATTACK;
    }

    if (press & PA_BTN_COMBO) {
        pa_combo_attack(p, floor, s, out);
    }

    if (p->lock_toggle) {
        if (press & PA_BTN_LOCK_ON) {
            if (s->locked) {
                pa_unlock(s, out);
            } else {
                pa_try_lock(p, in, s, out);
            }
        }
    } else if (held & PA_BTN_LOCK_ON) {
        if (!s->locked) {
            pa_try_lock(p, in, s, out);
        }
    } else if (s->locked) {
        pa_unlock(s, out);
    }

    /* Combo timers */
    if (s->combo_timer > 0.0f) s->combo_timer -= dt;
    if (s->combo_cooldown_timer > 0.0f) s->combo_cooldown_timer -= dt;
    if (s->combo_delay_timer > 0.0f) s->combo_delay_timer -= dt;
    if (s->combo_timer <= 0.0f) {
        s->combo_count = 0;
    }

    /* 5. Movement & sprint */
    float dir[3];
    int   moving    = pa_move_direction(p, s, move, dir);
    int   sprinting = (held & PA_BTN_SPRINT) ? 1 : 0;
    float target    = sprinting ? p->max_speed * p->sprint_multiplier : p->max_speed;
    float accel     = floor ? p->acceleration : p->acceleration * p->air_control;

    out->fx_dash_trail    = s->dashing || (sprinting && moving);
    out->fx_sprint_ground = floor && sprinting && moving;

    if (moving) {
        int snapped = 0;
        if (press & PA_BTN_SPRINT) {
            if (s->sprint_burst_timer <= 0.0f) {
                s->sprint_burst_timer = p->sprint_burst_cooldown;
                s->vel[0] = dir[0] * (target + p->sprint_boost);
                s->vel[2] = dir[2] * (target + p->sprint_boost);
                snapped = 1;
                out->events |= PA_EV_SPRINT_BURST;
            }
            if (s->sprint_stall_timer <= 0.0f && s->vel[1] < 0.0f) {
                s->sprint_stall_timer = p->sprint_stall_cooldown;
                s->vel[1] = 0.0f;
                out->events |= PA_EV_AIR_STALL;
            }
        }
        if (!snapped) {
            s->vel[0] = pa_move_toward(s->vel[0], dir[0] * target, accel * dt);
            s->vel[2] = pa_move_toward(s->vel[2], dir[2] * target, accel * dt);
        }
        if (!s->locked) {
            float want = atan2f(dir[0], dir[2]);
            s->facing_rad = pa_lerp_angle(s->facing_rad, want, p->facing_turn_rate * dt);
        }
        out->anim = floor ? PA_ANIM_WALK : PA_ANIM_JUMP;
    } else {
        if (!s->dashing || p->quirk_dash_no_input_friction) {
            s->vel[0] = pa_move_toward(s->vel[0], 0.0f, friction * dt);
            s->vel[2] = pa_move_toward(s->vel[2], 0.0f, friction * dt);
        }
        out->anim = floor ? PA_ANIM_IDLE : PA_ANIM_JUMP;
    }

    /* Locked facing: turn toward the target at the same height */
    if (s->locked) {
        float dx = s->lock_pos[0] - in->pos[0];
        float dz = s->lock_pos[2] - in->pos[2];
        if (dx * dx + dz * dz > 1e-8f) {
            s->facing_rad = atan2f(dx, dz);
        }
    }

    /* Output */
    memcpy(out->kept_vel, s->vel, sizeof(out->kept_vel));
    if (double_move) {
        for (int i = 0; i < 3; ++i) {
            out->move_vel[i] = first_vel[i] + s->vel[i];
        }
        out->double_move = 1;
    } else {
        memcpy(out->move_vel, s->vel, sizeof(out->move_vel));
    }
    return 1;
}

void pa_apply_move_result(pa_state_t* s, const pa_output_t* out, const float slid[3]) {
    if (!s || !out || !slid) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        float v = pa_sanitize(slid[i]);
        if (out->double_move) {
            float m = out->move_vel[i];
            if (fabsf(m) > 1e-6f) {
                v = v * (out->kept_vel[i] / m);
            } else {
                v = out->kept_vel[i]; /* Both passes cancel on this axis: nothing to rescale */
            }
        }
        s->vel[i] = v;
    }
}

/* ------------------------------------------------------------------------- */
/* Camera                                                                    */
/* ------------------------------------------------------------------------- */

void pa_camera_step(const pa_params_t* p, const pa_camera_input_t* in, pa_state_t* s) {
    if (!p || !in || !s || !pa_finite(in->dt) || in->dt <= 0.0f) {
        return;
    }
    const float dt = in->dt > 0.25f ? 0.25f : in->dt;
    const float mx = pa_sanitize(in->move[0]);
    const float my = pa_sanitize(in->move[1]);

    if (!pa_finite(s->cam_yaw_deg)) s->cam_yaw_deg = 0.0f;
    if (!pa_finite(s->cam_pitch_deg)) s->cam_pitch_deg = 0.0f;
    if (!pa_finite(s->cam_roll_deg)) s->cam_roll_deg = 0.0f;
    if (!pa_finite(s->cam_fov_deg)) s->cam_fov_deg = p->base_fov_deg;

    /* FOV */
    float fov_target = in->sprint_held ? p->sprint_fov_deg : p->base_fov_deg;
    s->cam_fov_deg = pa_lerpf(s->cam_fov_deg, fov_target, dt * p->fov_lerp_rate);

    if (s->locked) {
        const float* tp = in->has_target_pos ? in->target_pos : s->lock_pos;
        float origin[3] = {in->pos[0] + p->cam_pivot_offset[0], in->pos[1] + p->cam_pivot_offset[1],
                           in->pos[2] + p->cam_pivot_offset[2]};
        float d[3] = {tp[0] - origin[0], tp[1] + p->lock_target_height - origin[1], tp[2] - origin[2]};
        float horiz = sqrtf(d[0] * d[0] + d[2] * d[2]);
        if (pa_finite(horiz) && pa_finite(d[1]) && horiz > 1e-6f) {
            float yaw_t   = atan2f(-d[0], -d[2]);
            float pitch_t = atan2f(d[1], horiz);
            float limit   = p->lock_pitch_limit_deg * PA_DEG2RAD;
            pitch_t = pa_clampf(pitch_t, -limit, limit);
            float w = dt * p->lock_cam_lerp_rate;
            s->cam_yaw_deg   = pa_lerp_angle(s->cam_yaw_deg * PA_DEG2RAD, yaw_t, w) * PA_RAD2DEG;
            s->cam_pitch_deg = pa_lerp_angle(s->cam_pitch_deg * PA_DEG2RAD, pitch_t, w) * PA_RAD2DEG;
        }
        return;
    }

    /* Mouse look (input events arrive before the frame callback) */
    float px = pa_sanitize(in->mouse_px[0]);
    float py = pa_sanitize(in->mouse_px[1]);
    if (px != 0.0f || py != 0.0f) {
        s->manual_timer = p->manual_override_time;
        s->turn_speed   = 0.0f;
        s->cam_yaw_deg   -= px * p->mouse_deg_per_px;
        s->cam_pitch_deg -= py * p->mouse_deg_per_px;
        s->cam_pitch_deg  = pa_clampf(s->cam_pitch_deg, p->pitch_min_deg, p->pitch_max_deg);
    }

    if (s->manual_timer > 0.0f) {
        s->manual_timer -= dt;
    }

    if (s->manual_timer <= 0.0f) {
        if (mx != 0.0f) {
            if (pa_signf(mx) != pa_signf(s->last_move_x) && s->last_move_x != 0.0f) {
                s->turn_speed       = 0.0f;
                s->turn_delay_timer = p->turn_delay;
            }
            s->last_move_x = mx;
            s->turn_delay_timer -= dt;
            if (s->turn_delay_timer <= 0.0f) {
                float want = -mx * p->turn_max;
                s->turn_speed = pa_move_toward(s->turn_speed, want, p->turn_ramp * dt);
                s->cam_yaw_deg += s->turn_speed * p->turn_deg_per_unit * dt;
            }
        } else {
            s->turn_delay_timer = p->turn_delay;
            /* Remember the direction through neutral while the camera coasts.
               A reversal can then cancel momentum just like a direct sign flip. */
            s->turn_speed       = pa_move_toward(s->turn_speed, 0.0f, p->turn_ramp * dt);
            if (s->turn_speed != 0.0f) {
                s->cam_yaw_deg += s->turn_speed * p->turn_deg_per_unit * dt;
            } else {
                s->last_move_x = 0.0f;
            }
        }

        if (mx != 0.0f || my != 0.0f) {
            float pitch = s->cam_pitch_deg;
            if (pitch > p->pitch_neutral_high_deg) {
                s->cam_pitch_deg = pa_move_toward(pitch, p->pitch_neutral_high_deg, dt * p->auto_pitch_speed);
            } else if (pitch < p->pitch_neutral_low_deg) {
                s->cam_pitch_deg = pa_move_toward(pitch, p->pitch_neutral_low_deg, dt * p->auto_pitch_speed);
            }
        }
    }

    /* Strafe tilt */
    s->cam_roll_deg = pa_lerpf(s->cam_roll_deg, -mx * p->tilt_deg, dt * p->tilt_lerp_rate);

    /* Stick look */
    float sx = pa_sanitize(in->look_stick[0]);
    float sy = pa_sanitize(in->look_stick[1]);
    if (sx * sx + sy * sy > p->stick_look_threshold_sq) {
        float rate = p->quirk_stick_look_per_frame ? p->stick_look_deg : p->stick_look_deg * dt;
        s->manual_timer  = p->manual_override_time;
        s->turn_speed    = 0.0f;
        s->cam_yaw_deg   -= sx * rate;
        s->cam_pitch_deg += sy * rate;
        s->cam_pitch_deg  = pa_clampf(s->cam_pitch_deg, p->pitch_min_deg, p->pitch_max_deg);
    }
}

void pa_camera_pose(const pa_params_t* p, const pa_state_t* s, const float char_pos[3],
                    float out_pivot[3], float out_cam_pos[3], float out_forward[3]) {
    float back[3];
    float pivot[3];
    pa_camera_basis(s->cam_yaw_deg, s->cam_pitch_deg, NULL, NULL, back);
    for (int i = 0; i < 3; ++i) {
        pivot[i] = char_pos[i] + p->cam_pivot_offset[i];
        if (out_pivot) out_pivot[i] = pivot[i];
        if (out_cam_pos) out_cam_pos[i] = pivot[i] + back[i] * p->cam_distance;
        if (out_forward) out_forward[i] = -back[i];
    }
}

void pa_attack_box(const pa_params_t* p, const pa_state_t* s, const float char_pos[3],
                   float out_center[3], float out_half[3]) {
    float c = cosf(s->facing_rad), sn = sinf(s->facing_rad);
    const float* o = p->attack_box_offset;
    /* Facing frame: local +Z = facing direction, local +X = (cos f, 0, -sin f) */
    if (out_center) {
        out_center[0] = char_pos[0] + o[0] * c + o[2] * sn;
        out_center[1] = char_pos[1] + o[1];
        out_center[2] = char_pos[2] - o[0] * sn + o[2] * c;
    }
    if (out_half) {
        out_half[0] = p->attack_box_size[0] * 0.5f;
        out_half[1] = p->attack_box_size[1] * 0.5f;
        out_half[2] = p->attack_box_size[2] * 0.5f;
    }
}
