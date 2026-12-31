// Headless integration & framerate-independence test suite for Apex Legends movement,
// traversal, Pathfinder grapple, Apex Playground/Course, and InputEdgeLatch across
// 30, 60, 120, 144, and 240 FPS using the real SandboxApp + Jolt PhysicsWorld stack.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace sb;

int g_pass = 0;
int g_fail = 0;
std::set<std::string> g_seen_toasts;
qm_preset_id_t g_preset = QM_PRESET_APEX_CLASSIC;

bool real_values() { return g_preset == QM_PRESET_APEX_LEGENDS; }

#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        if (cond) {                                                                \
            g_pass++;                                                              \
            std::printf("[PASS] %s\n", msg);                                       \
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", msg, __FILE__, __LINE__);  \
        }                                                                          \
    } while (0)

#define CHECK_F(cond, fmt, ...)                                                    \
    do {                                                                           \
        char _buf[512];                                                            \
        std::snprintf(_buf, sizeof(_buf), fmt, __VA_ARGS__);                       \
        if (cond) {                                                                \
            g_pass++;                                                              \
            std::printf("[PASS] %s\n", _buf);                                      \
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)

bool is_finite_vec3(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool is_finite_state(const SandboxApp& app) {
    return is_finite_vec3(app.player_char.feet_pos) &&
           is_finite_vec3(app.player_char.velocity) &&
           std::isfinite(app.qm_state.pos[0]) && std::isfinite(app.qm_state.pos[1]) && std::isfinite(app.qm_state.pos[2]) &&
           std::isfinite(app.qm_state.vel[0]) && std::isfinite(app.qm_state.vel[1]) && std::isfinite(app.qm_state.vel[2]) &&
           std::isfinite(app.gr_state.hook_pos[0]) && std::isfinite(app.gr_state.hook_pos[1]) && std::isfinite(app.gr_state.hook_pos[2]) &&
           std::isfinite(app.gr_state.vel[0]) && std::isfinite(app.gr_state.vel[1]) && std::isfinite(app.gr_state.vel[2]);
}

void harvest_toasts(const SandboxApp& app) {
    for (const auto& t : app.technique_toasts) {
        g_seen_toasts.insert(t.label);
    }
}

bool has_toast(const SandboxApp& app, const char* label) {
    for (const auto& t : app.technique_toasts) {
        if (t.label == label) return true;
    }
    return false;
}

float horiz_speed(const SandboxApp& app) {
    return std::hypot(app.qm_state.vel[0], app.qm_state.vel[1]);
}

// Heading in degrees matching qm_physics convention: 0 = +Y, +90 = -X (left), -90 = +X (right)
float vel_heading_deg(const float vel[3]) {
    return std::atan2(-vel[0], vel[1]) * kRadToDeg;
}

float shortest_angle_deg(float a_deg, float b_deg) {
    float d = std::fmod(b_deg - a_deg + 540.0f, 360.0f) - 180.0f;
    return d;
}

void aim_at(SandboxApp& app, Vec3 target) {
    const Vec3 eye = app.eye_position();
    const Vec3 d   = target - eye;
    const float xy = std::hypot(d.x, d.y);
    app.cam_yaw_rad   = std::atan2(-d.x, d.y);
    app.cam_pitch_rad = std::clamp(std::atan2(d.z, std::max(1e-5f, xy)), -89.0f * kDegToRad, 89.0f * kDegToRad);
}

// Positions come from the world layout. Scripted headings and velocities use the original course axes.
void reset_for_apex_test(SandboxApp& app, Vec3 feet_pos, float local_yaw, float pitch_rad = 0.0f, Vec3 local_vel = {}) {
    const Vec3 init_vel = apex_direction(local_vel);
    if (app.qm_preset != g_preset) app.set_qm_preset(g_preset);
    app.enter_apex_playground(false);
    app.apex_practice_mode = true;
    app.slowmo_active      = false;
    app.slowmo_scale       = 0.5f;
    app.physics_tick_hz    = 120;
    app.qm_speed_scale     = 1.0f;
    app.fa_force_original_aim = true;
    app.input.bindings.reset_defaults();
    app.apex_traversal_cfg = ApexTraversalConfig{};
    app.apex_traversal_cfg.enabled = true;
    app.apex_traversal_cfg.game_climb = real_values();
    app.set_gr_preset(GR_PRESET_APEX_PLAYGROUND);
    app.grapple_enabled = true;

    app.physics.teleport_player(feet_pos);
    app.player_char = app.physics.query_character_state();
    qm_state_init(&app.qm_state, &app.qm_params);
    app.qm_state.pos[0] = app.player_char.feet_pos.x;
    app.qm_state.pos[1] = app.player_char.feet_pos.y;
    app.qm_state.pos[2] = app.player_char.feet_pos.z;
    app.qm_state.vel[0] = init_vel.x;
    app.qm_state.vel[1] = init_vel.y;
    app.qm_state.vel[2] = init_vel.z;
    app.qm_state.horiz_speed = qm_horiz_speed(app.qm_state.vel);
    app.cam_yaw_rad    = kApexYaw + local_yaw;
    app.cam_pitch_rad  = pitch_rad;
    app.smoothed_eye_h = app.player_char.eye_height;
    app.sim_accumulator = 0.0;
    app.technique_toasts.clear();
    app.timing_log.clear();
    app.timing_toast = {};
    app.reset_apex_subsystems();
    app.last_on_ground = app.player_char.on_ground;
    // Settle onto ground so on_ground is immediately valid, then apply optional initial velocity
    {
        app.qm_state.vel[0] = app.qm_state.vel[1] = app.qm_state.vel[2] = 0.0f;
        InputFrame idle{};
        for (int k = 0; k < 20 && !app.player_char.on_ground; ++k) {
            app.step_frame(idle, 1.0f / 120.0f);
        }
        if (app.player_char.on_ground) {
            app.step_frame(idle, 1.0f / 120.0f);
        }
        app.qm_state.vel[0] = init_vel.x;
        app.qm_state.vel[1] = init_vel.y;
        app.qm_state.vel[2] = init_vel.z;
        app.qm_state.horiz_speed = qm_horiz_speed(app.qm_state.vel);
        app.technique_toasts.clear();
        app.timing_log.clear();
        app.timing_toast = {};
        app.sim_accumulator = 0.0;
    }
}

void step_and_track(SandboxApp& app, const InputFrame& in, float dt) {
    app.step_frame(in, dt);
    harvest_toasts(app);
}

// ============================================================================
// SECTION 1: INDIVIDUAL MECHANICS VERIFICATION (ON APEX PLAYGROUND GEOMETRY)
// ============================================================================

void test_gym_wings(SandboxApp& app) {
    const auto& ap = app.gym.apex_playground;
    const auto spawn = [](TeleportId id) { return GymMap::get_teleport(id).position; };
    const auto top = [&](float x, float y) {
        const auto hit = app.physics.raycast_world({x, y, 30.0f}, {0, 0, -1}, 32.0f);
        return hit.hit ? hit.point.z : -100.0f;
    };
    CHECK(length(spawn(TeleportId::AimingRange) - Vec3{0, 14, 0.05f}) < 0.001f &&
          length(spawn(TeleportId::MovementWing) - Vec3{-18, -20, 0.05f}) < 0.001f,
          "Range and west Movement Wing stay fixed");
    CHECK(length(app.gym.drone_spawn - Vec3{-40, 164, 0.14f}) < 0.001f &&
          length(spawn(TeleportId::FpvYard) - Vec3{-48, 160, 0.05f}) < 0.001f &&
          std::fabs(top(-40, 164) - 0.12f) < 0.01f && std::fabs(top(38, -6) - 0.024f) < 0.002f,
          "FPV pad and pilot are north, with only the entry strip at the old pad");
    for (Vec3 gate : {Vec3{-28,176,3.7f}, Vec3{-10,188,3.9f}, Vec3{8,174,4.1f},
                      Vec3{-2,152,3.7f}, Vec3{-24,146,3.7f}, Vec3{-20,202,5.7f}, Vec3{-4,202,5.7f}})
        CHECK(std::fabs(top(gate.x, gate.y) - gate.z) < 0.01f, "FPV gate crossbar in north yard");
    CHECK(std::fabs(top(94, 28.2f)) < 0.01f && std::fabs(top(50, 6) - 0.02f) < 0.002f &&
          std::fabs(top(42, 24)) < 0.01f, "Old tower, first gate and canopy are clear");
    CHECK(std::fabs(top(16, 198.2f) - 18.45f) < 0.01f && std::fabs(top(-36, 194) - 4.95f) < 0.01f,
          "Tower and canopy moved with gates");
    CHECK(ap.min_x == 40 && ap.max_x == 190 && ap.min_y == -164 && ap.max_y == 76 &&
          length(spawn(TeleportId::ApexPlayground) - ap.main_spawn.position) < 0.001f &&
          length(spawn(TeleportId::ApexCourseStart) - ap.zone5_course_spawn.position) < 0.001f &&
          std::fabs(top(72, 57) - 4.0f) < 0.01f && std::fabs(top(-111, 132)) < 0.01f,
          "Apex starts and grapple hurdle moved east");
    CHECK(length(ap.main_spawn.position - Vec3{50, -6, 0.05f}) < 0.001f &&
          std::fabs(ap.main_spawn.yaw_rad + kPi * 0.5f) < 0.001f &&
          std::fabs(ap.zone5_course_spawn.yaw_rad + kPi * 0.5f) < 0.001f,
          "Plaza and course start face east after clockwise turn");
    CHECK(ap.course_checkpoints.size() == 8, "All seven stages and finish present");
    for (const auto& gate : ap.course_checkpoints)
        CHECK(ap.contains(gate.center), "Course checkpoint inside east playground");
    CHECK(!app.physics.raycast_world({18,-6,1}, {1,0,0}, 31).hit &&
          !app.physics.raycast_world({-48,90,1}, {0,1,0}, 65).hit, "Both wing entrances open");

    // Walk from the firing line onto the cyan strip, then straight east through the arch.
    app.teleport(TeleportId::AimingRange);
    for (Vec3 waypoint : {Vec3{30, -6, 0}, Vec3{50, -6, 0}}) {
        for (int i = 0; i < 1200; ++i) {
            const Vec3 d = waypoint - app.player_char.feet_pos;
            if (std::hypot(d.x, d.y) < 0.15f) break;
            app.cam_yaw_rad = std::atan2(-d.x, d.y);
            InputFrame in{};
            in.move_forward = 1.0f;
            app.step_frame(in, 1.0f / 120.0f);
        }
    }
    const Vec3 walked = app.player_char.feet_pos;
    const float yaw = app.cam_yaw_rad;
    app.teleport(TeleportId::ApexPlayground);
    CHECK(length(walked - app.player_char.feet_pos) < 0.2f && std::fabs(yaw - app.cam_yaw_rad) < 0.02f &&
          std::fabs(app.cam_yaw_rad + kPi * 0.5f) < 0.001f, "Walk-in and teleport reach the same east-facing start");
    app.teleport(TeleportId::HubSpawn);
}

void test_air_accel_and_momentum(SandboxApp& app) {
    std::printf("\n--- 1.1 Apex Air Acceleration & Momentum Conservation ---\n");
    const Vec3 start = app.gym.apex_playground.main_spawn.position;
    reset_for_apex_test(app, start, 0.0f);

    const float dt = 1.0f / 120.0f;
    // Sprint straight +X to reach ground sprint max_speed (7.5 m/s)
    for (int i = 0; i < 80; ++i) {
        InputFrame in{};
        in.move_forward = 1.0f;
        in.sprint_held  = true;
        step_and_track(app, in, dt);
    }
    const float sprint_spd = horiz_speed(app);
    CHECK_F(sprint_spd >= app.qm_params.max_speed * 0.98f,
            "Apex sprint reaches max_speed (%.2f >= %.2f m/s)", sprint_spd, app.qm_params.max_speed * 0.98f);

    // Jump and perform clean left air-strafe (hold A, turn yaw CCW smoothly)
    {
        InputFrame jmp{};
        jmp.move_forward = 1.0f;
        jmp.jump_held    = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
    }

    float peak_air_spd = horiz_speed(app);
    float min_air_spd  = peak_air_spd;
    int air_ticks      = 0;
    for (int i = 0; i < 65; ++i) {
        if (app.player_char.on_ground) break;
        InputFrame in{};
        in.move_right = -1.0f; // A strafe left
        // Smooth yaw turn CCW matching optimal air-strafe arc (~90 deg/s)
        in.mouse_dx = -(90.0f * dt) / app.mouse_sens_deg_per_px;
        in.analog_move_active = true; // Pure air-accel test (no tap-strafe lurch)
        step_and_track(app, in, dt);
        if (!app.player_char.on_ground) {
            const float s = horiz_speed(app);
            peak_air_spd = std::max(peak_air_spd, s);
            min_air_spd  = std::min(min_air_spd, s);
            air_ticks++;
        }
    }
    CHECK_F(air_ticks >= 30 && peak_air_spd > app.qm_params.max_speed + 0.35f &&
                min_air_spd >= app.qm_params.max_speed * 0.97f && is_finite_state(app),
            "Apex air-strafe builds & conserves speed above sprint cap (peak=%.2f, min=%.2f m/s over %d ticks)",
            peak_air_spd, min_air_spd, air_ticks);
}

void test_tap_strafing_and_analog_guard(SandboxApp& app) {
    std::printf("\n--- 1.2 Tap Strafing (Keyboard W, Wheel-Up Pulses, Analog Guard) ---\n");
    const float dt = 1.0f / 120.0f;
    const Vec3 start = apex_world({-48.0f, 120.0f, 0.05f});

    // (a) Discrete keyboard W taps turning 90 deg left
    {
        reset_for_apex_test(app, start, 0.0f, 0.0f, {0.0f, 11.0f, 0.0f});
        InputFrame jmp{};
        jmp.jump_held    = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        const float spd0 = horiz_speed(app);
        const float hdg0 = vel_heading_deg(app.qm_state.vel);
        CHECK_F(app.qm_state.tap_strafe_timer > 0.35f,
                "Jump opens 0.40s tap-strafe lurch window (timer=%.3fs)", app.qm_state.tap_strafe_timer);

        int lurch_ticks = 0;
        for (int i = 0; i < 30; ++i) {
            InputFrame in{};
            const float frac = std::min(1.0f, static_cast<float>(i + 1) / 18.0f);
            app.cam_yaw_rad  = kApexYaw + frac * (kPi * 0.5f); // Flick 90 deg left (+CCW) inside full-strength plateau
            // Discrete keyboard W tap every 2 ticks
            if (i % 2 == 0) {
                in.move_forward             = 1.0f;
                in.digital_move_press_count = 1;
            }
            step_and_track(app, in, dt);
            if (app.qm_state.tap_strafed) lurch_ticks++;
        }
        const float spd1 = horiz_speed(app);
        const float turn = shortest_angle_deg(hdg0, vel_heading_deg(app.qm_state.vel));
        CHECK_F(lurch_ticks >= 8 && turn >= 85.0f && spd1 >= spd0 * 0.80f && has_toast(app, "TAP STRAFE"),
                "Keyboard W tap-strafe executes crisp 90+ deg turn (turn=%.1f deg, speed %.2f -> %.2f m/s, lurches=%d)",
                turn, spd0, spd1, lurch_ticks);
    }

    // (b) Mouse-wheel-up tap_strafe_w_pulses turning 90 deg right
    {
        reset_for_apex_test(app, start, 0.0f, 0.0f, {0.0f, 11.0f, 0.0f});
        InputFrame jmp{};
        jmp.jump_held    = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        const float spd0 = horiz_speed(app);
        const float hdg0 = vel_heading_deg(app.qm_state.vel);

        int lurch_ticks = 0;
        for (int i = 0; i < 30; ++i) {
            InputFrame in{};
            const float frac = std::min(1.0f, static_cast<float>(i + 1) / 18.0f);
            app.cam_yaw_rad  = kApexYaw - frac * (kPi * 0.5f); // Turn 90 deg right (-CW)
            if (i % 2 == 0) {
                in.tap_strafe_w_pulses = 1; // Mouse-wheel-up pulse alone (move_forward=0)
            }
            step_and_track(app, in, dt);
            if (app.qm_state.tap_strafed) lurch_ticks++;
        }
        const float spd1 = horiz_speed(app);
        const float turn = -shortest_angle_deg(hdg0, vel_heading_deg(app.qm_state.vel));
        CHECK_F(lurch_ticks >= 8 && turn >= 85.0f && spd1 >= spd0 * 0.80f,
                "Mouse-wheel-up tap_strafe_w_pulses executes crisp 90+ deg turn (turn=%.1f deg, speed %.2f -> %.2f m/s)",
                turn, spd0, spd1);
    }

    // (c) Controller analog stick must NOT trigger false lurches
    {
        reset_for_apex_test(app, start, 0.0f, 0.0f, {0.0f, 11.0f, 0.0f});
        InputFrame jmp{};
        jmp.jump_held          = true;
        jmp.jump_pressed       = true;
        jmp.analog_move_active = true;
        step_and_track(app, jmp, dt);
        const float hdg0 = vel_heading_deg(app.qm_state.vel);

        int false_lurches = 0;
        for (int i = 0; i < 30; ++i) {
            InputFrame in{};
            const float frac = std::min(1.0f, static_cast<float>(i + 1) / 18.0f);
            app.cam_yaw_rad       = kApexYaw + frac * (kPi * 0.5f);
            in.move_forward       = 1.0f;
            in.move_right         = (i % 6 < 3) ? -0.8f : 0.0f; // Varying analog stick deflection
            in.analog_move_active = true;
            in.digital_move_press_count = 0;
            in.tap_strafe_w_pulses      = 0;
            step_and_track(app, in, dt);
            if (app.qm_state.tap_strafed) false_lurches++;
        }
        const float turn = std::fabs(shortest_angle_deg(hdg0, vel_heading_deg(app.qm_state.vel)));
        CHECK_F(false_lurches == 0 && !has_toast(app, "TAP STRAFE") && turn < 45.0f,
                "Controller analog stick produces zero false lurches (lurches=%d, gentle air-accel turn=%.1f deg)",
                false_lurches, turn);
    }
}

void test_slide_jump_bhop_and_edge_slide(SandboxApp& app) {
    std::printf("\n--- 1.3 Slide-Jump, Bhop Chaining & High-Speed Edge-Slide ---\n");
    const float dt = 1.0f / 120.0f;

    // (a) Slide-jump + 3 consecutive mouse-wheel-down bhops on Zone 3 runway
    {
        reset_for_apex_test(app, apex_world({8.0f, 175.0f, 0.05f}), 0.0f);
        // Sprint to max speed
        for (int i = 0; i < (real_values() ? 150 : 80); ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.sprint_held  = true;
            step_and_track(app, in, dt);
        }
        // Crouch-slide for 10 ticks; the game's slide jump keeps its speed only after 0.4 s
        for (int i = 0; i < (real_values() ? 54 : 10); ++i) {
            InputFrame in{};
            in.move_forward   = 1.0f;
            in.crouch_held    = true;
            in.crouch_pressed = (i == 0);
            step_and_track(app, in, dt);
        }
        const float slide_spd = horiz_speed(app);
        CHECK_F(app.qm_state.sliding != 0 && slide_spd > (real_values() ? 7.0f : 10.5f),
                "Crouch-slide boosts speed on flat runway (sliding=%d, speed=%.2f m/s)",
                app.qm_state.sliding, slide_spd);

        // Slide-jump
        {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.crouch_held  = true;
            in.jump_held    = true;
            in.jump_pressed = true;
            step_and_track(app, in, dt);
        }
        const float sj_spd = horiz_speed(app);
        CHECK_F(has_toast(app, "SLIDE JUMP") && sj_spd > slide_spd + (real_values() ? -0.1f : 1.2f) && app.qm_state.tap_strafe_timer > 0.30f,
                "Slide-jump adds boost + opens lurch window (speed %.2f -> %.2f m/s, lurch=%.2fs)",
                slide_spd, sj_spd, app.qm_state.tap_strafe_timer);

        // Chain 3 consecutive bunnyhops via mouse-wheel-down jump_pressed on touchdown
        int bhop_count = 0;
        bool was_air   = !app.player_char.on_ground;
        float min_hop_spd = sj_spd;
        for (int i = 0; i < 420 && bhop_count < 3; ++i) {
            InputFrame in{};
            in.crouch_held        = true;
            in.analog_move_active = true;
            // Strafing backwards would slow the hops down as well, so the game preset goes straight
            in.move_right         = real_values() ? 0.0f : (bhop_count % 2 == 0) ? -1.0f : 1.0f;
            // Subtle air-strafe turn
            const float turn_rate = (bhop_count % 2 == 0) ? 35.0f : -35.0f;
            app.cam_yaw_rad += (turn_rate * kDegToRad) * dt;

            // Fire wheel-down jump edge as player approaches ground (within jump_buffer_sec)
            // The game keeps no early press: there the wheel has to hit the landing itself
            if (real_values() ? was_air && app.player_char.on_ground
                              : was_air && app.player_char.velocity.z < 0.0f && app.player_char.feet_pos.z < 0.35f) {
                in.jump_pressed = true;
            }
            const bool prev_ground = app.player_char.on_ground;
            step_and_track(app, in, dt);
            if (!prev_ground && app.qm_state.jumped) {
                bhop_count++;
                min_hop_spd = std::min(min_hop_spd, horiz_speed(app));
            } else if (prev_ground && app.qm_state.jumped) {
                bhop_count++;
                min_hop_spd = std::min(min_hop_spd, horiz_speed(app));
            }
            if (!app.player_char.on_ground) was_air = true;
        }
        if (real_values()) {
            const float sprint = app.qm_params.sprint_speed;
            CHECK_F(bhop_count >= 3 && min_hop_spd > sprint - 0.05f && min_hop_spd < sj_spd && has_toast(app, "BHOP"),
                    "3 consecutive bhops lose speed, but not below sprint speed (hops=%d, min_hop_speed=%.2f m/s)",
                    bhop_count, min_hop_spd);
        } else {
            CHECK_F(bhop_count >= 3 && min_hop_spd >= 11.0f && has_toast(app, "BHOP"),
                    "3 consecutive bhops preserve momentum without friction loss (hops=%d, min_hop_speed=%.2f m/s)",
                    bhop_count, min_hop_spd);
        }
    }

    // (b) High-speed edge-slide off Zone 2 terrace sheer drop (X=6.6, Y=113 -> off Y=124.0, Z=4.4 -> 0)
    {
        reset_for_apex_test(app, apex_world({6.6f, 113.0f, 4.45f}), 0.0f);
        // Sprint toward north edge Y=124 until ~2.5m before the drop
        for (int i = 0; i < 160 && apex_local(app.player_char.feet_pos).y < 121.5f; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.sprint_held  = true;
            step_and_track(app, in, dt);
        }
        // Start crouch-slide 2.5m before edge and slide cleanly off Y=124.0 at >10 m/s
        bool left_edge_airborne = false;
        float vz_at_departure   = -99.0f;
        float spd_at_departure  = 0.0f;
        for (int i = 0; i < 120; ++i) {
            InputFrame in{};
            in.move_forward   = 1.0f;
            in.crouch_held    = true;
            in.crouch_pressed = (i == 0);
            const bool prev_g = app.player_char.on_ground;
            step_and_track(app, in, dt);
            if (prev_g && !app.player_char.on_ground && apex_local(app.player_char.feet_pos).y > 123.5f) {
                left_edge_airborne = true;
                vz_at_departure    = app.player_char.velocity.z;
                spd_at_departure   = horiz_speed(app);
                break;
            }
        }
        CHECK_F(left_edge_airborne && vz_at_departure > -1.2f && spd_at_departure > (real_values() ? 7.0f : 9.5f) &&
                    app.player_char.feet_pos.z > (real_values() ? 4.1f : 4.2f),
                "High-speed edge-slide launches cleanly airborne without Jolt floor-stick yank (vz=%.2f, hspd=%.2f, z=%.2f)",
                vz_at_departure, spd_at_departure, app.player_char.feet_pos.z);
    }
}

void test_wall_climbing_and_mantling(SandboxApp& app) {
    std::printf("\n--- 1.4 Wall Climbing & Mantling (Zone 1: 1.0, 1.6, 2.2, 2.8m + 3.6m limit) ---\n");
    const float dt = 1.0f / 120.0f;
    const auto& walls = app.gym.apex_playground.climb_walls;
    CHECK(walls.size() == 5, "Zone 1 exposes 4 climbable walls + 1 over-limit 3.6m wall");

    for (const auto& w : walls) {
        reset_for_apex_test(app, w.approach_pos, 0.0f);
        bool saw_climb  = false;
        bool saw_mantle = false;
        bool saw_finish = false;
        float peak_z    = app.player_char.feet_pos.z;

        for (int i = 0; i < 240; ++i) {
            InputFrame in{};
            if (!saw_finish) {
                in.move_forward = 1.0f;
                in.sprint_held  = true;
            }
            step_and_track(app, in, dt);
            if (app.apex_traversal.is_climbing()) saw_climb = true;
            if (app.apex_traversal.is_mantling()) saw_mantle = true;
            if (app.last_traversal_result.landed_on_top) saw_finish = true;
            peak_z = std::max(peak_z, app.player_char.feet_pos.z);
            if (saw_finish && i > 20 && app.player_char.on_ground && std::fabs(app.player_char.feet_pos.z - w.height_m) < 0.1f) {
                // Step a few idle ticks to confirm stable standing on top without clipping
                for (int k = 0; k < 15; ++k) {
                    InputFrame idle{};
                    step_and_track(app, idle, dt);
                }
                break;
            }
        }

        if (w.within_climb_limit || real_values()) { // the game reaches 4.57 m
            const Vec3 p = app.player_char.feet_pos;
            const bool on_top = saw_finish && app.player_char.on_ground &&
                                std::fabs(p.z - w.height_m) < 0.08f &&
                                p.x > w.lip_center.x + 0.25f &&
                                std::fabs(p.y - w.top_center.y) < 1.5f;
            CHECK_F(saw_climb && saw_mantle && on_top && is_finite_state(app),
                    "Zone 1 %.1fm wall climbs & mantles cleanly onto top (pos=(%.2f, %.2f, %.2f), ground=%d)",
                    w.height_m, p.x, p.y, p.z, app.player_char.on_ground ? 1 : 0);
        } else {
            CHECK_F(!saw_climb && !saw_mantle && !saw_finish && peak_z < 2.2f,
                    "Zone 1 %.1fm over-limit wall rejects false mantle (climb=%d, mantle=%d, peak_z=%.2f)",
                    w.height_m, saw_climb ? 1 : 0, saw_mantle ? 1 : 0, peak_z);
        }
    }
}

// Climbing a wall that is too tall for a mantle from where the player is
struct TallClimb {
    bool  climbed = false, ledge_climb = false, on_top = false, bounced = false, reclimbed = false, wrong_way = false;
    float peak_z = 0.0f, first_z = 0.0f, climb_sec = 0.0f, side = 0.0f, max_up = 0.0f;
    Vec3  after{};   // velocity on the tick after the climb ended
};

// `act` changes the input `act_after` seconds into the climb: 'j' jump, 's' back, 'c' crouch, 'l' look away, 'd' strafe,
// 'r' release everything, 'b' second jump press before the climb starts, 'n' never jump
TallClimb run_tall_climb(SandboxApp& app, int wall, int hz, float view_deg, char act = 0, float act_after = 0.15f) {
    const auto& w  = app.gym.apex_playground.tall_climb_walls[wall];
    const float dt = 1.0f / static_cast<float>(hz);
    reset_for_apex_test(app, w.approach_pos + apex_direction({view_deg != 0.0f ? 1.5f : 0.0f, view_deg != 0.0f ? 1.5f : 1.0f, 0.0f}),
                        view_deg * kDegToRad);
    app.physics_tick_hz = hz;
    TallClimb r{};
    bool was = false, acted = false, ended = false;
    float start_x = 0.0f;
    for (int i = 0; i < hz * 4; ++i) {
        const float t = static_cast<float>(i) * dt;
        InputFrame in{};
        in.move_forward = 1.0f;
        in.sprint_held  = true;
        if (act != 'n' && i == hz / 5) in.jump_pressed = in.jump_held = true;
        if (act == 'b' && !acted && t > 0.26f) { in.jump_pressed = in.jump_held = true; acted = true; }
        if (r.climbed && r.climb_sec >= act_after) {
            if ((act == 'j' || act == 'k') && !acted) in.jump_pressed = in.jump_held = true;
            if (act == 'k') in.move_forward = 0.0f;
            if (act == 's') in.move_forward = -1.0f;
            if (act == 'r') in.move_forward = 0.0f;
            if (act == 'c') in.crouch_held = in.crouch_pressed = true;
            if (act == 'l') app.cam_yaw_rad = kApexYaw + 90.0f * kDegToRad;
            if (act != 'b') acted = true;
        }
        if (act == 'd') in.move_right = 1.0f;
        if (act == 'j' && ended) in.move_forward = 0.0f;
        step_and_track(app, in, dt);
        const Vec3 p   = apex_local(app.player_char.feet_pos);
        const bool now = app.apex_traversal.is_wall_climbing();
        if (app.apex_traversal.is_climbing() && !now) r.ledge_climb = true;
        if (now && !was) {
            if (r.climbed) r.reclimbed = true;
            else { r.climbed = true; r.first_z = p.z; start_x = p.x; }
        }
        if (now) {
            r.climb_sec += dt;
            r.max_up = std::max(r.max_up, app.qm_state.vel[2]);
            r.side   = p.x - start_x;
            if (!app.apex_traversal.is_climbing() || !app.apex_traversal.is_active()) r.wrong_way = true;
        }
        if (was && !now && !ended) {
            ended   = true;
            r.after = {-app.qm_state.vel[1], app.qm_state.vel[0], app.qm_state.vel[2]};
        }
        // the one-tick flag can be gone by the end of a frame
        if (app.qm_state.wall_bounce_timer > 0.0f || has_toast(app, "WALL BOUNCE")) r.bounced = true;
        r.peak_z = std::max(r.peak_z, p.z);
        was = now;
        if (!is_finite_state(app)) r.wrong_way = true;
        if (app.player_char.on_ground && p.z > w.height_m - 0.1f) { r.on_top = true; break; }
        if (ended && app.player_char.on_ground && t > 0.5f) break;
    }
    app.physics_tick_hz = 120;
    return r;
}

void test_tall_wall_climb(SandboxApp& app) {
    std::printf("\n--- 1.4b Climbing walls with no ledge in reach (5.2m and 7.5m) ---\n");
    const float u = 0.0254f;
    float peak240 = run_tall_climb(app, 1, 240, 0.0f).peak_z;
    for (int hz : {30, 60, 120, 240}) {
        TallClimb a = run_tall_climb(app, 1, hz, 0.0f);
        CHECK_F(a.climbed && !a.on_top && !a.reclimbed && !a.wrong_way && a.first_z < 60.0f * u,
                "%d Hz: a jump at the 7.5m wall climbs once, then falls (start %.2f m, %.2f s)", hz, a.first_z, a.climb_sec);
        CHECK_F(a.peak_z > 170.0f * u && a.peak_z < 200.0f * u && std::fabs(a.peak_z - peak240) < 0.12f,
                "%d Hz: it tops out at %.2f m (240 Hz: %.2f m)", hz, a.peak_z, peak240);
        CHECK_F(a.max_up > 90.0f * u && a.max_up <= 201.0f * u, "%d Hz: climb speed stays under 200 u/s (%.0f)", hz, a.max_up / u);
        a = run_tall_climb(app, 0, hz, 0.0f);
        CHECK_F((a.climbed || a.ledge_climb) && a.on_top, "%d Hz: the 5.2m wall ends in a mantle onto the top (peak %.2f m)", hz, a.peak_z);
        a = run_tall_climb(app, 1, hz, 0.0f, 'n');
        CHECK_F(!a.climbed && a.peak_z < 0.2f, "%d Hz: running into it without a jump stays on the ground", hz);
        a = run_tall_climb(app, 1, hz, 0.0f, 'j');
        const float tick = 750.0f / static_cast<float>(hz); // one tick of gravity, and of air control into the wall
        CHECK_F(a.climbed && a.bounced && std::fabs(-a.after.y / u - 37.6f) < 0.7f * tick + 1.0f && a.after.z > (204.9f - tick - 2.0f) * u,
                "%d Hz: Jump during a climb while pushing in barely leaves the wall (out %.0f, up %.0f u/s)", hz, -a.after.y / u, a.after.z / u);
        a = run_tall_climb(app, 1, hz, 0.0f, 'k');
        CHECK_F(a.climbed && a.bounced && !a.reclimbed && std::fabs(-a.after.y / u - 188.0f) < 2.0f && a.after.z > (204.9f - tick - 2.0f) * u,
                "%d Hz: letting go of forward first is the full wall bounce (out %.0f, up %.0f u/s)", hz, -a.after.y / u, a.after.z / u);
        a = run_tall_climb(app, 1, hz, 0.0f, 'b');
        CHECK_F(!a.bounced && a.climbed, "%d Hz: a second jump while still rising fast does nothing", hz);
        a = run_tall_climb(app, 1, hz, 0.0f, 's');
        const TallClimb c = run_tall_climb(app, 1, hz, 0.0f, 'c');
        const TallClimb l = run_tall_climb(app, 1, hz, 0.0f, 'l');
        CHECK_F(a.climbed && a.climb_sec < 0.32f && c.climbed && c.climb_sec < 0.25f && l.climbed && l.climb_sec < 0.25f,
                "%d Hz: back, crouch and looking away let go (%.2f, %.2f, %.2f s)", hz, a.climb_sec, c.climb_sec, l.climb_sec);
        a = run_tall_climb(app, 1, hz, 0.0f, 'r');
        CHECK_F(a.climbed && !a.reclimbed && a.climb_sec < 1.3f, "%d Hz: letting go of the stick slides off (%.2f s)", hz, a.climb_sec);
        a = run_tall_climb(app, 1, hz, 0.0f, 'd');
        CHECK_F(a.climbed && a.side > 0.15f && a.side < 2.0f, "%d Hz: strafing moves sideways along the wall (%.2f m)", hz, a.side);
        a = run_tall_climb(app, 1, hz, 35.0f);
        const TallClimb g = run_tall_climb(app, 1, hz, 55.0f);
        CHECK_F(a.climbed && !g.climbed, "%d Hz: a 35 degree view climbs (%d), a 55 degree view does not (%d)", hz, a.climbed, g.climbed);
    }
}

void test_ledge_boost_and_mantle_jump(SandboxApp& app) {
    std::printf("\n--- 1.5 Ledge Boost (7.5m gap) & Mantle Jump (Zone 2) ---\n");
    const float dt = 1.0f / 120.0f;

    // (a) Ledge Boost (QT_BOOST) on Zone 2 Lane 0 (1.4m climb, 7.5m gap)
    {
        const auto& lane0 = app.gym.apex_playground.superglide_lanes[0];
        reset_for_apex_test(app, lane0.approach_pos, 0.0f);
        bool fired_boost  = false;
        float launch_spd  = 0.0f;
        float lurch_after = 0.0f;
        bool cleared_gap  = false;

        for (int i = 0; i < 360; ++i) {
            InputFrame in{};
            in.move_forward = fired_boost ? 0.0f : 1.0f;
            in.sprint_held  = true;
            if (!fired_boost && app.apex_traversal.in_superglide_window()) {
                in.boost_pressed = true;
            }
            step_and_track(app, in, dt);
            if (!fired_boost && app.last_traversal_result.technique == TraversalTechnique::LedgeBoost) {
                fired_boost = true;
                launch_spd  = app.last_traversal_result.launch_speed_mps;
                lurch_after = app.qm_state.tap_strafe_timer;
            }
            if (fired_boost && app.player_char.on_ground &&
                app.player_char.feet_pos.x >= lane0.landing_front.x - 0.1f &&
                app.player_char.feet_pos.z >= lane0.landing_front.z - 0.15f) {
                cleared_gap = true;
                break;
            }
        }
        CHECK_F(fired_boost && launch_spd >= 9.5f && lurch_after > 0.25f && cleared_gap && has_toast(app, "LEDGE BOOST"),
                "Zone 2 Ledge Boost fires QT_BOOST (%.2f m/s, lurch=%.2fs) and clears 7.5m gap (land=(%.2f, %.2f, %.2f))",
                launch_spd, lurch_after, app.player_char.feet_pos.x, app.player_char.feet_pos.y, app.player_char.feet_pos.z);
    }

    // (b) Mantle Jump. The game's is a jump on the way forward, at sprint speed and with full jump height
    if (real_values()) {
        const auto& spawn = app.gym.apex_playground.zone2_mantle_jump_spawn;
        for (const char act : {'j', 'k', 'r', 'f', 'i'}) {
            reset_for_apex_test(app, spawn.position, spawn.yaw_rad - kApexYaw, spawn.pitch_rad);
            TraversalStepResult r{};
            float lurch = 0.0f, up_z = 0.0f;
            bool  acted = false, ended = false, jump_off = false;
            for (int i = 0; i < 480 && !ended; ++i) {
                InputFrame in{};
                in.move_forward = 1.0f;
                in.sprint_held  = true;
                const auto& q = app.apex_traversal.qt_state();
                const bool past_climb = q.active && q.elapsed > q.climb_sec + 0.02;
                if (act == 'j' && app.apex_traversal.is_mantling()) { in.jump_pressed = in.jump_held = true; acted = true; }
                if (past_climb && act == 'k') { in.move_forward = 0.0f; in.jump_pressed = in.jump_held = !acted; acted = true; }
                if (past_climb && act == 'r') { in.move_forward = 0.0f; acted = true; }
                if (act == 'i' && app.apex_traversal.is_mantling()) { in.move_forward = 0.0f; acted = true; }
                step_and_track(app, in, dt);
                r = app.last_traversal_result;
                if (r.handoff_to_qm) {
                    ended    = true;
                    lurch    = app.qm_state.tap_strafe_timer;
                    up_z     = app.qm_state.vel[2];
                    jump_off = r.technique == TraversalTechnique::MantleJump;
                }
            }
            const float out = horiz_speed(app), u = 0.0254f;
            if (act == 'j') CHECK_F(ended && jump_off && std::fabs(out - 260.0f * u) < 0.05f && up_z > 280.0f * u && lurch > 0.45f && has_toast(app, "MANTLE JUMP"),
                                    "Mantle jump: sprint speed and a full jump, opens the lurch window (%.0f out, %.0f up, lurch %.2f s)", out / u, up_z / u, lurch);
            if (act == 'k') CHECK_F(ended && !jump_off && std::fabs(out - 188.0f * u) < 4.0f * u && up_z > 230.0f * u && lurch == 0.0f,
                                    "Jump without pushing in kicks off the wall (%.0f out, %.0f up)", out / u, up_z / u);
            if (act == 'r') CHECK_F(ended && !r.landed_on_top && out < 0.1f, "Letting go early in a mantle drops off (%.2f m/s)", out);
            if (act == 'f') CHECK_F(ended && r.landed_on_top && std::fabs(out - 260.0f * u) < 0.05f, "A finished mantle leaves at sprint speed (%.0f u/s)", out / u);
            if (act == 'i') CHECK_F(ended && r.landed_on_top && out < 0.01f, "Without input it ends standing still (%.2f m/s)", out);
        }
    } else
    // Original port: Mantle Jump in Zone 2 Mantle Jump Shaft (cancel via S + jump within mantle_jump_window_sec)
    {
        const auto& spawn = app.gym.apex_playground.zone2_mantle_jump_spawn;
        reset_for_apex_test(app, spawn.position, spawn.yaw_rad - kApexYaw, spawn.pitch_rad);
        bool cancelled     = false;
        bool jumped_mantle = false;
        float mj_vz        = 0.0f;
        float mj_vx        = 0.0f;
        float mj_lurch     = 0.0f;
        int ticks_since_cancel = 0;

        for (int i = 0; i < 240; ++i) {
            InputFrame in{};
            if (!cancelled) {
                in.move_forward = 1.0f;
                in.sprint_held  = true;
                if (app.apex_traversal.is_mantling()) {
                    // Cancel mantle with S (back off)
                    in.move_forward = -1.0f;
                }
            } else if (!jumped_mantle) {
                ticks_since_cancel++;
                in.move_forward = -1.0f; // Launch outward away from wall (-Y)
                if (ticks_since_cancel == 2) {
                    in.jump_held    = true;
                    in.jump_pressed = true;
                }
            }
            step_and_track(app, in, dt);
            if (!cancelled && app.last_traversal_result.qt_event == QT_CANCEL && app.apex_traversal.can_mantle_jump()) {
                cancelled = true;
            }
            if (!jumped_mantle && app.last_traversal_result.technique == TraversalTechnique::MantleJump) {
                jumped_mantle = true;
                mj_vz         = app.qm_state.vel[2];
                mj_vx         = app.qm_state.vel[0];
                mj_lurch      = app.qm_state.tap_strafe_timer;
                break;
            }
        }
        CHECK_F(cancelled && jumped_mantle && mj_vz > 8.0f && mj_vx < -9.5f &&
                    mj_lurch > 0.25f && has_toast(app, "MANTLE JUMP"),
                "Zone 2 Mantle Jump launches upward+outward & opens lurch (vx=%.2f, vz=%.2f m/s, lurch=%.2fs)",
                mj_vx, mj_vz, mj_lurch);
    }
}

void test_supergliding_modes(SandboxApp& app) {
    std::printf("\n--- 1.6 Supergliding (Strict 1-tick, Failure Grades, Practice Assist) ---\n");
    const float dt = 1.0f / 120.0f;
    const auto& lane1 = app.gym.apex_playground.superglide_lanes[1]; // 2.0m climb, 10.5m gap

    // Helper: advance from lane1 approach until inside superglide window
    auto climb_to_window = [&](float assist_ms, bool auto_sprint) -> bool {
        reset_for_apex_test(app, lane1.approach_pos, 0.0f);
        app.apex_traversal_cfg.superglide_assist_ms = assist_ms;
        app.input.bindings.auto_sprint_apex         = auto_sprint;
        for (int i = 0; i < 200; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.sprint_held  = auto_sprint;
            step_and_track(app, in, dt);
            // The game's 400 u/s need a jump from over the ledge for the 10.5m gap, not from its near edge
            if (app.apex_traversal.in_superglide_window() &&
                (!real_values() || app.apex_traversal.window_remaining_sec() < 0.05f)) return true;
        }
        return false;
    };

    // (a) Strict 1-tick Superglide (assist=0): Jump tick T, Crouch tick T+1 -> clears 10.5m gap!
    {
        const bool in_win = climb_to_window(0.0f, true);
        InputFrame t0{};
        t0.move_forward = 1.0f;
        t0.sprint_held  = true;
        t0.jump_held    = true;
        t0.jump_pressed = true;
        step_and_track(app, t0, dt);

        InputFrame t1{};
        t1.move_forward   = 1.0f;
        t1.sprint_held    = true;
        t1.crouch_held    = true;
        t1.crouch_pressed = true;
        step_and_track(app, t1, dt);

        const TraversalStepResult sg = app.last_traversal_result;
        const float launch_h = horiz_speed(app);
        const float launch_z = app.qm_state.vel[2];
        const float lurch_t  = app.qm_state.tap_strafe_timer;

        bool landed_across = false;
        for (int i = 0; i < 240; ++i) {
            InputFrame glide{};
            step_and_track(app, glide, dt);
            if (app.player_char.on_ground &&
                app.player_char.feet_pos.x >= lane1.landing_front.x - 0.1f &&
                app.player_char.feet_pos.z >= lane1.landing_front.z - 0.15f) {
                landed_across = true;
                break;
            }
        }
        CHECK_F(in_win && sg.qt_event == QT_SUPERGLIDE && sg.sg_grade == SuperglideGrade::HitStrict &&
                    (real_values() ? std::fabs(launch_h - 400.0f * 0.0254f) < 0.05f && launch_z > 6.9f && launch_z < 7.4f
                                   : launch_h >= 12.6f && launch_h <= 13.4f && launch_z >= 3.6f && launch_z <= 4.2f) &&
                    lurch_t > 0.30f && landed_across && has_toast(app, "SUPERGLIDE"),
                "Strict 1-tick superglide fires HitStrict (h=%.2f, z=%.2f m/s, delta=+%.2f ms, lurch=%.2fs) & clears 10.5m gap",
                launch_h, launch_z, sg.sg_delta_ms, lurch_t);
    }

    // (b) Early Crouch -> EarlyCrouch with negative sg_delta_ms
    {
        climb_to_window(0.0f, true);
        InputFrame cr{};
        cr.move_forward   = 1.0f;
        cr.sprint_held    = true;
        cr.crouch_held    = true;
        cr.crouch_pressed = true;
        step_and_track(app, cr, dt);
        const TraversalStepResult r = app.last_traversal_result;
        CHECK_F(r.qt_event != QT_SUPERGLIDE && r.sg_grade == SuperglideGrade::EarlyCrouch && r.sg_delta_ms < 0.0f,
                "Early crouch fails authentically (grade=%s, delta=%.2f ms)",
                superglide_grade_name(r.sg_grade), r.sg_delta_ms);
    }

    // (c) Late Crouch (3 ticks = 25 ms late with assist=0) -> LateCrouch with positive sg_delta_ms
    {
        climb_to_window(0.0f, true);
        InputFrame jmp{};
        jmp.move_forward = 1.0f;
        jmp.sprint_held  = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        for (int k = 0; k < 2; ++k) {
            InputFrame wait{};
            wait.move_forward = 1.0f;
            wait.sprint_held  = true;
            step_and_track(app, wait, dt);
        }
        InputFrame cr{};
        cr.move_forward   = 1.0f;
        cr.sprint_held    = true;
        cr.crouch_pressed = true;
        step_and_track(app, cr, dt);
        const TraversalStepResult r = app.last_traversal_result;
        CHECK_F(r.qt_event != QT_SUPERGLIDE && r.sg_grade == SuperglideGrade::LateCrouch && r.sg_delta_ms > 20.0f,
                "Late crouch fails authentically (grade=%s, delta=+%.2f ms)",
                superglide_grade_name(r.sg_grade), r.sg_delta_ms);
    }

    // (d) Same-Tick Jump+Crouch (jump_before_crouch_this_frame = false) -> SameTick
    {
        climb_to_window(0.0f, true);
        InputFrame both{};
        both.move_forward                  = 1.0f;
        both.sprint_held                   = true;
        both.jump_pressed                  = true;
        both.crouch_pressed                = true;
        both.jump_before_crouch_this_frame = false;
        step_and_track(app, both, dt);
        const TraversalStepResult r = app.last_traversal_result;
        CHECK_F(r.qt_event != QT_SUPERGLIDE && r.sg_grade == SuperglideGrade::SameTick && std::fabs(r.sg_delta_ms) < 0.01f,
                "Same-tick jump+crouch fails authentically (grade=%s, delta=%.2f ms)",
                superglide_grade_name(r.sg_grade), r.sg_delta_ms);
    }

    // (e) No Sprint -> NoSprint
    {
        climb_to_window(0.0f, false);
        InputFrame jmp{};
        jmp.move_forward = 1.0f;
        jmp.sprint_held  = false;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        const TraversalStepResult r = app.last_traversal_result;
        InputFrame cr{};
        cr.move_forward   = 1.0f;
        cr.sprint_held    = false;
        cr.crouch_pressed = true;
        step_and_track(app, cr, dt);
        CHECK_F(r.sg_grade == SuperglideGrade::NoSprint && app.last_traversal_result.qt_event != QT_SUPERGLIDE,
                "No-sprint jump fails authentically (grade=%s)", superglide_grade_name(r.sg_grade));
    }

    // (f) Practice Assist (superglide_assist_ms = 35.0f) allows 3-tick (25 ms) crouch -> HitAssisted
    {
        climb_to_window(35.0f, true);
        InputFrame jmp{};
        jmp.move_forward = 1.0f;
        jmp.sprint_held  = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        for (int k = 0; k < 2; ++k) {
            InputFrame wait{};
            wait.move_forward = 1.0f;
            wait.sprint_held  = true;
            step_and_track(app, wait, dt);
        }
        InputFrame cr{};
        cr.move_forward   = 1.0f;
        cr.sprint_held    = true;
        cr.crouch_held    = true;
        cr.crouch_pressed = true;
        step_and_track(app, cr, dt);
        const TraversalStepResult r = app.last_traversal_result;
        CHECK_F(r.qt_event == QT_SUPERGLIDE && r.sg_grade == SuperglideGrade::HitAssisted &&
                    r.sg_delta_ms >= 22.0f && r.sg_delta_ms <= 28.0f && horiz_speed(app) >= (real_values() ? 10.1f : 12.6f),
                "Practice assist (35ms) fires HitAssisted on 3-tick crouch (delta=+%.2f ms, speed=%.2f m/s)",
                r.sg_delta_ms, horiz_speed(app));
    }

    // (g) Game rules: the boost of a superglide is the slide boost, with its cooldown when that is on
    if (real_values()) {
        climb_to_window(0.0f, true);
        app.slide_boost_classic     = true;
        app.qm_state.slide_cooldown = 1.0f;
        for (int k = 0; k < 2; ++k) {
            InputFrame in{};
            in.move_forward   = 1.0f;
            in.sprint_held    = true;
            in.jump_pressed   = in.jump_held = k == 0;
            in.crouch_pressed = in.crouch_held = k == 1;
            step_and_track(app, in, dt);
        }
        const float spd = horiz_speed(app);
        app.slide_boost_classic = false;
        CHECK_F(app.last_traversal_result.sg_grade == SuperglideGrade::HitStrict && std::fabs(spd - 260.0f * 0.0254f) < 0.05f,
                "Superglide without a ready slide boost stays at sprint speed (%.2f m/s)", spd);
    }
}

void test_pathfinder_grapple(SandboxApp& app) {
    std::printf("\n--- 1.7 Pathfinder Grapple Mechanics (Zone 4) ---\n");
    const float dt = 1.0f / 120.0f;
    const auto& ap = app.gym.apex_playground;

    // (a) Range calibration on Zone 4d Range Wall (front face at Y = 138.0)
    {
        reset_for_apex_test(app, apex_world({-80.0f, 118.0f, 0.05f}), 0.0f, 0.0f); // Exact 20.0m south of Y=138.0
        InputFrame idle{};
        step_and_track(app, idle, dt);
        const int in20   = app.gr_state.preview_in_range;
        const float d20  = app.gr_state.preview_dist_m;

        reset_for_apex_test(app, apex_world({-80.0f, 113.0f, 0.05f}), 0.0f, 0.0f); // Exact 25.0m south of Y=138.0
        step_and_track(app, idle, dt);
        const int in25   = app.gr_state.preview_in_range;
        CHECK_F(in20 == 1 && std::fabs(d20 - 20.0f) < 0.25f && in25 == 0,
                "Zone 4d range calibration: 20.0m in_range=%d (dist=%.2fm), 25.0m in_range=%d",
                in20, d20, in25);
    }

    // (b) Projectile flight (50.8 m/s) vs instant_attach = 1
    {
        reset_for_apex_test(app, apex_world({-80.0f, 118.0f, 0.05f}), 0.0f, 0.0f);
        app.gr_params.instant_attach = 0;
        InputFrame fire{};
        fire.grapple_pressed = true;
        fire.grapple_held    = true;
        step_and_track(app, fire, dt);
        const bool entered_shooting = (app.gr_state.phase == GR_SHOOTING);
        float attach_time = -1.0f;
        for (int i = 1; i < 120; ++i) {
            InputFrame hold{};
            hold.grapple_held = true;
            step_and_track(app, hold, dt);
            if (gr_is_attached(&app.gr_state)) {
                attach_time = static_cast<float>(i + 1) * dt;
                break;
            }
        }
        // Instant attach comparison
        reset_for_apex_test(app, apex_world({-80.0f, 118.0f, 0.05f}), 0.0f, 0.0f);
        app.gr_params.instant_attach = 1;
        step_and_track(app, fire, dt);
        const bool instant_ok = gr_is_attached(&app.gr_state);
        CHECK_F(entered_shooting && attach_time >= 0.36f && attach_time <= 0.43f && instant_ok,
                "Projectile flight attaches after real travel time (%.3fs at 50.8 m/s for 20m) vs instant_attach=%d",
                attach_time, instant_ok ? 1 : 0);
    }

    // (c) Timed Grapple-Jump on Zone 4a flat ground strip (Early vs Perfect over 4.0m hurdle)
    {
        // Early jump (during GR_SHOOTING -> 0.4x Z damping on attach, fails 4.0m hurdle at Y=132)
        reset_for_apex_test(app, ap.zone4a_grapple_jump_spawn.position, 0.0f, 0.0f);
        aim_at(app, ap.grapple_strip_curb_20m);
        float early_peak_z = 0.0f;
        float early_max_x  = ap.zone4a_grapple_jump_spawn.position.x;
        gr_jump_grade_t early_grade = GR_JUMP_NONE;
        for (int i = 0; i < 240; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            if (i == 0) in.grapple_pressed = true;
            // Jump ~0.25s into ~0.39s projectile flight (pre-attach!)
            if (i == 30) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            step_and_track(app, in, dt);
            if (app.gr_state.last_jump_grade != GR_JUMP_NONE) early_grade = app.gr_state.last_jump_grade;
            early_peak_z = std::max(early_peak_z, app.player_char.feet_pos.z);
            early_max_x  = std::max(early_max_x, app.player_char.feet_pos.x);
        }

        // Jump about 40 ms after contact. Only Classic adds the hurdle boost.
        reset_for_apex_test(app, ap.zone4a_grapple_jump_spawn.position, 0.0f, 0.0f);
        aim_at(app, ap.grapple_strip_curb_20m);
        float perf_peak_z = 0.0f;
        float perf_max_x  = ap.zone4a_grapple_jump_spawn.position.x;
        gr_jump_grade_t perf_grade = GR_JUMP_NONE;
        int ticks_attached = -1;
        for (int i = 0; i < 260; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            if (i == 0) in.grapple_pressed = true;
            if (gr_is_attached(&app.gr_state)) {
                ticks_attached++;
                // Press jump +40ms (5 ticks at 120 Hz) after attach
                if (ticks_attached == 5) {
                    in.jump_held    = true;
                    in.jump_pressed = true;
                }
                // Look up about 32 degrees after the jump in both profiles.
                if (ticks_attached >= 6) {
                    app.cam_pitch_rad = 32.0f * kDegToRad;
                }
            }
            step_and_track(app, in, dt);
            if (app.gr_state.last_jump_grade != GR_JUMP_NONE) perf_grade = app.gr_state.last_jump_grade;
            perf_peak_z = std::max(perf_peak_z, app.player_char.feet_pos.z);
            perf_max_x  = std::max(perf_max_x, app.player_char.feet_pos.x);
        }
        CHECK_F(early_grade == GR_JUMP_EARLY && early_peak_z < 3.9f && early_max_x < ap.grapple_strip_hurdle_top.x + 0.5f,
                "Zone 4a Early grapple-jump gets EARLY grade & fails 4.0m hurdle (peak_z=%.2fm, max_x=%.2fm)",
                early_peak_z, early_max_x);
        if (real_values()) {
            CHECK_F(perf_grade == GR_JUMP_PERFECT && perf_peak_z > early_peak_z + 0.5f &&
                        perf_peak_z < 4.0f && has_toast(app, "GRAPPLE JUMP"),
                    "Timed R5 jump beats early jump without the classic hurdle boost (%.2fm vs %.2fm)", perf_peak_z, early_peak_z);
        } else CHECK_F(perf_grade == GR_JUMP_PERFECT && perf_peak_z > 4.2f && perf_max_x > ap.grapple_strip_hurdle_top.x + 2.0f && has_toast(app, "GRAPPLE JUMP"),
                "Zone 4a Perfect grapple-jump (+40ms) fires GR_JUMP_PERFECT & clears 4.0m hurdle (peak_z=%.2fm, max_x=%.2fm)",
                perf_peak_z, perf_max_x);
    }

    // (d) Zone 4b pillar steering and speed retained through an angle break
    //     + (e) Grapple-to-slide high-speed landing (> 20 m/s preserved, no clamp to 17 m/s!)
    {
        reset_for_apex_test(app, ap.zone4b_slingshot_spawn.position, ap.zone4b_slingshot_spawn.yaw_rad - kApexYaw, 0.0f);
        const Vec3 pillar = ap.slingshot_pillars[0]; // (-100, 190, 7.5), 18m east
        aim_at(app, pillar);
        // Aim slightly right edge of pillar to slingshot cleanly past its south face
        app.cam_yaw_rad -= 0.01f;

        bool saw_swing       = false;
        bool detached_angle  = false;
        float peak_tan_spd   = 0.0f;
        float expected_ratio = 1.0f;
        float vel_before_det = 0.0f;
        float vel_after_det  = 0.0f;
        int ticks_attached   = -1;

        for (int i = 0; i < 360; ++i) {
            InputFrame in{};
            if (i == 0) in.grapple_pressed = true;
            if (gr_is_attached(&app.gr_state)) {
                ticks_attached++;
                if (ticks_attached == 4) {
                    in.jump_held    = true;
                    in.jump_pressed = true;
                }
                // Steer right around the pillar & look ~55 deg right of anchor to enter SWINGING
                const Vec3 eye = app.eye_position();
                const Vec3 to_a{pillar.x - eye.x, pillar.y - eye.y, 0.0f};
                const float anchor_yaw = std::atan2(-to_a.x, to_a.y);
                if (ticks_attached < 95) {
                    in.move_right     = 1.0f;
                    app.cam_yaw_rad   = anchor_yaw - 55.0f * kDegToRad;
                    app.cam_pitch_rad = 0.08f;
                } else {
                    // Release strafe & flick past break_angle_deg (> 110 deg) to trigger clean GR_DETACH_ANGLE!
                    in.move_right     = 0.0f;
                    vel_before_det = horiz_speed(app);
                    float speed = std::hypot(vel_before_det, app.qm_state.vel[2]);
                    if (real_values() && speed > 460 * 0.0254f)
                        expected_ratio = std::max(460 * 0.0254f, speed - 300 * 0.0254f) / speed;
                    app.cam_yaw_rad   = anchor_yaw - 125.0f * kDegToRad;
                    app.cam_pitch_rad = 0.0f;
                }
            }
            step_and_track(app, in, dt);
            if (app.gr_state.phase == GR_SWINGING || app.gr_state.slingshot_active) {
                saw_swing = true;
            }
            peak_tan_spd = std::max(peak_tan_spd, horiz_speed(app));
            if (app.gr_state.just_detached && app.gr_state.last_detach_reason == GR_DETACH_ANGLE) {
                detached_angle = true;
                vel_after_det  = horiz_speed(app);
                break;
            }
        }
        const float preserve_ratio = (vel_before_det > 1.0f) ? (vel_after_det / vel_before_det) : 0.0f;
        CHECK_F(saw_swing && (real_values() ? peak_tan_spd > 12 && peak_tan_spd < 13 : peak_tan_spd > 18.0f) && detached_angle &&
                    std::fabs(preserve_ratio - expected_ratio) <= 0.02f && has_toast(app, "SLINGSHOT"),
                "Zone 4b slingshot (peak=%.2f) & angle-detaches with expected retention (%.2f -> %.2f m/s, %.1f%%)",
                peak_tan_spd, vel_before_det, vel_after_det, preserve_ratio * 100.0f);

        // (e) Continue flight from slingshot -> hold crouch through landing (>20 m/s preserved, no 17 m/s clamp!)
        // Ensure airborne speed is > 20 m/s to strictly test the over-cap slide landing contract
        if (horiz_speed(app) < 21.0f) {
            const float cur_h = std::max(0.1f, horiz_speed(app));
            app.qm_state.vel[0] = (app.qm_state.vel[0] / cur_h) * 22.0f;
            app.qm_state.vel[1] = (app.qm_state.vel[1] / cur_h) * 22.0f;
        }
        bool landed_sliding = false;
        float speed_on_slide_land = 0.0f;
        for (int i = 0; i < 300; ++i) {
            InputFrame in{};
            in.crouch_held = true;
            step_and_track(app, in, dt);
            if (app.player_char.on_ground && app.qm_state.sliding != 0) {
                landed_sliding      = true;
                speed_on_slide_land = horiz_speed(app);
                break;
            }
        }
        CHECK_F(landed_sliding && speed_on_slide_land > 19.5f,
                "Grapple-to-slide landing preserves >20 m/s over-cap speed without 17 m/s clamp (land_slide=%.2f m/s)",
                speed_on_slide_land);
    }

    // (f) Grapple-jump -> crouch-cancel -> immediate 90 deg tap-strafe
    {
        reset_for_apex_test(app, ap.zone4a_grapple_jump_spawn.position, 0.0f, 0.0f);
        aim_at(app, ap.grapple_strip_curb_20m);
        int ticks_attached = -1;
        bool did_gj = false;
        bool did_cancel = false;
        float hdg_at_cancel = 0.0f;
        float spd_at_cancel = 0.0f;
        int lurches = 0;
        int cancel_age = 0;

        for (int i = 0; i < 180; ++i) {
            InputFrame in{};
            // A release before the delayed pull needs running momentum to redirect.
            if (real_values() && !did_cancel) in.move_forward = 1.0f;
            if (i == 0) in.grapple_pressed = true;
            if (gr_is_attached(&app.gr_state)) {
                ticks_attached++;
                if (ticks_attached == 4) {
                    in.jump_held    = true;
                    in.jump_pressed = true;
                } else if (ticks_attached == 12) {
                    in.crouch_held    = true;
                    in.crouch_pressed = true;
                }
            } else if (did_cancel) {
                cancel_age++;
                if (cancel_age <= 26) {
                    const float frac = std::min(1.0f, static_cast<float>(cancel_age) / 14.0f);
                    app.cam_yaw_rad  = kApexYaw + frac * (kPi * 0.5f); // Crisp 90 deg flick during plateau
                    if (cancel_age % 2 == 1) {
                        in.tap_strafe_w_pulses = 1;
                    }
                } else {
                    break;
                }
            }
            step_and_track(app, in, dt);
            if (app.gr_state.grapple_jumped) did_gj = true;
            if (!did_cancel && app.gr_state.just_detached && app.gr_state.last_detach_reason == GR_DETACH_CROUCH) {
                did_cancel    = true;
                hdg_at_cancel = vel_heading_deg(app.qm_state.vel);
                spd_at_cancel = horiz_speed(app);
            }
            if (did_cancel && app.qm_state.tap_strafed) lurches++;
        }
        const float turn = shortest_angle_deg(hdg_at_cancel, vel_heading_deg(app.qm_state.vel));
        CHECK_F(did_gj && did_cancel && lurches >= 4 && turn >= 80.0f && horiz_speed(app) >= spd_at_cancel * 0.75f,
                "Grapple-jump -> crouch-cancel -> 90 deg tap-strafe works seamlessly (turn=%.1f deg, spd %.2f -> %.2f, lurches=%d)",
                turn, spd_at_cancel, horiz_speed(app), lurches);
    }

    // (g) Vertical grapple detach near a ledge activates post_detach_mantle_timer (0.25s) and auto-mantles!
    {
        // Stand west of Zone 1 2.8m climb wall and grapple vertically toward top
        const auto& w28 = ap.climb_walls[3]; // 2.8m wall
        reset_for_apex_test(app, {w28.lip_center.x - 3.5f, w28.lip_center.y, 0.05f}, 0.0f, 0.0f);
        app.gr_params.instant_attach = 1;
        aim_at(app, {w28.lip_center.x + 0.02f, w28.lip_center.y, w28.lip_center.z - 0.15f});

        bool detached_near_lip = false;
        bool saw_post_timer    = false;
        bool auto_mantled      = false;
        bool landed_on_ledge   = false;
        for (int i = 0; i < 240; ++i) {
            InputFrame in{};
            if (i == 0) {
                in.grapple_pressed = true;
                in.grapple_held    = true;
            }
            // Note: NO forward/jump input after detach -> purely tests post_detach_mantle_timer auto-mantle!
            if (gr_is_attached(&app.gr_state)) {
                const float dist_lip = std::hypot(w28.lip_center.x - app.player_char.feet_pos.x,
                                                  w28.lip_center.y - app.player_char.feet_pos.y);
                if (dist_lip < 0.80f && app.player_char.feet_pos.z > 0.6f) {
                    in.crouch_pressed = true;
                }
            }
            step_and_track(app, in, dt);
            if (app.gr_state.just_detached) detached_near_lip = true;
            if (app.gr_state.post_detach_mantle_timer > 0.0f) saw_post_timer = true;
            if (detached_near_lip && app.apex_traversal.is_active()) auto_mantled = true;
            if (auto_mantled && app.last_traversal_result.landed_on_top) {
                landed_on_ledge = true;
                break;
            }
        }
        CHECK_F(detached_near_lip && saw_post_timer && auto_mantled && landed_on_ledge &&
                    std::fabs(app.player_char.feet_pos.z - w28.height_m) < 0.12f,
                "Vertical grapple detach near ledge activates post_detach_mantle_timer & auto-mantles cleanly (z=%.2f)",
                app.player_char.feet_pos.z);
    }
}

void test_course_bookmark_history_and_badges(SandboxApp& app) {
    std::printf("\n--- 1.8 Practice Mode, ApexCourse, Bookmark, InputHistory & Badges ---\n");
    const float dt = 1.0f / 120.0f;

    // (a) ApexCourse checkpoint ordering, splits, timer & finish
    {
        app.enter_apex_playground(true);
        const auto& cps = app.apex_course.checkpoints();
        CHECK(cps.size() == 8 && app.apex_course.total_checkpoints == 7,
              "ApexCourse initializes with Start Gate + 7 ordered checkpoints");

        // Out-of-order checkpoint before crossing Start Gate must not start/skip
        app.physics.teleport_player(cps[3].center + Vec3{0, 0, 0.05f});
        app.player_char = app.physics.query_character_state();
        app.step_frame(InputFrame{}, dt);
        CHECK(!app.apex_course.active && app.apex_course.current_checkpoint == 0,
              "Out-of-order checkpoint does not start or skip ApexCourse");

        // Cross Start Gate (0) then checkpoints 1..7 in order with realistic travel time between gates
        bool all_splits_monotonic = true;
        float prev_split = 0.0f;
        for (size_t idx = 0; idx < cps.size(); ++idx) {
            app.physics.teleport_player(cps[idx].center + Vec3{0, 0, 0.05f});
            app.player_char = app.physics.query_character_state();
            // Step 12 ticks (0.10s) inside each stage
            for (int k = 0; k < 12; ++k) {
                step_and_track(app, InputFrame{}, dt);
            }
            if (idx + 1 < cps.size()) {
                Vec3 reset{};
                float yaw = 0, pitch = 0;
                app.apex_course.get_reset_transform(reset, yaw, pitch);
                const Vec3 expected = idx == 0 ? app.gym.apex_playground.zone5_course_spawn.position
                                               : cps[idx].center + Vec3{0, 0, 0.05f};
                const float heading = idx == 2 ? -kPi : (idx == 5 ? 0.0f : -0.5f * kPi);
                CHECK(length(reset - expected) < 0.001f && std::fabs(yaw - heading) < 0.001f,
                      "Quick reset faces along the rotated course at the last cleared gate");
            }
            if (idx == 0) {
                CHECK(app.apex_course.active && app.apex_course.current_checkpoint == 1,
                      "Crossing Start Gate starts ApexCourse run timer");
            } else if (idx < cps.size() - 1) {
                const float sp = app.apex_course.split_times_sec[idx - 1];
                if (!(sp > prev_split)) all_splits_monotonic = false;
                prev_split = sp;
            }
        }
        CHECK_F(app.apex_course.finished && !app.apex_course.active && app.apex_course.best_time_sec > 0.5f &&
                    all_splits_monotonic && has_toast(app, "COURSE FINISH"),
                "ApexCourse completes all 7 checkpoints in order with monotonic splits (run=%.2fs, best=%.2fs)",
                app.apex_course.run_time_sec, app.apex_course.best_time_sec);
    }

    // (b) Bookmark save (J) + Quick Reset (R) restores exact transform & zeroes velocity
    {
        const Vec3 bm_pos = apex_world({-45.0f, 114.0f, 0.05f});
        reset_for_apex_test(app, bm_pos, 0.75f, -0.15f);
        const Vec3 saved_pos   = app.player_char.feet_pos;
        const float saved_yaw  = app.cam_yaw_rad;
        const float saved_pit  = app.cam_pitch_rad;

        InputFrame save_in{};
        save_in.bookmark_save_pressed = true;
        step_and_track(app, save_in, dt);
        CHECK(app.apex_course.has_bookmark(), "Bookmark hotkey (J) saves custom practice bookmark");

        // Move away with high speed
        for (int i = 0; i < 60; ++i) {
            InputFrame mv{};
            mv.move_forward = 1.0f;
            mv.sprint_held  = true;
            step_and_track(app, mv, dt);
        }
        const float moved_dist = length(app.player_char.feet_pos - saved_pos);

        InputFrame rst_in{};
        rst_in.quick_reset_pressed = true;
        step_and_track(app, rst_in, dt);
        const float pos_err = length(app.player_char.feet_pos - saved_pos);
        const float vel_mag = length(app.player_char.velocity);
        CHECK_F(moved_dist > 2.0f && pos_err < 0.06f &&
                    std::fabs(app.cam_yaw_rad - saved_yaw) < 1e-3f &&
                    std::fabs(app.cam_pitch_rad - saved_pit) < 1e-3f &&
                    vel_mag < 0.05f && horiz_speed(app) < 0.05f,
                "Quick Reset (R) restores exact bookmark transform & zeroes velocity (err=%.4fm, vel=%.4f m/s)",
                pos_err, vel_mag);
    }

    // (c) InputHistoryBuffer records live events with timestamps & deltas via InputManager::process_event
    {
        app.input.clear_history();
        SDL_Event ev{};
        ev.type = SDL_EVENT_KEY_DOWN;
        ev.key.repeat    = false;
        ev.key.scancode  = SDL_SCANCODE_W;
        ev.key.timestamp = 1'000'000'000ULL; // 1.000 s
        app.input.process_event(ev, true, false);

        ev.key.scancode  = SDL_SCANCODE_SPACE;
        ev.key.timestamp = 1'016'000'000ULL; // 1.016 s (+16 ms)
        app.input.process_event(ev, true, false);

        ev.key.scancode  = SDL_SCANCODE_LCTRL;
        ev.key.timestamp = 1'024'000'000ULL; // 1.024 s (+8 ms)
        app.input.process_event(ev, true, false);

        SDL_Event wheel{};
        wheel.type            = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.which     = 0;
        wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        wheel.wheel.y         = 1.0f;
        wheel.wheel.timestamp = 1'040'000'000ULL; // 1.040 s (+16 ms)
        app.input.process_event(wheel, true, false);

        const auto& h = app.input.history();
        CHECK_F(h.size() == 4 &&
                    std::strcmp(h.at_oldest(0).tag, "W") == 0 &&
                    std::strcmp(h.at_oldest(1).tag, "JMP") == 0 && std::fabs(h.at_oldest(1).delta_ms - 16.0f) < 0.1f &&
                    std::strcmp(h.at_oldest(2).tag, "CRH") == 0 && std::fabs(h.at_oldest(2).delta_ms - 8.0f) < 0.1f &&
                    std::strcmp(h.at_recent(0).tag, "MWU") == 0 && std::fabs(h.at_recent(0).delta_ms - 16.0f) < 0.1f,
                "InputHistoryBuffer records live key/wheel events with exact timestamps & deltas (count=%d)", h.size());
    }

    // (d) Wall-bounce check on Zone 3 wall-bounce panel (face at X=33.2 facing -X) so all 11 badges are verified
    for (const bool easy : {false, true}) {
        if (easy && !real_values()) break; // an option of the game's rules only
        app.apex_easy_bounce = easy;
        reset_for_apex_test(app, apex_world({31.8f, 184.0f, 0.05f}), -kPi * 0.5f, 0.0f, {8.0f, 0.0f, 0.0f});
        InputFrame jmp{};
        jmp.move_forward = 1.0f;
        jmp.jump_held    = true;
        jmp.jump_pressed = true;
        step_and_track(app, jmp, dt);
        bool bounced = false;
        for (int i = 0; i < 40; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            if (real_values() && !easy) {
                // The game's bounce is a jump out of a wall climb: touch the wall, let go of forward, jump
                if (app.apex_traversal.is_climbing()) {
                    in.move_forward = 0.0f;
                    in.jump_held = in.jump_pressed = true;
                }
            } else if (apex_local(app.player_char.feet_pos).x > 32.35f) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            step_and_track(app, in, dt);
            if (app.qm_state.wall_bounced) {
                bounced = true;
                break;
            }
        }
        CHECK_F(bounced && app.qm_state.vel[1] > 4.0f && app.qm_state.vel[2] > 4.5f && has_toast(app, "WALL BOUNCE"),
                "Zone 3 wall-bounce triggers outward+upward kick%s (vy=%.2f, vz=%.2f m/s)", easy ? ", easy option" : "",
                app.qm_state.vel[1], app.qm_state.vel[2]);
        if (easy) {
            SandboxSettings s = app.capture_settings();
            CHECK_F(s.apex_easy_bounce, "Easy wall bounce is part of the saved settings (%d)", s.apex_easy_bounce ? 1 : 0);
            s.apex_easy_bounce = false;
            app.apply_settings(s, false);
            step_and_track(app, InputFrame{}, dt);
            CHECK_F(!app.apex_easy_bounce && app.qm_params.wall_bounce_facing_loss > 0.0f, "Loading settings brings the game's wall bounce back (%.2f)", app.qm_params.wall_bounce_facing_loss);
        }
    }

    // Verify all 11 required technique detection badges fired across the suite
    const char* required_badges[11] = {
        "SLIDE JUMP", "TAP STRAFE", "BHOP", "WALL BOUNCE",
        "CLIMB", "MANTLE", "LEDGE BOOST", "MANTLE JUMP",
        "SUPERGLIDE", "GRAPPLE JUMP", "SLINGSHOT",
    };
    std::string missing;
    for (const char* b : required_badges) {
        if (g_seen_toasts.find(b) == g_seen_toasts.end()) {
            if (!missing.empty()) missing += ", ";
            missing += b;
        }
    }
    CHECK_F(missing.empty(), "All 11 Apex technique detection badges verified (missing: %s)",
            missing.empty() ? "none" : missing.c_str());
}

// ============================================================================
// SECTION 2: FULL CONTINUOUS MULTI-MECHANIC CHAINING VERIFICATION
// ============================================================================
// Unbroken continuous run through Zone 5 Obstacle Course (zero teleports!):
//   downhill slide-jump -> 90 deg tap-strafe -> climb/mantle -> superglide
//   -> grapple slingshot -> high-speed landing crouch-slide -> slide-jump
//   -> tap-strafe -> wall-bounce!

void test_continuous_multi_mechanic_chain(SandboxApp& app) {
    std::printf("\n--- 2. Continuous Multi-Mechanic Chaining (Unbroken Zone 5 Run) ---\n");
    const float dt = 1.0f / 120.0f;
    const auto& ap = app.gym.apex_playground;

    reset_for_apex_test(app, ap.zone5_course_spawn.position, 0.0f, -0.06f);
    app.apex_traversal_cfg.superglide_assist_ms = 0.0f;

    enum class ChainPhase {
        DownhillSlideJump,
        TapStrafe90,
        RunToClimbWall,
        Superglide,
        FlyAndGrapple,
        SlingshotToDeck,
        LandingSlideJump,
        AirTapStrafeToWall,
        WallBounce,
        Done
    };
    ChainPhase phase = ChainPhase::DownhillSlideJump;

    bool all_finite = true;
    bool hit_slide_jump_1 = false;
    bool hit_tap_strafe_1 = false;
    bool hit_climb_mantle = false;
    bool hit_superglide   = false;
    bool hit_grapple_sl   = false;
    bool hit_high_slide   = false;
    bool hit_slide_jump_2 = false;
    bool hit_tap_strafe_2 = false;
    bool hit_wall_bounce  = false;
    float peak_chain_speed = 0.0f;
    float high_slide_speed = 0.0f;
    int phase_ticks        = 0;
    bool sg_armed_tick     = false;
    int grapple_att_ticks  = -1;

    for (int step = 0; step < 1800 && phase != ChainPhase::Done; ++step) {
        InputFrame in{};
        const Vec3 pos = apex_local(app.player_char.feet_pos); // Course-local waypoints
        const float spd = horiz_speed(app);
        peak_chain_speed = std::max(peak_chain_speed, spd);
        phase_ticks++;

        switch (phase) {
        case ChainPhase::DownhillSlideJump: {
            app.cam_yaw_rad   = kApexYaw;
            app.cam_pitch_rad = -0.06f;
            in.move_forward   = 1.0f;
            in.sprint_held    = true;
            // Slide down the 22-deg Stage 1 ramp once on slope (Y > 115)
            if (pos.y > 115.5f) {
                in.crouch_held    = true;
                in.crouch_pressed = (app.qm_state.sliding == 0);
            }
            // Slide-jump near bottom of ramp (Y > 127.0)
            if (pos.y > 127.0f && app.qm_state.sliding != 0) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            break;
        }
        case ChainPhase::TapStrafe90: {
            // Turn 90 deg right (+Y -> +X, yaw = -pi/2) around Stage 2 pillar
            const float frac = std::min(1.0f, static_cast<float>(phase_ticks) / 30.0f);
            app.cam_yaw_rad  = kApexYaw - frac * (kPi * 0.5f);
            if (phase_ticks % 3 == 1 && phase_ticks <= 30) {
                in.tap_strafe_w_pulses = 1;
            }
            if (phase_ticks >= 32) {
                phase = ChainPhase::RunToClimbWall;
                phase_ticks = 0;
            }
            break;
        }
        case ChainPhase::RunToClimbWall: {
            // Navigate smoothly onto Stage 3 deck (88.5, 143, 2.0) and into the 2.2m climb wall (Y=148)
            Vec3 wp = (pos.x < 87.0f) ? Vec3{88.5f, 142.5f, 2.0f} : Vec3{88.5f, 149.0f, 2.0f};
            const Vec3 d = apex_direction(wp - pos);
            app.cam_yaw_rad   = std::atan2(-d.x, d.y);
            app.cam_pitch_rad = 0.0f;
            in.move_forward   = 1.0f;
            in.sprint_held    = true;
            if (app.apex_traversal.is_climbing() || app.apex_traversal.is_mantling()) {
                hit_climb_mantle = true;
                phase = ChainPhase::Superglide;
                phase_ticks = 0;
                sg_armed_tick = false;
            }
            break;
        }
        case ChainPhase::Superglide: {
            app.cam_yaw_rad   = kApexYaw; // Straight +X across 10.5m chasm!
            app.cam_pitch_rad = 0.0f;
            in.move_forward   = 1.0f;
            in.sprint_held    = true;
            if (!sg_armed_tick && app.apex_traversal.in_superglide_window()) {
                in.jump_held    = true;
                in.jump_pressed = true;
                sg_armed_tick   = true;
            } else if (sg_armed_tick) {
                in.crouch_held    = true;
                in.crouch_pressed = true;
                sg_armed_tick     = false;
            }
            break;
        }
        case ChainPhase::FlyAndGrapple: {
            // Fly over Stage 3 chasm and grapple Stage 4 pillar (83.0, 181.0, 6.0) as soon as in range!
            Vec3 hook = ap.course_grapple_pillar;
            if (real_values()) hook.z = 9.6f; // use the top of the post for the higher deck
            aim_at(app, hook);
            in.move_forward = 1.0f;
            if (app.gr_state.preview_in_range && app.gr_state.phase == GR_IDLE && pos.y > 162.0f) {
                in.grapple_pressed = true;
                in.grapple_held    = true;
            }
            if (gr_is_attached(&app.gr_state)) {
                phase = ChainPhase::SlingshotToDeck;
                phase_ticks = 0;
                grapple_att_ticks = 0;
            }
            break;
        }
        case ChainPhase::SlingshotToDeck: {
            grapple_att_ticks++;
            if (grapple_att_ticks == 3) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            // Steer right (+X, toward X=88.5 deck) and swing over 4.5m wall (Y=184.5) onto elevated deck (Z=3.2m, Y=185..198)
            in.move_right = 1.0f;
            const Vec3 eye = app.eye_position();
            const Vec3 to_a{ap.course_grapple_pillar.x - eye.x, ap.course_grapple_pillar.y - eye.y, 0.0f};
            const float anchor_yaw = std::atan2(-to_a.x, to_a.y);
            app.cam_yaw_rad   = anchor_yaw - 50.0f * kDegToRad;
            app.cam_pitch_rad = 0.08f;
            if (pos.y > 185.0f && pos.z > 3.6f && spd > 14.0f) {
                // Clean angle-break slingshot release toward Stage 5 deck (+Y)!
                app.cam_yaw_rad = anchor_yaw - 125.0f * kDegToRad;
            }
            if (app.gr_state.just_detached || (!gr_is_attached(&app.gr_state) && grapple_att_ticks > 5)) {
                hit_grapple_sl = true;
                phase = ChainPhase::LandingSlideJump;
                phase_ticks = 0;
            }
            break;
        }
        case ChainPhase::LandingSlideJump: {
            // Aim down Stage 5 toward the angled wall-bounce panel (91.0, 212.0, 4.6)
            const Vec3 to_wb = ap.course_wall_bounce_panel - app.player_char.feet_pos;
            app.cam_yaw_rad   = std::atan2(-to_wb.x, to_wb.y);
            app.cam_pitch_rad = -0.04f;
            in.move_forward   = 1.0f;
            in.crouch_held    = true; // Hold crouch into landing -> high-speed crouch-slide!
            if (app.player_char.on_ground && app.qm_state.sliding != 0) {
                if (!hit_high_slide) {
                    hit_high_slide   = true;
                    high_slide_speed = spd;
                }
                // Slide for 12 ticks then slide-jump!
                if (phase_ticks > 14 && pos.y > 195.0f) {
                    in.jump_held    = true;
                    in.jump_pressed = true;
                }
            }
            break;
        }
        case ChainPhase::AirTapStrafeToWall: {
            // Immediate tap-strafe steering slightly right into angled wall-bounce panel (91.0, 212.0)
            const Vec3 to_wb = ap.course_wall_bounce_panel - app.player_char.feet_pos;
            app.cam_yaw_rad   = std::atan2(-to_wb.x, to_wb.y) - 0.35f;
            if (phase_ticks % 3 == 1 && phase_ticks <= 15) {
                in.tap_strafe_w_pulses = 1;
            }
            if (phase_ticks >= 16) {
                phase = ChainPhase::WallBounce;
                phase_ticks = 0;
            }
            break;
        }
        case ChainPhase::WallBounce: {
            const Vec3 to_wb = ap.course_wall_bounce_panel - app.player_char.feet_pos;
            app.cam_yaw_rad  = std::atan2(-to_wb.x, to_wb.y);
            in.move_forward  = 1.0f;
            // Re-jump if we landed before reaching wall, then press jump next to angled wall panel
            const float dist_wb = std::hypot(ap.course_wall_bounce_panel.x - app.player_char.feet_pos.x,
                                             ap.course_wall_bounce_panel.y - app.player_char.feet_pos.y);
            if (app.player_char.on_ground && dist_wb < 4.5f) {
                in.jump_held    = true;
                in.jump_pressed = true;
            } else if (!app.player_char.on_ground && dist_wb < 3.5f && (phase_ticks % 2 == 0)) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            break;
        }
        case ChainPhase::Done:
            break;
        }

        step_and_track(app, in, dt);
        if (!is_finite_state(app)) all_finite = false;

        // Observe phase transition events
        if (phase == ChainPhase::DownhillSlideJump && app.qm_state.slide_jumped) {
            hit_slide_jump_1 = true;
            phase = ChainPhase::TapStrafe90;
            phase_ticks = 0;
        } else if (phase == ChainPhase::TapStrafe90 && app.qm_state.tap_strafed) {
            hit_tap_strafe_1 = true;
        } else if (phase == ChainPhase::Superglide && app.last_traversal_result.qt_event == QT_SUPERGLIDE) {
            hit_superglide = true;
            phase = ChainPhase::FlyAndGrapple;
            phase_ticks = 0;
        } else if (phase == ChainPhase::LandingSlideJump && hit_high_slide && app.qm_state.slide_jumped) {
            hit_slide_jump_2 = true;
            phase = ChainPhase::AirTapStrafeToWall;
            phase_ticks = 0;
        } else if (phase == ChainPhase::AirTapStrafeToWall && app.qm_state.tap_strafed) {
            hit_tap_strafe_2 = true;
        } else if (phase == ChainPhase::WallBounce && app.qm_state.wall_bounced) {
            hit_wall_bounce = true;
            phase = ChainPhase::Done;
        }
    }

    CHECK_F(all_finite && hit_slide_jump_1 && hit_tap_strafe_1 && hit_climb_mantle && hit_superglide &&
                hit_grapple_sl && hit_high_slide && hit_slide_jump_2 && hit_tap_strafe_2 && hit_wall_bounce,
            "Continuous 9-mechanic chain succeeded unbroken! (sj1=%d ts1=%d climb=%d sg=%d grap=%d slide=%d(%.1f) sj2=%d ts2=%d wb=%d, peak=%.2f m/s)",
            hit_slide_jump_1, hit_tap_strafe_1, hit_climb_mantle, hit_superglide,
            hit_grapple_sl, hit_high_slide, high_slide_speed, hit_slide_jump_2, hit_tap_strafe_2, hit_wall_bounce,
            peak_chain_speed);

    // Clean state reset afterward
    app.perform_apex_quick_reset();
    CHECK(is_finite_state(app) && !app.apex_traversal.is_active() && app.gr_state.phase == GR_IDLE &&
              horiz_speed(app) < 0.01f && app.qm_state.sliding == 0,
          "Clean state reset after continuous chain restores idle zero-velocity state");
}

// ============================================================================
// SECTION 2b: THE WHOLE COURSE, START GATE TO FINISH, WITH ONE SCRIPTED PLAYER
// ============================================================================

void test_full_course_run(SandboxApp& app) {
    std::printf("\n--- 2b. Apex Course from Start to Finish ---\n");
    const auto& ap = app.gym.apex_playground;
    for (const int fps : {30, 60, 120, 240}) {
        reset_for_apex_test(app, ap.zone5_course_spawn.position, 0.0f, -0.06f);
        app.apex_traversal_cfg.superglide_assist_ms = 35.0f;
        app.apex_course.reset_run();
        const float dt = 1.0f / static_cast<float>(fps);
        bool sg_armed = false, touched_chasm = false, jumped_chasm = false, over_gap = false;
        int  attached = 0, stage_frames = 0, last_cp = 0;
        for (int f = 0; f < fps * 60 && !app.apex_course.finished; ++f) {
            InputFrame in{};
            const Vec3 pos = apex_local(app.player_char.feet_pos); // Course-local waypoints
            const int  cp  = app.apex_course.current_checkpoint;
            const bool on_rope = gr_is_attached(&app.gr_state);
            stage_frames = cp == last_cp ? stage_frames + 1 : 0;
            if (cp != last_cp) attached = 0;
            last_cp  = cp;
            attached = on_rope ? attached + 1 : attached;
            in.sprint_held = true;
            in.move_forward = 1.0f;
            auto go = [&](float x, float y) {
                app.cam_yaw_rad   = kApexYaw + std::atan2(-(x - pos.x), y - pos.y);
                app.cam_pitch_rad = 0.0f;
            };
            const bool window = app.apex_traversal.in_superglide_window();
            if (cp <= 1) {
                go(61.0f, 140.0f);
                in.crouch_held = pos.y > 115.5f;
            } else if (cp == 2) {
                if (pos.x < 63.5f && pos.y < 137.0f) go(63.0f, 138.0f);
                else if (pos.x < 69.0f) go(69.5f, 138.8f);
                else go(76.0f, 142.0f);
            } else if (cp == 3) {
                if (pos.x < 86.5f && pos.y < 150.0f) go(88.5f, 142.5f);
                else go(88.5f, 175.0f);
                if (sg_armed) {
                    in.crouch_held = in.crouch_pressed = true;
                    sg_armed = false;
                } else if (window) {
                    in.jump_held = in.jump_pressed = true;
                    sg_armed = true;
                }
                over_gap |= app.last_traversal_result.technique == TraversalTechnique::Superglide;
                if (over_gap) aim_at(app, ap.course_grapple_pillar); // ready to grapple before landing
            } else if (cp == 4) {
                if (!on_rope) {
                    aim_at(app, ap.course_grapple_pillar);
                    if (attached > 0) go(88.5f, 192.0f);
                    else if (app.gr_state.preview_in_range && app.gr_state.phase == GR_IDLE) in.grapple_pressed = in.grapple_held = true;
                } else {
                    in.jump_held = in.jump_pressed = attached == std::max(1, fps / 40);
                    in.move_right = 1.0f;
                    const Vec3 pillar = apex_local(ap.course_grapple_pillar);
                    go(pillar.x, pillar.y);
                    app.cam_yaw_rad  -= (pos.y > 185.0f && pos.z > 3.6f ? 125.0f : 50.0f) * kDegToRad;
                    app.cam_pitch_rad = 0.08f;
                }
            } else if (cp == 5) {
                if (pos.y < 207.0f) go(86.0f, 209.0f);
                else go(78.0f, 214.0f);
            } else if (cp == 6) {
                go(48.0f, 215.0f);
                if (pos.x < 73.0f && app.player_char.on_ground && !jumped_chasm) {
                    in.jump_held = in.jump_pressed = true;
                    jumped_chasm = true;
                } else if (!app.player_char.on_ground && attached == 0 && app.gr_state.phase == GR_IDLE) {
                    aim_at(app, ap.course_chasm_beam);
                    in.grapple_pressed = in.grapple_held = true;
                } else if (on_rope) {
                    aim_at(app, ap.course_chasm_beam);
                    in.grapple_held = true;
                    if (pos.x < 63.5f) in.crouch_held = in.crouch_pressed = true; // let go past the beam
                }
                touched_chasm |= pos.z < 1.0f && app.player_char.on_ground;
            } else {
                if (pos.y < 219.0f && std::fabs(pos.x - 48.5f) > 1.0f) go(48.5f, 218.0f);
                else go(48.5f, 236.0f);
                in.jump_held = in.jump_pressed = pos.y > 223.1f && pos.z > 3.0f && app.player_char.on_ground;
            }
            app.step_frame(in, dt);
        }
        CHECK_F(app.apex_course.finished && !touched_chasm && is_finite_state(app),
                "Apex Course completed at %d FPS (time=%.2fs, checkpoint=%d/7, chasm floor=%d, last pos=(%.1f, %.1f, %.1f))",
                fps, app.apex_course.run_time_sec, app.apex_course.current_checkpoint, touched_chasm ? 1 : 0,
                app.player_char.feet_pos.x, app.player_char.feet_pos.y, app.player_char.feet_pos.z);
    }
}

// ============================================================================
// SECTION 3: STRICT FRAMERATE INDEPENDENCE ACROSS 30, 60, 120, 144, 240 FPS
// ============================================================================

constexpr int kFpsList[5] = {30, 60, 120, 144, 240};

struct SlideStrafeMetrics {
    float peak_speed = 0.0f;
    float final_x    = 0.0f;
    float final_y    = 0.0f;
    float total_dist = 0.0f;
};

struct TapStrafeMetrics {
    float key_turn_deg   = 0.0f;
    float key_speed_mps  = 0.0f;
    float wheel_turn_deg = 0.0f;
    float wheel_speed_mps = 0.0f;
};

struct SuperglideMetrics {
    bool            hit_strict  = false;
    float           launch_h    = 0.0f;
    float           launch_z    = 0.0f;
    bool            cleared_gap = false;
    float           land_y      = 0.0f;
};

struct GrappleMetrics {
    float attach_time_s = 0.0f;
    float peak_speed    = 0.0f;
    float detach_speed  = 0.0f;
    float land_x        = 0.0f;
    float land_y        = 0.0f;
};

// Helper: does an event at timestamp t_ev occur during frame [t0, t1)?
bool event_in_frame(double t_ev, double t0, double t1) {
    return (t_ev >= t0 - 1e-9) && (t_ev < t1 - 1e-9);
}

int count_events_in_frame(const std::vector<double>& times, double t0, double t1) {
    int n = 0;
    for (double tv : times) {
        if (event_in_frame(tv, t0, t1)) n++;
    }
    return n;
}

SlideStrafeMetrics run_slide_strafe_at_fps(SandboxApp& app, int fps, float slowmo_mult = 1.0f) {
    const Vec3 start = apex_world({8.0f, 175.0f, 0.05f});
    reset_for_apex_test(app, start, 0.0f);
    if (slowmo_mult < 0.99f) {
        app.slowmo_active = true;
        app.slowmo_scale  = slowmo_mult;
    }

    const double frame_dt = 1.0 / static_cast<double>(fps);
    const double sim_duration = 1.5;
    const double real_duration = sim_duration / static_cast<double>(slowmo_mult);
    const int total_frames = static_cast<int>(std::llround(real_duration * static_cast<double>(fps)));

    SlideStrafeMetrics m{};
    Vec3 prev_pos = app.player_char.feet_pos;

    for (int f = 0; f < total_frames; ++f) {
        const double t0 = static_cast<double>(f) * frame_dt * static_cast<double>(slowmo_mult);
        const double t1 = static_cast<double>(f + 1) * frame_dt * static_cast<double>(slowmo_mult);
        const double tm = 0.5 * (t0 + t1);

        InputFrame in{};
        in.analog_move_active = true; // Pure slide-jump + air-strafe (no lurch pulses)
        if (tm < 0.60) {
            in.move_forward = 1.0f;
            in.sprint_held  = true;
        } else if (tm < 0.75) {
            in.move_forward   = 1.0f;
            in.crouch_held    = true;
            in.crouch_pressed = event_in_frame(0.60, t0, t1);
        } else if (tm < 1.50) {
            in.jump_pressed = event_in_frame(0.75, t0, t1);
            in.jump_held    = (tm < 0.85);
            in.move_right   = -1.0f; // Air-strafe left
            // Deterministic camera yaw curve: 0 -> +45 deg over [0.75, 1.50]
            const double alpha = std::clamp((t1 - 0.75) / 0.75, 0.0, 1.0);
            app.cam_yaw_rad    = kApexYaw + static_cast<float>(alpha * (45.0 * kDegToRad));
        }

        app.step_frame(in, static_cast<float>(frame_dt));
        m.peak_speed = std::max(m.peak_speed, horiz_speed(app));
        const Vec3 cur = app.player_char.feet_pos;
        m.total_dist += std::hypot(cur.x - prev_pos.x, cur.y - prev_pos.y);
        prev_pos = cur;
    }

    m.final_x = app.player_char.feet_pos.x;
    m.final_y = app.player_char.feet_pos.y;
    return m;
}

TapStrafeMetrics run_tap_strafe_at_fps(SandboxApp& app, int fps) {
    const double frame_dt = 1.0 / static_cast<double>(fps);
    const Vec3 start = apex_world({-48.0f, 120.0f, 0.05f});
    // Exact time-scheduled pulses every 25 ms inside [0.025s, 0.250s] -> 10 pulses
    const std::vector<double> pulse_times = {
        0.025, 0.050, 0.075, 0.100, 0.125, 0.150, 0.175, 0.200, 0.225, 0.250
    };

    auto run_mode = [&](bool use_wheel, float& out_turn, float& out_spd) {
        reset_for_apex_test(app, start, 0.0f, 0.0f, {0.0f, 11.0f, 0.0f});
        const float hdg0 = vel_heading_deg(app.qm_state.vel);
        const int total_frames = static_cast<int>(std::llround(0.30 * static_cast<double>(fps)));
        for (int f = 0; f < total_frames; ++f) {
            const double t0 = static_cast<double>(f) * frame_dt;
            const double t1 = static_cast<double>(f + 1) * frame_dt;
            InputFrame in{};
            if (event_in_frame(0.0, t0, t1)) {
                in.jump_held    = true;
                in.jump_pressed = true;
            }
            const double yaw_frac = std::clamp(t1 / 0.20, 0.0, 1.0);
            app.cam_yaw_rad = kApexYaw + static_cast<float>(yaw_frac * (kPi * 0.5)); // Turn 90 deg left
            const int pulses = count_events_in_frame(pulse_times, t0, t1);
            if (pulses > 0) {
                if (use_wheel) {
                    in.tap_strafe_w_pulses = pulses;
                } else {
                    in.move_forward             = 1.0f;
                    in.digital_move_press_count = pulses;
                }
            }
            app.step_frame(in, static_cast<float>(frame_dt));
        }
        out_turn = shortest_angle_deg(hdg0, vel_heading_deg(app.qm_state.vel));
        out_spd  = horiz_speed(app);
    };

    TapStrafeMetrics m{};
    run_mode(false, m.key_turn_deg, m.key_speed_mps);
    run_mode(true, m.wheel_turn_deg, m.wheel_speed_mps);
    return m;
}

SuperglideMetrics run_superglide_at_fps(SandboxApp& app, int fps, double t_jump) {
    const auto& lane1 = app.gym.apex_playground.superglide_lanes[1];
    reset_for_apex_test(app, lane1.approach_pos, 0.0f);
    app.apex_traversal_cfg.superglide_assist_ms = 0.0f; // Strict 1-tick only!

    const double frame_dt = 1.0 / static_cast<double>(fps);
    const double t_crouch = t_jump + 0.005; // 5 ms after jump (same frame at 30/60/120, next frame at 144/240!)
    const int total_frames = static_cast<int>(std::llround(2.3 * static_cast<double>(fps)));

    SuperglideMetrics m{};
    bool launched = false;

    for (int f = 0; f < total_frames; ++f) {
        const double t0 = static_cast<double>(f) * frame_dt;
        const double t1 = static_cast<double>(f + 1) * frame_dt;

        InputFrame in{};
        if (!launched) {
            in.move_forward = 1.0f;
            in.sprint_held  = true;
        }
        const bool j_ev = event_in_frame(t_jump, t0, t1);
        const bool c_ev = event_in_frame(t_crouch, t0, t1);
        in.jump_pressed   = j_ev;
        in.jump_held      = j_ev;
        in.crouch_pressed = c_ev;
        in.crouch_held    = c_ev;
        if (j_ev && c_ev) {
            in.jump_before_crouch_this_frame = true; // Matches InputManager's jump_event_ns < crouch_event_ns
        }

        const size_t prev_log_n = app.timing_log.size();
        app.step_frame(in, static_cast<float>(frame_dt));

        // Capture HitStrict event even on multi-substep 30/60 FPS frames via timing_log
        if (!launched && app.timing_log.size() > prev_log_n) {
            for (size_t i = prev_log_n; i < app.timing_log.size(); ++i) {
                if (app.timing_log[i].label.find("STRICT") != std::string::npos) {
                    m.hit_strict = true;
                    launched     = true;
                    m.launch_h   = horiz_speed(app);
                    m.launch_z   = app.qm_state.vel[2];
                }
            }
        }
        if (launched && app.player_char.on_ground &&
            app.player_char.feet_pos.x >= lane1.landing_front.x - 0.1f &&
            app.player_char.feet_pos.z >= lane1.landing_front.z - 0.15f) {
            m.cleared_gap = true;
            m.land_y      = app.player_char.feet_pos.y;
            break;
        }
    }
    return m;
}

GrappleMetrics run_grapple_slingshot_at_fps(SandboxApp& app, int fps) {
    const auto& ap = app.gym.apex_playground;
    reset_for_apex_test(app, ap.zone4b_slingshot_spawn.position, ap.zone4b_slingshot_spawn.yaw_rad - kApexYaw, 0.0f);
    const Vec3 pillar = ap.slingshot_pillars[0];
    aim_at(app, pillar);

    const double frame_dt = 1.0 / static_cast<double>(fps);
    const int total_frames = static_cast<int>(std::llround(2.5 * static_cast<double>(fps)));

    // Fixed time-keyed grapple script (same timestamps at all 5 FPS!)
    constexpr double t_fire   = 0.00;
    constexpr double t_gjump  = 0.40; // ~40ms after ~0.36s flight to 18m pillar
    constexpr double t_detach = 1.12; // Release strafe & look >120 deg away for clean angle break

    GrappleMetrics m{};
    bool was_attached = false;
    bool detached     = false;

    for (int f = 0; f < total_frames; ++f) {
        const double t0 = static_cast<double>(f) * frame_dt;
        const double t1 = static_cast<double>(f + 1) * frame_dt;

        InputFrame in{};
        in.grapple_pressed = event_in_frame(t_fire, t0, t1);
        in.jump_pressed    = event_in_frame(t_gjump, t0, t1);
        in.jump_held       = in.jump_pressed;

        if (gr_is_attached(&app.gr_state)) {
            const Vec3 eye = app.eye_position();
            const Vec3 to_a{pillar.x - eye.x, pillar.y - eye.y, 0.0f};
            const float anchor_yaw = std::atan2(-to_a.x, to_a.y);
            if (t1 < t_detach) {
                in.move_right     = 1.0f;
                app.cam_yaw_rad   = anchor_yaw - 55.0f * kDegToRad;
                app.cam_pitch_rad = 0.08f;
            } else {
                in.move_right     = 0.0f;
                app.cam_yaw_rad   = anchor_yaw - 125.0f * kDegToRad;
                app.cam_pitch_rad = 0.0f;
            }
        }

        const bool attached_before = gr_is_attached(&app.gr_state);
        app.step_frame(in, static_cast<float>(frame_dt));
        const bool attached_now = gr_is_attached(&app.gr_state);

        if (!was_attached && attached_now) {
            was_attached    = true;
            m.attach_time_s = app.gr_state.shoot_elapsed_sec;
        }
        m.peak_speed = std::max(m.peak_speed, horiz_speed(app));
        if (attached_before && !attached_now && !detached) {
            detached       = true;
            m.detach_speed = horiz_speed(app);
        }
        if (detached && app.player_char.on_ground) {
            m.land_x = app.player_char.feet_pos.x;
            m.land_y = app.player_char.feet_pos.y;
            break;
        }
    }
    return m;
}

void test_framerate_independence(SandboxApp& app) {
    std::printf("\n--- 3. Strict Framerate Independence (30 / 60 / 120 / 144 / 240 FPS) ---\n");

    // Probe exact time inside Zone 2 Lane 1 superglide window at 120 Hz reference
    double ref_sg_t = 0.0;
    {
        const auto& lane1 = app.gym.apex_playground.superglide_lanes[1];
        reset_for_apex_test(app, lane1.approach_pos, 0.0f);
        for (int i = 0; i < 200; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.sprint_held  = true;
            app.step_frame(in, 1.0f / 120.0f);
            if (app.apex_traversal.in_superglide_window()) {
                // A clean time inside the window, on a 1/30s boundary; late with the game's speeds, to clear the gap
                const double win_start = static_cast<double>(i + 1) / 120.0;
                ref_sg_t = std::ceil((win_start + (real_values() ? 0.09 : 0.025)) * 30.0) / 30.0;
                break;
            }
        }
    }
    CHECK_F(ref_sg_t > 0.4 && ref_sg_t < 1.5, "Located Lane 1 superglide window timestamp (t_jump=%.4fs)", ref_sg_t);

    SlideStrafeMetrics ss[5]{};
    TapStrafeMetrics   ts[5]{};
    SuperglideMetrics  sg[5]{};
    GrappleMetrics     gr[5]{};

    for (int i = 0; i < 5; ++i) {
        const int fps = kFpsList[i];
        ss[i] = run_slide_strafe_at_fps(app, fps, 1.0f);
        ts[i] = run_tap_strafe_at_fps(app, fps);
        sg[i] = run_superglide_at_fps(app, fps, ref_sg_t);
        gr[i] = run_grapple_slingshot_at_fps(app, fps);
    }

    // Print full numeric comparison table
    std::printf("\n========================================================================================================\n");
    std::printf("  FRAMERATE INDEPENDENCE TABLE (physics_tick_hz = 120 Hz, real SandboxApp::step_frame(in, 1/fps))\n");
    std::printf("========================================================================================================\n");
    std::printf("  (a) Slide-Jump + Air-Strafe (1.50s):\n");
    std::printf("  %-6s | %-11s | %-11s | %-11s | %-11s\n", "FPS", "Peak (m/s)", "Final X (m)", "Final Y (m)", "Dist (m)");
    for (int i = 0; i < 5; ++i) {
        std::printf("  %-6d | %11.4f | %11.4f | %11.4f | %11.4f\n",
                    kFpsList[i], ss[i].peak_speed, ss[i].final_x, ss[i].final_y, ss[i].total_dist);
    }

    std::printf("\n  (b) Tap-Strafe Turn (Keyboard W Taps vs Mouse-Wheel-Up Pulses, 10 pulses over 0.30s):\n");
    std::printf("  %-6s | %-12s | %-13s | %-14s | %-15s\n",
                "FPS", "Key Turn(d)", "Key Spd(m/s)", "Wheel Turn(d)", "Wheel Spd(m/s)");
    for (int i = 0; i < 5; ++i) {
        std::printf("  %-6d | %12.3f | %13.4f | %14.3f | %15.4f\n",
                    kFpsList[i], ts[i].key_turn_deg, ts[i].key_speed_mps, ts[i].wheel_turn_deg, ts[i].wheel_speed_mps);
    }

    std::printf("\n  (c) Wall Climb + Mantle + Strict 1-Tick Superglide (Zone 2 Lane 1, 10.5m gap, assist=0ms):\n");
    std::printf("  %-6s | %-10s | %-12s | %-11s | %-11s\n",
                "FPS", "HitStrict", "LaunchH(m/s)", "ClearedGap", "Land Y (m)");
    for (int i = 0; i < 5; ++i) {
        std::printf("  %-6d | %-10s | %12.4f | %-11s | %11.4f\n",
                    kFpsList[i], sg[i].hit_strict ? "YES" : "NO", sg[i].launch_h,
                    sg[i].cleared_gap ? "YES" : "NO", sg[i].land_y);
    }

    std::printf("\n  (d) Pathfinder Grapple-Jump + Slingshot Arc (Zone 4b Pillar):\n");
    std::printf("  %-6s | %-11s | %-11s | %-12s | %-11s | %-11s\n",
                "FPS", "Attach (s)", "Peak (m/s)", "Detach (m/s)", "Land X (m)", "Land Y (m)");
    for (int i = 0; i < 5; ++i) {
        std::printf("  %-6d | %11.4f | %11.4f | %12.4f | %11.4f | %11.4f\n",
                    kFpsList[i], gr[i].attach_time_s, gr[i].peak_speed, gr[i].detach_speed,
                    gr[i].land_x, gr[i].land_y);
    }
    std::printf("========================================================================================================\n\n");

    // Compute max spread across all 5 FPS relative to 120 FPS reference (index 2)
    float ss_max_spd_err = 0.0f, ss_max_pos_err = 0.0f, ss_max_dist_err = 0.0f;
    for (int i = 0; i < 5; ++i) {
        ss_max_spd_err  = std::max(ss_max_spd_err,  std::fabs(ss[i].peak_speed - ss[2].peak_speed));
        ss_max_pos_err  = std::max(ss_max_pos_err,  std::hypot(ss[i].final_x - ss[2].final_x, ss[i].final_y - ss[2].final_y));
        ss_max_dist_err = std::max(ss_max_dist_err, std::fabs(ss[i].total_dist - ss[2].total_dist));
    }
    CHECK_F(ss_max_spd_err < 0.15f && ss_max_pos_err < 0.35f && ss_max_dist_err < 0.35f,
            "FPS Independence (a) Slide-Jump + Air-Strafe tight across 30-240 FPS (dSpd=%.4f, dPos=%.4fm, dDist=%.4fm)",
            ss_max_spd_err, ss_max_pos_err, ss_max_dist_err);

    float ts_max_key_turn = 0.0f, ts_max_key_spd = 0.0f, ts_max_wh_turn = 0.0f, ts_max_wh_spd = 0.0f;
    for (int i = 0; i < 5; ++i) {
        ts_max_key_turn = std::max(ts_max_key_turn, std::fabs(ts[i].key_turn_deg - ts[2].key_turn_deg));
        ts_max_key_spd  = std::max(ts_max_key_spd,  std::fabs(ts[i].key_speed_mps - ts[2].key_speed_mps));
        ts_max_wh_turn  = std::max(ts_max_wh_turn,  std::fabs(ts[i].wheel_turn_deg - ts[2].wheel_turn_deg));
        ts_max_wh_spd   = std::max(ts_max_wh_spd,   std::fabs(ts[i].wheel_speed_mps - ts[2].wheel_speed_mps));
    }
    CHECK_F(ts_max_key_turn < 6.0f && ts_max_key_spd < 0.30f &&
                ts_max_wh_turn < 6.0f && ts_max_wh_spd < 0.30f &&
                ts[2].key_turn_deg > 70.0f && ts[2].wheel_turn_deg > 70.0f,
            "FPS Independence (b) Tap-Strafe (Key & Wheel) tight across 30-240 FPS (dKeyTurn=%.2fd, dKeySpd=%.3f, dWhTurn=%.2fd, dWhSpd=%.3f)",
            ts_max_key_turn, ts_max_key_spd, ts_max_wh_turn, ts_max_wh_spd);

    bool all_sg_ok = true;
    float sg_max_spd_err = 0.0f;
    for (int i = 0; i < 5; ++i) {
        if (!sg[i].hit_strict || !sg[i].cleared_gap || sg[i].launch_h < (real_values() ? 10.1f : 12.5f) || sg[i].launch_h > (real_values() ? 10.2f : 13.5f)) {
            all_sg_ok = false;
        }
        sg_max_spd_err = std::max(sg_max_spd_err, std::fabs(sg[i].launch_h - sg[2].launch_h));
    }
    CHECK_F(all_sg_ok && sg_max_spd_err < 0.25f,
            "FPS Independence (c) Strict 1-tick Superglide fires HitStrict & clears 10.5m gap at ALL 5 FPS (dSpd=%.4f m/s)",
            sg_max_spd_err);

    float gr_max_att = 0.0f, gr_max_peak = 0.0f, gr_max_det = 0.0f, gr_max_land = 0.0f;
    for (int i = 0; i < 5; ++i) {
        gr_max_att  = std::max(gr_max_att,  std::fabs(gr[i].attach_time_s - gr[2].attach_time_s));
        gr_max_peak = std::max(gr_max_peak, std::fabs(gr[i].peak_speed - gr[2].peak_speed));
        gr_max_det  = std::max(gr_max_det,  std::fabs(gr[i].detach_speed - gr[2].detach_speed));
        gr_max_land = std::max(gr_max_land, std::hypot(gr[i].land_x - gr[2].land_x, gr[i].land_y - gr[2].land_y));
    }
    CHECK_F((real_values() ? gr[2].peak_speed > 11 && gr[2].peak_speed < 13 : gr[2].peak_speed > 18.0f) && gr_max_att < 0.02f && gr_max_peak < 0.85f &&
                gr_max_det < 0.90f && gr_max_land < 1.25f,
            "FPS Independence (d) Grapple-Jump + Slingshot tight across 30-240 FPS (dAtt=%.4fs, dPeak=%.3f, dDet=%.3f, dLand=%.3fm)",
            gr_max_att, gr_max_peak, gr_max_det, gr_max_land);

    // (e) Slow-motion Practice Mode: 0.5x (2x real time) and 0.25x (4x real time) match 1.0x!
    const SlideStrafeMetrics sm100 = run_slide_strafe_at_fps(app, 120, 1.0f);
    const SlideStrafeMetrics sm050 = run_slide_strafe_at_fps(app, 120, 0.5f);
    const SlideStrafeMetrics sm025 = run_slide_strafe_at_fps(app, 120, 0.25f);
    const float err050_pos = std::hypot(sm050.final_x - sm100.final_x, sm050.final_y - sm100.final_y);
    const float err025_pos = std::hypot(sm025.final_x - sm100.final_x, sm025.final_y - sm100.final_y);
    const float err050_spd = std::fabs(sm050.peak_speed - sm100.peak_speed);
    const float err025_spd = std::fabs(sm025.peak_speed - sm100.peak_speed);
    std::printf("  (e) Slow-Motion Practice Mode (120 FPS):\n");
    std::printf("      1.00x (1.50s real): peak=%.4f m/s, pos=(%.4f, %.4f), dist=%.4f m\n",
                sm100.peak_speed, sm100.final_x, sm100.final_y, sm100.total_dist);
    std::printf("      0.50x (3.00s real): peak=%.4f m/s, pos=(%.4f, %.4f), dist=%.4f m (dPos=%.5f m)\n",
                sm050.peak_speed, sm050.final_x, sm050.final_y, sm050.total_dist, err050_pos);
    std::printf("      0.25x (6.00s real): peak=%.4f m/s, pos=(%.4f, %.4f), dist=%.4f m (dPos=%.5f m)\n",
                sm025.peak_speed, sm025.final_x, sm025.final_y, sm025.total_dist, err025_pos);
    CHECK_F(err050_pos < 0.05f && err050_spd < 0.05f && err025_pos < 0.05f && err025_spd < 0.05f,
            "FPS Independence (e) Slow-mo 0.5x & 0.25x produce identical trajectory to 1.0x (dPos050=%.4fm, dPos025=%.4fm)",
            err050_pos, err025_pos);
}

} // namespace

int main(int argc, char** argv) {
    // "game" checks the Apex Legends preset, the default checks the original port values
    if (argc > 1 && std::strcmp(argv[1], "game") == 0) g_preset = QM_PRESET_APEX_LEGENDS;
    std::printf("=== Portable Mods Sandbox — Apex Movement & Framerate Independence Suite ===\n");
    SandboxApp app{};
    const bool ok = app.init_headless();
    CHECK(ok, "SandboxApp::init_headless initializes GymMap, Jolt PhysicsWorld, and Apex subsystems");
    if (!ok) {
        return 1;
    }

    test_gym_wings(app);
    test_air_accel_and_momentum(app);
    test_tap_strafing_and_analog_guard(app);
    test_slide_jump_bhop_and_edge_slide(app);
    test_wall_climbing_and_mantling(app);
    test_ledge_boost_and_mantle_jump(app);
    test_supergliding_modes(app);
    test_pathfinder_grapple(app);
    test_course_bookmark_history_and_badges(app);
    test_continuous_multi_mechanic_chain(app);
    if (real_values()) test_full_course_run(app);
    if (real_values()) test_tall_wall_climb(app);
    test_framerate_independence(app);

    app.shutdown();
    std::printf("\n=== Apex Movement Suite Summary: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
