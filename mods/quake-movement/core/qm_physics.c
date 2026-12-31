/*
 * qm_physics.c - Pure-C11 Quake (VQ3 & CPMA), Half-Life, Apex Legends, Deadlock, Titanfall 2 & Custom
 *                on-foot movement physics solver in right-handed Z-up meters.
 */

#include "qm_physics.h"
#include "qm_pilot.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

#define QM_MAX_DT_SEC       0.1f
#define QM_MIN_EPS          1e-6f
#define QM_MAX_FALL_SPEED   60.0f
#define QM_MAX_HORIZ_SPEED  60.0f

static int qm_strieq(const char* a, const char* b) {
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

static float qm_clampf(float v, float lo, float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static int qm_isfinite3(const float v[3]) {
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

const char* qm_preset_name(qm_preset_id_t preset) {
    switch (preset) {
    case QM_PRESET_QUAKE_VQ3:    return "Quake VQ3";
    case QM_PRESET_QUAKE_CPMA:   return "Quake CPMA";
    case QM_PRESET_HALF_LIFE:    return "Half-Life";
    case QM_PRESET_APEX_LEGENDS: return "Apex Legends";
    case QM_PRESET_DEADLOCK:     return "Deadlock";
    case QM_PRESET_CUSTOM:       return "Custom";
    case QM_PRESET_TITANFALL2:   return "Titanfall 2";
    case QM_PRESET_APEX_CLASSIC: return "Apex Legends (original port attempt)";
    case QM_PRESET_TITANFALL2_CLASSIC: return "Titanfall 2 (original port attempt)";
    default:                     return "Unknown";
    }
}

int qm_preset_is_estimate(qm_preset_id_t preset) {
    return preset == QM_PRESET_QUAKE_VQ3 || preset == QM_PRESET_QUAKE_CPMA || preset == QM_PRESET_HALF_LIFE || preset == QM_PRESET_DEADLOCK;
}

const char* qm_preset_label(qm_preset_id_t preset) {
    switch (preset) {
    case QM_PRESET_QUAKE_VQ3:  return "Quake VQ3 (estimate)";
    case QM_PRESET_QUAKE_CPMA: return "Quake CPMA (estimate)";
    case QM_PRESET_HALF_LIFE:  return "Half-Life (estimate)";
    case QM_PRESET_DEADLOCK:   return "Deadlock (estimate)";
    default:                   return qm_preset_name(preset);
    }
}

const char* qm_preset_key(qm_preset_id_t preset) {
    switch (preset) {
    case QM_PRESET_QUAKE_VQ3:    return "quake_vq3";
    case QM_PRESET_QUAKE_CPMA:   return "quake_cpma";
    case QM_PRESET_HALF_LIFE:    return "half_life";
    case QM_PRESET_APEX_LEGENDS: return "apex_legends";
    case QM_PRESET_DEADLOCK:     return "deadlock";
    case QM_PRESET_CUSTOM:       return "custom";
    case QM_PRESET_TITANFALL2:   return "titanfall2";
    case QM_PRESET_APEX_CLASSIC: return "apex_classic";
    case QM_PRESET_TITANFALL2_CLASSIC: return "titanfall2_classic";
    default:                     return "quake_vq3";
    }
}

const char* qm_mode_name(qm_move_mode_t mode) {
    switch (mode) {
    case QM_MODE_GROUND: return "GROUND";
    case QM_MODE_AIR:    return "AIR";
    case QM_MODE_SLIDE:  return "SLIDE";
    case QM_MODE_DASH:   return "DASH";
    case QM_MODE_WALLRUN: return "WALLRUN";
    default:             return "GROUND";
    }
}

int qm_preset_from_name(const char* name, qm_preset_id_t* out_preset) {
    if (!name || !out_preset) {
        return 0;
    }
    if (qm_strieq(name, "vq3") || qm_strieq(name, "quake_vq3") || qm_strieq(name, "quake") || qm_strieq(name, "q3")) {
        *out_preset = QM_PRESET_QUAKE_VQ3;
        return 1;
    }
    if (qm_strieq(name, "cpma") || qm_strieq(name, "quake_cpma") || qm_strieq(name, "cpm")) {
        *out_preset = QM_PRESET_QUAKE_CPMA;
        return 1;
    }
    if (qm_strieq(name, "halflife") || qm_strieq(name, "half_life") || qm_strieq(name, "hl") || qm_strieq(name, "source")) {
        *out_preset = QM_PRESET_HALF_LIFE;
        return 1;
    }
    if (qm_strieq(name, "apex") || qm_strieq(name, "apex_legends")) {
        *out_preset = QM_PRESET_APEX_LEGENDS;
        return 1;
    }
    if (qm_strieq(name, "apex_classic") || qm_strieq(name, "apex-classic")) {
        *out_preset = QM_PRESET_APEX_CLASSIC;
        return 1;
    }
    if (qm_strieq(name, "deadlock") || qm_strieq(name, "dl")) {
        *out_preset = QM_PRESET_DEADLOCK;
        return 1;
    }
    if (qm_strieq(name, "titanfall2") || qm_strieq(name, "titanfall") || qm_strieq(name, "tf2") || qm_strieq(name, "pilot")) {
        *out_preset = QM_PRESET_TITANFALL2;
        return 1;
    }
    if (qm_strieq(name, "titanfall2_classic") || qm_strieq(name, "titanfall2-classic")) {
        *out_preset = QM_PRESET_TITANFALL2_CLASSIC;
        return 1;
    }
    if (qm_strieq(name, "custom")) {
        *out_preset = QM_PRESET_CUSTOM;
        return 1;
    }
    return 0;
}

void qm_preset_defaults(qm_preset_id_t preset, qm_params_t* p) {
    if (!p) {
        return;
    }
    memset(p, 0, sizeof(*p));

    /* Safe baseline shared defaults */
    p->max_speed = 9.5f;
    p->ground_accel = 10.0f;
    p->air_accel = 1.0f;
    p->air_wish_cap = 9.5f;
    p->air_control = 0.0f;
    p->air_stop_accel = 0.0f;
    p->cpm_strafe_accel = 0.0f;
    p->cpm_strafe_wish_cap = 0.0f;
    p->friction = 6.0f;
    p->stop_speed = 2.5f;
    p->gravity = 20.0f;
    p->jump_speed = 7.0f;
    p->crouch_jump_boost = 0.0f;
    p->coyote_time_sec = 0.08f;
    p->jump_buffer_sec = 0.10f;
    p->auto_bhop = 1;

    p->slide_enabled = 0;
    p->slide_min_speed = 4.5f;
    p->slide_exit_speed = 1.8f;
    p->slide_boost = 3.5f;
    p->slide_friction = 0.85f;
    p->slide_steer_accel = 2.5f;
    p->slide_slope_accel = 16.0f;
    p->slide_max_speed = 17.0f;
    p->slide_cooldown_sec = 1.2f;
    p->slide_jump_boost = 1.8f;

    p->tap_strafe_enabled = 0;
    p->tap_strafe_retention = 0.97f;
    p->tap_strafe_full_sec = 0.20f;
    p->tap_strafe_window_sec = 0.40f;
    p->tap_strafe_strength = 0.50f;

    p->dash_enabled = 0;
    p->dash_max_stamina = 3;
    p->dash_stamina_cost = 1.0f;
    p->dash_recharge_sec = 5.0f;
    p->dash_impulse = 13.5f;
    p->dash_duration_sec = 0.28f;
    p->dash_jump_window_start_sec = 0.06f;
    p->dash_jump_window_end_sec = 0.36f;
    p->dash_jump_boost = 4.2f;
    p->dash_jump_up_bonus = 1.0f;

    p->wall_bounce_enabled = 0;
    p->wall_bounce_probe_dist = 0.90f;
    p->wall_bounce_push = 6.5f;
    p->wall_bounce_up = 6.2f;
    p->wall_bounce_cooldown = 0.35f;

    switch (preset) {
    case QM_PRESET_QUAKE_VQ3:
        /* Classic Q3A strafe-jumping: crisp ground accel/friction, uncapped air wishspeed */
        p->max_speed = 9.5f;
        p->ground_accel = 10.0f;
        p->air_accel = 1.0f;
        p->air_wish_cap = 9.5f;
        p->friction = 6.0f;
        p->stop_speed = 2.5f;
        p->gravity = 20.0f;
        p->jump_speed = 7.0f;
        p->auto_bhop = 1;
        break;

    case QM_PRESET_QUAKE_CPMA:
        /* VQ3 strafe-jumping + CPMA snappy ground + tight A/D & W air-control turning */
        p->max_speed = 10.0f;
        p->ground_accel = 15.0f;
        p->air_accel = 1.0f;
        p->air_wish_cap = 10.0f;
        p->air_control = 6.0f;
        p->air_stop_accel = 2.5f;
        p->cpm_strafe_accel = 70.0f;
        p->cpm_strafe_wish_cap = 1.05f;
        p->friction = 8.0f;
        p->stop_speed = 2.5f;
        p->gravity = 20.0f;
        p->jump_speed = 7.2f;
        p->coyote_time_sec = 0.08f;
        p->jump_buffer_sec = 0.12f;
        p->auto_bhop = 1;
        break;

    case QM_PRESET_HALF_LIFE:
        /* GoldSrc / Source low air-wishspeed cap, high air-accel bunnyhop & crouch-jump */
        p->max_speed = 8.5f;
        p->ground_accel = 10.0f;
        p->air_accel = 120.0f;
        p->air_wish_cap = 0.95f;
        p->friction = 4.0f;
        p->stop_speed = 2.5f;
        p->gravity = 18.5f;
        p->jump_speed = 6.6f;
        p->crouch_jump_boost = 0.55f;
        p->coyote_time_sec = 0.06f;
        p->jump_buffer_sec = 0.10f;
        p->auto_bhop = 1;
        break;

    case QM_PRESET_APEX_LEGENDS:
        /* Stock legend with a weapon out. Sources for every number: APEX_INTEGRATION.md.
         * [G] read from the game's data, [T] tuned here. */
        p->max_speed = QM_HU(173.5f);               /* G */
        p->sprint_speed = QM_HU(260.0f);            /* G (300 with weapons holstered) */
        p->crouch_speed = QM_HU(80.0f);             /* G */
        p->ground_low_speed = QM_HU(120.0f);        /* G */
        p->ground_low_accel = QM_HU(2500.0f);       /* G */
        p->ground_accel_abs = QM_HU(450.0f);        /* G */
        p->sprint_accel = QM_HU(100.0f);            /* G */
        p->ground_decel = QM_HU(1250.0f);           /* G */
        p->friction = 4.0f;                         /* G, unused while ground_decel is set */
        p->stop_speed = QM_HU(100.0f);              /* G, unused while ground_decel is set */
        p->air_accel_abs = QM_HU(500.0f);           /* G */
        p->air_wish_cap = QM_HU(60.0f);             /* G */
        p->air_turn_accel = QM_HU(2.0f);            /* G */
        p->gravity = QM_HU(750.0f);                 /* G */
        p->jump_speed = QM_HU(289.8f);              /* G: sqrt(2 * 750 * 56) */
        p->coyote_time_sec = 0.20f;                 /* G */
        p->coyote_keep_fall = 1;                    /* G */
        p->jump_buffer_sec = 0.0f;                  /* G: only the tick of the press counts */
        p->jump_wall_push = -QM_HU(30.0f);          /* G: towards the wall, for the climb or mantle that follows */
        p->gravity_half_steps = 1;                  /* G */
        p->auto_bhop = 0;
        p->ground_crouch_decel = QM_HU(1500.0f);    /* G: 0.6 * crouched acceleration */
        p->sprint_min_forward = 0.70f;              /* G: 0.707, with room for rounding on diagonals */
        p->air_speed_limit = 1;                     /* G */
        p->land_slow_min_drop = QM_HU(300.0f);      /* G */
        p->land_slow_max_drop = QM_HU(800.0f);      /* G */
        p->land_slow_sec = 1.0f;                    /* G */
        p->land_slow_no_sprint = 0.70f;             /* G */

        p->land_jump_height_frac = 0.30f;           /* G */
        p->land_jump_min_sec = 0.15f;               /* G */
        p->land_jump_full_sec = 0.75f;              /* G */
        p->hop_speed_loss = QM_HU(100.0f);          /* G */
        p->hop_loss_sec = 1.0f;                     /* G */

        p->tap_strafe_enabled = 1;
        p->tap_strafe_window_sec = 0.50f;           /* G */
        p->tap_strafe_full_sec = 0.20f;             /* G */
        p->tap_strafe_strength = 0.70f;             /* G */
        p->tap_strafe_max_delta = QM_HU(182.0f);    /* G: 0.7 * sprint speed */
        p->tap_strafe_after_accel = 1;              /* G */

        p->slide_enabled = 1;
        p->slide_game_rules = 1;                    /* G */
        p->slide_min_speed = QM_HU(200.0f);         /* G */
        p->slide_land_min_speed = QM_HU(90.0f);     /* G */
        p->slide_land_fall_speed = QM_HU(200.0f);   /* G */
        p->slide_exit_speed = QM_HU(125.0f);        /* G */
        p->slide_boost = QM_HU(150.0f);             /* G */
        p->slide_boost_cap = QM_HU(400.0f);         /* G */
        p->slide_cooldown_sec = 2.0f;               /* G */
        p->slide_cooldown_on_start = 1;             /* G */
        p->slide_decel = QM_HU(100.0f);             /* G */
        p->slide_brake_decel = QM_HU(400.0f);       /* G */
        p->slide_keep_per_sec = 0.70f;              /* G */
        p->slide_release_speed = QM_HU(350.0f);     /* G */
        p->slide_steer_accel = 50.0f / 173.5f;      /* G: 50 units/s^2 */
        p->slide_slope_accel = QM_HU(750.0f);       /* G */
        p->slide_max_speed = 0.0f;                  /* G: no ceiling found */
        p->slide_step_loss = 10.0f;                 /* G */
        p->slide_refund_duck_sec = 0.20f;           /* G: the time crouching takes in a slide */
        p->slide_jump_speed = QM_HU(273.9f);        /* G: sqrt(2 * 750 * 50) */
        p->slide_jump_min_speed = QM_HU(350.0f);    /* G */
        p->slide_jump_boost = 0.0f;
        p->slide_boost_lock_sec = 0.40f;            /* G */
        p->slide_tilt_deg = 15.0f;                  /* G */

        p->wall_bounce_enabled = 1;
        p->wall_bounce_probe_dist = QM_HU(17.0f);   /* G */
        p->wall_bounce_push = QM_HU(188.0f);        /* G */
        p->wall_bounce_up = QM_HU(204.9f);          /* G: sqrt(2 * 750 * 28) */
        p->wall_bounce_cooldown = 0.0f;             /* G */
        p->wall_bounce_facing_loss = 0.80f;         /* G */
        p->wall_bounce_max_rise = QM_HU(100.0f);    /* G */
        break;

    case QM_PRESET_APEX_CLASSIC:
        /* The first Apex preset, kept unchanged. Sprint-to-crouch slide boost, downhill slope surfing, tap-strafe air-lurch, wall-bounce */
        p->max_speed = 7.5f;
        p->ground_accel = 11.0f;
        p->air_accel = 45.0f;
        p->air_wish_cap = 1.10f;
        p->friction = 5.5f;
        p->stop_speed = 2.2f;
        p->gravity = 19.0f;
        p->jump_speed = 6.8f;
        p->coyote_time_sec = 0.10f;
        p->jump_buffer_sec = 0.12f;
        p->auto_bhop = 0;

        p->slide_enabled = 1;
        p->slide_min_speed = 4.5f;
        p->slide_exit_speed = 1.8f;
        p->slide_boost = 3.8f;
        p->slide_friction = 0.45f;
        p->slide_steer_accel = 2.5f;
        p->slide_slope_accel = 22.0f;
        p->slide_max_speed = 17.0f;
        p->slide_cooldown_sec = 1.2f;
        p->slide_jump_boost = 1.8f;

        p->tap_strafe_enabled = 1;
        p->tap_strafe_window_sec = 0.40f;
        p->tap_strafe_strength = 0.55f;

        p->wall_bounce_enabled = 1;
        p->wall_bounce_probe_dist = 0.90f;
        p->wall_bounce_push = 6.5f;
        p->wall_bounce_up = 6.2f;
        p->wall_bounce_cooldown = 0.35f;
        break;

    case QM_PRESET_DEADLOCK:
        /* Directional ground/air dash, 3 stamina pips, timed dash-jump burst, downhill crouch-slide */
        p->max_speed = 7.2f;
        p->ground_accel = 12.0f;
        p->air_accel = 35.0f;
        p->air_wish_cap = 1.10f;
        p->friction = 6.5f;
        p->stop_speed = 2.2f;
        p->gravity = 19.6f;
        p->jump_speed = 6.5f;
        p->coyote_time_sec = 0.10f;
        p->jump_buffer_sec = 0.12f;
        p->auto_bhop = 0;

        p->slide_enabled = 1;
        p->slide_min_speed = 4.0f;
        p->slide_exit_speed = 1.6f;
        p->slide_boost = 1.5f;
        p->slide_friction = 0.60f;
        p->slide_steer_accel = 2.8f;
        p->slide_slope_accel = 20.0f;
        p->slide_max_speed = 16.0f;
        p->slide_cooldown_sec = 0.9f;
        p->slide_jump_boost = 1.2f;

        p->dash_enabled = 1;
        p->dash_max_stamina = 3;
        p->dash_stamina_cost = 1.0f;
        p->dash_recharge_sec = 5.0f;
        p->dash_impulse = 13.5f;
        p->dash_duration_sec = 0.28f;
        p->dash_jump_window_start_sec = 0.06f;
        p->dash_jump_window_end_sec = 0.36f;
        p->dash_jump_boost = 4.2f;
        p->dash_jump_up_bonus = 1.0f;

        p->wall_bounce_enabled = 1;
        p->wall_bounce_probe_dist = 0.90f;
        p->wall_bounce_push = 5.5f;
        p->wall_bounce_up = 5.8f;
        p->wall_bounce_cooldown = 0.35f;
        break;

    case QM_PRESET_TITANFALL2:
    case QM_PRESET_TITANFALL2_CLASSIC:
        /* Multiplayer pilot. Sources for every number: TITANFALL_INTEGRATION.md.
         * [G] read from the game's data, [T] tuned here. */
        p->max_speed = QM_HU(173.5f);               /* G */
        p->sprint_speed = QM_HU(260.0f);            /* G */
        p->crouch_speed = QM_HU(80.0f);             /* G */
        p->ground_accel_abs = QM_HU(2500.0f);       /* G */
        p->friction = 4.0f;                         /* G */
        p->stop_speed = QM_HU(100.0f);              /* G */
        p->air_accel_abs = QM_HU(500.0f);           /* G */
        p->air_wish_cap = QM_HU(60.0f);             /* G */
        p->air_turn_accel = QM_HU(2.0f);            /* G */
        p->gravity = QM_HU(750.0f * 0.80f);         /* G */
        p->jump_speed = QM_HU(300.0f);              /* G: sqrt(2 * 750 * 60) */
        p->coyote_time_sec = 0.20f;                 /* G */
        p->jump_buffer_sec = 0.10f;                 /* T */
        p->auto_bhop = 0;

        p->tap_strafe_enabled = 1;
        p->tap_strafe_window_sec = 0.50f;           /* G */
        p->tap_strafe_full_sec = 0.20f;             /* G */
        p->tap_strafe_strength = 0.70f;             /* G */
        p->tap_strafe_max_delta = QM_HU(182.0f);    /* G: 0.7 * sprint speed */

        p->air_jump_count = 1;                      /* G */
        p->air_jump_speed = QM_HU(300.0f);          /* G */
        p->air_jump_redirect = QM_HU(180.0f);       /* G */
        p->air_jump_min_fraction = 0.25f;           /* G */

        p->slide_enabled = 1;
        p->slide_min_speed = QM_HU(200.0f);         /* G */
        p->slide_walk_min_speed = QM_HU(160.0f);    /* T: lets a plain walk crouch-slide */
        p->slide_exit_speed = QM_HU(125.0f);        /* G */
        p->slide_boost = QM_HU(150.0f);             /* G */
        p->slide_boost_cap = QM_HU(400.0f);         /* G */
        p->slide_cooldown_sec = 2.0f;               /* G */
        p->slide_cooldown_on_start = 1;             /* G */
        p->slide_decel = QM_HU(50.0f);              /* G */
        p->slide_brake_decel = QM_HU(400.0f);       /* G */
        p->slide_keep_per_sec = 0.70f;              /* G */
        p->slide_release_speed = QM_HU(350.0f);     /* G value, use inferred */
        p->slide_steer_accel = 50.0f / 173.5f;      /* G: 50 units/s^2 */
        p->slide_slope_accel = QM_HU(600.0f);       /* T: plain gravity along the slope */
        p->slide_max_speed = 17.0f;                 /* T: slope-gain ceiling, as in the Apex preset */
        p->slide_jump_speed = QM_HU(273.9f);        /* G: sqrt(2 * 750 * 50) */
        p->slide_jump_min_speed = QM_HU(350.0f);    /* G */
        p->slide_jump_boost = 0.0f;
        p->slide_boost_lock_sec = 0.40f;            /* G */
        p->slide_tilt_deg = 15.0f;                  /* G */

        p->wall_run_enabled = 1;
        p->wall_run_look_back_speed = 1.0f;         /* ours: no slower */
        p->wall_run_probe_dist = QM_HU(13.0f);      /* G */
        p->wall_run_min_speed = 1.5f;               /* T */
        p->wall_run_min_air_sec = 0.08f;            /* T */
        p->wall_run_time_limit = 1.75f;             /* G */
        p->wall_run_max_speed = QM_HU(420.0f);      /* G */
        p->wall_run_back_speed = QM_HU(50.0f);      /* G */
        p->wall_run_accel = QM_HU(1500.0f);         /* G */
        p->wall_run_friction = 4.0f;                /* G */
        p->wall_run_max_climb = QM_HU(225.0f);      /* G */
        p->wall_run_climb_accel = QM_HU(360.0f);    /* G */
        p->wall_run_auto_climb = 0.65f;             /* G */
        p->wall_run_up_boost = QM_HU(250.0f);       /* G */
        p->wall_run_gravity_ramp = 0.70f;           /* G */
        p->wall_run_slip_start = 1.50f;             /* G */
        p->wall_run_slip_sec = 1.0f;                /* G */
        p->wall_run_idle_slip = 0.70f;              /* G */
        p->wall_run_fall_push = QM_HU(70.0f);       /* G */
        p->wall_run_away_dot = 0.70f;               /* G */
        p->wall_run_away_sec = 0.05f;               /* G */
        p->wall_run_turn_dot = 0.80f;               /* G */
        p->wall_run_same_wall_dot = 0.90f;          /* G */
        p->wall_run_top_decel = QM_HU(3000.0f);     /* G */
        p->wall_jump_out = QM_HU(205.0f);           /* G */
        p->wall_jump_up = QM_HU(230.0f);            /* G */
        p->wall_jump_input = QM_HU(80.0f);          /* G */
        p->wall_jump_repel_sec = 0.20f;             /* G */
        p->wall_coyote_sec = 0.20f;                 /* T */
        p->wall_run_tilt_deg = 15.0f;               /* G */
        p->wall_run_tilt_rate = 6.0f;               /* G */
        p->wall_run_tilt_lead_sec = 0.25f;          /* G */
        if (preset == QM_PRESET_TITANFALL2_CLASSIC) {
            break; /* our first port, kept to compare: the same numbers under formulas of our own */
        }

        /* The game's formulas, order of steps and conditions */
        p->ground_free_decel = QM_HU(1500.0f);      /* G: 0.6 * acceleration; friction and stop speed go unused */
        p->coyote_keep_fall = 1;                    /* G */
        p->jump_buffer_sec = 0.0f;                  /* G: only the tick of the press counts */
        p->jump_wall_push = -QM_HU(30.0f);          /* G: towards the wall */
        p->land_hop_sec = 0.10f;                    /* G */
        p->land_hop_height_frac = 0.75f;            /* G */
        p->land_hop_speed_loss = QM_HU(12.0f);      /* G */
        p->land_hop_speed_floor = QM_HU(450.0f);    /* G */
        p->gravity_half_steps = 1;                  /* G */
        p->tap_strafe_after_accel = 1;              /* G */
        p->slide_game_rules = 1;                    /* G */
        p->slide_walk_min_speed = 0.0f;             /* G: walking is too slow to slide */
        p->slide_max_speed = 0.0f;                  /* G: slopes have no ceiling */
        p->wall_run_game_rules = 1;                 /* G */
        p->crouch_kick = 1;
        p->wall_run_max_lean = 0.70f;               /* G */
        p->wall_run_min_speed = 0.0f;               /* G */
        p->wall_run_min_air_sec = 0.0f;             /* G */
        p->wall_jump_repel_sec = 0.0f;              /* G: the soft push away exists but nothing uses it */
        p->wall_coyote_sec = 0.20f;                 /* G */
        break;

    case QM_PRESET_CUSTOM:
    default:
        /* Hybrid sandbox preset exposing all mechanics for live tuning */
        p->max_speed = 9.0f;
        p->ground_accel = 12.0f;
        p->air_accel = 20.0f;
        p->air_wish_cap = 2.0f;
        p->air_control = 2.5f;
        p->friction = 6.0f;
        p->stop_speed = 2.5f;
        p->gravity = 19.6f;
        p->jump_speed = 7.0f;
        p->auto_bhop = 1;

        p->slide_enabled = 1;
        p->slide_min_speed = 4.2f;
        p->slide_exit_speed = 1.6f;
        p->slide_boost = 3.0f;
        p->slide_friction = 0.55f;
        p->slide_steer_accel = 2.5f;
        p->slide_slope_accel = 20.0f;
        p->slide_max_speed = 18.0f;
        p->slide_cooldown_sec = 1.0f;
        p->slide_jump_boost = 1.5f;

        p->tap_strafe_enabled = 1;
        p->tap_strafe_window_sec = 0.40f;
        p->tap_strafe_strength = 0.45f;

        p->dash_enabled = 1;
        p->dash_max_stamina = 3;
        p->dash_stamina_cost = 1.0f;
        p->dash_recharge_sec = 4.5f;
        p->dash_impulse = 13.0f;
        p->dash_duration_sec = 0.28f;
        p->dash_jump_window_start_sec = 0.06f;
        p->dash_jump_window_end_sec = 0.36f;
        p->dash_jump_boost = 3.5f;
        p->dash_jump_up_bonus = 0.8f;

        p->wall_bounce_enabled = 1;
        break;
    }
}

void qm_state_init(qm_state_t* state, const qm_params_t* params) {
    if (!state) {
        return;
    }
    memset(state, 0, sizeof(*state));
    if (params && params->dash_max_stamina > 0) {
        state->stamina = (float)params->dash_max_stamina;
    }
    state->mode = QM_MODE_GROUND;
}

float qm_horiz_speed(const float vel[3]) {
    if (!vel) {
        return 0.0f;
    }
    return hypotf(vel[0], vel[1]);
}

void qm_yaw_basis(float cam_yaw_rad, float out_forward[2], float out_right[2]) {
    float s = sinf(cam_yaw_rad);
    float c = cosf(cam_yaw_rad);
    if (out_forward) {
        out_forward[0] = -s;
        out_forward[1] = c;
    }
    if (out_right) {
        out_right[0] = c;
        out_right[1] = s;
    }
}

/* Classic Quake PM_Friction on horizontal XY velocity */
static void qm_apply_friction(float vel[3], float friction, float stop_speed, float dt) {
    float speed = hypotf(vel[0], vel[1]);
    if (speed < 1e-4f) {
        vel[0] = 0.0f;
        vel[1] = 0.0f;
        return;
    }
    float control = (speed < stop_speed) ? stop_speed : speed;
    float drop = control * friction * dt;
    float new_speed = speed - drop;
    if (new_speed < 0.0f) {
        new_speed = 0.0f;
    }
    float scale = new_speed / speed;
    vel[0] *= scale;
    vel[1] *= scale;
}

/* Apex ground movement: brake the speed the input does not ask for, then accelerate at a rate picked by the total
 * speed. The game does this once per frame; small fixed steps keep the result the same at every tick rate. */
static void qm_step_ground_move(const qm_params_t* p, float vel[3], const float wishdir[2], int has_wish, float cap,
                                float decel, int crouched, float dt) {
    const int steps = (int)ceilf(dt * 480.0f - 0.01f) > 1 ? (int)ceilf(dt * 480.0f - 0.01f) : 1;
    const float h = dt / (float)steps;
    for (int i = 0; i < steps; ++i) {
        const float speed = hypotf(vel[0], vel[1]);
        const float rate = crouched || speed < p->ground_low_speed ? p->ground_low_accel
            : speed < p->max_speed - QM_HU(1.0f) ? p->ground_accel_abs : p->sprint_accel;
        const float along = has_wish ? vel[0] * wishdir[0] + vel[1] * wishdir[1] : 0.0f;
        const float kept = along > 0.0f ? along * fminf(along * cap / (speed * speed), 1.0f) : 0.0f;
        const float kx = wishdir[0] * kept, ky = wishdir[1] * kept;
        const float rx = vel[0] - kx, ry = vel[1] - ky, rest = hypotf(rx, ry);
        const float s = rest > QM_MIN_EPS ? fmaxf(0.0f, rest - decel * h) / rest : 0.0f;
        vel[0] = rx * s + kx;
        vel[1] = ry * s + ky;
        const float room = has_wish ? cap - (vel[0] * wishdir[0] + vel[1] * wishdir[1]) : 0.0f;
        if (room > 0.0f) {
            const float limit = fmaxf(hypotf(vel[0], vel[1]), cap), add = fminf(rate * h, room);
            vel[0] += wishdir[0] * add;
            vel[1] += wishdir[1] * add;
            const float now = hypotf(vel[0], vel[1]);
            if (now > limit) {
                vel[0] *= limit / now;
                vel[1] *= limit / now;
            }
        }
    }
}

/* Titanfall 2 ground movement: speed the input does not ask for goes at a constant rate, the rest is kept */
static void qm_free_decel_move(const qm_params_t* p, float vel[3], const float wishdir[2], int has_wish, float cap,
                               float decel, float dt) {
    const float speed_sq = vel[0] * vel[0] + vel[1] * vel[1];
    const float along = has_wish ? vel[0] * wishdir[0] + vel[1] * wishdir[1] : 0.0f;
    const float kept = along > 0.0f ? along * fminf(along * cap / speed_sq, 1.0f) : 0.0f;
    const float rx = vel[0] - (has_wish ? wishdir[0] * kept : 0.0f), ry = vel[1] - (has_wish ? wishdir[1] * kept : 0.0f);
    const float rest = hypotf(rx, ry);
    const float s = rest > QM_MIN_EPS ? fmaxf(0.0f, rest - decel * dt) / rest : 0.0f;
    vel[0] = rx * s + (has_wish ? wishdir[0] * kept : 0.0f);
    vel[1] = ry * s + (has_wish ? wishdir[1] * kept : 0.0f);
    if (has_wish) {
        const float limit = fmaxf(hypotf(vel[0], vel[1]), cap);
        const float room = cap - (vel[0] * wishdir[0] + vel[1] * wishdir[1]);
        if (room > 0.0f) {
            const float add = fminf(p->ground_accel_abs * dt, room);
            vel[0] += wishdir[0] * add;
            vel[1] += wishdir[1] * add;
        }
        const float now = hypotf(vel[0], vel[1]);
        if (now > limit) {
            vel[0] *= limit / now;
            vel[1] *= limit / now;
        }
    }
}

/* Titanfall 2 slide steering: input along the slide does nothing, only the sideways or backward rest pushes */
static void qm_slide_steer(const qm_params_t* p, const float wishdir[2], float wish_scale, float dt, float vel[3]) {
    const float speed = hypotf(vel[0], vel[1]);
    float x = wishdir[0] * wish_scale, y = wishdir[1] * wish_scale;
    if (speed > QM_MIN_EPS) {
        const float ahead = fmaxf((x * vel[0] + y * vel[1]) / speed, 0.0f);
        x -= ahead * vel[0] / speed;
        y -= ahead * vel[1] / speed;
    }
    const float size = hypotf(x, y);
    if (size < 0.01f) {
        return;
    }
    const float dir[2] = { x / size, y / size };
    const float room = p->crouch_speed * size - (vel[0] * dir[0] + vel[1] * dir[1]);
    if (room <= 0.0f) {
        return;
    }
    const float add = fminf(p->slide_steer_accel * p->max_speed * dt, room);
    vel[0] += dir[0] * add;
    vel[1] += dir[1] * add;
    const float limit = fmaxf(speed, p->crouch_speed), now = hypotf(vel[0], vel[1]);
    if (now > limit) {
        vel[0] *= limit / now;
        vel[1] *= limit / now;
    }
}

/* Classic Quake/Source PM_Accelerate / PM_AirAccelerate */
static void qm_accelerate(
    float       vel[3],
    const float wishdir[2],
    float       wishspeed_cap,
    float       wishspeed_accel,
    float       accel,
    float       dt)
{
    if (wishspeed_cap <= 0.0f || accel <= 0.0f) {
        return;
    }
    float current_speed = vel[0] * wishdir[0] + vel[1] * wishdir[1];
    float add_speed = wishspeed_cap - current_speed;
    if (add_speed <= 0.0f) {
        return;
    }
    float accel_speed = accel * dt * wishspeed_accel;
    if (accel_speed > add_speed) {
        accel_speed = add_speed;
    }
    vel[0] += accel_speed * wishdir[0];
    vel[1] += accel_speed * wishdir[1];
}

/* CPMA CPM_AirControl: rotates horizontal velocity toward wishdir while preserving speed */
static void qm_cpm_air_control(
    float       vel[3],
    const float wishdir[2],
    float       air_control,
    float       dt)
{
    if (air_control <= 0.0f) {
        return;
    }
    float speed = hypotf(vel[0], vel[1]);
    if (speed < 0.25f) {
        return;
    }
    float dir_x = vel[0] / speed;
    float dir_y = vel[1] / speed;
    float dot = dir_x * wishdir[0] + dir_y * wishdir[1];
    if (dot <= 0.0f) {
        return;
    }
    float k = air_control * dot * dot * dt;
    float nx = dir_x * speed + wishdir[0] * (k * speed);
    float ny = dir_y * speed + wishdir[1] * (k * speed);
    float norm = hypotf(nx, ny);
    if (norm > QM_MIN_EPS) {
        vel[0] = (nx / norm) * speed;
        vel[1] = (ny / norm) * speed;
    }
}

/* Apex wall bounce: a jump out of a wall climb. Speed into the wall is lost, speed along it is kept. */
static int qm_try_climb_jump(const qm_params_t* p, const qm_input_t* input, const float wishdir[2], float wish_scale,
                             qm_state_t* st) {
    float fwd[2], n[2];
    if (!st->wall_climbing && st->vel[2] > p->wall_bounce_max_rise) {
        return 0;
    }
    qm_yaw_basis(input->cam_yaw_rad, fwd, NULL);
    if (!qm_pilot_probe(input, st->pos, 0.0f, fwd[0], fwd[1], p->wall_bounce_probe_dist * 1.43f, n, NULL)) {
        return 0;
    }
    const float facing = -(fwd[0] * n[0] + fwd[1] * n[1]);
    if (facing <= 0.70f || !qm_pilot_probe(input, st->pos, 0.0f, -n[0], -n[1], p->wall_bounce_probe_dist, n, NULL)) {
        return 0;
    }
    const float pushing = qm_clampf(-(wishdir[0] * n[0] + wishdir[1] * n[1]) * wish_scale, 0.0f, 1.0f);
    const float out = p->wall_bounce_push * (1.0f - p->wall_bounce_facing_loss * facing * pushing);
    const float now = st->vel[0] * n[0] + st->vel[1] * n[1];
    if (now < out) {
        st->vel[0] += n[0] * (out - now);
        st->vel[1] += n[1] * (out - now);
    }
    st->vel[2] = fmaxf(st->vel[2], p->wall_bounce_up);
    st->wall_bounce_timer = p->wall_bounce_cooldown;
    st->wall_bounced = 1;
    st->left_by_jump = 1;
    if (p->tap_strafe_enabled) {
        st->tap_strafe_timer = p->tap_strafe_window_sec;
    }
    return 1;
}

/* Try wall-bounce via optional surface normal probe callback */
static int qm_try_wall_bounce(
    const qm_params_t* params,
    const qm_input_t*  input,
    const float        wishdir[2],
    int                has_wish,
    qm_state_t*        st)
{
    if (!params->wall_bounce_enabled || !input->wall_probe || st->wall_bounce_timer > 0.0f) {
        return 0;
    }

    float probe_dirs[4][3];
    int dir_count = 0;

    float hspd = hypotf(st->vel[0], st->vel[1]);
    if (hspd > 0.5f) {
        probe_dirs[dir_count][0] = st->vel[0] / hspd;
        probe_dirs[dir_count][1] = st->vel[1] / hspd;
        probe_dirs[dir_count][2] = 0.0f;
        ++dir_count;
    }
    if (has_wish) {
        probe_dirs[dir_count][0] = wishdir[0];
        probe_dirs[dir_count][1] = wishdir[1];
        probe_dirs[dir_count][2] = 0.0f;
        ++dir_count;
    }
    float fwd[2], right[2];
    qm_yaw_basis(input->cam_yaw_rad, fwd, right);
    probe_dirs[dir_count][0] = right[0];
    probe_dirs[dir_count][1] = right[1];
    probe_dirs[dir_count][2] = 0.0f;
    ++dir_count;
    probe_dirs[dir_count][0] = -right[0];
    probe_dirs[dir_count][1] = -right[1];
    probe_dirs[dir_count][2] = 0.0f;
    ++dir_count;

    float max_dist = (params->wall_bounce_probe_dist > 0.1f) ? params->wall_bounce_probe_dist : 0.9f;
    for (int i = 0; i < dir_count; ++i) {
        qm_wall_probe_result_t hit;
        memset(&hit, 0, sizeof(hit));
        if (!input->wall_probe(st->pos, probe_dirs[i], max_dist, &hit, input->wall_probe_ctx)) {
            continue;
        }
        if (!hit.hit || !qm_isfinite3(hit.normal)) {
            continue;
        }
        float nlen = sqrtf(hit.normal[0] * hit.normal[0] + hit.normal[1] * hit.normal[1] + hit.normal[2] * hit.normal[2]);
        if (nlen < QM_MIN_EPS) {
            continue;
        }
        float nx = hit.normal[0] / nlen;
        float ny = hit.normal[1] / nlen;
        float nz = hit.normal[2] / nlen;
        /* Only bounce off near-vertical walls (not floors or ceilings) */
        if (fabsf(nz) > 0.35f) {
            continue;
        }
        float nhlen = hypotf(nx, ny);
        if (nhlen < QM_MIN_EPS) {
            continue;
        }
        nx /= nhlen;
        ny /= nhlen;

        /* Remove inward component into the wall and apply outward push + vertical launch */
        float vn = st->vel[0] * nx + st->vel[1] * ny;
        if (vn < 0.0f) {
            st->vel[0] -= vn * nx;
            st->vel[1] -= vn * ny;
        }
        float push = fmaxf(params->wall_bounce_push, -vn);
        st->vel[0] += nx * push;
        st->vel[1] += ny * push;
        st->vel[2] = fmaxf(st->vel[2], params->wall_bounce_up);
        st->wall_bounce_timer = params->wall_bounce_cooldown;
        st->wall_bounced = 1;
        if (params->tap_strafe_enabled) {
            st->tap_strafe_timer = params->tap_strafe_window_sec;
        }
        return 1;
    }
    return 0;
}

static void qm_apply_lurch(const qm_params_t* p, const float wishdir[2], qm_state_t* st) {
    /* One angular impulse per press. Rotate in XY without scaling vertical speed. */
    if (st->tap_strafe_timer > 1e-6f && !st->wall_bounced &&
        !st->wall_jumped && !st->air_jumped) {
        float fade = p->tap_strafe_window_sec - p->tap_strafe_full_sec;
        float weight = fade > 0 ? fminf(1, st->tap_strafe_timer / fade) : 1;
        float gain = qm_clampf(p->tap_strafe_strength * weight, 0, 1);
        float x = st->vel[0], y = st->vel[1];
        float dot = x * wishdir[0] + y * wishdir[1];
        float cross = x * wishdir[1] - y * wishdir[0];
        float speed = hypotf(x, y);
        if (p->tap_strafe_max_delta > 0.0f && speed > 0.5f && gain > 0) {
            /* Blend heading toward the key at constant speed, with a limited velocity change */
            float bx = x / speed + (wishdir[0] - x / speed) * gain;
            float by = y / speed + (wishdir[1] - y / speed) * gain;
            float blen = hypotf(bx, by);
            if (blen > 1e-3f) {
                float dx = bx / blen * speed - x, dy = by / blen * speed - y;
                float dlen = hypotf(dx, dy);
                float lim = dlen > p->tap_strafe_max_delta ? p->tap_strafe_max_delta / dlen : 1.0f;
                st->vel[0] += dx * lim;
                st->vel[1] += dy * lim;
                st->tap_strafed = dlen > 1e-3f;
            }
        } else if (speed > 0.5f && gain > 0 && dot < 0.999999f * speed) {
            float turn = atan2f(cross == 0 ? 0.0f : cross, dot) * gain;
            float loss = 1 - qm_clampf(p->tap_strafe_retention, 0, 1);
            float keep = fmaxf(0, 1 - weight * loss * (1 - dot / speed));
            float cs = cosf(turn), sn = sinf(turn);
            st->vel[0] = keep * (x * cs - y * sn);
            st->vel[1] = keep * (x * sn + y * cs);
            st->tap_strafed = 1;
        }
    }
}

/* slide_any_direction: running at this share of the normal speed is enough to start a slide */
#define QM_ANY_SLIDE_RUN 0.9f

/* slide_any_direction: in a slide a held key means the way it pointed when the slide began or the key was pressed, so the
 * view can turn freely. Rewrites wf and wr to say the same in the frame of the camera. */
static void qm_slide_keep_keys(const qm_params_t* p, float yaw, float* wf, float* wr, qm_state_t* st) {
    if (!p->slide_any_direction || !p->slide_game_rules) {
        return;
    }
    if (st->wall_running || st->look_active) {
        st->slide_key_air = 0;
    }
    const int   in_slide = (st->sliding || st->slide_carried || st->slide_key_air) && !st->wall_running && !st->look_active;
    const float keys[2] = { *wf, *wr };
    for (int i = 0; i < 2; ++i) {
        const int sign = keys[i] > QM_LOOK_KEY_ON ? 1 : keys[i] < -QM_LOOK_KEY_ON ? -1 : 0;
        if (!in_slide || sign == 0 || sign != st->slide_key_held[i]) {
            st->slide_key_yaw[i] = yaw;
        }
        st->slide_key_held[i] = sign;
    }
    /* The small rest of a stick pushed along one axis belongs to that push */
    if (st->slide_key_held[0] == 0 && st->slide_key_held[1] != 0) st->slide_key_yaw[0] = st->slide_key_yaw[1];
    if (st->slide_key_held[1] == 0 && st->slide_key_held[0] != 0) st->slide_key_yaw[1] = st->slide_key_yaw[0];
    if (st->slide_key_air) {
        int away = 0;
        for (int i = 0; i < 2; ++i) away |= st->slide_key_held[i] != 0 && qm_pilot_angle_between(yaw, st->slide_key_yaw[i]) > QM_LOOK_BACK_ANGLE;
        if (!away) {
            st->slide_key_air = 0;
            return;
        }
    }
    if (!in_slide || (st->slide_key_yaw[0] == yaw && st->slide_key_yaw[1] == yaw)) {
        return;
    }
    const float a = st->slide_key_yaw[0] - yaw, b = st->slide_key_yaw[1] - yaw; /* counter-clockwise */
    *wf = keys[0] * cosf(a) + keys[1] * sinf(b);
    *wr = keys[1] * cosf(b) - keys[0] * sinf(a);
}

/* slide_any_direction: running, and not pushing against the way the player moves */
static int qm_any_slide_ready(const qm_params_t* p, const qm_state_t* st, const float wishdir[2], int has_wish, float hspd) {
    return p->slide_any_direction && p->slide_game_rules && has_wish && hspd > QM_MIN_EPS &&
           hspd >= fminf(p->slide_min_speed, QM_ANY_SLIDE_RUN * p->max_speed) &&
           st->vel[0] * wishdir[0] + st->vel[1] * wishdir[1] >= -0.01f * hspd;
}

/* Slide start with its boost. A slide that is not full carries the current speed and leaves the boost ready. */
static void qm_begin_slide(const qm_params_t* p, int full, int boost_ready, qm_state_t* st) {
    const float hspd = hypotf(st->vel[0], st->vel[1]);
    st->sliding = 1;
    st->slide_started = 1;
    st->slide_sec = 0.0f;
    st->slide_boost_given = 0.0f;
    st->slide_long_jump = full && boost_ready;
    st->slide_last_flat = 0;
    st->slide_spent = 1;
    if (full && boost_ready && p->slide_boost > 0.0f && hspd > QM_MIN_EPS) {
        float dir_x = st->vel[0] / hspd;
        float dir_y = st->vel[1] / hspd;
        float boosted = hspd + p->slide_boost;
        float boost_cap = p->slide_boost_cap > 0.0f ? p->slide_boost_cap : p->slide_max_speed;
        if (st->slide_cooldown > 0.0f) {
            /* Too early for the timed boost: repeats must not stack past one boost on top of a run */
            float early_cap = fmaxf(p->max_speed, p->sprint_speed) + p->slide_boost;
            boost_cap = boost_cap > 0.0f ? fminf(boost_cap, early_cap) : early_cap;
        }
        if (boost_cap > 0.0f) {
            boosted = fmaxf(hspd, fminf(boosted, boost_cap));
        }
        if (boosted > hspd) {
            st->slide_boost_given = boosted - hspd;
            st->vel[0] = dir_x * boosted;
            st->vel[1] = dir_y * boosted;
        }
        if (st->slide_cooldown <= 0.0f || p->slide_cooldown_on_start) {
            st->slide_cooldown = p->slide_cooldown_sec;
        }
    } else if (full && p->slide_cooldown_on_start) {
        st->slide_cooldown = p->slide_cooldown_sec;
    }
}

int qm_start_air_slide(const qm_params_t* p, qm_state_t* st) {
    if (!p || !st || !p->slide_enabled || qm_horiz_speed(st->vel) < p->slide_min_speed) {
        return 0;
    }
    qm_begin_slide(p, 1, p->slide_no_cooldown || st->slide_cooldown <= 0.0f, st);
    st->horiz_speed = qm_horiz_speed(st->vel);
    return 1;
}

void qm_step(
    const qm_params_t* params,
    const qm_input_t*  input,
    const qm_state_t*  in_state,
    qm_state_t*        out_state)
{
    if (!params || !input || !in_state || !out_state) {
        return;
    }

    qm_state_t st = *in_state;
    /* Clear per-step event flags */
    st.jumped = 0;
    st.slide_started = 0;
    st.slide_jumped = 0;
    st.tap_strafed = 0;
    st.dashed = 0;
    st.dash_jumped = 0;
    st.wall_bounced = 0;
    st.wall_run_started = 0;
    st.wall_run_ended = 0;
    st.wall_jumped = 0;
    st.crouch_kicked = 0;
    st.air_jumped = 0;

    if (!qm_isfinite3(st.pos)) {
        st.pos[0] = st.pos[1] = st.pos[2] = 0.0f;
    }
    if (!qm_isfinite3(st.vel)) {
        st.vel[0] = st.vel[1] = st.vel[2] = 0.0f;
    }

    float dt = input->dt_sec;
    if (!isfinite(dt) || dt <= 0.0f) {
        st.horiz_speed = qm_horiz_speed(st.vel);
        *out_state = st;
        return;
    }
    if (dt > QM_MAX_DT_SEC) {
        dt = QM_MAX_DT_SEC;
    }

    /* Normalize surface slope normal (default flat ground +Z) */
    float slope_n[3] = { 0.0f, 0.0f, 1.0f };
    if (qm_isfinite3(input->slope_normal)) {
        float slen = sqrtf(
            input->slope_normal[0] * input->slope_normal[0] +
            input->slope_normal[1] * input->slope_normal[1] +
            input->slope_normal[2] * input->slope_normal[2]);
        if (slen > QM_MIN_EPS) {
            slope_n[0] = input->slope_normal[0] / slen;
            slope_n[1] = input->slope_normal[1] / slen;
            slope_n[2] = input->slope_normal[2] / slen;
        }
    }

    /* Camera horizontal basis & wish direction */
    float fwd[2], right[2], view_fwd[2], view_right[2];
    const float cam_yaw = isfinite(input->cam_yaw_rad) ? input->cam_yaw_rad : 0.0f;
    float steer_pitch = isfinite(input->cam_pitch_rad) ? qm_clampf(input->cam_pitch_rad, -1.57f, 1.57f) : 0.0f;
    qm_yaw_basis(cam_yaw, view_fwd, view_right);

    float wf = qm_clampf(isfinite(input->wish_forward) ? input->wish_forward : 0.0f, -1.0f, 1.0f);
    float wr = qm_clampf(isfinite(input->wish_right) ? input->wish_right : 0.0f, -1.0f, 1.0f);
    const unsigned mask = (wf > 0.5f ? 1u : wf < -0.5f ? 2u : 0u) |
                          (wr > 0.5f ? 4u : wr < -0.5f ? 8u : 0u);
    if (!st.wall_running) st.wall_look_slow = 0.0f;
    /* Everything below moves in the frame of move_yaw; only the camera lean uses the real view */
    st.move_yaw = qm_pilot_free_look(params, input->on_ground, cam_yaw, &wf, &wr, &steer_pitch, &st);
    qm_yaw_basis(st.move_yaw, fwd, right);
    qm_slide_keep_keys(params, st.move_yaw, &wf, &wr, &st);
    float wx = fwd[0] * wf + right[0] * wr;
    float wy = fwd[1] * wf + right[1] * wr;
    float wlen = hypotf(wx, wy);
    float wishdir[2] = { 0.0f, 0.0f };
    int has_wish = 0;
    float wish_scale = 0.0f;
    if (wlen > 1e-4f) {
        wishdir[0] = wx / wlen;
        wishdir[1] = wy / wlen;
        wish_scale = (wlen > 1.0f) ? 1.0f : wlen;
        has_wish = 1;
    }
    float wishspeed = params->max_speed * wish_scale;
    if (params->sprint_speed > 0.0f && input->sprint_held && wf > 0.35f && !input->crouch_held &&
        wf >= params->sprint_min_forward * wlen) {
        wishspeed = params->sprint_speed * wish_scale;
    }
    qm_pilot_wish_t pilot_wish = {
        { wishdir[0], wishdir[1] }, wish_scale, { fwd[0], fwd[1] }, { right[0], right[1] }, has_wish,
        wf, wr, steer_pitch, { view_fwd[0], view_fwd[1] }, { view_right[0], view_right[1] }
    };

    /* Tick persistent cooldowns & stamina recharge */
    if (st.slide_cooldown > 0.0f) {
        st.slide_cooldown = fmaxf(0.0f, st.slide_cooldown - dt);
    }
    if (st.wall_bounce_timer > 0.0f) {
        st.wall_bounce_timer = fmaxf(0.0f, st.wall_bounce_timer - dt);
    }
    int fresh = input->move_press > 0 ||
                (input->move_press == 0 && (mask & ~st.move_mask) != 0);
    st.move_mask = mask;
    if (input->on_ground || !params->tap_strafe_enabled)
        st.tap_strafe_timer = 0.0f;
    if (params->dash_enabled && params->dash_max_stamina > 0) {
        float max_stam = (float)params->dash_max_stamina;
        if (st.stamina < max_stam && params->dash_recharge_sec > QM_MIN_EPS) {
            st.stamina = fminf(max_stam, st.stamina + (dt / params->dash_recharge_sec));
        } else if (st.stamina > max_stam) {
            st.stamina = max_stam;
        }
    }

    /* Advance dash timers */
    if (st.dash_timer > 0.0f) {
        st.dash_timer = fmaxf(0.0f, st.dash_timer - dt);
    }
    if (st.dash_active_window) {
        st.dash_elapsed += dt;
        if (st.dash_elapsed > params->dash_jump_window_end_sec + 0.05f && st.dash_timer <= 0.0f) {
            st.dash_active_window = 0;
        }
    }

    /* Coyote time & jump input buffer */
    int on_ground = input->on_ground ? 1 : 0;
    if (on_ground) {
        st.coyote_timer = params->coyote_time_sec;
    } else if (st.coyote_timer > 0.0f) {
        st.coyote_timer = fmaxf(0.0f, st.coyote_timer - dt);
    }

    /* Split gravity: the rest of the last tick and the first half of this one come before the jump check */
    const float half_gravity = params->gravity_half_steps ? 0.5f * params->gravity * dt : 0.0f;
    const int fell_first = half_gravity > 0.0f && !on_ground && !st.wall_running;
    if (fell_first) {
        st.vel[2] -= st.gravity_owed + half_gravity;
    }
    st.gravity_owed = 0.0f;

    /* Pilot kit bookkeeping: touching the ground hands back the double jump and forgets walls */
    st.wall_repel_timer = fmaxf(0.0f, st.wall_repel_timer - dt);
    if (params->wall_run_crouch_hold && !st.wall_running) {
        if (!input->crouch_held || input->crouch_pressed || st.duck_sec <= 0.0f) {
            st.wall_crouch = QM_WALL_CROUCH_NONE;
        } else if (st.wall_crouch != QM_WALL_CROUCH_SPENT || on_ground) {
            st.wall_crouch = QM_WALL_CROUCH_KEPT;
        }
    }
    st.duck_sec = input->crouch_held ? fminf(st.duck_sec + dt, 10.0f) : 0.0f;
    int landed = 0;
    float landing_fall_speed = 0.0f;
    float foot_share = 1.0f;
    if (st.has_landed) {
        st.since_land_sec = fminf(st.since_land_sec + dt, 60.0f);
    }
    if (on_ground) {
        /* Shorter gaps are steps and bumps, not landings */
        if (st.air_sec > 0.10f) {
            landed = 1;
            landing_fall_speed = st.fall_speed;
            if (params->land_slow_max_drop > params->land_slow_min_drop) {
                const float drop = params->gravity > QM_MIN_EPS ? st.fall_speed * st.fall_speed / (2.0f * params->gravity) : 0.0f;
                const float t = st.has_landed ? qm_clampf(st.since_land_sec / fmaxf(params->land_slow_sec, QM_MIN_EPS), 0.0f, 1.0f) : 1.0f;
                const float now = qm_clampf((drop - params->land_slow_min_drop) / (params->land_slow_max_drop - params->land_slow_min_drop), 0.0f, 1.0f);
                st.land_slow = fmaxf(now, st.land_slow * (1.0f - t * t));
                st.vel[0] *= 1.0f - now;
                st.vel[1] *= 1.0f - now;
            }
            st.has_landed = 1;
            st.since_land_sec = 0.0f;
        }
        st.fall_speed = 0.0f;
        if (st.wall_running) {
            qm_pilot_leave_wall(params, &st);
        }
        st.air_sec = 0.0f;
        st.air_jumps_used = 0;
        st.has_last_wall = 0;
        st.wall_weak = params->wall_run_game_rules; /* walking off an edge into a wall gives no lift, a jump does */
        st.wall_run_count = 0;
        st.wall_repel_timer = 0.0f;
        st.wall_coyote_timer = 0.0f;
    } else {
        st.wall_coyote_timer = params->wall_run_enabled && !input->leave_wall ? fmaxf(0.0f, st.wall_coyote_timer - dt) : 0.0f;
        if (st.air_sec <= 0.0f && st.coyote_timer > 0.0f) {
            st.left_by_jump = 0; /* walked off an edge */
        }
        st.air_sec = fminf(st.air_sec + dt, 60.0f);
        if (st.wall_running && !params->wall_run_enabled) {
            qm_pilot_leave_wall(params, &st);
        }
        if (qm_pilot_try_attach(params, input, &pilot_wish, &st)) {
            st.coyote_timer = 0.0f;
            st.wall_coyote_timer = 0.0f;
        }
    }

    if (st.wall_running) st.wall_contact_tick = st.wall_run_started ? 1 : st.wall_contact_tick + 1;
    else if (st.wall_coyote_timer <= 0.0f) st.wall_contact_tick = 0;
    if (st.wall_coyote_timer <= 0.0f) st.wall_boost = QM_WALL_BOOST_NONE;

    /* A hard landing keeps the feet slow for a while */
    if (on_ground && st.land_slow > 0.0f) {
        const float t = st.since_land_sec / fmaxf(params->land_slow_sec, QM_MIN_EPS);
        if (t >= 1.0f || params->land_slow_sec <= 0.0f) {
            st.land_slow = 0.0f;
        } else {
            const float share = 1.0f - (1.0f - t * t) * st.land_slow;
            if (share < params->land_slow_no_sprint) {
                wishspeed = fminf(wishspeed, params->max_speed * wish_scale);
            }
            wishspeed *= share;
            foot_share = share;
        }
    }

    if (input->jump_pressed) {
        st.jump_buffer_timer = fmaxf(params->jump_buffer_sec, dt);
    } else if (st.jump_buffer_timer > 0.0f) {
        st.jump_buffer_timer = fmaxf(0.0f, st.jump_buffer_timer - dt);
    }

    /* Directional ground/air dash (Deadlock / Custom) */
    if (params->dash_enabled && input->dash_pressed && st.dash_timer <= 0.0f &&
        st.stamina + 1e-4f >= params->dash_stamina_cost) {
        st.stamina = fmaxf(0.0f, st.stamina - params->dash_stamina_cost);
        float ddir_x = has_wish ? wishdir[0] : fwd[0];
        float ddir_y = has_wish ? wishdir[1] : fwd[1];
        float hspd = hypotf(st.vel[0], st.vel[1]);
        float target_spd = fmaxf(hspd, params->dash_impulse);
        st.vel[0] = ddir_x * target_spd;
        st.vel[1] = ddir_y * target_spd;
        if (!on_ground && st.vel[2] < 0.0f) {
            st.vel[2] = 0.0f;
        }
        st.dash_dir[0] = ddir_x;
        st.dash_dir[1] = ddir_y;
        st.dash_timer = params->dash_duration_sec;
        st.dash_elapsed = 0.0f;
        st.dash_active_window = 1;
        st.dash_jumped_this_dash = 0;
        st.sliding = 0;
        st.dashed = 1;
    }

    /* Jump check: grounded/coyote jump with buffer or auto-bhop */
    int can_ground_jump = on_ground || (st.coyote_timer > 0.0f);
    int want_jump = (st.jump_buffer_timer > 0.0f) || (params->auto_bhop && input->jump_held && on_ground);
    int did_jump = 0;

    if (can_ground_jump && want_jump) {
        did_jump = 1;
        st.jumped = 1;
        st.coyote_timer = 0.0f;
        st.jump_buffer_timer = 0.0f;
        on_ground = 0; /* Leaves ground immediately -> skips ground friction for clean bhop */

        const int late = !input->on_ground;
        float launch_vz = params->jump_speed;
        if (input->crouch_held && params->crouch_jump_boost > 0.0f) {
            launch_vz += params->crouch_jump_boost;
        }

        /* Slide-jump momentum burst (Apex / Deadlock): boosts up to cap while preserving higher incoming speed */
        if (st.sliding) {
            float hspd = hypotf(st.vel[0], st.vel[1]);
            if (params->slide_jump_speed > 0.0f) {
                launch_vz = params->slide_jump_speed;
            }
            const int apex_jump = params->slide_refund_duck_sec > 0.0f;
            const int raise = apex_jump && st.slide_long_jump && hspd < params->slide_jump_min_speed &&
                              hspd > 0.85f * params->slide_jump_min_speed;
            /* Tapping crouch and jump together must not farm the entry boost */
            if (hspd > 0.25f && st.slide_boost_given > 0.0f &&
                st.slide_sec < params->slide_boost_lock_sec &&
                st.duck_sec < (apex_jump ? params->slide_refund_duck_sec : params->slide_boost_lock_sec)) {
                float back = fmaxf(0.0f, hspd - st.slide_boost_given) / hspd;
                st.vel[0] *= back;
                st.vel[1] *= back;
                hspd *= back;
            }
            if (hspd > 0.25f && (apex_jump ? raise : hspd < params->slide_jump_min_speed && hspd > 0.85f * params->slide_jump_min_speed)) {
                float lift = params->slide_jump_min_speed / hspd;
                st.vel[0] *= lift;
                st.vel[1] *= lift;
                hspd = params->slide_jump_min_speed;
            }
            if (hspd > 0.25f && params->slide_jump_boost > 0.0f) {
                float boost_cap = (params->slide_max_speed > 0.0f) ? (params->slide_max_speed + params->slide_jump_boost) : QM_MAX_HORIZ_SPEED;
                float next_spd = fmaxf(hspd, fminf(hspd + params->slide_jump_boost, boost_cap));
                if (next_spd > hspd) {
                    st.vel[0] = (st.vel[0] / hspd) * next_spd;
                    st.vel[1] = (st.vel[1] / hspd) * next_spd;
                }
            }
            st.sliding = 0;
            st.slide_jumped = 1;
            st.slide_key_air = params->slide_any_direction && params->slide_game_rules;
        }

        /* Apex: hopping straight after a landing jumps lower and costs speed */
        if (st.has_landed && st.left_by_jump && st.since_land_sec < params->land_jump_full_sec) {
            float t = qm_clampf((st.since_land_sec - params->land_jump_min_sec) /
                                fmaxf(params->land_jump_full_sec - params->land_jump_min_sec, QM_MIN_EPS), 0.0f, 1.0f);
            launch_vz *= sqrtf(params->land_jump_height_frac + (1.0f - params->land_jump_height_frac) * t);
        }
        if (params->hop_speed_loss > 0.0f && st.has_landed && st.since_land_sec < params->hop_loss_sec) {
            float hspd = hypotf(st.vel[0], st.vel[1]);
            float floor_spd = fmaxf(params->sprint_speed, params->max_speed);
            if (hspd > floor_spd) {
                float s = fmaxf(floor_spd, hspd - params->hop_speed_loss) / hspd;
                st.vel[0] *= s;
                st.vel[1] *= s;
            }
        }
        if (params->land_hop_sec > 0.0f && st.has_landed && !late && st.since_land_sec < params->land_hop_sec) {
            const float hspd = hypotf(st.vel[0], st.vel[1]);
            launch_vz *= sqrtf(params->land_hop_height_frac);
            if (hspd > params->land_hop_speed_floor) {
                const float s = fmaxf(params->land_hop_speed_floor, hspd - params->land_hop_speed_loss) / hspd;
                st.vel[0] *= s;
                st.vel[1] *= s;
            }
        }
        if (late && params->coyote_keep_fall) {
            launch_vz += fminf(st.vel[2], 0.0f);
        }
        if (params->jump_wall_push != 0.0f && has_wish) {
            float wall_n[2];
            if (qm_pilot_probe(input, st.pos, 0.0f, wishdir[0], wishdir[1], 0.05f, wall_n, NULL)) {
                st.vel[0] += wall_n[0] * params->jump_wall_push;
                st.vel[1] += wall_n[1] * params->jump_wall_push;
            }
        }
        st.left_by_jump = 1;
        st.slide_carried = 0;
        if (params->wall_run_game_rules) {
            st.wall_weak = 0;
        }

        /* Timed dash-jump momentum burst (Deadlock) */
        if (params->dash_enabled && st.dash_active_window && !st.dash_jumped_this_dash &&
            st.dash_elapsed >= params->dash_jump_window_start_sec &&
            st.dash_elapsed <= params->dash_jump_window_end_sec) {
            float dir_x = st.dash_dir[0];
            float dir_y = st.dash_dir[1];
            float hspd = hypotf(st.vel[0], st.vel[1]);
            if (hspd > 0.25f) {
                dir_x = st.vel[0] / hspd;
                dir_y = st.vel[1] / hspd;
            }
            st.vel[0] += dir_x * params->dash_jump_boost;
            st.vel[1] += dir_y * params->dash_jump_boost;
            launch_vz += params->dash_jump_up_bonus;
            st.dash_timer = 0.0f;
            st.dash_active_window = 0;
            st.dash_jumped_this_dash = 1;
            st.dash_jumped = 1;
        }

        st.vel[2] = launch_vz;
        if (params->tap_strafe_enabled) {
            st.tap_strafe_timer = params->tap_strafe_window_sec;
        }
    } else if ((st.wall_running && st.jump_buffer_timer > 0.0f) ||
               (st.wall_coyote_timer > 0.0f && input->jump_pressed)) {
        /* Three contact ticks at 120 Hz (our timing estimate). End the run first so
         * the normal late jump keeps the shove. No grace or second exit is armed. */
        if (params->crouch_kick && params->wall_run_game_rules && st.wall_running &&
            !input->leave_wall && input->jump_pressed && input->crouch_pressed) {
            float n[2];
            const int edge = !st.wall_run_started && input->wall_probe &&
                             !qm_pilot_wall_support(params, input, &st, n, NULL, NULL);
            if (edge || st.wall_run_sec < 0.025f) {
                qm_pilot_fall_off(params, &st);
                st.crouch_kicked = 1;
                if (edge) st.wall_boost = QM_WALL_BOOST_EDGE;
            }
        }
        qm_pilot_wall_jump(params, &pilot_wish, &st);
        st.jump_buffer_timer = 0.0f;
        if (params->tap_strafe_enabled) {
            st.tap_strafe_timer = params->tap_strafe_window_sec;
        }
    } else if (!on_ground && input->jump_pressed && qm_pilot_try_air_jump(params, &pilot_wish, &st)) {
        st.jump_buffer_timer = 0.0f;
        if (params->tap_strafe_enabled) {
            st.tap_strafe_timer = params->tap_strafe_window_sec;
        }
    } else if (!on_ground && input->jump_pressed) {
        /* Airborne jump press: optional wall-bounce hook */
        if (params->wall_bounce_facing_loss > 0.0f
                ? params->wall_bounce_enabled && qm_try_climb_jump(params, input, wishdir, wish_scale, &st)
                : qm_try_wall_bounce(params, input, wishdir, has_wish, &st)) {
            st.jump_buffer_timer = 0.0f;
        }
    }

    /* Ground vs. Air locomotion */
    if (on_ground) {
        st.slide_key_air = 0; /* a slide that starts here goes on with the same keys */
        if (st.vel[2] < 0.0f) {
            st.vel[2] = 0.0f;
        }

        float hspd = hypotf(st.vel[0], st.vel[1]);

        /* Enter / maintain crouch-slide (Apex / Deadlock / Custom) */
        if (st.has_landed && st.since_land_sec >= params->land_jump_full_sec) {
            st.left_by_jump = 0;
        }
        const int land_slide = landed && params->slide_land_min_speed > 0.0f &&
                               landing_fall_speed >= params->slide_land_fall_speed &&
                               hspd >= (st.slide_cooldown <= 0.0f || params->slide_no_cooldown ? params->slide_land_min_speed : params->slide_exit_speed);
        if (landed || !input->crouch_held) {
            st.slide_spent = 0;
        }
        const int resumed = params->slide_game_rules && st.slide_carried && !landed;
        st.slide_carried = 0;
        /* The game starts a slide on the crouch press, with the stick roughly forward, or on landing crouched */
        const int crouch_press = st.duck_sec <= dt * 1.5f;
        const int any_way = (crouch_press || landed) && qm_any_slide_ready(params, &st, wishdir, has_wish, hspd);
        const int may_start = !params->slide_game_rules || landed || resumed || any_way ||
                              (crouch_press && has_wish && wf >= 0.6f * hypotf(wf, wr));
        const int boost_ready = params->slide_no_cooldown ? !st.slide_spent : st.slide_cooldown <= 0.0f;
        const int full_slide = hspd >= params->slide_min_speed || land_slide || any_way;
        const int walk_slide = params->slide_walk_min_speed > 0.0f && hspd >= params->slide_walk_min_speed;
        const int brake_slide = st.sliding && params->slide_release_speed > 0.0f && hspd > params->slide_release_speed;
        if (params->slide_enabled && (input->crouch_held || brake_slide) && st.dash_timer <= 0.0f) {
            if (resumed && !st.sliding) {
                st.sliding = 1; /* the same slide goes on after a bump or a small drop */
            } else if (!st.sliding && may_start && (full_slide || walk_slide)) {
                qm_begin_slide(params, full_slide, boost_ready, &st);
            }
        } else {
            st.sliding = 0;
        }

        if (st.sliding) {
            /* Low friction + mild steering + downhill slope acceleration */
            st.slide_sec += dt;
            if (params->slide_step_loss > 0.0f) {
                const int flat = slope_n[2] > 0.995f;
                const float up = st.pos[2] - st.slide_last_z, spd = hypotf(st.vel[0], st.vel[1]);
                if (flat && st.slide_last_flat && up > 0.02f && spd > QM_MIN_EPS) {
                    const float s = fmaxf(0.0f, spd - params->slide_step_loss * up) / spd;
                    st.vel[0] *= s;
                    st.vel[1] *= s;
                }
                st.slide_last_z = st.pos[2];
                st.slide_last_flat = flat;
            }
            if (params->slide_decel > 0.0f) {
                float spd = hypotf(st.vel[0], st.vel[1]);
                float pull = has_wish && spd > QM_MIN_EPS
                    ? (st.vel[0] * wishdir[0] + st.vel[1] * wishdir[1]) / spd : 0.0f;
                int braking = !input->crouch_held || pull < (params->slide_game_rules ? -0.01f : -0.5f);
                float keep = params->slide_keep_per_sec > 0.0f ? fminf(params->slide_keep_per_sec, 1.0f) : 1.0f;
                float slowed = qm_pilot_drag_step(spd, -(braking ? params->slide_brake_decel : params->slide_decel),
                                                  -logf(keep), dt);
                float s = spd > QM_MIN_EPS ? fmaxf(0.0f, slowed) / spd : 0.0f;
                st.vel[0] *= s;
                st.vel[1] *= s;
            } else {
                qm_apply_friction(st.vel, params->slide_friction, params->stop_speed * 0.5f, dt);
            }

            if (has_wish && params->slide_steer_accel > 0.0f && params->slide_game_rules) {
                qm_slide_steer(params, wishdir, wish_scale, dt, st.vel);
            } else if (has_wish && params->slide_steer_accel > 0.0f) {
                qm_accelerate(st.vel, wishdir, params->max_speed * 0.5f, params->max_speed, params->slide_steer_accel, dt);
            }

            /* Downhill slope tangent acceleration from surface normal (caps at slide_max_speed
             * without hard-clamping pre-existing over-cap momentum; slide_friction decays excess) */
            float sin_slope = hypotf(slope_n[0], slope_n[1]);
            if (params->slide_game_rules && slope_n[2] > 0.25f &&
                (params->slide_max_speed <= 0.0f || hypotf(st.vel[0], st.vel[1]) < params->slide_max_speed)) {
                st.vel[0] += slope_n[0] * slope_n[2] * params->slide_slope_accel * dt;
                st.vel[1] += slope_n[1] * slope_n[2] * params->slide_slope_accel * dt;
            } else if (slope_n[2] > 0.25f && slope_n[2] < 0.995f && sin_slope > 0.02f && params->slide_slope_accel > 0.0f) {
                float pre_slope_spd = hypotf(st.vel[0], st.vel[1]);
                if (params->slide_max_speed <= 0.0f || pre_slope_spd < params->slide_max_speed) {
                    float down_x = slope_n[0] / sin_slope;
                    float down_y = slope_n[1] / sin_slope;
                    float slope_dv = params->slide_slope_accel * sin_slope * dt;
                    st.vel[0] += down_x * slope_dv;
                    st.vel[1] += down_y * slope_dv;
                    float post_slope_spd = hypotf(st.vel[0], st.vel[1]);
                    if (params->slide_max_speed > 0.0f && post_slope_spd > params->slide_max_speed) {
                        float s = params->slide_max_speed / post_slope_spd;
                        st.vel[0] *= s;
                        st.vel[1] *= s;
                    }
                }
            }

            float cur_spd = hypotf(st.vel[0], st.vel[1]);
            if (cur_spd < params->slide_exit_speed) {
                st.sliding = 0;
            }
        } else {
            if (params->ground_free_decel > 0.0f) {
                const float cap = input->crouch_held && params->crouch_speed > 0.0f ? params->crouch_speed * wish_scale : wishspeed;
                qm_free_decel_move(params, st.vel, wishdir, has_wish, cap,
                                   params->ground_free_decel * (st.dash_timer > 0.0f ? 0.2f : 1.0f), dt);
            } else {
                float eff_friction = (st.dash_timer > 0.0f) ? (params->friction * 0.2f) : params->friction;
                if (params->ground_decel <= 0.0f) {
                    qm_apply_friction(st.vel, eff_friction, params->stop_speed, dt);
                } else {
                    const int crouched = input->crouch_held && params->crouch_speed > 0.0f;
                    const float cap = crouched ? params->crouch_speed * wish_scale * foot_share : wishspeed;
                    const float decel = crouched && params->ground_crouch_decel > 0.0f ? params->ground_crouch_decel : params->ground_decel;
                    qm_step_ground_move(params, st.vel, wishdir, has_wish, cap,
                                        decel * (st.dash_timer > 0.0f ? 0.2f : 1.0f), crouched, dt);
                }
                if (has_wish && params->ground_decel <= 0.0f) {
                    float ground_cap = wishspeed;
                    if (input->crouch_held && !params->slide_enabled) {
                        ground_cap *= 0.6f;
                    } else if (input->crouch_held && params->crouch_speed > 0.0f) {
                        ground_cap = params->crouch_speed * wish_scale;
                    } else if (input->crouch_held && params->slide_enabled) {
                        ground_cap *= 0.55f;
                    }
                    if (params->ground_accel_abs > 0.0f) {
                        qm_accelerate(st.vel, wishdir, ground_cap, 1.0f, params->ground_accel_abs, dt);
                    } else {
                        qm_accelerate(st.vel, wishdir, ground_cap, ground_cap, params->ground_accel, dt);
                    }
            }
            }
        }
    } else if (st.wall_running) {
        st.sliding = 0;
        st.slide_carried = 0;
        const float old_n[2] = { st.wall_normal[0], st.wall_normal[1] };
        qm_pilot_wall_move(params, input, &pilot_wish, dt, &st);
        qm_pilot_free_look_follow(&st, old_n);
    } else {
        /* Airborne physics */
        st.slide_carried = (st.sliding || st.slide_carried) && !did_jump && input->crouch_held;
        st.sliding = 0;

        if (has_wish) {
            const int lurch_now = fresh && !did_jump;
            if (lurch_now && !params->tap_strafe_after_accel) {
                qm_apply_lurch(params, wishdir, &st);
            }
            /* CPMA pure A/D strafe accel vs standard VQ3/Source PM_AirAccelerate.
             * Allow minor-axis bleed up to 22% of the major axis so controller
             * analog sticks still trigger pure-strafe and CPM_AirControl. */
            float abs_wf = fabsf(wf);
            float abs_wr = fabsf(wr);
            int pure_strafe = (abs_wr > 1e-3f && abs_wf <= 0.22f * abs_wr);
            int pure_fwd = (abs_wf > 1e-3f && abs_wr <= 0.22f * abs_wf);
            float eff_accel = params->air_accel;
            float eff_cap = (params->air_wish_cap > 0.0f && params->air_wish_cap < wishspeed)
                ? params->air_wish_cap
                : wishspeed;

            if (pure_strafe && params->cpm_strafe_accel > 0.0f && params->cpm_strafe_wish_cap > 0.0f) {
                eff_accel = params->cpm_strafe_accel;
                eff_cap = fminf(wishspeed, params->cpm_strafe_wish_cap);
            } else if (params->air_stop_accel > 0.0f) {
                float dot = st.vel[0] * wishdir[0] + st.vel[1] * wishdir[1];
                if (dot < 0.0f) {
                    eff_accel = params->air_stop_accel;
                }
            }

            if (params->air_accel_abs > 0.0f) {
                float cap = params->air_wish_cap * wish_scale;
                float before = hypotf(st.vel[0], st.vel[1]);
                const float total = hypotf(before, st.vel[2]);
                if (st.vel[0] * wishdir[0] + st.vel[1] * wishdir[1] < cap) {
                    qm_accelerate(st.vel, wishdir, cap, 1.0f, params->air_accel_abs, dt);
                } else if (params->air_turn_accel > 0.0f) {
                    st.vel[0] += wishdir[0] * params->air_turn_accel * dt;
                    st.vel[1] += wishdir[1] * params->air_turn_accel * dt;
                    float after = hypotf(st.vel[0], st.vel[1]);
                    float limit = fmaxf(before, cap);
                    if (after > limit) {
                        st.vel[0] *= limit / after;
                        st.vel[1] *= limit / after;
                    }
                }
                if (params->air_speed_limit) {
                    const float now = hypotf(hypotf(st.vel[0], st.vel[1]), st.vel[2]), limit = fmaxf(total, cap);
                    if (now > limit) {
                        for (int i = 0; i < 3; ++i) {
                            st.vel[i] *= limit / now;
                        }
                    }
                }
            } else {
                qm_accelerate(st.vel, wishdir, eff_cap, wishspeed, eff_accel, dt);
            }

            /* CPMA air-control turning (pure W/S or pure A/D turning without losing momentum) */
            if (params->air_control > 0.0f && (pure_fwd || pure_strafe)) {
                qm_cpm_air_control(st.vel, wishdir, params->air_control, dt);
            }
            if (lurch_now && params->tap_strafe_after_accel) {
                qm_apply_lurch(params, wishdir, &st);
            }
        }

        /* Gravity (reduced during active air-dash for crisp horizontal dash arc) */
        float eff_gravity = (st.dash_timer > 0.0f) ? (params->gravity * 0.25f) : params->gravity;
        if (half_gravity > 0.0f) {
            /* A jump sets the speed after the first half and takes another; the last half waits for the next tick */
            const float share = eff_gravity / params->gravity;
            if (did_jump || st.air_jumped || st.wall_jumped || !fell_first) {
                /* Off a wall the first half still has the run's reduced gravity */
                const float grip = st.wall_jumped && !fell_first && params->wall_run_gravity_ramp > 0.0f
                    ? fminf(st.wall_run_sec / params->wall_run_gravity_ramp, 1.0f) : 1.0f;
                st.vel[2] -= half_gravity * share * grip;
            }
            st.gravity_owed = half_gravity * share;
        } else {
            st.vel[2] -= eff_gravity * dt;
        }
        if (st.vel[2] < -QM_MAX_FALL_SPEED) {
            st.vel[2] = -QM_MAX_FALL_SPEED;
        }
    }
    if (!on_ground) {
        st.fall_speed = fmaxf(0.0f, -st.vel[2]);
    }

    st.tap_strafe_timer = fmaxf(0, st.tap_strafe_timer - dt);
    qm_pilot_update_lean(params, input, &pilot_wish, dt, &st);

    /* Safety velocity clamp */
    float final_hspd = hypotf(st.vel[0], st.vel[1]);
    if (final_hspd > QM_MAX_HORIZ_SPEED) {
        float s = QM_MAX_HORIZ_SPEED / final_hspd;
        st.vel[0] *= s;
        st.vel[1] *= s;
        final_hspd = QM_MAX_HORIZ_SPEED;
    }

    st.last_vel[0] = st.vel[0];
    st.last_vel[1] = st.vel[1];

    /* Integrate position for standalone/predictive use */
    st.pos[0] += st.vel[0] * dt;
    st.pos[1] += st.vel[1] * dt;
    st.pos[2] += st.vel[2] * dt;

    st.wall_climbing = 0;

    /* Track last wish direction */
    if (has_wish) {
        st.last_wish_dir[0] = wishdir[0];
        st.last_wish_dir[1] = wishdir[1];
        st.has_last_wish = 1;
    } else {
        st.has_last_wish = 0;
    }

    /* Update mode & telemetry */
    st.horiz_speed = final_hspd;
    if (final_hspd > st.peak_speed) {
        st.peak_speed = final_hspd;
    }
    if (st.dash_timer > 0.0f) {
        st.mode = QM_MODE_DASH;
    } else if (st.sliding) {
        st.mode = QM_MODE_SLIDE;
    } else if (st.wall_running) {
        st.mode = QM_MODE_WALLRUN;
    } else if (on_ground) {
        st.mode = QM_MODE_GROUND;
    } else {
        st.mode = QM_MODE_AIR;
    }

    *out_state = st;
}
