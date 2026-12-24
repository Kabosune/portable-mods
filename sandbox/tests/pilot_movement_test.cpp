// Headless integration test for the Titanfall 2 preset: the real SandboxApp + Jolt world on the
// Pilot Course and Pilot Yard. A small scripted player runs the course at several frame rates.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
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

void write_file(const std::string& path, const std::string& text) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

bool pilot_defaults_on(const SandboxApp& a) {
    qm_params_t want{};
    qm_preset_defaults(QM_PRESET_TITANFALL2, &want);
    return a.pilot_preset_active() && std::memcmp(&a.qm_params, &want, sizeof(want)) == 0 && a.qm_params.wall_run_enabled &&
           a.show_apex_hud && a.active_traversal_cfg().enabled && a.active_traversal_cfg().airborne_only &&
           a.pilot_camera_tilt == 1.0f && a.input.bindings.auto_sprint_apex && !a.grapple_enabled;
}

// Must run first: it looks at the app exactly as a new player gets it.
void test_default_movement(SandboxApp& a) {
    const std::string saved_path = a.settings_path;
    const std::string ini = "pilot_default_test.ini";
    a.settings_path = ini;
    std::remove(ini.c_str());

    CHECK(pilot_defaults_on(a), "a fresh start is Titanfall 2 with wall run, mantle, camera tilt, HUD and auto-sprint");
    CHECK(!a.load_settings(false) && pilot_defaults_on(a), "no settings file keeps the fresh start");

    // The first quick choice (gyro, flick, fullscreen) writes a whole file; the next launch must match
    CHECK(a.persist_player_prefs(), "quick choice saved");
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    CHECK(a.load_settings(false) && pilot_defaults_on(a), "a file written by a quick choice still starts in Titanfall 2");

    // Every saved preset and HUD choice survives a restart
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        for (int hud = 0; hud <= 1; ++hud) {
            a.set_qm_preset(static_cast<qm_preset_id_t>(p));
            a.show_apex_hud = hud != 0;
            const bool grapple = a.grapple_enabled, traversal = a.apex_traversal_cfg.enabled;
            const bool saved = a.save_settings();
            a.set_qm_preset(p == QM_PRESET_TITANFALL2 ? QM_PRESET_APEX_LEGENDS : QM_PRESET_TITANFALL2);
            const bool loaded = a.load_settings(false);
            CHECK_F(saved && loaded && a.qm_preset == p && a.show_apex_hud == (hud != 0) && a.grapple_enabled == grapple &&
                        a.apex_traversal_cfg.enabled == traversal,
                    "saved %s with HUD %s is kept", qm_preset_name(static_cast<qm_preset_id_t>(p)), hud ? "on" : "off");
        }
    }

    // Files from before the HUD existed, and files that never named a preset
    a.reset_all_defaults();
    write_file(ini, "settings_rev=13\nqm_preset=0\n");
    CHECK(a.load_settings(false) && a.qm_preset == QM_PRESET_QUAKE_VQ3 && !a.show_apex_hud,
          "an older file with Quake VQ3 stays on it, without the pilot HUD");
    a.reset_all_defaults();
    write_file(ini, "settings_rev=14\nfire_rpm=500\n");
    CHECK(a.load_settings(false) && pilot_defaults_on(a), "a file with no preset uses the default");

    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.input.bindings.auto_sprint_apex = false;
    a.pilot_camera_tilt = 0.0f;
    a.reset_all_defaults();
    CHECK(pilot_defaults_on(a), "Reset All Defaults leads back to Titanfall 2");

    std::remove(ini.c_str());
    a.settings_path = saved_path;
}

void test_default_in_spawn_area_and_modes(SandboxApp& a) {
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
    run(a, drive(0.0f), 0.3f);
    CHECK(a.player_char.on_ground && hspeed(a) < 0.05f, "stands still at the spawn");
    for (int dir = 0; dir < 4; ++dir) {
        a.teleport(TeleportId::HubSpawn);
        const Vec3 from = a.player_char.feet_pos;
        run(a, drive(dir == 0 ? 1.0f : dir == 1 ? -1.0f : 0.0f, dir == 2 ? 1.0f : dir == 3 ? -1.0f : 0.0f), 0.6f);
        CHECK_F(length(a.player_char.feet_pos - from) > 1.5f && a.player_char.on_ground, "walks out of the spawn, direction %d: %.1f m",
                dir, length(a.player_char.feet_pos - from));
    }
    a.teleport(TeleportId::HubSpawn);
    a.step_frame(drive(0.0f, 0.0f, true), 1.0f / 120.0f);
    run(a, drive(0.0f), 0.3f);
    const bool rose = a.player_char.feet_pos.z > 0.5f;
    run(a, drive(0.0f), 2.0f);
    CHECK(rose && a.player_char.on_ground, "jumps and lands at the spawn");

    // Modes that do not choose a movement leave the player's preset alone
    a.start_drill();
    run(a, drive(0.0f), 0.5f);
    CHECK(a.drill.active() && a.pilot_preset_active(), "aim drill starts with the current movement");
    a.stop_drill();
    a.start_adv_trainer();
    run(a, drive(0.0f), 0.5f);
    CHECK(a.adv_trainer.active() && a.pilot_preset_active(), "aim trainer starts with the current movement");
    a.stop_adv_trainer();
    a.start_duel();
    run(a, drive(1.0f), 4.0f);
    CHECK(a.duel.active() && a.pilot_preset_active() && a.player_char.feet_pos.z > -0.1f, "duel runs with the current movement");
    a.stop_duel();
    a.toggle_pogo_mode();
    run(a, drive(1.0f), 0.5f);
    const bool pogo_on = a.pogo.active;
    a.toggle_pogo_mode();
    CHECK(pogo_on && !a.pogo.active && pilot_defaults_on(a), "Pogo hands back the same movement");

    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.grapple_enabled && a.apex_traversal_cfg.enabled,
          "Apex Playground still switches to Apex");
    a.reset_all_defaults();
    a.enter_apex_playground(true);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.grapple_enabled, "Apex Course still switches to Apex");
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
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
    CHECK(a.apex_traversal_cfg.game_climb && a.detailed_slide_active(), "Apex uses the game's climb and slide handling");
    a.set_qm_preset(QM_PRESET_APEX_CLASSIC);
    CHECK(a.grapple_enabled && a.apex_traversal_cfg.enabled && a.show_apex_hud && !a.apex_traversal_cfg.game_climb &&
              !a.detailed_slide_active() && a.apex_traversal_cfg.qt.max_rise == apex_rise,
          "the original port values keep grapple, HUD and their own climb");
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), out) &&
              out.qm_preset == 7 && out.apex_original_values, "the original port choice survives a settings round trip");
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC, "the playground keeps the original port values when they are chosen");
    // The choice belongs to Apex, so it outlasts a visit to another preset and a restart there
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    const SandboxSettings other = a.capture_settings();
    a.apex_original_values = false;
    a.apply_settings(other);
    CHECK(a.qm_preset == QM_PRESET_QUAKE_VQ3 && a.apex_preset() == QM_PRESET_APEX_CLASSIC, "the choice is saved while another preset is on");
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC, "and comes back with Apex");
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS, "the playground uses game data otherwise");
    // Files from before the choice had its own setting
    SandboxSettings old{};
    CHECK(deserialize_sandbox_settings_ini("settings_rev=14\nqm_preset=7\n", old), "an older file with preset 7 loads");
    a.apply_settings(old);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC && a.apex_original_values, "and opens Apex with the original port values");
    a.reset_all_defaults();
    CHECK(!a.apex_original_values && a.apex_preset() == QM_PRESET_APEX_LEGENDS, "defaults go back to game data");

    // Climbing a wall with no ledge in reach belongs to the game-data preset only
    for (qm_preset_id_t id : {QM_PRESET_APEX_LEGENDS, QM_PRESET_APEX_CLASSIC, QM_PRESET_TITANFALL2, QM_PRESET_QUAKE_CPMA}) {
        a.set_qm_preset(id);
        place(a, a.gym.apex_playground.tall_climb_walls[1].approach_pos + Vec3{0.0f, 1.0f, 0.0f}, 0.0f, {0.0f, 4.0f, 0.0f});
        bool climbed = false;
        for (int i = 0; i < 240; ++i) {
            InputFrame in = drive(1.0f);
            in.jump_pressed = in.jump_held = (i == 10);
            a.step_frame(in, 1.0f / 120.0f);
            climbed |= a.apex_traversal.is_climbing();
        }
        CHECK_F(climbed == (id == QM_PRESET_APEX_LEGENDS), "%s: tall wall %s", qm_preset_name(id), climbed ? "is climbed" : "is not climbed");
    }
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

// ---- Wall run or mantle? --------------------------------------------------------------------

struct WallTry {
    bool  mantled = false;   // a mantle started
    bool  ran = false;       // a wall run started
    int   switches = 0;      // times a wall run began: more than one means flicker
    bool  on_top = false;
    float along = 0.0f;      // speed along the wall at the end
};

// Fly at a wall that rises to lip_z. angle_deg is the view direction: 0 = along the wall, 90 = straight at it.
// side: +1 wall on +X, -1 on -X. strafe adds sideways stick toward the wall.
WallTry try_wall(SandboxApp& a, float face_x, float y, float lip_z, int side, float angle_deg, float rise, float speed,
                 float strafe = 0.0f, float sec = 0.5f, float gap = 0.25f) {
    const float s = static_cast<float>(side);
    const float ang = angle_deg * kDegToRad;
    float dx = std::sin(ang), dy = std::cos(ang);
    if (strafe > 0.0f) { // stick at 45 degrees while looking along the wall
        dx = dy = std::sqrt(0.5f);
    }
    place(a, {face_x - s * (0.35f + gap), y, lip_z - rise}, -s * ang, {s * dx * speed, dy * speed, 0.5f});
    WallTry r{};
    const float dt = 1.0f / 240.0f;
    for (int i = 0; i < static_cast<int>(sec / dt); ++i) {
        a.step_frame(drive(1.0f, strafe * s), dt);
        const bool m = a.apex_traversal.is_active();
        r.mantled = r.mantled || m;
        r.ran = r.ran || a.qm_state.wall_running;
        r.switches = std::max(r.switches, a.qm_state.wall_run_count);
    }
    r.on_top = a.player_char.on_ground && std::fabs(a.player_char.feet_pos.z - lip_z) < 0.15f;
    r.along = std::fabs(a.qm_state.vel[1]);
    return r;
}

void test_wall_run_beats_mantle(SandboxApp& a, bool verbose) {
    a.enter_pilot_course(true);
    const float yard = a.gym.pilot_course.yard_x;
    const float lane = a.gym.pilot_course.lane_x;
    const int normal_hz = a.physics_tick_hz;
    for (int hz : {30, 60, 120, 240}) {
        a.physics_tick_hz = hz;
        int stolen = 0, no_run = 0, flicker = 0, missed = 0, cases = 0, square = 0;
        for (int side : {-1, 1}) {
            const float face = yard + 2.2f * static_cast<float>(side); // tall wall, lip at 12 m
            for (float rise : {0.6f, 1.0f, 1.5f, 1.8f, 2.0f}) {
                for (float speed : {3.0f, 6.6f, 11.0f}) {
                    for (float angle : {5.0f, 15.0f, 30.0f, 45.0f}) {
                        const WallTry t = try_wall(a, face, 125.0f, 12.0f, side, angle, rise, speed);
                        ++cases;
                        stolen += t.mantled;
                        no_run += rise > 1.45f && !t.ran && speed * std::sin(angle * kDegToRad) > 0.8f;
                        flicker += t.switches > 1;
                        if (verbose && t.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f angle %.0f: mantle\n", hz, side, rise, speed, angle);
                    }
                    const WallTry t = try_wall(a, face, 125.0f, 12.0f, side, 0.0f, rise, speed, 1.0f);
                    ++cases;
                    stolen += t.mantled;
                    if (verbose && t.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f looking along, strafing in: mantle\n", hz, side, rise, speed);
                    for (float angle : {75.0f, 90.0f}) {
                        const WallTry q = try_wall(a, face, 125.0f, 12.0f, side, angle, rise, speed, 0.0f, 1.0f);
                        ++square;
                        missed += !q.mantled;
                        if (verbose && !q.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f angle %.0f: no mantle\n", hz, side, rise, speed, angle);
                    }
                }
            }
        }
        CHECK_F(stolen == 0, "%d Hz: %d of %d approaches along a wall were taken by a mantle", hz, stolen, cases);
        CHECK_F(no_run == 0, "%d Hz: %d approaches with room to wall run did not start one", hz, no_run);
        CHECK_F(flicker == 0, "%d Hz: %d approaches restarted the wall run", hz, flicker);
        CHECK_F(missed == 0, "%d Hz: %d of %d square approaches failed to mantle", hz, missed, square);

        // Running just under the top, both sides: forward held must not end the run
        for (int side : {-1, 1}) {
            const float face = yard + 2.2f * static_cast<float>(side);
            const WallTry t = try_wall(a, face, 118.0f, 12.0f, side, 20.0f, 1.9f, 8.0f, 0.0f, 1.2f);
            CHECK_F(t.ran && !t.mantled && t.along > 8.0f, "%d Hz: %s run under the lip continues at %.1f m/s", hz,
                    side < 0 ? "left" : "right", t.along);
        }

        // Low deck (lip at 2 m), both faces
        for (int side : {-1, 1}) {
            const float face = side > 0 ? lane - 6.0f : lane + 6.0f;
            const WallTry glance = try_wall(a, face, 197.0f, 2.0f, side, 25.0f, 1.2f, 6.6f);
            const WallTry square_on = try_wall(a, face, 204.0f, 2.0f, side, 85.0f, 1.2f, 6.6f, 0.0f, 0.8f);
            CHECK_F(!glance.mantled && square_on.on_top, "%d Hz: low deck, glancing past stays off, facing it mantles", hz);
        }

        // A lip above the 80 unit reach is not grabbed from below; the player climbs the wall first
        const WallTry high = try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 90.0f, 2.6f, 5.0f, 0.0f, 0.03f);
        CHECK_F(!high.mantled, "%d Hz: no grab at a lip 2.6 m up", hz);
        const WallTry over = try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 90.0f, 2.6f, 5.0f, 0.0f, 1.2f);
        CHECK_F(over.ran && over.mantled, "%d Hz: climbing squarely goes from wall run to mantle", hz);

        // Turning into the wall during a run asks for the mantle
        try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 15.0f, 1.9f, 6.6f);
        const bool running = a.qm_state.wall_running != 0;
        a.cam_yaw_rad = -kPi * 0.5f;
        bool grabbed = false;
        for (int i = 0; i < 192; ++i) {
            a.step_frame(drive(1.0f), 1.0f / 240.0f);
            grabbed = grabbed || a.apex_traversal.is_active();
        }
        CHECK_F(running && grabbed, "%d Hz: turning to face the wall mid-run mantles", hz);
    }
    a.physics_tick_hz = normal_hz;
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
    app.adv_persist_to_disk = false;
    test_default_movement(app);
    test_default_in_spawn_area_and_modes(app);
    app.fa_force_original_aim = true;
    test_preset_and_settings(app);
    test_wall_run_in_world(app);
    test_slides_in_world(app);
    test_mantle(app);
    test_wall_run_beats_mantle(app, verbose);
    test_course(app, verbose);
    app.shutdown();
    std::printf("\n=== Pilot Movement: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
