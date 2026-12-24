// Headless integration test for the Titanfall 2 preset: the real SandboxApp + Jolt world on the
// Pilot Course and Pilot Yard. A small scripted player runs the course at several frame rates.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

using namespace sb;

int g_pass = 0;
int g_fail = 0;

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
#define CHECK(cond, msg) CHECK_F(cond, "%s", msg)

float hspeed(const SandboxApp& a) { return qm_horiz_speed(a.qm_state.vel); }

void place(SandboxApp& a, Vec3 pos, float yaw, Vec3 vel = {}) {
    a.physics.teleport_player(pos);
    a.player_char = a.physics.query_character_state();
    qm_state_init(&a.qm_state, &a.qm_params);
    a.qm_state.pos[0] = pos.x; a.qm_state.pos[1] = pos.y; a.qm_state.pos[2] = pos.z;
    a.qm_state.vel[0] = vel.x; a.qm_state.vel[1] = vel.y; a.qm_state.vel[2] = vel.z;
    a.qm_state.air_sec = 0.5f;
    a.cam_yaw_rad = yaw;
    a.cam_pitch_rad = 0.0f;
    a.reset_apex_subsystems();
    a.sim_accumulator = 0.0;
}

InputFrame drive(float fwd, float right = 0.0f, bool jump = false, bool crouch = false) {
    InputFrame in{};
    in.move_forward = fwd;
    in.move_right = right;
    in.jump_pressed = jump;
    in.jump_held = jump;
    in.crouch_held = crouch;
    return in;
}

void run(SandboxApp& a, const InputFrame& in, float sec, float dt = 1.0f / 120.0f) {
    for (int i = 0; i < static_cast<int>(sec / dt + 0.5f); ++i) a.step_frame(in, dt);
}

void test_preset_and_settings(SandboxApp& a) {
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    const float apex_rise = a.apex_traversal_cfg.qt.max_rise;
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    CHECK(!a.grapple_enabled && a.active_traversal_cfg().airborne_only, "preset uses its own mantle, no grapple");
    a.pilot_camera_tilt = 0.4f;
    SandboxSettings out{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), out) &&
              out.qm_preset == QM_PRESET_TITANFALL2 && std::fabs(out.pilot_camera_tilt - 0.4f) < 1e-4f,
          "preset and camera tilt survive a settings round trip");
    a.pilot_camera_tilt = 1.0f;
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    CHECK(a.grapple_enabled && a.apex_traversal_cfg.enabled && a.apex_traversal_cfg.qt.max_rise == apex_rise &&
              !a.active_traversal_cfg().airborne_only,
          "Apex preset comes back unchanged");
}

void test_wall_run_in_world(SandboxApp& a) {
    a.enter_pilot_course(true);
    const float face = a.gym.pilot_course.yard_x + 2.2f;
    for (int side = -1; side <= 1; side += 2) {
        const float wall_x = a.gym.pilot_course.yard_x + 2.2f * static_cast<float>(side);
        place(a, {wall_x - 0.55f * static_cast<float>(side), 120.0f, 2.0f}, 0.0f, {1.5f * static_cast<float>(side), 6.6f, 2.0f});
        run(a, drive(1.0f), 0.6f);
        CHECK_F(a.qm_state.wall_running && hspeed(a) > 8.5f && a.qm_state.view_roll_deg * static_cast<float>(side) < -8.0f,
                "%s wall run: %.1f m/s, camera %.0f deg", side < 0 ? "left" : "right", hspeed(a), a.qm_state.view_roll_deg);
        const Vec3 level = camera_basis_from_yaw_pitch(a.cam_yaw_rad, a.cam_pitch_rad).forward;
        CHECK(length(level - a.view_basis().forward) < 1e-6f && std::fabs(a.view_basis().right.z) > 0.1f,
              "camera leans without moving the aim");
    }
    a.step_frame(drive(1.0f, 0.0f, true), 1.0f / 120.0f);
    CHECK(a.qm_state.wall_jumped, "jump leaves the wall");
    run(a, drive(1.0f), 0.2f);
    CHECK_F(!a.qm_state.wall_running && face - a.player_char.feet_pos.x > 1.0f, "pushed %.1f m off the wall",
            face - a.player_char.feet_pos.x);

    // Holding on until the limit ends in a fall back to the floor
    place(a, {face - 0.55f, 115.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
    run(a, drive(1.0f), 5.0f);
    CHECK(a.player_char.on_ground && !a.qm_state.wall_running && a.qm_state.air_jumps_used == 0, "timeout falls to the ground");

    // Round tower: the run follows a curved surface
    place(a, {a.gym.pilot_course.yard_x + 7.75f, 199.0f, 3.0f}, 0.0f, {-1.0f, 7.0f, 2.0f});
    float turned = 0.0f;
    for (int i = 0; i < 168; ++i) {
        a.step_frame(drive(1.0f), 1.0f / 120.0f);
        if (!a.qm_state.wall_running) continue;
        const float yaw = std::atan2(a.qm_state.wall_normal[1], a.qm_state.wall_normal[0]);
        turned = std::max(turned, yaw);
        a.cam_yaw_rad = yaw; // look along the wall
    }
    CHECK_F(turned > 0.9f, "runs %.0f degrees around the tower", turned * kRadToDeg);
}

void test_slides_in_world(SandboxApp& a) {
    a.enter_pilot_course(true);
    place(a, {165.0f, 110.0f, 0.05f}, 0.0f);
    run(a, drive(1.0f), 1.2f);
    const float sprint = hspeed(a);
    a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
    CHECK_F(a.qm_state.sliding && hspeed(a) > sprint + 3.0f, "sprint slide boost %.1f -> %.1f m/s", sprint, hspeed(a));
    run(a, drive(1.0f, 0.0f, false, true), 0.45f);
    const float before = hspeed(a);
    a.step_frame(drive(1.0f, 0.0f, true, true), 1.0f / 120.0f);
    CHECK_F(a.qm_state.slide_jumped && hspeed(a) > before - 0.2f, "slide hop keeps %.1f m/s", hspeed(a));
    run(a, drive(0.0f, 0.0f, false, true), 1.2f);
    CHECK(a.player_char.on_ground && a.qm_state.sliding, "holding crouch lands in a slide");

    // Release stands the player up again
    place(a, {165.0f, 110.0f, 0.05f}, 0.0f);
    run(a, drive(1.0f), 1.2f);
    run(a, drive(1.0f, 0.0f, false, true), 0.3f);
    run(a, drive(1.0f), 0.5f);
    CHECK(!a.qm_state.sliding && !a.player_char.crouching, "letting go of crouch ends the slide");

    // Down the hill (towards -Y)
    const Vec3 top = a.gym.pilot_course.slide_hill_top;
    place(a, {top.x, 246.0f, top.z + 0.05f}, kPi);
    run(a, drive(1.0f), 0.6f);
    float peak = 0.0f;
    for (int i = 0; i < 150; ++i) {
        a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
        peak = std::max(peak, hspeed(a));
    }
    CHECK_F(peak > 10.8f, "slide hill peaks at %.1f m/s, above the flat boost", peak);
}

void test_mantle(SandboxApp& a) {
    a.enter_pilot_course(true);
    // Recovery side of the runway deck (top at 2.0 m): walking into it does nothing, jumping mantles it
    const Vec3 start{145.0f, 129.0f, 0.05f};
    place(a, start, -kPi * 0.5f);
    run(a, drive(1.0f), 0.8f);
    CHECK(a.player_char.feet_pos.z < 0.2f, "no mantle from the ground");
    a.step_frame(drive(1.0f, 0.0f, true), 1.0f / 120.0f);
    run(a, drive(1.0f), 1.4f);
    CHECK_F(std::fabs(a.player_char.feet_pos.z - 2.0f) < 0.1f, "jump and mantle onto the 2 m deck (z %.2f)", a.player_char.feet_pos.z);
}

// ---- Scripted course run -------------------------------------------------------------------

struct CourseResult {
    float time = 0.0f;
    float top_speed = 0.0f;
    int   best_chain = 0;
    int   stage = 0; // furthest deck reached
};

CourseResult run_course(SandboxApp& a, float fps, bool verbose) {
    a.enter_pilot_course(false);
    run(a, drive(0.0f), 0.3f);
    const PilotCourseLayout& pc = a.gym.pilot_course;
    const float dt = 1.0f / fps;
    CourseResult r{};
    float since_jump = 10.0f;
    int climb_side = 1;
    for (; r.time < 40.0f; r.time += dt) {
        const Vec3 p = a.player_char.feet_pos;
        const bool ground = a.player_char.on_ground;
        const qm_state_t& q = a.qm_state;
        float target_x = pc.lane_x;
        bool jump = false, crouch = false;
        float yaw = 0.0f;
        since_jump += dt;
        const bool can_double = !ground && !q.wall_running && q.air_jumps_used == 0 && q.vel[2] < 0.0f && since_jump > 0.15f;

        if (p.y < 134.0f) {                       // slide down the first ramp, jump off the runway
            crouch = p.y > 109.0f && p.y < 126.0f;
            target_x = p.y > 126.0f ? pc.lane_x + 1.4f : pc.lane_x;
            jump = ground && p.y > 132.5f;
        } else if (p.y < 154.0f) {                // one wall on the right
            target_x = pc.single_wall_x;
            jump = q.wall_running && p.y > 147.0f;
            if (!q.wall_running && p.y > 147.0f) target_x = pc.lane_x;
            jump = jump || (can_double && p.z < 3.0f);
        } else if (p.y < 162.0f) {
            target_x = pc.lane_x - 1.4f;
            jump = ground && p.y > 160.8f;
        } else if (p.y < 194.0f) {                // left, right, left
            target_x = p.y < 171.0f ? pc.lane_x - 2.2f : (p.y < 181.0f ? pc.lane_x + 2.2f : pc.lane_x - 2.2f);
            jump = q.wall_running && ((p.y > 171.0f && p.y < 175.0f) || (p.y > 181.0f && p.y < 185.0f) || p.y > 190.0f);
            jump = jump || (can_double && p.z < 3.0f);
        } else if (p.y < 216.0f && p.z < 7.4f) {  // bounce up between the two walls
            if (p.y < 208.0f && ground) {
                target_x = pc.lane_x;
            } else {
                if (ground) jump = since_jump > 0.3f;
                if (q.wall_running) {
                    climb_side = q.wall_normal[0] > 0.0f ? 1 : -1;
                    jump = q.wall_run_sec > 0.25f;
                }
                if (can_double && !q.wall_running) jump = true;
                target_x = pc.lane_x + 1.8f * static_cast<float>(climb_side);
                if (p.z > 5.9f || p.y < 211.0f) yaw = 0.0f;
            }
        } else if (p.y < 236.0f) {                // run off the tower, double jump the gap
            jump = (ground && p.y > 224.5f) || (can_double && p.y > 226.0f);
        } else if (ground && p.y > 237.0f) {
            r.stage = 5;
            break;
        }

        const bool climbing = p.y >= 208.0f && p.y < 216.0f && p.z < 7.4f && !ground;
        const float look = climbing ? 1.0f : 5.0f;
        yaw = std::clamp(-std::atan2(target_x - p.x, look), -1.1f, 1.1f);
        if (q.wall_running) yaw *= 0.3f;
        a.cam_yaw_rad = yaw;
        if (jump) since_jump = 0.0f;
        const float steer = q.wall_running ? 0.0f : std::clamp((target_x - p.x) * 0.6f - q.vel[0] * 0.25f, -1.0f, 1.0f);
        a.step_frame(drive(1.0f, steer, jump, crouch), dt);

        if (a.player_char.on_ground) {
            const float y = a.player_char.feet_pos.y, z = a.player_char.feet_pos.z;
            if (z > 1.8f) r.stage = std::max(r.stage, y > 216.0f ? 4 : y > 194.0f ? 3 : y > 154.0f ? 2 : y > 124.0f ? 1 : 0);
            if (z < 0.3f) break; // fell to the floor
        }
        r.top_speed = std::max(r.top_speed, hspeed(a));
        r.best_chain = std::max(r.best_chain, a.qm_state.wall_run_count);
        if (verbose && (q.wall_run_started || q.wall_run_ended || q.wall_jumped || q.air_jumped || q.jumped)) {
            std::printf("    t %.2f pos %.1f %.1f %.1f v %.1f %s\n", r.time, a.player_char.feet_pos.x,
                        a.player_char.feet_pos.y, a.player_char.feet_pos.z, hspeed(a),
                        q.wall_run_started ? "wall" : q.wall_run_ended && !q.wall_jumped ? "wall end" : q.wall_jumped ? "wall jump" : q.air_jumped ? "double" : "jump");
        }
    }
    if (verbose) std::printf("    end %.1f %.1f %.1f\n", a.player_char.feet_pos.x, a.player_char.feet_pos.y, a.player_char.feet_pos.z);
    return r;
}

void test_course(SandboxApp& a, bool verbose) {
    float ref = 0.0f;
    for (float fps : {30.0f, 60.0f, 120.0f, 240.0f}) {
        const CourseResult r = run_course(a, fps, verbose);
        CHECK_F(r.stage == 5, "course at %.0f FPS: stage %d, %.1f s, top %.1f m/s, chain %d", fps, r.stage, r.time, r.top_speed, r.best_chain);
        CHECK_F(r.best_chain >= 3, "chained %d walls without landing", r.best_chain);
        CHECK_F(r.top_speed > 10.8f, "chain speed %.1f m/s beats the single-wall cap", r.top_speed);
        if (ref > 0.0f) CHECK_F(std::fabs(r.time - ref) < 1.5f, "course time %.1f s close to %.1f s", r.time, ref);
        else ref = r.time;
    }
}

} // namespace

int main(int argc, char** argv) {
    const bool verbose = argc > 1 && std::string(argv[1]) == "-v";
    SandboxApp app{};
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    app.fa_force_original_aim = true;
    test_preset_and_settings(app);
    test_wall_run_in_world(app);
    test_slides_in_world(app);
    test_mantle(app);
    test_course(app, verbose);
    app.shutdown();
    std::printf("\n=== Pilot Movement: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
