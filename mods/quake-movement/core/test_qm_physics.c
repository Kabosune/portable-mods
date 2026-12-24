/*
 * test_qm_physics.c - Standalone pure-C11 unit tests for qm_physics.
 */

#include "qm_physics.h"

#include "qm_traversal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static void test_vq3_strafe_jump_speed_gain(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_QUAKE_VQ3, &params);
    qm_state_init(&st, &params);

    /* Accelerate on ground to near max_speed */
    const float dt = 1.0f / 120.0f;
    for (int i = 0; i < 120; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 1.0f;
        in.on_ground = 1;
        qm_step(&params, &in, &st, &st);
    }
    float ground_spd = qm_horiz_speed(st.vel);
    CHECK(ground_spd > params.max_speed * 0.95f, "VQ3 reaches ground max speed");

    /* Strafe-jump: jump and sweep camera yaw right while holding W+D */
    float yaw = 0.0f;
    for (int i = 0; i < 360; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 1.0f;
        in.wish_right = 1.0f;
        in.jump_held = 1;
        in.jump_pressed = (i == 0);
        in.on_ground = (st.pos[2] <= 0.0f && st.vel[2] <= 0.0f) ? 1 : 0;
        if (in.on_ground) {
            st.pos[2] = 0.0f;
        }
        /* Smooth right turn (negative yaw in CCW-around-+Z convention) */
        yaw -= 0.45f * dt;
        in.cam_yaw_rad = yaw;
        qm_step(&params, &in, &st, &st);
        if (st.pos[2] < 0.0f) {
            st.pos[2] = 0.0f;
        }
    }

    float final_spd = qm_horiz_speed(st.vel);
    CHECK(final_spd > params.max_speed + 2.0f, "VQ3 strafe-jumping gains speed above max_speed");
    CHECK(st.peak_speed >= final_spd, "VQ3 peak_speed tracks max horizontal speed");
}

static void test_cpma_air_control_turning(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_QUAKE_CPMA, &params);
    qm_state_init(&st, &params);

    /* Airborne moving north (+Y) at 12 m/s */
    st.vel[0] = 0.0f;
    st.vel[1] = 12.0f;
    st.vel[2] = 4.0f;
    st.pos[2] = 2.0f;

    const float dt = 1.0f / 120.0f;
    float yaw = 0.0f;
    for (int i = 0; i < 60; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 1.0f; /* Pure W engages CPM_AirControl */
        in.wish_right = 0.0f;
        in.on_ground = 0;
        yaw -= 0.9f * dt; /* Turn clockwise toward +X */
        in.cam_yaw_rad = yaw;
        qm_step(&params, &in, &st, &st);
    }

    float spd = qm_horiz_speed(st.vel);
    CHECK(st.vel[0] > 3.0f, "CPMA air control curves velocity toward +X");
    CHECK(spd > 11.5f, "CPMA air control preserves horizontal momentum");
}

static void test_cpma_analog_bleed_and_diagonal(void) {
    qm_params_t params;
    qm_preset_defaults(QM_PRESET_QUAKE_CPMA, &params);

    qm_params_t no_ac_params = params;
    no_ac_params.air_control = 0.0f;

    const float dt = 1.0f / 120.0f;

    /* 1. CPM_AirControl activates with realistic analog-stick bleed (wf=0.95, wr=0.15) */
    qm_state_t st_bleed, st_bleed_no_ac;
    qm_state_init(&st_bleed, &params);
    qm_state_init(&st_bleed_no_ac, &no_ac_params);
    st_bleed.vel[1] = 12.0f;
    st_bleed.vel[2] = 4.0f;
    st_bleed.pos[2] = 2.0f;
    st_bleed_no_ac = st_bleed;

    float yaw = 0.0f;
    for (int i = 0; i < 60; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 0.95f;
        in.wish_right = 0.15f;
        in.on_ground = 0;
        yaw -= 0.9f * dt;
        in.cam_yaw_rad = yaw;
        qm_step(&params, &in, &st_bleed, &st_bleed);
        qm_step(&no_ac_params, &in, &st_bleed_no_ac, &st_bleed_no_ac);
    }
    CHECK(st_bleed.vel[0] > st_bleed_no_ac.vel[0] + 2.0f,
          "CPMA air control activates with analog-stick cross-axis bleed");
    CHECK(qm_horiz_speed(st_bleed.vel) > 11.5f,
          "CPMA analog-bleed air control preserves horizontal momentum");

    /* 2. CPM_AirControl does NOT falsely activate on a true diagonal (wf=0.7, wr=0.7) */
    qm_state_t st_diag, st_diag_no_ac;
    qm_state_init(&st_diag, &params);
    qm_state_init(&st_diag_no_ac, &no_ac_params);
    st_diag.vel[1] = 12.0f;
    st_diag.vel[2] = 4.0f;
    st_diag.pos[2] = 2.0f;
    st_diag_no_ac = st_diag;

    yaw = 0.0f;
    for (int i = 0; i < 60; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 0.7f;
        in.wish_right = 0.7f;
        in.on_ground = 0;
        yaw -= 0.9f * dt;
        in.cam_yaw_rad = yaw;
        qm_step(&params, &in, &st_diag, &st_diag);
        qm_step(&no_ac_params, &in, &st_diag_no_ac, &st_diag_no_ac);
    }
    CHECK(fabsf(st_diag.vel[0] - st_diag_no_ac.vel[0]) < 1e-5f &&
          fabsf(st_diag.vel[1] - st_diag_no_ac.vel[1]) < 1e-5f,
          "CPMA air control does not activate on true diagonal input");

    /* 3. CPMA pure-strafe accel activates with analog-stick bleed (wr=0.95, wf=0.15)
     *    and does NOT activate on a true diagonal (wr=0.7, wf=0.7) */
    qm_params_t no_cpm_strafe = params;
    no_cpm_strafe.cpm_strafe_accel = 0.0f;

    qm_state_t st_strafe, st_strafe_no_cpm;
    qm_state_init(&st_strafe, &params);
    qm_state_init(&st_strafe_no_cpm, &no_cpm_strafe);
    st_strafe.vel[1] = 4.0f;
    st_strafe.vel[2] = 4.0f;
    st_strafe.pos[2] = 2.0f;
    st_strafe_no_cpm = st_strafe;

    qm_input_t strafe_in;
    memset(&strafe_in, 0, sizeof(strafe_in));
    strafe_in.dt_sec = dt;
    strafe_in.wish_right = 0.95f;
    strafe_in.wish_forward = 0.15f;
    strafe_in.on_ground = 0;
    qm_step(&params, &strafe_in, &st_strafe, &st_strafe);
    qm_step(&no_cpm_strafe, &strafe_in, &st_strafe_no_cpm, &st_strafe_no_cpm);

    CHECK(st_strafe.vel[0] > st_strafe_no_cpm.vel[0] + 0.25f,
          "CPMA pure-strafe accel activates with analog-stick cross-axis bleed");

    qm_state_t st_sdiag, st_sdiag_no_cpm;
    qm_state_init(&st_sdiag, &params);
    qm_state_init(&st_sdiag_no_cpm, &no_cpm_strafe);
    st_sdiag.vel[1] = 0.0f;
    st_sdiag.vel[2] = 4.0f;
    st_sdiag.pos[2] = 2.0f;
    st_sdiag_no_cpm = st_sdiag;

    qm_input_t sdiag_in;
    memset(&sdiag_in, 0, sizeof(sdiag_in));
    sdiag_in.dt_sec = dt;
    sdiag_in.wish_right = 0.7f;
    sdiag_in.wish_forward = 0.7f;
    sdiag_in.on_ground = 0;
    qm_step(&params, &sdiag_in, &st_sdiag, &st_sdiag);
    qm_step(&no_cpm_strafe, &sdiag_in, &st_sdiag_no_cpm, &st_sdiag_no_cpm);

    CHECK(fabsf(st_sdiag.vel[0] - st_sdiag_no_cpm.vel[0]) < 1e-5f &&
          fabsf(st_sdiag.vel[1] - st_sdiag_no_cpm.vel[1]) < 1e-5f,
          "CPMA pure-strafe accel does not activate on true diagonal input");
}

static void test_half_life_low_cap_bhop(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_HALF_LIFE, &params);
    qm_state_init(&st, &params);

    const float dt = 1.0f / 120.0f;
    /* Start with horizontal speed and crouch-jump */
    st.vel[0] = 0.0f;
    st.vel[1] = params.max_speed;

    qm_input_t jump_in;
    memset(&jump_in, 0, sizeof(jump_in));
    jump_in.dt_sec = dt;
    jump_in.wish_right = 1.0f;
    jump_in.jump_held = 1;
    jump_in.crouch_held = 1;
    jump_in.on_ground = 1;
    qm_step(&params, &jump_in, &st, &st);

    CHECK(st.jumped == 1, "Half-Life auto-bhop triggers jump on ground while jump_held");
    CHECK(st.vel[2] > params.jump_speed + 0.1f, "Half-Life crouch-jump adds vertical boost");
    CHECK(qm_horiz_speed(st.vel) >= params.max_speed, "Half-Life skips ground friction on jump takeoff");

    /* Air-strafe with pure D aligned perpendicular to current velocity heading */
    for (int i = 0; i < 240; ++i) {
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_right = 1.0f;
        in.jump_held = 1;
        in.on_ground = (st.pos[2] <= 0.0f && st.vel[2] <= 0.0f) ? 1 : 0;
        if (in.on_ground) {
            st.pos[2] = 0.0f;
        }
        in.cam_yaw_rad = atan2f(-st.vel[0], st.vel[1]);
        qm_step(&params, &in, &st, &st);
        if (st.pos[2] < 0.0f) {
            st.pos[2] = 0.0f;
        }
    }

    CHECK(qm_horiz_speed(st.vel) > params.max_speed + 2.5f, "Half-Life low-cap air-accel gains bhop speed");
}

static void test_apex_slide_slope_and_tap_strafe(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &params);
    qm_state_init(&st, &params);

    const float dt = 1.0f / 120.0f;
    /* Start sprinting along +Y */
    st.vel[0] = 0.0f;
    st.vel[1] = params.max_speed;

    /* 1. Flat crouch-slide boost */
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.wish_forward = 1.0f;
    in.crouch_held = 1;
    in.crouch_pressed = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    float after_boost = qm_horiz_speed(st.vel);
    CHECK(st.slide_started == 1 && st.sliding == 1, "Apex initiates crouch-slide at sprint speed");
    CHECK(after_boost > params.max_speed + 2.5f, "Apex flat slide grants speed boost");

    /* 2. Downhill slope acceleration along +Y (normal tilted toward +Y and +Z) */
    for (int i = 0; i < 60; ++i) {
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.crouch_held = 1;
        in.on_ground = 1;
        in.slope_normal[0] = 0.0f;
        in.slope_normal[1] = 0.45f;
        in.slope_normal[2] = 0.893f;
        qm_step(&params, &in, &st, &st);
    }
    float after_slope = qm_horiz_speed(st.vel);
    CHECK(after_slope > after_boost + 1.0f, "Apex downhill slope accelerates slide");

    /* 3. Slide-jump + tap-strafe 90-degree redirect to +X */
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.crouch_held = 1;
    in.jump_pressed = 1;
    in.jump_held = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    CHECK(st.slide_jumped == 1, "Apex slide-jump triggers slide_jumped event");
    CHECK(st.tap_strafe_timer > 0.0f, "Apex jump opens tap-strafe window");
    float jump_spd = qm_horiz_speed(st.vel);

    int saw_tap_strafe = 0;
    for (int i = 0; i < 20; ++i) {
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_right = 1.0f; /* Lurch sharply toward +X */
        in.on_ground = 0;
        qm_step(&params, &in, &st, &st);
        if (st.tap_strafed) {
            saw_tap_strafe = 1;
        }
    }
    CHECK(saw_tap_strafe == 1, "Apex tap-strafe redirects velocity within post-jump window");
    CHECK(st.vel[0] > 6.0f, "Apex tap-strafe shifts velocity strongly toward +X");
    CHECK(qm_horiz_speed(st.vel) > jump_spd * 0.90f, "Apex tap-strafe preserves horizontal momentum");
}

static void test_deadlock_dash_and_dash_jump(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_DEADLOCK, &params);
    qm_state_init(&st, &params);

    const float dt = 1.0f / 100.0f;
    float initial_stamina = st.stamina;

    /* Trigger forward dash */
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.wish_forward = 1.0f;
    in.dash_pressed = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    CHECK(st.dashed == 1, "Deadlock dash triggers dashed event");
    CHECK(st.mode == QM_MODE_DASH, "Deadlock dash enters QM_MODE_DASH");
    CHECK(st.stamina < initial_stamina - 0.5f, "Deadlock dash consumes stamina");
    CHECK(qm_horiz_speed(st.vel) >= params.dash_impulse - 0.5f, "Deadlock dash reaches dash_impulse");

    /* Advance 0.12s (inside 0.06..0.36s dash-jump window) */
    for (int i = 0; i < 12; ++i) {
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_forward = 1.0f;
        in.on_ground = 1;
        qm_step(&params, &in, &st, &st);
    }
    float pre_dj_spd = qm_horiz_speed(st.vel);

    /* Timed dash-jump */
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.wish_forward = 1.0f;
    in.jump_pressed = 1;
    in.jump_held = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    CHECK(st.dash_jumped == 1, "Deadlock timed jump triggers dash_jumped burst");
    CHECK(qm_horiz_speed(st.vel) > pre_dj_spd + params.dash_jump_boost * 0.8f, "Deadlock dash-jump adds forward burst");
    CHECK(st.vel[2] > params.jump_speed + params.dash_jump_up_bonus * 0.5f, "Deadlock dash-jump adds vertical bonus");
}

static void test_dt_and_nan_safety(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_QUAKE_VQ3, &params);
    qm_state_init(&st, &params);

    st.pos[0] = 1.0f;
    st.pos[1] = 2.0f;
    st.pos[2] = 3.0f;
    st.vel[0] = 4.0f;
    st.vel[1] = 5.0f;
    st.vel[2] = 6.0f;

    /* dt <= 0 preserves state and returns cleanly */
    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 0.0f;
    in.wish_forward = 1.0f;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);
    CHECK(st.vel[0] == 4.0f && st.vel[1] == 5.0f && st.vel[2] == 6.0f, "dt == 0 preserves velocity");

    in.dt_sec = -0.5f;
    qm_step(&params, &in, &st, &st);
    CHECK(st.pos[0] == 1.0f && st.pos[1] == 2.0f && st.pos[2] == 3.0f, "dt < 0 preserves position");

    /* NaN inputs and corrupted state never output NaN */
    float nan_val = NAN;
    st.pos[0] = nan_val;
    st.vel[1] = nan_val;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 0.016f;
    in.wish_forward = nan_val;
    in.wish_right = nan_val;
    in.cam_yaw_rad = nan_val;
    in.slope_normal[0] = nan_val;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    CHECK(isfinite(st.pos[0]) && isfinite(st.pos[1]) && isfinite(st.pos[2]), "NaN state/inputs yield finite pos");
    CHECK(isfinite(st.vel[0]) && isfinite(st.vel[1]) && isfinite(st.vel[2]), "NaN state/inputs yield finite vel");
    CHECK(isfinite(st.horiz_speed), "NaN state/inputs yield finite horiz_speed");

    /* NaN dt is rejected safely */
    in.dt_sec = nan_val;
    qm_step(&params, &in, &st, &st);
    CHECK(isfinite(st.vel[0]) && isfinite(st.vel[1]) && isfinite(st.vel[2]), "NaN dt yields finite vel");
}

static void test_apex_replay(void) {
    const int rates[] = {30, 60, 120, 240};
    for (int k = 0; k < 4; ++k) {
        int hz = rates[k];
        for (int taps = 0; taps <= 1; ++taps) {
            qm_params_t p;
            qm_state_t s;
            qm_input_t in = {0};
            qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &p);
            qm_state_init(&s, &p);
            s.vel[1] = 10;
            in.dt_sec = 1.0f / hz;
            in.jump_pressed = in.on_ground = 1;
            qm_step(&p, &in, &s, &s);
            in.jump_pressed = in.on_ground = 0;
            int events = 0;
            for (int i = 1; i <= hz * 4 / 10; ++i) {
                in.wish_right = (!taps || i % (hz / 10) == 0) ? 1.f : 0.f;
                qm_step(&p, &in, &s, &s);
                events += s.tap_strafed;
            }
            printf("%d Hz %s events=%d xy=(%.4f, %.4f) speed=%.4f\n",
                   hz, taps ? "taps" : "hold", events, s.vel[0], s.vel[1], qm_horiz_speed(s.vel));
            CHECK(fabsf(s.vel[0] - (taps ? 9.3683f : 7.3759f)) < .001f &&
                  fabsf(s.vel[1] - (taps ? 2.1996f : 6.2996f)) < .001f, "rate-independent XY");
            CHECK(events == (taps ? 3 : 1), "fresh presses only, excluding 400ms");
        }
    }
}

static void test_air_edges(void) {
    qm_params_t p;
    qm_state_t s;
    qm_input_t in = {0};
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &p);
    qm_state_init(&s, &p);
    in.dt_sec = .01f;
    in.wish_forward = 1;
    in.cam_yaw_rad = 1.57079633f;
    qm_step(&p, &in, &s, &s);
    CHECK(fabsf(s.vel[0] + p.air_wish_cap) < .001f && fabsf(s.vel[1]) < .001f,
          "camera-relative capped air acceleration");
    s.vel[1] = 10;
    in.jump_pressed = in.on_ground = 1;
    qm_step(&p, &in, &s, &s);
    in.jump_pressed = in.on_ground = 0;
    in.cam_yaw_rad = -1.57079633f;
    qm_step(&p, &in, &s, &s);
    CHECK(!s.tap_strafed, "held through takeoff and camera rotation");
    in.move_press = 1;
    qm_step(&p, &in, &s, &s);
    CHECK(s.tap_strafed, "explicit re-press between samples");
    in.move_press = -1;
    in.wish_right = 1;
    qm_step(&p, &in, &s, &s);
    CHECK(!s.tap_strafed, "analog suppression");
    in.move_press = 0;
    in.wish_right = 0;
    qm_step(&p, &in, &s, &s);
    CHECK(!s.tap_strafed, "release alone");
    in.on_ground = 1;
    qm_step(&p, &in, &s, &s);
    CHECK(s.tap_strafe_timer == 0, "landing resets grace");
    in.on_ground = 0;
    in.wish_right = -1;
    qm_step(&p, &in, &s, &s);
    CHECK(!s.tap_strafed, "walking off edge does not rearm");
}

static void test_traversal(void) {
    qt_params_t p = qt_defaults();
    qt_path_t path = {{0,0,0}, {0,0,1.2f}, {0,1,1.2f}};
    qt_state_t s = {0};
    p.max_rise = 1;
    CHECK(!qt_begin(&s, &p, path), "too tall");
    p.max_rise = 1.2f;
    for (int hz = 60; hz <= 240; hz *= 2) {
        int first = hz * 45 / 100;
        int end = hz * 6 / 10;
        for (int trial = 0; trial < 10; ++trial) {
            CHECK(qt_begin(&s, &p, path), "exact climb limit accepted");
            qt_event_t ev = QT_IDLE;
            for (int i = 0; i < end; ++i) {
                qt_input_t in = {0};
                in.dt = 1.f / hz;
                in.sprint = trial != 5;
                in.jump_pressed = i == first - (trial == 1);
                in.crouch_pressed = i == first + (trial == 2 ? 0 : trial == 3 ? 2 :
                                                  trial == 4 ? -1 : trial == 1 ? 0 : 1);
                if (trial >= 8) {
                    in.jump_pressed = i == end - (trial == 8 ? 2 : 1);
                    in.crouch_pressed = i == end - 1 && trial == 8;
                }
                in.cancel = trial == 6 && i == first;
                in.boost_pressed = trial == 7 && i == first;
                ev = qt_step(&s, &p, in);
                if (i == 0) CHECK(ev == QT_CLIMB && s.pos[2] > 0, "climb");
                if (i == first - 1) CHECK(ev == QT_MANTLE && s.pos[1] > 0, "pull");
                if (!s.active) {
                    CHECK(qt_step(&s, &p, in) == QT_IDLE, "terminal event one-shot");
                    break;
                }
            }
            if (trial == 0 || trial == 8) {
                CHECK(ev == QT_SUPERGLIDE && s.vel[1] == p.glide_speed, "first or last eligible pair");
                qm_params_t air;
                qm_state_t st;
                qm_input_t cmd = {0};
                qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &air);
                qm_state_init(&st, &air);
                memcpy(st.pos, s.pos, sizeof st.pos);
                memcpy(st.vel, s.vel, sizeof st.vel);
                st.tap_strafe_timer = air.tap_strafe_window_sec;
                cmd.dt_sec = 1.f / hz;
                cmd.wish_right = 1;
                qm_step(&air, &cmd, &st, &st);
                CHECK(st.tap_strafed && st.vel[0] > 9 &&
                      fabsf(qm_horiz_speed(st.vel) - 12.61f) < .001f &&
                      fabsf(st.vel[2] - (p.launch_z - air.gravity * cmd.dt_sec)) < .001f,
                      "superglide into air lurch");
            } else if (trial == 6) CHECK(ev == QT_CANCEL, "cancel clears pending");
            else if (trial == 7) CHECK(ev == QT_BOOST && s.vel[1] == p.boost_speed, "boost");
            else CHECK(ev == QT_FINISH && s.pos[1] == 1, "miss falls through to top");
        }
    }
}

static void test_apex_overcap_slide_and_slide_jump(void) {
    qm_params_t params;
    qm_state_t st;
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &params);
    qm_state_init(&st, &params);

    const float dt = 1.0f / 120.0f;

    /* 1. Landing at 24 m/s (above slide_max_speed = 17 m/s) into a crouch-slide
     *    must NOT snap down to 17 m/s on tick 1; instead slide_friction decays smoothly. */
    st.vel[0] = 0.0f;
    st.vel[1] = 24.0f;
    st.vel[2] = 0.0f;

    qm_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.crouch_held = 1;
    in.crouch_pressed = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    float tick1_spd = qm_horiz_speed(st.vel);
    CHECK(st.sliding == 1 && st.slide_started == 1, "Over-cap landing enters slide cleanly");
    CHECK(tick1_spd > 23.5f && tick1_spd < 24.0f,
          "Over-cap slide landing decays smoothly via slide_friction without snapping to slide_max_speed");

    /* Continue sliding for 0.25s on a downhill slope: speed stays above slide_max_speed
     * while decaying smoothly (downhill slope accel must not push further above cap). */
    float prev_spd = tick1_spd;
    for (int i = 0; i < 30; ++i) {
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.crouch_held = 1;
        in.on_ground = 1;
        in.slope_normal[0] = 0.0f;
        in.slope_normal[1] = 0.45f;
        in.slope_normal[2] = 0.893f;
        qm_step(&params, &in, &st, &st);
        float cur_spd = qm_horiz_speed(st.vel);
        CHECK(cur_spd <= prev_spd + 1e-4f, "Downhill slope does not accelerate already over-cap slide");
        prev_spd = cur_spd;
    }
    CHECK(prev_spd > 20.5f, "Over-cap slide preserves high momentum across 0.25s slide");

    /* 2. Slide-jump from over-cap speed preserves incoming speed (no clamp to 18.8 m/s)
     *    and opens the tap-strafe / lurch window. */
    float pre_jump_spd = qm_horiz_speed(st.vel);
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.crouch_held = 1;
    in.jump_pressed = 1;
    in.jump_held = 1;
    in.on_ground = 1;
    qm_step(&params, &in, &st, &st);

    float post_jump_spd = qm_horiz_speed(st.vel);
    CHECK(st.slide_jumped == 1 && st.jumped == 1, "Over-cap slide-jump triggers slide_jumped");
    CHECK(fabsf(post_jump_spd - pre_jump_spd) < 0.05f && post_jump_spd > 20.5f,
          "Over-cap slide-jump preserves incoming speed without clamping down");
    CHECK(st.tap_strafe_timer > 0.35f, "Over-cap slide-jump opens lurch/tap-strafe window");
}

int main(void) {
    test_air_edges();
    test_traversal();
    test_apex_replay();
    test_vq3_strafe_jump_speed_gain();
    test_cpma_air_control_turning();
    test_cpma_analog_bleed_and_diagonal();
    test_half_life_low_cap_bhop();
    test_apex_slide_slope_and_tap_strafe();
    test_apex_overcap_slide_and_slide_jump();
    test_deadlock_dash_and_dash_jump();
    test_dt_and_nan_safety();

    if (g_failures > 0) {
        fprintf(stderr, "qm_physics tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("qm_physics tests: ALL PASSED (11 suites)\n");
    return 0;
}
