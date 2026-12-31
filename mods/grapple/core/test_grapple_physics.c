/*
 * test_grapple_physics.c - Standalone pure-C11 unit & integration tests for grapple_physics.
 */

#include "grapple_physics.h"
#include "qm_physics.h"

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

#define GR_TEST_PI 3.14159265358979323846f

static float vec3_len(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float vec3_dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Mock raycast scene: single vertical wall at y = wall_y, optional occluder plane at y = occluder_y */
typedef struct mock_world {
    int   wall_enabled;
    float wall_y;
    int   floor_enabled;
    float floor_z;
    int   ceil_enabled;
    float ceil_z;
    int   occluder_enabled;
    float occluder_y;
} mock_world_t;

static int mock_raycast(
    const float       origin[3],
    const float       dir[3],
    float             max_dist_m,
    gr_raycast_hit_t* out_hit,
    void*             user_ctx)
{
    const mock_world_t* w = (const mock_world_t*)user_ctx;
    if (!w || !out_hit) {
        return 0;
    }

    float best_t = max_dist_m + 1.0f;
    float best_n[3] = { 0.0f, 0.0f, 1.0f };
    int found = 0;

    if (w->wall_enabled && fabsf(dir[1]) > 1e-6f) {
        float t = (w->wall_y - origin[1]) / dir[1];
        if (t >= 0.0f && t <= max_dist_m && t < best_t) {
            best_t = t;
            best_n[0] = 0.0f;
            best_n[1] = (dir[1] > 0.0f) ? -1.0f : 1.0f;
            best_n[2] = 0.0f;
            found = 1;
        }
    }
    if (w->occluder_enabled && fabsf(dir[1]) > 1e-6f) {
        float t = (w->occluder_y - origin[1]) / dir[1];
        if (t >= 0.0f && t <= max_dist_m && t < best_t) {
            best_t = t;
            best_n[0] = 0.0f;
            best_n[1] = (dir[1] > 0.0f) ? -1.0f : 1.0f;
            best_n[2] = 0.0f;
            found = 1;
        }
    }
    if (w->floor_enabled && fabsf(dir[2]) > 1e-6f) {
        float t = (w->floor_z - origin[2]) / dir[2];
        if (t >= 0.0f && t <= max_dist_m && t < best_t) {
            best_t = t;
            best_n[0] = 0.0f;
            best_n[1] = 0.0f;
            best_n[2] = 1.0f;
            found = 1;
        }
    }
    if (w->ceil_enabled && fabsf(dir[2]) > 1e-6f) {
        float t = (w->ceil_z - origin[2]) / dir[2];
        if (t >= 0.0f && t <= max_dist_m && t < best_t) {
            best_t = t;
            best_n[0] = 0.0f;
            best_n[1] = 0.0f;
            best_n[2] = -1.0f;
            found = 1;
        }
    }

    if (!found) {
        out_hit->hit = 0;
        return 0;
    }

    out_hit->hit = 1;
    out_hit->distance_m = best_t;
    out_hit->point[0] = origin[0] + dir[0] * best_t;
    out_hit->point[1] = origin[1] + dir[1] * best_t;
    out_hit->point[2] = origin[2] + dir[2] * best_t;
    out_hit->normal[0] = best_n[0];
    out_hit->normal[1] = best_n[1];
    out_hit->normal[2] = best_n[2];
    return 1;
}

static void test_presets_names_and_safety(void) {
    gr_params_t auth, play, mom, cust;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &auth);
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &play);
    gr_params_defaults(GR_PRESET_MOMENTUM_02, &mom);
    gr_params_defaults(GR_PRESET_CUSTOM, &cust);

    CHECK(fabsf(auth.max_length_m - 21.6f) < 0.01f, "Apex Authentic reach is 21.6 m");
    CHECK(fabsf(auth.shoot_vel_mps - 50.8f) < 0.01f, "Apex Authentic shoot_vel is 50.8 m/s");
    CHECK(fabsf(auth.pull_delay_sec - 0.20f) < 0.001f, "Apex Authentic pull_delay is 0.20 s");
    CHECK(fabsf(auth.initial_slow_frac_z - 0.40f) < 0.001f, "Apex Authentic vertical slow frac is 0.40");
    CHECK(fabsf(auth.initial_impulse_ground - 8.89f) < 0.01f, "Apex Authentic ground impulse is 8.89 m/s");
    CHECK(fabsf(auth.initial_impulse_air - 1.27f) < 0.01f, "Apex Authentic air impulse is 1.27 m/s");
    CHECK(fabsf(auth.pull_accel - 25.4f) < 0.01f, "Apex Authentic pull_accel is 25.4 m/s^2");
    CHECK(fabsf(auth.pull_decel - 10.8f) < 0.01f, "Apex Authentic pull_decel is 10.8 m/s^2");
    CHECK(fabsf(auth.lift_m - 0.635f) < 0.001f, "Apex Authentic lift is 0.635 m");
    CHECK(fabsf(auth.break_angle_deg - 90.0f) < 0.01f, "Apex Authentic break angle is 90 deg");
    CHECK(fabsf(auth.cooldown_scale - 1.0f) < 0.001f, "Apex Authentic cooldown_scale is 1.0");
    CHECK(auth.grapple_detach_grants_lurch == 0, "Apex Authentic raw detach does not grant lurch");

    CHECK(fabsf(play.cooldown_scale) < 0.001f, "Apex Playground has instant practice cooldown");
    CHECK(play.swing_max_speed > auth.swing_max_speed, "Apex Playground has juicier slingshot max speed");

    CHECK(fabsf(mom.max_length_m - 32.0f) < 0.01f, "Momentum 0.2 reach is 32 m");
    CHECK(mom.instant_attach == 1, "Momentum 0.2 uses instant attach");
    CHECK(mom.hold_to_grapple == 1, "Momentum 0.2 uses hold-to-grapple");
    CHECK(cust.max_length_m > 0.0f, "Custom preset initializes valid params");

    /* Name & key lookups */
    gr_preset_id_t parsed = GR_PRESET_CUSTOM;
    CHECK(gr_preset_from_name("apex_authentic", &parsed) && parsed == GR_PRESET_APEX_AUTHENTIC, "parse apex_authentic");
    CHECK(gr_preset_from_name("playground", &parsed) && parsed == GR_PRESET_APEX_PLAYGROUND, "parse playground");
    CHECK(gr_preset_from_name("momentum_02", &parsed) && parsed == GR_PRESET_MOMENTUM_02, "parse momentum_02");
    CHECK(gr_preset_from_name("custom", &parsed) && parsed == GR_PRESET_CUSTOM, "parse custom");
    CHECK(strcmp(gr_preset_key(GR_PRESET_APEX_AUTHENTIC), "apex_authentic") == 0, "preset key");
    CHECK(strcmp(gr_preset_name(GR_PRESET_MOMENTUM_02), "Momentum 0.2") == 0, "preset name");
    CHECK(strcmp(gr_phase_name(GR_SWINGING), "SWINGING") == 0, "phase name");
    CHECK(strcmp(gr_detach_reason_name(GR_DETACH_ANGLE), "Angle") == 0, "detach reason name");
    CHECK(strcmp(gr_jump_grade_name(GR_JUMP_PERFECT), "PERFECT") == 0, "jump grade name");

    /* NaN / dt <= 0 safety & in_state == out_state aliasing */
    gr_state_t st_alias, st_sep_in, st_sep_out;
    gr_state_init(&st_alias, &auth);
    st_alias.pos[1] = 3.0f;
    st_alias.vel[1] = 5.0f;
    st_alias.cooldown_remaining_sec = 4.2f;
    st_sep_in = st_alias;

    gr_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 0.0f;
    in.pos[1] = 99.0f;
    gr_step(&auth, &in, &st_alias, &st_alias);
    CHECK(fabsf(st_alias.cooldown_remaining_sec - 4.2f) < 1e-5f, "dt == 0 preserves cooldown");
    CHECK(fabsf(st_alias.vel[1] - 5.0f) < 1e-5f, "dt == 0 preserves vel");

    in.dt_sec = -0.1f;
    gr_step(&auth, &in, &st_alias, &st_alias);
    CHECK(fabsf(st_alias.cooldown_remaining_sec - 4.2f) < 1e-5f, "dt < 0 preserves state");

    float nan_v = NAN;
    in.dt_sec = nan_v;
    gr_step(&auth, &in, &st_alias, &st_alias);
    CHECK(isfinite(st_alias.vel[1]) && isfinite(st_alias.cooldown_remaining_sec), "NaN dt preserves finite state");

    in.dt_sec = 1.0f / 120.0f;
    in.pos[0] = nan_v;
    in.vel[2] = nan_v;
    in.cam_yaw_rad = nan_v;
    in.cam_pitch_rad = nan_v;
    in.wish_forward = nan_v;
    in.wish_right = nan_v;
    gr_step(&auth, &in, &st_alias, &st_alias);
    gr_step(&auth, &in, &st_sep_in, &st_sep_out);
    CHECK(isfinite(st_alias.pos[0]) && isfinite(st_alias.vel[2]), "NaN inputs yield finite output");
    CHECK(memcmp(&st_alias, &st_sep_out, sizeof(st_alias)) == 0, "in_state == out_state aliasing matches separate output");
}

static void test_range_preview_and_miss_zero_cooldown(void) {
    gr_params_t p;
    gr_state_t st;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);
    gr_state_init(&st, &p);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;

    gr_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = 1.0f / 120.0f;
    in.raycast = mock_raycast;
    in.raycast_ctx = &world;

    /* 1. Out of range (25 m > 21.6 m) */
    world.wall_y = 25.0f;
    in.grapple_pressed = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.preview_in_range == 0, "25 m wall is out of range");
    CHECK(st.phase == GR_IDLE, "Out-of-range press does not enter shooting");
    CHECK(st.cooldown_remaining_sec == 0.0f, "Out-of-range press incurs zero cooldown");

    /* 2. Fire buffer: move into range within 0.08s without pressing again */
    in.grapple_pressed = 0;
    world.wall_y = 18.0f;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_fired == 1 && st.phase == GR_SHOOTING, "Fire buffer fires cleanly once target enters range");

    /* 3. Mid-flight target disappearance -> miss = zero cooldown */
    world.wall_enabled = 0;
    for (int i = 0; i < 80; ++i) {
        gr_step(&p, &in, &st, &st);
        if (st.phase != GR_SHOOTING) {
            break;
        }
    }
    CHECK(st.phase == GR_RETRACTING || st.phase == GR_IDLE, "Miss transitions to retracting/idle");
    CHECK(st.cooldown_remaining_sec == 0.0f && st.is_post_tracking == 0, "Mid-flight miss incurs zero cooldown");

    /* Finish retract */
    for (int i = 0; i < 40; ++i) {
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.phase == GR_IDLE, "Retract completes back to IDLE");

    /* 4. Too close (< 1.8 m) */
    world.wall_enabled = 1;
    world.wall_y = 1.2f;
    gr_step(&p, &in, &st, &st);
    CHECK(st.preview_in_range == 0, "Target closer than min_range_m is out of range");

    /* 5. Vertical reach bound (> max_length_vert_m) */
    world.wall_enabled = 0;
    world.ceil_enabled = 1;
    world.ceil_z = 26.0f; /* 24.4 m above eye (1.6 m) > 21.6 m */
    in.cam_pitch_rad = 1.50f;
    gr_step(&p, &in, &st, &st);
    CHECK(st.preview_in_range == 0, "Vertical target above max_length_vert_m is out of range");

    world.ceil_z = 20.0f; /* 18.4 m above eye <= 21.6 m */
    gr_step(&p, &in, &st, &st);
    CHECK(st.preview_in_range == 1 && fabsf(st.preview_point[2] - 20.0f) < 0.05f,
          "Vertical target inside max_length_vert_m is in range");
}

static void test_projectile_flight_vs_instant_attach(void) {
    gr_params_t p;
    gr_state_t st;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);
    gr_state_init(&st, &p);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 16.0f;

    const float dt = 1.0f / 120.0f;
    gr_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.on_ground = 1;
    in.raycast = mock_raycast;
    in.raycast_ctx = &world;

    /* Fire projectile toward wall at 16.0 m */
    in.grapple_pressed = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_fired == 1 && st.phase == GR_SHOOTING, "Projectile enters GR_SHOOTING");
    CHECK(gr_is_attached(&st) == 0, "Not attached during flight");

    in.grapple_pressed = 0;
    int ticks = 1;
    while (!gr_is_attached(&st) && ticks < 100) {
        gr_step(&p, &in, &st, &st);
        ++ticks;
    }
    float expected_t = 16.0f / 50.8f; /* 0.31496 s */
    CHECK(gr_is_attached(&st) == 1 && st.phase == GR_ATTACHED_DELAY, "Projectile attaches and enters GR_ATTACHED_DELAY");
    CHECK(fabsf(st.shoot_elapsed_sec - expected_t) < 0.002f, "Projectile flight time matches dist / 50.8 m/s");
    CHECK(fabsf(st.anchor_pos[1] - 16.0f) < 0.01f, "Anchor locked at wall surface");
    CHECK(fabsf(st.pull_target[2] - (st.anchor_pos[2] + p.lift_m)) < 1e-4f, "Pull target includes grapple_lift");

    /* Instant attach mode (Momentum 0.2) */
    gr_params_t mom;
    gr_params_defaults(GR_PRESET_MOMENTUM_02, &mom);
    gr_state_init(&st, &mom);
    in.grapple_pressed = 1;
    in.grapple_held = 1;
    gr_step(&mom, &in, &st, &st);
    CHECK(st.just_attached == 1 && gr_is_attached(&st) == 1, "instant_attach connects on tick 0");
}

static void test_grapple_jump_timing_grades(void) {
    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 16.0f;

    const float dt = 1.0f / 120.0f;

    /* 1. EARLY jump during GR_SHOOTING -> Z damped 0.4x & negative delta_ms */
    {
        gr_state_t st;
        gr_state_init(&st, &p);
        gr_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;

        in.grapple_pressed = 1;
        gr_step(&p, &in, &st, &st);
        in.grapple_pressed = 0;

        /* Advance ~0.26s into 0.315s flight, then jump early */
        for (int i = 0; i < 30; ++i) {
            gr_step(&p, &in, &st, &st);
        }
        in.jump_pressed = 1;
        in.on_ground = 0;
        in.vel[2] = 6.8f; /* Player jumped before hook arrived */
        gr_step(&p, &in, &st, &st);
        in.jump_pressed = 0;

        while (!gr_is_attached(&st)) {
            gr_step(&p, &in, &st, &st);
        }
        CHECK(st.last_jump_grade == GR_JUMP_EARLY, "Pre-attach jump graded GR_JUMP_EARLY");
        CHECK(st.last_jump_delta_ms < -20.0f && st.last_jump_delta_ms > -90.0f,
              "Early jump records negative delta_ms");
        CHECK(st.vel[2] < 4.0f, "Early jump upward Z velocity is damped by initial_slow_frac_z (0.4x)");
    }

    /* 2. PERFECT grapple-jump at +38 ms after attach */
    float perfect_vz = 0.0f;
    {
        gr_state_t st;
        gr_state_init(&st, &p);
        gr_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;

        in.grapple_pressed = 1;
        gr_step(&p, &in, &st, &st);
        in.grapple_pressed = 0;
        while (!gr_is_attached(&st)) {
            gr_step(&p, &in, &st, &st);
        }

        /* Feed state forward for ~38 ms post-attach */
        while (st.attach_age_sec < 0.036f) {
            in.on_ground = 0;
            memcpy(in.pos, st.pos, sizeof(in.pos));
            memcpy(in.vel, st.vel, sizeof(in.vel));
            gr_step(&p, &in, &st, &st);
        }
        in.on_ground = 0;
        in.jump_pressed = 1;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);

        perfect_vz = st.vel[2];
        CHECK(st.grapple_jumped == 1, "Perfect grapple-jump fires pulse");
        CHECK(st.request_lurch_window == 1, "Perfect grapple-jump requests lurch window");
        CHECK(st.last_jump_grade == GR_JUMP_PERFECT, "Jump at +38 ms graded GR_JUMP_PERFECT");
        CHECK(st.last_jump_delta_ms >= 30.0f && st.last_jump_delta_ms <= 55.0f, "Perfect jump delta_ms near +38 ms");
        CHECK(perfect_vz > 7.2f, "Perfect grapple-jump produces high vertical launch");

        /* Second jump press must NOT double-boost */
        in.jump_pressed = 1;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);
        CHECK(st.grapple_jumped == 0, "Only one grapple-jump allowed per attach");
    }

    /* 3. GOOD grapple-jump at +160 ms */
    {
        gr_state_t st;
        gr_state_init(&st, &p);
        gr_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;

        in.grapple_pressed = 1;
        gr_step(&p, &in, &st, &st);
        in.grapple_pressed = 0;
        while (!gr_is_attached(&st)) {
            gr_step(&p, &in, &st, &st);
        }
        while (st.attach_age_sec < 0.158f) {
            in.on_ground = 0;
            memcpy(in.pos, st.pos, sizeof(in.pos));
            memcpy(in.vel, st.vel, sizeof(in.vel));
            gr_step(&p, &in, &st, &st);
        }
        in.jump_pressed = 1;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);
        CHECK(st.grapple_jumped == 1 && st.last_jump_grade == GR_JUMP_GOOD, "Jump at +160 ms graded GR_JUMP_GOOD");
        CHECK(st.vel[2] < perfect_vz, "GOOD grapple-jump gets smaller bonus than PERFECT");
    }

    /* 4. LATE grapple-jump at +260 ms (rejected at assist=0, accepted at assist=0.10s) */
    {
        gr_state_t st;
        gr_state_init(&st, &p);
        gr_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;

        in.grapple_pressed = 1;
        gr_step(&p, &in, &st, &st);
        in.grapple_pressed = 0;
        while (!gr_is_attached(&st)) {
            gr_step(&p, &in, &st, &st);
        }
        while (st.attach_age_sec < 0.258f) {
            in.on_ground = 0;
            memcpy(in.pos, st.pos, sizeof(in.pos));
            memcpy(in.vel, st.vel, sizeof(in.vel));
            gr_step(&p, &in, &st, &st);
        }
        in.jump_pressed = 1;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);
        CHECK(st.grapple_jumped == 0 && st.last_jump_grade == GR_JUMP_LATE, "Jump at +260 ms graded GR_JUMP_LATE");

        /* Retry with practice assist = 0.10 s */
        gr_params_t assisted = p;
        assisted.grapple_jump_assist_sec = 0.10f;
        gr_state_init(&st, &assisted);
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;
        in.grapple_pressed = 1;
        gr_step(&assisted, &in, &st, &st);
        in.grapple_pressed = 0;
        while (!gr_is_attached(&st)) {
            gr_step(&assisted, &in, &st, &st);
        }
        while (st.attach_age_sec < 0.258f) {
            in.on_ground = 0;
            memcpy(in.pos, st.pos, sizeof(in.pos));
            memcpy(in.vel, st.vel, sizeof(in.vel));
            gr_step(&assisted, &in, &st, &st);
        }
        in.jump_pressed = 1;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&assisted, &in, &st, &st);
        CHECK(st.grapple_jumped == 1 && st.last_jump_grade == GR_JUMP_GOOD,
              "Practice assist extends grapple-jump window");
    }
}

static void test_slingshot_directional_steering(void) {
    gr_params_t p;
    gr_state_t st;
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &p);
    gr_state_init(&st, &p);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 19.0f;

    const float dt = 1.0f / 120.0f;
    gr_input_t in;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.on_ground = 1;
    in.vel[1] = 7.5f; /* Sprint approach */
    in.cam_pitch_rad = 0.20f; /* Aim slightly up at anchor */
    in.raycast = mock_raycast;
    in.raycast_ctx = &world;

    in.grapple_pressed = 1;
    gr_step(&p, &in, &st, &st);
    in.grapple_pressed = 0;

    while (!gr_is_attached(&st)) {
        in.pos[1] += in.vel[1] * dt;
        gr_step(&p, &in, &st, &st);
    }

    /* Perfect grapple jump shortly after attach */
    int jumped = 0;
    int saw_swing = 0;
    float peak_hspd = 0.0f;
    for (int i = 0; i < 110 && gr_is_attached(&st); ++i) {
        in.on_ground = 0;
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        in.jump_pressed = (!jumped && st.attach_age_sec >= 0.03f) ? 1 : 0;
        if (in.jump_pressed) {
            jumped = 1;
        }
        /* Smoothly look 65 deg right of anchor while holding right strafe (D) */
        float to_ax = st.anchor_pos[0] - st.pos[0];
        float to_ay = st.anchor_pos[1] - st.pos[1];
        float anchor_yaw = atan2f(-to_ax, to_ay);
        float look_offset = (65.0f * GR_TEST_PI / 180.0f);
        in.cam_yaw_rad = anchor_yaw - look_offset;
        in.cam_pitch_rad = 0.05f;
        in.wish_right = 1.0f;
        in.wish_forward = 0.0f;
        gr_step(&p, &in, &st, &st);

        if (st.phase == GR_SWINGING && st.slingshot_active) {
            saw_swing = 1;
        }
        float hspd = hypotf(st.vel[0], st.vel[1]);
        if (hspd > peak_hspd) {
            peak_hspd = hspd;
        }
    }

    CHECK(saw_swing == 1, "65-deg look-away + strafe engages GR_SWINGING slingshot mode");
    CHECK(peak_hspd > 19.0f, "Slingshot directional steering builds >19 m/s tangential speed");
    CHECK(st.pos[0] > 2.5f, "Slingshot arcs laterally around anchor");

    /* Verify steering does NOT clamp pre-existing higher speed above swing_max_speed */
    gr_state_t hi_st;
    gr_state_init(&hi_st, &p);
    p.instant_attach = 1;
    p.pull_delay_sec = 0.0f;
    memset(&in, 0, sizeof(in));
    in.dt_sec = dt;
    in.pos[0] = 0.0f; in.pos[1] = 0.0f; in.pos[2] = 2.0f;
    in.vel[0] = 32.0f; /* Already above swing_max_speed (28 m/s) */
    in.raycast = mock_raycast;
    in.raycast_ctx = &world;
    in.grapple_pressed = 1;
    gr_step(&p, &in, &hi_st, &hi_st);

    in.grapple_pressed = 0;
    memcpy(in.pos, hi_st.pos, sizeof(in.pos));
    memcpy(in.vel, hi_st.vel, sizeof(in.vel));
    in.cam_yaw_rad = -1.1f;
    in.wish_right = 1.0f;
    gr_step(&p, &in, &hi_st, &hi_st);
    CHECK(vec3_len(hi_st.vel) > 30.5f, "Tangent steering never clamps pre-existing speed above swing_max_speed");
}

static void attach_instant_helper(
    const gr_params_t* p,
    mock_world_t*      world,
    gr_state_t*        st,
    gr_input_t*        in)
{
    gr_state_init(st, p);
    memset(in, 0, sizeof(*in));
    in->dt_sec = 1.0f / 120.0f;
    in->raycast = mock_raycast;
    in->raycast_ctx = world;
    in->grapple_pressed = 1;
    in->grapple_held = 1;
    gr_step(p, in, st, st);
    in->grapple_pressed = 0;
}

static void test_all_detach_reasons(void) {
    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);
    p.instant_attach = 1;

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 15.0f;

    gr_state_t st;
    gr_input_t in;

    /* 1. CROUCH detach + velocity preservation + mantle timer + lurch flag */
    attach_instant_helper(&p, &world, &st, &in);
    memcpy(in.pos, st.pos, sizeof(in.pos));
    in.vel[0] = 10.0f; in.vel[1] = 20.0f; in.vel[2] = 5.0f;
    in.crouch_pressed = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_CROUCH, "Crouch detaches immediately");
    CHECK(fabsf(st.vel[0] - 10.0f) < 1e-4f && fabsf(st.vel[1] - 20.0f) < 1e-4f && fabsf(st.vel[2] - 5.0f) < 1e-4f,
          "Detach preserves 100% velocity by default");
    CHECK(fabsf(st.post_detach_mantle_timer - 0.25f) < 1e-4f, "Detach sets auto_mantle timer to 0.25 s");
    CHECK(st.request_lurch_window == 0, "Authentic raw detach does not request lurch window");

    gr_params_t p_lurch = p;
    p_lurch.grapple_detach_grants_lurch = 1;
    attach_instant_helper(&p_lurch, &world, &st, &in);
    in.crouch_pressed = 1;
    gr_step(&p_lurch, &in, &st, &st);
    CHECK(st.request_lurch_window == 1, "Optional grapple_detach_grants_lurch requests lurch on detach");

    /* 2. REPRESS detach (Toggle debounce + Hold release) */
    attach_instant_helper(&p, &world, &st, &in);
    in.grapple_pressed = 1;
    gr_step(&p, &in, &st, &st); /* age < 0.18s -> debounced */
    CHECK(gr_is_attached(&st) == 1, "Toggle repress ignored before detach_debounce_sec");
    in.grapple_pressed = 0;
    for (int i = 0; i < 25; ++i) {
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);
    }
    in.grapple_pressed = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_REPRESS, "Toggle repress detaches after debounce");

    gr_params_t p_hold = p;
    p_hold.hold_to_grapple = 1;
    attach_instant_helper(&p_hold, &world, &st, &in);
    in.grapple_held = 0;
    gr_step(&p_hold, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_REPRESS, "Hold release detaches immediately");

    /* 3. ANGLE detach (grace for 95 deg, immediate for 110 deg) */
    attach_instant_helper(&p, &world, &st, &in);
    in.cam_yaw_rad = -95.0f * GR_TEST_PI / 180.0f;
    gr_step(&p, &in, &st, &st); /* age < 0.12s -> grace protects 95 deg */
    CHECK(gr_is_attached(&st) == 1, "Angle break grace protects 95 deg during first 0.12 s");
    for (int i = 0; i < 20 && gr_is_attached(&st); ++i) {
        memcpy(in.pos, st.pos, sizeof(in.pos));
        memcpy(in.vel, st.vel, sizeof(in.vel));
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.last_detach_reason == GR_DETACH_ANGLE, "Angle > 90 deg detaches after grace");

    attach_instant_helper(&p, &world, &st, &in);
    in.cam_yaw_rad = -112.0f * GR_TEST_PI / 180.0f;
    gr_step(&p, &in, &st, &st); /* > 105 deg -> immediate */
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_ANGLE, "Angle > 105 deg breaks immediately");

    /* 4. ARRIVAL detach (move in steps below 8 m teleport guard until <= 1.8 m from anchor) */
    attach_instant_helper(&p, &world, &st, &in);
    for (int step = 1; step <= 3 && gr_is_attached(&st); ++step) {
        in.pos[1] = 4.5f * (float)step; /* 4.5, 9.0, 13.5 m (1.5 m from wall at y=15) */
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_ARRIVAL, "Arrival <= 1.8 m detaches");

    /* 5. STRETCH detach */
    attach_instant_helper(&p, &world, &st, &in);
    /* Move back gradually (below 8m/tick teleport guard) past 21.6 + 6.5 = 28.1 m */
    for (int step = 1; step <= 4 && gr_is_attached(&st); ++step) {
        in.pos[1] = -4.0f * (float)step;
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.last_detach_reason == GR_DETACH_STRETCH, "Stretch > 28.1 m detaches");

    /* 6. LOW_SPEED stall detach */
    attach_instant_helper(&p, &world, &st, &in);
    for (int i = 0; i < 160 && gr_is_attached(&st); ++i) {
        /* Pin player stationary (simulating stuck on geometry) */
        in.pos[0] = 0.0f; in.pos[1] = 0.0f; in.pos[2] = 0.0f;
        in.vel[0] = 0.0f; in.vel[1] = 0.0f; in.vel[2] = 0.0f;
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.last_detach_reason == GR_DETACH_LOW_SPEED, "Sustained <1.5 m/s stall detaches");

    /* 7. LOS occlusion detach (survives brief <0.25s wrap, detaches at >=0.25s) */
    attach_instant_helper(&p, &world, &st, &in);
    world.occluder_enabled = 1;
    world.occluder_y = 7.0f; /* Blocks chest-to-anchor ray 8 m short of anchor */
    for (int i = 0; i < 15; ++i) { /* 0.125 s < 0.25 s grace */
        gr_step(&p, &in, &st, &st);
    }
    CHECK(gr_is_attached(&st) == 1, "Brief LOS occlusion <0.25 s survives corner-wrap grace");
    for (int i = 0; i < 30 && gr_is_attached(&st); ++i) {
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.last_detach_reason == GR_DETACH_LOS, "Sustained LOS occlusion >=0.25 s detaches");
    world.occluder_enabled = 0;

    /* 8. TIMEOUT detach */
    gr_params_t p_to = p;
    p_to.low_speed_thresh_mps = 0.0f;
    attach_instant_helper(&p_to, &world, &st, &in);
    for (int i = 0; i < 650 && gr_is_attached(&st); ++i) {
        in.pos[0] = 0.0f; in.pos[1] = 0.0f; in.pos[2] = 0.0f;
        in.vel[0] = 0.0f; in.vel[1] = 5.0f; in.vel[2] = 0.0f;
        gr_step(&p_to, &in, &st, &st);
    }
    CHECK(st.last_detach_reason == GR_DETACH_TIMEOUT, "Exceeding max_duration_sec (5.0 s) triggers timeout detach");

    /* 9. SAFETY detach (teleport >8 m, frame hitch dt >0.15 s, host safety_abort) */
    attach_instant_helper(&p, &world, &st, &in);
    in.pos[1] = -12.0f; /* 12 m single-tick jump */
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_SAFETY, "Teleport >8 m triggers safety detach");

    attach_instant_helper(&p, &world, &st, &in);
    in.dt_sec = 0.25f; /* Frame hitch > 0.15 s */
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_SAFETY, "dt >0.15 s hitch triggers safety detach");

    attach_instant_helper(&p, &world, &st, &in);
    in.safety_abort = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1 && st.last_detach_reason == GR_DETACH_SAFETY, "Host safety_abort triggers safety detach");
}

static void test_cooldown_grace_and_post_tracking(void) {
    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);
    p.instant_attach = 1;

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 20.0f;

    const float dt = 1.0f / 120.0f;
    gr_state_t st;
    gr_input_t in;

    /* 1. Grace period refund (<= 0.25 s and < 2.0 m travel) */
    attach_instant_helper(&p, &world, &st, &in);
    for (int i = 0; i < 10; ++i) {
        in.pos[1] = 0.1f * (float)i; /* 0.9 m total */
        in.vel[1] = 5.0f;
        gr_step(&p, &in, &st, &st);
    }
    in.crouch_pressed = 1;
    gr_step(&p, &in, &st, &st);
    CHECK(st.just_detached == 1, "Cancelled within grace window");
    CHECK(st.cooldown_remaining_sec == 0.0f && st.apex_cd_equiv_sec == 0.0f,
          "Early cancel within 0.25 s and <2 m travel refunds cooldown to 0 s");

    /* 2. High-speed detach (> 12.7 m/s) enters post-detach tracking up to 5.0 s */
    attach_instant_helper(&p, &world, &st, &in);
    float pos_y = 0.0f;
    /* Move 10 m over 0.4 s while attached */
    for (int i = 0; i < 48; ++i) {
        pos_y += 25.0f * dt;
        in.pos[1] = pos_y;
        in.vel[1] = 25.0f;
        gr_step(&p, &in, &st, &st);
    }
    in.crouch_pressed = 1;
    in.vel[1] = 25.0f; /* > 12.7 m/s */
    gr_step(&p, &in, &st, &st);
    in.crouch_pressed = 0;

    float travel_at_detach = st.travel_2d_m;
    float cd_at_detach = st.apex_cd_equiv_sec;
    CHECK(st.is_post_tracking == 1, "Detach > 12.7 m/s enters post-detach cooldown tracking");
    CHECK(st.cooldown_remaining_sec == 0.0f, "Cooldown stays paused at 0 while post-tracking");

    /* Continue flying at 25 m/s for 2.0 s post-detach (+50 m travel) */
    for (int i = 0; i < 240; ++i) {
        pos_y += 25.0f * dt;
        in.pos[1] = pos_y;
        in.vel[1] = 25.0f;
        gr_step(&p, &in, &st, &st);
    }
    CHECK(st.is_post_tracking == 1, "Still post-tracking while >12.7 m/s and <5.0 s");
    CHECK(st.travel_2d_m > travel_at_detach + 45.0f, "Post-detach tracking accumulates 2D travel");
    CHECK(st.apex_cd_equiv_sec > cd_at_detach + 8.0f, "R5 distance-scaled cooldown grows with post-detach travel");

    /* Slow down below 12.7 m/s -> tracking settles and cooldown begins counting down */
    in.vel[1] = 5.0f;
    gr_step(&p, &in, &st, &st);
    CHECK(st.is_post_tracking == 0, "Post-tracking stops once speed <= 12.7 m/s");
    CHECK(st.cooldown_remaining_sec > 15.0f && st.cooldown_remaining_sec <= 30.0f,
          "Settled R5 cooldown matches distance-scaled 10..30 s range");

    /* 3. Playground preset (cooldown_scale = 0.0f): apex_cd_equiv still tracked, can refire immediately */
    gr_params_t play;
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &play);
    play.instant_attach = 1;
    attach_instant_helper(&play, &world, &st, &in);
    pos_y = 0.0f;
    for (int i = 0; i < 48; ++i) {
        pos_y += 20.0f * dt;
        in.pos[1] = pos_y;
        in.vel[1] = 20.0f;
        gr_step(&play, &in, &st, &st);
    }
    in.crouch_pressed = 1;
    in.vel[1] = 20.0f;
    gr_step(&play, &in, &st, &st);
    CHECK(st.apex_cd_equiv_sec >= 10.0f, "Playground still computes apex_cd_equiv_sec for HUD");
    CHECK(st.cooldown_remaining_sec == 0.0f, "Playground keeps live cooldown_remaining_sec at 0");

    /* Immediately fire again even while is_post_tracking == 1 */
    in.crouch_pressed = 0;
    in.pos[1] = 0.0f;
    in.grapple_pressed = 1;
    gr_step(&play, &in, &st, &st);
    CHECK(st.just_attached == 1 && gr_is_attached(&st) == 1,
          "Playground allows instant refire during post-tracking");
}

static void test_tick_rate_independence_30_60_120_144_240(void) {
    const int rates[5] = { 30, 60, 120, 144, 240 };
    float flight_times[5];
    float final_speeds[5];
    float final_vels[5][3];

    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_AUTHENTIC, &p);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 16.0f;

    for (int r = 0; r < 5; ++r) {
        int hz = rates[r];
        float dt = 1.0f / (float)hz;

        gr_state_t st;
        gr_state_init(&st, &p);

        gr_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.on_ground = 1;
        in.cam_pitch_rad = 0.15f;
        in.raycast = mock_raycast;
        in.raycast_ctx = &world;

        /* Fire at t = 0 */
        in.grapple_pressed = 1;
        gr_step(&p, &in, &st, &st);
        in.grapple_pressed = 0;

        /* Wait for projectile to hit wall at 16.0 m */
        while (!gr_is_attached(&st)) {
            gr_step(&p, &in, &st, &st);
        }
        flight_times[r] = st.shoot_elapsed_sec;

        /* Run exactly 0.65 s of post-attach slingshot arc, jumping at attach_age >= 0.05 s */
        int jumped = 0;
        while (st.attach_age_sec < 0.65f && gr_is_attached(&st)) {
            in.on_ground = 0;
            memcpy(in.pos, st.pos, sizeof(in.pos));
            memcpy(in.vel, st.vel, sizeof(in.vel));
            in.jump_pressed = (!jumped && st.attach_age_sec >= 0.05f) ? 1 : 0;
            if (in.jump_pressed) {
                jumped = 1;
            }
            /* Look 55 deg right + strafe right once grapple-jumped */
            if (jumped) {
                float to_ax = st.anchor_pos[0] - st.pos[0];
                float to_ay = st.anchor_pos[1] - st.pos[1];
                float anchor_yaw = atan2f(-to_ax, to_ay);
                in.cam_yaw_rad = anchor_yaw - (55.0f * GR_TEST_PI / 180.0f);
                in.cam_pitch_rad = 0.05f;
                in.wish_right = 1.0f;
            }
            gr_step(&p, &in, &st, &st);
        }

        CHECK(st.last_jump_grade == GR_JUMP_PERFECT, "Tick-rate test triggers GR_JUMP_PERFECT at all rates");
        final_speeds[r] = vec3_len(st.vel);
        final_vels[r][0] = st.vel[0];
        final_vels[r][1] = st.vel[1];
        final_vels[r][2] = st.vel[2];

        printf("  %3d Hz: flight=%.4fs vel=(%.2f, %.2f, %.2f) spd=%.2f m/s\n",
               hz, flight_times[r], st.vel[0], st.vel[1], st.vel[2], final_speeds[r]);
    }

    /* Compare all rates against 120 Hz reference (index 2) */
    float ref_flight = flight_times[2];
    float ref_spd = final_speeds[2];
    float ref_dir[3] = {
        final_vels[2][0] / ref_spd,
        final_vels[2][1] / ref_spd,
        final_vels[2][2] / ref_spd
    };

    for (int r = 0; r < 5; ++r) {
        CHECK(fabsf(flight_times[r] - ref_flight) < 0.002f,
              "Projectile attach time agrees within 2 ms across 30/60/120/144/240 Hz");
        CHECK(fabsf(final_speeds[r] - ref_spd) < 0.75f,
              "Slingshot launch speed agrees within 0.75 m/s across 30/60/120/144/240 Hz");
        float d[3] = {
            final_vels[r][0] / final_speeds[r],
            final_vels[r][1] / final_speeds[r],
            final_vels[r][2] / final_speeds[r]
        };
        CHECK(vec3_dot(d, ref_dir) > 0.990f,
              "Slingshot launch direction agrees closely across 30/60/120/144/240 Hz");
    }
}

static void test_grapple_slingshot_to_qm_slide_jump_tap_strafe_chain(void) {
    gr_params_t gp;
    gr_state_t gs;
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &gp);
    gr_state_init(&gs, &gp);

    qm_params_t qp;
    qm_state_t qs;
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &qp);
    qm_state_init(&qs, &qp);

    mock_world_t world;
    memset(&world, 0, sizeof(world));
    world.wall_enabled = 1;
    world.wall_y = 19.0f;

    const float dt = 1.0f / 120.0f;
    qs.vel[1] = qp.max_speed; /* Sprint into grapple */

    gr_input_t gi;
    memset(&gi, 0, sizeof(gi));
    gi.dt_sec = dt;
    gi.on_ground = 1;
    gi.cam_pitch_rad = 0.22f;
    gi.qm_gravity = qp.gravity;
    gi.qm_jump_speed = qp.jump_speed;
    gi.raycast = mock_raycast;
    gi.raycast_ctx = &world;

    /* 1. Fire & attach */
    memcpy(gi.pos, qs.pos, sizeof(gi.pos));
    memcpy(gi.vel, qs.vel, sizeof(gi.vel));
    gi.grapple_pressed = 1;
    gr_step(&gp, &gi, &gs, &gs);
    gi.grapple_pressed = 0;

    while (!gr_is_attached(&gs)) {
        qs.pos[1] += qs.vel[1] * dt;
        memcpy(gi.pos, qs.pos, sizeof(gi.pos));
        memcpy(gi.vel, qs.vel, sizeof(gi.vel));
        gr_step(&gp, &gi, &gs, &gs);
    }

    /* 2. Grapple-jump + slingshot until horizontal speed > 20.5 m/s */
    int jumped = 0;
    for (int i = 0; i < 140 && gr_is_attached(&gs); ++i) {
        gi.on_ground = 0;
        memcpy(gi.pos, gs.pos, sizeof(gi.pos));
        memcpy(gi.vel, gs.vel, sizeof(gi.vel));
        gi.jump_pressed = (!jumped && gs.attach_age_sec >= 0.03f) ? 1 : 0;
        if (gi.jump_pressed) {
            jumped = 1;
        }
        float to_ax = gs.anchor_pos[0] - gs.pos[0];
        float to_ay = gs.anchor_pos[1] - gs.pos[1];
        float anchor_yaw = atan2f(-to_ax, to_ay);
        gi.cam_yaw_rad = anchor_yaw - (65.0f * GR_TEST_PI / 180.0f);
        gi.cam_pitch_rad = 0.05f;
        gi.wish_right = 1.0f;
        gr_step(&gp, &gi, &gs, &gs);

        if (hypotf(gs.vel[0], gs.vel[1]) > 20.5f && gs.attach_age_sec > 0.45f) {
            /* Clean crouch-detach at peak slingshot tangent */
            memcpy(gi.pos, gs.pos, sizeof(gi.pos));
            memcpy(gi.vel, gs.vel, sizeof(gi.vel));
            gi.jump_pressed = 0;
            gi.crouch_pressed = 1;
            gr_step(&gp, &gi, &gs, &gs);
            break;
        }
    }

    float detach_hspd = hypotf(gs.vel[0], gs.vel[1]);
    CHECK(gs.last_detach_reason == GR_DETACH_CROUCH, "Chain detaches cleanly via crouch");
    CHECK(detach_hspd > 20.0f, "Chain reaches >20 m/s horizontal slingshot speed");

    /* 3. Hand off to qm_step: land into crouch-slide (verify zero speed cliff to 17 m/s!) */
    memcpy(qs.pos, gs.pos, sizeof(qs.pos));
    memcpy(qs.vel, gs.vel, sizeof(qs.vel));
    qs.pos[2] = 0.0f;
    qs.vel[2] = 0.0f;

    float travel_yaw = atan2f(-qs.vel[0], qs.vel[1]);
    qm_input_t qi;
    memset(&qi, 0, sizeof(qi));
    qi.dt_sec = dt;
    qi.cam_yaw_rad = travel_yaw;
    qi.crouch_held = 1;
    qi.crouch_pressed = 1;
    qi.on_ground = 1;
    qm_step(&qp, &qi, &qs, &qs);

    float slide_tick1_hspd = qm_horiz_speed(qs.vel);
    CHECK(qs.sliding == 1 && qs.slide_started == 1, "Grapple landing initiates Apex crouch-slide");
    CHECK(slide_tick1_hspd > detach_hspd - 0.25f && slide_tick1_hspd > 19.8f,
          "Grapple-to-slide landing preserves >20 m/s momentum with zero snap to 17 m/s");

    /* 4. Slide-jump out of high-speed slide */
    memset(&qi, 0, sizeof(qi));
    qi.dt_sec = dt;
    qi.cam_yaw_rad = travel_yaw;
    qi.crouch_held = 1;
    qi.jump_pressed = 1;
    qi.jump_held = 1;
    qi.on_ground = 1;
    qm_step(&qp, &qi, &qs, &qs);

    float slide_jump_hspd = qm_horiz_speed(qs.vel);
    float pre_ts_dir[2] = { qs.vel[0] / slide_jump_hspd, qs.vel[1] / slide_jump_hspd };
    CHECK(qs.slide_jumped == 1, "High-speed slide-jump fires");
    CHECK(slide_jump_hspd > 19.5f, "Slide-jump preserves over-cap grapple momentum");
    CHECK(qs.tap_strafe_timer > 0.30f, "Slide-jump opens tap-strafe lurch window");

    /* 5. Tap-strafe 90-degree turn via 4 fresh perpendicular lurch pulses */
    int ts_events = 0;
    for (int i = 0; i < 16; ++i) {
        memset(&qi, 0, sizeof(qi));
        qi.dt_sec = dt;
        qi.cam_yaw_rad = travel_yaw;
        qi.on_ground = 0;
        if (i % 4 == 0) {
            qi.wish_right = 1.0f;
            qi.move_press = 1;
        } else {
            qi.wish_right = 0.0f;
            qi.move_press = -1;
        }
        qm_step(&qp, &qi, &qs, &qs);
        ts_events += qs.tap_strafed;
    }

    float final_hspd = qm_horiz_speed(qs.vel);
    float final_dir[2] = { qs.vel[0] / final_hspd, qs.vel[1] / final_hspd };
    float turn_cos = pre_ts_dir[0] * final_dir[0] + pre_ts_dir[1] * final_dir[1];
    float turn_deg = acosf(fmaxf(-1.0f, fminf(1.0f, turn_cos))) * (180.0f / GR_TEST_PI);

    CHECK(ts_events >= 3, "Tap-strafe executes multiple lurch redirects after grapple->slide-jump");
    CHECK(turn_deg > 75.0f, "Tap-strafe achieves near-90 deg turn out of grapple chain");
    CHECK(final_hspd > slide_jump_hspd * 0.85f && final_hspd > 17.0f,
          "Full grapple->slide->slide-jump->tap-strafe chain maintains >17 m/s speed");
}

/* ---- Titanfall 2 reel ---------------------------------------------------- */

#define HU 0.0254f

typedef struct reel_player {
    gr_params_t p;
    gr_state_t  st;
    gr_input_t  in;
    float       t;
} reel_player_t;

static void reel_setup(reel_player_t* r, mock_world_t* world, float hz) {
    memset(r, 0, sizeof(*r));
    gr_params_defaults(GR_PRESET_TITANFALL2, &r->p);
    gr_state_init(&r->st, &r->p);
    r->in.dt_sec = 1.0f / hz;
    r->in.eye_height_m = 1.524f;
    r->in.raycast = mock_raycast;
    r->in.raycast_ctx = world;
}

/* Grapple, then the host's part: scaled gravity and position (no air control) */
static void reel_tick(reel_player_t* r) {
    const float g = 600.0f * HU, dt = r->in.dt_sec;
    gr_step(&r->p, &r->in, &r->st, &r->st);
    memcpy(r->in.vel, r->st.vel, sizeof(r->in.vel));
    if (r->st.release_ground) {
        r->in.on_ground = 0;
    }
    if (!r->in.on_ground) {
        const float gz = g * (gr_is_reeling(&r->p, &r->st) ? r->st.gravity_frac : 1.0f);
        r->in.pos[2] += r->in.vel[2] * dt - 0.5f * gz * dt * dt;
        r->in.vel[2] -= gz * dt;
    }
    r->in.pos[0] += r->in.vel[0] * dt;
    r->in.pos[1] += r->in.vel[1] * dt;
    r->in.grapple_pressed = 0;
    r->in.crouch_pressed = 0;
    r->t += dt;
}

static int reel_fire_and_pull(reel_player_t* r) {
    r->in.grapple_pressed = 1;
    for (int i = 0; i < 400; ++i) {
        reel_tick(r);
        if (gr_is_reeling(&r->p, &r->st)) {
            return 1;
        }
    }
    return 0;
}

static void test_reel_titanfall2(void) {
    const float rates[4] = { 30.0f, 60.0f, 120.0f, 240.0f };
    float ref_speed[2] = { 0.0f, 0.0f }, ref_pos = 0.0f, ref_side = 0.0f;
    gr_preset_id_t id = GR_PRESET_CUSTOM;
    CHECK(gr_preset_from_name("titanfall2", &id) && id == GR_PRESET_TITANFALL2, "Titanfall 2 preset has a name");

    for (int k = 3; k >= 0; --k) {
        const float hz = rates[k];
        mock_world_t world;
        memset(&world, 0, sizeof(world));
        world.wall_enabled = 1;
        world.wall_y = 24.0f;
        reel_player_t r;

        /* Straight pull from a stand: timing, build-up, arrival with a hop */
        reel_setup(&r, &world, hz);
        r.in.on_ground = 1;
        r.in.cam_pitch_rad = 0.35f;
        CHECK(gr_max_charges(&r.p) == 2 && gr_charges(&r.p, &r.st) == 2, "Reel starts with two uses");
        r.in.grapple_pressed = 1;
        while (!gr_is_attached(&r.st) && r.t < 2.0f) {
            reel_tick(&r);
        }
        const float hit_at = r.st.shoot_elapsed_sec;
        CHECK(fabsf(hit_at - 24.0f / cosf(0.35f) / (3000.0f * HU)) < 0.01f, "Hook flies at 3000 units/s");
        CHECK(r.in.on_ground && vec3_len(r.in.vel) == 0.0f && gr_charges(&r.p, &r.st) == 2,
              "Nothing happens to the player until the pull starts");
        while (!gr_is_reeling(&r.p, &r.st) && r.t < 2.0f) {
            reel_tick(&r);
        }
        CHECK(fabsf(r.t - hit_at - 0.2f) < 1.6f / hz, "Pull starts 0.2 s after the hit");
        CHECK(!r.in.on_ground && gr_charges(&r.p, &r.st) == 1, "Pull lifts off the floor and uses one charge");
        while (r.st.pull_elapsed_sec < 0.75f && gr_is_reeling(&r.p, &r.st)) {
            reel_tick(&r);
        }
        const float mid = vec3_len(r.in.vel);
        CHECK(mid > 400.0f * HU && mid < 480.0f * HU, "Half way up the ramp the pull is about 425 units/s");
        const float mid_y = r.in.pos[1];
        while (gr_is_attached(&r.st) && r.t < 5.0f) {
            reel_tick(&r);
        }
        CHECK(r.st.last_detach_reason == GR_DETACH_ARRIVAL, "Pull ends at the hook");
        CHECK(vec3_len(r.st.vel) > 459.0f * HU, "Letting go never costs speed below 460 units/s");

        /* Swing: looking to the side keeps the sideways speed that looking at the hook damps away */
        float side_speed[2];
        for (int look = 0; look < 2; ++look) {
            reel_player_t s;
            reel_setup(&s, &world, hz);
            s.in.pos[2] = 8.0f;
            CHECK(reel_fire_and_pull(&s), "Pull starts in the air");
            s.in.vel[0] = 9.0f;
            s.in.cam_yaw_rad = look ? -0.5f * GR_TEST_PI : 0.0f;
            const float end = s.t + 0.4f;
            while (s.t < end - 0.001f) {
                reel_tick(&s);
            }
            CHECK(gr_is_reeling(&s.p, &s.st), "Looking aside keeps the hook");
            side_speed[look] = s.in.vel[0];
        }
        CHECK(side_speed[1] > 8.0f && side_speed[0] < side_speed[1] - 3.0f, "Look direction steers the swing");

        /* Release: re-press at speed costs 300 units/s, never going below 460 */
        reel_setup(&r, &world, hz);
        r.in.pos[2] = 8.0f;
        CHECK(reel_fire_and_pull(&r), "Pull starts before release");
        r.in.vel[1] = 900.0f * HU;
        r.in.vel[0] = r.in.vel[2] = 0.0f;
        r.in.grapple_pressed = 1;
        gr_step(&r.p, &r.in, &r.st, &r.st);
        CHECK(r.st.last_detach_reason == GR_DETACH_REPRESS && fabsf(vec3_len(r.st.vel) - 600.0f * HU) < 0.05f,
              "Release takes 300 units/s");

        /* Recharge: 3 s wait, then 3 power a second, so 50 power is back after 19.7 s */
        reel_setup(&r, &world, hz);
        r.in.pos[2] = 8.0f;
        CHECK(reel_fire_and_pull(&r), "Pull starts before recharge");
        gr_cancel(&r.p, &r.st);
        CHECK(!gr_is_attached(&r.st), "Cancel lets go");
        r.st.power = 0.0f;
        int waited = 0;
        while (gr_charges(&r.p, &r.st) < 1 && waited < 30 * (int)hz) {
            r.in.vel[0] = r.in.vel[1] = r.in.vel[2] = 0.0f;
            gr_step(&r.p, &r.in, &r.st, &r.st);
            ++waited;
        }
        CHECK(fabsf((float)waited / hz - (3.0f + 50.0f / 3.0f)) < 0.1f, "A use comes back after 19.7 s");
        r.st.power = 0.0f;
        gr_step(&r.p, &r.in, &r.st, &r.st);
        r.in.grapple_pressed = 1;
        gr_step(&r.p, &r.in, &r.st, &r.st);
        CHECK(r.st.phase != GR_SHOOTING && r.st.cooldown_remaining_sec > 1.0f, "No charge, no hook");
        r.p.cooldown_scale = 0.0f;
        r.in.grapple_pressed = 1;
        gr_step(&r.p, &r.in, &r.st, &r.st);
        CHECK(r.st.phase == GR_SHOOTING, "Recharge scale 0 means unlimited uses");

        /* A miss costs nothing */
        mock_world_t empty;
        memset(&empty, 0, sizeof(empty));
        reel_setup(&r, &empty, hz);
        r.in.grapple_pressed = 1;
        int fired = 0;
        for (int i = 0; i < (int)hz; ++i) {
            reel_tick(&r);
            fired |= r.st.just_fired;
        }
        CHECK(fired && r.st.phase == GR_IDLE && gr_charges(&r.p, &r.st) == 2, "A miss flies out, returns, costs nothing");

        /* Stuck against something: lets go by itself, soonest on the ground */
        for (int mode = 0; mode < 3; ++mode) {
            reel_setup(&r, &world, hz);
            r.in.pos[2] = 8.0f;
            CHECK(reel_fire_and_pull(&r), "Pull starts before stall");
            r.in.wall_running = mode == 1;
            r.in.on_ground = mode == 2;
            float held = 0.0f;
            while (gr_is_attached(&r.st) && held < 3.0f) {
                r.in.vel[0] = r.in.vel[1] = r.in.vel[2] = 0.0f;
                gr_step(&r.p, &r.in, &r.st, &r.st);
                held += r.in.dt_sec;
            }
            const float limit = mode == 0 ? 1.5f : mode == 1 ? 1.2f : 0.7f;
            CHECK(r.st.last_detach_reason == GR_DETACH_LOW_SPEED && fabsf(held - limit) < 2.5f / hz,
                  "A stalled pull lets go after 1.5 / 1.2 / 0.7 s");
        }

        if (k == 3) {
            ref_speed[0] = mid;
            ref_speed[1] = side_speed[0];
            ref_side = side_speed[1];
            ref_pos = mid_y;
        }
        CHECK(fabsf(mid - ref_speed[0]) < 0.5f, "Pull speed agrees across tick rates");
        CHECK(fabsf(mid_y - ref_pos) < 0.6f, "Pull distance agrees across tick rates");
        CHECK(fabsf(side_speed[0] - ref_speed[1]) < 0.5f && fabsf(side_speed[1] - ref_side) < 0.5f,
              "Swing agrees across tick rates");
        printf("  reel %3.0f Hz: 0.75 s in: %.2f m/s, %.2f m; sideways after 0.4 s: %.2f looking at the hook, %.2f looking aside\n",
               hz, mid, mid_y, side_speed[0], side_speed[1]);
    }
}

typedef struct {
    gr_target_t body;
    int life, ray_id;
    float distance;
} target_scene_t;

static int target_pose(int id, gr_target_t* out, void* user) {
    target_scene_t* scene = user;
    *out = scene->body;
    return id == scene->life;
}

static int target_ray(const float o[3], const float d[3], float max_dist, gr_raycast_hit_t* hit, void* user) {
    target_scene_t* scene = user;
    if (scene->distance > max_dist) return 0;
    hit->hit = 1;
    hit->target_id = scene->ray_id;
    hit->distance_m = scene->distance;
    for (int i = 0; i < 3; ++i) hit->point[i] = o[i] + d[i] * scene->distance;
    hit->normal[1] = -1;
    return 1;
}

static void test_targets(void) {
    for (int pilot = 0; pilot <= 1; ++pilot) {
        for (int hz = 30; hz <= 240; hz *= 8) {
            gr_params_t p;
            gr_params_defaults(pilot ? GR_PRESET_TITANFALL2 : GR_PRESET_APEX_AUTHENTIC, &p);
            p.instant_attach = 1;
            p.pull_delay_sec = 0;
            gr_state_t st;
            gr_state_init(&st, &p);
            target_scene_t scene = {0};
            scene.life = scene.ray_id = 7;
            scene.body.pos[1] = 11;
            scene.distance = 10;
            gr_input_t in = {0};
            in.dt_sec = 1.0f / hz;
            in.raycast = target_ray;
            in.target = target_pose;
            in.raycast_ctx = in.target_ctx = &scene;
            in.grapple_pressed = in.grapple_held = 1;
            gr_step(&p, &in, &st, &st);
            CHECK(st.preview_target_id == 7 && st.target_id == 7 && st.just_attached, "Preview and hit identify the body");
            CHECK(!st.target_moved && st.vel[1] > 0, "Heavy target only pulls player");
            in.grapple_pressed = 0;
            scene.distance = 4;
            scene.body.pos[0] = 1;
            scene.body.yaw_rad = GR_TEST_PI / 2;
            scene.body.light = scene.body.on_ground = 1;
            p.los_grace_sec = 0;
            gr_step(&p, &in, &st, &st);
            CHECK(fabsf(st.anchor_pos[0] - 2) < 1e-4f && fabsf(st.hook_pos[1] - 11) < 1e-4f &&
                  fabsf(st.anchor_normal[0] - 1) < 1e-4f, "Hook and normal follow translation and yaw");
            CHECK(st.target_moved && st.target_vel[1] < 0 && st.target_vel[2] == 0, "Light body reels in without self-occlusion");
            const gr_state_t held = st;
            in.crouch_pressed = 1;
            gr_step(&p, &in, &held, &st);
            CHECK(!st.target_id && !st.target_moved && st.last_detach_reason == GR_DETACH_CROUCH, "Crouching releases target");
            in.crouch_pressed = 0;
            scene.ray_id = 8;
            gr_step(&p, &in, &held, &st);
            CHECK(!st.target_id && st.last_detach_reason == GR_DETACH_LOS, "Another body can block the rope");
            scene.ray_id = 0;
            gr_step(&p, &in, &held, &st);
            CHECK(!st.target_id && !st.target_moved && st.last_detach_reason == GR_DETACH_LOS, "Intervening wall releases");
            scene.life++;
            gr_step(&p, &in, &held, &st);
            CHECK(!st.target_id && st.last_detach_reason == GR_DETACH_TARGET_LOST, "Replacement cannot inherit hook");
            scene.life--;
            scene.body.pos[0] += p.safety_max_step_m + 1;
            gr_step(&p, &in, &held, &st);
            CHECK(!st.target_id && st.last_detach_reason == GR_DETACH_TARGET_LOST, "Body teleport releases");
            st = held;
            gr_cancel(&p, &st);
            CHECK(!st.target_id && !st.target_moved && !gr_is_attached(&st), "Cancel clears target output");
        }
    }
}

static void test_r5_motion(void) {
    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &p);
    gr_params_r5(&p);
    CHECK(p.cooldown_scale == 0 && fabsf(p.max_length_m - 21.59f) < 1e-4f, "R5 range and unlimited practice");
    mock_world_t wall = {0};
    wall.wall_enabled = 1;
    wall.wall_y = 18;
    gr_input_t in = {0};
    in.raycast = mock_raycast;
    in.raycast_ctx = &wall;
    in.dt_sec = 1.0f / 120;
    in.eye_height_m = 1.6f;
    in.on_ground = 1;
    in.grapple_pressed = 1;
    gr_state_t s;
    gr_state_init(&s, &p);
    for (int i = 0; i < 43; ++i) {
        gr_step(&p, &in, &s, &s);
        in.grapple_pressed = 0;
        CHECK(s.just_attached == (i == 42), "18 m hook sweeps into wall on tick 43");
    }
    CHECK(s.release_ground && fabsf(s.vel[2] - 5.08f) < 1e-4f && s.vel[1] == 0, "contact lifts without pulling");
    in.on_ground = 0;
    /* Repress uses the fire timestamp. At 0.51 s this hook has made
     * contact, but the pull has not started and cannot cost speed. */
    gr_state_t before_pull = s;
    gr_input_t release = in;
    release.vel[0] = 20.0f;
    release.grapple_pressed = 1;
    gr_step(&p, &release, &before_pull, &before_pull);
    CHECK(!before_pull.just_detached, "ignore early repress");
    release.grapple_pressed = 0;
    for (int i = 0; i < 18; ++i) gr_step(&p, &release, &before_pull, &before_pull);
    release.grapple_pressed = 1;
    gr_step(&p, &release, &before_pull, &before_pull);
    CHECK(before_pull.just_detached && before_pull.vel[0] == 20, "debounce includes flight, no pre-pull penalty");
    gr_state_t airborne = s;
    in.jump_pressed = 1;
    gr_step(&p, &in, &airborne, &airborne);
    CHECK(!airborne.grapple_jumped && !airborne.vel_modified, "no bonus jump outside ground grace");

    in.jump_grace = in.jump_pressed = 1;
    gr_step(&p, &in, &s, &s);
    CHECK(s.grapple_jumped && !s.vel_modified && !s.delay_completed, "jump goes through normal movement without skipping delay");
    in.jump_pressed = in.on_ground = 0;
    in.vel[2] = 5;
    for (int i = 44; i < 67; ++i) {
        gr_step(&p, &in, &s, &s);
        CHECK(s.delay_completed == (i == 66), "pull after contact plus 200 ms");
    }
    CHECK(s.vel[2] > 2 && s.vel[2] < 2.2f && s.vel[1] > 1.2f && s.vel[1] < 1.7f,
          "initial damping preserves closing speed and limits the inward kick");
    gr_state_t outward = s;
    in.vel[1] = -14;
    in.vel[2] = 0;
    gr_step(&p, &in, &outward, &outward);
    CHECK(outward.last_detach_reason == GR_DETACH_PASSED && outward.vel[2] > 0, "fast outward exit boosts up");
    in.vel[1] = 0;
    in.vel[0] = 21;
    in.vel[2] = 0;
    in.crouch_pressed = 1;
    gr_step(&p, &in, &s, &s);
    CHECK(s.just_detached && fabsf(s.vel[0] - 13.38f) < 1e-4f && s.cooldown_remaining_sec == 0,
          "crouch cancel loses 300 units/s with no practice cooldown");
    p.cooldown_scale = 1;
    for (int i = 0; i < 3; ++i) {
        gr_state_init(&s, &p);
        s.phase = GR_PULLING;
        s.delay_completed = 1;
        s.anchor_pos[1] = s.pull_target[1] = 18;
        s.travel_2d_m = 7.62f + i * 53.34f;
        in.vel[0] = 12;
        gr_step(&p, &in, &s, &s);
        CHECK(fabsf(s.vel[0] - 11.684f) < 1e-4f, "crouch penalty respects speed floor");
        CHECK(fabsf(s.cooldown_remaining_sec - fminf(10 + i * 15, 30)) < 0.11f, "clip charge at low, middle and high travel");
    }
}

/* Ground plane and a wall, same timestamped inputs for both motion models.
 * Measure at manual release, before the next unassisted movement tick. */
static float apex_shot(int hz, int kind, int current) {
    gr_params_t p;
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &p);
    if (current) gr_params_r5(&p);
    qm_params_t q;
    qm_preset_defaults(QM_PRESET_APEX_LEGENDS, &q);
    qm_state_t player;
    qm_state_init(&player, &q);
    gr_state_t s;
    gr_state_init(&s, &p);
    mock_world_t wall = {0};
    wall.wall_enabled = 1;
    wall.wall_y = 18;
    gr_input_t in = {0};
    in.dt_sec = 1.0f / hz;
    in.eye_height_m = 1.60f;
    in.qm_gravity = q.gravity;
    in.qm_jump_speed = q.jump_speed;
    in.raycast = mock_raycast;
    in.raycast_ctx = &wall;
    int end = kind == 2 ? hz * 6 / 5 : hz;
    for (int i = 0; i <= end; ++i) {
        in.on_ground = in.pos[2] <= 0;
        in.jump_grace = player.coyote_timer > in.dt_sec;
        in.grapple_pressed = i == 0 || i == end;
        in.grapple_held = i < end;
        in.jump_pressed = kind && i == hz * 2 / 5;
        in.cam_pitch_rad = kind == 1 ? -0.08f : 0.28f;
        if (kind == 2 && i >= hz * 2 / 5) {
            in.cam_yaw_rad = -0.93f;
            in.wish_right = 1;
        }
        gr_step(&p, &in, &s, &s);
        if (s.just_detached) {
            float speed = vec3_len(s.vel);
            CHECK(i == end && s.last_detach_reason == GR_DETACH_REPRESS, "manual release on requested tick");
            if (current && kind) CHECK(s.grapple_jumped_this_grapple, "timed grace jump accepted");
            printf("%s %d Hz case %d: %.3f m/s, %.3f m horizontal\n", current ? "R5" : "rope", hz, kind,
                   speed, hypotf(in.pos[0], in.pos[1]));
            return speed;
        }
        if (s.vel_modified) memcpy(in.vel, s.vel, sizeof(in.vel));
        if (current || !gr_is_attached(&s)) {
            qm_input_t move = {0};
            move.dt_sec = in.dt_sec;
            move.on_ground = in.on_ground && !s.release_ground;
            move.jump_pressed = in.jump_pressed;
            move.wish_right = in.wish_right;
            move.cam_yaw_rad = in.cam_yaw_rad;
            qm_params_t tick = q;
            if (current && gr_is_attached(&s) && s.delay_completed) {
                tick.gravity *= s.gravity_frac;
                tick.air_wish_cap = p.reel_air_speed;
                tick.air_accel_abs = p.steer_accel;
            }
            if (s.just_attached && s.release_ground) player.coyote_timer = q.coyote_time_sec + in.dt_sec;
            if (s.grapple_jumped)
                tick.jump_speed += fmaxf(0, in.vel[2] - player.gravity_owed - 0.5f * in.dt_sec * tick.gravity);
            memcpy(player.vel, in.vel, sizeof(player.vel));
            memcpy(player.pos, in.pos, sizeof(player.pos));
            qm_step(&tick, &move, &player, &player);
            memcpy(in.vel, player.vel, sizeof(in.vel));
        }
        for (int j = 0; j < 3; ++j) in.pos[j] += in.vel[j] * in.dt_sec;
        if (in.pos[2] < 0) in.pos[2] = in.vel[2] = 0;
    }
    CHECK(0, "hook released");
    return 0;
}

static void test_r5_shots(void) {
    for (int kind = 0; kind < 3; ++kind) {
        apex_shot(120, kind, 0);
        float reference = apex_shot(120, kind, 1);
        const float expected[] = {9.254f, 9.960f, 11.684f};
        CHECK(fabsf(reference - expected[kind]) < 0.02f, "R5 release speed regression");
        for (int hz = 30; hz <= 240; hz *= 2)
            if (hz != 120) CHECK(fabsf(apex_shot(hz, kind, 1) - reference) < 0.5f, "R5 tick rate stability");
    }
}

int main(void) {
    test_r5_motion();
    test_r5_shots();
    test_targets();
    printf("Running grapple_physics tests...\n");
    test_presets_names_and_safety();
    test_range_preview_and_miss_zero_cooldown();
    test_projectile_flight_vs_instant_attach();
    test_grapple_jump_timing_grades();
    test_slingshot_directional_steering();
    test_all_detach_reasons();
    test_cooldown_grace_and_post_tracking();
    test_tick_rate_independence_30_60_120_144_240();
    test_grapple_slingshot_to_qm_slide_jump_tap_strafe_chain();
    test_reel_titanfall2();

    if (g_failures > 0) {
        fprintf(stderr, "grapple_physics tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("grapple_physics tests: ALL PASSED (13 suites)\n");
    return 0;
}
