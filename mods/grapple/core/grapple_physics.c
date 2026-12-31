/*
 * grapple_physics.c - Pure-C11 Pathfinder-style grapple physics solver
 *                     in right-handed Z-up meters.
 */

#include "grapple_physics.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

#define GR_PI             3.14159265358979323846f
#define GR_RAD_TO_DEG     (180.0f / GR_PI)
#define GR_MAX_PITCH_RAD  1.55334303f /* 89 deg */
#define GR_MAX_DT_SEC     0.1f
#define GR_MAX_SUB_DT_SEC (1.0f / 240.0f)
#define GR_MIN_EPS        1e-6f
#define GR_DEFAULT_GRAV   19.0f
#define GR_DEFAULT_JUMP   6.8f
#define GR_EARLY_JUMP_MAX 0.30f
#define GR_HU(units)      ((units) * 0.0254f) /* game units to metres */

static int gr_strieq(const char* a, const char* b) {
    if (!a || !b) {
        return 0;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

static float gr_clampf(float v, float lo, float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static float gr_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static int gr_isfinite3(const float v[3]) {
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

static float gr_dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float gr_len3(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float gr_dist3(const float a[3], const float b[3]) {
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];
    float dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static void gr_copy3(float dst[3], const float src[3]) {
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

static float gr_compute_apex_cd(const gr_params_t* params, float travel_2d_m) {
    float span = fmaxf(params->cd_max_dist_m - params->cd_min_dist_m, 1.0f);
    float frac = gr_clampf((travel_2d_m - params->cd_min_dist_m) / span, 0.0f, 1.0f);
    if (params->solver == GR_SOLVER_R5) {
        /* Script charges the base plus a fraction of the whole clip, in
         * integer ammo units. The clip empties before the distance cap. */
        float cost = 100.0f + floorf(300.0f * frac);
        return fminf(cost, 300.0f) / 10.0f;
    }
    return params->cd_min_sec + (params->cd_max_sec - params->cd_min_sec) * frac;
}

const char* gr_preset_name(gr_preset_id_t preset) {
    switch (preset) {
    case GR_PRESET_APEX_AUTHENTIC:  return "Apex Authentic";
    case GR_PRESET_APEX_PLAYGROUND: return "Apex Playground";
    case GR_PRESET_MOMENTUM_02:     return "Momentum 0.2";
    case GR_PRESET_CUSTOM:          return "Custom";
    case GR_PRESET_TITANFALL2:      return "Titanfall 2";
    default:                        return "Unknown";
    }
}

const char* gr_preset_key(gr_preset_id_t preset) {
    switch (preset) {
    case GR_PRESET_APEX_AUTHENTIC:  return "apex_authentic";
    case GR_PRESET_APEX_PLAYGROUND: return "apex_playground";
    case GR_PRESET_MOMENTUM_02:     return "momentum_02";
    case GR_PRESET_CUSTOM:          return "custom";
    case GR_PRESET_TITANFALL2:      return "titanfall2";
    default:                        return "apex_authentic";
    }
}

int gr_preset_from_name(const char* name, gr_preset_id_t* out_preset) {
    if (!name || !out_preset) {
        return 0;
    }
    if (gr_strieq(name, "apex") || gr_strieq(name, "apex_authentic") ||
        gr_strieq(name, "authentic") || gr_strieq(name, "r5")) {
        *out_preset = GR_PRESET_APEX_AUTHENTIC;
        return 1;
    }
    if (gr_strieq(name, "playground") || gr_strieq(name, "apex_playground") ||
        gr_strieq(name, "practice")) {
        *out_preset = GR_PRESET_APEX_PLAYGROUND;
        return 1;
    }
    if (gr_strieq(name, "momentum") || gr_strieq(name, "momentum_02") ||
        gr_strieq(name, "momentum02")) {
        *out_preset = GR_PRESET_MOMENTUM_02;
        return 1;
    }
    if (gr_strieq(name, "titanfall2") || gr_strieq(name, "tf2") || gr_strieq(name, "pilot")) {
        *out_preset = GR_PRESET_TITANFALL2;
        return 1;
    }
    if (gr_strieq(name, "custom")) {
        *out_preset = GR_PRESET_CUSTOM;
        return 1;
    }
    return 0;
}

const char* gr_phase_name(gr_phase_t phase) {
    switch (phase) {
    case GR_IDLE:           return "IDLE";
    case GR_SHOOTING:       return "SHOOTING";
    case GR_ATTACHED_DELAY: return "DELAY";
    case GR_PULLING:        return "PULLING";
    case GR_SWINGING:       return "SWINGING";
    case GR_RETRACTING:     return "RETRACTING";
    default:                return "IDLE";
    }
}

const char* gr_detach_reason_name(gr_detach_reason_t reason) {
    switch (reason) {
    case GR_DETACH_NONE:      return "None";
    case GR_DETACH_CROUCH:    return "Crouch";
    case GR_DETACH_REPRESS:   return "Repress";
    case GR_DETACH_ANGLE:     return "Angle";
    case GR_DETACH_ARRIVAL:   return "Arrival";
    case GR_DETACH_STRETCH:   return "Stretch";
    case GR_DETACH_LOW_SPEED: return "Low Speed";
    case GR_DETACH_LOS:       return "LOS Blocked";
    case GR_DETACH_TIMEOUT:   return "Timeout";
    case GR_DETACH_SAFETY:    return "Safety";
    case GR_DETACH_PASSED:    return "Passed";
    case GR_DETACH_TARGET_LOST: return "Target lost";
    default:                  return "None";
    }
}

const char* gr_jump_grade_name(gr_jump_grade_t grade) {
    switch (grade) {
    case GR_JUMP_NONE:    return "NONE";
    case GR_JUMP_EARLY:   return "EARLY";
    case GR_JUMP_PERFECT: return "PERFECT";
    case GR_JUMP_GOOD:    return "GOOD";
    case GR_JUMP_LATE:    return "LATE";
    default:              return "NONE";
    }
}

void gr_params_defaults(gr_preset_id_t preset, gr_params_t* p) {
    if (!p) {
        return;
    }
    memset(p, 0, sizeof(*p));

    /* Original rope model, including estimated swing and jump tuning */
    p->max_length_m = 21.6f;
    p->max_length_vert_m = 21.6f;
    p->min_range_m = 1.8f;
    p->detach_extra_length_m = 6.5f;
    p->detach_min_dist_m = 1.8f;
    p->eye_height_m = 1.60f;
    p->chest_height_m = 1.00f;
    p->lift_m = 0.635f;

    p->shoot_vel_mps = 50.8f;
    p->instant_attach = 0;
    p->retract_vel_mps = 152.4f;
    p->forced_retract_vel_mps = 76.2f;
    p->fire_buffer_sec = 0.08f;
    p->pull_delay_sec = 0.20f;

    p->initial_slow_frac_xy = 1.00f;
    p->initial_slow_frac_z = 0.40f;
    p->damp_upward_on_attach = 1;
    p->initial_impulse_ground = 8.89f;
    p->initial_impulse_air = 1.27f;
    p->ground_liftoff_min_vz = 1.80f;

    p->pull_accel = 25.4f;
    p->pull_decel = 10.8f;
    p->dont_fight_gravity = 1;
    p->let_gravity_help_cos = 0.80f;
    p->pull_speed_ramp_min = 14.0f;
    p->pull_speed_ramp_max = 20.5f;
    p->swing_speed_ramp_min = 12.0f;
    p->swing_speed_ramp_max = 23.0f;
    p->speed_ramp_time_sec = 1.50f;
    p->swing_enter_angle_deg = 30.0f;
    p->swing_exit_angle_deg = 20.0f;
    p->swing_min_length_m = 3.5f;
    p->swing_pull_scale = 0.15f;
    p->swing_pull_length_m = 7.62f;
    p->centripetal_scale = 1.00f;
    p->centripetal_max_accel = 48.0f;
    p->steer_accel = 16.0f;
    p->swing_max_speed = 26.0f;
    p->swing_gravity_scale = 0.90f;
    p->pull_gravity_scale = 0.85f;
    p->push_under_gravity_mult = 1.50f;
    p->max_speed_cap = 38.0f;

    p->grapple_jump_frac = 1.00f;
    p->grapple_jump_window_sec = 0.22f;
    p->grapple_jump_perfect_sec = 0.12f;
    p->grapple_jump_assist_sec = 0.00f;
    p->grapple_jump_up_bonus = 0.80f;
    p->grapple_jump_pull_bonus = 1.50f;
    p->grapple_jump_cuts_delay = 1;

    p->break_angle_deg = 90.0f;
    p->angle_break_grace_sec = 0.12f;
    p->angle_break_immediate_deg = 105.0f;
    p->detach_debounce_sec = 0.18f;
    p->hold_to_grapple = 0;
    p->low_speed_thresh_mps = 1.50f;
    p->low_speed_time_sec = 0.65f;
    p->los_grace_sec = 0.25f;
    p->los_clearance_m = 0.65f;
    p->max_duration_sec = 5.00f;
    p->safety_max_step_m = 8.00f;
    p->safety_max_dt_sec = 0.15f;
    p->detach_speed_loss = 0.00f;
    p->auto_mantle_sec = 0.25f;
    p->grapple_detach_grants_lurch = 0;

    p->grace_period_sec = 0.25f;
    p->grace_max_travel_m = 2.00f;
    p->cd_min_sec = 10.0f;
    p->cd_max_sec = 30.0f;
    p->cd_min_dist_m = 7.62f;
    p->cd_max_dist_m = 114.3f;
    p->post_track_speed_mps = 12.7f;
    p->post_track_max_sec = 5.0f;
    p->cooldown_scale = 1.00f;

    switch (preset) {
    case GR_PRESET_APEX_AUTHENTIC:
        break;

    case GR_PRESET_APEX_PLAYGROUND:
    case GR_PRESET_CUSTOM:
        p->pull_delay_sec = 0.18f;
        p->initial_impulse_air = 2.00f;
        p->pull_accel = 28.0f;
        p->pull_decel = 9.5f;
        p->pull_speed_ramp_min = 15.0f;
        p->pull_speed_ramp_max = 21.5f;
        p->swing_speed_ramp_min = 13.0f;
        p->swing_speed_ramp_max = 24.5f;
        p->speed_ramp_time_sec = 1.20f;
        p->swing_enter_angle_deg = 28.0f;
        p->swing_exit_angle_deg = 18.0f;
        p->swing_min_length_m = 3.0f;
        p->centripetal_max_accel = 50.0f;
        p->steer_accel = 18.0f;
        p->swing_max_speed = 28.0f;
        p->swing_gravity_scale = 0.85f;
        p->pull_gravity_scale = 0.80f;
        p->grapple_jump_window_sec = 0.24f;
        p->grapple_jump_up_bonus = 1.20f;
        p->grapple_jump_pull_bonus = 2.00f;
        p->break_angle_deg = 95.0f;
        p->angle_break_grace_sec = 0.15f;
        p->angle_break_immediate_deg = 110.0f;
        p->max_speed_cap = 42.0f;
        p->cooldown_scale = 0.00f;
        break;

    case GR_PRESET_MOMENTUM_02:
        p->max_length_m = 32.0f;
        p->max_length_vert_m = 32.0f;
        p->min_range_m = 3.0f;
        p->detach_extra_length_m = 9.6f;
        p->detach_min_dist_m = 1.8f;
        p->lift_m = 0.0f;

        p->shoot_vel_mps = 0.0f;
        p->instant_attach = 1;
        p->retract_vel_mps = 0.0f;
        p->forced_retract_vel_mps = 0.0f;
        p->pull_delay_sec = 0.0f;

        p->initial_slow_frac_xy = 1.00f;
        p->initial_slow_frac_z = 1.00f;
        p->damp_upward_on_attach = 0;
        p->initial_impulse_ground = 8.00f;
        p->initial_impulse_air = 0.00f;
        p->ground_liftoff_min_vz = 3.50f;

        p->pull_accel = 31.0f;
        p->pull_decel = 0.0f;
        p->dont_fight_gravity = 1;
        p->let_gravity_help_cos = 1.00f;
        p->pull_speed_ramp_min = 19.0f;
        p->pull_speed_ramp_max = 19.0f;
        p->swing_speed_ramp_min = 19.0f;
        p->swing_speed_ramp_max = 19.0f;
        p->speed_ramp_time_sec = 0.01f;
        p->swing_enter_angle_deg = 0.0f;
        p->swing_exit_angle_deg = 0.0f;
        p->swing_min_length_m = 1.8f;
        p->swing_pull_scale = 1.00f;
        p->swing_pull_length_m = 0.0f;
        p->centripetal_scale = 1.00f;
        p->centripetal_max_accel = 45.0f;
        p->steer_accel = 16.0f;
        p->swing_max_speed = 36.0f;
        p->swing_gravity_scale = 1.00f;
        p->pull_gravity_scale = 1.00f;
        p->push_under_gravity_mult = 1.00f;
        p->max_speed_cap = 36.0f;

        p->grapple_jump_frac = 1.00f;
        p->grapple_jump_window_sec = 0.24f;
        p->grapple_jump_perfect_sec = 0.12f;
        p->grapple_jump_up_bonus = 8.00f;
        p->grapple_jump_pull_bonus = 5.00f;

        p->break_angle_deg = 180.0f;
        p->angle_break_grace_sec = 0.0f;
        p->angle_break_immediate_deg = 180.0f;
        p->detach_debounce_sec = 0.0f;
        p->hold_to_grapple = 1;
        p->low_speed_thresh_mps = 0.0f;
        p->low_speed_time_sec = 0.0f;
        p->los_grace_sec = 0.0f;
        p->max_duration_sec = 3.00f;

        p->grace_period_sec = 0.0f;
        p->grace_max_travel_m = 0.0f;
        p->cd_min_sec = 2.0f;
        p->cd_max_sec = 8.0f;
        p->cd_min_dist_m = 0.0f;
        p->cd_max_dist_m = 65.0f;
        p->post_track_speed_mps = 999.0f;
        p->post_track_max_sec = 0.0f;
        p->cooldown_scale = 0.25f;
        break;

    case GR_PRESET_TITANFALL2:
        /* Multiplayer pilot. [G] game data, [I] inferred, [T] tuned here.
         * Sources: mods/quake-movement/TITANFALL_INTEGRATION.md */
        p->solver = GR_SOLVER_REEL;
        p->max_length_m = GR_HU(1100.0f);           /* G */
        p->max_length_vert_m = GR_HU(1100.0f);      /* G */
        p->min_range_m = GR_HU(33.0f);              /* G */
        p->detach_extra_length_m = GR_HU(50.0f);    /* G */
        p->detach_min_dist_m = GR_HU(33.0f);        /* G */
        p->lift_m = GR_HU(25.0f);                   /* G */
        p->shoot_vel_mps = GR_HU(3000.0f);          /* G */
        p->retract_vel_mps = GR_HU(6000.0f);        /* G */
        p->forced_retract_vel_mps = GR_HU(3000.0f); /* G */
        p->pull_delay_sec = 0.20f;                  /* G */

        p->initial_slow_frac_xy = 1.0f;             /* G */
        p->initial_slow_frac_z = 0.40f;             /* G */
        p->reel_start_impulse = GR_HU(350.0f);      /* G */
        p->initial_impulse_air = 0.0f;
        p->initial_impulse_ground = GR_HU(50.0f);   /* G: straight up off the floor */

        p->pull_accel = GR_HU(1000.0f);             /* G */
        p->pull_decel = GR_HU(425.0f);              /* G */
        p->dont_fight_gravity = 1;                  /* G */
        p->let_gravity_help_cos = 0.80f;            /* G */
        p->pull_speed_ramp_min = GR_HU(50.0f);      /* G */
        p->pull_speed_ramp_max = GR_HU(800.0f);     /* G */
        p->speed_ramp_time_sec = 1.50f;             /* G */

        p->reel_arrive_slow_m = GR_HU(33.0f);       /* G */
        p->reel_arrive_fast_m = GR_HU(50.0f);       /* G */
        p->reel_arrive_boost = GR_HU(300.0f);       /* G */
        p->reel_away_speed = GR_HU(500.0f);         /* G */
        p->reel_away_boost = GR_HU(200.0f);         /* G */
        p->reel_release_loss = GR_HU(300.0f);       /* G */
        p->reel_release_loss_floor = GR_HU(460.0f); /* G */
        p->low_speed_thresh_mps = GR_HU(250.0f);    /* G */
        p->low_speed_time_sec = 1.50f;              /* G */
        p->reel_slow_wall_sec = 1.20f;              /* G */
        p->reel_slow_ground_sec = 0.70f;            /* G */
        p->reel_gravity_min = 0.25f;                /* G */
        p->reel_gravity_max = 0.70f;                /* G */
        p->reel_push_under = 2.0f;                  /* G */
        p->reel_air_speed = GR_HU(420.0f);          /* G */
        p->reel_air_accel = GR_HU(650.0f);          /* G */

        p->power_max = 100.0f;                      /* G */
        p->power_cost = 50.0f;                      /* G; two uses per charge is inferred from it */
        p->power_regen = 3.0f;                      /* G */
        p->power_regen_delay_sec = 3.0f;            /* G */

        p->los_grace_sec = 0.35f;                   /* T: the game bends the rope around corners instead */
        p->detach_debounce_sec = 0.0f;
        p->break_angle_deg = 180.0f;
        p->angle_break_immediate_deg = 180.0f;
        p->max_duration_sec = 0.0f;
        p->max_speed_cap = 0.0f;
        p->auto_mantle_sec = 0.0f;
        p->grapple_jump_window_sec = 0.0f;
        break;

    default:
        break;
    }
}

/* Human engine defaults and pilot_survival_grapple settings. See PORTING.md. */
void gr_params_r5(gr_params_t* p) {
    if (!p) return;
    p->solver = GR_SOLVER_R5;
    p->grace_period_sec = 0; /* distance charge begins on contact */
    p->max_length_m = p->max_length_vert_m = GR_HU(850.0f);
    p->detach_extra_length_m = GR_HU(256.0f);
    p->min_range_m = p->detach_min_dist_m = GR_HU(33.0f);
    p->reel_arrive_fast_m = GR_HU(50.0f);
    p->ground_liftoff_min_vz = GR_HU(200.0f);
    p->reel_arrive_boost = GR_HU(300.0f);
    p->pull_delay_sec = 0.20f;
    p->reel_start_impulse = GR_HU(350.0f);
    p->initial_impulse_ground = GR_HU(50.0f);
    p->initial_impulse_air = 0.0f;
    p->pull_accel = GR_HU(1500.0f);
    p->pull_decel = GR_HU(425.0f);
    p->pull_speed_ramp_min = GR_HU(50.0f);
    p->pull_speed_ramp_max = GR_HU(800.0f);
    p->speed_ramp_time_sec = 1.5f;
    p->reel_gravity_min = 0.25f;
    p->reel_gravity_max = 0.70f;
    p->reel_push_under = 2.0f;
    p->reel_air_speed = GR_HU(420.0f);
    p->steer_accel = GR_HU(650.0f);
    p->reel_away_speed = GR_HU(500.0f);
    p->reel_away_boost = GR_HU(200.0f);
    p->reel_release_loss = GR_HU(300.0f);
    p->reel_release_loss_floor = GR_HU(460.0f);
    p->low_speed_thresh_mps = GR_HU(250.0f);
    p->low_speed_time_sec = 1.5f;
    p->reel_slow_ground_sec = 0.7f;
    p->detach_debounce_sec = 0.5f;
    p->swing_pull_scale = 1.0f;
}

void gr_state_init(gr_state_t* state, const gr_params_t* params) {
    if (!state) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->phase = GR_IDLE;
    state->last_detach_reason = GR_DETACH_NONE;
    state->last_jump_grade = GR_JUMP_NONE;
    if (params && params->solver == GR_SOLVER_REEL) {
        state->power = params->power_max;
        state->gravity_frac = 1.0f;
    }
}

int gr_is_reeling(const gr_params_t* params, const gr_state_t* state) {
    return (params && state && params->solver == GR_SOLVER_REEL && state->phase == GR_PULLING) ? 1 : 0;
}

int gr_max_charges(const gr_params_t* params) {
    if (!params || params->solver != GR_SOLVER_REEL || params->power_cost <= 0.0f) {
        return 1;
    }
    return (int)(params->power_max / params->power_cost + 0.01f);
}

int gr_charges(const gr_params_t* params, const gr_state_t* state) {
    if (!params || !state) {
        return 0;
    }
    if (params->cooldown_scale <= 0.0f) {
        return gr_max_charges(params);
    }
    if (params->solver == GR_SOLVER_REEL && params->power_cost > 0.0f) {
        return (int)(state->power / params->power_cost + 1e-3f);
    }
    return (!state->is_post_tracking && state->cooldown_remaining_sec <= 0.0f) ? 1 : 0;
}

int gr_is_attached(const gr_state_t* state) {
    if (!state) {
        return 0;
    }
    return (state->phase == GR_ATTACHED_DELAY ||
            state->phase == GR_PULLING ||
            state->phase == GR_SWINGING) ? 1 : 0;
}

void gr_camera_basis(
    float cam_yaw_rad,
    float cam_pitch_rad,
    float out_fwd_3d[3],
    float out_fwd_xy[3],
    float out_right_xy[3])
{
    float yaw = isfinite(cam_yaw_rad) ? cam_yaw_rad : 0.0f;
    float pitch = isfinite(cam_pitch_rad)
        ? gr_clampf(cam_pitch_rad, -GR_MAX_PITCH_RAD, GR_MAX_PITCH_RAD)
        : 0.0f;
    float sy = sinf(yaw);
    float cy = cosf(yaw);
    float sp = sinf(pitch);
    float cp = cosf(pitch);

    if (out_fwd_3d) {
        out_fwd_3d[0] = -sy * cp;
        out_fwd_3d[1] =  cy * cp;
        out_fwd_3d[2] =  sp;
    }
    if (out_fwd_xy) {
        out_fwd_xy[0] = -sy;
        out_fwd_xy[1] =  cy;
        out_fwd_xy[2] =  0.0f;
    }
    if (out_right_xy) {
        out_right_xy[0] = cy;
        out_right_xy[1] = sy;
        out_right_xy[2] = 0.0f;
    }
}

static void gr_update_preview(
    const gr_params_t* params,
    const gr_input_t*  input,
    const float        eye_pos[3],
    const float        cam_fwd_3d[3],
    gr_state_t*        st,
    float              out_hit_normal[3])
{
    st->preview_in_range = 0;
    st->preview_target_id = 0;
    st->preview_dist_m = 0.0f;
    st->preview_point[0] = eye_pos[0];
    st->preview_point[1] = eye_pos[1];
    st->preview_point[2] = eye_pos[2];
    if (out_hit_normal) {
        out_hit_normal[0] = 0.0f;
        out_hit_normal[1] = 0.0f;
        out_hit_normal[2] = 1.0f;
    }

    if (!input->raycast || params->max_length_m <= 0.0f) {
        return;
    }

    gr_raycast_hit_t hit;
    memset(&hit, 0, sizeof(hit));
    if (!input->raycast(eye_pos, cam_fwd_3d, params->max_length_m, &hit, input->raycast_ctx)) {
        return;
    }
    if (!hit.hit || !gr_isfinite3(hit.point)) {
        return;
    }

    float dist_3d = gr_dist3(hit.point, eye_pos);
    float dz = fabsf(hit.point[2] - eye_pos[2]);
    if (dist_3d < params->min_range_m - 1e-4f ||
        dist_3d > params->max_length_m + 1e-3f ||
        dz > params->max_length_vert_m + 1e-3f) {
        return;
    }

    st->preview_in_range = 1;
    st->preview_target_id = hit.target_id;
    st->preview_dist_m = dist_3d;
    gr_copy3(st->preview_point, hit.point);
    if (out_hit_normal && gr_isfinite3(hit.normal)) {
        float nlen = gr_len3(hit.normal);
        if (nlen > GR_MIN_EPS) {
            out_hit_normal[0] = hit.normal[0] / nlen;
            out_hit_normal[1] = hit.normal[1] / nlen;
            out_hit_normal[2] = hit.normal[2] / nlen;
        }
    }
}

/* ---- Reel solver (Titanfall 2 pilot) ----------------------------------------------------- */

static void gr_reel_recharge(const gr_params_t* params, float dt, gr_state_t* st) {
    st->since_pull_sec = fminf(st->since_pull_sec + dt, 1000.0f);
    if (params->cooldown_scale <= 0.0f) {
        st->power = params->power_max;
    } else if (st->since_pull_sec > params->power_regen_delay_sec) {
        /* Only the part of this tick after the delay counts, so the result ignores tick rate */
        float t = fminf(dt, st->since_pull_sec - params->power_regen_delay_sec);
        st->power = fminf(params->power_max, st->power + params->power_regen / params->cooldown_scale * t);
    }
    st->cooldown_remaining_sec = 0.0f;
    float missing = params->power_cost - st->power;
    if (missing > 1e-3f && params->power_regen > 0.0f) {
        st->cooldown_remaining_sec = missing / params->power_regen * params->cooldown_scale +
                                     fmaxf(0.0f, params->power_regen_delay_sec - st->since_pull_sec);
    }
}

static void gr_reduce_release_speed(const gr_params_t* params, gr_state_t* st) {
    float spd = gr_len3(st->vel);
    if (spd > params->reel_release_loss_floor) {
        float s = fmaxf(spd - params->reel_release_loss, params->reel_release_loss_floor) / spd;
        st->vel[0] *= s;
        st->vel[1] *= s;
        st->vel[2] *= s;
    }
}

static void gr_reel_release(const gr_params_t* params, gr_detach_reason_t reason, int slow_down, gr_state_t* st) {
    st->target_id = 0;
    st->last_detach_reason = reason;
    st->just_detached = 1;
    st->vel_modified = 1;
    st->gravity_frac = 1.0f;
    if (slow_down) gr_reduce_release_speed(params, st);
    st->phase = params->forced_retract_vel_mps > 0.0f ? GR_RETRACTING : GR_IDLE;
    st->retract_vel_active = params->forced_retract_vel_mps;
}

static void gr_reel_boost_up(float boost, gr_state_t* st) {
    if (st->vel[2] < boost) {
        st->vel[2] = fminf(st->vel[2] + boost, boost);
    }
}

/* Unit direction from the eye to just above the hook */
static void gr_reel_dir(const float eye[3], const gr_state_t* st, float n[3]) {
    float len = 0.0f;
    for (int i = 0; i < 3; ++i) {
        n[i] = st->pull_target[i] - eye[i];
    }
    len = gr_len3(n);
    if (len < 1e-4f) {
        n[0] = n[1] = 0.0f;
        n[2] = 1.0f;
        return;
    }
    n[0] /= len;
    n[1] /= len;
    n[2] /= len;
}

static void gr_reel_begin_pull(const gr_params_t* params, const float n[3], int on_ground, gr_state_t* st) {
    float along = fmaxf(gr_dot3(st->vel, n), 0.0f);
    const float slow[3] = { params->initial_slow_frac_xy, params->initial_slow_frac_xy, params->initial_slow_frac_z };
    for (int i = 0; i < 3; ++i) {
        st->vel[i] = (st->vel[i] - n[i] * along) * slow[i] + n[i] * along;
    }
    float closing = gr_dot3(st->vel, n);
    if (closing < params->pull_speed_ramp_min) {
        float add = fminf(fmaxf(closing + params->reel_start_impulse, 0.0f), params->pull_speed_ramp_min) - closing;
        for (int i = 0; i < 3; ++i) {
            st->vel[i] += n[i] * add;
        }
    }
    if (on_ground) {
        st->vel[2] += fmaxf(-st->vel[2], 0.0f) + params->initial_impulse_ground;
        st->release_ground = 1;
    }
    st->phase = GR_PULLING;
    st->delay_completed = 1;
    st->pull_elapsed_sec = 0.0f;
    st->low_speed_timer = 0.0f;
    st->since_pull_sec = 0.0f;
    st->power = fmaxf(0.0f, st->power - params->power_cost);
    gr_copy3(st->check_vel, st->vel);
}

/* Speed toward the hook builds up to a rising target. Sideways speed is damped, except falling and
 * except the part along the view, which is what lets the player swing by looking past the hook. */
static void gr_reel_pull(const gr_params_t* params, const float n[3], const float view[3], float dt, gr_state_t* st) {
    float along = gr_dot3(st->vel, n);
    float side[3], keep[3] = { 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < 3; ++i) {
        side[i] = st->vel[i] - n[i] * along;
    }
    if (params->dont_fight_gravity) {
        keep[2] = fminf(side[2], 0.0f);
        side[2] -= keep[2];
    }
    float wanted = gr_dot3(side, view);
    if (wanted > 0.0f) {
        for (int i = 0; i < 3; ++i) {
            keep[i] += view[i] * wanted;
            side[i] -= view[i] * wanted;
        }
    }
    float len = gr_len3(side);
    float left = len > 1e-5f ? fmaxf(len - params->pull_decel * dt, 0.0f) / len : 0.0f;

    float ramp = gr_clampf((st->pull_elapsed_sec + 0.5f * dt) / fmaxf(params->speed_ramp_time_sec, 0.01f), 0.0f, 1.0f);
    float target = gr_lerpf(params->pull_speed_ramp_min, params->pull_speed_ramp_max, ramp);
    if (target > along) {
        along = fminf(along + params->pull_accel * dt, target);
    }
    float was_up = st->vel[2];
    for (int i = 0; i < 3; ++i) {
        st->vel[i] = n[i] * along + side[i] * left + keep[i];
    }
    if (params->dont_fight_gravity) {
        st->vel[2] = fmaxf(was_up, st->vel[2]); /* falling is left to gravity */
    }
    st->pull_elapsed_sec += dt;
}

static float gr_reel_gravity(const gr_params_t* params, const float n[3], const float view[3],
                             const float wish[2], float wish_forward) {
    if (n[2] < 0.0f && -n[2] > params->let_gravity_help_cos) {
        return 1.0f; /* hook is well below: gravity helps */
    }
    float flat = hypotf(n[0], n[1]);
    float away = 0.0f, under = 0.0f;
    if (flat > 1e-4f) {
        away = -(wish[0] * n[0] + wish[1] * n[1]) / flat;
        /* Looking below the hook and pushing that way */
        const float up[3] = { -n[0] * n[2] / flat, -n[1] * n[2] / flat, flat };
        under = -gr_dot3(up, view) * wish_forward *
                gr_clampf(-10.0f * wish_forward * view[2], 0.0f, 1.0f) * params->reel_push_under;
    }
    float t = fmaxf(gr_clampf(under, 0.0f, 1.0f), gr_clampf(away, 0.0f, 1.0f));
    return gr_lerpf(params->reel_gravity_min, params->reel_gravity_max, t);
}

/* One tick while the hook is attached. Changes st->vel only; the host moves the player. */
static void gr_reel_attached_step(const gr_params_t* params, const gr_input_t* input, const float eye[3],
                                  const float feet[3], const float view[3], const float wish[2],
                                  float wish_forward, float dt, int just_attached, gr_state_t* st) {
    float n[3];
    gr_reel_dir(eye, st, n);
    const float dist = fminf(gr_dist3(st->anchor_pos, eye), gr_dist3(st->anchor_pos, feet));
    const int pulling = st->delay_completed;
    st->live_rope_len_m = dist;
    st->look_angle_deg = acosf(gr_clampf(gr_dot3(view, n), -1.0f, 1.0f)) * GR_RAD_TO_DEG;

    gr_detach_reason_t reason = GR_DETACH_NONE;
    if (input->crouch_pressed) {
        reason = GR_DETACH_CROUCH;
    } else if (!just_attached && (params->hold_to_grapple ? !input->grapple_held : input->grapple_pressed)) {
        reason = GR_DETACH_REPRESS;
    } else if (dist > params->max_length_m + params->detach_extra_length_m) {
        reason = GR_DETACH_STRETCH;
    } else {
        const float closing = gr_dot3(st->vel, n);
        const float near_m = params->reel_arrive_slow_m;
        const float reach = near_m + closing / fmaxf(params->pull_speed_ramp_max, 0.01f) * 1.5f *
                            (params->reel_arrive_fast_m - near_m);
        if (dist < near_m || (dist < params->reel_arrive_fast_m && dist < reach)) {
            reason = GR_DETACH_ARRIVAL;
            if (pulling) {
                gr_reel_boost_up(params->reel_arrive_boost, st);
            }
        } else if (pulling) {
            const int away = closing < 0.0f;
            const int turned_away = view[2] < 0.0f && gr_dot3(view, n) < 0.0f && view[0] * n[0] + view[1] * n[1] < 0.0f;
            /* Turned away and no longer gaining height from the rope */
            const float* was = st->check_vel;
            const int still_lifting = st->vel[2] >= was[2] && st->vel[0] * was[0] + st->vel[1] * was[1] > 0.0f;
            const int done = turned_away && was[2] >= 0.0f && !still_lifting;
            if (away && (done || -closing > params->reel_away_speed)) {
                gr_reel_boost_up(params->reel_away_boost, st);
                reason = GR_DETACH_PASSED;
            } else if (done) {
                reason = GR_DETACH_PASSED;
            }
            if (closing > params->low_speed_thresh_mps) {
                st->low_speed_timer = 0.0f;
            } else {
                st->low_speed_timer += dt;
                const float limit = input->wall_running ? params->reel_slow_wall_sec
                                    : input->on_ground  ? params->reel_slow_ground_sec
                                                        : params->low_speed_time_sec;
                if (reason == GR_DETACH_NONE && st->low_speed_timer > limit) {
                    reason = GR_DETACH_LOW_SPEED;
                }
            }
        }
    }

    if (reason == GR_DETACH_NONE && input->raycast && dist > GR_HU(33.0f)) {
        /* Aim just off the surface, so a rope lying along a wall does not graze it */
        float dir[3], end[3];
        for (int i = 0; i < 3; ++i) {
            end[i] = st->anchor_pos[i] + st->anchor_normal[i] * 0.10f;
        }
        const float rope = gr_dist3(end, eye);
        for (int i = 0; i < 3; ++i) {
            dir[i] = (end[i] - eye[i]) / fmaxf(rope, 1e-3f);
        }
        gr_raycast_hit_t hit;
        memset(&hit, 0, sizeof(hit));
        const int blocked = input->raycast(eye, dir, rope, &hit, input->raycast_ctx) && hit.hit &&
                            (!st->target_id || hit.target_id != st->target_id) &&
                            gr_isfinite3(hit.point) && gr_dist3(hit.point, eye) < rope - 0.5f;
        st->los_blocked_timer = blocked ? st->los_blocked_timer + dt : 0.0f;
        if (st->los_blocked_timer > params->los_grace_sec) {
            reason = GR_DETACH_LOS;
        }
    }
    gr_copy3(st->check_vel, st->vel);
    if (reason != GR_DETACH_NONE) {
        gr_reel_release(params, reason, pulling, st);
        return;
    }

    st->attach_age_sec += dt;
    if (!st->delay_completed) {
        if (st->attach_age_sec + 1e-6f < params->pull_delay_sec) {
            st->phase = GR_ATTACHED_DELAY;
            return;
        }
        dt = gr_clampf(st->attach_age_sec - params->pull_delay_sec, 0.0f, dt);
        gr_reel_begin_pull(params, n, input->on_ground, st);
    }
    int steps = (int)ceilf(dt / GR_MAX_SUB_DT_SEC - 1e-4f);
    for (int i = 0; i < steps; ++i) {
        gr_reel_pull(params, n, view, dt / (float)steps, st);
    }
    st->phase = GR_PULLING;
    st->vel_modified = 1;
    st->gravity_frac = gr_reel_gravity(params, n, view, wish, wish_forward);
    st->peak_launch_speed_mps = fmaxf(st->peak_launch_speed_mps, gr_len3(st->vel));
}

static void gr_apply_attach(
    const gr_params_t* params,
    const gr_input_t*  input,
    const float        chest_pos[3],
    const float        hit_point[3],
    const float        hit_normal[3],
    float              t_hit_in_tick,
    gr_state_t*        st)
{
    gr_copy3(st->anchor_pos, hit_point);
    gr_copy3(st->hook_pos, hit_point);
    if (hit_normal && gr_isfinite3(hit_normal)) {
        float nlen = gr_len3(hit_normal);
        if (nlen > GR_MIN_EPS) {
            st->anchor_normal[0] = hit_normal[0] / nlen;
            st->anchor_normal[1] = hit_normal[1] / nlen;
            st->anchor_normal[2] = hit_normal[2] / nlen;
        } else {
            st->anchor_normal[0] = 0.0f;
            st->anchor_normal[1] = 0.0f;
            st->anchor_normal[2] = 1.0f;
        }
    } else {
        st->anchor_normal[0] = 0.0f;
        st->anchor_normal[1] = 0.0f;
        st->anchor_normal[2] = 1.0f;
    }

    st->pull_target[0] = hit_point[0];
    st->pull_target[1] = hit_point[1];
    st->pull_target[2] = hit_point[2] + params->lift_m;

    st->attach_dist_m = gr_dist3(st->anchor_pos, chest_pos);
    st->live_rope_len_m = st->attach_dist_m;
    st->attach_age_sec = 0.0f;
    st->pull_elapsed_sec = 0.0f;
    st->total_track_elapsed_sec = 0.0f;
    st->low_speed_timer = 0.0f;
    st->los_blocked_timer = 0.0f;
    st->delay_completed = (params->pull_delay_sec <= 0.0f) ? 1 : 0;
    st->phase = st->delay_completed ? GR_PULLING : GR_ATTACHED_DELAY;
    st->just_attached = 1;
    if (params->solver == GR_SOLVER_REEL) {
        /* Speed only changes once the pull starts, in gr_reel_attached_step */
        st->delay_completed = 0;
        st->phase = GR_ATTACHED_DELAY;
        st->pre_attach_jump_active = 0;
        st->pre_attach_jump_elapsed_sec = 0.0f;
        return;
    }
    /* Classify pre-attach early jump (jumped during hook flight before contact) */
    if (st->pre_attach_jump_active && !input->jump_pressed) {
        float early_sec = st->pre_attach_jump_elapsed_sec + t_hit_in_tick;
        if (early_sec <= GR_EARLY_JUMP_MAX) {
            st->last_jump_grade = GR_JUMP_EARLY;
            st->last_jump_delta_ms = -early_sec * 1000.0f;
        }
    }
    st->pre_attach_jump_active = 0;
    st->pre_attach_jump_elapsed_sec = 0.0f;

    if (params->solver == GR_SOLVER_R5) {
        st->delay_completed = 0;
        st->phase = GR_ATTACHED_DELAY;
        st->gravity_frac = 1.0f;
        /* First contact sets a vertical floor, even when falling. Faster
         * upward motion survives. The impulse along the line comes later. */
        st->vel[2] = fmaxf(st->vel[2], params->ground_liftoff_min_vz);
        st->vel_modified = 1;
        st->release_ground = input->on_ground;
        return;
    }
    st->vel_modified = 1;
    /* On-attach velocity conditioning (R5 initialSlowFrac + initialImpulse) */
    st->vel[0] *= params->initial_slow_frac_xy;
    st->vel[1] *= params->initial_slow_frac_xy;
    if (st->vel[2] < 0.0f || params->damp_upward_on_attach) {
        st->vel[2] *= params->initial_slow_frac_z;
    }

    float delta[3] = {
        st->pull_target[0] - chest_pos[0],
        st->pull_target[1] - chest_pos[1],
        st->pull_target[2] - chest_pos[2]
    };
    float dist = gr_len3(delta);
    float n[3] = { 0.0f, 1.0f, 0.0f };
    if (dist > 1e-4f) {
        n[0] = delta[0] / dist;
        n[1] = delta[1] / dist;
        n[2] = delta[2] / dist;
    }

    float init_imp = input->on_ground
        ? params->initial_impulse_ground
        : params->initial_impulse_air;
    float radial_now = gr_dot3(st->vel, n);
    float kick = fmaxf(0.0f, init_imp - fmaxf(0.0f, radial_now));
    st->vel[0] += n[0] * kick;
    st->vel[1] += n[1] * kick;
    st->vel[2] += n[2] * kick;

    if (input->on_ground) {
        if (st->vel[2] < params->ground_liftoff_min_vz) {
            st->vel[2] = params->ground_liftoff_min_vz;
        }
        st->release_ground = 1;
    }

    float spd = gr_len3(st->vel);
    if (spd > st->peak_launch_speed_mps) {
        st->peak_launch_speed_mps = spd;
    }
}

static void gr_apply_detach(
    const gr_params_t* params,
    gr_detach_reason_t reason,
    gr_state_t*        st)
{
    st->target_id = 0;
    if (params->solver == GR_SOLVER_REEL) {
        gr_reel_release(params, reason, 0, st);
        return;
    }
    st->last_detach_reason = reason;
    st->just_detached = 1;
    st->vel_modified = 1;
    st->slingshot_active = 0;
    st->post_detach_mantle_timer = fmaxf(0.0f, params->auto_mantle_sec);

    if (params->grapple_detach_grants_lurch) {
        st->request_lurch_window = 1;
    }

    /* Repress, movement cancel and ordinary automatic exits request
     * the same 3D speed loss, gated on the active pull bit. */
    if (params->solver == GR_SOLVER_R5 && st->delay_completed &&
        reason != GR_DETACH_TARGET_LOST && reason != GR_DETACH_SAFETY) {
        gr_reduce_release_speed(params, st);
    }
    if (params->detach_speed_loss > 0.0f) {
        float keep = gr_clampf(1.0f - params->detach_speed_loss, 0.0f, 1.0f);
        st->vel[0] *= keep;
        st->vel[1] *= keep;
        st->vel[2] *= keep;
    }

    float spd3 = gr_len3(st->vel);
    if (spd3 > st->peak_launch_speed_mps) {
        st->peak_launch_speed_mps = spd3;
    }

    /* Original practice model refund: cancelled quickly without meaningful travel */
    int refunded = (params->grace_period_sec > 0.0f &&
                    st->attach_age_sec <= params->grace_period_sec + 1e-5f &&
                    st->travel_2d_m < params->grace_max_travel_m);
    if (refunded) {
        st->apex_cd_equiv_sec = 0.0f;
        st->cooldown_remaining_sec = 0.0f;
        st->is_post_tracking = 0;
    } else {
        st->apex_cd_equiv_sec = gr_compute_apex_cd(params, st->travel_2d_m);
        if (params->post_track_max_sec > 0.0f &&
            st->total_track_elapsed_sec < params->post_track_max_sec &&
            spd3 > params->post_track_speed_mps) {
            st->is_post_tracking = 1;
            st->cooldown_remaining_sec = 0.0f;
        } else {
            st->is_post_tracking = 0;
            st->cooldown_remaining_sec = st->apex_cd_equiv_sec * fmaxf(0.0f, params->cooldown_scale);
        }
    }

    if (params->forced_retract_vel_mps > 0.0f) {
        st->phase = GR_RETRACTING;
        st->retract_vel_active = params->forced_retract_vel_mps;
    } else {
        st->phase = GR_IDLE;
        st->retract_vel_active = 0.0f;
    }
}

void gr_cancel(const gr_params_t* params, gr_state_t* state) {
    if (state && params) {
        state->target_id = state->target_moved = state->preview_target_id = 0;
    }
    if (!params || !state || state->phase == GR_IDLE || state->phase == GR_RETRACTING) {
        return;
    }
    state->gravity_frac = 1.0f;
    state->last_detach_reason = GR_DETACH_NONE;
    state->phase = params->forced_retract_vel_mps > 0.0f ? GR_RETRACTING : GR_IDLE;
    state->retract_vel_active = params->forced_retract_vel_mps;
}

static void gr_cap_speed3(float vel[3], float cap) {
    if (cap <= 0.0f) {
        return;
    }
    float spd = gr_len3(vel);
    if (spd > cap) {
        float s = cap / spd;
        vel[0] *= s;
        vel[1] *= s;
        vel[2] *= s;
    }
}

static void gr_integrate_delay_substep(
    const gr_params_t* params,
    float              chest_h,
    float              qm_gravity,
    float              sub_dt,
    float              sim_pos[3],
    gr_state_t*        st)
{
    float chest[3] = { sim_pos[0], sim_pos[1], sim_pos[2] + chest_h };
    float delta[3] = {
        st->pull_target[0] - chest[0],
        st->pull_target[1] - chest[1],
        st->pull_target[2] - chest[2]
    };
    float dist = gr_len3(delta);
    if (dist > 1e-4f) {
        float n[3] = { delta[0] / dist, delta[1] / dist, delta[2] / dist };
        float v_rad = gr_dot3(st->vel, n);
        if (v_rad < 0.0f && dist > st->attach_dist_m) {
            float dv_arrest = fminf(params->pull_accel * sub_dt, -v_rad);
            st->vel[0] += n[0] * dv_arrest;
            st->vel[1] += n[1] * dv_arrest;
            st->vel[2] += n[2] * dv_arrest;
        }
    }

    st->vel[2] -= (qm_gravity * params->pull_gravity_scale) * sub_dt;
    gr_cap_speed3(st->vel, params->max_speed_cap);

    sim_pos[0] += st->vel[0] * sub_dt;
    sim_pos[1] += st->vel[1] * sub_dt;
    sim_pos[2] += st->vel[2] * sub_dt;

    st->attach_age_sec += sub_dt;
    st->total_track_elapsed_sec += sub_dt;
    st->phase = GR_ATTACHED_DELAY;
}

static void gr_integrate_active_substep(
    const gr_params_t* params,
    float              chest_h,
    float              qm_gravity,
    const float        cam_fwd_3d[3],
    const float        wishdir[2],
    int                has_wish,
    float              wf,
    float              wr,
    float              sub_dt,
    float              sim_pos[3],
    gr_state_t*        st)
{
    float chest[3] = { sim_pos[0], sim_pos[1], sim_pos[2] + chest_h };
    float delta[3] = {
        st->pull_target[0] - chest[0],
        st->pull_target[1] - chest[1],
        st->pull_target[2] - chest[2]
    };
    float dist = gr_len3(delta);
    float n[3] = { 0.0f, 1.0f, 0.0f };
    if (dist > 1e-4f) {
        n[0] = delta[0] / dist;
        n[1] = delta[1] / dist;
        n[2] = delta[2] / dist;
    }

    float cos_look = gr_clampf(gr_dot3(cam_fwd_3d, n), -1.0f, 1.0f);
    float look_angle_deg = acosf(cos_look) * GR_RAD_TO_DEG;
    st->look_angle_deg = look_angle_deg;

    /* Swing vs Pull mode selection with hysteresis */
    int is_swinging = 0;
    if (dist > params->swing_min_length_m) {
        if (st->phase == GR_SWINGING) {
            int exit_swing = (look_angle_deg <= params->swing_exit_angle_deg &&
                              fabsf(wr) <= 0.35f);
            is_swinging = exit_swing ? 0 : 1;
        } else {
            is_swinging = (look_angle_deg >= params->swing_enter_angle_deg ||
                           fabsf(wr) > 0.35f) ? 1 : 0;
        }
    }
    st->phase = is_swinging ? GR_SWINGING : GR_PULLING;

    float ramp_t = gr_clampf(
        st->pull_elapsed_sec / fmaxf(params->speed_ramp_time_sec, 0.01f),
        0.0f, 1.0f);

    float v_rad = gr_dot3(st->vel, n);
    float v_tan[3] = {
        st->vel[0] - v_rad * n[0],
        st->vel[1] - v_rad * n[1],
        st->vel[2] - v_rad * n[2]
    };
    float v_tan_sq = gr_dot3(v_tan, v_tan);

    /* 1. Ramped target closing speed */
    float target_reel = is_swinging
        ? gr_lerpf(params->swing_speed_ramp_min, params->swing_speed_ramp_max, ramp_t)
        : gr_lerpf(params->pull_speed_ramp_min,  params->pull_speed_ramp_max,  ramp_t);

    float reel_scale = 1.0f;
    if (is_swinging) {
        if (params->swing_pull_length_m > 0.01f) {
            float len_t = gr_clampf(dist / params->swing_pull_length_m, 0.0f, 1.0f);
            reel_scale = gr_lerpf(1.0f, params->swing_pull_scale, len_t);
        } else {
            reel_scale = params->swing_pull_scale;
        }
    }

    /* 2. Soft inward reel acceleration */
    float radial_accel = params->pull_accel * reel_scale;
    float dv_reel = gr_clampf(target_reel - v_rad, 0.0f, radial_accel * sub_dt);

    /* 3. Centripetal rope tension + outward stretch arrest */
    float dv_cent = 0.0f;
    if (dist > 0.5f) {
        float curv_scale = is_swinging ? params->centripetal_scale : 0.65f;
        float a_cent = fminf(params->centripetal_max_accel, curv_scale * (v_tan_sq / dist));
        dv_cent = a_cent * sub_dt;
        if (v_rad < 0.0f && dist > st->attach_dist_m) {
            dv_cent += fminf(params->pull_accel * sub_dt, -v_rad);
        }
    }

    st->vel[0] += n[0] * (dv_reel + dv_cent);
    st->vel[1] += n[1] * (dv_reel + dv_cent);
    st->vel[2] += n[2] * (dv_reel + dv_cent);

    /* 4. Off-axis deceleration in Pull mode (honoring dont_fight_gravity & let_gravity_help_cos) */
    if (!is_swinging && params->pull_decel > 0.0f) {
        float decel_vec[3] = { v_tan[0], v_tan[1], v_tan[2] };
        if (params->dont_fight_gravity &&
            decel_vec[2] < 0.0f &&
            (-n[2]) < params->let_gravity_help_cos) {
            decel_vec[2] = 0.0f;
        }
        float dlen = gr_len3(decel_vec);
        if (dlen > 1e-4f) {
            float drop = fminf(dlen, params->pull_decel * sub_dt);
            st->vel[0] -= (decel_vec[0] / dlen) * drop;
            st->vel[1] -= (decel_vec[1] / dlen) * drop;
            st->vel[2] -= (decel_vec[2] / dlen) * drop;
        }
    }

    /* 5. Tangent-plane directional steering (never clamps existing higher speed) */
    if (has_wish && params->steer_accel > 0.0f) {
        float w3[3] = { wishdir[0], wishdir[1], 0.0f };
        float wn = gr_dot3(w3, n);
        float w_tan[3] = {
            w3[0] - wn * n[0],
            w3[1] - wn * n[1],
            -wn * n[2]
        };
        float wt_len = gr_len3(w_tan);
        if (wt_len > 1e-4f) {
            w_tan[0] /= wt_len;
            w_tan[1] /= wt_len;
            w_tan[2] /= wt_len;
            float cur_in_w = gr_dot3(st->vel, w_tan);
            float add_room = params->swing_max_speed - cur_in_w;
            if (add_room > 0.0f) {
                float dv_steer = fminf(add_room, params->steer_accel * sub_dt);
                st->vel[0] += w_tan[0] * dv_steer;
                st->vel[1] += w_tan[1] * dv_steer;
                st->vel[2] += w_tan[2] * dv_steer;
            }
        }
    }

    /* 6. Gravity during grapple + push-under boost */
    float grav_scale = is_swinging ? params->swing_gravity_scale : params->pull_gravity_scale;
    if (is_swinging && wf > 0.25f && n[2] > 0.25f && cam_fwd_3d[2] < n[2] - 0.15f) {
        grav_scale *= params->push_under_gravity_mult;
    }
    st->vel[2] -= (qm_gravity * grav_scale) * sub_dt;

    /* 7. Soft 3D safety speed cap */
    gr_cap_speed3(st->vel, params->max_speed_cap);

    sim_pos[0] += st->vel[0] * sub_dt;
    sim_pos[1] += st->vel[1] * sub_dt;
    sim_pos[2] += st->vel[2] * sub_dt;

    st->attach_age_sec += sub_dt;
    st->pull_elapsed_sec += sub_dt;
    st->total_track_elapsed_sec += sub_dt;
}

static void gr_rotate(const float v[3], float yaw, float out[3]) {
    float c = cosf(yaw), s = sinf(yaw);
    out[0] = c * v[0] - s * v[1];
    out[1] = s * v[0] + c * v[1];
    out[2] = v[2];
}

void gr_target_point(const gr_state_t* st, const gr_target_t* t, float out[3]) {
    gr_rotate(st->local_point, t->yaw_rad, out);
    for (int i = 0; i < 3; ++i) out[i] += t->pos[i];
}

static int gr_track_target(const gr_params_t* p, const gr_input_t* in, gr_state_t* st, gr_target_t* t) {
    if (!in->target || !in->target(st->target_id, t, in->target_ctx) ||
        !gr_isfinite3(t->pos) || !gr_isfinite3(t->vel) || !isfinite(t->yaw_rad)) return 0;
    if (st->just_attached) {
        float offset[3];
        for (int i = 0; i < 3; ++i) offset[i] = st->anchor_pos[i] - t->pos[i];
        gr_rotate(offset, -t->yaw_rad, st->local_point);
        gr_rotate(st->anchor_normal, -t->yaw_rad, st->local_normal);
    } else {
        if (p->safety_max_step_m > 0 && gr_dist3(st->target_origin, t->pos) > p->safety_max_step_m) return 0;
        gr_target_point(st, t, st->anchor_pos);
        gr_rotate(st->local_normal, t->yaw_rad, st->anchor_normal);
    }
    gr_copy3(st->target_origin, t->pos);
    gr_copy3(st->hook_pos, st->anchor_pos);
    gr_copy3(st->pull_target, st->anchor_pos);
    st->pull_target[2] += p->lift_m;
    return 1;
}

/* Sandbox tuning for a movable opponent. Ease off before contact so it
 * doesn't slide through the player when normal movement resumes. */
static void gr_pull_light(const gr_target_t* t, const float feet[3], float gravity, float dt, gr_state_t* st) {
    if (!st->target_id || !t->light || !st->delay_completed || dt <= 0) return;
    float dir[3];
    for (int i = 0; i < 3; ++i) dir[i] = feet[i] - t->pos[i];
    float dist = gr_len3(dir);
    float speed = gr_clampf((dist - 1.5f) * 2.5f, 0, 10);
    float blend = 1 - expf(-8 * dt);
    for (int i = 0; i < 3; ++i)
        st->target_vel[i] = gr_lerpf(t->vel[i], dir[i] * speed / fmaxf(dist, GR_MIN_EPS), blend);
    /* Limit residual closing speed as the player rushes the last few metres. */
    if (dist > GR_MIN_EPS) {
        float excess = gr_dot3(st->target_vel, dir) / dist - fmaxf(0, (dist - 1.5f) * 4);
        if (excess > 0) {
            for (int i = 0; i < 3; ++i) st->target_vel[i] -= dir[i] * excess / dist;
        }
    }
    st->target_vel[2] -= gravity * dt;
    if (t->on_ground) st->target_vel[2] = fmaxf(0, st->target_vel[2]);
    st->target_moved = 1;
}

void gr_step(
    const gr_params_t* params,
    const gr_input_t*  input,
    const gr_state_t*  in_state,
    gr_state_t*        out_state)
{
    if (!params || !input || !in_state || !out_state) {
        return;
    }

    gr_state_t st = *in_state;

    /* Clear per-step event pulses */
    st.just_fired = 0;
    st.target_moved = 0;
    st.just_attached = 0;
    st.just_detached = 0;
    st.grapple_jumped = 0;
    st.request_lurch_window = 0;
    st.slingshot_active = 0;
    st.vel_modified = 0;
    st.release_ground = 0;

    if (!gr_isfinite3(st.pos)) {
        st.pos[0] = st.pos[1] = st.pos[2] = 0.0f;
    }
    if (!gr_isfinite3(st.vel)) {
        st.vel[0] = st.vel[1] = st.vel[2] = 0.0f;
    }

    /* Pause / invalid dt no-op: preserve persistent state safely */
    if (!isfinite(input->dt_sec) || input->dt_sec <= 0.0f) {
        *out_state = st;
        return;
    }

    int pos_ok = gr_isfinite3(input->pos);
    int vel_ok = gr_isfinite3(input->vel);
    float pos[3] = {
        pos_ok ? input->pos[0] : 0.0f,
        pos_ok ? input->pos[1] : 0.0f,
        pos_ok ? input->pos[2] : 0.0f
    };
    float vel[3] = {
        vel_ok ? input->vel[0] : 0.0f,
        vel_ok ? input->vel[1] : 0.0f,
        vel_ok ? input->vel[2] : 0.0f
    };
    gr_copy3(st.pos, pos);
    gr_copy3(st.vel, vel);

    /* Safety guards while attached: non-finite pose, hitch dt, teleport step, host abort */
    if (gr_is_attached(&st)) {
        int hitch = (params->safety_max_dt_sec > 0.0f && input->dt_sec > params->safety_max_dt_sec);
        int teleport = (st.has_prev_pos && params->safety_max_step_m > 0.0f &&
                        gr_dist3(pos, st.prev_pos) > params->safety_max_step_m);
        if (!pos_ok || !vel_ok || input->safety_abort || hitch || teleport) {
            gr_apply_detach(params, GR_DETACH_SAFETY, &st);
            gr_copy3(st.prev_pos, pos);
            st.has_prev_pos = 1;
            *out_state = st;
            return;
        }
    } else if (st.phase == GR_SHOOTING && (input->safety_abort || !pos_ok || !vel_ok)) {
        st.phase = GR_IDLE;
        st.last_detach_reason = GR_DETACH_SAFETY;
        st.pre_attach_jump_active = 0;
        st.pre_attach_jump_elapsed_sec = 0.0f;
        gr_copy3(st.prev_pos, pos);
        st.has_prev_pos = 1;
        *out_state = st;
        return;
    }

    float dt = gr_clampf(input->dt_sec, 0.0f, GR_MAX_DT_SEC);

    /* Compute 2D travel since previous tick */
    float step_2d = 0.0f;
    if (st.has_prev_pos) {
        step_2d = hypotf(pos[0] - st.prev_pos[0], pos[1] - st.prev_pos[1]);
    }

    /* Camera basis & horizontal wish direction */
    float cam_fwd_3d[3], cam_fwd_xy[3], cam_right_xy[3];
    gr_camera_basis(input->cam_yaw_rad, input->cam_pitch_rad,
                    cam_fwd_3d, cam_fwd_xy, cam_right_xy);

    float wf = gr_clampf(isfinite(input->wish_forward) ? input->wish_forward : 0.0f, -1.0f, 1.0f);
    float wr = gr_clampf(isfinite(input->wish_right) ? input->wish_right : 0.0f, -1.0f, 1.0f);
    float wx = cam_fwd_xy[0] * wf + cam_right_xy[0] * wr;
    float wy = cam_fwd_xy[1] * wf + cam_right_xy[1] * wr;
    float wlen = hypotf(wx, wy);
    float wishdir[2] = { 0.0f, 0.0f };
    int has_wish = 0;
    if (wlen > 1e-4f) {
        wishdir[0] = wx / wlen;
        wishdir[1] = wy / wlen;
        has_wish = 1;
    }

    float eye_h = (isfinite(input->eye_height_m) && input->eye_height_m > 0.0f)
        ? input->eye_height_m
        : ((params->eye_height_m > 0.0f) ? params->eye_height_m : 1.60f);
    float chest_h = (params->chest_height_m > 0.0f) ? params->chest_height_m : 1.00f;
    float qm_gravity = (isfinite(input->qm_gravity) && input->qm_gravity > 0.0f)
        ? input->qm_gravity
        : GR_DEFAULT_GRAV;
    float qm_jump_speed = (isfinite(input->qm_jump_speed) && input->qm_jump_speed > 0.0f)
        ? input->qm_jump_speed
        : GR_DEFAULT_JUMP;

    float eye_pos[3] = { pos[0], pos[1], pos[2] + eye_h };
    float chest_pos[3] = { pos[0], pos[1], pos[2] + chest_h };

    int just_attached_this_tick = 0;
    float attach_rem_dt = dt;
    const int reel = params->solver == GR_SOLVER_REEL;

    if (reel) {
        gr_reel_recharge(params, dt, &st);
        if (st.phase == GR_SHOOTING &&
            (input->crouch_pressed || (params->hold_to_grapple ? !input->grapple_held : input->grapple_pressed))) {
            gr_reel_release(params, GR_DETACH_REPRESS, 0, &st);
            gr_copy3(st.prev_pos, pos);
            st.has_prev_pos = 1;
            *out_state = st;
            return;
        }
    }

    /* ------------------------------------------------------------------
     * Phase 1: IDLE / RETRACTING (preview raycast, cooldown, post-track, fire)
     * ------------------------------------------------------------------ */
    if (st.phase == GR_IDLE || st.phase == GR_RETRACTING) {
        if (st.post_detach_mantle_timer > 0.0f) {
            st.post_detach_mantle_timer = fmaxf(0.0f, st.post_detach_mantle_timer - dt);
        }

        /* Post-detach high-speed cooldown tracking (>12.7 m/s up to 5.0 s) */
        if (st.is_post_tracking) {
            st.travel_2d_m += step_2d;
            st.total_track_elapsed_sec += dt;
            st.apex_cd_equiv_sec = gr_compute_apex_cd(params, st.travel_2d_m);

            float spd3 = gr_len3(vel);
            if (spd3 > st.peak_launch_speed_mps) {
                st.peak_launch_speed_mps = spd3;
            }

            if (spd3 <= params->post_track_speed_mps ||
                st.total_track_elapsed_sec >= params->post_track_max_sec) {
                st.is_post_tracking = 0;
                st.cooldown_remaining_sec = st.apex_cd_equiv_sec * fmaxf(0.0f, params->cooldown_scale);
            }
        } else if (!reel && st.cooldown_remaining_sec > 0.0f) {
            st.cooldown_remaining_sec = fmaxf(0.0f, st.cooldown_remaining_sec - dt);
        }

        /* Visual hook retraction back toward eye */
        if (st.phase == GR_RETRACTING) {
            float to_eye[3] = {
                eye_pos[0] - st.hook_pos[0],
                eye_pos[1] - st.hook_pos[1],
                eye_pos[2] - st.hook_pos[2]
            };
            float rdist = gr_len3(to_eye);
            float rstep = st.retract_vel_active * dt;
            if (rstep <= 0.0f || rdist <= rstep + 0.25f) {
                gr_copy3(st.hook_pos, eye_pos);
                st.phase = GR_IDLE;
                st.retract_vel_active = 0.0f;
            } else {
                st.hook_pos[0] += (to_eye[0] / rdist) * rstep;
                st.hook_pos[1] += (to_eye[1] / rdist) * rstep;
                st.hook_pos[2] += (to_eye[2] / rdist) * rstep;
            }
        } else {
            gr_copy3(st.hook_pos, eye_pos);
        }

        /* Range preview raycast */
        float preview_normal[3] = { 0.0f, 0.0f, 1.0f };
        gr_update_preview(params, input, eye_pos, cam_fwd_3d, &st, preview_normal);

        /* Fire buffer */
        if (input->grapple_pressed) {
            st.fire_buffer_timer = fmaxf(params->fire_buffer_sec, dt);
        } else if (st.fire_buffer_timer > 0.0f) {
            st.fire_buffer_timer = fmaxf(0.0f, st.fire_buffer_timer - dt);
        }

        int cd_ready = (params->cooldown_scale <= 0.0f) ||
                       (!st.is_post_tracking && st.cooldown_remaining_sec <= 0.0f);

        if (st.fire_buffer_timer > 0.0f && cd_ready && !input->safety_abort) {
            /* The pilot's hook also flies when nothing is in range; a miss costs nothing */
            if (st.preview_in_range || (reel && !params->instant_attach)) {
                st.fire_buffer_timer = 0.0f;
                st.travel_2d_m = 0.0f;
                st.apex_cd_equiv_sec = 0.0f;
                st.is_post_tracking = 0;
                st.total_track_elapsed_sec = 0.0f;
                st.attach_age_sec = 0.0f;
                st.pull_elapsed_sec = 0.0f;
                st.delay_completed = 0;
                st.low_speed_timer = 0.0f;
                st.los_blocked_timer = 0.0f;
                st.grapple_jumped_this_grapple = 0;
                st.pre_attach_jump_active = 0;
                st.pre_attach_jump_elapsed_sec = 0.0f;
                st.last_jump_grade = GR_JUMP_NONE;
                st.last_jump_delta_ms = 0.0f;
                st.peak_launch_speed_mps = gr_len3(vel);
                st.just_fired = 1;

                gr_copy3(st.shoot_origin, eye_pos);
                gr_copy3(st.hook_pos, eye_pos);
                gr_copy3(st.aim_dir, cam_fwd_3d);
                st.shoot_elapsed_sec = 0.0f;

                if (params->instant_attach || params->shoot_vel_mps <= 0.0f) {
                    gr_apply_attach(params, input, chest_pos, st.preview_point, preview_normal, 0.0f, &st);
                    st.target_id = st.preview_target_id;
                    just_attached_this_tick = 1;
                    attach_rem_dt = dt;
                } else {
                    st.phase = GR_SHOOTING;
                }
            }
        }
    }

    /* ------------------------------------------------------------------
     * Phase 2: SHOOTING (projectile flight + segment sweep)
     * ------------------------------------------------------------------ */
    if (st.phase == GR_SHOOTING) {
        if (input->jump_pressed && !st.pre_attach_jump_active) {
            st.pre_attach_jump_active = 1;
            st.pre_attach_jump_elapsed_sec = 0.0f;
        }

        float step_len = params->shoot_vel_mps * dt;
        int attached_now = 0;

        if (input->raycast && step_len > 0.0f) {
            gr_raycast_hit_t hit;
            memset(&hit, 0, sizeof(hit));
            if (input->raycast(st.hook_pos, st.aim_dir, step_len + 0.05f, &hit, input->raycast_ctx) &&
                hit.hit && gr_isfinite3(hit.point)) {
                float seg_d = gr_dist3(hit.point, st.hook_pos);
                if (seg_d <= step_len + 1e-3f) {
                    float d_eye = gr_dist3(hit.point, eye_pos);
                    float dz_eye = fabsf(hit.point[2] - eye_pos[2]);
                    if (d_eye >= params->min_range_m - 1e-3f &&
                        d_eye <= params->max_length_m + 0.25f &&
                        dz_eye <= params->max_length_vert_m + 0.25f) {
                        float t_hit = gr_clampf(seg_d / fmaxf(params->shoot_vel_mps, 1e-3f), 0.0f, dt);
                        st.shoot_elapsed_sec += t_hit;
                        attach_rem_dt = fmaxf(0.0f, dt - t_hit);
                        gr_apply_attach(params, input, chest_pos, hit.point, hit.normal, t_hit, &st);
                        st.target_id = hit.target_id;
                        just_attached_this_tick = 1;
                        attached_now = 1;
                    } else {
                        /* Target moved out of range during flight -> zero cooldown retract */
                        gr_copy3(st.hook_pos, hit.point);
                        if (params->retract_vel_mps > 0.0f) {
                            st.phase = GR_RETRACTING;
                            st.retract_vel_active = params->retract_vel_mps;
                        } else {
                            st.phase = GR_IDLE;
                        }
                        st.pre_attach_jump_active = 0;
                        st.pre_attach_jump_elapsed_sec = 0.0f;
                    }
                }
            }
        }

        if (!attached_now && st.phase == GR_SHOOTING) {
            st.hook_pos[0] += st.aim_dir[0] * step_len;
            st.hook_pos[1] += st.aim_dir[1] * step_len;
            st.hook_pos[2] += st.aim_dir[2] * step_len;
            st.shoot_elapsed_sec += dt;

            if (st.pre_attach_jump_active) {
                st.pre_attach_jump_elapsed_sec += dt;
            }

            float d_eye = gr_dist3(st.hook_pos, eye_pos);
            float dz_eye = fabsf(st.hook_pos[2] - eye_pos[2]);
            float d_orig = gr_dist3(st.hook_pos, st.shoot_origin);
            if (d_eye > params->max_length_m ||
                dz_eye > params->max_length_vert_m ||
                d_orig > params->max_length_m) {
                /* Miss -> zero cooldown */
                if (params->retract_vel_mps > 0.0f) {
                    st.phase = GR_RETRACTING;
                    st.retract_vel_active = params->retract_vel_mps;
                } else {
                    st.phase = GR_IDLE;
                }
                st.pre_attach_jump_active = 0;
                st.pre_attach_jump_elapsed_sec = 0.0f;
            }
        }
    }

    /* ------------------------------------------------------------------
     * Phase 3: ATTACHED (DELAY / PULLING / SWINGING)
     * ------------------------------------------------------------------ */
    if (gr_is_attached(&st)) {
        float step_dt = just_attached_this_tick ? attach_rem_dt : dt;
        gr_target_t target = {0};
        const int tracking = st.target_id != 0;
        if (tracking && !gr_track_target(params, input, &st, &target)) {
            gr_apply_detach(params, GR_DETACH_TARGET_LOST, &st);
            *out_state = st;
            return;
        }
        float pull_dt = st.delay_completed ? step_dt :
            gr_clampf(st.attach_age_sec + step_dt - params->pull_delay_sec, 0, step_dt);

        if (reel) {
            if (tracking) for (int i = 0; i < 3; ++i) st.vel[i] -= target.vel[i];
            gr_reel_attached_step(params, input, eye_pos, pos, cam_fwd_3d, wishdir, wf, step_dt,
                                  just_attached_this_tick, &st);
            if (tracking) {
                for (int i = 0; i < 3; ++i) st.vel[i] += target.vel[i];
                gr_pull_light(&target, pos, qm_gravity, pull_dt, &st);
            }
            gr_copy3(st.prev_pos, pos);
            st.has_prev_pos = 1;
            *out_state = st;
            return;
        }

        /* Accumulate 2D travel while attached */
        if (!just_attached_this_tick) {
            st.travel_2d_m += step_2d;
        }
        st.apex_cd_equiv_sec = gr_compute_apex_cd(params, st.travel_2d_m);

        /* Update live geometry telemetry */
        st.live_rope_len_m = gr_dist3(st.anchor_pos, chest_pos);
        float delta[3] = {
            st.pull_target[0] - chest_pos[0],
            st.pull_target[1] - chest_pos[1],
            st.pull_target[2] - chest_pos[2]
        };
        float dist_target = gr_len3(delta);
        float n[3] = { 0.0f, 1.0f, 0.0f };
        if (dist_target > 1e-4f) {
            n[0] = delta[0] / dist_target;
            n[1] = delta[1] / dist_target;
            n[2] = delta[2] / dist_target;
        }
        st.look_angle_deg = acosf(gr_clampf(gr_dot3(cam_fwd_3d, n), -1.0f, 1.0f)) * GR_RAD_TO_DEG;

        const int r5 = params->solver == GR_SOLVER_R5;
        float arrival = params->detach_min_dist_m;
        float distance = st.live_rope_len_m;
        float closing = 0.0f;
        if (r5) {
            distance = fminf(gr_dist3(eye_pos, st.anchor_pos), gr_dist3(pos, st.anchor_pos));
            gr_reel_dir(eye_pos, &st, n);
            st.look_angle_deg = acosf(gr_clampf(gr_dot3(cam_fwd_3d, n), -1.0f, 1.0f)) * GR_RAD_TO_DEG;
            closing = gr_dot3(st.vel, n) - (tracking ? gr_dot3(target.vel, n) : 0.0f);
            arrival += (params->reel_arrive_fast_m - arrival) *
                gr_clampf(1.5f * closing / GR_HU(400.0f), 0.0f, 1.0f);
        }

        /* Evaluate detach triggers */
        gr_detach_reason_t detach_reason = GR_DETACH_NONE;

        if (input->crouch_pressed) {
            detach_reason = GR_DETACH_CROUCH;
        } else if (!just_attached_this_tick && params->hold_to_grapple && !input->grapple_held) {
            detach_reason = GR_DETACH_REPRESS;
        } else if (!just_attached_this_tick && !params->hold_to_grapple &&
                   input->grapple_pressed && st.attach_age_sec + (r5 ? st.shoot_elapsed_sec : 0) >= params->detach_debounce_sec) {
            detach_reason = GR_DETACH_REPRESS;
        } else if (params->max_duration_sec > 0.0f && st.attach_age_sec >= params->max_duration_sec) {
            detach_reason = GR_DETACH_TIMEOUT;
        } else if (distance <= arrival) {
            detach_reason = GR_DETACH_ARRIVAL;
        } else if (st.live_rope_len_m > params->max_length_m + params->detach_extra_length_m) {
            detach_reason = GR_DETACH_STRETCH;
        } else if (r5 && st.delay_completed && !tracking && closing < -params->reel_away_speed) {
            gr_reel_boost_up(params->reel_away_boost, &st);
            detach_reason = GR_DETACH_PASSED;
        } else if (params->break_angle_deg < 179.9f &&
                   ((st.attach_age_sec >= params->angle_break_grace_sec &&
                     st.look_angle_deg > params->break_angle_deg) ||
                    st.look_angle_deg > params->angle_break_immediate_deg)) {
            detach_reason = GR_DETACH_ANGLE;
        }

        /* Low-speed stall detach */
        if (detach_reason == GR_DETACH_NONE &&
            params->low_speed_thresh_mps > 0.0f &&
            params->low_speed_time_sec > 0.0f &&
            st.attach_age_sec >= params->pull_delay_sec + 0.25f) {
            if (gr_len3(st.vel) < params->low_speed_thresh_mps) {
                st.low_speed_timer += step_dt;
                float limit = r5 && input->on_ground ? params->reel_slow_ground_sec : params->low_speed_time_sec;
                if (st.low_speed_timer >= limit) {
                    detach_reason = GR_DETACH_LOW_SPEED;
                }
            } else {
                st.low_speed_timer = 0.0f;
            }
        }

        /* Line-of-sight occlusion detach */
        if (detach_reason == GR_DETACH_NONE &&
            input->raycast != NULL &&
            st.live_rope_len_m > params->los_clearance_m + 0.1f) {
            float a_dir[3] = {
                (st.anchor_pos[0] - chest_pos[0]) / st.live_rope_len_m,
                (st.anchor_pos[1] - chest_pos[1]) / st.live_rope_len_m,
                (st.anchor_pos[2] - chest_pos[2]) / st.live_rope_len_m
            };
            gr_raycast_hit_t los_hit;
            memset(&los_hit, 0, sizeof(los_hit));
            int occluded = 0;
            if (input->raycast(chest_pos, a_dir, st.live_rope_len_m, &los_hit, input->raycast_ctx) &&
                los_hit.hit && (!tracking || los_hit.target_id != st.target_id) && gr_isfinite3(los_hit.point)) {
                float hd = gr_dist3(los_hit.point, chest_pos);
                if (hd < st.live_rope_len_m - params->los_clearance_m) {
                    occluded = 1;
                }
            }
            if (occluded) {
                st.los_blocked_timer += step_dt;
                if (st.los_blocked_timer >= params->los_grace_sec) {
                    detach_reason = GR_DETACH_LOS;
                }
            } else {
                st.los_blocked_timer = 0.0f;
            }
        }

        if (detach_reason != GR_DETACH_NONE) {
            if (r5 && st.delay_completed && detach_reason == GR_DETACH_ARRIVAL)
                gr_reel_boost_up(params->reel_arrive_boost, &st);
            gr_apply_detach(params, detach_reason, &st);
            gr_copy3(st.prev_pos, pos);
            st.has_prev_pos = 1;
            *out_state = st;
            return;
        }

        if (r5) {
            /* Grade the host jump without introducing a second jump or
             * bypassing the delay. The host owns grace and practice assist. */
            if (input->jump_pressed && !st.grapple_jumped_this_grapple) {
                if (input->on_ground || input->jump_grace) {
                    st.last_jump_delta_ms = st.attach_age_sec * 1000.0f;
                    st.last_jump_grade = st.attach_age_sec <= params->grapple_jump_perfect_sec ? GR_JUMP_PERFECT : GR_JUMP_GOOD;
                    st.grapple_jumped = st.grapple_jumped_this_grapple = 1;
                } else st.last_jump_grade = GR_JUMP_LATE;
            }
            st.attach_age_sec += step_dt;
            st.total_track_elapsed_sec += step_dt;
            if (pull_dt > 0.0f) {
                if (tracking) for (int i = 0; i < 3; ++i) st.vel[i] -= target.vel[i];
                if (!st.delay_completed) {
                    gr_reel_begin_pull(params, n, input->on_ground, &st);
                    st.pull_elapsed_sec = params->pull_delay_sec;
                }
                st.slingshot_active = st.look_angle_deg > params->swing_enter_angle_deg;
                st.phase = st.slingshot_active ? GR_SWINGING : GR_PULLING;
                gr_params_t tuned = *params;
                if (st.slingshot_active) tuned.pull_accel *= params->swing_pull_scale;
                int steps = (int)ceilf(pull_dt / GR_MAX_SUB_DT_SEC);
                for (int i = 0; i < steps; ++i)
                    gr_reel_pull(&tuned, n, cam_fwd_3d, pull_dt / steps, &st);
                st.gravity_frac = gr_reel_gravity(params, n, cam_fwd_3d, wishdir, wf);
                if (tracking) {
                    for (int i = 0; i < 3; ++i) st.vel[i] += target.vel[i];
                    gr_pull_light(&target, pos, qm_gravity, pull_dt, &st);
                }
                st.vel_modified = 1;
            }
            st.peak_launch_speed_mps = fmaxf(st.peak_launch_speed_mps, gr_len3(st.vel));
            gr_copy3(st.prev_pos, pos);
            st.has_prev_pos = 1;
            *out_state = st;
            return;
        }

        /* Timed Grapple Jump check (once per attach) */
        if (input->jump_pressed) {
            float total_window = params->grapple_jump_window_sec + fmaxf(0.0f, params->grapple_jump_assist_sec);
            if (!st.grapple_jumped_this_grapple) {
                if (st.attach_age_sec <= total_window + 1e-5f) {
                    int is_perfect = (st.attach_age_sec <= params->grapple_jump_perfect_sec + 1e-5f);
                    float bonus_scale = is_perfect ? 1.0f : 0.60f;
                    st.last_jump_grade = is_perfect ? GR_JUMP_PERFECT : GR_JUMP_GOOD;
                    st.last_jump_delta_ms = st.attach_age_sec * 1000.0f;

                    float base_jump = qm_jump_speed * params->grapple_jump_frac;
                    st.vel[2] = fmaxf(st.vel[2], base_jump) + params->grapple_jump_up_bonus * bonus_scale;

                    float pull_bonus = params->grapple_jump_pull_bonus * bonus_scale;
                    st.vel[0] += n[0] * pull_bonus;
                    st.vel[1] += n[1] * pull_bonus;
                    st.vel[2] += n[2] * pull_bonus;

                    st.grapple_jumped_this_grapple = 1;
                    st.grapple_jumped = 1;
                    st.request_lurch_window = 1;
                    st.release_ground = 1;
                    if (params->grapple_jump_cuts_delay) {
                        st.delay_completed = 1;
                    }
                } else if (st.last_jump_grade == GR_JUMP_NONE) {
                    st.last_jump_grade = GR_JUMP_LATE;
                    st.last_jump_delta_ms = st.attach_age_sec * 1000.0f;
                }
            }
        }

        /* Sub-stepped integration for tick-rate independence (30..240 Hz) */
        float sim_pos[3] = { pos[0], pos[1], pos[2] };
        if (tracking) for (int i = 0; i < 3; ++i) st.vel[i] -= target.vel[i];
        float rem = step_dt;

        /* Portion remaining in GR_ATTACHED_DELAY */
        if (!st.delay_completed && rem > 0.0f) {
            float to_end_delay = fmaxf(0.0f, params->pull_delay_sec - st.attach_age_sec);
            float dt_delay = fminf(rem, to_end_delay);
            if (dt_delay > 0.0f) {
                int nsub = (int)ceilf(dt_delay / GR_MAX_SUB_DT_SEC);
                if (nsub < 1) {
                    nsub = 1;
                }
                float sub_dt = dt_delay / (float)nsub;
                for (int i = 0; i < nsub; ++i) {
                    gr_integrate_delay_substep(params, chest_h, qm_gravity, sub_dt, sim_pos, &st);
                }
                rem -= dt_delay;
            }
            if (st.attach_age_sec + 1e-6f >= params->pull_delay_sec) {
                st.delay_completed = 1;
            }
        }

        /* Portion in GR_PULLING / GR_SWINGING */
        if (st.delay_completed && rem > 0.0f) {
            int nsub = (int)ceilf(rem / GR_MAX_SUB_DT_SEC);
            if (nsub < 1) {
                nsub = 1;
            }
            float sub_dt = rem / (float)nsub;
            for (int i = 0; i < nsub; ++i) {
                gr_integrate_active_substep(
                    params, chest_h, qm_gravity, cam_fwd_3d,
                    wishdir, has_wish, wf, wr, sub_dt, sim_pos, &st);
            }
        }

        if (tracking) {
            for (int i = 0; i < 3; ++i) {
                st.vel[i] += target.vel[i];
                sim_pos[i] += target.vel[i] * step_dt;
            }
            gr_pull_light(&target, pos, qm_gravity, pull_dt, &st);
        }
        gr_copy3(st.pos, sim_pos);
        st.vel_modified = 1;
        st.slingshot_active = (st.phase == GR_SWINGING) ? 1 : 0;

        /* Refresh end-of-step geometry & peak launch telemetry */
        float end_chest[3] = { sim_pos[0], sim_pos[1], sim_pos[2] + chest_h };
        st.live_rope_len_m = gr_dist3(st.anchor_pos, end_chest);
        float end_delta[3] = {
            st.pull_target[0] - end_chest[0],
            st.pull_target[1] - end_chest[1],
            st.pull_target[2] - end_chest[2]
        };
        float end_dist = gr_len3(end_delta);
        if (end_dist > 1e-4f) {
            float end_n[3] = {
                end_delta[0] / end_dist,
                end_delta[1] / end_dist,
                end_delta[2] / end_dist
            };
            st.look_angle_deg = acosf(gr_clampf(gr_dot3(cam_fwd_3d, end_n), -1.0f, 1.0f)) * GR_RAD_TO_DEG;
        }
        float spd3 = gr_len3(st.vel);
        if (spd3 > st.peak_launch_speed_mps) {
            st.peak_launch_speed_mps = spd3;
        }
    }

    gr_copy3(st.prev_pos, pos);
    st.has_prev_pos = 1;
    *out_state = st;
}
