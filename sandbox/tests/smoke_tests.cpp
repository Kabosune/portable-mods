#include "control_helpers.h"
#include "advanced_trainer.h"
#include "aim_drills.h"
#include "duel_arena.h"
#include "gym_map.h"
#include "imgui_touch_logic.h"
#include "physics_world.h"
#include "pogo_mode.h"
#include "range_discs.h"
#include "range_dummy.h"
#include "sandbox_settings.h"
#include "shader_preamble.h"
#include "touch_input_adapter.h"
#include "weapon_audio.h"
#include "qm_physics.h"
#include "weapons.h"
#include "weighty_aim.h"
#include "free_aim.h"
#if !defined(SB_WITH_FPV) || SB_WITH_FPV
#  include "libfpv.h"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int g_pass = 0;
static int g_fail = 0;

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

static void test_gym_and_jolt_physics(const sb::GymMap& gym, sb::PhysicsWorld& physics) {
    CHECK(gym.static_mesh.vertices.size() > 200, "Gym mesh has substantial geometry");
    CHECK(gym.static_mesh.indices.size() >= 300 && (gym.static_mesh.indices.size() % 3 == 0),
          "Gym mesh has valid triangle index count");
    bool only_moving = gym.targets.size() == 3;
    for (const auto& t : gym.targets) only_moving = only_moving && t.moving;
    CHECK(only_moving, "Aiming range keeps its 3 moving targets; the static plates in the dummy rows were replaced by clay discs");

    bool all_finite = true;
    for (const auto& v : gym.static_mesh.vertices) {
        if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2]) ||
            !std::isfinite(v.normal[0]) || !std::isfinite(v.normal[1]) || !std::isfinite(v.normal[2])) {
            all_finite = false;
            break;
        }
    }
    CHECK(all_finite, "All gym vertices and normals are finite");

    // 1. Raycast flat floor at hub spawn
    const sb::RaycastHit floor_hit = physics.raycast_world({0.0f, -6.0f, 3.0f}, {0.0f, 0.0f, -1.0f}, 10.0f);
    CHECK(floor_hit.hit && std::fabs(floor_hit.point.z - 0.04f) < 0.1f && floor_hit.normal.z > 0.99f,
          "Jolt downward raycast hits flat floor with +Z normal");

    // 2. Raycast 30-deg surf ramp (ramp30_sample_xy)
    const sb::RaycastHit ramp_hit = physics.raycast_world(
        {gym.ramp30_sample_xy.x, gym.ramp30_sample_xy.y, 12.0f}, {0.0f, 0.0f, -1.0f}, 20.0f);
    const float ramp_angle_deg = std::acos(std::clamp(ramp_hit.normal.z, -1.0f, 1.0f)) * sb::kRadToDeg;
    CHECK(ramp_hit.hit && std::fabs(ramp_angle_deg - 30.0f) < 1.5f && ramp_hit.normal.y < -0.45f,
          "Jolt raycast on 30-deg surf ramp reports ~30 deg downhill slope normal");

    // 3. Raycast wall-bounce corridor wall
    const sb::RaycastHit wall_hit = physics.raycast_world(gym.wall_lane_center, {1.0f, 0.0f, 0.0f}, 6.0f);
    CHECK(wall_hit.hit && wall_hit.normal.x < -0.95f && std::fabs(wall_hit.normal.z) < 0.05f,
          "Jolt horizontal raycast hits wall-bounce corridor wall with inward -X normal");

    // 4. Hitscan raycast passes the (now empty) 10 m dummy row and hits the Strafe Near target at (0, 31, 1.6)
    const sb::RaycastHit target_hit = physics.raycast_hitscan(
        {0.0f, 14.0f, 1.5f}, {0.0f, 1.0f, 0.0f}, 50.0f, gym.targets);
    CHECK(target_hit.hit && target_hit.target_id == 9 && std::fabs(target_hit.distance - 16.86f) < 0.3f,
          "Hitscan raycast crosses the clear 10 m dummy row and hits Strafe Near with accurate distance and target ID");

    // 5. Capsule sweep on flat floor + crouch height transition
    physics.teleport_player({-18.0f, -20.0f, 0.25f});
    sb::CharacterMoveResult ch{};
    for (int i = 0; i < 30; ++i) {
        ch = physics.step_character({0.0f, 6.0f, -2.0f}, 1.0f / 120.0f, false, false);
    }
    CHECK(ch.on_ground && ch.feet_pos.y > -19.0f && ch.slope_normal.z > 0.99f,
          "Jolt CharacterVirtual walks cleanly on flat runway");

    // Crouch-slide into low tunnel at (-41, -14, clearance=1.35m)
    physics.teleport_player({-41.0f, -21.0f, 0.05f});
    for (int i = 0; i < 80; ++i) {
        ch = physics.step_character({0.0f, 8.0f, -1.0f}, 1.0f / 120.0f, true, false);
    }
    CHECK(ch.crouching && ch.feet_pos.y > -16.5f,
          "Jolt CharacterVirtual crouches smoothly through 1.35m crouch-slide tunnel");

    // While inside the tunnel, requesting uncrouch must stay crouched due to overhead clearance
    ch = physics.step_character({0.0f, 0.0f, -1.0f}, 1.0f / 120.0f, false, false);
    CHECK(ch.crouching, "Jolt CharacterVirtual blocks uncrouch under low tunnel ceiling");

    // Regression (P0-3): Jumping into low tunnel ceiling must clip upward velocity (no ceiling glue)
    sb::CharacterMoveResult ceil_res{};
    for (int i = 0; i < 20; ++i) {
        ceil_res = physics.step_character({0.0f, 0.0f, 7.0f}, 1.0f / 120.0f, true, true);
    }
    CHECK(ceil_res.velocity.z < 0.25f,
          "Jolt ceiling contact clips upward velocity (no ceiling glue)");

    // Regression (P0-3): Running head-first into corridor wall must clip into-wall velocity (no phantom speed)
    physics.teleport_player({-47.55f, 9.0f, 0.05f});
    sb::CharacterMoveResult wall_res{};
    for (int i = 0; i < 20; ++i) {
        wall_res = physics.step_character({9.5f, 0.0f, 0.0f}, 1.0f / 120.0f, false, false);
    }
    CHECK(std::fabs(wall_res.velocity.x) < 0.25f,
          "Jolt wall contact clips into-wall velocity (no phantom speedometer velocity)");

    // Regression (P2-1): Movement Wing access ramp top connects flush to connecting walkway (Z ~= 4.0m)
    const sb::RaycastHit access_top = physics.raycast_world({-17.0f, 23.4f, 10.0f}, {0.0f, 0.0f, -1.0f}, 15.0f);
    const sb::RaycastHit walkway_hit = physics.raycast_world({-17.0f, 24.5f, 10.0f}, {0.0f, 0.0f, -1.0f}, 15.0f);
    CHECK(access_top.hit && walkway_hit.hit && std::fabs(access_top.point.z - walkway_hit.point.z) < 0.25f,
          "Movement Wing access ramp connects flush to top connecting walkway");
}

static void test_input_latch_and_fpv_gamepad_mapper() {
    // Regression (P1-1): Latched edges survive 0-substep frames when render FPS > physics tick Hz
    sb::InputEdgeLatch latch{};
    const float fixed_dt = 1.0f / 60.0f;
    const float frame_dt = 1.0f / 240.0f;
    float accum = 0.0f;
    int substeps_executed = 0;
    bool delivered_jump = false, delivered_crouch = false, delivered_dash = false;

    for (int frame = 0; frame < 5; ++frame) {
        if (frame == 0) {
            latch.accumulate(true, true, true); // Press on frame 0 (accum = 1/240 < 1/60 -> 0 substeps!)
        } else {
            latch.accumulate(false, false, false);
        }
        accum += frame_dt;
        while (accum >= fixed_dt) {
            substeps_executed++;
            if (latch.jump_pressed)   delivered_jump   = true;
            if (latch.crouch_pressed) delivered_crouch = true;
            if (latch.dash_pressed)   delivered_dash   = true;
            latch.clear();
            accum -= fixed_dt;
        }
        if (frame < 3) {
            CHECK(substeps_executed == 0 && latch.jump_pressed && latch.crouch_pressed && latch.dash_pressed,
                  "InputEdgeLatch retains jump/crouch/dash across 0-substep render frames");
        }
    }
    CHECK(substeps_executed == 1 && delivered_jump && delivered_crouch && delivered_dash && !latch.jump_pressed,
          "InputEdgeLatch delivers all latched edges on next physics substep then clears cleanly");

    // Regression (P0-2): Mode-2 self-centering gamepad throttle & latched arm/turtle switches
    sb::FpvGamepadRcMapper rc{};
    float ch[10] = {};
    sb::FpvGamepadInput neutral{};
    rc.map_channels(neutral, true, true, ch);
    CHECK(ch[2] <= -0.99f && ch[4] < 0.0f && ch[7] < 0.0f,
          "Gamepad Mode-2 self-centering center stick maps to -1.0 idle throttle and disarmed");

    // Press South -> arms; release South & center sticks -> stays armed (no mid-air disarm!)
    sb::FpvGamepadInput press_arm{};
    press_arm.btn_arm = true;
    press_arm.left_y  = 0.0f;
    rc.map_channels(press_arm, true, true, ch);
    CHECK(ch[4] > 0.5f && ch[2] <= -0.99f,
          "Gamepad South press toggles armed ON while centered stick keeps idle throttle");

    rc.map_channels(neutral, true, true, ch);
    CHECK(ch[4] > 0.5f && ch[2] <= -0.99f,
          "Releasing South and centering sticks keeps drone armed (latched toggle)");

    // Half-up left stick gives mid throttle (~0.0), full-up gives +1.0, down stays idle -1.0
    sb::FpvGamepadInput half_up{};
    half_up.left_y = 0.54f;
    rc.map_channels(half_up, true, true, ch);
    CHECK(ch[2] > -0.15f && ch[2] < 0.20f,
          "Self-centering gamepad half-up stick maps near mid throttle");

    sb::FpvGamepadInput full_up{};
    full_up.left_y = 1.0f;
    rc.map_channels(full_up, true, true, ch);
    CHECK(ch[2] > 0.99f, "Self-centering gamepad full-up stick maps to +1.0 full throttle");

    // Second South press disarms
    rc.map_channels(press_arm, true, true, ch);
    CHECK(ch[4] < -0.5f, "Second South press disarms drone");

    // Turtle latch (North)
    sb::FpvGamepadInput press_turtle{};
    press_turtle.btn_turtle = true;
    rc.map_channels(press_turtle, true, true, ch);
    rc.map_channels(neutral, true, true, ch);
    CHECK(ch[7] > 0.5f, "Gamepad North press latches turtle mode ON across button release");

    // Non-centering throttle gimbal option passes [-1, +1] directly
    rc.non_centering_throttle = true;
    rc.map_channels(neutral, true, true, ch);
    CHECK(std::fabs(ch[2]) < 0.01f, "Non-centering throttle gimbal maps 0.0 stick to 0.0 mid throttle");

    // Regression (P0-1): KeyPulseTimer holds synthetic Enter/Turtle pulse across triggering frame and >= 25 ms
    sb::KeyPulseTimer enter_pulse{};
    sb::KeyPulseTimer turtle_pulse{};
    enter_pulse.trigger();
    turtle_pulse.trigger();
    // Same-frame advance (even with a 33 ms frame dt) must NOT drop the pulse immediately
    const bool same_frame_enter  = enter_pulse.advance(0.033f);
    const bool same_frame_turtle = turtle_pulse.advance(0.033f);
    CHECK(!same_frame_enter && enter_pulse.active && !same_frame_turtle && turtle_pulse.active,
          "KeyPulseTimer holds synthetic Enter/Turtle key down across triggering frame regardless of dt");

    // Advance 24 ms total across 3 x 8 ms frames -> still held (< 25 ms)
    bool released_early = false;
    for (int i = 0; i < 3; ++i) {
        released_early = released_early || enter_pulse.advance(0.008f) || turtle_pulse.advance(0.008f);
    }
    CHECK(!released_early && enter_pulse.active && turtle_pulse.active,
          "KeyPulseTimer keeps synthetic Enter/Turtle key down for < 25 ms elapsed");

    // Crossing 25 ms (total 26 ms) emits key-up once and clears
    const bool rel_enter  = enter_pulse.advance(0.002f);
    const bool rel_turtle = turtle_pulse.advance(0.002f);
    const bool rel_again  = enter_pulse.advance(0.016f) || turtle_pulse.advance(0.016f);
    CHECK(rel_enter && rel_turtle && !enter_pulse.active && !turtle_pulse.active && !rel_again,
          "KeyPulseTimer releases synthetic Enter/Turtle key once after >= 25 ms and stays clear");
}

static void test_quake_movement_integration(const sb::GymMap& gym, sb::PhysicsWorld& physics) {
    // Verify all 6 presets step deterministically and accelerate on ground
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        qm_params_t params{};
        qm_preset_defaults(static_cast<qm_preset_id_t>(p), &params);
        qm_state_t st{};
        qm_state_init(&st, &params);
        qm_input_t in{};
        in.dt_sec       = 1.0f / 120.0f;
        in.wish_forward = 1.0f;
        in.on_ground    = 1;
        in.slope_normal[2] = 1.0f;
        for (int i = 0; i < 60; ++i) {
            qm_step(&params, &in, &st, &st);
        }
        CHECK(st.horiz_speed > params.max_speed * 0.85f && std::isfinite(st.horiz_speed),
              (std::string("qm_physics preset accelerates cleanly: ") + qm_preset_name(static_cast<qm_preset_id_t>(p))).c_str());
    }

    // Apex downhill 30-deg slope surf using real Jolt ramp normal
    qm_params_t apex{};
    qm_preset_defaults(QM_PRESET_APEX_LEGENDS, &apex);
    qm_state_t st{};
    qm_state_init(&st, &apex);
    const sb::RaycastHit ramp_hit = physics.raycast_world(
        {gym.ramp30_sample_xy.x, gym.ramp30_sample_xy.y, 12.0f}, {0.0f, 0.0f, -1.0f}, 20.0f);
    st.vel[1] = -apex.sprint_speed; // Moving downhill (-Y)
    qm_input_t surf_in{};
    surf_in.dt_sec         = 1.0f / 120.0f;
    surf_in.wish_forward   = 1.0f;
    surf_in.cam_yaw_rad    = sb::kPi; // Facing -Y (downhill)
    surf_in.crouch_held    = 1;
    surf_in.crouch_pressed = 1;
    surf_in.on_ground      = 1;
    surf_in.slope_normal[0] = ramp_hit.normal.x;
    surf_in.slope_normal[1] = ramp_hit.normal.y;
    surf_in.slope_normal[2] = ramp_hit.normal.z;
    const float initial_spd = qm_horiz_speed(st.vel);
    for (int i = 0; i < 90; ++i) {
        qm_step(&apex, &surf_in, &st, &st);
        surf_in.crouch_pressed = 0;
    }
    CHECK(st.sliding != 0 && st.horiz_speed > initial_spd + 2.0f,
          "Apex crouch-slide accelerates downhill using real Jolt 30-deg ramp normal");

    // Wall-bounce using real Jolt wall_probe callback beside the right wall of the corridor (X = -47.0)
    qm_state_t wb{};
    qm_state_init(&wb, &apex);
    wb.pos[0] = -47.6f; // ~0.6m from wall face at X = -47.0
    wb.pos[1] = 9.0f;
    wb.pos[2] = 1.2f;
    wb.vel[0] = 3.0f;
    wb.vel[2] = 1.0f;
    qm_input_t wb_in{};
    wb_in.dt_sec         = 1.0f / 120.0f;
    wb_in.cam_yaw_rad    = 0.0f;
    wb_in.jump_held      = 1;
    wb_in.jump_pressed   = 1;
    wb_in.on_ground      = 0;
    wb_in.wall_probe     = &sb::PhysicsWorld::qm_wall_probe_callback;
    wb_in.wall_probe_ctx = &physics;
    const qm_state_t wb_start = wb;
    qm_params_t port{};
    qm_preset_defaults(QM_PRESET_APEX_CLASSIC, &port);
    qm_step(&port, &wb_in, &wb, &wb);
    CHECK(wb.wall_bounced != 0 && wb.vel[0] < -2.0f && wb.vel[2] > 3.0f,
          "qm_physics wall-bounce triggers off Jolt corridor wall and pushes player outward + upward");

    // The game's rule needs a look at the wall as well
    wb = wb_start;
    qm_step(&apex, &wb_in, &wb, &wb);
    const bool looking_away = wb.wall_bounced != 0;
    wb = wb_start;
    wb.pos[0] = -47.4f;
    wb_in.cam_yaw_rad = -0.5f * sb::kPi;
    qm_step(&apex, &wb_in, &wb, &wb);
    CHECK(!looking_away && wb.wall_bounced != 0 && wb.vel[0] < -2.0f && wb.vel[2] > 3.0f,
          "Apex wall-bounce triggers off the same wall only when looking at it");
}

static void test_weighty_aim_and_free_aim_composition() {
    wa_player_t wa{};
    wa_player_init(&wa);
    wa_select_curve(&wa.stick_cfg, WA_CURVE_CUSTOM1);

    // Verify curve graph generation
    wa_curve_graph_t graph{};
    wa_build_curve_graph(&wa.stick_cfg, 0.5f, 65, &graph);
    CHECK(graph.sample_count == 65 && graph.has_custom_handles == 1 && graph.has_live_marker == 1,
          "wa_build_curve_graph populates 65 samples, custom handles, and live marker");

    // Compose weighty-aim stick + gyro -> free-aim Weighty preset
    fa_profile_bank_t bank{};
    fa_profile_bank_init(&bank);
    fa_profile_apply_preset(&bank, FA_PRESET_WEIGHTY);
    fa_state_t fa_st{};
    fa_reset_state(&fa_st);
    fa_output_t fa_out{};

    const float dt = 1.0f / 120.0f;
    wa.gyro_cfg.mode = WA_GYRO_ALWAYS;
    wa.gyro_state.calibrated = 1;
    wa_gyro_sensor_t sensor{};
    sensor.available     = 1;
    sensor.gyro_deg_s[0] = 10.0f;
    sensor.gyro_deg_s[1] = -25.0f; // +right yaw in weighty_aim
    sensor.accel[1]      = 9.81f;

    for (int i = 0; i < 30; ++i) {
        float stick_rate[2] = {};
        wa_process_stick(&wa.stick_cfg, &wa.stick_state, 0.65f, 0.15f, dt, 0, stick_rate);
        float gyro_deg[2] = {};
        wa_process_gyro(&wa.gyro_cfg, &wa.gyro_state, &sensor, 0, 1, 0, dt, 0, gyro_deg);

        fa_input_t fin{};
        fin.stick_deg[0]           = stick_rate[0] * 210.0f * dt;
        fin.stick_deg[1]           = stick_rate[1] * 210.0f * dt;
        fin.gyro_deg[0]            = gyro_deg[0];
        fin.gyro_deg[1]            = gyro_deg[1];
        fin.stick_deflection       = std::hypot(0.65f, 0.15f);
        fin.full_stick_deg_per_sec = 210.0f;
        fin.dt_sec                 = dt;
        fin.gameplay_active        = 1;
        fin.fov_scale              = fa_fov_scale(75.0f, 75.0f);
        fa_step(&bank.cfg, &fa_st, &fin, 0, &fa_out);
    }

    CHECK(fa_out.active == 1 && fa_out.reticle_deg[0] > 0.5f && fa_out.cam_delta_deg[0] > 0.0f,
          "weighty_aim -> free_aim composition drives unlocked reticle and camera delta");

    fa_debug_info_t dbg{};
    fa_get_debug_info(&fa_st, &dbg);
    CHECK(dbg.active == 1 && dbg.zone_x > 1.0f && dbg.zone_y > 1.0f,
          "fa_get_debug_info reports valid active ellipse and reticle telemetry");

    float ndc[2] = {};
    fa_project_reticle_ndc(fa_out.reticle_deg, 75.0f, 16.0f / 9.0f, ndc);
    CHECK(std::isfinite(ndc[0]) && std::isfinite(ndc[1]) && ndc[0] > 0.0f && ndc[0] < 0.97f,
          "fa_project_reticle_ndc maps reticle offset cleanly into screen NDC");

    char csv_hdr[256] = {}, csv_row[512] = {};
    const float in_d[2] = {1.0f, 0.2f}, cam_d[2] = {12.0f, 3.0f};
    const int hlen = fa_format_telemetry_csv_header(csv_hdr, sizeof(csv_hdr));
    const int rlen = fa_format_telemetry_csv_row(csv_row, sizeof(csv_row), 0.25f, dt, &bank.cfg, &fa_st, in_d, &fa_out, cam_d, 75.0f);
    CHECK(hlen > 20 && rlen > 20, "free-aim CSV telemetry header and row format cleanly");

    // Regression: the crosshair's WORLD aim must not be dragged after a slow steady gyro pan
    // (auto-calibrate used to learn the pan as drift and creep the aim back once the hand stopped).
    // Real pipeline with sandbox gyro defaults (auto-calibrate ON), stick at rest, 60 and 144 Hz,
    // Always On and While Aiming. Tracks world aim = camera yaw + reticle offset every frame; the
    // on-screen offset may ease back to centre (Catch-Up is world-stable), the world aim may not.
    for (const float hz : {60.0f, 144.0f}) {
        for (const int while_aiming : {0, 1}) {
            wa_player_t g{};
            wa_player_init(&g);
            sb::apply_sandbox_gyro_defaults(g.gyro_cfg);
            g.gyro_cfg.mode         = while_aiming ? WA_GYRO_AIMING : WA_GYRO_ALWAYS;
            g.gyro_state.calibrated = 1;
            fa_profile_bank_t gb{};
            fa_profile_bank_init(&gb);
            fa_profile_apply_preset(&gb, FA_PRESET_WEIGHTY);
            fa_state_t gst{};
            fa_reset_state(&gst);
            fa_output_t gout{};
            const float gdt = 1.0f / hz;
            wa_gyro_sensor_t gs{};
            gs.available = 1;
            gs.accel[1]  = 9.81f;
            float cam = 0.0f, settled = 0.0f, max_drift = 0.0f;
            bool have_settled = false;
            const int frames = static_cast<int>(5.0f * hz);
            for (int i = 0; i < frames; ++i) {
                const float t = static_cast<float>(i) * gdt;
                // 3 deg/s steady pan right for 2 s, then a still hand (light tremor throughout)
                gs.gyro_deg_s[1] = (t < 2.0f ? -3.0f : 0.0f) + ((i & 1) ? 0.1f : -0.1f);
                float gd[2] = {};
                wa_process_gyro(&g.gyro_cfg, &g.gyro_state, &gs, while_aiming, 0, 0, gdt, 0, gd);
                fa_input_t fin{};
                fin.gyro_deg[0] = gd[0];
                fin.gyro_deg[1] = gd[1];
                fin.full_stick_deg_per_sec = 210.0f;
                fin.dt_sec = gdt;
                fin.aiming = while_aiming;
                fin.gameplay_active = 1;
                fin.fov_scale = 1.0f;
                fa_step(&gb.cfg, &gst, &fin, 0, &gout);
                cam += gout.cam_delta_deg[0];
                const float world = cam + gout.reticle_deg[0];
                if (t >= 2.5f) { // hand stopped at 2.0 s; allow 0.5 s for the reticle spring to settle
                    if (!have_settled) { settled = world; have_settled = true; }
                    max_drift = std::max(max_drift, std::fabs(world - settled));
                }
            }
            CHECK(have_settled && settled > 5.0f && max_drift < 0.15f,
                  "Crosshair world aim holds after a slow gyro pan (auto-calibrate on, 60/144 Hz, Always On/While Aiming)");
        }
    }
}

#if !defined(SB_WITH_FPV) || SB_WITH_FPV
static void test_libfpv_integration(const sb::GymMap& gym) {
    const std::string tmp_dir = (std::filesystem::temp_directory_path() / "portable_mods_sandbox_fpv_test").string();
    std::filesystem::create_directories(tmp_dir);

    fpv_global_config cfg{};
    fpv_global_config_defaults(&cfg);
    cfg.data_dir               = tmp_dir.c_str();
    cfg.coords.right           = FPV_AXIS_POS_X;
    cfg.coords.up              = FPV_AXIS_POS_Z;
    cfg.coords.forward         = FPV_AXIS_POS_Y;
    cfg.coords.units_per_meter = 1.0f;
    cfg.timing                 = FPV_TIMING_MANUAL;
    cfg.flags                  = FPV_INIT_NO_DEVICE_INPUT | FPV_INIT_NO_CONFIGURATOR;

    const fpv_result init_res = fpv_global_init(&cfg);
    CHECK(init_res == FPV_OK, "libfpv initializes cleanly in Z-up manual timing mode");
    if (init_res != FPV_OK) {
        std::fprintf(stderr, "  libfpv error: %s\n", fpv_last_error());
        return;
    }

    fpv_mesh mesh{};
    mesh.positions      = gym.static_mesh.vertices[0].pos;
    mesh.vertex_count   = static_cast<uint32_t>(gym.static_mesh.vertices.size());
    mesh.vertex_stride  = sizeof(sb::GymVertex);
    mesh.indices        = gym.static_mesh.indices.data();
    mesh.triangle_count = static_cast<uint32_t>(gym.static_mesh.indices.size() / 3);
    CHECK(fpv_static_surfaces_load(&mesh, 1) == FPV_OK,
          "fpv_static_surfaces_load accepts unified Testing Gym triangles");

    fpv_drone_desc desc{};
    fpv_drone_desc_defaults(&desc);
    desc.position[0] = gym.drone_spawn.x;
    desc.position[1] = gym.drone_spawn.y;
    desc.position[2] = gym.drone_spawn.z + 1.0f; // Drop 1m onto launch pad to verify gravity + collision
    fpv_drone* drone = nullptr;
    CHECK(fpv_drone_create(&desc, &drone) == FPV_OK && drone != nullptr,
          "fpv_drone_create spawns drone in FPV Yard");

    if (drone) {
        CHECK(fpv_audio_configure(48000, 2) == FPV_OK, "fpv_audio_configure configures 48kHz stereo");

        fpv_frame frame{};
        frame.struct_size = sizeof(frame);
        for (int i = 0; i < 60; ++i) {
            fpv_step(1.0f / 60.0f);
            fpv_drone_tick(drone, 1.0f / 60.0f, &frame);
        }
        CHECK(frame.sim_time > 0.5 && std::isfinite(frame.position[2]) && frame.position[2] >= 0.0f && frame.position[2] < 1.2f,
              "libfpv steps Betaflight SimITL and lands drone cleanly on Testing Gym launch pad");

        std::vector<float> pcm(512 * 2, 0.0f);
        const uint32_t got = fpv_audio_read(pcm.data(), 512);
        bool audio_finite = true;
        for (float s : pcm) {
            if (!std::isfinite(s)) { audio_finite = false; break; }
        }
        CHECK(got == 512 && audio_finite, "fpv_audio_read returns 512 finite stereo PCM frames");

        // Regression (P0-1): Keyboard FPV mode with no resting throttle override arms cleanly on Enter
        fpv_input_clear_channels();
        fpv_input_key(FPV_KEY_ENTER, 1);
        for (int i = 0; i < 6; ++i) {
            fpv_step(1.0f / 60.0f);
            fpv_drone_tick(drone, 1.0f / 60.0f, &frame);
        }
        fpv_input_key(FPV_KEY_ENTER, 0);
        for (int i = 0; i < 20; ++i) {
            fpv_step(1.0f / 60.0f);
            fpv_drone_tick(drone, 1.0f / 60.0f, &frame);
        }
        CHECK(frame.channels[2] <= -0.95f && (frame.flags & FPV_DRONE_ARMED) != 0,
              "Keyboard FPV Enter arms Betaflight cleanly with idle -1.0 throttle (no THROTTLE block)");

        // Disarm cleanly after arm test using KeyPulseTimer (>= 25 ms hold across frames)
        {
            sb::KeyPulseTimer disarm_pulse{};
            fpv_input_key(FPV_KEY_ENTER, 1);
            disarm_pulse.trigger();
            const float step_dt = 1.0f / 60.0f;
            for (int i = 0; i < 12; ++i) {
                if (disarm_pulse.advance(step_dt)) {
                    fpv_input_key(FPV_KEY_ENTER, 0);
                }
                fpv_step(step_dt);
                fpv_drone_tick(drone, step_dt, &frame);
            }
            CHECK(!disarm_pulse.active && (frame.flags & FPV_DRONE_ARMED) == 0,
                  "Keyboard FPV reset disarm pulse (>= 25 ms) reliably disarms libfpv");
        }

        // Regression: FPV drone reset restores exact upright launch-pad pose, zero velocity, and disarmed state
        {
            // Push drone off the launch pad with strong linear velocity while armed via host channels
            float armed_ch[FPV_CHANNEL_COUNT] = {};
            armed_ch[0] = 0.4f;
            armed_ch[1] = 0.3f;
            armed_ch[2] = 0.2f;
            armed_ch[4] = 1.0f; // Armed
            armed_ch[5] = 1.0f;
            fpv_input_set_channels(armed_ch, FPV_CHANNEL_COUNT);
            const float launch_vel[3] = {8.0f, 6.0f, 9.0f};
            fpv_drone_push(drone, launch_vel, 1);
            for (int i = 0; i < 30; ++i) {
                fpv_step(1.0f / 60.0f);
                fpv_drone_tick(drone, 1.0f / 60.0f, &frame);
            }
            const float displaced_dist = std::hypot(frame.position[0] - gym.drone_spawn.x,
                                                    frame.position[1] - gym.drone_spawn.y);
            CHECK(displaced_dist > 1.0f, "Drone displaces away from launch pad after push & flight");

            // Execute full reset: disarm host channels to idle throttle, repair, and reset to upright launch-pad pose
            float disarmed_ch[FPV_CHANNEL_COUNT] = {};
            disarmed_ch[2] = -1.0f; // Idle throttle
            disarmed_ch[4] = -1.0f; // Disarmed
            disarmed_ch[5] =  1.0f;
            disarmed_ch[6] = -1.0f;
            disarmed_ch[7] = -1.0f;
            disarmed_ch[8] =  1.0f;
            disarmed_ch[9] = -1.0f;
            fpv_input_set_channels(disarmed_ch, FPV_CHANNEL_COUNT);
            fpv_drone_repair(drone);
            const float spawn_pos[3] = {gym.drone_spawn.x, gym.drone_spawn.y, gym.drone_spawn.z};
            const float upright_q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            fpv_drone_reset(drone, spawn_pos, upright_q);
            for (int i = 0; i < 6; ++i) {
                fpv_step(1.0f / 60.0f);
                fpv_drone_tick(drone, 1.0f / 60.0f, &frame);
            }

            const float pos_err = std::sqrt(
                (frame.position[0] - gym.drone_spawn.x) * (frame.position[0] - gym.drone_spawn.x) +
                (frame.position[1] - gym.drone_spawn.y) * (frame.position[1] - gym.drone_spawn.y) +
                (frame.position[2] - gym.drone_spawn.z) * (frame.position[2] - gym.drone_spawn.z));
            const float lin_spd = std::sqrt(
                frame.velocity[0] * frame.velocity[0] +
                frame.velocity[1] * frame.velocity[1] +
                frame.velocity[2] * frame.velocity[2]);
            const float ang_spd = std::sqrt(
                frame.angular_velocity[0] * frame.angular_velocity[0] +
                frame.angular_velocity[1] * frame.angular_velocity[1] +
                frame.angular_velocity[2] * frame.angular_velocity[2]);
            const bool upright = std::fabs(frame.rotation[3]) > 0.99f &&
                                 std::fabs(frame.rotation[0]) < 0.08f &&
                                 std::fabs(frame.rotation[1]) < 0.08f;
            CHECK(pos_err < 0.25f && upright && lin_spd < 0.5f && ang_spd < 0.5f &&
                  (frame.flags & FPV_DRONE_ARMED) == 0 && frame.channels[2] <= -0.95f,
                  "FPV drone reset restores upright launch-pad pose, zero velocity, and disarmed idle state");
            fpv_input_clear_channels();
        }

        fpv_drone_delete(drone);
    }

    fpv_static_surfaces_clear();
    fpv_global_terminate();
}
#endif // SB_WITH_FPV

static void test_weapon_fire_and_audio_synth() {
    // 1. Continuous auto-fire cadence at 600 RPM = 10 shots/sec
    sb::WeaponFireController wf{};
    CHECK(wf.auto_fire && std::fabs(wf.fire_rpm - 600.0f) < 0.01f,
          "WeaponFireController defaults to Continuous Full-Auto at 600 RPM");

    const float dt = 1.0f / 60.0f;
    int shots_600 = 0;
    for (int f = 0; f < 60; ++f) {
        shots_600 += wf.update(dt, true, true, f == 0);
    }
    CHECK(shots_600 == 10, "Continuous fire at 600 RPM fires exactly 10 shots over 1.0 second");

    // 2. Continuous auto-fire cadence at 1200 RPM = 20 shots/sec
    wf.reset();
    wf.fire_rpm = 1200.0f;
    int shots_1200 = 0;
    for (int f = 0; f < 60; ++f) {
        shots_1200 += wf.update(dt, true, true, f == 0);
    }
    CHECK(shots_1200 == 20, "Continuous fire at 1200 RPM fires exactly 20 shots over 1.0 second");

    // 3. Releasing & immediately re-pressing respects cooldown (no double-fire burst exploit)
    wf.reset();
    wf.fire_rpm = 600.0f; // 0.10s interval
    const int first = wf.update(dt, true, true, true);
    const int release_f = wf.update(dt, true, false, false); // cooldown ~0.083s
    const int repress_early = wf.update(dt, true, true, true); // cooldown ~0.067s -> must NOT double-fire
    CHECK(first == 1 && release_f == 0 && repress_early == 0,
          "Quick release/re-press respects remaining RPM cooldown (no burst exploit)");

    // Waiting past cooldown fires immediately on next press (no dropped first shot)
    for (int f = 0; f < 8; ++f) wf.update(dt, true, false, false);
    const int fresh_press = wf.update(dt, true, true, true);
    CHECK(fresh_press == 1, "Fresh press after cooldown expires fires immediately with zero dropped shot");

    // 4. Semi-auto fires exactly 1 shot per rising-edge press even when trigger stays held
    wf.reset();
    wf.auto_fire = false;
    int semi_shots = 0;
    for (int f = 0; f < 30; ++f) {
        semi_shots += wf.update(dt, true, true, f == 0);
    }
    CHECK(semi_shots == 1, "Semi-auto fires exactly 1 shot per press even while trigger is held");

    // 5. Procedural WeaponAudioSynth: gunshot produces finite, non-zero samples and decays to silence
    sb::WeaponAudioSynth synth{};
    synth.set_volume(0.8f);
    synth.set_muted(false);
    synth.trigger_gunshot();

    std::vector<float> buf(4800 * 2, 0.0f); // 100 ms
    synth.render_stereo(buf.data(), 4800);
    bool all_finite = true;
    float peak_abs = 0.0f;
    for (float s : buf) {
        if (!std::isfinite(s) || std::fabs(s) > 1.0001f) all_finite = false;
        peak_abs = std::max(peak_abs, std::fabs(s));
    }
    CHECK(all_finite && peak_abs > 0.1f,
          "Procedural gunshot synth generates finite, non-zero stereo PCM within [-1, +1]");

    // Advance past 120 ms total -> must decay cleanly to exact silence
    std::vector<float> tail(2048 * 2, 0.0f);
    synth.render_stereo(tail.data(), 2048); // covers 100..142 ms
    std::vector<float> after(512 * 2, 1.0f);
    synth.render_stereo(after.data(), 512);
    float after_peak = 0.0f;
    for (float s : after) after_peak = std::max(after_peak, std::fabs(s));
    CHECK(after_peak == 0.0f && synth.active_voice_count() == 0,
          "Procedural gunshot voice decays cleanly to exact silence");

    // 6. Hit-confirm audio produces finite, non-zero ping and decays cleanly to silence
    synth.set_hit_confirm_enabled(true);
    synth.trigger_hit_confirm();
    std::vector<float> hit_buf(2048 * 2, 0.0f); // ~42.7 ms (> 36 ms voice)
    synth.render_stereo(hit_buf.data(), 2048);
    bool hit_finite = true;
    float hit_peak = 0.0f;
    for (float s : hit_buf) {
        if (!std::isfinite(s) || std::fabs(s) > 1.0001f) hit_finite = false;
        hit_peak = std::max(hit_peak, std::fabs(s));
    }
    std::vector<float> hit_after(256 * 2, 1.0f);
    synth.render_stereo(hit_after.data(), 256);
    float hit_after_peak = 0.0f;
    for (float s : hit_after) hit_after_peak = std::max(hit_after_peak, std::fabs(s));
    CHECK(hit_finite && hit_peak > 0.05f && hit_after_peak == 0.0f,
          "Procedural hit-confirm synth produces finite non-zero ping and decays to silence");

    // 7. Overlapping rapid fire stress test remains soft-limited & finite
    for (int i = 0; i < 8; ++i) synth.trigger_gunshot();
    synth.trigger_hit_confirm();
    std::vector<float> stress(1024 * 2, 0.0f);
    synth.render_stereo(stress.data(), 1024);
    bool stress_ok = true;
    for (float s : stress) {
        if (!std::isfinite(s) || std::fabs(s) > 1.0f) { stress_ok = false; break; }
    }
    CHECK(stress_ok, "Rapid overlapping gunshots stay finite and soft-limited within [-1, +1]");
}

static void test_sandbox_wa_defaults_menu_bypass_and_settings() {
    // 1. Sandbox weighty-aim right-stick defaults: 0.03 inner, 0.98 outer, Balanced curve
    wa_stick_cfg_t sc{};
    wa_stick_state_t st{};
    sb::apply_sandbox_wa_defaults(sc);
    wa_stick_state_init(&st);
    CHECK(std::fabs(sc.inner_deadzone - 0.03f) < 1e-5f &&
          std::fabs(sc.outer_deadzone - 0.98f) < 1e-5f &&
          sc.curve == WA_CURVE_BALANCED,
          "Sandbox weighty-aim defaults enforce 0.03 inner and 0.98 outer right-stick thresholds");

    float out_in[2] = {}, out_above[2] = {}, out_98[2] = {}, out_100[2] = {};
    wa_process_stick(&sc, &st, 0.025f, 0.0f, 1.0f / 60.0f, 0, out_in);
    wa_process_stick(&sc, &st, 0.06f,  0.0f, 1.0f / 60.0f, 0, out_above);
    wa_stick_state_init(&st);
    wa_process_stick(&sc, &st, 0.98f,  0.0f, 1.0f / 60.0f, 0, out_98);
    wa_stick_state_init(&st);
    wa_process_stick(&sc, &st, 1.00f,  0.0f, 1.0f / 60.0f, 0, out_100);
    CHECK(std::fabs(out_in[0]) < 1e-6f && out_above[0] > 0.0f &&
          std::fabs(out_98[0] - out_100[0]) < 1e-5f && out_98[0] >= 0.99f,
          "Sandbox right-stick deadzones suppress <=0.03 and saturate cleanly at 0.98 radius");

    // Reset helper restores 0.03 / 0.98 after user edits
    sc.inner_deadzone = 0.15f;
    sc.outer_deadzone = 0.85f;
    sb::reset_sandbox_wa_stick_response(sc);
    CHECK(std::fabs(sc.inner_deadzone - 0.03f) < 1e-5f && std::fabs(sc.outer_deadzone - 0.98f) < 1e-5f,
          "Weighty Aim Reset Defaults restores 0.03 inner and 0.98 outer deadzones");

    // 2. Controller bypasses menu (ui_open == true) + Start button rising-edge toggles ui_open
    sb::MenuInputRouter router{};
    bool ui_open = true;

    // With bypass ON and ui_open == true: KB+Mouse blocked, Gamepad live!
    sb::MenuRoutingResult r1 = router.evaluate(true, ui_open, false, true, false);
    CHECK(!r1.allow_kbm && r1.allow_gamepad && !r1.toggle_ui,
          "With ui_open=true & controller bypass ON, KB+mouse are blocked while gamepad stays live");

    // With bypass OFF and ui_open == true: both KB+Mouse and Gamepad blocked
    sb::MenuRoutingResult r2 = router.evaluate(true, ui_open, false, false, false);
    CHECK(!r2.allow_kbm && !r2.allow_gamepad && !r2.toggle_ui,
          "With ui_open=true & controller bypass OFF, both KB+mouse and gamepad are paused");

    // Start button rising edge toggles ui_open from true -> false (even with bypass OFF)
    sb::MenuRoutingResult r3 = router.evaluate(true, ui_open, false, false, true);
    if (r3.toggle_ui) ui_open = !ui_open;
    CHECK(r3.toggle_ui && !ui_open && r3.allow_kbm && r3.allow_gamepad,
          "Start button rising edge closes Tuning Panel and restores KB+mouse & gamepad");

    // Holding Start across next frame must NOT re-toggle
    sb::MenuRoutingResult r4 = router.evaluate(true, ui_open, false, true, true);
    CHECK(!r4.toggle_ui && !ui_open,
          "Holding Start button continuously does not re-toggle Tuning Panel");

    // Release Start, then press Start again -> opens Tuning Panel while keeping gamepad live
    router.evaluate(true, ui_open, false, true, false);
    sb::MenuRoutingResult r5 = router.evaluate(true, ui_open, false, true, true);
    if (r5.toggle_ui) ui_open = !ui_open;
    CHECK(r5.toggle_ui && ui_open && !r5.allow_kbm && r5.allow_gamepad,
          "Second Start button press opens Tuning Panel while gamepad bypass keeps controller live");

    // Regression (P1-3): Unfocused gamepad Start press must NOT toggle ui_open (and holding into focus must not phantom-toggle)
    router.evaluate(false, ui_open, false, true, false);
    const bool ui_before_unfocused = ui_open;
    sb::MenuRoutingResult r_unfocused = router.evaluate(false, ui_open, false, true, true);
    if (r_unfocused.toggle_ui) ui_open = !ui_open;
    sb::MenuRoutingResult r_regain_held = router.evaluate(true, ui_open, false, true, true);
    if (r_regain_held.toggle_ui) ui_open = !ui_open;
    CHECK(!r_unfocused.toggle_ui && !r_regain_held.toggle_ui && ui_open == ui_before_unfocused,
          "Unfocused gamepad Start press does not toggle ui_open and holding into focus causes no phantom toggle");

    // Releasing Start and pressing again while focused DOES toggle ui_open
    router.evaluate(true, ui_open, false, true, false);
    sb::MenuRoutingResult r_focused_press = router.evaluate(true, ui_open, false, true, true);
    if (r_focused_press.toggle_ui) ui_open = !ui_open;
    CHECK(r_focused_press.toggle_ui && ui_open != ui_before_unfocused,
          "Focused gamepad Start press toggles ui_open cleanly after unfocused press was ignored");

    // Select/View (SDL_GAMEPAD_BUTTON_BACK) controller-to-UI focus toggle
    {
        sb::ControllerUiFocusRouter fr{};
        sb::MenuInputRouter mr{};
        bool panel_open = false;
        bool ui_focus = false;

        // 1. UI closed + Select/View opens Tuning Panel and gives controller focus to UI (blocks gameplay gamepad)
        auto f1 = fr.evaluate(true, panel_open, false, ui_focus, true);
        if (f1.open_tuning_panel) panel_open = true;
        ui_focus = f1.controller_ui_focus;
        auto m1 = mr.evaluate(true, panel_open, false, true && !ui_focus, false);
        CHECK(f1.open_tuning_panel && panel_open && ui_focus && !m1.allow_gamepad && !m1.allow_kbm,
              "Select/View from closed UI opens Tuning Panel and routes controller exclusively to ImGui UI");

        // Holding Select/View continuously does not re-toggle
        auto f_hold = fr.evaluate(true, panel_open, false, ui_focus, true);
        CHECK(!f_hold.open_tuning_panel && f_hold.controller_ui_focus,
              "Holding Select/View continuously does not re-toggle controller UI focus");

        // 2. Release then press Select/View while UI is open -> returns controller focus to gameplay (bypass live)
        (void)fr.evaluate(true, panel_open, false, ui_focus, false);
        auto f2 = fr.evaluate(true, panel_open, false, ui_focus, true);
        ui_focus = f2.controller_ui_focus;
        auto m2 = mr.evaluate(true, panel_open, false, true && !ui_focus, false);
        CHECK(!f2.open_tuning_panel && panel_open && !ui_focus && m2.allow_gamepad && !m2.allow_kbm,
              "Second Select/View press while UI is open switches controller back to gameplay (Controller -> Game)");

        // 3. Release then press Select/View again while UI is open -> switches controller back to UI
        (void)fr.evaluate(true, panel_open, false, ui_focus, false);
        auto f3 = fr.evaluate(true, panel_open, false, ui_focus, true);
        ui_focus = f3.controller_ui_focus;
        CHECK(ui_focus, "Third Select/View press while UI is open switches controller back to UI (Controller -> UI)");

        // 4. Closing all UI windows automatically clears controller_ui_focus so gameplay is never stuck dead
        (void)fr.evaluate(true, panel_open, false, ui_focus, false);
        panel_open = false;
        auto f4 = fr.evaluate(true, panel_open, false, ui_focus, false);
        ui_focus = f4.controller_ui_focus;
        auto m4 = mr.evaluate(true, panel_open, false, true && !ui_focus, false);
        CHECK(!ui_focus && m4.allow_gamepad && m4.allow_kbm,
              "Closing all UI windows automatically clears controller UI focus and restores full gameplay input");
    }

    // Regression (P1-2): Gamepad L2 ADS toggle works during normal FPS gameplay AND during UI open with controller bypass ON
    {
        sb::MenuInputRouter ads_router{};
        // Normal FPS gameplay: ui_open=false -> allow_kbm=true, allow_gamepad=true
        const sb::MenuRoutingResult r_fps = ads_router.evaluate(true, false, false, true, false);
        CHECK(r_fps.allow_kbm && r_fps.allow_gamepad &&
              sb::should_toggle_ads(true, false, r_fps, false, true) &&
              sb::should_toggle_ads(true, false, r_fps, true, false),
              "Gamepad L2 and mouse RMB both toggle ADS during normal FPS gameplay");

        // Tuning Panel open with controller bypass ON -> allow_kbm=false, allow_gamepad=true
        const sb::MenuRoutingResult r_bypass_on = ads_router.evaluate(true, true, false, true, false);
        CHECK(!r_bypass_on.allow_kbm && r_bypass_on.allow_gamepad &&
              sb::should_toggle_ads(true, false, r_bypass_on, false, true) &&
              !sb::should_toggle_ads(true, false, r_bypass_on, true, false),
              "With ui_open=true & controller bypass ON, L2 toggles ADS while RMB does not");

        // Tuning Panel open with controller bypass OFF -> both blocked
        const sb::MenuRoutingResult r_bypass_off = ads_router.evaluate(true, true, false, false, false);
        CHECK(!r_bypass_off.allow_kbm && !r_bypass_off.allow_gamepad &&
              !sb::should_toggle_ads(true, false, r_bypass_off, false, true) &&
              !sb::should_toggle_ads(true, false, r_bypass_off, true, false) &&
              !sb::should_toggle_ads(true, true, r_fps, false, true) &&
              !sb::should_toggle_ads(false, false, r_fps, false, true),
              "ADS toggle is blocked when menu bypass is OFF, in FPV mode, or when ADS toggle mode is OFF");
    }

    // 3. AimStats tracking & reset
    sb::AimStats stats{};
    stats.record_shot(true);
    stats.record_shot(true);
    stats.record_shot(false);
    stats.record_shot(true);
    CHECK(stats.shots_fired == 4 && stats.target_hits == 3 &&
          stats.current_streak == 1 && stats.best_streak == 2 &&
          std::fabs(stats.accuracy_pct() - 75.0f) < 0.01f,
          "AimStats accurately tracks shots, hits, accuracy %, and streaks");
    stats.reset();
    CHECK(stats.shots_fired == 0 && stats.target_hits == 0 && stats.best_streak == 0,
          "AimStats::reset clears all counters cleanly");

    // 4. Local settings INI save/load round-trip
    sb::SandboxSettings src{};
    src.auto_fire                = false;
    src.fire_rpm                 = 925.0f;
    src.gun_audio_volume         = 1.15f;
    src.gun_audio_muted          = true;
    src.hit_confirm_sound        = false;
    src.fullscreen               = true;
    src.base_world_fovy_deg      = 92.5f;
    src.viewmodel_fovy_deg       = 62.0f;
    src.mouse_sens_deg_per_px    = 0.18f;
    src.show_hud                 = false;
    src.ascii_mode               = true;
    src.ascii_edges              = true;
    src.ads_toggle_mode          = true;
    src.controller_bypasses_menu = false;
    src.touch_look_sens          = 315.0f;
    src.touch_fps_preset         = 1;
    src.touch_scale              = 1.35f;
    src.touch_opacity            = 0.55f;
    src.touch_left_handed        = true;
    src.wa_curve                 = static_cast<int>(WA_CURVE_CUSTOM2);
    src.wa_inner_deadzone        = 0.05f;
    src.wa_outer_deadzone        = 0.96f;
    src.wa_sensitivity           = 1.45f;
    src.wa_vertical_sens         = 0.95f;
    src.wa_full_stick_deg_per_sec = 275.0f;
    src.wa_gyro_mode             = static_cast<int>(WA_GYRO_AIMING);
    src.wa_gyro_space            = static_cast<int>(WA_GYRO_SPACE_LOCAL_BOTH);
    src.wa_gyro_invert_pitch     = true;
    src.wa_gyro_invert_yaw       = false;
    src.wa_gyro_invert_roll      = true;
    src.wa_gyro_sensitivity      = 4.25f;
    src.qm_preset                = static_cast<int>(QM_PRESET_QUAKE_CPMA);
    src.physics_tick_hz          = 240;
    src.fa_preset                = static_cast<int>(FA_PRESET_ARCADE);
    src.fa_force_original_aim    = false; // default is ON
    src.trackpad_aim             = false;
    src.trackpad_sens_x          = 210.0f;
    src.trackpad_sens_y          = 95.0f;
    src.trackpad_inertia         = true;
    src.trackpad_friction        = 5.5f;
    src.trackpad_area            = static_cast<int>(TPA_AREA_RIGHT_HALF);
    src.trackpad_pad             = static_cast<int>(TPA_PAD_LEFT);
    src.fpv_audio_volume         = 0.42f;
    src.fpv_audio_muted          = true;
    src.reticle_style             = static_cast<int>(sb::ReticleStyle::CircleDot);
    src.reticle_arm_size          = 14.5f;
    src.reticle_gap               = 6.5f;
    src.reticle_thickness         = 3.2f;
    src.reticle_dot_size          = 3.5f;
    src.reticle_outline           = false;
    src.reticle_outline_thickness = 2.4f;
    src.reticle_color[0]          = 0.08f;
    src.reticle_color[1]          = 0.96f;
    src.reticle_color[2]          = 1.00f;
    src.reticle_opacity           = 0.88f;
    src.shot_ready_indicator      = false;

    const std::string ini_path = (std::filesystem::temp_directory_path() / "portable_mods_sandbox_settings_test.ini").string();
    const bool saved = sb::save_sandbox_settings_file(ini_path, src);
    sb::SandboxSettings dst{};
    const bool loaded = sb::load_sandbox_settings_file(ini_path, dst);
    std::error_code ec;
    std::filesystem::remove(ini_path, ec);

    CHECK(saved && loaded &&
          dst.auto_fire == src.auto_fire &&
          std::fabs(dst.fire_rpm - src.fire_rpm) < 0.01f &&
          std::fabs(dst.gun_audio_volume - src.gun_audio_volume) < 0.01f &&
          dst.gun_audio_muted == src.gun_audio_muted &&
          dst.hit_confirm_sound == src.hit_confirm_sound &&
          dst.fullscreen == src.fullscreen &&
          std::fabs(dst.base_world_fovy_deg - src.base_world_fovy_deg) < 0.01f &&
          std::fabs(dst.viewmodel_fovy_deg - src.viewmodel_fovy_deg) < 0.01f &&
          std::fabs(dst.mouse_sens_deg_per_px - src.mouse_sens_deg_per_px) < 1e-4f &&
          dst.show_hud == src.show_hud &&
          dst.ascii_mode == src.ascii_mode && dst.ascii_edges == src.ascii_edges &&
          dst.ads_toggle_mode == src.ads_toggle_mode &&
          dst.controller_bypasses_menu == src.controller_bypasses_menu &&
          std::fabs(dst.touch_look_sens - src.touch_look_sens) < 0.01f &&
          dst.touch_fps_preset == src.touch_fps_preset &&
          std::fabs(dst.touch_scale - src.touch_scale) < 1e-4f &&
          std::fabs(dst.touch_opacity - src.touch_opacity) < 1e-4f &&
          dst.touch_left_handed == src.touch_left_handed &&
          dst.wa_curve == src.wa_curve &&
          std::fabs(dst.wa_inner_deadzone - src.wa_inner_deadzone) < 1e-4f &&
          std::fabs(dst.wa_outer_deadzone - src.wa_outer_deadzone) < 1e-4f &&
          std::fabs(dst.wa_sensitivity - src.wa_sensitivity) < 1e-4f &&
          std::fabs(dst.wa_vertical_sens - src.wa_vertical_sens) < 1e-4f &&
          std::fabs(dst.wa_full_stick_deg_per_sec - src.wa_full_stick_deg_per_sec) < 0.01f &&
          dst.wa_gyro_mode == src.wa_gyro_mode &&
          dst.wa_gyro_space == src.wa_gyro_space &&
          dst.wa_gyro_invert_pitch == src.wa_gyro_invert_pitch &&
          dst.wa_gyro_invert_yaw == src.wa_gyro_invert_yaw &&
          dst.wa_gyro_invert_roll == src.wa_gyro_invert_roll &&
          std::fabs(dst.wa_gyro_sensitivity - src.wa_gyro_sensitivity) < 1e-4f &&
          dst.qm_preset == src.qm_preset &&
          dst.physics_tick_hz == src.physics_tick_hz &&
          dst.fa_preset == src.fa_preset &&
          dst.fa_force_original_aim == src.fa_force_original_aim &&
          dst.trackpad_aim == src.trackpad_aim &&
          std::fabs(dst.trackpad_sens_x - src.trackpad_sens_x) < 0.01f &&
          std::fabs(dst.trackpad_sens_y - src.trackpad_sens_y) < 0.01f &&
          dst.trackpad_inertia == src.trackpad_inertia &&
          std::fabs(dst.trackpad_friction - src.trackpad_friction) < 1e-3f &&
          dst.trackpad_area == src.trackpad_area &&
          dst.trackpad_pad == src.trackpad_pad &&
          std::fabs(dst.fpv_audio_volume - src.fpv_audio_volume) < 1e-4f &&
          dst.fpv_audio_muted == src.fpv_audio_muted &&
          dst.reticle_style == src.reticle_style &&
          std::fabs(dst.reticle_arm_size - src.reticle_arm_size) < 0.01f &&
          std::fabs(dst.reticle_gap - src.reticle_gap) < 0.01f &&
          std::fabs(dst.reticle_thickness - src.reticle_thickness) < 0.01f &&
          std::fabs(dst.reticle_dot_size - src.reticle_dot_size) < 0.01f &&
          dst.reticle_outline == src.reticle_outline &&
          std::fabs(dst.reticle_outline_thickness - src.reticle_outline_thickness) < 0.01f &&
          std::fabs(dst.reticle_color[0] - src.reticle_color[0]) < 1e-3f &&
          std::fabs(dst.reticle_color[1] - src.reticle_color[1]) < 1e-3f &&
          std::fabs(dst.reticle_color[2] - src.reticle_color[2]) < 1e-3f &&
          std::fabs(dst.reticle_opacity - src.reticle_opacity) < 1e-3f &&
          dst.shot_ready_indicator == src.shot_ready_indicator,
          "SandboxSettings INI save/load round-trip preserves all fields including reticle settings");

    // 4a. Touch look acceleration keys: defaults match the tc recommended curve, round-trip through INI
    {
        const sb::SandboxSettings d{};
        const sb::TouchLookAccel la{};
        CHECK(d.touch_look_accel && la.enabled && !d.touch_edge_turn &&
              std::fabs(d.touch_accel_threshold - TC_LOOK_ACCEL_THRESHOLD) < 1e-6f &&
              std::fabs(d.touch_accel_amount - TC_LOOK_ACCEL_RECOMMENDED) < 1e-6f &&
              std::fabs(d.touch_accel_exponent - TC_LOOK_ACCEL_EXPONENT) < 1e-6f &&
              std::fabs(d.touch_accel_max - TC_LOOK_ACCEL_MAX) < 1e-6f &&
              std::fabs(d.touch_accel_vertical - TC_LOOK_ACCEL_Y_SCALE) < 1e-6f &&
              std::fabs(d.touch_edge_rate - la.edge_rate_deg) < 1e-6f,
              "Touch look accel settings default ON with the tc recommended curve; edge-turn OFF");

        sb::SandboxSettings a{};
        a.touch_look_accel      = false;
        a.touch_accel_threshold = 2.25f;
        a.touch_accel_amount    = 0.31f;
        a.touch_accel_exponent  = 2.0f;
        a.touch_accel_max       = 3.5f;
        a.touch_accel_vertical  = 0.2f;
        a.touch_edge_turn       = true;
        a.touch_edge_rate       = 240.0f;
        const std::string path = (std::filesystem::temp_directory_path() / "portable_mods_touch_accel_test.ini").string();
        const bool ok_save = sb::save_sandbox_settings_file(path, a);
        sb::SandboxSettings b{};
        const bool ok_load = sb::load_sandbox_settings_file(path, b);
        std::error_code ec2;
        std::filesystem::remove(path, ec2);
        CHECK(ok_save && ok_load && !b.touch_look_accel && b.touch_edge_turn &&
              std::fabs(b.touch_accel_threshold - 2.25f) < 1e-4f && std::fabs(b.touch_accel_amount - 0.31f) < 1e-4f &&
              std::fabs(b.touch_accel_exponent - 2.0f) < 1e-4f && std::fabs(b.touch_accel_max - 3.5f) < 1e-4f &&
              std::fabs(b.touch_accel_vertical - 0.2f) < 1e-4f && std::fabs(b.touch_edge_rate - 240.0f) < 1e-3f,
              "Touch look accel + edge-turn settings round-trip through INI");
    }

    // 4a2. Release-to-fire setting (default ON) & custom touch layout overrides INI round-trip
    {
        const sb::SandboxSettings def{};
        CHECK(def.touch_release_to_fire && !def.touch_layout.any_customized(),
              "touch_release_to_fire defaults ON and touch_layout starts uncustomized");

        sb::SandboxSettings src_tl{};
        src_tl.touch_release_to_fire = false;
        {
            sb::TouchControlOverride fire_ov{};
            fire_ov.customized = true;
            fire_ov.has_pos    = true;
            fire_ov.nx         = 0.72f;
            fire_ov.ny         = 0.61f;
            fire_ov.scale      = 1.45f;
            fire_ov.opacity    = 0.65f;
            src_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::Fire)] = fire_ov;

            sb::TouchControlOverride stick_ov{};
            stick_ov.customized = true;
            stick_ov.has_pos    = true;
            stick_ov.nx         = 0.22f;
            stick_ov.ny         = 0.68f;
            stick_ov.scale      = 0.85f;
            stick_ov.opacity    = 0.90f;
            src_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::MoveStick)] = stick_ov;

            sb::TouchControlOverride menu_ov{};
            menu_ov.customized = true;
            menu_ov.has_pos    = true;
            menu_ov.nx         = 0.50f;
            menu_ov.ny         = 0.08f;
            menu_ov.scale      = 0.30f; // Must clamp up to kTouchMenuMinScale (0.70)
            menu_ov.opacity    = 0.10f; // Must clamp up to kTouchMenuMinOpacity (0.50)
            src_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::Menu)] = menu_ov;
        }
        const std::string tl_path = (std::filesystem::temp_directory_path() / "portable_mods_touch_layout_test.ini").string();
        const bool ok_save = sb::save_sandbox_settings_file(tl_path, src_tl);
        sb::SandboxSettings dst_tl{};
        const bool ok_load = sb::load_sandbox_settings_file(tl_path, dst_tl);
        std::error_code ec_tl;
        std::filesystem::remove(tl_path, ec_tl);

        const auto& df = dst_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::Fire)];
        const auto& ds = dst_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::MoveStick)];
        const auto& dm = dst_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::Menu)];
        const auto& dj = dst_tl.touch_layout.slots[static_cast<int>(sb::TouchControlSlot::Jump)];
        CHECK(ok_save && ok_load && !dst_tl.touch_release_to_fire && dst_tl.touch_layout.any_customized() &&
              df.customized && df.has_pos && std::fabs(df.nx - 0.72f) < 1e-3f && std::fabs(df.ny - 0.61f) < 1e-3f &&
              std::fabs(df.scale - 1.45f) < 1e-3f && std::fabs(df.opacity - 0.65f) < 1e-3f &&
              ds.customized && ds.has_pos && std::fabs(ds.nx - 0.22f) < 1e-3f && std::fabs(ds.scale - 0.85f) < 1e-3f &&
              dm.customized && dm.scale >= sb::kTouchMenuMinScale - 1e-4f && dm.opacity >= sb::kTouchMenuMinOpacity - 1e-4f &&
              !dj.customized,
              "touch_release_to_fire and per-control touch_layout overrides round-trip through INI with Menu safety clamping");
    }

    // 4b. Full gyro settings set: defaults mirror weighty-aim, round-trip, and legacy INIs pick up defaults
    {
        wa_gyro_cfg_t gdef{};
        wa_gyro_cfg_defaults(&gdef);
        const sb::SandboxSettings sdef{};
        CHECK(std::fabs(sdef.wa_gyro_sensitivity - gdef.sensitivity) < 1e-5f &&
              std::fabs(sdef.wa_gyro_vertical - gdef.vertical) < 1e-5f &&
              std::fabs(sdef.wa_gyro_vertical - 0.75f) < 1e-5f &&
              sdef.wa_gyro_auto_calibrate == (gdef.auto_calibrate != 0) &&
              sdef.wa_gyro_pause_with_stick == (gdef.pause_with_stick != 0) &&
              sdef.wa_gyro_space == static_cast<int>(sb::kSandboxDefaultGyroSpace) &&
              sdef.wa_gyro_button_mode == static_cast<int>(gdef.button_mode) &&
              sdef.wa_gyro_invert_x == (gdef.invert_x != 0) &&
              sdef.wa_gyro_invert_pitch == (gdef.invert_y != 0) &&
              std::fabs(sdef.wa_gyro_smoothing - gdef.smoothing) < 1e-5f &&
              std::fabs(sdef.wa_gyro_tightening - gdef.tightening) < 1e-5f &&
              sdef.wa_gyro_accel_preset == static_cast<int>(gdef.accel_preset) &&
              std::fabs(sdef.wa_gyro_sens_fast - gdef.sensitivity_fast) < 1e-5f &&
              std::fabs(sdef.wa_gyro_player_relax - gdef.player_relax) < 1e-5f && !sdef.wa_gyro_calib_prompted &&
              std::fabs(sdef.wa_gyro_accel_start - gdef.accel_start) < 1e-5f &&
              std::fabs(sdef.wa_gyro_accel_full - gdef.accel_threshold) < 1e-5f,
              "SandboxSettings gyro defaults (reset-all path) match wa_gyro_cfg_defaults (vertical 75%, per-device space)");

        sb::SandboxSettings gs{};
        gs.wa_gyro_space            = static_cast<int>(WA_GYRO_SPACE_WORLD);
        gs.wa_gyro_vertical         = 0.6f;
        gs.wa_gyro_auto_calibrate   = false;
        gs.wa_gyro_pause_with_stick = true;
        gs.wa_gyro_button_mode      = static_cast<int>(WA_GYRO_BUTTON_ON_WHILE_HELD);
        gs.wa_gyro_button           = static_cast<int>(sb::GyroButton::West);
        gs.wa_gyro_invert_x         = true;
        gs.wa_gyro_smoothing        = 5.5f;
        gs.wa_gyro_tightening       = 1.25f;
        gs.wa_gyro_accel_preset     = static_cast<int>(WA_GYRO_ACCEL_CUSTOM);
        gs.wa_gyro_player_relax     = 1.7f;
        gs.wa_gyro_calib_prompted   = true;
        gs.wa_gyro_sens_fast        = 6.5f;
        gs.wa_gyro_accel_start      = 20.0f;
        gs.wa_gyro_accel_full       = 120.0f;
        sb::SandboxSettings gd{};
        const bool gok = sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(gs), gd);
        CHECK(gok && gd.wa_gyro_space == gs.wa_gyro_space &&
              std::fabs(gd.wa_gyro_vertical - 0.6f) < 1e-4f &&
              gd.wa_gyro_auto_calibrate == false && gd.wa_gyro_pause_with_stick == true &&
              gd.wa_gyro_button_mode == gs.wa_gyro_button_mode && gd.wa_gyro_button == gs.wa_gyro_button &&
              gd.wa_gyro_invert_x == true &&
              std::fabs(gd.wa_gyro_smoothing - 5.5f) < 1e-4f && std::fabs(gd.wa_gyro_tightening - 1.25f) < 1e-4f &&
              gd.wa_gyro_accel_preset == gs.wa_gyro_accel_preset && std::fabs(gd.wa_gyro_sens_fast - 6.5f) < 1e-4f &&
              std::fabs(gd.wa_gyro_player_relax - 1.7f) < 1e-4f && gd.wa_gyro_calib_prompted &&
              std::fabs(gd.wa_gyro_accel_start - 20.0f) < 1e-3f && std::fabs(gd.wa_gyro_accel_full - 120.0f) < 1e-3f,
              "Gyro settings set (World space, button mode/binding, invert X, advanced) round-trips through INI");

        sb::SandboxSettings sw{};
        CHECK(!sw.swap_sticks, "Swap sticks defaults OFF");
        sw.swap_sticks = true;
        sb::SandboxSettings swd{};
        CHECK(sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(sw), swd) && swd.swap_sticks,
              "Swap sticks round-trips through INI");
        sb::SandboxSettings hd{};
        CHECK(!hd.steam_desktop_hint_dismissed, "Steam Desktop-layout hint starts not dismissed");
        hd.steam_desktop_hint_dismissed = true;
        sb::SandboxSettings hdd{};
        CHECK(sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(hd), hdd) && hdd.steam_desktop_hint_dismissed,
              "Steam Desktop-layout hint dismissal round-trips through INI");

        // Pre-existing sandbox_settings.ini files have no wa_gyro_vertical key -> new 75% default applies
        sb::SandboxSettings legacy{};
        sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=1\nwa_gyro_sensitivity=3.5\n", legacy);
        CHECK(std::fabs(legacy.wa_gyro_vertical - 0.75f) < 1e-5f && std::fabs(legacy.wa_gyro_tightening - 2.5f) < 1e-5f,
              "Legacy INI without new gyro keys picks up vertical 75% and new advanced defaults");
    }

    // 4c. Flick Stick: defaults mirror weighty-aim (OFF), round-trip, legacy INIs keep it off
    {
        wa_flick_cfg_t fdef{};
        wa_flick_cfg_defaults(&fdef);
        const sb::SandboxSettings sdef{};
        CHECK(sdef.wa_flick_enabled == (fdef.enabled != 0) && !sdef.wa_flick_enabled &&
              std::fabs(sdef.wa_flick_threshold - fdef.threshold) < 1e-6f &&
              std::fabs(sdef.wa_flick_time - fdef.flick_time) < 1e-6f &&
              std::fabs(sdef.wa_flick_turn_smooth - fdef.turn_smooth) < 1e-6f &&
              sdef.wa_flick_snap == static_cast<int>(fdef.snap),
              "SandboxSettings Flick Stick defaults match wa_flick_cfg_defaults (default OFF)");

        sb::SandboxSettings fs{};
        fs.wa_flick_enabled     = true;
        fs.wa_flick_threshold   = 0.8f;
        fs.wa_flick_time        = 0.15f;
        fs.wa_flick_turn_smooth = 0.05f;
        fs.wa_flick_snap        = static_cast<int>(WA_FLICK_SNAP_8WAY);
        sb::SandboxSettings fd{};
        const bool fok = sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(fs), fd);
        CHECK(fok && fd.wa_flick_enabled && std::fabs(fd.wa_flick_threshold - 0.8f) < 1e-4f &&
              std::fabs(fd.wa_flick_time - 0.15f) < 1e-4f && std::fabs(fd.wa_flick_turn_smooth - 0.05f) < 1e-4f &&
              fd.wa_flick_snap == static_cast<int>(WA_FLICK_SNAP_8WAY),
              "Flick Stick settings round-trip through INI");

        sb::SandboxSettings fl{};
        sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=1\nwa_flick_threshold=7\nwa_flick_snap=99\n", fl);
        CHECK(!fl.wa_flick_enabled && fl.wa_flick_threshold <= 1.0f && fl.wa_flick_snap == WA_FLICK_SNAP_COUNT - 1 &&
              std::fabs(fl.wa_flick_time - 0.1f) < 1e-6f,
              "Legacy/out-of-range INI keeps Flick Stick off and clamps flick values");
    }

    // 4d. Fullscreen by default: fresh install / missing key = fullscreen, a saved windowed choice sticks
    {
        const sb::SandboxSettings fdef{};
        sb::SandboxSettings missing{};
        sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=1\n", missing);
        sb::SandboxSettings windowed{};
        sb::deserialize_sandbox_settings_ini("fullscreen=0\n", windowed);
        sb::SandboxSettings rt_src{};
        rt_src.fullscreen = false;
        sb::SandboxSettings rt_dst{};
        sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(rt_src), rt_dst);
        CHECK(fdef.fullscreen && missing.fullscreen && !windowed.fullscreen && !rt_dst.fullscreen,
              "Fullscreen defaults ON, missing key stays ON, saved windowed choice (fullscreen=0) persists");
    }

    // 4e. Gyro Mode + Flick Stick on/off persist: INI round-trip and the quick-pref writer that
    //     remembers them without Save Settings (keeps every other saved value).
    {
        for (int m = 0; m < WA_GYRO_COUNT; ++m) {
            for (const bool flick : {false, true}) {
                sb::SandboxSettings src{};
                src.wa_gyro_mode     = m;
                src.wa_flick_enabled = flick;
                sb::SandboxSettings dst{};
                const bool ok = sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(src), dst);
                CHECK(ok && dst.wa_gyro_mode == m && dst.wa_flick_enabled == flick,
                      "Gyro Mode (Off/Always On/While Aiming) and Flick Stick on/off round-trip through INI");
            }
        }

        const std::string qp_path =
            (std::filesystem::temp_directory_path() / "portable_mods_quick_prefs_test.ini").string();
        std::error_code ec;
        std::filesystem::remove(qp_path, ec);
        sb::PlayerQuickPrefs qp{};
        qp.fullscreen = false;
        qp.wa_gyro_mode = static_cast<int>(WA_GYRO_AIMING);
        qp.wa_flick_enabled = true;
        const bool fresh_ok = sb::save_player_quick_prefs(qp_path, qp); // fresh install: no file yet
        sb::SandboxSettings fresh{};
        const bool fresh_load = sb::load_sandbox_settings_file(qp_path, fresh);
        CHECK(fresh_ok && fresh_load && fresh.wa_gyro_mode == static_cast<int>(WA_GYRO_AIMING) &&
              fresh.wa_flick_enabled && !fresh.fullscreen &&
              std::fabs(fresh.wa_gyro_sensitivity - sb::SandboxSettings{}.wa_gyro_sensitivity) < 1e-5f,
              "Quick prefs create the INI on a fresh install with defaults for everything else");

        sb::SandboxSettings saved{};
        saved.wa_gyro_sensitivity = 4.25f;
        saved.fire_rpm = 900.0f;
        saved.wa_gyro_mode = static_cast<int>(WA_GYRO_ALWAYS);
        sb::save_sandbox_settings_file(qp_path, saved);
        qp.wa_gyro_mode = static_cast<int>(WA_GYRO_OFF);
        qp.wa_flick_enabled = false;
        qp.fullscreen = true;
        sb::save_player_quick_prefs(qp_path, qp);
        sb::SandboxSettings back{};
        sb::load_sandbox_settings_file(qp_path, back);
        CHECK(back.wa_gyro_mode == static_cast<int>(WA_GYRO_OFF) && !back.wa_flick_enabled && back.fullscreen &&
              std::fabs(back.wa_gyro_sensitivity - 4.25f) < 1e-4f && std::fabs(back.fire_rpm - 900.0f) < 1e-3f,
              "Quick prefs rewrite only Gyro Mode / Flick / fullscreen and keep other saved settings");
        std::filesystem::remove(qp_path, ec);

        // 4f. Gyro ON by default for controllers; phone gyro keeps its own opt-in (off by default)
        {
            wa_gyro_cfg_t core{};
            wa_gyro_cfg_defaults(&core);
            wa_gyro_cfg_t sbx{};
            sb::apply_sandbox_gyro_defaults(sbx);
            CHECK(sb::SandboxSettings{}.wa_gyro_mode == static_cast<int>(WA_GYRO_ALWAYS) && sbx.mode == WA_GYRO_ALWAYS &&
                  std::fabs(sbx.vertical - 0.75f) < 1e-6f && std::fabs(sbx.sensitivity - core.sensitivity) < 1e-6f &&
                  core.mode == WA_GYRO_OFF && !sb::SandboxSettings{}.phone_gyro_enabled && !sb::PlayerQuickPrefs{}.phone_gyro &&
                  sb::PlayerQuickPrefs{}.wa_gyro_mode == static_cast<int>(WA_GYRO_ALWAYS),
                  "Sandbox Gyro Mode defaults to Always On (75% vertical and other gyro defaults unchanged; weighty-aim core stays Off)");
            const int on = static_cast<int>(WA_GYRO_ALWAYS), off = static_cast<int>(WA_GYRO_OFF);
            CHECK(sb::gyro_aim_allowed(on, true, false, false) && sb::gyro_aim_allowed(on, true, true, false) &&
                  !sb::gyro_aim_allowed(on, false, false, false) && !sb::gyro_aim_allowed(on, false, true, false) &&
                  sb::gyro_aim_allowed(on, false, true, true) && !sb::gyro_aim_allowed(off, true, false, false) &&
                  !sb::gyro_aim_allowed(off, false, true, true),
                  "Gyro aim: controller gyro on by default; no gyro = nothing; phone gyro only with Phone Gyro Aim; Off = off");
            {
                // Toggle notice: silent on first state, full for 1.5 s, fades over 0.5 s, restarts on a new flip
                int prev = -1;
                float t = 0.0f;
                sb::toggle_toast_step(prev, 0, t, 0.016f);
                const bool silent_seed = t == 0.0f && sb::toggle_toast_alpha(t) == 0.0f;
                sb::toggle_toast_step(prev, 1, t, 0.016f);
                const bool popped = std::fabs(t - 2.0f) < 1e-6f && sb::toggle_toast_alpha(t) == 1.0f;
                sb::toggle_toast_step(prev, 1, t, 1.4f);
                const bool held = sb::toggle_toast_alpha(t) == 1.0f;
                sb::toggle_toast_step(prev, 1, t, 0.35f);
                const bool fading = std::fabs(sb::toggle_toast_alpha(t) - 0.5f) < 1e-3f;
                sb::toggle_toast_step(prev, 0, t, 0.016f);
                const bool restarted = sb::toggle_toast_alpha(t) == 1.0f && std::fabs(t - 2.0f) < 1e-6f;
                sb::toggle_toast_step(prev, 0, t, 2.5f);
                const bool gone = sb::toggle_toast_alpha(t) == 0.0f;
                sb::toggle_toast_step(prev, 0, t, 0.016f);
                sb::toggle_toast_step(prev, -1, t, 0.016f);
                sb::toggle_toast_step(prev, 1, t, 0.016f);
                const bool mode_switch_silent = t == 0.0f;
                CHECK(silent_seed && popped && held && fading && restarted && gone && mode_switch_silent,
                      "Gyro toggle notice pops up on a flip, holds 1.5 s, fades over 0.5 s, restarts on re-toggle, "
                      "and never pops on launch or a mode switch");
            }
            sb::SandboxSettings fresh_g{}, saved_off{}, old_phone{}, new_phone_off{};
            sb::deserialize_sandbox_settings_ini("fire_rpm=600\n", fresh_g);
            sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=0\n", saved_off);
            sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=1\n", old_phone);
            sb::deserialize_sandbox_settings_ini("[weighty_aim]\nwa_gyro_mode=1\nphone_gyro=0\n", new_phone_off);
            CHECK(fresh_g.wa_gyro_mode == on && !fresh_g.phone_gyro_enabled && saved_off.wa_gyro_mode == off &&
                  !saved_off.phone_gyro_enabled && old_phone.wa_gyro_mode == on && old_phone.phone_gyro_enabled &&
                  !new_phone_off.phone_gyro_enabled,
                  "Gyro ini: missing key = new default (On), saved Off stays Off, an older ini with gyro on keeps phone gyro on");
            sb::SandboxSettings pg{};
            pg.phone_gyro_enabled = true;
            sb::SandboxSettings pg2{};
            sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(pg), pg2);
            CHECK(pg2.phone_gyro_enabled, "Phone Gyro Aim opt-in round-trips through the INI");
        }

        // 4f2. Anti-deadzone (weighty-aim): off by default, persisted and clamped in the INI
        {
            sb::SandboxSettings a{};
            a.wa_anti_deadzone = 0.12f;
            sb::SandboxSettings b{};
            sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(a), b);
            sb::SandboxSettings c{};
            sb::deserialize_sandbox_settings_ini("wa_anti_deadzone=0.9\n", c);
            wa_stick_cfg_t sc{};
            sb::apply_sandbox_wa_defaults(sc);
            CHECK(sb::SandboxSettings{}.wa_anti_deadzone == 0.0f && sc.anti_deadzone == 0.0f &&
                  std::fabs(b.wa_anti_deadzone - 0.12f) < 1e-5f && std::fabs(c.wa_anti_deadzone - 0.40f) < 1e-6f,
                  "Anti-deadzone: defaults off, round-trips through the INI, clamps to 0.40");
        }

        // 4g. Controller ADS Sensitivity (weighty-aim): 75% default, 100% at hip, persisted
        {
            wa_stick_cfg_t sc{};
            sb::apply_sandbox_wa_defaults(sc);
            sb::SandboxSettings a{};
            a.wa_ads_sensitivity = 0.55f;
            sb::SandboxSettings b{};
            sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(a), b);
            CHECK(std::fabs(sb::SandboxSettings{}.wa_ads_sensitivity - 0.75f) < 1e-6f && std::fabs(sc.ads_sensitivity - 0.75f) < 1e-6f &&
                  std::fabs(wa_stick_ads_multiplier(&sc, 0.0f) - 1.0f) < 1e-6f &&
                  std::fabs(wa_stick_ads_multiplier(&sc, 1.0f) - 0.75f) < 1e-6f && std::fabs(b.wa_ads_sensitivity - 0.55f) < 1e-5f,
                  "Controller ADS Sensitivity: defaults 75%, x1.00 at hip / x0.75 at full ADS, persists in the INI");
            wa_stick_state_t s1{}, s2{};
            wa_stick_state_init(&s1);
            wa_stick_state_init(&s2);
            float hip[2] = {0, 0}, ads[2] = {0, 0};
            wa_process_stick_ads(&sc, &s1, 0.7f, 0.3f, 0.0f, 1.0f / 60.0f, 0, hip);
            wa_process_stick_ads(&sc, &s2, 0.7f, 0.3f, 1.0f, 1.0f / 60.0f, 0, ads);
            CHECK(std::fabs(ads[0] - 0.75f * hip[0]) < 1e-5f && std::fabs(ads[1] - 0.75f * hip[1]) < 1e-5f && hip[0] > 0.1f,
                  "Sandbox stick path: ADS look-stick output is 75% of the hip output for the same deflection");
        }

        // Reset Gyro Tuning keeps the mode (does not switch gyro off)
        wa_gyro_cfg_t rg{};
        sb::apply_sandbox_gyro_defaults(rg);
        rg.mode = WA_GYRO_AIMING;
        rg.sensitivity = 7.0f;
        sb::reset_sandbox_gyro_tuning(rg);
        CHECK(rg.mode == WA_GYRO_AIMING && std::fabs(rg.sensitivity - 2.5f) < 1e-5f,
              "Reset Gyro Tuning restores tuning but keeps Gyro Mode");
    }

    // 5. Default ReticleConfig & SandboxSettings provide high-contrast neon-green outlined Dot reticle (1.6 px center dot)
    sb::ReticleConfig rdef{};
    sb::SandboxSettings sdef_reticle{};
    CHECK(rdef.style == sb::ReticleStyle::Dot &&
          sdef_reticle.reticle_style == static_cast<int>(sb::ReticleStyle::Dot) &&
          rdef.shot_ready_indicator && sdef_reticle.shot_ready_indicator &&
          rdef.outline && rdef.thickness >= 2.0f && rdef.opacity >= 0.90f &&
          std::fabs(rdef.dot_size - 1.6f) < 1e-4f &&
          std::fabs(sdef_reticle.reticle_dot_size - 1.6f) < 1e-4f &&
          sdef_reticle.range_clear_lane,
          "Default ReticleConfig and SandboxSettings use 1.6 px outlined Dot reticle, Shot Ready Indicator ON, and Clear Lane ON");

    // 6. Regression (P2-4): Extreme out-of-range integer values in INI clamp cleanly without wraparound
    sb::SandboxSettings clamped{};
    const bool parsed_extreme = sb::deserialize_sandbox_settings_ini(
        "wa_curve=999999999999\nqm_preset=-999999999999\nreticle_style=4294967296\n",
        clamped);
    CHECK(parsed_extreme &&
          clamped.wa_curve == WA_CURVE_COUNT - 1 &&
          clamped.qm_preset == 0 &&
          clamped.reticle_style == static_cast<int>(sb::ReticleStyle::Count) - 1,
          "INI integer parsing clamps extreme out-of-range values safely without narrowing wraparound");
}

static void test_android_gles3_shaders_sensors_and_touch() {
    // 1. Cross-platform Desktop GL 3.3 Core & OpenGL ES 3.0 shader preamble + source validation
    struct ShaderSpec {
        const char*     name;
        sb::ShaderStage stage;
        const char*     body;
    };
    const ShaderSpec shaders[] = {
        {"scene_vs", sb::ShaderStage::Vertex,   sb::kSceneVsBody},
        {"scene_fs", sb::ShaderStage::Fragment, sb::kSceneFsBody},
        {"line_vs",  sb::ShaderStage::Vertex,   sb::kLineVsBody},
        {"line_fs",  sb::ShaderStage::Fragment, sb::kLineFsBody},
        {"blit_vs",  sb::ShaderStage::Vertex,   sb::kBlitVsBody},
        {"blit_fs",  sb::ShaderStage::Fragment, sb::kBlitFsBody},
    };
    bool all_gles_ok = true;
    bool all_gl33_ok = true;
    for (const auto& s : shaders) {
        const std::string gles = sb::build_shader_source(sb::ShaderTarget::GLES30, s.stage, s.body);
        const std::string gl33 = sb::build_shader_source(sb::ShaderTarget::DesktopGL33, s.stage, s.body);
        if (gles.rfind("#version 300 es\n", 0) != 0 ||
            gles.find("precision highp float;\n") == std::string::npos ||
            gles.find("#version 330") != std::string::npos ||
            gles.find("void main()") == std::string::npos) {
            all_gles_ok = false;
        }
        if (gl33.rfind("#version 330 core\n", 0) != 0 ||
            gl33.find("#version 300 es") != std::string::npos ||
            gl33.find("void main()") == std::string::npos) {
            all_gl33_ok = false;
        }
    }
    CHECK(all_gles_ok && all_gl33_ok &&
          std::strcmp(sb::imgui_glsl_version_string(sb::ShaderTarget::GLES30), "#version 300 es") == 0 &&
          std::strcmp(sb::imgui_glsl_version_string(sb::ShaderTarget::DesktopGL33), "#version 330 core") == 0,
          "Cross-platform shader builder emits valid GL 3.3 Core and GLES 3.00 ES shaders for all 6 stages");

    // 2. Android display-orientation sensor remapping (proper SO(3) rotation, landscape gravity + gyro signs)
    {
        // Phone upright in Landscape (90 deg CCW from portrait): gravity reaction is +X in device coords
        const float grav_dev_land[3] = {9.81f, 0.0f, 0.0f};
        float grav_screen[3] = {};
        sb::remap_sensor_for_display_orientation(grav_dev_land, sb::SensorDisplayOrientation::Landscape, grav_screen);
        CHECK(std::fabs(grav_screen[0]) < 1e-5f &&
              std::fabs(grav_screen[1] - 9.81f) < 1e-4f &&
              std::fabs(grav_screen[2]) < 1e-5f,
              "Landscape sensor remap aligns portrait +X gravity reaction to screen +Y up");

        // Phone upright in LandscapeFlipped (90 deg CW): gravity reaction is -X in device coords -> screen +Y up
        const float grav_dev_flip[3] = {-9.81f, 0.0f, 0.0f};
        float grav_flip_screen[3] = {};
        sb::remap_sensor_for_display_orientation(grav_dev_flip, sb::SensorDisplayOrientation::LandscapeFlipped, grav_flip_screen);
        CHECK(std::fabs(grav_flip_screen[0]) < 1e-5f &&
              std::fabs(grav_flip_screen[1] - 9.81f) < 1e-4f &&
              std::fabs(grav_flip_screen[2]) < 1e-5f,
              "LandscapeFlipped sensor remap aligns portrait -X gravity reaction to screen +Y up");

        // Verify landscape gyro yaw (+device X = turning landscape phone left -> weighty_aim outputs negative yaw = left)
        const float gyro_dev[3] = {0.5f, -0.25f, 0.0f}; // rad/s
        float gyro_screen[3] = {};
        sb::remap_sensor_for_display_orientation(gyro_dev, sb::SensorDisplayOrientation::Landscape, gyro_screen);
        wa_player_t wa{};
        wa_player_init(&wa);
        wa.gyro_cfg.mode = WA_GYRO_ALWAYS;
        wa.gyro_state.calibrated = 1;
        wa_gyro_sensor_t sen{};
        sen.available     = 1;
        sen.gyro_deg_s[0] = gyro_screen[0] * sb::kRadToDeg;
        sen.gyro_deg_s[1] = gyro_screen[1] * sb::kRadToDeg;
        sen.gyro_deg_s[2] = gyro_screen[2] * sb::kRadToDeg;
        sen.accel[0]      = grav_screen[0];
        sen.accel[1]      = grav_screen[1];
        sen.accel[2]      = grav_screen[2];
        float out_deg[2] = {};
        wa_process_gyro(&wa.gyro_cfg, &wa.gyro_state, &sen, 0, 0, 0, 1.0f / 60.0f, 0, out_deg);
        CHECK(out_deg[0] < -0.1f && out_deg[1] > 0.1f,
              "Remapped Android landscape gyro drives weighty_aim yaw left and pitch up with exact signs");

        // Verify Android landscape Local (Roll) and Local (Yaw + Roll) horizontal steering signs
        // Steering wheel clockwise (right) = -Z device gyro -> -Z screen roll -> +out_deg[0] (right)
        const float roll_cw_dev[3] = {0.0f, 0.0f, -0.5f}; // rad/s CW
        float roll_cw_screen[3] = {};
        sb::remap_sensor_for_display_orientation(roll_cw_dev, sb::SensorDisplayOrientation::Landscape, roll_cw_screen);
        wa_gyro_sensor_t rsen{};
        rsen.available     = 1;
        rsen.gyro_deg_s[0] = roll_cw_screen[0] * sb::kRadToDeg;
        rsen.gyro_deg_s[1] = roll_cw_screen[1] * sb::kRadToDeg;
        rsen.gyro_deg_s[2] = roll_cw_screen[2] * sb::kRadToDeg;
        rsen.accel[1]      = 9.81f; // upright phone
        wa.gyro_cfg.space = WA_GYRO_SPACE_LOCAL_ROLL;
        wa.gyro_cfg.smoothing = 0.0f;
        float roll_out[2] = {};
        wa_process_gyro(&wa.gyro_cfg, &wa.gyro_state, &rsen, 0, 0, 0, 1.0f / 60.0f, 0, roll_out);
        wa.gyro_cfg.space = WA_GYRO_SPACE_LOCAL_BOTH;
        float both_out[2] = {};
        wa_process_gyro(&wa.gyro_cfg, &wa.gyro_state, &rsen, 0, 0, 0, 1.0f / 60.0f, 0, both_out);
        CHECK(roll_out[0] > 0.1f && std::fabs(roll_out[0] - both_out[0]) < 1e-4f,
              "Remapped Android landscape CW roll aims right cleanly in Local (Roll) and Local (Yaw + Roll)");

        // Natural-landscape tablet held in Landscape -> identity (0 deg rotation), LandscapeFlipped -> 180 deg flip
        const float tab_grav[3] = {0.0f, 9.81f, 0.0f};
        float tab_land[3] = {}, tab_flip[3] = {};
        sb::remap_sensor_for_display_orientation(
            tab_grav, sb::SensorDisplayOrientation::Landscape, sb::SensorDisplayOrientation::Landscape, tab_land);
        sb::remap_sensor_for_display_orientation(
            tab_grav, sb::SensorDisplayOrientation::Landscape, sb::SensorDisplayOrientation::LandscapeFlipped, tab_flip);
        CHECK(std::fabs(tab_land[0]) < 1e-5f && std::fabs(tab_land[1] - 9.81f) < 1e-4f &&
              std::fabs(tab_flip[0]) < 1e-5f && std::fabs(tab_flip[1] + 9.81f) < 1e-4f,
              "Natural-landscape tablet sensor remap applies identity in Landscape and 180-deg flip in LandscapeFlipped");
    }

    // 3. Real mods/touch-controls-backed TouchInputAdapter
    constexpr int kUtilityPills = 3;
    auto find_btn = [](const sb::TouchInputAdapter& t, tc_action_t a, int nth = 0) -> int {
        for (int i = 0; i < t.ctx().eff.num_buttons; ++i) {
            if (t.ctx().eff.buttons[i].action == a && nth-- == 0) return i;
        }
        return -1;
    };
    auto btn_x = [](const sb::TouchInputAdapter& t, int i) { return t.ctx().eff.buttons[i].pos[0]; };
    auto btn_y = [](const sb::TouchInputAdapter& t, int i) { return t.ctx().eff.buttons[i].pos[1]; };

    // 3a. >= 48dp touch targets on a high-DPI phone, even at the smallest controls scale
    {
        sb::TouchInputAdapter hi{};
        hi.set_viewport(2400.0f, 1080.0f);
        hi.set_display_scale(2.75f);
        hi.set_controls_scale(0.7f);
        bool all_big = true;
        int pills = 0;
        float pill_px[3] = {0, 0, 0}, pill_rx[3] = {0, 0, 0}; // sized for the FPV build's 3 pills
        for (int mode = 0; mode < 2; ++mode) {
            hi.set_fpv_mode(mode == 1);
            tc_draw_list_t dl{};
            hi.build_draw_list(&dl);
            for (int i = 0; i < dl.count; ++i) {
                const tc_draw_item_t& it = dl.items[i];
                if (it.kind != TC_DRAW_BUTTON) continue;
                if (std::min(it.prx, it.pry) * 2.0f < 48.0f * 2.75f - 0.5f) all_big = false;
                if (mode == 0 && sb::TouchInputAdapter::is_utility_action(it.action) && pills < kUtilityPills) {
                    pill_px[pills] = it.px;
                    pill_rx[pills] = it.prx;
                    pills++;
                }
            }
        }
        bool no_overlap = pills == kUtilityPills;
        for (int a = 0; a < pills; ++a)
            for (int b = a + 1; b < pills; ++b)
                if (std::fabs(pill_px[a] - pill_px[b]) < pill_rx[a] + pill_rx[b]) no_overlap = false;
        CHECK(all_big && no_overlap && hi.top_pills_bottom_y() >= 48.0f * 2.75f - 0.5f,
              "TouchInputAdapter (mods/touch-controls) keeps every button & Reset/Mode/Menu pill >= 48dp without overlap");
    }

    // 3b. FPS Two-Thumb: floating move stick + look pad (radians -> degrees) + drag-to-aim Fire + momentary ADS
    {
        sb::TouchInputAdapter t{};
        t.set_viewport(1280.0f, 720.0f);
        t.set_look_sensitivity(140.0f);
        const float sx = 1280.0f / 720.0f;
        CHECK(t.active_preset() == TC_PRESET_FPS_TWO_THUMB && find_btn(t, sb::kTouchActionDash) >= 0,
              "TouchInputAdapter defaults to TC_PRESET_FPS_TWO_THUMB with sandbox Dash button");

        const int fire = find_btn(t, TC_ACTION_FIRE);
        const bool c1 = t.on_finger_down(101, 0.16f, 0.72f);
        t.on_finger_motion(101, 0.21f, 0.62f);
        const bool c2 = t.on_finger_down(102, 0.60f, 0.30f);
        t.on_finger_motion(102, 0.65f, 0.25f);
        const bool c3 = t.on_finger_down(103, btn_x(t, fire), btn_y(t, fire));
        const sb::TouchFrameOutput f1 = t.sample_and_consume(1.0f / 60.0f);
        const float expect_dx = 0.05f * sx * 140.0f;
        CHECK(c1 && c2 && c3 && t.active_finger_count() == 3 &&
              f1.move_x > 0.1f && f1.move_y > 0.2f && std::hypot(f1.move_x, f1.move_y) <= 1.001f &&
              std::fabs(f1.look_dx_deg - expect_dx) < expect_dx * 0.05f && f1.look_dy_deg > 0.0f &&
              f1.fire_held && f1.fire_pressed,
              "Two-Thumb: move stick + look pad (tc radians -> degrees x touch_look_sens) + Fire tracked simultaneously");

        t.on_finger_up(102, 0.65f, 0.25f);
        t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_motion(103, btn_x(t, fire) + 0.03f, btn_y(t, fire) - 0.02f);
        const sb::TouchFrameOutput f2 = t.sample_and_consume(1.0f / 60.0f);
        CHECK(f2.fire_held && !f2.fire_pressed && f2.look_dx_deg > 1.0f && f2.look_dy_deg > 0.0f,
              "Two-Thumb drag-to-aim: dragging the finger holding Fire keeps firing and aims");

        t.on_finger_up(103, btn_x(t, fire), btn_y(t, fire));
        const int ads = find_btn(t, TC_ACTION_ALT_FIRE);
        // Default Touch ADS mode is Toggle: tap 1 latches ADS on across release, tap 2 turns ADS off
        t.on_finger_down(110, btn_x(t, ads), btn_y(t, ads));
        const sb::TouchFrameOutput a1 = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_up(110, btn_x(t, ads), btn_y(t, ads));
        const sb::TouchFrameOutput a2 = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_down(111, btn_x(t, ads), btn_y(t, ads));
        const sb::TouchFrameOutput a3 = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_up(111, btn_x(t, ads), btn_y(t, ads));
        // Hold mode: momentary held + edge
        t.set_ads_toggle(false);
        t.on_finger_down(112, btn_x(t, ads), btn_y(t, ads));
        const sb::TouchFrameOutput h1 = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_up(112, btn_x(t, ads), btn_y(t, ads));
        const sb::TouchFrameOutput h2 = t.sample_and_consume(1.0f / 60.0f);
        CHECK(a1.ads_held && a1.ads_pressed && a2.ads_held && !a3.ads_held &&
              h1.ads_held && h1.ads_pressed && !h2.ads_held,
              "Touch ADS defaults to Toggle (tap latches on/off) and supports Hold (momentary) mode");

        // 3b2. Contextual Dash: hidden when unavailable, visible when available, labeled Dash (auto) in Edit Mode
        {
            const int dash_idx = find_btn(t, sb::kTouchActionDash);
            const float dx = t.ctx().eff.buttons[dash_idx].pos[0];
            const float dy = t.ctx().eff.buttons[dash_idx].pos[1];
            t.set_dash_available(false);
            tc_draw_list_t dl_off{};
            t.build_draw_list(&dl_off);
            bool dash_drawn_off = false;
            for (int i = 0; i < dl_off.count; ++i)
                if (dl_off.items[i].action == sb::kTouchActionDash) dash_drawn_off = true;
            t.on_finger_down(201, dx, dy);
            const sb::TouchFrameOutput doff = t.sample_and_consume(1.0f / 60.0f);
            t.on_finger_up(201, dx, dy);
            t.sample_and_consume(1.0f / 60.0f);

            t.set_dash_available(true);
            tc_draw_list_t dl_on{};
            t.build_draw_list(&dl_on);
            bool dash_drawn_on = false;
            for (int i = 0; i < dl_on.count; ++i)
                if (dl_on.items[i].action == sb::kTouchActionDash) dash_drawn_on = true;
            t.on_finger_down(202, dx, dy);
            const sb::TouchFrameOutput don = t.sample_and_consume(1.0f / 60.0f);
            t.on_finger_up(202, dx, dy);
            t.sample_and_consume(1.0f / 60.0f);

            t.set_dash_available(false);
            t.set_layout_edit_mode(true);
            tc_draw_list_t dl_ed{};
            t.build_draw_list(&dl_ed);
            bool dash_auto_in_edit = false;
            for (int i = 0; i < dl_ed.count; ++i) {
                if (dl_ed.items[i].action == sb::kTouchActionDash &&
                    std::strcmp(dl_ed.items[i].label, "Dash (auto)") == 0) {
                    dash_auto_in_edit = true;
                }
            }
            t.set_layout_edit_mode(false);
            CHECK(!dash_drawn_off && !doff.dash_pressed && dash_drawn_on && don.dash_pressed && dash_auto_in_edit,
                  "Contextual Dash: hidden & inert when unavailable, active when ready, and shown as Dash (auto) in Edit Mode");
        }

        // 3b3. Release-to-Fire (Shotgun/Sniper): arms on press + drag-aims, fires on release, cancels on swap/menu
        {
            t.set_release_to_fire(true);
            t.set_release_to_fire_weapon(true);
            const int fidx = find_btn(t, TC_ACTION_FIRE);
            const float fx = btn_x(t, fidx), fy = btn_y(t, fidx);
            t.on_finger_down(210, fx, fy);
            t.on_finger_motion(210, fx + 0.03f, fy - 0.01f);
            const sb::TouchFrameOutput armed_out = t.sample_and_consume(1.0f / 60.0f);
            t.on_finger_up(210, fx + 0.03f, fy - 0.01f);
            const sb::TouchFrameOutput fire_out  = t.sample_and_consume(1.0f / 60.0f);
            // Weapon swap cancels armed shot without firing
            t.on_finger_down(211, fx, fy);
            t.sample_and_consume(1.0f / 60.0f);
            t.cancel_armed_fire();
            t.on_finger_up(211, fx, fy);
            const sb::TouchFrameOutput cancel_out = t.sample_and_consume(1.0f / 60.0f);
            // Disabling release-to-fire restores press-to-fire
            t.set_release_to_fire(false);
            t.on_finger_down(212, fx, fy);
            const sb::TouchFrameOutput press_out = t.sample_and_consume(1.0f / 60.0f);
            t.on_finger_up(212, fx, fy);
            t.sample_and_consume(1.0f / 60.0f);
            CHECK(armed_out.fire_armed && !armed_out.fire_pressed && armed_out.look_dx_deg > 0.5f &&
                  !fire_out.fire_armed && fire_out.fire_pressed &&
                  !cancel_out.fire_armed && !cancel_out.fire_pressed &&
                  !press_out.fire_armed && press_out.fire_pressed,
                  "Release-to-Fire: arms+drag-aims on press, fires on release, cancels cleanly, and respects disable toggle");
        }

        // 3b4. Touch layout overrides: custom pos/scale hit-test + reset-one / reset-all
        {
            sb::TouchControlOverride ov{};
            ov.customized = true;
            ov.has_pos    = true;
            ov.nx         = 0.62f;
            ov.ny         = 0.44f;
            ov.scale      = 1.40f;
            ov.opacity    = 0.70f;
            t.set_control_override(sb::TouchControlSlot::Jump, ov);
            sb::TouchControlSlot hit_slot = sb::TouchControlSlot::Count;
            const bool hit_new = t.hit_test_slot(0.62f, 0.44f, hit_slot) && hit_slot == sb::TouchControlSlot::Jump;
            t.reset_control_override(sb::TouchControlSlot::Jump);
            float cx = 0.0f, cy = 0.0f;
            const bool restored = t.slot_screen_center(sb::TouchControlSlot::Jump, cx, cy) && cx > 0.80f && cy > 0.70f;
            CHECK(hit_new && restored && !t.layout_overrides().any_customized(),
                  "TouchInputAdapter layout overrides hit-test at custom pos/scale and reset cleanly");
        }
    }

    // 3c. FPS Claw preset + 3d. ui_open / libfpv overlay pills-only gate
    {
        sb::TouchInputAdapter t{};
        t.set_viewport(1280.0f, 720.0f);
        t.set_fps_preset(sb::TouchFpsPreset::Claw);
        const int fire_idx = find_btn(t, TC_ACTION_FIRE, 0);
        const int fire2    = find_btn(t, TC_ACTION_FIRE, 1);
        const bool claimed = fire_idx >= 0 && t.on_finger_down(301, btn_x(t, fire_idx), btn_y(t, fire_idx));
        const sb::TouchFrameOutput cf = t.sample_and_consume(1.0f / 60.0f);
        CHECK(t.active_preset() == TC_PRESET_FPS_CLAW && fire2 >= 0 && btn_x(t, fire_idx) < 0.2f &&
              btn_y(t, fire_idx) < 0.4f && claimed && cf.fire_held,
              "FPS Claw preset: upper-left index-finger Fire + right-thumb fallback Fire");
        t.clear_all();

        t.set_fps_preset(sb::TouchFpsPreset::TwoThumb);
        t.set_ui_open(true);
        const int menu  = find_btn(t, TC_ACTION_MENU);
        const int reset = find_btn(t, TC_ACTION_RESET);
        const bool stick_blocked = !t.on_finger_down(401, 0.20f, 0.70f);
        const bool look_blocked  = !t.on_finger_down(402, 0.60f, 0.50f);
        const bool menu_ok = t.on_finger_down(403, btn_x(t, menu), btn_y(t, menu));
        const sb::TouchFrameOutput g1 = t.sample_and_consume(1.0f / 60.0f);
        tc_draw_list_t ui_dl{};
        t.build_draw_list(&ui_dl);
        bool only_pills = ui_dl.count == kUtilityPills;
        for (int i = 0; i < ui_dl.count; ++i)
            if (!sb::TouchInputAdapter::is_utility_action(ui_dl.items[i].action)) only_pills = false;
        CHECK(stick_blocked && look_blocked && menu_ok && g1.toggle_menu_pressed && only_pills &&
              std::strcmp(t.ctx().eff.buttons[menu].label, "Close") == 0 &&
              std::fabs(g1.move_x) < 1e-6f && std::fabs(g1.look_dx_deg) < 1e-6f,
              "ui_open gate: only Reset/Mode/Close pills are claimed & drawn; every other touch reaches ImGui");
        t.on_finger_up(403);
        t.set_ui_open(false);
        t.set_overlay_open(true);
        const bool reset_blocked = !t.on_finger_down(404, btn_x(t, reset), btn_y(t, reset));
        const bool close_ok = t.on_finger_down(405, btn_x(t, menu), btn_y(t, menu));
        tc_draw_list_t ov_dl{};
        t.build_draw_list(&ov_dl);
        CHECK(reset_blocked && close_ok && ov_dl.count == 1 && ov_dl.items[0].action == TC_ACTION_MENU,
              "libfpv overlay gate: only the CLOSE pill stays reachable and drawn");
    }

    // 3e. FPV Mode-2: floating non-centering throttle, self-centering pitch/roll, momentary ARM -> RC mapper
    {
        sb::TouchInputAdapter t{};
        t.set_viewport(1280.0f, 720.0f);
        t.set_fpv_mode(true);
        const sb::TouchFrameOutput idle = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_down(501, 0.20f, 0.70f);
        t.on_finger_motion(501, 0.20f, 0.45f);
        t.on_finger_down(502, 0.80f, 0.60f);
        t.on_finger_motion(502, 0.85f, 0.52f);
        const sb::TouchFrameOutput held = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_up(501, 0.20f, 0.45f);
        t.on_finger_up(502, 0.85f, 0.52f);
        const sb::TouchFrameOutput rel = t.sample_and_consume(1.0f / 60.0f);
        CHECK(t.active_preset() == TC_PRESET_FPV_MODE_2 && std::fabs(idle.fpv_throttle + 1.0f) < 1e-4f &&
              held.fpv_throttle > -0.5f && held.fpv_roll > 0.1f && held.fpv_pitch > 0.1f &&
              std::fabs(rel.fpv_throttle - held.fpv_throttle) < 1e-4f &&
              std::fabs(rel.fpv_roll) < 1e-5f && std::fabs(rel.fpv_pitch) < 1e-5f,
              "FPV Mode-2: floating throttle holds on release (non-centering) while pitch/roll self-center");

        const int arm = find_btn(t, TC_ACTION_ARM);
        t.on_finger_down(503, btn_x(t, arm), btn_y(t, arm));
        const sb::TouchFrameOutput arm1 = t.sample_and_consume(1.0f / 60.0f);
        const sb::TouchFrameOutput arm2 = t.sample_and_consume(1.0f / 60.0f);
        t.on_finger_up(503);

        sb::FpvGamepadRcMapper mapper{};
        float ch[10] = {};
        sb::FpvGamepadInput gp{};
        gp.left_y = rel.fpv_throttle;
        gp.btn_arm = arm1.fpv_arm_pressed;
        gp.pre_conditioned = true;
        mapper.map_channels(gp, true, true, ch);
        gp.btn_arm = arm2.fpv_arm_pressed;
        mapper.map_channels(gp, true, true, ch);
        CHECK(arm1.fpv_arm_pressed && !arm2.fpv_arm_pressed && mapper.armed &&
              std::fabs(ch[2] - rel.fpv_throttle) < 1e-5f && ch[4] > 0.5f,
              "Momentary touch ARM edge toggles arm once; pre-conditioned throttle passes straight to RC channel");

        t.reset_latched();
        const sb::TouchFrameOutput after_reset = t.sample_and_consume(1.0f / 60.0f);
        CHECK(std::fabs(after_reset.fpv_throttle + 1.0f) < 1e-4f && t.active_finger_count() == 0,
              "reset_latched() returns the non-centering throttle to idle (-1) after a drone reset");
    }

    // 3f. Scale / opacity / left-handed mirror settings flow into tc_set_settings
    {
        sb::TouchInputAdapter t{};
        t.set_viewport(1280.0f, 720.0f);
        const int fire = find_btn(t, TC_ACTION_FIRE);
        const float base_x = btn_x(t, fire);
        const float base_r = t.ctx().eff.buttons[fire].radius;
        t.set_left_handed(true);
        t.set_controls_scale(1.5f);
        t.set_opacity(0.40f);
        tc_draw_list_t dl{};
        t.build_draw_list(&dl);
        bool alpha_ok = dl.count > 0;
        for (int i = 0; i < dl.count; ++i)
            if (dl.items[i].alpha > 0.40f + 1e-4f) alpha_ok = false;
        const float mirrored_x = btn_x(t, find_btn(t, TC_ACTION_FIRE));
        t.set_controls_scale(9.0f);
        t.set_opacity(0.0f);
        t.set_look_sensitivity(10000.0f);
        CHECK(std::fabs(mirrored_x - (1.0f - base_x)) < 0.02f &&
              t.ctx().eff.buttons[find_btn(t, TC_ACTION_FIRE)].radius > base_r * 1.4f && alpha_ok &&
              std::fabs(t.controls_scale() - 1.5f) < 1e-5f && std::fabs(t.opacity() - 0.25f) < 1e-5f &&
              std::fabs(t.look_sensitivity() - sb::TouchInputAdapter::kMaxLookSensDeg) < 1e-3f,
              "Left-handed mirror, controls scale, opacity & look sens apply to tc settings and clamp to UI ranges");

        t.on_finger_down(601, 0.80f, 0.70f);
        t.clear_all();
        const sb::TouchFrameOutput cl = t.sample_and_consume(1.0f / 60.0f);
        CHECK(t.active_finger_count() == 0 && !cl.fire_held && std::fabs(cl.move_x) < 1e-6f,
              "TouchInputAdapter::clear_all (tc_reset_all) releases every finger on background / focus loss");
    }

    // 3e. Touch look acceleration through the adapter: slow drags 1:1, quick third-of-screen flick ~180 deg
    {
        // 20:9 phone landscape; min-jerk flick of `dist_ss` short-side units over `dur` seconds at 60 Hz
        auto flick = [](sb::TouchInputAdapter& t, float dist_ss, float dur) {
            const float sx = 2400.0f / 1080.0f;
            float total = 0.0f;
            t.on_finger_down(901, 0.55f, 0.5f);
            for (int i = 1; i <= static_cast<int>((dur + 0.2f) * 60.0f); ++i) {
                const float u = std::min(1.0f, i / 60.0f / dur);
                const float m = u * u * u * (10.0f - 15.0f * u + 6.0f * u * u);
                t.on_finger_motion(901, 0.55f + dist_ss * m / sx, 0.5f);
                total += t.sample_and_consume(1.0f / 60.0f).look_dx_deg;
            }
            t.on_finger_up(901);
            t.sample_and_consume(1.0f / 60.0f);
            return total;
        };
        sb::TouchInputAdapter t{};
        t.set_viewport(2400.0f, 1080.0f);
        t.set_look_sensitivity(140.0f);
        const float third = 2400.0f / 3.0f / 1080.0f;
        const float slow  = flick(t, third, 1.0f);
        const float quick = flick(t, third, 0.17f);
        sb::TouchLookAccel off = t.look_accel();
        off.enabled = false;
        t.set_look_accel(off);
        const float quick_off = flick(t, third, 0.17f);
        CHECK(t.look_accel().enabled == false && std::fabs(slow - third * 140.0f) < 0.5f &&
                  std::fabs(quick_off - third * 140.0f) < 0.5f && quick > 160.0f && quick < 210.0f,
              "Touch look accel (default ON): 1 s drag stays 1:1, 0.17 s third-of-screen flick turns ~180 deg");

        sb::TouchLookAccel wild{};
        wild.threshold = -5.0f;
        wild.max_mult  = 99.0f;
        wild.edge_rate_deg = 1e9f;
        t.set_look_accel(wild);
        CHECK(t.look_accel().threshold == 0.0f && t.look_accel().max_mult == 5.0f &&
                  t.look_accel().edge_rate_deg == 540.0f && t.ctx().eff.look.accel_max == 5.0f,
              "TouchLookAccel clamps to UI ranges and reaches tc_look_cfg_t");
    }
}

// ---------------------------------------------------------------------------
// Aiming Range: strafe dummy zone hitboxes + drill scoring / seeded spawns / CSV
// ---------------------------------------------------------------------------
static sb::Vec3 drill_dir_deg(float yaw_deg, float pitch_deg) {
    const float y = yaw_deg * sb::kDegToRad;
    const float p = pitch_deg * sb::kDegToRad;
    return {std::cos(p) * std::sin(y), std::cos(p) * std::cos(y), std::sin(p)};
}

static sb::Vec3 drill_target_dir(const sb::DrillSession& s, const sb::DrillTarget& t, sb::Vec3 eye) {
    sb::Vec3 c{}, h{};
    float yaw = 0.0f;
    s.target_world_box(t, c, h, yaw);
    return sb::normalize(c - eye);
}

static void test_range_strafe_dummy() {
    using namespace sb;
    // 1. Human proportions
    const auto& parts = dummy_parts();
    float top = 0.0f, bottom = 10.0f;
    int zone_counts[3] = {0, 0, 0};
    for (const auto& p : parts) {
        top = std::max(top, p.center.z + p.half.z);
        bottom = std::min(bottom, p.center.z - p.half.z);
        zone_counts[static_cast<int>(p.zone)]++;
    }
    CHECK(parts.size() == 13 && std::fabs(top - kDummyStandHeight) < 0.01f && bottom < 0.02f,
          "Dummy mannequin is ~1.78 m tall, standing on the floor, built from 13 parts");
    CHECK(zone_counts[0] == 1 && zone_counts[1] == 3 && zone_counts[2] == 9,
          "Dummy parts map to head (1) / upper body (3) / lower body & limbs (9) zones");
    const float head_w = parts[0].half.x * 2.0f, chest_w = parts[2].half.x * 2.0f;
    const float head_h = parts[0].half.z * 2.0f;
    CHECK(head_w < chest_w * 0.6f && head_h / kDummyStandHeight < 0.16f,
          "Dummy head hitbox is small relative to the body (competitive-FPS proportions)");

    // 2. Zone hit test (static, facing the firing line)
    StrafeDummy d{};
    d.cfg.pattern = DummyPattern::Static;
    d.cfg.distance_m = 10;
    d.reset();
    const Vec3 viewer{0.0f, 14.0f, 1.6f};
    for (int i = 0; i < 120; ++i) d.step(1.0f / 120.0f, viewer);
    CHECK(std::fabs(d.feet_pos().y - 24.0f) < 1e-3f && std::fabs(d.yaw_rad()) < 1e-3f,
          "Static dummy stands in the 10 m lane (Y=24) facing the firing line");
    const Vec3 fwd{0.0f, 1.0f, 0.0f};
    const DummyHit h_head = d.raycast({0.0f, 14.0f, 1.655f}, fwd, 100.0f);
    const DummyHit h_chest = d.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f);
    const DummyHit h_leg = d.raycast({0.095f, 14.0f, 0.60f}, fwd, 100.0f);
    const DummyHit h_arm = d.raycast({0.245f, 14.0f, 1.27f}, fwd, 100.0f);
    const DummyHit h_gap = d.raycast({0.0f, 14.0f, 0.30f}, fwd, 100.0f);
    const DummyHit h_over = d.raycast({0.0f, 14.0f, 1.85f}, fwd, 100.0f);
    CHECK(h_head.hit && h_head.zone == DummyZone::Head && std::fabs(h_head.distance - (10.0f - 0.105f)) < 0.01f,
          "Ray at head height hits the Head zone at the correct distance");
    CHECK(h_chest.hit && h_chest.zone == DummyZone::UpperBody, "Ray at chest height hits the Upper Body zone");
    CHECK(h_leg.hit && h_leg.zone == DummyZone::LowerLimbs, "Ray at thigh height hits the Lower/Limbs zone");
    CHECK(h_arm.hit && h_arm.zone == DummyZone::LowerLimbs, "Ray through the upper arm hits the Lower/Limbs zone");
    CHECK(!h_gap.hit && !h_over.hit, "Rays between the legs and above the head miss the dummy");

    // 3. Oriented hitboxes: rotate 90 deg and shoot from the side
    d.debug_set_state({0.0f, 24.0f, 0.0f}, 0.5f * kPi);
    const DummyHit side_arm = d.raycast({-5.0f, 24.245f, 1.27f}, {1.0f, 0.0f, 0.0f}, 20.0f);
    const DummyHit side_miss = d.raycast({-5.0f, 24.31f, 1.30f}, {1.0f, 0.0f, 0.0f}, 20.0f);
    d.debug_set_state({0.0f, 24.0f, 0.0f}, 0.0f);
    const DummyHit unrot_arm = d.raycast({-5.0f, 24.245f, 1.27f}, {1.0f, 0.0f, 0.0f}, 20.0f);
    CHECK(side_arm.hit && side_arm.zone == DummyZone::LowerLimbs && !side_miss.hit && !unrot_arm.hit,
          "Dummy hitboxes follow the dummy's yaw (oriented boxes, not world AABBs)");

    // 4. Damage model: head x4 kills from 100 HP; body 30; respawn after delay
    StrafeDummy k{};
    k.cfg.pattern = DummyPattern::Static;
    k.reset();
    for (int i = 0; i < 10; ++i) k.step(1.0f / 120.0f, viewer);
    DummyShotResult rb = k.apply_hit(k.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f), 30.0f);
    CHECK(rb.hit && !rb.killed && std::fabs(rb.damage - 30.0f) < 1e-3f && std::fabs(k.hp() - 70.0f) < 1e-3f,
          "Upper-body hit deals base damage (30) and leaves the dummy alive");
    for (int i = 0; i < 24; ++i) k.step(1.0f / 120.0f, viewer); // 0.2 s later
    DummyShotResult rh = k.apply_hit(k.raycast({0.0f, 14.0f, 1.655f}, fwd, 100.0f), 30.0f);
    CHECK(rh.hit && rh.killed && rh.zone == DummyZone::Head && std::fabs(rh.ttk_s - 0.2f) < 0.01f &&
          k.stats.kills == 1 && k.stats.zone_hits[0] == 1 && k.stats.zone_hits[1] == 1,
          "Headshot (x4) kills, records TTK from first damage, and tracks per-zone hits");
    CHECK(!k.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f).hit, "Dead dummy is not hittable while respawning");
    for (int i = 0; i < 150; ++i) k.step(1.0f / 120.0f, viewer); // 1.25 s
    CHECK(k.alive() && std::fabs(k.hp() - k.cfg.max_hp) < 1e-3f && k.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f).hit,
          "Dummy respawns with full HP after the respawn delay");

    // 5. ADAD strafe realism: capped speed, capped acceleration, many direction changes, stays in lane
    StrafeDummy s{};
    s.cfg.pattern = DummyPattern::StrafeADAD;
    s.cfg.max_speed_mps = 5.0f;
    s.cfg.accel_mps2 = 32.0f;
    s.cfg.seed = 77u;
    s.reset();
    const float dt = 1.0f / 120.0f;
    float max_speed = 0.0f, max_dv = 0.0f, max_off = 0.0f;
    int flips = 0;
    float prev_vx = 0.0f;
    int prev_sign = 0;
    for (int i = 0; i < 120 * 10; ++i) {
        s.step(dt, viewer);
        const Vec3 v = s.velocity();
        max_speed = std::max(max_speed, length(v));
        max_dv = std::max(max_dv, std::fabs(v.x - prev_vx));
        max_off = std::max(max_off, std::fabs(s.feet_pos().x));
        const int sign = (v.x > 0.5f) ? 1 : (v.x < -0.5f ? -1 : 0);
        if (sign != 0 && prev_sign != 0 && sign != prev_sign) flips++;
        if (sign != 0) prev_sign = sign;
        prev_vx = v.x;
    }
    CHECK(max_speed <= 5.0f + 1e-3f && max_speed > 4.5f, "Strafe dummy reaches but never exceeds the configured max speed");
    CHECK(max_dv <= 32.0f * dt + 1e-3f, "Strafe dummy accelerates/decelerates at a finite player-like rate (no instant reversals)");
    CHECK(flips >= 8, "Strafe dummy changes direction repeatedly (ADAD) over 10 s");
    CHECK(max_off <= s.cfg.lane_half_width + 0.6f + 1e-3f, "Strafe dummy stays inside its lane");

    // 6. Seeded repeatability + sim-time hit testing on a moving dummy
    StrafeDummy a{}, b{}, c{};
    a.cfg.seed = b.cfg.seed = 4242u;
    c.cfg.seed = 99u;
    a.reset(); b.reset(); c.reset();
    for (int i = 0; i < 600; ++i) { a.step(dt, viewer); b.step(dt, viewer); c.step(dt, viewer); }
    CHECK(std::fabs(a.feet_pos().x - b.feet_pos().x) < 1e-6f && std::fabs(a.velocity().x - b.velocity().x) < 1e-6f,
          "Same dummy seed reproduces the exact same strafe path");
    CHECK(std::fabs(a.feet_pos().x - c.feet_pos().x) > 1e-3f || std::fabs(a.velocity().x - c.velocity().x) > 1e-3f,
          "Different dummy seeds produce different strafe paths");
    const Vec3 chest = a.zone_aim_point(DummyZone::UpperBody);
    const Vec3 to_chest = normalize(chest - viewer);
    CHECK(a.raycast(viewer, to_chest, 100.0f).hit, "Ray aimed at the moving dummy's current chest position hits");
    // Advance until the dummy has strafed clear of the stale aim line (bounded), then the stale ray must miss
    const float x_before = a.feet_pos().x;
    int guard = 0;
    while (std::fabs(a.feet_pos().x - x_before) < 0.7f && guard++ < 120 * 5) a.step(dt, viewer);
    CHECK(std::fabs(a.feet_pos().x - x_before) >= 0.7f && !a.raycast(viewer, to_chest, 100.0f).hit,
          "Stale aim misses once the dummy has strafed away (hitboxes move with sim time)");

    // 7. Random walk + jump/crouch stay finite and in bounds
    StrafeDummy w{};
    w.cfg.pattern = DummyPattern::RandomWalk;
    w.cfg.crouch = true;
    w.cfg.jump = true;
    w.reset();
    bool finite = true, in_box = true;
    float max_crouch = 0.0f, max_z = 0.0f;
    for (int i = 0; i < 120 * 8; ++i) {
        w.step(dt, viewer);
        const Vec3 p = w.feet_pos();
        finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
        in_box = in_box && std::fabs(p.x) <= w.cfg.lane_half_width + 0.61f && std::fabs(p.y - 24.0f) <= 3.01f && p.z >= 0.0f;
        max_crouch = std::max(max_crouch, w.crouch_amount());
        max_z = std::max(max_z, p.z);
    }
    CHECK(finite && in_box && max_crouch > 0.5f && max_z > 0.2f && max_z < 1.0f,
          "Random-walk dummy with crouch/jump stays finite, in its box, and actually crouches and hops");
}

static void test_range_drills() {
    using namespace sb;
    const Vec3 eye{0.0f, 14.0f, 1.6f};
    const float dt = 1.0f / 120.0f;

    // 1. Angular target size is preserved regardless of render distance
    bool ang_ok = true;
    for (float dist : {8.0f, 12.0f, 25.0f}) {
        DrillConfig cfg{};
        cfg.type = DrillType::StaticGrid;
        cfg.countdown_s = 0.0f;
        cfg.distance_m = dist;
        DrillSession s{};
        s.start(cfg, eye, 0.0f);
        for (const auto& t : s.targets()) {
            Vec3 c{}, h{};
            float yaw = 0.0f;
            s.target_world_box(t, c, h, yaw);
            const float ang = 2.0f * std::atan(h.x / length(c - eye)) * kRadToDeg;
            if (std::fabs(ang - t.size_deg) > 0.02f || c.z - h.z < 0.2f) ang_ok = false;
        }
    }
    CHECK(ang_ok, "Drill target angular size matches the preset at any render distance and stays above the floor");
    const DrillPreset pe = drill_preset(DrillType::StaticGrid, DrillDifficulty::Easy);
    const DrillPreset ph = drill_preset(DrillType::StaticGrid, DrillDifficulty::Hard);
    CHECK(pe.target_deg > ph.target_deg && pe.spacing_deg < ph.spacing_deg, "Easy targets are larger and closer together than Hard");

    // 2. Seeded spawns + perfect-aim bot scoring (Static Grid)
    auto run_grid = [&](uint32_t seed, std::vector<int>& cells) {
        DrillConfig cfg{};
        cfg.type = DrillType::StaticGrid;
        cfg.seed = seed;
        cfg.countdown_s = 0.5f;
        cfg.duration_s = 5.0f;
        cfg.grid_alive = 3;
        DrillSession s{};
        s.start(cfg, eye, 0.0f);
        Vec3 aim{0.0f, 1.0f, 0.0f};
        int frames = 0;
        while (s.active() && frames < 120 * 10) {
            s.step(dt, eye, aim);
            if (s.phase() == DrillPhase::Running && (frames % 12) == 0) {
                for (const auto& t : s.targets()) {
                    if (!t.alive) continue;
                    aim = drill_target_dir(s, t, eye);
                    cells.push_back(t.cell);
                    s.step(dt, eye, aim);
                    s.on_shot(eye, aim, 1000.0f);
                    break;
                }
            }
            frames++;
        }
        return s;
    };
    std::vector<int> cells_a, cells_b, cells_c;
    const DrillSession ga = run_grid(1337u, cells_a);
    const DrillSession gb = run_grid(1337u, cells_b);
    const DrillSession gc = run_grid(2024u, cells_c);
    CHECK(ga.phase() == DrillPhase::Finished && ga.summary().valid, "Static Grid drill finishes after its duration with a summary");
    CHECK(cells_a == cells_b && cells_a.size() > 10, "Same drill seed reproduces the exact spawn sequence");
    CHECK(cells_a != cells_c, "Different drill seeds produce different spawn sequences");
    const DrillMetrics& gm = ga.summary().metrics;
    CHECK(gm.shots == gm.hits && gm.kills == gm.hits && gm.kills > 10 &&
          ga.summary().score == drill_score(DrillType::StaticGrid, gm) && ga.summary().score == gm.kills * 100,
          "Perfect-aim grid run: 100% accuracy, score = kills x accuracy");
    CHECK(gm.ttt_s.size() >= static_cast<size_t>(gm.kills) && gm.ttk_s.size() == static_cast<size_t>(gm.kills) &&
          gm.mean_ttk_ms() >= gm.mean_ttt_ms() - 1e-3f,
          "Grid run records time-to-target and time-to-kill for every kill (TTK >= TTT)");
    CHECK(std::fabs(gm.elapsed_s - 5.0f) < 0.02f, "Countdown does not count toward the drill's run time");

    // 3. Smooth Track: on-target % and score
    auto run_track = [&](bool follow) {
        DrillConfig cfg{};
        cfg.type = DrillType::SmoothTrack;
        cfg.countdown_s = 0.0f;
        cfg.duration_s = 4.0f;
        DrillSession s{};
        s.start(cfg, eye, 0.0f);
        Vec3 aim = drill_dir_deg(0.0f, -20.0f);
        while (s.active()) {
            if (follow && !s.targets().empty()) aim = drill_target_dir(s, s.targets()[0], eye);
            s.step(dt, eye, aim);
        }
        return s.summary();
    };
    const DrillSummary tf = run_track(true);
    const DrillSummary tm = run_track(false);
    CHECK(tf.metrics.on_target_pct() > 95.0f && tf.score == drill_score(DrillType::SmoothTrack, tf.metrics) && tf.score > 950,
          "Smooth Track: following the target scores ~100% on-target");
    CHECK(tm.metrics.on_target_pct() < 1.0f && tm.score < 10, "Smooth Track: aiming away scores ~0% on-target");

    // 4. Vertical Ladder: alternating high/low + overshoot / undershoot classification
    DrillConfig lc{};
    lc.type = DrillType::VerticalLadder;
    lc.countdown_s = 0.0f;
    lc.duration_s = 30.0f;
    DrillSession ls{};
    ls.start(lc, eye, 0.0f);
    float aim_deg[2] = {0.0f, 0.0f};
    auto aim_at = [&](float y, float p) {
        aim_deg[0] = y;
        aim_deg[1] = p;
        ls.step(dt, eye, drill_dir_deg(y, p));
        ls.step(dt, eye, drill_dir_deg(y, p)); // render-frame sample held over two fixed steps
    };
    aim_at(0.0f, 0.0f);
    const DrillTarget t1 = ls.targets()[0];
    // Flick 60% past the target, then come back and shoot -> vertical overshoot
    for (int i = 1; i <= 10; ++i) aim_at(t1.yaw_deg * 1.6f * i / 10.0f, t1.pitch_deg * 1.6f * i / 10.0f);
    for (int i = 1; i <= 6; ++i) aim_at(t1.yaw_deg * (1.6f - 0.1f * i), t1.pitch_deg * (1.6f - 0.1f * i));
    ls.on_shot(eye, drill_dir_deg(t1.yaw_deg, t1.pitch_deg), 1000.0f);
    const DrillTarget t2 = ls.targets()[0];
    CHECK(ls.metrics().kills == 1 && ls.metrics().overshoot_v == 1 && ls.metrics().overshoot_h == 0 &&
          ls.metrics().undershoot_v == 0, "Ladder: flicking past a high target counts one vertical overshoot");
    CHECK((t1.pitch_deg - lc.center_pitch_deg) * (t2.pitch_deg - lc.center_pitch_deg) < 0.0f,
          "Ladder targets alternate high / low around the layout center");
    // Stop halfway (hold still > 50 ms), then finish the flick and shoot -> vertical undershoot
    const float sy = aim_deg[0], sp = aim_deg[1];
    for (int i = 1; i <= 5; ++i) aim_at(sy + (t2.yaw_deg - sy) * 0.1f * i, sp + (t2.pitch_deg - sp) * 0.1f * i);
    for (int i = 0; i < 12; ++i) ls.step(dt, eye, drill_dir_deg(aim_deg[0], aim_deg[1]));
    for (int i = 6; i <= 10; ++i) aim_at(sy + (t2.yaw_deg - sy) * 0.1f * i, sp + (t2.pitch_deg - sp) * 0.1f * i);
    ls.on_shot(eye, drill_dir_deg(t2.yaw_deg, t2.pitch_deg), 1000.0f);
    CHECK(ls.metrics().kills == 2 && ls.metrics().undershoot_v == 1 && ls.metrics().overshoot_v == 1,
          "Ladder: stopping short of a low target counts one vertical undershoot");
    const int shots_before = ls.metrics().shots;
    ls.on_shot(eye, drill_dir_deg(60.0f, 30.0f), 1000.0f);
    CHECK(ls.metrics().shots == shots_before + 1 && ls.metrics().hits == 2 && ls.metrics().accuracy_pct() < 100.0f,
          "Missed drill shots count toward accuracy");
    // World occlusion: a wall closer than the target blocks the round
    const DrillTarget t3 = ls.targets()[0];
    CHECK(ls.on_shot(eye, drill_dir_deg(t3.yaw_deg, t3.pitch_deg), 1.0f) < 0, "Drill targets behind nearer world geometry are occluded");

    // 5. CSV logging + personal bests
    const std::string csv = (std::filesystem::temp_directory_path() / "portable_mods_aim_drills_test.csv").string();
    std::error_code ec;
    std::filesystem::remove(csv, ec);
    DrillSettingsSnapshot snap = {{"input_device", "gamepad+gyro"}, {"gamepad", "Pad, \"Pro\""}, {"wa_sensitivity", "1.000"}};
    DrillSummary s1 = ga.summary();
    DrillSummary s2 = tf;
    s2.score = 777;
    const bool w1 = append_drill_csv(csv, s1, "2026-11-30T10:00:00", snap);
    const bool w2 = append_drill_csv(csv, s2, "2026-11-30T10:01:00", snap);
    int headers = 0, rows = 0;
    bool snapshot_quoted = false;
    {
        std::ifstream in(csv);
        std::string line;
        while (std::getline(in, line)) {
            if (line.rfind("timestamp,", 0) == 0) {
                headers++;
                if (line.find("input_device") == std::string::npos) headers = 100;
            } else if (!line.empty()) {
                rows++;
                if (line.find("\"Pad, \"\"Pro\"\"\"") != std::string::npos) snapshot_quoted = true;
            }
        }
    }
    CHECK(w1 && w2 && headers == 1 && rows == 2 && snapshot_quoted,
          "Drill CSV appends one row per run under a single header with a quoted settings snapshot");
    int bests[3][3];
    load_drill_bests_csv(csv, bests);
    CHECK(bests[0][1] == s1.score && bests[1][1] == 777 && bests[2][1] == -1 && bests[0][0] == -1,
          "Personal bests are recovered per drill/difficulty from the CSV");
    std::filesystem::remove(csv, ec);

    // 6. Range settings round-trip through sandbox_settings.ini
    SandboxSettings rs{};
    rs.range_dummy_enabled = false;
    rs.range_dummy_pattern = 2;
    rs.range_dummy_speed = 6.5f;
    rs.range_dummy_rows = 5;
    rs.range_dummy_per_row = 2;
    rs.range_dummy_respawn_s = 3.25f;
    rs.range_dummy_jump = true;
    rs.range_clear_lane = false;
    rs.drill_type = 2;
    rs.drill_difficulty = 0;
    rs.drill_seed = 4321;
    rs.drill_grid_alive = 5;
    SandboxSettings rd{};
    const bool parsed = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(rs), rd);
    CHECK(parsed && !rd.range_dummy_enabled && rd.range_dummy_pattern == 2 && std::fabs(rd.range_dummy_speed - 6.5f) < 1e-4f &&
          rd.range_dummy_rows == 5 && rd.range_dummy_per_row == 2 && std::fabs(rd.range_dummy_respawn_s - 3.25f) < 1e-4f &&
          rd.range_dummy_jump && !rd.range_clear_lane && rd.drill_type == 2 &&
          rd.drill_difficulty == 0 && rd.drill_seed == 4321 && rd.drill_grid_alive == 5,
          "Aiming Range dummy & drill settings round-trip through the settings INI");

    // 7. Distinct headshot confirm voice renders finite audio and expires
    WeaponAudioSynth synth{};
    synth.trigger_headshot_confirm();
    const bool voice_on = synth.active_voice_count() == 1;
    std::vector<float> pcm(static_cast<size_t>(WeaponAudioSynth::kSampleRate / 5) * 2);
    synth.render_stereo(pcm.data(), WeaponAudioSynth::kSampleRate / 5);
    float peak = 0.0f;
    bool pcm_finite = true;
    for (float v : pcm) {
        pcm_finite = pcm_finite && std::isfinite(v);
        peak = std::max(peak, std::fabs(v));
    }
    CHECK(voice_on && pcm_finite && peak > 0.05f && peak <= 1.0f && synth.active_voice_count() == 0,
          "Headshot confirm ding renders finite, audible audio and expires within 200 ms");
}

// ---------------------------------------------------------------------------
// Round 2: weapons, respawn delay, multi-row dummies, host ADS (free-aim off), mouse sensitivity
// ---------------------------------------------------------------------------
static void test_range_weapons_ads_and_mouse() {
    using namespace sb;
    // 1. Weapon stats / damage
    const WeaponStats ar = weapon_defaults(WeaponId::AutoRifle);
    const WeaponStats br = weapon_defaults(WeaponId::BattleRifle);
    const WeaponStats sn = weapon_defaults(WeaponId::Sniper);
    const WeaponStats sg = weapon_defaults(WeaponId::Shotgun);
    CHECK(std::fabs(ar.damage - 18.0f) < 1e-4f && ar.auto_fire && std::fabs(ar.rpm - 600.0f) < 1e-3f && ar.follow_fa_ads,
          "Auto Rifle keeps full-auto 600 RPM and deals 18 damage by default");
    CHECK(!br.auto_fire && br.damage >= 35.0f && br.damage <= 40.0f && br.rpm >= 600.0f && br.rpm <= 700.0f &&
          std::fabs(br.ads_zoom - 2.0f) < 1e-4f && br.recoil_pitch_deg > 0.5f && br.hip_spread_deg > 0.0f,
          "Battle Rifle: semi-auto, 35-40 damage, 600-700 RPM cap, 2.0x true magnification zoom, real recoil");
    CHECK(sn.scoped && !sn.auto_fire && sn.ads_zoom >= 4.0f && sn.ads_zoom <= 6.0f &&
          sn.hip_spread_deg > sn.ads_spread_deg && sn.rpm <= 80.0f,
          "Sniper: scoped 5x true magnification, slow fire, hip spread > scoped spread");
    CHECK(!sg.auto_fire && sg.pellet_count == 8 && std::fabs(sg.rpm - 84.0f) < 1e-3f &&
          std::fabs(sg.damage - 15.12f) < 1e-4f && sg.hip_spread_deg >= 5.0f && sg.hip_spread_deg <= 6.5f &&
          sg.ads_spread_deg < sg.hip_spread_deg && std::fabs(sg.ads_zoom - 1.25f) < 1e-4f &&
          sg.is_shotgun && sg.has_cycle_feedback(),
          "Shotgun: pump 84 RPM (+20% vs 70), 8 pellets, 5-6 deg hip / tighter ADS, 1.25x zoom, 15.12 dmg/pellet (-10% vs 16.8), cycle feedback ON");
    // Shotgun linear distance falloff (full up to 8m -> 30% by 25m)
    CHECK(std::fabs(weapon_falloff_mult(sg, 5.0f) - 1.0f) < 1e-4f &&
          std::fabs(weapon_falloff_mult(sg, 8.0f) - 1.0f) < 1e-4f &&
          std::fabs(weapon_falloff_mult(sg, 16.5f) - 0.65f) < 1e-3f &&
          std::fabs(weapon_falloff_mult(sg, 25.0f) - 0.30f) < 1e-4f &&
          std::fabs(weapon_falloff_mult(sg, 40.0f) - 0.30f) < 1e-4f &&
          std::fabs(weapon_damage_at_distance(sg, 25.0f) - 4.536f) < 1e-3f,
          "Shotgun falloff: 100% close range (<=8m), linear to 30% (4.536 dmg/pellet) at 25m+");
    // Shotgun audio synth renders finite, audible audio and expires
    {
        WeaponAudioSynth sga{};
        sga.trigger_shotgun_blast();
        const bool active = sga.active_voice_count() == 1;
        std::vector<float> pcm(static_cast<size_t>(WeaponAudioSynth::kSampleRate) * 2); // 1.0 s
        sga.render_stereo(pcm.data(), WeaponAudioSynth::kSampleRate);
        float pk = 0.0f;
        bool finite = true;
        for (float v : pcm) {
            finite = finite && std::isfinite(v);
            pk = std::max(pk, std::fabs(v));
        }
        CHECK(active && finite && pk > 0.1f && pk <= 1.0f && sga.active_voice_count() == 0,
              "Shotgun blast + pump rack audio renders finite audible PCM and expires cleanly");
    }
    // Weapon Recoil toggle (default ON): suppresses camera & viewmodel kickback for all 4 guns when OFF
    {
        SandboxSettings def_rec{};
        CHECK(def_rec.weapon_recoil_enabled, "Weapon Recoil defaults to ON");
        const WeaponStats all_guns[4] = {ar, br, sn, sg};
        bool on_ok = true;
        bool off_ok = true;
        for (int i = 0; i < 4; ++i) {
            const EffectiveWeaponRecoil r_on  = effective_weapon_recoil(all_guns[i], true, 0.0f);
            const EffectiveWeaponRecoil r_off = effective_weapon_recoil(all_guns[i], false, 0.0f);
            if (r_on.viewmodel_kick <= 0.0f) on_ok = false;
            if (i > 0 && (r_on.pitch_deg <= 0.0f || r_on.yaw_deg <= 0.0f)) on_ok = false;
            if (r_off.pitch_deg != 0.0f || r_off.yaw_deg != 0.0f || r_off.viewmodel_kick != 0.0f) off_ok = false;
        }
        CHECK(on_ok && off_ok,
              "Weapon Recoil ON keeps camera/viewmodel kickback; OFF suppresses all recoil for Auto/Battle/Sniper/Shotgun");

        SandboxSettings s_off{}, rt_off{}, s_on{}, rt_on{}, missing_key{};
        s_off.weapon_recoil_enabled = false;
        s_on.weapon_recoil_enabled  = true;
        const bool p_off = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(s_off), rt_off);
        const bool p_on  = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(s_on), rt_on);
        const bool p_mis = deserialize_sandbox_settings_ini("settings_rev=13\nauto_fire=1\n", missing_key);
        CHECK(p_off && !rt_off.weapon_recoil_enabled &&
              p_on && rt_on.weapon_recoil_enabled &&
              p_mis && missing_key.weapon_recoil_enabled,
              "weapon_recoil_enabled persists cleanly through INI round-trip and defaults ON when omitted");
    }
    // Shotgun stats: 1 shot per trigger pull + pellet hit %
    {
        AimStats st{};
        st.record_shot(true, 8, 5);
        st.record_shot(false, 8, 0);
        CHECK(st.shots_fired == 2 && st.target_hits == 1 && st.pellets_fired == 16 && st.pellets_hit == 5 &&
              std::fabs(st.accuracy_pct() - 50.0f) < 1e-3f && std::fabs(st.pellet_hit_pct() - 31.25f) < 1e-3f,
              "AimStats counts shotgun blasts once (any pellet = hit) and tracks pellets hit %");
    }
    StrafeDummyConfig dc{};
    CHECK(shots_to_kill(dc.max_hp, sn.damage, dc.head_mult) == 1 && shots_to_kill(dc.max_hp, sn.damage, dc.upper_mult) == 2 &&
          shots_to_kill(dc.max_hp, ar.damage, dc.upper_mult) == 6 && shots_to_kill(dc.max_hp, br.damage, dc.head_mult) == 1 &&
          shots_to_kill(dc.max_hp, sg.damage, dc.head_mult, sg.pellet_count) == 1,
          "Shots-to-kill at 100 HP: sniper 1 head / 2 body, auto rifle 6 body, battle rifle 1 head, shotgun 1 close head");
    CHECK(std::fabs(sn.damage - 75.0f) < 1e-3f && shots_to_kill(dc.max_hp, sn.damage, dc.limb_mult) == 2 &&
          std::fabs(dc.head_mult - 4.0f) < 1e-6f && std::fabs(dc.upper_mult - 1.0f) < 1e-6f && std::fabs(dc.limb_mult - 0.75f) < 1e-6f &&
          shots_to_kill(dc.max_hp, ar.damage, dc.head_mult) == 2 && shots_to_kill(dc.max_hp, ar.damage, dc.limb_mult) == 8 &&
          shots_to_kill(dc.max_hp, br.damage, dc.upper_mult) == 3 && shots_to_kill(dc.max_hp, br.damage, dc.limb_mult) == 4 &&
          shots_to_kill(dc.max_hp, sg.damage, dc.upper_mult, sg.pellet_count) == 1 &&
          shots_to_kill(dc.max_hp, sg.damage, dc.limb_mult, sg.pellet_count) == 2,
          "STK head/upper/limbs = sniper 1/2/2, auto 2/6/8, battle 1/3/4, shotgun 15.12 (close, all pellets) 1/1/2");

    const Vec3 viewer{0.0f, 14.0f, 1.6f};
    const Vec3 fwd{0.0f, 1.0f, 0.0f};
    StrafeDummy d{};
    d.cfg.pattern = DummyPattern::Static;
    d.reset();
    for (int i = 0; i < 10; ++i) d.step(1.0f / 120.0f, viewer);
    const DummyShotResult s1 = d.apply_hit(d.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f), sn.damage, 2);
    const DummyShotResult s2 = d.apply_hit(d.raycast({0.0f, 14.0f, 1.30f}, fwd, 100.0f), sn.damage, 2);
    CHECK(!s1.killed && std::fabs(s1.damage - 75.0f) < 1e-3f && s2.killed && d.stats.weapon_hits[2] == 2 &&
          d.stats.weapon_kills[2] == 1 && d.stats.weapon_hits[0] == 0,
          "Dummy takes per-weapon damage (sniper body x2 = kill) and records hits/kills per weapon");

    // 2. Respawn delay option
    StrafeDummy r{};
    r.cfg.pattern = DummyPattern::Static;
    r.cfg.respawn_s = 3.0f;
    r.reset();
    r.step(1.0f / 120.0f, viewer);
    r.apply_hit(r.raycast({0.0f, 14.0f, 1.655f}, fwd, 100.0f), 60.0f);
    for (int i = 0; i < 348; ++i) r.step(1.0f / 120.0f, viewer); // 2.9 s
    const bool dead_at_29 = !r.alive();
    for (int i = 0; i < 24; ++i) r.step(1.0f / 120.0f, viewer); // 3.1 s
    CHECK(dead_at_29 && r.alive(), "Respawn Delay setting controls how long a killed dummy stays down (3 s)");
    CHECK(std::fabs(StrafeDummyConfig{}.respawn_s - 1.2f) < 1e-4f && std::fabs(SandboxSettings{}.range_dummy_respawn_s - 1.2f) < 1e-4f,
          "Respawn delay defaults to the original 1.2 s");

    // 3. Dummies across all rows, in lanes with no static targets (rows are fully clear)
    const GymMap gym = GymMap::build();
    DummySquad sq{};
    sq.rebuild();
    bool rows_ok = sq.dummies.size() == 3;
    for (int row = 0; row < kDummyRows && rows_ok; ++row) {
        rows_ok = sq.dummies[static_cast<size_t>(row)].cfg.distance_m == kDummyDistancePresets[row];
    }
    CHECK(rows_ok && sq.row_mask == 7 && sq.per_row == 1, "Default squad: one strafe dummy in each of the 10 / 25 / 50 m rows");
    bool clear_ok = true;
    for (int row = 0; row < kDummyRows; ++row) {
        const float ry = 14.0f + static_cast<float>(kDummyDistancePresets[row]);
        for (int i = 0; i < kDummyMaxPerRow; ++i) {
            const DummyLaneSlot sl = dummy_lane_slot(row, i);
            const float lo = sl.x - sl.half_width - 0.3f, hi = sl.x + sl.half_width + 0.3f;
            if (lo < -13.6f || hi > 13.6f) clear_ok = false; // inside the side walls
            for (const auto& t : gym.targets) {
                if (t.moving) continue;
                if (std::fabs(t.base_pos.y - ry) <= 1.0f) {
                    if (hi > t.base_pos.x - t.half_extents.x && lo < t.base_pos.x + t.half_extents.x) clear_ok = false;
                } else if (t.base_pos.y < ry - 1.0f && row > 0 && std::fabs(t.base_pos.y - 24.0f) < 0.5f) {
                    // 10 m boxes cast a sight-line shadow from the firing spot (0, 14) onto farther rows
                    const float k = (ry - 14.0f) / (t.base_pos.y - 14.0f);
                    const float c = t.base_pos.x * k, hh = t.half_extents.x * k;
                    if (hi > c - hh && lo < c + hh) clear_ok = false;
                }
            }
            for (int j = i + 1; j < kDummyMaxPerRow; ++j) {
                const DummyLaneSlot o = dummy_lane_slot(row, j);
                if (std::fabs(o.x - sl.x) < sl.half_width + o.half_width + 0.6f) clear_ok = false;
            }
        }
    }
    CHECK(clear_ok, "Every dummy lane slot (3 per row) stays inside the walls and clear of the other slots");
    bool rows_empty = true;
    for (int row = 0; row < kDummyRows; ++row) {
        const float ry = 14.0f + static_cast<float>(kDummyDistancePresets[row]);
        for (const auto& t : gym.targets) {
            // Any target must keep >= 1 m (Y) away from a row, including its full motion range
            const float y_reach = std::fabs(t.move_axis.y) * t.move_amplitude + t.half_extents.y;
            if (std::fabs(t.base_pos.y - ry) < y_reach + 1.0f) rows_empty = false;
        }
        bool wide = true;
        for (int i = 0; i < kDummyMaxPerRow; ++i) wide = wide && dummy_lane_slot(row, i).half_width >= 3.5f;
        rows_empty = rows_empty && wide;
    }
    CHECK(rows_empty, "No range target sits in (or moves through) a dummy row; every lane is >= 7 m wide");
    DummySquad fast{};
    fast.cfg.max_speed_mps = 9.0f;
    fast.per_row = 3;
    fast.rebuild();
    bool in_lane = fast.dummies.size() == 9;
    for (int i = 0; i < 120 * 12; ++i) {
        fast.step(1.0f / 120.0f, viewer);
        for (const auto& dd : fast.dummies) {
            if (std::fabs(dd.feet_pos().x - dd.cfg.lane_x) > dd.cfg.lane_half_width + 1e-3f) in_lane = false;
        }
    }
    CHECK(in_lane, "9 dummies strafing at 9 m/s brake in time and never leave their lane slots");
    int hit_idx = -1;
    const DummyHit sh = fast.raycast(viewer, normalize(fast.dummies[4].zone_aim_point(DummyZone::UpperBody) - viewer), 200.0f, &hit_idx);
    CHECK(sh.hit && hit_idx >= 0, "Squad raycast resolves the nearest dummy along the shot");

    // 4. Host ADS with free-aim forced off
    fa_cfg_t fcfg{};
    fa_preset_defaults(FA_PRESET_WEIGHTY, &fcfg);
    fa_state_t fst{};
    fa_reset_state(&fst);
    fa_output_t fout{};
    HostAds ads{};
    for (int i = 0; i < 60; ++i) {
        fa_input_t fin{};
        fin.dt_sec = 1.0f / 120.0f;
        fin.aiming = 1;
        fin.gameplay_active = 1;
        fin.mouse_deg[0] = 0.1f;
        fa_step(&fcfg, &fst, &fin, 1 /* force_original_aim */, &fout);
        ads.step(true, 1.0f / 120.0f, sn.ads_time);
    }
    CHECK(fout.ads_amount == 0.0f && ads.amount() > 0.999f,
          "Free-aim forced off reports ads_amount 0 (mod contract) while the host ADS blend still reaches 1");
    const float sn_fovy = ads_world_fovy(75.0f, sn.ads_zoom, ads.amount());
    const float br_fovy = ads_world_fovy(75.0f, br.ads_zoom, 1.0f);
    CHECK(std::fabs(zs_effective_magnification(sn_fovy, 75.0f) - sn.ads_zoom) < 1e-3f &&
          std::fabs(zs_effective_magnification(br_fovy, 75.0f) - 2.0f) < 1e-3f &&
          std::fabs(ads_world_fovy(75.0f, sn.ads_zoom, 0.0f) - 75.0f) < 1e-4f,
          "Host ADS drives true optical magnification (tan-space) independently of free-aim (2x FAL, 5x Sniper)");
    const float k_sn_off = natural_zoom_look_scale(sn_fovy, 75.0f, false, fcfg.ads_sens, 0.0f);
    const float k_sn_on  = natural_zoom_look_scale(sn_fovy, 75.0f, true, fcfg.ads_sens, 1.0f);
    const float k_hip    = natural_zoom_look_scale(75.0f, 75.0f, false, fcfg.ads_sens, 0.0f);
    // When free-aim is active, fa_step multiplies by fcfg.ads_sens, so k_sn_on * fcfg.ads_sens == 1/5
    CHECK(std::fabs(k_sn_off - 0.20f) < 1e-4f &&
          std::fabs(k_sn_on * fcfg.ads_sens - 0.20f) < 1e-4f &&
          std::fabs(k_hip - 1.0f) < 1e-4f,
          "Natural focal-length zoom sensitivity yields exact 1/M (0.20 at 5x) with free-aim off or on");
    // Mid-transition zoom sensitivity tracks live world FOV smoothly
    HostAds half{};
    half.step(true, 0.09f, 0.18f);
    const float mid = half.amount();
    const float mid_fovy = ads_world_fovy(75.0f, 5.0f, mid);
    const float mid_k = zs_focal_scale(mid_fovy, 75.0f);
    CHECK(mid > 0.4f && mid < 0.6f && mid_k > 0.20f && mid_k < 1.0f &&
          std::fabs(mid_k - (1.0f + (0.20f - 1.0f) * mid)) < 1e-4f,
          "Mid-transition focal-length scale tracks live tangent-blended FOV smoothly");
    half.step(false, 0.5f, 0.18f);
    CHECK(half.amount() == 0.0f, "Host ADS releases back to hip cleanly");
    // Flick Stick exclusion: 90 deg right flick remains 90 deg even while fully scoped at 5x
    {
        wa_flick_cfg_t flc{};
        wa_flick_cfg_defaults(&flc);
        flc.enabled = 1;
        flc.flick_time = 0.0f; // instant snap for deterministic sum
        wa_flick_state_t fls{};
        wa_flick_state_init(&fls);
        const float flick_deg = wa_process_flick(&flc, &fls, 1.0f, 0.0f, 1.0f / 60.0f, 0);
        CHECK(std::fabs(flick_deg - 90.0f) < 0.5f && std::fabs(zs_focal_scale(sn_fovy, 75.0f) - 0.20f) < 1e-4f,
              "Flick Stick produces 1:1 absolute 90-deg turn independent of zoom sensitivity scaling");
    }

    // 5. Hip-fire spread cone
    RangeRng rng{7u};
    bool cone_ok = apply_spread(fwd, 0.0f, rng).y == 1.0f;
    float max_ang = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const Vec3 dir = apply_spread(fwd, 3.0f, rng);
        const float ang = std::acos(std::clamp(dot(dir, fwd), -1.0f, 1.0f)) * kRadToDeg;
        max_ang = std::max(max_ang, ang);
        if (ang > 1.5f + 1e-3f || std::fabs(length(dir) - 1.0f) > 1e-4f) cone_ok = false;
    }
    CHECK(cone_ok && max_ang > 1.0f, "Spread cone stays within its full angle and is actually random");

    // 6. Mouse sensitivity conversions
    CHECK(std::fabs(mouse_game_sens(0.044f, kCs2YawDegPerCount) - 2.0f) < 1e-4f &&
          std::fabs(mouse_game_sens(0.07f * 0.4f, kValorantYawDegPerCount) - 0.4f) < 1e-4f &&
          std::fabs(mouse_deg_from_game_sens(1.5f, kCs2YawDegPerCount) - 0.033f) < 1e-5f,
          "Mouse sens converts to CS2 (0.022 deg/count) and Valorant (0.07 deg/count) and back");
    CHECK(std::fabs(mouse_cm_per_360(0.044f, 800.0f) - 25.977f) < 0.01f &&
          std::fabs(mouse_cm_per_360(0.022f, 1600.0f) - mouse_cm_per_360(0.044f, 800.0f)) < 1e-3f,
          "cm/360 = 360 / sens / DPI * 2.54 (CS2 2.0 @ 800 DPI = 26.0 cm)");

    // 7. Settings: new keys round-trip, legacy keys (incl. removed mouse_ads_mult / *_ads_sens) keep loading without error
    SandboxSettings ws{};
    ws.mouse_sens_deg_per_px = 0.0123f; // below the old 0.02 floor
    ws.mouse_dpi = 1600.0f;
    ws.mouse_invert_y = true;
    ws.weapon_selected = 3; // Shotgun
    ws.weapon_damage[1] = 38.0f;
    ws.weapon_rpm[1] = 680.0f;
    ws.weapon_ads_zoom[2] = 6.0f;
    ws.weapon_damage[3] = 14.0f;
    ws.fire_rpm = 777.0f;
    ws.auto_fire = false;
    ws.weapon_rpm[0] = 777.0f;
    ws.weapon_auto[0] = false;
    SandboxSettings wb{};
    const bool wparsed = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(ws), wb);
    CHECK(wparsed && std::fabs(wb.mouse_sens_deg_per_px - 0.0123f) < 1e-5f && std::fabs(wb.mouse_dpi - 1600.0f) < 1e-3f &&
          wb.mouse_invert_y && wb.weapon_selected == 3 &&
          std::fabs(wb.weapon_damage[1] - 38.0f) < 1e-3f && std::fabs(wb.weapon_rpm[1] - 680.0f) < 1e-3f &&
          std::fabs(wb.weapon_ads_zoom[2] - 6.0f) < 1e-3f && std::fabs(wb.weapon_damage[3] - 14.0f) < 1e-3f &&
          std::fabs(wb.weapon_rpm[0] - 777.0f) < 1e-3f && !wb.weapon_auto[0],
          "Mouse (sens/DPI/invert Y) and 4-weapon settings round-trip through the INI");
    SandboxSettings legacy{};
    const bool lparsed = deserialize_sandbox_settings_ini(
        "auto_fire=0\nfire_rpm=450\nmouse_sens_deg_per_px=0.25\nmouse_ads_mult=0.65\nsniper_ads_sens=0.22\nbattle_ads_sens=0.80\n",
        legacy);
    CHECK(lparsed && !legacy.weapon_auto[0] && std::fabs(legacy.weapon_rpm[0] - 450.0f) < 1e-3f &&
          std::fabs(legacy.mouse_sens_deg_per_px - 0.25f) < 1e-5f && std::fabs(legacy.mouse_dpi - 800.0f) < 1e-3f &&
          std::fabs(legacy.weapon_damage[0] - 18.0f) < 1e-3f && std::fabs(legacy.weapon_ads_zoom[1] - 2.0f) < 1e-3f,
          "Old ini files (incl. removed mouse_ads_mult & *_ads_sens keys) load cleanly without error");

    // 8. Drill CSV gets a fresh header when the settings snapshot columns change (weapon column added)
    const std::string csv = (std::filesystem::temp_directory_path() / "portable_mods_aim_drills_hdr_test.csv").string();
    std::error_code ec;
    std::filesystem::remove(csv, ec);
    DrillSummary sum{};
    sum.valid = true;
    append_drill_csv(csv, sum, "t1", {{"input_device", "kbm"}});
    append_drill_csv(csv, sum, "t2", {{"input_device", "kbm"}});
    append_drill_csv(csv, sum, "t3", {{"input_device", "kbm"}, {"weapon", "sniper"}});
    int headers = 0;
    {
        std::ifstream in(csv);
        std::string line;
        while (std::getline(in, line)) headers += (line.rfind("timestamp,", 0) == 0) ? 1 : 0;
    }
    CHECK(headers == 2, "Drill CSV writes a new header only when the column set changes");
    std::filesystem::remove(csv, ec);
}

static void test_advanced_trainer(const sb::GymMap& gym, sb::PhysicsWorld& physics) {
    using namespace sb;
    const TeleportPoint tp = GymMap::get_teleport(TeleportId::AdvancedTrainer);
    const RaycastHit floor_hit = physics.raycast_world({tp.position.x, tp.position.y, 3.0f}, {0.0f, 0.0f, -1.0f}, 10.0f);
    CHECK(floor_hit.hit && floor_hit.normal.z > 0.99f && tp.position.y < -18.0f && std::fabs(tp.yaw_rad - kPi) < 0.01f,
          "AdvancedTrainer teleport sits on South Studio Wing floor facing -Y");
    // Verify classic Aiming Range targets at +Y remain intact
    CHECK(gym.targets.size() >= 3 && gym.targets[0].base_pos.y > 20.0f,
          "Classic Aiming Range (+Y) remains untouched alongside South Studio Wing");

    const Vec3 anchor_eye{tp.position.x, tp.position.y, tp.position.z + PhysicsWorld::kStandEyeHeight};
    aa_settings_snapshot_t snap{};
    std::snprintf(snap.tag, sizeof(snap.tag), "UnitTest 32cm FOV75");
    std::snprintf(snap.weapon, sizeof(snap.weapon), "auto");
    std::snprintf(snap.input_device, sizeof(snap.input_device), "kbm");
    snap.sens_cm_per_360 = 32.0f;
    snap.fov_deg = 75.0f;

    // 1. All 8 scenarios instantiate, render finite boxes, and transition Countdown -> Running -> Finished cleanly
    bool all_scenarios_ok = true;
    bool hp_bar_seen = false;
    bool move_markers_seen = false;
    for (int s = 0; s < kAdvScenarioCount; ++s) {
        AdvancedTrainer tr{};
        AdvTrainerConfig cfg{};
        cfg.scenario = static_cast<AdvScenarioId>(s);
        cfg.difficulty = AdvDifficulty::Standard;
        cfg.duration_s = 3.0f;
        cfg.countdown_s = 0.25f;
        cfg.seed = 1001u + static_cast<uint32_t>(s);

        double t_sim = 0.0;
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        tr.start(cfg, anchor_eye, tp.yaw_rad, snap, t_sim);
        if (tr.phase() != AdvPhase::Countdown) all_scenarios_ok = false;

        bool saw_running = false;
        for (int f = 0; f < 220; ++f) {
            t_sim += dt;
            const Vec3 aim = tr.dir_from_angles(std::sin(static_cast<float>(t_sim) * 2.0f) * 6.0f, 4.0f);
            tr.step(dt, t_sim, anchor_eye, aim, ret, 75.0f, AA_DEV_KBM, 0.5f, 0.0f, 0.0f, true);
            if (tr.phase() == AdvPhase::Running && !saw_running) {
                saw_running = true;
                std::vector<RenderBox> boxes;
                tr.append_render_boxes(boxes);
                if (tr.targets().empty() || boxes.empty()) all_scenarios_ok = false;
                if (cfg.scenario == AdvScenarioId::SpeedSwitching && boxes.size() >= tr.targets().size() * 3) hp_bar_seen = true;
                if (cfg.scenario == AdvScenarioId::MovementAiming && boxes.size() >= tr.targets().size() * 3 + 2) move_markers_seen = true;
                for (const auto& b : boxes) {
                    if (!std::isfinite(b.center.x) || !std::isfinite(b.center.y) || !std::isfinite(b.center.z) ||
                        !std::isfinite(b.half.x) || !std::isfinite(b.half.z)) {
                        all_scenarios_ok = false;
                    }
                }
            }
            if (tr.phase() == AdvPhase::Finished) break;
        }
        if (!saw_running || tr.phase() != AdvPhase::Finished || !tr.last_summary().valid) {
            all_scenarios_ok = false;
        }
    }
    CHECK(all_scenarios_ok && hp_bar_seen && move_markers_seen,
          "All AdvancedTrainer scenarios run Countdown->Running->Finished with valid targets, HP bars & movement markers");

    // 1b. Brush Stroke: default & first in UI display order, smooth path, perfect tracker holds a long streak, round hitbox rejects corners
    {
        bool seen_sc[kAdvScenarioCount] = {};
        for (const AdvScenarioId id : kAdvScenarioDisplayOrder) {
            const int idx = static_cast<int>(id);
            if (idx >= 0 && idx < kAdvScenarioCount) seen_sc[idx] = true;
        }
        bool all_unique = true;
        for (int i = 0; i < kAdvScenarioCount; ++i) all_unique = all_unique && seen_sc[i];
        CHECK(AdvTrainerConfig{}.scenario == AdvScenarioId::BrushStroke &&
              kAdvScenarioDisplayOrder[0] == AdvScenarioId::BrushStroke &&
              static_cast<int>(AdvScenarioId::StaticClicking) == 0 && all_unique,
              "Brush Stroke is the default and first UI Aim Trainer scenario while preserving stable enum IDs");

        AdvancedTrainer tr{};
        AdvTrainerConfig cfg{};
        cfg.scenario = AdvScenarioId::BrushStroke;
        cfg.duration_s = 6.0f;
        cfg.countdown_s = 0.0f;
        cfg.seed = 77u;
        double t_sim = 0.0;
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        tr.start(cfg, anchor_eye, tp.yaw_rad, snap, t_sim);
        bool smooth = !tr.targets().empty();
        bool corner_missed = false, center_hit = false;
        float prev[2] = {tr.targets().empty() ? 0.0f : tr.targets()[0].yaw_deg,
                         tr.targets().empty() ? 0.0f : tr.targets()[0].pitch_deg};
        for (int f = 0; f < 600 && tr.phase() == AdvPhase::Running; ++f) {
            t_sim += dt;
            const AdvTarget tg = tr.targets()[0];
            const Vec3 aim = tr.dir_from_angles(tg.yaw_deg, tg.pitch_deg);
            if (f == 30) {
                Vec3 c{}, h{};
                float yaw = 0.0f;
                tr.target_world_box(tg, c, h, yaw);
                const Vec3 corner = c + Vec3{std::cos(yaw), std::sin(yaw), 0.0f} * (h.x * 0.95f) + Vec3{0.0f, 0.0f, h.z * 0.95f};
                corner_missed = tr.raycast(anchor_eye, normalize(corner - anchor_eye), 1e6f) < 0.0f;
                center_hit = tr.raycast(anchor_eye, aim, 1e6f) > 0.0f;
            }
            tr.step(dt, t_sim, anchor_eye, aim, ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true);
            if (tr.phase() != AdvPhase::Running) break;
            const AdvTarget& now = tr.targets()[0];
            const float step_deg = std::hypot(now.yaw_deg - prev[0], now.pitch_deg - prev[1]);
            if (step_deg > cfg.brush_speed_deg_s * dt * 1.01f) smooth = false;
            if (f > 0 && step_deg < cfg.brush_speed_deg_s * cfg.brush_min_speed_pct * 0.01f * dt * 0.98f) smooth = false; // never stalls
            prev[0] = now.yaw_deg;
            prev[1] = now.pitch_deg;
        }
        CHECK(smooth && corner_missed && center_hit && tr.brush_best_streak_s() > 4.0f &&
              tr.phase() == AdvPhase::Finished && tr.last_summary().valid &&
              std::strcmp(tr.last_summary().settings.scenario_name, "Brush Stroke") == 0 &&
              adv_scenario_for_summary(tr.last_summary()) == AdvScenarioId::BrushStroke,
              "Brush Stroke: per-frame motion between speed floor and cap, round hitbox, perfect-track streak > 4 s, summary maps back to scenario");
    }

    // 2. Hit/kill scoring (StaticClicking 1-shot kill & SpeedSwitching multi-shot HP kill & PreciseTracking on-target)
    {
        AdvancedTrainer tr{};
        AdvTrainerConfig cfg{};
        cfg.scenario = AdvScenarioId::StaticClicking;
        cfg.duration_s = 3.0f;
        cfg.countdown_s = 0.0f;
        cfg.seed = 4242u;
        double t_sim = 0.0;
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        tr.start(cfg, anchor_eye, tp.yaw_rad, snap, t_sim);
        int kills = 0;
        for (int f = 0; f < 190 && tr.phase() == AdvPhase::Running; ++f) {
            t_sim += dt;
            const auto& tgt = tr.targets()[0];
            const Vec3 aim = tr.dir_from_angles(tgt.yaw_deg, tgt.pitch_deg);
            tr.step(dt, t_sim, anchor_eye, aim, ret, 75.0f, AA_DEV_KBM, 1.0f, 0.0f, 0.0f, true);
            if ((f % 12) == 6 && tr.phase() == AdvPhase::Running) {
                std::vector<Vec3> dirs{aim};
                std::vector<float> maxd{180.0f};
                const AdvShotFeedback fb = tr.on_shot_pellets(t_sim, anchor_eye, dirs, maxd, 0, 18.0f, 0.0f);
                if (fb.killed) kills++;
            }
        }
        CHECK(tr.phase() == AdvPhase::Finished && kills >= 10 && tr.last_summary().score > 0 &&
              tr.last_summary().metrics.accuracy_pct > 95.0f,
              "StaticClicking registers hits, 1-shot kills, accuracy, and positive final score");
    }
    {
        // SpeedSwitching: 35 HP -> first 18 dmg hit wounds, second 18 dmg hit kills
        AdvancedTrainer tr{};
        AdvTrainerConfig cfg{};
        cfg.scenario = AdvScenarioId::SpeedSwitching;
        cfg.duration_s = 3.0f;
        cfg.countdown_s = 0.0f;
        cfg.seed = 777u;
        tr.start(cfg, anchor_eye, tp.yaw_rad, snap, 0.0);
        const auto& tgt = tr.targets()[0];
        const Vec3 aim = tr.dir_from_angles(tgt.yaw_deg, tgt.pitch_deg);
        std::vector<Vec3> dirs{aim};
        std::vector<float> maxd{180.0f};
        const AdvShotFeedback f1 = tr.on_shot_pellets(0.1, anchor_eye, dirs, maxd, 0, 18.0f, 0.0f);
        const AdvShotFeedback f2 = tr.on_shot_pellets(0.2, anchor_eye, dirs, maxd, 0, 18.0f, 0.0f);
        CHECK(f1.hit && !f1.killed && f2.hit && f2.killed,
              "SpeedSwitching applies multi-shot damage and eliminates target once HP reaches 0");
    }

    // 3. Adaptive difficulty (~75% target): 100% tracking raises diff_level, 0% tracking lowers diff_level
    {
        AdvancedTrainer hi{}, lo{};
        AdvTrainerConfig cfg{};
        cfg.scenario = AdvScenarioId::PreciseTracking;
        cfg.difficulty = AdvDifficulty::Standard;
        cfg.adaptive_difficulty = true;
        cfg.duration_s = 10.0f;
        cfg.countdown_s = 0.0f;
        cfg.seed = 55u;
        hi.start(cfg, anchor_eye, tp.yaw_rad, snap, 0.0);
        lo.start(cfg, anchor_eye, tp.yaw_rad, snap, 0.0);
        const float start_diff = hi.adaptive_diff_level();
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        double t_sim = 0.0;
        for (int f = 0; f < 300; ++f) { // 5.0 s > 4.0 s adapt window
            t_sim += dt;
            const auto& th = hi.targets()[0];
            hi.step(dt, t_sim, anchor_eye, hi.dir_from_angles(th.yaw_deg, th.pitch_deg), ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true);
            lo.step(dt, t_sim, anchor_eye, lo.dir_from_angles(-35.0f, -15.0f), ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true);
        }
        CHECK(hi.adaptive_diff_level() > start_diff + 0.02f && lo.adaptive_diff_level() < start_diff - 0.02f,
              "Adaptive difficulty increases on >75% tracking accuracy and decreases on <75% tracking accuracy");
    }

    // 4. Fixed seed determinism
    {
        AdvancedTrainer a{}, b{};
        AdvTrainerConfig cfg{};
        cfg.scenario = AdvScenarioId::DynamicClicking;
        cfg.duration_s = 5.0f;
        cfg.countdown_s = 0.0f;
        cfg.seed = 9009u;
        a.start(cfg, anchor_eye, tp.yaw_rad, snap, 0.0);
        b.start(cfg, anchor_eye, tp.yaw_rad, snap, 0.0);
        const float ret[2] = {0.0f, 0.0f};
        bool det_ok = (a.targets().size() == b.targets().size());
        for (int f = 0; f < 60 && det_ok; ++f) {
            const double ts = static_cast<double>(f + 1) / 60.0;
            const Vec3 aim = a.dir_from_angles(0.0f, 4.0f);
            a.step(1.0f / 60.0f, ts, anchor_eye, aim, ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true);
            b.step(1.0f / 60.0f, ts, anchor_eye, aim, ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true);
            for (size_t i = 0; i < a.targets().size(); ++i) {
                if (std::fabs(a.targets()[i].yaw_deg - b.targets()[i].yaw_deg) > 1e-5f ||
                    std::fabs(a.targets()[i].pitch_deg - b.targets()[i].pitch_deg) > 1e-5f) {
                    det_ok = false;
                }
            }
        }
        CHECK(det_ok, "Fixed seed determinism yields bit-identical target trajectories across runs");
    }

    // 5. seed_demo_history, analytics radar/A-B/coaching, auto-routine progression, and JSON+CSV persistence round-trip
    {
        AdvancedTrainer tr{};
        tr.seed_demo_history();
        CHECK(tr.session().count >= 10 && tr.last_summary().valid && tr.last_worst_replay().valid &&
              tr.last_worst_replay().count >= 30 && tr.last_tip_count() >= 2 &&
              tr.personal_best(AdvScenarioId::StaticClicking) >= 2000,
              "seed_demo_history populates session history, replay path, PBs, and >=2 coaching tips");

        aa_session_summary_t ss{};
        aa_session_summarize(&tr.session(), &ss);
        bool radar_populated = true;
        for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
            if (ss.skill_profile[i] <= 0.0f || ss.skill_profile[i] > 100.0f) radar_populated = false;
        }
        char tags[16][48] = {};
        const int ntags = aa_list_snapshot_tags(&tr.session(), tags, 16);
        aa_ab_compare_t ab{};
        aa_compare_snapshots(&tr.session(), "KBM 28cm FOV75", "KBM 38cm FOV75", &ab);
        CHECK(radar_populated && ntags >= 2 && ab.valid && ab.rating_b > ab.rating_a,
              "Session analytics produces 6-axis radar profile and Settings A/B comparison deltas");

        // Auto-routine progression through weakest skills
        tr.start_auto_routine(anchor_eye, tp.yaw_rad, snap, 0.0);
        const int rcnt = tr.routine_count();
        int steps = 1;
        while (tr.has_next_routine_step()) {
            if (tr.advance_auto_routine(anchor_eye, tp.yaw_rad, snap, static_cast<double>(steps))) steps++;
        }
        const bool extra_adv = tr.advance_auto_routine(anchor_eye, tp.yaw_rad, snap, 99.0);
        CHECK(rcnt >= 2 && steps == rcnt && !extra_adv && !tr.routine_active(),
              "Auto-routine queues weakest skills and advances cleanly through completion");

        // JSON + CSV persistence round-trip
        const std::string jpath = (std::filesystem::temp_directory_path() / "portable_mods_adv_trainer_test.json").string();
        const std::string cpath = (std::filesystem::temp_directory_path() / "portable_mods_adv_trainer_test.csv").string();
        std::error_code ec;
        std::filesystem::remove(jpath, ec);
        std::filesystem::remove(cpath, ec);

        const bool saved_j = tr.save_history_json(jpath);
        AdvancedTrainer loaded{};
        const bool loaded_j = loaded.load_history_json(jpath);
        const bool csv1 = tr.append_run_csv(cpath, tr.last_summary());
        const bool csv2 = tr.append_run_csv(cpath, tr.last_summary());
        int csv_lines = 0;
        {
            std::ifstream in(cpath);
            std::string line;
            while (std::getline(in, line)) if (!line.empty()) csv_lines++;
        }
        CHECK(saved_j && loaded_j && loaded.session().count == tr.session().count &&
              loaded.personal_best(AdvScenarioId::StaticClicking) == tr.personal_best(AdvScenarioId::StaticClicking) &&
              csv1 && csv2 && csv_lines == 3,
              "AdvancedTrainer JSON session history round-trips and CSV appends header once + run rows");

        std::filesystem::remove(jpath, ec);
        std::filesystem::remove(cpath, ec);
    }
}

static void test_duel_arena(const sb::GymMap& gym, sb::PhysicsWorld& physics) {
    using namespace sb;
    const DuelArenaLayout& lay = gym.duel_arena;

    // 1. Symmetric arena geometry, cover pillars, ramps, and elevated decks in Jolt
    {
        const TeleportPoint tp = GymMap::get_teleport(TeleportId::DuelArena);
        const float dp = std::fabs(lay.player_spawn.y - lay.center.y);
        const float db = std::fabs(lay.bot_spawn.y - lay.center.y);
        const RaycastHit g_p = physics.raycast_world({lay.player_spawn.x, lay.player_spawn.y, 1.0f}, {0, 0, -1}, 3.0f);
        const RaycastHit g_b = physics.raycast_world({lay.bot_spawn.x, lay.bot_spawn.y, 1.0f}, {0, 0, -1}, 3.0f);
        // Center-lane standing eye LOS is clear over waist-high 1.05 m center barrier
        const Vec3 p_eye{lay.player_spawn.x, lay.player_spawn.y, 1.62f};
        const Vec3 b_eye{lay.bot_spawn.x, lay.bot_spawn.y, 1.62f};
        const Vec3 dir_pb = normalize(b_eye - p_eye);
        const RaycastHit los_mid = physics.raycast_world(p_eye, dir_pb, length(b_eye - p_eye) - 0.1f);
        // Crouch height (0.94 m) across center IS blocked by 1.05 m center barrier
        const Vec3 p_crouch{0.0f, -77.0f, 0.90f};
        const Vec3 b_crouch{0.0f, -87.0f, 0.90f};
        const RaycastHit los_crouch = physics.raycast_world(p_crouch, normalize(b_crouch - p_crouch), 10.0f);
        // Tall mid pillars at X = +-6.5, Y = -82 block standing LOS symmetrically
        const RaycastHit pil_w = physics.raycast_world({-6.5f, -76.0f, 1.62f}, {0, -1, 0}, 12.0f);
        const RaycastHit pil_e = physics.raycast_world({ 6.5f, -76.0f, 1.62f}, {0, -1, 0}, 12.0f);
        // Twin elevated side platforms at X = +-15.5, Y = -82 (top Z = 2.0 m) + mid-ramp elevation (~1.0 m)
        const RaycastHit deck_w = physics.raycast_world({-15.5f, -82.0f, 4.0f}, {0, 0, -1}, 5.0f);
        const RaycastHit deck_e = physics.raycast_world({ 15.5f, -82.0f, 4.0f}, {0, 0, -1}, 5.0f);
        const RaycastHit ramp_n = physics.raycast_world({-15.5f, -74.0f, 4.0f}, {0, 0, -1}, 5.0f);
        const RaycastHit ramp_s = physics.raycast_world({ 15.5f, -90.0f, 4.0f}, {0, 0, -1}, 5.0f);

        CHECK(length(tp.position - lay.player_spawn) < 1e-3f && std::fabs(dp - db) < 1e-3f &&
              g_p.hit && g_b.hit && !los_mid.hit && los_crouch.hit &&
              pil_w.hit && pil_e.hit && std::fabs(pil_w.distance - pil_e.distance) < 0.05f &&
              deck_w.hit && deck_e.hit && std::fabs(deck_w.point.z - 2.0f) < 0.05f &&
              std::fabs(deck_e.point.z - 2.0f) < 0.05f &&
              ramp_n.hit && ramp_s.hit && ramp_n.point.z > 0.7f && ramp_n.point.z < 1.3f &&
              std::fabs(ramp_n.point.z - ramp_s.point.z) < 0.08f,
              "Duel Arena has symmetric spawns, open center lane, crouch barrier, twin cover pillars, and 2m elevated ramp decks");
    }

    aa_settings_snapshot_t snap{};
    std::snprintf(snap.tag, sizeof(snap.tag), "DuelTest 32cm");
    std::snprintf(snap.weapon, sizeof(snap.weapon), "auto");
    snap.sens_cm_per_360 = 32.0f;
    snap.fov_deg = 75.0f;

    // 2. Strict LOS blocked by cover (zero wallhacks: no shots or damage behind solid cover)
    {
        DuelArena arena{};
        DuelConfig cfg{};
        cfg.apply_difficulty_preset(DuelDifficulty::Pro);
        cfg.round_countdown_s = 0.0f;
        cfg.seed = 101u;
        arena.start_match(cfg, lay, snap, 0.0);
        // Place player and bot directly on opposite sides of the West tall cover pillar (-6.5, -82)
        const Vec3 p_feet{-6.5f, -75.0f, 0.0f};
        const Vec3 p_eye{-6.5f, -75.0f, 1.62f};
        const Vec3 p_aim{0.0f, -1.0f, 0.0f};
        const float ret[2] = {0.0f, 0.0f};
        const float dt = 1.0f / 60.0f;
        int shots_while_blocked = 0;
        float dmg_while_blocked = 0.0f;
        bool ever_saw_through_cover = false;
        for (int f = 0; f < 45; ++f) {
            arena.debug_set_bot_state({-6.5f, -89.0f, 0.0f}, kPi);
            DuelStepEvents ev{};
            arena.step(dt, static_cast<double>(f + 1) * dt, &physics, p_feet, p_eye, p_aim,
                       kPi, false, ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true, ev);
            if (arena.bot_has_los()) ever_saw_through_cover = true;
            shots_while_blocked += static_cast<int>(ev.bot_shots.size());
            for (const auto& d : ev.player_damage) dmg_while_blocked += d.damage;
        }
        CHECK(!ever_saw_through_cover && shots_while_blocked == 0 && dmg_while_blocked == 0.0f &&
              std::fabs(arena.player_hp() - cfg.player_max_hp) < 1e-4f,
              "Duel bot strictly respects Jolt static cover LOS (zero wallhacks / zero shots through cover)");
    }

    // 3. Reaction delay + humanlike aim imperfection + difficulty preset monotonicity (Pro > Easy)
    {
        const DuelBotParams pe = duel_bot_preset(DuelDifficulty::Easy);
        const DuelBotParams pm = duel_bot_preset(DuelDifficulty::Medium);
        const DuelBotParams ph = duel_bot_preset(DuelDifficulty::Hard);
        const DuelBotParams pp = duel_bot_preset(DuelDifficulty::Pro);
        const bool presets_mono = (pe.reaction_ms > pm.reaction_ms && pm.reaction_ms > ph.reaction_ms && ph.reaction_ms > pp.reaction_ms) &&
                                  (pe.aim_error_deg > pm.aim_error_deg && pm.aim_error_deg > ph.aim_error_deg && ph.aim_error_deg > pp.aim_error_deg) &&
                                  (pe.tracking_skill < pm.tracking_skill && pm.tracking_skill < ph.tracking_skill && ph.tracking_skill < pp.tracking_skill) &&
                                  (pe.headshot_bias < pm.headshot_bias && pm.headshot_bias < ph.headshot_bias && ph.headshot_bias < pp.headshot_bias);

        // Easy bot must NOT fire during its initial reaction window (< 0.25 s vs 380 ms reaction)
        DuelArena react_test{};
        DuelConfig rcfg{};
        rcfg.apply_difficulty_preset(DuelDifficulty::Easy);
        rcfg.round_countdown_s = 0.0f;
        rcfg.seed = 202u;
        react_test.start_match(rcfg, lay, snap, 0.0);
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        int early_shots = 0;
        for (int f = 0; f < 14; ++f) { // 0.233 s
            DuelStepEvents ev{};
            react_test.step(dt, static_cast<double>(f + 1) * dt, &physics, lay.player_spawn,
                            lay.player_spawn + Vec3{0, 0, 1.62f}, {0, -1, 0}, kPi, false,
                            ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true, ev);
            early_shots += static_cast<int>(ev.bot_shots.size());
        }

        // Compare Easy vs Pro damage output against a strafing player over 6 s (high HP so round stays active)
        auto run_bot_trial = [&](DuelDifficulty diff, float& out_dmg, int& out_shots, int& out_hits, int& out_hs) {
            DuelArena a{};
            DuelConfig c{};
            c.apply_difficulty_preset(diff);
            c.bot_weapon = WeaponId::AutoRifle;
            c.player_max_hp = 300.0f;
            c.first_to_rounds = 10;
            c.round_countdown_s = 0.0f;
            c.round_end_pause_s = 0.1f;
            c.seed = 303u;
            a.start_match(c, lay, snap, 0.0);
            out_dmg = 0.0f;
            double t = 0.0;
            for (int f = 0; f < 360; ++f) { // 6 s at 60 Hz
                t += dt;
                // Player strafes inside center lane (X in [-1.8, +1.8], Y = -76) so bot has open LOS
                const float px = 1.8f * std::sin(static_cast<float>(t) * 2.8f);
                const Vec3 pf{px, -76.0f, 0.0f};
                const Vec3 pe_pos{px, -76.0f, 1.62f};
                DuelStepEvents ev{};
                a.step(dt, t, &physics, pf, pe_pos, {0, -1, 0}, kPi, false,
                       ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 4.5f, true, ev);
                for (const auto& d : ev.player_damage) out_dmg += d.damage;
            }
            out_shots = a.bot_shots_fired();
            out_hits  = a.bot_shots_hit();
            out_hs    = a.bot_headshots();
        };

        float dmg_easy = 0.0f, dmg_pro = 0.0f;
        int sh_easy = 0, hi_easy = 0, hs_easy = 0;
        int sh_pro  = 0, hi_pro  = 0, hs_pro  = 0;
        run_bot_trial(DuelDifficulty::Easy, dmg_easy, sh_easy, hi_easy, hs_easy);
        run_bot_trial(DuelDifficulty::Pro,  dmg_pro,  sh_pro,  hi_pro,  hs_pro);

        const bool pro_not_perfect_hs = (sh_pro > 5) && (hs_pro < sh_pro);
        CHECK(presets_mono && early_shots == 0 && sh_pro > 5 && dmg_pro > dmg_easy && pro_not_perfect_hs,
              "Duel bot obeys reaction delay, exhibits humanlike imperfection (not 100% headshots), and scales monotonically (Pro > Easy)");
    }

    // 4. Arena-only player damage + hurt audio synthesis check
    {
        DuelArena a{};
        DuelConfig c{};
        c.apply_difficulty_preset(DuelDifficulty::Pro);
        c.round_countdown_s = 0.0f;
        a.start_match(c, lay, snap, 0.0);
        const Vec3 hub_pos = GymMap::get_teleport(TeleportId::HubSpawn).position;
        const float ret[2] = {0.0f, 0.0f};
        float dmg_outside = 0.0f;
        for (int f = 0; f < 60; ++f) {
            DuelStepEvents ev{};
            // Even with nullptr physics (unobstructed ray), player outside arena bounds must NEVER take damage
            a.step(1.0f / 60.0f, static_cast<double>(f + 1) / 60.0, nullptr,
                   hub_pos, hub_pos + Vec3{0, 0, 1.62f}, {0, -1, 0}, kPi, false,
                   ret, 75.0f, AA_DEV_KBM, 0.0f, 0.0f, 0.0f, true, ev);
            for (const auto& d : ev.player_damage) dmg_outside += d.damage;
        }
        WeaponAudioSynth synth{};
        synth.trigger_player_damaged(true);
        std::vector<float> pcm(2048 * 2, 0.0f);
        synth.render_stereo(pcm.data(), 2048);
        float peak = 0.0f;
        bool finite_audio = true;
        for (float v : pcm) {
            if (!std::isfinite(v) || std::fabs(v) > 1.001f) finite_audio = false;
            peak = std::max(peak, std::fabs(v));
        }
        CHECK(dmg_outside == 0.0f && std::fabs(a.player_hp() - c.player_max_hp) < 1e-4f &&
              finite_audio && peak > 0.05f,
              "Player takes zero damage outside the Duel Arena, and player-damaged audio cue synthesizes cleanly");
    }

    // 5. Round scoring, first-to-N match completion, duel analytics & AdvancedTrainer persistence
    {
        DuelArena a{};
        DuelConfig c{};
        c.apply_difficulty_preset(DuelDifficulty::Medium);
        c.first_to_rounds = 2;
        c.player_max_hp = 100.0f;
        c.bot_max_hp = 100.0f;
        c.round_countdown_s = 0.0f;
        c.round_end_pause_s = 0.15f;
        c.seed = 404u;
        a.start_match(c, lay, snap, 0.0);

        const WeaponStats rifle = weapon_defaults(WeaponId::BattleRifle); // 36 body, 144 headshot
        const float dt = 1.0f / 60.0f;
        const float ret[2] = {0.0f, 0.0f};
        double t = 0.0;
        int respawns_seen = 0;

        for (int f = 0; f < 300 && !a.match_over(); ++f) {
            t += dt;
            const Vec3 p_feet = lay.player_spawn;
            const Vec3 p_eye  = p_feet + Vec3{0.0f, 0.0f, 1.62f};
            const Vec3 head   = a.bot_zone_aim_point(DummyZone::Head);
            const Vec3 to_h   = normalize(head - p_eye);

            DuelStepEvents ev{};
            a.step(dt, t, &physics, p_feet, p_eye, to_h, kPi, false,
                   ret, 75.0f, AA_DEV_KBM, 0.5f, 0.0f, 1.5f, true, ev);
            if (ev.respawn_player) respawns_seen++;

            // After 0.25 s into each round, fire a clean headshot to win the round
            if (a.fighting() && (f % 30 == 18)) {
                std::vector<Vec3> dirs{to_h};
                std::vector<float> maxd{180.0f};
                a.on_player_shot_pellets(t, p_eye, dirs, maxd, static_cast<int>(WeaponId::BattleRifle), rifle, 1.5f);
            }
        }

        const aa_run_summary_t& sum = a.last_summary();
        const aa_run_metrics_t& m   = sum.metrics;
        CHECK(a.match_over() && a.player_won_match() && a.player_rounds() == 2 && respawns_seen >= 2 &&
              sum.valid && sum.skill == AA_SKILL_DUEL && sum.score > 0 &&
              m.duel_rounds_played == 2 && m.duel_rounds_won == 2 &&
              std::fabs(m.duel_win_rate_pct - 100.0f) < 1e-2f &&
              m.duel_damage_dealt >= 200.0f && m.duel_ttk_ms > 50.0f &&
              m.headshot_pct > 90.0f,
              "Duel round scoring, respawn, first-to-N match completion & aim-analytics duel metrics all compute accurately");

        // Record into AdvancedTrainer shared history & round-trip through JSON + CSV
        AdvancedTrainer tr{};
        tr.record_external_run(sum, &a.last_worst_replay());
        const std::string jpath = (std::filesystem::temp_directory_path() / "portable_mods_duel_test.json").string();
        const std::string cpath = (std::filesystem::temp_directory_path() / "portable_mods_duel_test.csv").string();
        std::error_code ec;
        std::filesystem::remove(jpath, ec);
        std::filesystem::remove(cpath, ec);

        const bool ok_save = tr.save_history_json(jpath);
        const bool ok_csv  = tr.append_run_csv(cpath, sum);
        AdvancedTrainer loaded{};
        const bool ok_load = loaded.load_history_json(jpath);
        CHECK(tr.session().count == 1 && ok_save && ok_csv && ok_load &&
              loaded.session().count == 1 &&
              loaded.session().runs[0].skill == AA_SKILL_DUEL &&
              loaded.session().runs[0].score == sum.score &&
              std::fabs(loaded.session().runs[0].metrics.duel_win_rate_pct - 100.0f) < 1e-2f,
              "Completed duel match logs into AdvancedTrainer history via record_external_run() and persists to JSON/CSV");

        std::filesystem::remove(jpath, ec);
        std::filesystem::remove(cpath, ec);
    }
}

static void test_range_discs_and_bolt_cycle(const sb::GymMap& gym, sb::PhysicsWorld* physics) {
    using namespace sb;
    // ---------------- 1. Clay disc trajectory ----------------
    const Vec3 p0 = DiscThrower::launcher_pos(0);
    const Vec3 v0 = DiscThrower::launch_velocity(0, 14.5f, 50.0f, 0.0f);
    bool exact = true;
    for (int i = 1; i <= 120; ++i) {
        const float t = static_cast<float>(i) / 60.0f;
        const Vec3 p = DiscThrower::ballistic_position(p0, v0, 9.81f, t);
        const float ez = p0.z + v0.z * t - 0.5f * 9.81f * t * t;
        if (std::fabs(p.z - ez) > 1e-4f || std::fabs(p.x - (p0.x + v0.x * t)) > 1e-4f) exact = false;
    }
    const float apex = DiscThrower::apex_z(p0, v0, 9.81f);
    const float t_apex = v0.z / 9.81f;
    CHECK(exact && std::fabs(DiscThrower::ballistic_position(p0, v0, 9.81f, t_apex).z - apex) < 1e-3f &&
          std::fabs(length(v0) - 14.5f) < 1e-3f && std::fabs(std::atan2(v0.z, v0.x) * kRadToDeg - 50.0f) < 0.01f,
          "Disc flies an exact parabola: x = x0 + vx t, z = z0 + vz t - g t^2 / 2, apex at vz / g");
    const Vec3 v1 = DiscThrower::launch_velocity(1, 14.5f, 50.0f, 0.0f);
    CHECK(v0.x > 0.0f && v1.x < 0.0f && DiscThrower::launcher_pos(0).x < 0.0f && DiscThrower::launcher_pos(1).x > 0.0f,
          "Left launcher throws toward +X, right launcher toward -X (across the range)");

    // ---------------- 2. Simulation: eight launchers (Near 3 + Mid 2 + Far 3), independent jittered timers, cap ----------------
    constexpr float dt = 1.0f / 120.0f;
    // Launcher layout: near set = side walls + floating centre, mid set = opposing side walls (Y=51.5), far set = backstop L/C/R
    {
        const Vec3 nc = DiscThrower::launcher_pos(4), fc = DiscThrower::launcher_pos(5);
        const Vec3 ml = DiscThrower::launcher_pos(6), mr = DiscThrower::launcher_pos(7);
        const Vec3 ncv = DiscThrower::launch_velocity(4, 14.5f, 50.0f, 0.0f);
        const Vec3 fcv = DiscThrower::launch_velocity(5, 14.5f, 50.0f, 0.0f);
        const int* o = nullptr;
        const int nn = DiscThrower::active_launchers(DiscLaunchers::Near, &o);
        bool near_set = nn == 3;
        for (int k = 0; k < nn; ++k) near_set = near_set && !DiscThrower::launcher_is_far(o[k]) && !DiscThrower::launcher_is_mid(o[k]);
        const int nm = DiscThrower::active_launchers(DiscLaunchers::Mid, &o);
        bool mid_set = nm == 2;
        for (int k = 0; k < nm; ++k) mid_set = mid_set && DiscThrower::launcher_is_mid(o[k]);
        const int nf = DiscThrower::active_launchers(DiscLaunchers::Far, &o);
        bool far_set = nf == 3;
        for (int k = 0; k < nf; ++k) far_set = far_set && DiscThrower::launcher_is_far(o[k]);
        CHECK(kDiscLauncherCount == 8 && std::fabs(nc.x) < 1e-6f && nc.y > 24.0f + 1.0f && nc.y < 39.0f - 1.0f &&
              nc.z > 5.0f && std::fabs(nc.z - kDiscNearCentreZ) < 1e-6f &&
              std::fabs(ml.y - kDiscMidLauncherY) < 1e-6f && std::fabs(mr.y - kDiscMidLauncherY) < 1e-6f &&
              ml.x < -12.0f && mr.x > 12.0f && std::fabs(ml.z - kDiscMidLauncherZ) < 1e-6f &&
              std::fabs(fc.x) < 1e-6f && fc.y > 70.0f && fc.z >= kDiscFarLauncherZ && ncv.y > 0.0f && fcv.y < 0.0f &&
              DiscThrower::launcher_side(4) == 2 && DiscThrower::launcher_side(5) == 2 && near_set && mid_set && far_set &&
              DiscThrower::active_launchers(DiscLaunchers::All, &o) == 8,
              "Eight launchers across Near (3), Mid (2 opposing walls), and Far (3 backstop) sets");
    }
    if (physics) {
        // The old overhead gantry (beam wall to wall at Z 6.35 + posts on the side walls) is gone: nothing to hit there
        const RaycastHit beam = physics->raycast_hitscan({-13.0f, 31.5f, 6.35f}, {1.0f, 0.0f, 0.0f}, 26.0f, gym.targets);
        const RaycastHit post_l = physics->raycast_world({-14.0f, 31.5f, 7.5f}, {0.0f, 0.0f, -1.0f}, 5.0f);
        const RaycastHit post_r = physics->raycast_world({14.0f, 31.5f, 7.5f}, {0.0f, 0.0f, -1.0f}, 5.0f);
        // ...while the floating launcher housing is still there at its old spot / height
        const RaycastHit housing = physics->raycast_world({0.0f, 14.0f, kDiscNearCentreZ + 0.17f}, {0.0f, 1.0f, 0.0f}, 30.0f);
        CHECK(!beam.hit && post_l.hit && post_l.point.z < 5.05f && post_r.hit && post_r.point.z < 5.05f &&
              !housing.hit,
              "No gantry and no static centre housing: nothing collides along the old beam, the wall tops or the centre line");
    }
    {
        // Roaming near-centre launcher: random X per throw within +-kDiscCentreRoamX, shown only for its telegraph
        DiscThrower rc{};
        rc.cfg.launchers = DiscLaunchers::Near;
        rc.reset();
        float mn = 1e9f, mx = -1e9f;
        int centre_throws = 0;
        bool shown_before = true, hidden_after = true, hidden_early = true;
        uint32_t seen = 0;
        for (int i = 0; i < static_cast<int>(60.0f / dt); ++i) {
            const float t_before = rc.launcher_timer(4);
            const float reveal_before = rc.centre_reveal();
            if (t_before > kDiscCentreTelegraphS + 0.01f && reveal_before > 0.0f) hidden_early = false;
            rc.step(dt);
            for (const auto& d : rc.discs()) {
                if (d.serial <= seen) continue;
                seen = d.serial;
                if (d.launcher != 4) continue;
                centre_throws++;
                mn = std::min(mn, d.launch_pos.x);
                mx = std::max(mx, d.launch_pos.x);
                if (reveal_before < 0.99f) shown_before = false;      // fully shown right before the throw
                if (rc.centre_reveal() > 0.0f) hidden_after = false;  // gone right after it
            }
        }
        CHECK(centre_throws >= 8 && mn >= -kDiscCentreRoamX && mx <= kDiscCentreRoamX && (mx - mn) > 6.0f &&
              kDiscCentreRoamX + 1.0f < kDiscLauncherX && shown_before && hidden_after && hidden_early,
              "Roaming centre launcher: random X per throw inside +-9 m (clear of the side launchers), shown ~0.5 s before each throw, hidden after");
    }

    DiscThrower th{};
    th.cfg.launchers = DiscLaunchers::Near;
    th.reset();
    float min_z_inside = 1e9f, side_max_abs_x = 0.0f, side_min_y = 1e9f, side_max_y = -1e9f;
    int per_launcher[kDiscLauncherCount] = {};
    uint32_t th_serial = 0;
    for (int i = 0; i < static_cast<int>(40.0f / dt); ++i) {
        th.step(dt);
        for (const auto& d : th.discs()) {
            const bool inside_range = std::fabs(d.pos.x) <= kDiscMaxAbsX && d.pos.y >= 16.0f && d.pos.y <= 75.5f;
            if (inside_range) min_z_inside = std::min(min_z_inside, d.pos.z - th.cfg.radius);
            if (!DiscThrower::launcher_is_centre(d.launcher)) {
                side_max_abs_x = std::max(side_max_abs_x, std::fabs(d.pos.x) + th.cfg.radius);
                side_min_y = std::min(side_min_y, d.pos.y);
                side_max_y = std::max(side_max_y, d.pos.y);
            }
            if (d.serial > th_serial) {
                th_serial = d.serial;
                per_launcher[d.launcher]++;
            }
        }
    }
    CHECK(th.stats.launched >= 15 && th.stats.misses >= th.stats.launched - th.effective_max_in_flight() && th.stats.hits == 0 &&
          per_launcher[0] > 0 && per_launcher[1] > 0 && per_launcher[4] > 0 && per_launcher[2] + per_launcher[3] + per_launcher[5] == 0,
          "Near set: all three near launchers (left, right, floating centre) keep throwing; unshot discs fall out of play as misses");
    CHECK(min_z_inside >= kDummyStandClearZ - 0.15f && min_z_inside >= DiscThrower::retire_z(th.cfg.radius) - th.cfg.radius - 0.15f,
          "Inside-range disc arcs stay clear of standing dummy height before retiring");
    CHECK(side_min_y > 24.0f + 1.0f && side_max_y < 39.0f - 1.0f && side_max_abs_x > 10.0f,
          "Near side launchers throw cleanly between the 10 m and 25 m dummy rows (Y 24 / 39) without premature wall culling");

    // Far launcher pair: behind the 50 m row, higher, throwing across and toward the shooter
    const Vec3 fl = DiscThrower::launcher_pos(2), fr = DiscThrower::launcher_pos(3);
    const Vec3 fv = DiscThrower::launch_velocity(2, 14.5f, 50.0f, 0.0f);
    const Vec3 fv_r = DiscThrower::launch_velocity(3, 14.5f, 50.0f, 0.0f);
    CHECK(fl.x < 0.0f && fr.x > 0.0f && fl.y > 64.0f + 5.0f && fl.y < 75.5f && fl.z > kDiscLauncherZ + 2.0f &&
          fv.x > 0.0f && fv_r.x < 0.0f && fv.y < 0.0f && fv_r.y < 0.0f,
          "Far launchers sit high on the backstop behind the 50 m row and throw across and toward the shooter");

    // Independence: All (default), Auto cap = 8. Record every launch (time, launcher) over 90 s.
    DiscThrower both{};
    both.reset();
    float first_due[kDiscLauncherCount];
    for (int l = 0; l < kDiscLauncherCount; ++l) first_due[l] = both.launcher_timer(l);
    std::vector<int> order_seen;
    std::vector<float> launch_t[kDiscLauncherCount];
    uint32_t both_serial = 0;
    int max_air = 0;
    float far_min_z = 1e9f, far_max_abs_x = 0.0f, far_min_y = 1e9f, far_max_y = -1e9f, inside_min_z = 1e9f;
    for (int i = 0; i < static_cast<int>(90.0f / dt); ++i) {
        both.step(dt);
        max_air = std::max(max_air, static_cast<int>(both.discs().size()));
        for (const auto& d : both.discs()) {
            const bool inside_range = std::fabs(d.pos.x) <= kDiscMaxAbsX && d.pos.y >= 16.0f && d.pos.y <= 75.5f;
            if (inside_range) inside_min_z = std::min(inside_min_z, d.pos.z - both.cfg.radius);
            if (d.serial > both_serial) {
                both_serial = d.serial;
                order_seen.push_back(d.launcher);
                launch_t[d.launcher].push_back(both.sim_time());
            }
            if (DiscThrower::launcher_is_far(d.launcher)) {
                far_min_z = std::min(far_min_z, d.pos.z - both.cfg.radius);
                far_max_abs_x = std::max(far_max_abs_x, std::fabs(d.pos.x) + both.cfg.radius);
                far_min_y = std::min(far_min_y, d.pos.y);
                far_max_y = std::max(far_max_y, d.pos.y);
            }
        }
    }
    // Start phases all differ (>= 0.05 s apart) -> they never start in sync
    bool desync = true;
    for (int a2 = 0; a2 < kDiscLauncherCount; ++a2)
        for (int b2 = a2 + 1; b2 < kDiscLauncherCount; ++b2) desync = desync && std::fabs(first_due[a2] - first_due[b2]) > 0.05f;
    // No fixed rotation: the launch order is not periodic with the launcher count
    bool periodic = order_seen.size() >= static_cast<size_t>(kDiscLauncherCount * 2);
    for (size_t k = kDiscLauncherCount; k < order_seen.size() && periodic; ++k) periodic = order_seen[k] == order_seen[k - kDiscLauncherCount];
    // Each launcher's own intervals vary (jitter), never undercut base - jitter, and average near the base
    // (a due launcher may wait a little longer only while the in-flight cap is full)
    bool all_fired = true, jittered = true, in_range = true;
    for (int l = 0; l < kDiscLauncherCount; ++l) {
        all_fired = all_fired && launch_t[l].size() >= 8;
        float mn = 1e9f, mx = 0.0f, sum = 0.0f;
        for (size_t k = 1; k < launch_t[l].size(); ++k) {
            const float iv = launch_t[l][k] - launch_t[l][k - 1];
            mn = std::min(mn, iv);
            mx = std::max(mx, iv);
            sum += iv;
            if (iv < both.cfg.launch_interval_s - both.cfg.interval_jitter_s - 0.02f) in_range = false;
        }
        const float mean = launch_t[l].size() > 1 ? sum / static_cast<float>(launch_t[l].size() - 1) : 0.0f;
        if (std::fabs(mean - both.cfg.launch_interval_s) > 0.8f) in_range = false;
        jittered = jittered && (mx - mn) > 0.5f;
    }
    CHECK(both.cfg.launchers == DiscLaunchers::All && both.cfg.max_in_flight == 0 && both.effective_max_in_flight() == 8,
          "Defaults: All sets (8 launchers), Max discs in flight = Auto (one per active launcher = 8)");
    if (!(desync && !periodic && all_fired && jittered && in_range)) {
        std::printf("  independence detail: desync=%d periodic=%d all_fired=%d jittered=%d in_range=%d\n",
                    desync ? 1 : 0, periodic ? 1 : 0, all_fired ? 1 : 0, jittered ? 1 : 0, in_range ? 1 : 0);
    }
    CHECK(desync && !periodic && all_fired && jittered && in_range,
          "Independent launchers: random start phases, no fixed rotation, every launcher's interval jitters within base +/- jitter");
    CHECK(max_air >= 3 && max_air <= 8, "Several discs are in the air at once from independent launchers (cap 8 respected)");
    CHECK(inside_min_z >= kDummyStandClearZ - 0.15f && far_max_y <= 75.5f && far_min_y < 64.0f,
          "Far-set arcs cross over the 50 m row toward the shooter; inside-range discs stay clear of standing dummies");

    // Cap respected when lowered; Auto follows the active set
    DiscThrower capped{};
    capped.cfg.max_in_flight = 2;
    capped.cfg.launch_interval_s = 0.8f;
    capped.reset();
    int capped_max = 0;
    for (int i = 0; i < static_cast<int>(40.0f / dt); ++i) {
        capped.step(dt);
        capped_max = std::max(capped_max, static_cast<int>(capped.discs().size()));
    }
    DiscThrower near_auto{};
    near_auto.cfg.launchers = DiscLaunchers::Near;
    CHECK(capped_max == 2 && capped.stats.launched > 20 && near_auto.effective_max_in_flight() == 3,
          "Max discs in flight 2 is never exceeded (busy launchers wait for a slot); Auto with the Near set = 3");

    // Different seeds -> different launch sequences (randomized, not scripted)
    DiscThrower s1d{}, s2d{};
    s2d.cfg.seed = 777u;
    s1d.reset();
    s2d.reset();
    bool phases_differ = false;
    for (int l = 0; l < kDiscLauncherCount; ++l) phases_differ = phases_differ || std::fabs(s1d.launcher_timer(l) - s2d.launcher_timer(l)) > 1e-3f;
    CHECK(phases_differ, "Launcher start phases come from the seeded RNG (a different seed gives a different schedule)");

    DiscThrower far_only{};
    far_only.cfg.launchers = DiscLaunchers::Far;
    far_only.reset();
    bool only_far = true;
    int far_launched = 0;
    for (int i = 0; i < static_cast<int>(20.0f / dt); ++i) {
        far_only.step(dt);
        for (const auto& d : far_only.discs()) only_far = only_far && DiscThrower::launcher_is_far(d.launcher);
        far_launched = far_only.stats.launched;
    }
    CHECK(only_far && far_launched >= 6, "Launcher set Far throws only from the far set (left / centre / right)");

    // Discs from side/backstop launchers can exit the firing range boundary walls and fall naturally to ground outside
    {
        DiscThrower exit_test{};
        exit_test.cfg.launchers = DiscLaunchers::Mid; // side wall launchers only
        exit_test.cfg.launch_speed = 35.0f;
        exit_test.cfg.launch_angle_deg = 30.0f;
        exit_test.cfg.speed_spread = 0.0f;
        exit_test.cfg.angle_spread_deg = 0.0f;
        exit_test.cfg.heading_spread_deg = 0.0f;
        exit_test.cfg.max_in_flight = 1;
        exit_test.reset();
        while (exit_test.discs().empty()) exit_test.step(dt);
        bool exited_wall = false;
        float max_abs_x_seen = 0.0f;
        float min_z_outside = 1e9f;
        int steps = 0;
        while (!exit_test.discs().empty() && steps < static_cast<int>(15.0f / dt)) {
            exit_test.step(dt);
            steps++;
            for (const auto& d : exit_test.discs()) {
                max_abs_x_seen = std::max(max_abs_x_seen, std::fabs(d.pos.x));
                if (std::fabs(d.pos.x) > kDiscMaxAbsX + 2.0f) {
                    exited_wall = true;
                    min_z_outside = std::min(min_z_outside, d.pos.z);
                }
            }
        }
        CHECK(exited_wall && max_abs_x_seen > kDiscMaxAbsX + 20.0f && min_z_outside < kDiscMinPlayZ &&
              exit_test.discs().empty() && exit_test.stats.misses == 1,
              "Side-wall discs exit the firing range boundary freely, continue arcing outside, and despawn on ground contact");
    }

    // Max-radius (1.6 m) / max-speed (100 m/s) config still stays clear of standing dummies inside the range and never leaks
    DiscThrower wild{};
    wild.cfg.radius = kDiscMaxRadius;
    wild.cfg.gravity = 25.0f;
    wild.cfg.launch_speed = kDiscMaxLaunchSpeed;
    wild.cfg.launch_angle_deg = 15.0f;
    wild.cfg.angle_spread_deg = 20.0f;
    wild.cfg.heading_spread_deg = 25.0f;
    wild.cfg.max_in_flight = 3;
    wild.cfg.launch_interval_s = 0.2f;
    wild.reset();
    float wild_inside_min_z = 1e9f;
    float wild_max_dist = 0.0f;
    for (int i = 0; i < static_cast<int>(20.0f / dt); ++i) {
        wild.step(dt);
        for (const auto& d : wild.discs()) {
            const bool inside_range = std::fabs(d.pos.x) <= kDiscMaxAbsX && d.pos.y >= 16.0f && d.pos.y <= 75.5f;
            if (inside_range) wild_inside_min_z = std::min(wild_inside_min_z, d.pos.z - wild.radius());
            wild_max_dist = std::max(wild_max_dist, length(d.pos - d.launch_pos));
        }
    }
    CHECK(wild_inside_min_z >= kDummyStandClearZ - 0.25f && wild.stats.launched > 10 &&
          wild.stats.misses > 0 && wild_max_dist > 50.0f && wild_max_dist <= kDiscMaxRangeM + 5.0f,
          "Extreme slider settings (1.6 m radius, 100 m/s launch speed) stay clear of dummies inside range, fly far outside, and despawn cleanly");

    // Continuous Launch (Overlap Discs) toggle: OFF waits per launcher; ON overlaps on cadence up to kMaxActiveDiscs with zero heap growth
    {
        // Default OFF: even with short interval (0.5 s), long flight (50 m/s -> ~7.5 s) and high max_in_flight (8),
        // each launcher waits until its active disc clears before launching another.
        DiscThrower single{};
        single.cfg.launchers = DiscLaunchers::Mid; // 2 launchers (6 & 7)
        single.cfg.launch_speed = 50.0f;
        single.cfg.launch_angle_deg = 50.0f;
        single.cfg.launch_interval_s = 0.5f;
        single.cfg.interval_jitter_s = 0.0f;
        single.cfg.max_in_flight = 8;
        single.reset();
        int max_per_launcher_off = 0;
        for (int i = 0; i < static_cast<int>(15.0f / dt); ++i) {
            single.step(dt);
            int per_l[kDiscLauncherCount] = {};
            for (const auto& d : single.discs()) {
                per_l[d.launcher]++;
                max_per_launcher_off = std::max(max_per_launcher_off, per_l[d.launcher]);
            }
        }
        CHECK(!DiscConfig{}.continuous_launch && max_per_launcher_off == 1 && single.stats.launched >= 4,
              "Continuous Launch OFF (default): each launcher waits until its current disc clears before throwing again");

        // Continuous Launch ON: launchers fire on schedule even while their first disc is still airborne and unbroken.
        DiscThrower cont{};
        cont.cfg.launchers = DiscLaunchers::Mid;
        cont.cfg.continuous_launch = true;
        cont.cfg.launch_speed = 50.0f;
        cont.cfg.launch_angle_deg = 50.0f;
        cont.cfg.launch_interval_s = 0.5f;
        cont.cfg.interval_jitter_s = 0.0f;
        cont.reset();
        int max_per_launcher_on = 0;
        for (int i = 0; i < static_cast<int>(3.5f / dt); ++i) {
            cont.step(dt);
            int per_l[kDiscLauncherCount] = {};
            for (const auto& d : cont.discs()) {
                per_l[d.launcher]++;
                max_per_launcher_on = std::max(max_per_launcher_on, per_l[d.launcher]);
            }
        }
        CHECK(cont.effective_max_in_flight() == kMaxActiveDiscs && max_per_launcher_on >= 3 &&
              cont.stats.misses == 0 && cont.discs().size() >= 6,
              "Continuous Launch ON: each launcher fires overlapping discs on cadence while earlier discs are still airborne");

        // Hard active-disc safety cap (kMaxActiveDiscs = 32) & zero heap reallocations under rapid high-speed launches
        DiscThrower stress{};
        stress.cfg.launchers = DiscLaunchers::All;
        stress.cfg.continuous_launch = true;
        stress.cfg.launch_speed = 90.0f;
        stress.cfg.launch_angle_deg = 50.0f;
        stress.cfg.launch_interval_s = 0.3f;
        stress.cfg.interval_jitter_s = 0.0f;
        stress.reset();
        const size_t cap_before = stress.discs().capacity();
        int max_seen = 0;
        bool never_exceeded = true;
        for (int i = 0; i < static_cast<int>(12.0f / dt); ++i) {
            stress.step(dt);
            const int cur = static_cast<int>(stress.discs().size());
            max_seen = std::max(max_seen, cur);
            if (cur > kMaxActiveDiscs) never_exceeded = false;
        }
        CHECK(kMaxActiveDiscs == 32 && never_exceeded && max_seen == kMaxActiveDiscs &&
              stress.stats.launched > kMaxActiveDiscs * 3 && stress.discs().capacity() == cap_before,
              "Continuous Launch enforces hard kMaxActiveDiscs (32) cap with recycling and zero per-frame vector reallocations");
    }

    // ---------------- 3. HP (same as the dummies) -> chip -> break -> delayed relaunch ----------------
    DiscThrower hb{};
    hb.cfg.launchers = DiscLaunchers::Near;
    hb.cfg.max_in_flight = 1;
    hb.reset();
    while (hb.discs().empty()) hb.step(dt);
    for (int i = 0; i < 40; ++i) hb.step(dt); // let it climb
    const ClayDisc target = hb.discs().front();
    const Vec3 eye{0.0f, 14.0f, 1.62f};
    const Vec3 aim = normalize(target.pos - eye);
    const DiscHit dh = hb.raycast(eye, aim, 180.0f);
    const DiscHit miss = hb.raycast(eye, normalize(target.pos + Vec3{0.0f, 0.0f, hb.cfg.radius * 1.6f} - eye), 180.0f);
    const DiscHit blocked = hb.raycast(eye, aim, length(target.pos - eye) - 1.0f);
    CHECK(dh.hit && dh.index == 0 && std::fabs(dh.distance - (length(target.pos - eye) - hb.cfg.radius)) < 0.02f &&
          !miss.hit && !blocked.hit,
          "Disc raycast: hits the facing disc at radius distance, misses just above it, respects a nearer world hit");
    CHECK(std::fabs(kDiscDefaultHp - 75.0f) < 1e-6f && std::fabs(DiscConfig{}.max_hp - kDiscDefaultHp) < 1e-6f &&
          std::fabs(SandboxSettings{}.range_disc_hp - kDiscDefaultHp) < 1e-6f &&
          std::fabs(target.max_hp - 75.0f) < 1e-6f && std::fabs(target.hp - target.max_hp) < 1e-6f,
          "Discs launch with their own Disc HP (kDiscDefaultHp = 75, not linked to the dummies' HP)");
    const float battle_dmg = weapon_damage_at_distance(weapon_defaults(WeaponId::BattleRifle), dh.distance) * StrafeDummyConfig{}.upper_mult;
    const DiscDamageResult chip = hb.damage_disc(dh.index, battle_dmg, eye, dh.point);
    CHECK(chip.valid && !chip.broke && std::fabs(chip.damage - 36.0f) < 1e-3f && std::fabs(chip.hp_left - 39.0f) < 1e-3f &&
          hb.discs().size() == 1 && hb.discs().front().hit_flash > 0.0f && hb.shards().size() == 3 &&
          hb.stats.hits == 1 && hb.stats.breaks == 0,
          "Non-lethal battle-rifle hit: Disc -36 HP (39 left), it keeps flying with a tint flash + 3 chips, counted as a hit not a break");
    std::vector<RenderDisc> rdiscs;
    std::vector<RenderBox> rboxes;
    hb.append_render(rdiscs, rboxes, eye);
    bool same_size = rdiscs.size() == 1 && std::fabs(rdiscs[0].radius - hb.radius()) < 1e-6f;
    for (int i = 0; i < 20; ++i) { // across the whole tint flash the disc never grows and no extra puff appears
        hb.step(1.0f / 120.0f);
        std::vector<RenderDisc> rd2;
        std::vector<RenderBox> rb2;
        hb.append_render(rd2, rb2, eye);
        same_size = same_size && rd2.size() == hb.discs().size();
        for (const auto& x : rd2) same_size = same_size && std::fabs(x.radius - hb.radius()) < 1e-6f;
    }
    CHECK(same_size && rdiscs[0].emissive > 0.2f && rboxes.size() >= 2 + 3,
          "Non-lethal hit: the disc flashes and shows chips + an HP bar but keeps its size (no expanding puff or ring)");
    const DiscDamageResult chip2 = hb.damage_disc(0, battle_dmg, eye, dh.point);
    const DiscDamageResult kill = hb.damage_disc(0, battle_dmg, eye, dh.point);
    CHECK(chip2.valid && !chip2.broke && std::fabs(chip2.hp_left - 3.0f) < 1e-3f &&
          kill.valid && kill.broke && kill.hits == 3 && hb.discs().empty() && hb.stats.hits == 3 && hb.stats.breaks == 1 &&
          hb.stats.streak == 1 && hb.shards().size() >= 10 && hb.stats.last_break_air_s > 0.3f && hb.stats.last_break_dist_m > 10.0f,
          "Battle rifle vs 75 HP: 39 -> 3 left, the third hit empties the HP: the disc shatters (10 shards + flash) and counts a break");
    {
        DiscThrower sn{};
        sn.cfg.launchers = DiscLaunchers::Near;
        sn.cfg.max_in_flight = 1;
        sn.reset();
        while (sn.discs().empty()) sn.step(dt);
        const DiscDamageResult one_shot = sn.damage_disc(0, weapon_defaults(WeaponId::Sniper).damage, eye, sn.discs().front().pos);
        DiscThrower ar{};
        ar.cfg.launchers = DiscLaunchers::Near;
        ar.cfg.max_in_flight = 1;
        ar.reset();
        while (ar.discs().empty()) ar.step(dt);
        int ar_hits = 0;
        while (!ar.discs().empty() && ar_hits < 10) {
            ar.damage_disc(0, weapon_defaults(WeaponId::AutoRifle).damage, eye, ar.discs().front().pos);
            ar_hits++;
        }
        CHECK(one_shot.broke && one_shot.hits == 1 && ar_hits == 5,
              "75 HP discs: sniper (75) breaks one in a single hit, auto rifle (18) takes 5 hits");
    }
    float relaunch_t = 0.0f;
    const int launched_before = hb.stats.launched;
    while (hb.stats.launched == launched_before && relaunch_t < 5.0f) {
        hb.step(dt);
        relaunch_t += dt;
    }
    CHECK(hb.stats.launched == launched_before + 1 && relaunch_t >= hb.cfg.relaunch_delay_s - 1e-3f &&
          relaunch_t <= hb.cfg.relaunch_delay_s + hb.cfg.launch_interval_s + hb.cfg.interval_jitter_s + 0.05f,
          "At the cap (1), the next disc launches no sooner than the relaunch delay after a break, and not stalled");
    bool shards_high = true;
    for (int i = 0; i < 120; ++i) {
        hb.step(dt);
        for (const auto& sh : hb.shards()) shards_high = shards_high && sh.pos.z >= kDummyMaxReachZ;
    }
    CHECK(shards_high && hb.shards().empty(), "Shard debris is short-lived and retired before it could reach dummy height");

    // One-hit mode (max_hp <= 0) and a damaged disc that lands = miss
    DiscThrower one{};
    one.cfg.launchers = DiscLaunchers::Near;
    one.cfg.max_in_flight = 1;
    one.cfg.max_hp = 0.0f;
    one.reset();
    while (one.discs().empty()) one.step(dt);
    const DiscDamageResult one_hit = one.damage_disc(0, 1.0f, eye, one.discs().front().pos);
    DiscThrower dmg_miss{};
    dmg_miss.cfg.launchers = DiscLaunchers::Near;
    dmg_miss.cfg.max_in_flight = 1;
    dmg_miss.reset();
    while (dmg_miss.discs().empty()) dmg_miss.step(dt);
    dmg_miss.damage_disc(0, 20.0f, eye, dmg_miss.discs().front().pos);
    while (!dmg_miss.discs().empty()) dmg_miss.step(dt);
    CHECK(one_hit.broke && one.stats.breaks == 1 && dmg_miss.stats.hits == 1 && dmg_miss.stats.breaks == 0 &&
          dmg_miss.stats.misses == 1 && dmg_miss.stats.streak == 0 && dmg_miss.stats.break_pct() == 0.0f,
          "Disc HP <= 0 = break on the first hit; a damaged disc that falls out of play unbroken counts as a miss");

    // Disc size: hitbox, visual and shatter all scale with the radius
    auto size_probe = [&](float radius, float& hit_gap, float& vis_r, float& shard_max) {
        DiscThrower z{};
        z.cfg.launchers = DiscLaunchers::Near;
        z.cfg.max_in_flight = 1;
        z.cfg.radius = radius;
        z.reset();
        while (z.discs().empty()) z.step(dt);
        for (int i = 0; i < 30; ++i) z.step(dt);
        const Vec3 c = z.discs().front().pos;
        const DiscHit h = z.raycast(eye, normalize(c - eye), 180.0f);
        hit_gap = length(c - eye) - h.distance;
        std::vector<RenderDisc> rd;
        std::vector<RenderBox> rb;
        z.append_render(rd, rb, eye);
        vis_r = rd.empty() ? 0.0f : rd[0].radius;
        z.break_disc(0, eye);
        shard_max = 0.0f;
        for (const auto& sh : z.shards()) shard_max = std::max(shard_max, sh.half.x);
    };
    float g_small = 0, v_small = 0, s_small = 0, g_big = 0, v_big = 0, s_big = 0;
    size_probe(kDiscMinRadius, g_small, v_small, s_small);
    size_probe(kDiscMaxRadius, g_big, v_big, s_big);
    CHECK(std::fabs(g_small - kDiscMinRadius) < 0.01f && std::fabs(g_big - kDiscMaxRadius) < 0.01f &&
          std::fabs(v_small - kDiscMinRadius) < 1e-4f && std::fabs(v_big - kDiscMaxRadius) < 1e-4f &&
          s_big > s_small * 4.0f && kDiscMinRadius <= 0.10f && std::fabs(kDiscMaxRadius - 1.60f) < 1e-5f &&
          std::fabs(kDiscMaxLaunchSpeed - 100.0f) < 1e-5f,
          "Disc size (0.10-1.60 m radius) scales hitbox/visual/shards together and launch speed cap reaches 100 m/s");

    DiscThrower off{};
    off.cfg.enabled = false;
    off.reset();
    for (int i = 0; i < 600; ++i) off.step(dt);
    CHECK(off.stats.launched == 0 && off.discs().empty(), "Disabled disc launchers throw nothing");

    // ---------------- 4. Dummies move freely; discs never overlap their hitboxes ----------------
    DummySquad sq{};
    sq.per_row = 3;
    sq.cfg.max_speed_mps = 7.0f;
    sq.cfg.jump = true;
    sq.rebuild();
    DiscThrower many{};
    many.cfg.launch_interval_s = 1.0f; // 6 launchers, Auto cap 6: a busy sky
    many.reset();
    bool disjoint = true;
    float lane_span_seen = 0.0f;
    float min_x[kDummyRows * kDummyMaxPerRow], max_x[kDummyRows * kDummyMaxPerRow];
    for (int i = 0; i < kDummyRows * kDummyMaxPerRow; ++i) { min_x[i] = 1e9f; max_x[i] = -1e9f; }
    const Vec3 viewer{0.0f, 14.0f, 1.62f};
    for (int f = 0; f < static_cast<int>(20.0f / dt); ++f) {
        sq.step(dt, viewer);
        many.step(dt);
        for (size_t di = 0; di < sq.dummies.size(); ++di) {
            const StrafeDummy& d = sq.dummies[di];
            min_x[di] = std::min(min_x[di], d.feet_pos().x);
            max_x[di] = std::max(max_x[di], d.feet_pos().x);
            for (int part = 0; part < static_cast<int>(dummy_parts().size()); ++part) {
                Vec3 c{}, h{};
                d.part_world_box(part, c, h);
                for (const auto& disc : many.discs()) {
                    const float r = many.cfg.radius + std::max(h.x, h.y) * 1.5f;
                    if (std::fabs(disc.pos.x - c.x) < r && std::fabs(disc.pos.y - c.y) < r &&
                        disc.pos.z - many.cfg.radius < c.z + h.z) disjoint = false;
                }
            }
        }
    }
    for (size_t di = 0; di < sq.dummies.size(); ++di) lane_span_seen = std::max(lane_span_seen, max_x[di] - min_x[di]);
    CHECK(disjoint, "20 s of 9 jump-strafing dummies + up to 6 discs in flight: discs never overlap any dummy hitbox");
    CHECK(lane_span_seen > 4.0f, "Dummies use their full-width lanes (> 4 m of strafe travel observed)");
    if (physics) {
        // Nothing static stands in the rows between the walls at dummy height: sweep rays along each row
        bool row_clear = true;
        for (int row = 0; row < kDummyRows; ++row) {
            const float ry = 14.0f + static_cast<float>(kDummyDistancePresets[row]);
            for (float z : {0.3f, 1.0f, 1.7f, 2.4f}) {
                const RaycastHit h = physics->raycast_hitscan({-13.0f, ry, z}, {1.0f, 0.0f, 0.0f}, 26.0f, gym.targets);
                if (h.hit) row_clear = false;
            }
        }
        CHECK(row_clear, "Rays along each dummy row (10 / 25 / 50 m) from wall to wall hit nothing up to 2.4 m");
    }

    // ---------------- 5. Sniper bolt cycle timing == fire cooldown ----------------
    const WeaponStats sn = weapon_defaults(WeaponId::Sniper);
    CHECK(sn.bolt_action && !weapon_defaults(WeaponId::AutoRifle).bolt_action && std::fabs(sn.rpm - 60.0f) < 1e-3f &&
          std::fabs(sn.damage - 75.0f) < 1e-3f,
          "Only the sniper is bolt-action; its fire rate stays 60 RPM, base damage is the buffed 75");
    const BoltPose locked = bolt_cycle_pose(1.0f);
    const BoltPose mid_pull = bolt_cycle_pose(0.5f * (kBoltLiftEnd + kBoltPullEnd));
    const BoltPose lifted = bolt_cycle_pose(kBoltLiftEnd);
    const BoltPose pushing = bolt_cycle_pose(0.5f * (kBoltPullEnd + kBoltPushEnd));
    const BoltPose late = bolt_cycle_pose(0.999f);
    CHECK(locked.phase == BoltPhase::Locked && locked.lift == 0.0f && locked.travel == 0.0f &&
          bolt_cycle_pose(0.05f).phase == BoltPhase::Settle && mid_pull.phase == BoltPhase::Pull &&
          mid_pull.lift == 1.0f && mid_pull.travel > 0.3f && lifted.lift > 0.99f && pushing.phase == BoltPhase::Push &&
          late.phase == BoltPhase::Lock && late.travel == 0.0f && late.lift < 0.01f,
          "Bolt pose: settle -> lift -> pull back -> push forward -> lock down, fully closed at progress 1");

    for (float fdt : {1.0f / 60.0f, 1.0f / 144.0f, 0.013f}) {
        // Run A: press once, then never again; find the frame the tracker reports "ready"
        WeaponFireController wf{};
        wf.auto_fire = sn.auto_fire;
        wf.fire_rpm = sn.rpm;
        BoltCycleTracker bt{};
        int ready_frame = -1;
        bool phases_in_order = true;
        int last_phase = 0;
        bool lift_seen = false, pull_seen = false, push_seen = false, lock_seen = false;
        for (int f = 0; f < 400 && ready_frame < 0; ++f) {
            wf.update(fdt, true, f == 0, f == 0);
            const BoltCycleTracker::Events ev = bt.update(wf.cooldown_sec, wf.shot_interval_sec(), fdt);
            if (ev.ready) ready_frame = f;
            if (ev.phase_changed && !ev.ready) {
                const int ph = static_cast<int>(ev.phase);
                if (ph < last_phase) phases_in_order = false;
                last_phase = ph;
                lift_seen |= ev.phase == BoltPhase::Lift;
                pull_seen |= ev.phase == BoltPhase::Pull;
                push_seen |= ev.phase == BoltPhase::Push;
                lock_seen |= ev.phase == BoltPhase::Lock;
            }
        }
        // Run B: spam the trigger every frame; find the frame of the second shot
        WeaponFireController wf2{};
        wf2.auto_fire = sn.auto_fire;
        wf2.fire_rpm = sn.rpm;
        int shot_count = 0, second_shot = -1;
        for (int f = 0; f < 400 && second_shot < 0; ++f) {
            shot_count += wf2.update(fdt, true, true, true);
            if (shot_count >= 2) second_shot = f;
        }
        char msg[192];
        std::snprintf(msg, sizeof(msg),
                      "Bolt locks (ready cue) on the exact frame the next sniper shot is allowed (dt %.4f: ready f%d, 2nd shot f%d)",
                      fdt, ready_frame, second_shot);
        CHECK(ready_frame > 0 && ready_frame == second_shot && bt.ready_cue() > 0.9f && !bt.cycling, msg);
        CHECK(phases_in_order && lift_seen && pull_seen && push_seen && lock_seen,
              "Bolt phases fire in order during the cooldown: lift, pull, push, lock");
    }
    // Ready cue fades out; a weapon swap (reset) never fakes a ready event
    BoltCycleTracker bt{};
    WeaponFireController wf{};
    wf.auto_fire = false;
    wf.fire_rpm = 60.0f;
    wf.update(1.0f / 60.0f, true, true, true);
    bt.update(wf.cooldown_sec, wf.shot_interval_sec(), 1.0f / 60.0f);
    wf.reset();
    bt.reset();
    const BoltCycleTracker::Events after_reset = bt.update(wf.cooldown_sec, wf.shot_interval_sec(), 1.0f / 60.0f);
    float cue_t = 0.0f;
    BoltCycleTracker bt2{};
    bt2.ready_cue_s = kBoltReadyCueS;
    while (bt2.ready_cue() > 0.0f && cue_t < 1.0f) {
        bt2.update(0.0f, 1.0f, 1.0f / 60.0f);
        cue_t += 1.0f / 60.0f;
    }
    CHECK(!after_reset.ready && !bt.cycling && cue_t <= kBoltReadyCueS + 0.02f,
          "Ready cue lasts ~0.24 s; resetting (weapon swap) never fires a spurious ready cue");

    // ---------------- 5b. Shotgun pump cycle & ready-to-shoot timing == fire cooldown (84 RPM) ----------------
    {
        const WeaponStats sg = weapon_defaults(WeaponId::Shotgun);
        CHECK(sg.has_cycle_feedback() && !sg.bolt_action && sg.is_shotgun &&
              !weapon_defaults(WeaponId::AutoRifle).has_cycle_feedback() &&
              !weapon_defaults(WeaponId::BattleRifle).has_cycle_feedback() &&
              std::fabs(sg.rpm - 84.0f) < 1e-3f && std::fabs(sg.damage - 15.12f) < 1e-4f,
              "Shotgun uses sniper-style cycle/ready feedback at 84 RPM & 15.12 dmg/pellet (Auto/Battle have none)");
        for (float fdt : {1.0f / 60.0f, 1.0f / 144.0f, 0.013f}) {
            WeaponFireController wf_sg{};
            wf_sg.auto_fire = sg.auto_fire;
            wf_sg.fire_rpm  = sg.rpm;
            BoltCycleTracker bt_sg{};
            int ready_frame = -1;
            for (int f = 0; f < 400 && ready_frame < 0; ++f) {
                wf_sg.update(fdt, true, f == 0, f == 0);
                const BoltCycleTracker::Events ev = bt_sg.update(wf_sg.cooldown_sec, wf_sg.shot_interval_sec(), fdt);
                if (ev.ready) ready_frame = f;
            }
            WeaponFireController wf_sg2{};
            wf_sg2.auto_fire = sg.auto_fire;
            wf_sg2.fire_rpm  = sg.rpm;
            int shots = 0, second_shot = -1;
            for (int f = 0; f < 400 && second_shot < 0; ++f) {
                shots += wf_sg2.update(fdt, true, true, true);
                if (shots >= 2) second_shot = f;
            }
            const float expected_interval = 60.0f / 84.0f;
            CHECK(ready_frame > 0 && ready_frame == second_shot && bt_sg.ready_cue() > 0.9f && !bt_sg.cycling &&
                  std::fabs(wf_sg.shot_interval_sec() - expected_interval) < 1e-5f,
                  "Shotgun ready cue fires on the exact frame the next shell is allowed (84 RPM = 0.7143s interval)");
        }
    }

    // Audio: new bolt / disc voices render finite, non-silent samples
    WeaponAudioSynth synth{};
    synth.trigger_bolt_mech(1);
    synth.trigger_bolt_mech(2);
    synth.trigger_bolt_ready();
    synth.trigger_disc_break();
    std::vector<float> buf(4800 * 2);
    synth.render_stereo(buf.data(), 4800);
    float peak = 0.0f;
    bool finite = true;
    for (float v : buf) {
        finite = finite && std::isfinite(v) && std::fabs(v) <= 1.0f;
        peak = std::max(peak, std::fabs(v));
    }
    CHECK(finite && peak > 0.05f, "Bolt click / ready click / disc shatter audio renders finite, audible samples");

    // Settings round trip for the disc tunables (including raised caps: 100 m/s speed, 70 m/s^2 gravity & 1.60 m radius)
    {
        DiscThrower hi_g{};
        hi_g.cfg.launchers = DiscLaunchers::Near;
        hi_g.cfg.launch_speed = 40.0f;
        hi_g.cfg.launch_angle_deg = 50.0f;
        hi_g.cfg.gravity = kDiscMaxGravity;
        hi_g.cfg.speed_spread = 0.0f;
        hi_g.cfg.angle_spread_deg = 0.0f;
        hi_g.cfg.heading_spread_deg = 0.0f;
        hi_g.cfg.max_in_flight = 1;
        hi_g.reset();
        while (hi_g.discs().empty()) hi_g.step(dt);
        const ClayDisc d0 = hi_g.discs().front();
        for (int i = 0; i < 30; ++i) hi_g.step(dt); // 0.25 s
        const ClayDisc d1 = hi_g.discs().front();
        const Vec3 expected_p = DiscThrower::ballistic_position(d0.launch_pos, d0.launch_vel, kDiscMaxGravity, d1.age);
        SandboxSettings hi_g_clamp{};
        deserialize_sandbox_settings_ini("range_disc_gravity=120.0\n", hi_g_clamp);
        CHECK(std::fabs(kDiscMaxGravity - 70.0f) < 1e-5f &&
              length(d1.pos - expected_p) < 1e-3f &&
              std::fabs(hi_g_clamp.range_disc_gravity - kDiscMaxGravity) < 1e-4f,
              "Disc max gravity reaches 70 m/s^2 in ballistic simulation and INI clamping");
    }
    SandboxSettings ds{};
    ds.range_discs_enabled = false;
    ds.range_disc_speed = 95.0f;
    ds.range_disc_gravity = 68.5f;
    ds.range_disc_radius = 1.55f;
    ds.range_disc_max_in_flight = 16;
    ds.disc_continuous_launch = true;
    ds.range_disc_interval_jitter = 2.25f;
    ds.range_disc_launchers = 1;
    ds.range_disc_hp = 120.0f;
    ds.shot_ready_indicator = false;
    SandboxSettings dr{};
    const bool ok = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(ds), dr);
    SandboxSettings legacy_missing{};
    deserialize_sandbox_settings_ini("[aim_range]\nrange_discs_enabled=1\n", legacy_missing);
    CHECK(ok && !dr.range_discs_enabled && std::fabs(dr.range_disc_speed - 95.0f) < 1e-3f &&
          std::fabs(dr.range_disc_gravity - 68.5f) < 1e-3f && std::fabs(dr.range_disc_radius - 1.55f) < 1e-3f &&
          dr.range_disc_max_in_flight == 16 && dr.disc_continuous_launch && !dr.shot_ready_indicator &&
          !SandboxSettings{}.disc_continuous_launch && SandboxSettings{}.shot_ready_indicator &&
          !legacy_missing.disc_continuous_launch && legacy_missing.shot_ready_indicator &&
          std::fabs(dr.range_disc_interval_jitter - 2.25f) < 1e-3f &&
          SandboxSettings{}.range_disc_max_in_flight == 0 && std::fabs(SandboxSettings{}.range_disc_interval_s - kDiscDefaultLaunchInterval) < 1e-4f &&
          std::fabs(SandboxSettings{}.range_disc_interval_jitter - kDiscDefaultIntervalJitter) < 1e-4f && dr.range_disc_launchers == 1 &&
          std::fabs(dr.range_disc_hp - 120.0f) < 1e-3f &&
          SandboxSettings{}.range_disc_launchers == 2 &&
          std::fabs(SandboxSettings{}.range_disc_speed - kDiscDefaultLaunchSpeed) < 1e-4f &&
          std::fabs(SandboxSettings{}.range_disc_radius - kDiscDefaultRadius) < 1e-4f,
          "Clay disc tunables, Continuous Launch, and Shot Ready Indicator persist through the settings ini with expected defaults");

    // Settings revision 2: old-default values in an older ini move to the new defaults; player choices stay
    {
        SandboxSettings old_defaults{}, old_custom{}, new_kept{};
        deserialize_sandbox_settings_ini("[aim_range]\nrange_disc_hp=50\n[weapons]\nsniper_damage=60\n", old_defaults);
        deserialize_sandbox_settings_ini("[aim_range]\nrange_disc_hp=120\n[weapons]\nsniper_damage=90\n", old_custom);
        deserialize_sandbox_settings_ini("settings_rev=2\n[aim_range]\nrange_disc_hp=50\n[weapons]\nsniper_damage=60\n", new_kept);
        const int si = static_cast<int>(WeaponId::Sniper);
        const std::string ser = serialize_sandbox_settings_ini(SandboxSettings{});
        CHECK(std::fabs(old_defaults.range_disc_hp - 75.0f) < 1e-3f && std::fabs(old_defaults.weapon_damage[si] - 75.0f) < 1e-3f &&
              std::fabs(old_custom.range_disc_hp - 120.0f) < 1e-3f && std::fabs(old_custom.weapon_damage[si] - 90.0f) < 1e-3f &&
              std::fabs(new_kept.range_disc_hp - 50.0f) < 1e-3f && std::fabs(new_kept.weapon_damage[si] - 60.0f) < 1e-3f &&
              ser.find("settings_rev=" + std::to_string(kSandboxSettingsRevision)) != std::string::npos &&
              std::fabs(SandboxSettings{}.weapon_damage[si] - weapon_defaults(WeaponId::Sniper).damage) < 1e-6f,
              "Older ini: old defaults (Disc HP 50, sniper 60) move to 75 / 75; custom values and rev-2 saves are kept");
    }
    {
        SandboxSettings r2_defaults{}, r2_custom{}, r3_kept{};
        deserialize_sandbox_settings_ini("settings_rev=2\nrange_disc_radius=0.3\nrange_disc_interval_s=1.2\nrange_disc_max_in_flight=1\n", r2_defaults);
        deserialize_sandbox_settings_ini("settings_rev=2\nrange_disc_radius=0.45\nrange_disc_interval_s=2\nrange_disc_max_in_flight=2\n", r2_custom);
        deserialize_sandbox_settings_ini("settings_rev=3\nrange_disc_radius=0.3\nrange_disc_max_in_flight=1\n", r3_kept);
        CHECK(std::fabs(r2_defaults.range_disc_radius - kDiscDefaultRadius) < 1e-4f && std::fabs(r2_defaults.range_disc_interval_s - 3.5f) < 1e-4f &&
              r2_defaults.range_disc_max_in_flight == 0 && std::fabs(r2_custom.range_disc_radius - 0.45f) < 1e-4f &&
              std::fabs(r2_custom.range_disc_interval_s - 2.0f) < 1e-4f && r2_custom.range_disc_max_in_flight == 2 &&
              std::fabs(r3_kept.range_disc_radius - 0.30f) < 1e-4f && r3_kept.range_disc_max_in_flight == 1,
              "Rev 3+: old disc defaults (size 0.30, interval 1.2, 1 in flight) chain to current size / 3.5 / Auto; custom values and rev-3 saves are kept");
    }
    {
        SandboxSettings r3_default{}, r3_custom{}, r4_kept{}, r5_default{}, r6_kept{};
        deserialize_sandbox_settings_ini("settings_rev=3\nrange_disc_radius=0.32\n", r3_default);
        deserialize_sandbox_settings_ini("settings_rev=3\nrange_disc_radius=0.5\n", r3_custom);
        deserialize_sandbox_settings_ini("settings_rev=4\nrange_disc_radius=0.32\n", r4_kept);
        deserialize_sandbox_settings_ini("settings_rev=5\nrange_disc_radius=0.33\n", r5_default);
        deserialize_sandbox_settings_ini("settings_rev=6\nrange_disc_radius=0.33\n", r6_kept);
        CHECK(std::fabs(kDiscDefaultRadius - 0.36f) < 1e-6f && std::fabs(SandboxSettings{}.range_disc_radius - 0.36f) < 1e-6f &&
              std::fabs(r3_default.range_disc_radius - 0.36f) < 1e-4f && std::fabs(r3_custom.range_disc_radius - 0.5f) < 1e-4f &&
              std::fabs(r4_kept.range_disc_radius - 0.32f) < 1e-4f &&
              std::fabs(r5_default.range_disc_radius - 0.36f) < 1e-4f && std::fabs(r6_kept.range_disc_radius - 0.33f) < 1e-4f,
              "Rev 4/6: disc size default 0.36 m; older defaults (0.32 / 0.33) migrate to 0.36 while custom sizes and post-rev saves are kept");
    }
    {
        // Rev 12: default reticle Crosshair+Dot -> Dot; shotgun +20% RPM (70 -> 84) and -10% damage (16.8 -> 15.12/pellet)
        SandboxSettings r11_def{}, r11_custom{}, r12_kept{};
        deserialize_sandbox_settings_ini(
            "settings_rev=11\nreticle_style=0\nshotgun_damage=16.8\nshotgun_rpm=70\n", r11_def);
        deserialize_sandbox_settings_ini(
            "settings_rev=11\nreticle_style=3\nshotgun_damage=20\nshotgun_rpm=95\n", r11_custom);
        deserialize_sandbox_settings_ini(
            "settings_rev=12\nreticle_style=0\nshotgun_damage=16.8\nshotgun_rpm=70\n", r12_kept);
        const int sg = static_cast<int>(WeaponId::Shotgun);
        CHECK(r11_def.reticle_style == static_cast<int>(ReticleStyle::Dot) &&
              std::fabs(r11_def.weapon_damage[sg] - 15.12f) < 1e-3f &&
              std::fabs(r11_def.weapon_rpm[sg] - 84.0f) < 1e-3f &&
              r11_custom.reticle_style == static_cast<int>(ReticleStyle::CircleDot) &&
              std::fabs(r11_custom.weapon_damage[sg] - 20.0f) < 1e-3f &&
              std::fabs(r11_custom.weapon_rpm[sg] - 95.0f) < 1e-3f &&
              r12_kept.reticle_style == static_cast<int>(ReticleStyle::CrosshairDot) &&
              std::fabs(r12_kept.weapon_damage[sg] - 16.8f) < 1e-3f &&
              std::fabs(r12_kept.weapon_rpm[sg] - 70.0f) < 1e-3f,
              "Rev 12: rev-11 old defaults migrate to Dot / 15.12 dmg / 84 RPM while custom choices and rev-12 saves stay intact");
    }
    {
        // Rev 13: default reticle Center Dot Size 2.5 -> 1.6 px; Firing Range Clear Lane default OFF -> ON
        SandboxSettings r12_def{}, r12_custom{}, r13_kept{};
        deserialize_sandbox_settings_ini(
            "settings_rev=12\nreticle_dot_size=2.5\nrange_clear_lane=0\n", r12_def);
        deserialize_sandbox_settings_ini(
            "settings_rev=12\nreticle_dot_size=3.2\nrange_clear_lane=1\n", r12_custom);
        deserialize_sandbox_settings_ini(
            "settings_rev=13\nreticle_dot_size=2.5\nrange_clear_lane=0\n", r13_kept);
        CHECK(std::fabs(r12_def.reticle_dot_size - 1.6f) < 1e-4f && r12_def.range_clear_lane &&
              std::fabs(r12_custom.reticle_dot_size - 3.2f) < 1e-4f && r12_custom.range_clear_lane &&
              std::fabs(r13_kept.reticle_dot_size - 2.5f) < 1e-4f && !r13_kept.range_clear_lane,
              "Rev 13: rev-12 old defaults migrate to 1.6 px Center Dot and Clear Lane ON while custom choices and rev-13 saves stay intact");
    }
}

static void test_web_gyro_orientations_and_webhid_reports() {
    using namespace sb;
    std::printf("--- Web Mobile Gyro Orientations & Sony WebHID Report Parsing ---\n");

    // 1. Verify all 4 screen orientations (0, 90, 180, 270 and legacy -90) end-to-end:
    //    W3C DeviceMotionEvent (alpha=X, beta=Y, gamma=Z in device-portrait frame)
    //    -> orientation_from_screen_angle -> remap_sensor_for_display_orientation -> wa_process_gyro.
    struct OrientationCase {
        int   angle_deg;
        float pitch_up_dev[3];   // physical rotation tilting top of screen toward user (camera looks UP)
        float yaw_left_dev[3];   // physical rotation turning screen left around screen-up axis (camera turns LEFT)
        float roll_ccw_dev[3];   // physical steering-wheel CCW tilt around screen normal
        float grav_upright[3];   // proper accel (points UP) when holding screen vertically upright
    };
    const OrientationCase cases[] = {
        // 0 deg (Portrait): X_screen=+X_dev, Y_screen=+Y_dev, Z_screen=+Z_dev
        {   0, {  60.0f,   0.0f,   0.0f }, {   0.0f,  60.0f,   0.0f }, { 0.0f, 0.0f, 60.0f }, {  0.0f,  9.81f, 0.0f } },
        // 90 deg (Landscape CCW, earpiece left): X_screen=-Y_dev, Y_screen=+X_dev, Z_screen=+Z_dev
        {  90, {   0.0f, -60.0f,   0.0f }, {  60.0f,   0.0f,   0.0f }, { 0.0f, 0.0f, 60.0f }, {  9.81f, 0.0f,  0.0f } },
        // 180 deg (Portrait flipped): X_screen=-X_dev, Y_screen=-Y_dev, Z_screen=+Z_dev
        { 180, { -60.0f,   0.0f,   0.0f }, {   0.0f, -60.0f,   0.0f }, { 0.0f, 0.0f, 60.0f }, {  0.0f, -9.81f, 0.0f } },
        // 270 deg (Landscape CW, earpiece right): X_screen=+Y_dev, Y_screen=-X_dev, Z_screen=+Z_dev
        { 270, {   0.0f,  60.0f,   0.0f }, { -60.0f,   0.0f,   0.0f }, { 0.0f, 0.0f, 60.0f }, { -9.81f, 0.0f,  0.0f } },
        // Legacy window.orientation = -90 (equivalent to 270)
        { -90, {   0.0f,  60.0f,   0.0f }, { -60.0f,   0.0f,   0.0f }, { 0.0f, 0.0f, 60.0f }, { -9.81f, 0.0f,  0.0f } },
    };

    const wa_gyro_space_t spaces[2] = { WA_GYRO_SPACE_LOCAL, WA_GYRO_SPACE_PLAYER };
    bool all_orientations_ok = true;
    for (wa_gyro_space_t space : spaces) {
        for (const OrientationCase& tc : cases) {
            const SensorDisplayOrientation cur = orientation_from_screen_angle(tc.angle_deg);
            wa_gyro_cfg_t cfg{};
            wa_gyro_cfg_defaults(&cfg);
            cfg.mode           = WA_GYRO_ALWAYS;
            cfg.space          = space;
            cfg.button_mode    = WA_GYRO_BUTTON_ALWAYS_ON;
            cfg.sensitivity    = 1.0f;
            cfg.vertical       = 1.0f;
            cfg.tightening     = 0.0f;
            cfg.smoothing      = 0.0f;
            cfg.auto_calibrate = 0;

            auto eval_motion = [&](const float raw_g_deg[3], const float raw_a[3], float out_deg[2]) {
                wa_gyro_state_t st{};
                wa_gyro_state_init(&st);
                wa_gyro_sensor_t sensor{};
                sensor.available = 1;
                remap_sensor_for_display_orientation(raw_g_deg, SensorDisplayOrientation::Portrait, cur, sensor.gyro_deg_s);
                remap_sensor_for_display_orientation(raw_a, SensorDisplayOrientation::Portrait, cur, sensor.accel);
                // Settle gravity filter for Player space
                wa_gyro_sensor_t still_s = sensor;
                still_s.gyro_deg_s[0] = still_s.gyro_deg_s[1] = still_s.gyro_deg_s[2] = 0.0f;
                for (int i = 0; i < 60; ++i) {
                    wa_gyro_menu_tick(&cfg, &st, &still_s, 1.0f / 60.0f);
                }
                wa_process_gyro(&cfg, &st, &sensor, 0, 0, 0, 0.1f, 0, out_deg);
            };

            // Pure Pitch UP -> ONLY positive pitch, zero yaw
            float out_pitch[2] = {0.0f, 0.0f};
            eval_motion(tc.pitch_up_dev, tc.grav_upright, out_pitch);
            if (std::fabs(out_pitch[0]) > 1e-3f || out_pitch[1] < 5.5f || out_pitch[1] > 6.5f) {
                all_orientations_ok = false;
            }

            // Pure Yaw LEFT -> ONLY negative yaw (camera turns left), zero pitch
            float out_yaw[2] = {0.0f, 0.0f};
            eval_motion(tc.yaw_left_dev, tc.grav_upright, out_yaw);
            if (out_yaw[0] > -5.5f || out_yaw[0] < -6.5f || std::fabs(out_yaw[1]) > 1e-3f) {
                all_orientations_ok = false;
            }

            // Pure Roll CCW while upright -> zero yaw and zero pitch (no roll/yaw or roll/pitch bleed!)
            float out_roll[2] = {0.0f, 0.0f};
            eval_motion(tc.roll_ccw_dev, tc.grav_upright, out_roll);
            if (std::fabs(out_roll[0]) > 1e-3f || std::fabs(out_roll[1]) > 1e-3f) {
                all_orientations_ok = false;
            }

            // Handheld 45-deg tilt in Player space: turning LEFT around world-up (cos45 * up + sin45 * Z)
            // must produce pure LEFT yaw with zero pitch in every screen orientation!
            if (space == WA_GYRO_SPACE_PLAYER) {
                const float k = 0.70710678f;
                const float grav_45[3] = {
                    tc.grav_upright[0] * k,
                    tc.grav_upright[1] * k,
                    9.81f * k
                };
                const float world_yaw_45[3] = {
                    tc.yaw_left_dev[0] * k + tc.roll_ccw_dev[0] * k,
                    tc.yaw_left_dev[1] * k + tc.roll_ccw_dev[1] * k,
                    tc.yaw_left_dev[2] * k + tc.roll_ccw_dev[2] * k
                };
                float out_45[2] = {0.0f, 0.0f};
                eval_motion(world_yaw_45, grav_45, out_45);
                if (out_45[0] > -5.5f || out_45[0] < -6.5f || std::fabs(out_45[1]) > 1e-3f) {
                    all_orientations_ok = false;
                }
            }
        }
    }
    CHECK(all_orientations_ok,
          "Mobile gyro orientation pipeline (0/90/180/270/-90 deg) cleanly separates pitch, yaw, and roll in Local and Player space");

    // 2. Verify DualSense (USB 0x01, BT 0x31, BT simple 0x01) and DualShock 4 (USB 0x01, BT 0x11) WebHID decoding
    auto check_ps5_full = [](uint8_t report_id, size_t len, size_t base) -> bool {
        std::vector<uint8_t> pkt(len, 0u);
        pkt[base + 0] = 255u; // LX = +1.0 (right)
        pkt[base + 1] = 0u;   // LY = +1.0 (up after flip)
        pkt[base + 2] = 0u;   // RX = -1.0 (left)
        pkt[base + 3] = 255u; // RY = -1.0 (down after flip)
        pkt[base + 4] = 128u; // L2 ~ 0.502
        pkt[base + 5] = 255u; // R2 = 1.0
        pkt[base + 7] = 0x20u | 0x02u; // Cross (South) + Dpad Right
        pkt[base + 8] = 0x01u | 0x20u | 0x40u; // L1 + Options (Start) + L3
        pkt[base + 9] = 0x02u; // Touchpad click

        WebHidGamepadSnapshot gp{};
        if (!decode_sony_webhid_gamepad(true, report_id, pkt.data(), pkt.size(), gp)) return false;
        return gp.lx > 0.99f && gp.ly > 0.99f && gp.rx < -0.99f && gp.ry < -0.99f &&
               gp.lt > 0.49f && gp.lt < 0.52f && gp.rt > 0.99f &&
               (gp.buttons & kWebHidBtnSouth) != 0 &&
               (gp.buttons & kWebHidBtnDpadRight) != 0 &&
               (gp.buttons & kWebHidBtnLeftShoulder) != 0 &&
               (gp.buttons & kWebHidBtnStart) != 0 &&
               (gp.buttons & kWebHidBtnLeftStick) != 0 &&
               (gp.buttons & kWebHidBtnTouchpad) != 0 &&
               (gp.buttons & kWebHidBtnEast) == 0;
    };
    CHECK(check_ps5_full(0x01, 63, 0), "DualSense USB (0x01) WebHID report decodes sticks, triggers, D-pad, and buttons");
    CHECK(check_ps5_full(0x31, 77, 1), "DualSense Bluetooth (0x31) WebHID report decodes sticks, triggers, D-pad, and buttons");

    // DualSense BT simple report (0x01, 9 or 77 bytes) + digital trigger fallback
    {
        std::vector<uint8_t> pkt(77, 0u);
        pkt[0] = 128u; pkt[1] = 128u; pkt[2] = 255u; pkt[3] = 0u;
        pkt[4] = 0x40u | 0x06u; // Circle (East) + Dpad Left
        pkt[5] = 0x02u | 0x04u | 0x10u | 0x80u; // R1 + digital L2 + Create(Back) + R3
        pkt[6] = 0x01u; // PS Guide
        pkt[7] = 0u;    // analog L2 == 0 -> digital fallback -> 1.0
        pkt[8] = 200u;  // analog R2
        WebHidGamepadSnapshot gp{};
        const bool ok = decode_sony_webhid_gamepad(true, 0x01, pkt.data(), pkt.size(), gp);
        CHECK(ok && gp.rx > 0.99f && gp.ry > 0.99f && gp.lt > 0.99f && gp.rt > 0.75f &&
              (gp.buttons & kWebHidBtnEast) != 0 && (gp.buttons & kWebHidBtnDpadLeft) != 0 &&
              (gp.buttons & kWebHidBtnRightShoulder) != 0 && (gp.buttons & kWebHidBtnBack) != 0 &&
              (gp.buttons & kWebHidBtnRightStick) != 0 && (gp.buttons & kWebHidBtnGuide) != 0,
              "DualSense BT simple (0x01) WebHID report and digital trigger fallback decode accurately");
    }

    // DualShock 4 USB (0x01) and Bluetooth (0x11)
    auto check_ds4 = [](uint8_t report_id, size_t len, size_t base) -> bool {
        std::vector<uint8_t> pkt(len, 0u);
        if (report_id == 0x11) pkt[0] = 0x80u; // HID data flag on BT report 0x11
        pkt[base + 0] = 0u;   // LX = -1.0
        pkt[base + 1] = 255u; // LY = -1.0
        pkt[base + 2] = 255u; // RX = +1.0
        pkt[base + 3] = 0u;   // RY = +1.0
        pkt[base + 4] = 0x90u | 0x00u; // West (Square) + North (Triangle) + Dpad Up
        pkt[base + 5] = 0x20u; // Options (Start)
        pkt[base + 7] = 255u;  // L2
        pkt[base + 8] = 128u;  // R2
        WebHidGamepadSnapshot gp{};
        if (!decode_sony_webhid_gamepad(false, report_id, pkt.data(), pkt.size(), gp)) return false;
        return gp.lx < -0.99f && gp.ly < -0.99f && gp.rx > 0.99f && gp.ry > 0.99f &&
               gp.lt > 0.99f && gp.rt > 0.49f && gp.rt < 0.52f &&
               (gp.buttons & kWebHidBtnWest) != 0 &&
               (gp.buttons & kWebHidBtnNorth) != 0 &&
               (gp.buttons & kWebHidBtnDpadUp) != 0 &&
               (gp.buttons & kWebHidBtnStart) != 0;
    };
    CHECK(check_ds4(0x01, 63, 0) && check_ds4(0x11, 77, 2),
          "DualShock 4 USB (0x01) and Bluetooth (0x11) WebHID reports decode sticks, triggers, D-pad, and buttons");
}

static void test_pogo_action_integration(const sb::GymMap& gym, sb::PhysicsWorld& physics) {
    (void)gym;
    const sb::TeleportPoint hub = sb::GymMap::get_teleport(sb::TeleportId::HubSpawn);
    physics.teleport_player(hub.position);

    sb::PogoMode pogo;
    pogo.enter(physics, hub.yaw_rad);
    CHECK(pogo.active && pogo.posts.size() == 11, "Pogo Action enters with 6 ground posts + 5 lanterns");

    const float dt = 1.0f / 60.0f;
    sb::PogoFrameInput idle{};
    for (int i = 0; i < 30; ++i) pogo.step(physics, idle, dt);
    CHECK(pogo.on_floor, "Pogo Action character settles on the hub floor (Jolt move-and-slide)");

    // Coordinate round trip (Y-up core <-> Z-up sandbox)
    float y[3];
    sb::pogo_to_yup({1.0f, 2.0f, 3.0f}, y);
    const sb::Vec3 z = sb::pogo_to_zup(y);
    CHECK(y[1] == 3.0f && y[2] == -2.0f && z.x == 1.0f && z.y == 2.0f && z.z == 3.0f, "Pogo Y-up <-> Z-up conversion round-trips");

    // Full-hold jump rises well above the floor
    sb::PogoFrameInput jump{};
    jump.held = PA_BTN_JUMP;
    for (int i = 0; i < 40; ++i) pogo.step(physics, jump, dt);
    CHECK(pogo.peak_height > 5.0f, "Pogo Action full jump clears 5 m");
    for (int i = 0; i < 120; ++i) pogo.step(physics, idle, dt);
    CHECK(pogo.on_floor, "Pogo Action lands again");

    // An airborne attack strikes downwards: over a lantern one press gives one bounce
    const sb::PogoPost lantern = pogo.posts[7];
    physics.teleport_player(lantern.center + sb::Vec3{0.0f, 0.0f, 1.2f});
    pogo.feet     = physics.query_character_state().feet_pos;
    pogo.on_floor = false;
    pogo.state.vel[1] = -6.0f;
    sb::PogoFrameInput attack{};
    attack.held = PA_BTN_ATTACK;
    const int before = pogo.pogo_total;
    for (int i = 0; i < 4; ++i) pogo.step(physics, attack, dt);
    CHECK(pogo.pogo_total - before == 1 && pogo.state.vel[1] > 15.0f, "Pogo Action airborne attack on a lantern pogos upward");

    // Camera stays finite and behind the character
    sb::Vec3 eye{}, r{}, u{}, f{};
    float fovy = 0.0f;
    pogo.camera(physics, eye, r, u, f, fovy);
    CHECK(std::isfinite(eye.x) && std::isfinite(f.z) && fovy > 80.0f && fovy < 100.0f, "Pogo Action orbit camera pose");

    // Quirk mask persistence helpers
    pogo.set_preset(PA_PRESET_FIXED);
    CHECK(pogo.quirk_mask() == 0 && pogo.params.dash_exit_speed == 15.5f,
          "Pogo Fixed preset clears quirks and preserves the exit cap");
    physics.teleport_player(hub.position);
    pogo.enter(physics, hub.yaw_rad);
    sb::PogoFrameInput dash{};
    dash.held = PA_BTN_DASH;
    pogo.step(physics, dash, dt * 0.5f);
    pogo.step(physics, idle, dt * 0.5f);
    CHECK(pogo.state.dashing, "A dash tap shorter than one tick survives until the next tick");
    pogo.apply_quirk_mask(255);
    CHECK(pogo.quirk_mask() == 255 && pogo.params.stick_look_deg == 2.5f, "Pogo quirk mask restores the prototype quirks");
    pogo.active = false;
    physics.teleport_player(hub.position);
}

static void test_pogo_touch() {
    for (auto preset : {sb::TouchFpsPreset::TwoThumb, sb::TouchFpsPreset::Claw}) {
        sb::TouchInputAdapter t{};
        t.set_viewport(1280, 720);
        t.set_fps_preset(preset);
        t.set_dash_available(false);
        t.set_release_to_fire_weapon(true);
        t.set_one_tap_ads_fire(true);
        auto press = [&](tc_action_t action, const char* label) {
            const auto& layout = t.ctx().eff;
            for (int i = 0; i < layout.num_buttons; ++i) {
                const auto& b = layout.buttons[i];
                if (b.action == action && b.enabled && std::strcmp(b.label, label) == 0)
                    return t.on_finger_down(100 + i, b.pos[0], b.pos[1]);
            }
            return false;
        };
        constexpr float dt = 1.0f / 60;
        CHECK(press(TC_ACTION_MODE_SWITCH, "Pogo") && t.sample_and_consume(dt).toggle_mode_pressed,
              "Touch offers Pogo even without FPV");
        t.set_pogo_mode(true, false);
        CHECK(press(TC_ACTION_FIRE, "Attack") && press(sb::kTouchActionDash, "Dash"),
              "Pogo attack and dash available independently of FPS settings");
        auto frame = t.sample_and_consume(dt);
        CHECK(frame.fire_held && frame.dash_pressed && !frame.ads_pressed, "Attack never triggers Combo");
        t.clear_all();
        CHECK(press(TC_ACTION_ALT_FIRE, "Combo") && press(TC_ACTION_WEAPON_NEXT, "Lock") &&
              press(TC_ACTION_CROUCH, "Dive"), "Pogo supports simultaneous touch actions");
        frame = t.sample_and_consume(dt);
        CHECK(frame.ads_pressed && frame.lock_held && frame.crouch_held && !frame.weapon_next_pressed,
              "Pogo lock leaves weapon unchanged");
        t.set_pogo_mode(true, true);
        CHECK(press(TC_ACTION_MODE_SWITCH, "FPV"), "FPV stays reachable after Pogo when available");
        t.set_pogo_mode(false, false);
        CHECK(t.active_finger_count() == 0 && t.release_to_fire_active(), "FPS restores weapon behavior on exit");
    }
}

// Replays touches in SDL's queue order (simulated mouse event first, then the finger event) and
// tracks the left mouse button the way ImGui sees it.
static void test_touch_menu_mouse_pairing() {
    struct Menu {
        sb::TouchScrollGestureMachine gm{};
        sb::TouchMouseGate            gate{};
        bool wanted = false, button = false;
        int  presses = 0, releases = 0;

        void set(bool down) {
            if (down == button) return;
            button = down;
            ++(down ? presses : releases);
        }
        void apply(const sb::TouchGestureActions& a) {
            if (a.mouse_down) set(true);
            if (a.mouse_up) set(false);
        }
        void down(int64_t id, float x, float y, bool first = true) {
            if (first && gate.on_press(wanted)) set(true);
            if (!wanted) apply(gm.on_down(id, x, y, true, false, 1.0f));
        }
        void move(int64_t id, float x, float y) {
            if (!wanted) apply(gm.on_motion(id, x, y));
            apply(gm.tick(1.0f / 60.0f));
        }
        void up(int64_t id, float x, float y, bool first = true) {
            if (first && gate.on_release()) set(false);
            if (!wanted) apply(gm.on_up(id, x, y));
        }
        void idle(int frames) { while (frames-- > 0) apply(gm.tick(1.0f / 60.0f)); }
        void swipe() {
            down(1, 200.0f, 300.0f);
            for (int i = 1; i <= 8; ++i) move(1, 200.0f, 300.0f - 15.0f * static_cast<float>(i));
            up(1, 200.0f, 180.0f);
            idle(240);
        }
        bool counts(int p, int r) const { return !button && presses == p && releases == r; }
    };

    Menu m;
    m.swipe();
    const bool swipe_silent = m.counts(0, 0);
    m.down(1, 200.0f, 300.0f);
    m.up(1, 200.0f, 300.0f);
    CHECK(swipe_silent && m.counts(1, 1), "First tap after a menu scroll swipe presses and releases exactly once");

    Menu s;
    s.swipe();
    s.swipe();
    s.swipe();
    s.down(1, 200.0f, 300.0f);
    s.move(1, 240.0f, 300.0f);
    const bool dragging = s.button;
    s.down(2, 300.0f, 200.0f, false); // second finger: SDL simulates no mouse for it
    s.up(2, 300.0f, 200.0f, false);
    const bool still_dragging = s.button;
    s.up(1, 260.0f, 300.0f);
    CHECK(dragging && still_dragging && s.counts(1, 1),
          "Slider drag after repeated swipes holds one press through a second finger");

    // The owner may change while the finger is down (menu opens, layout editor closes on tap)
    Menu o;
    o.wanted = true;
    o.down(1, 50.0f, 20.0f);
    o.wanted = false;
    const bool pressed = o.button;
    o.up(1, 50.0f, 20.0f);
    const bool forwarded_ok = pressed && o.counts(1, 1);
    o.down(1, 50.0f, 20.0f);
    o.apply(o.gm.reset());
    o.wanted = true;
    o.up(1, 50.0f, 20.0f);
    CHECK(forwarded_ok && o.counts(1, 1) && !o.gate.forwarding(),
          "Simulated touch mouse release always follows its own press when the owner changes");
}

static void test_imgui_touch_ergonomics() {
    // 1. Style spec invariants: generous touch targets & guaranteed scrollbar clearance
    {
        const sb::TouchUiStyleSpec desk  = sb::make_touch_ui_style_spec(false);
        const sb::TouchUiStyleSpec touch = sb::make_touch_ui_style_spec(true);
        CHECK(touch.frame_padding_y > desk.frame_padding_y &&
              touch.item_spacing_y > desk.item_spacing_y &&
              touch.grab_min_size >= 24.0f &&
              touch.scrollbar_size >= 18.0f && touch.scrollbar_size <= 28.0f &&
              touch.window_padding_x >= touch.touch_extra_padding_x + 8.0f &&
              touch.min_tab_height >= 36.0f &&
              touch.windows_move_from_titlebar_only &&
              !desk.windows_move_from_titlebar_only &&
              desk.touch_extra_padding_x == 0.0f,
              "Touch ImGui style spec guarantees generous hit targets, large slider grabs, and scrollbar clearance");
    }

    // 2. Wrapping multi-row tab layout: zero overflow, zero overlap, handles 9-11+ tabs across widths
    {
        const float widths[] = {84, 112, 114, 92, 98, 80, 108, 106, 128, 90, 124};
        constexpr int kCount = static_cast<int>(sizeof(widths) / sizeof(widths[0]));
        bool all_widths_ok = true;
        for (float avail : {300.0f, 460.0f, 540.0f, 800.0f}) {
            const sb::WrappingTabLayout lay = sb::compute_wrapping_tab_layout(widths, kCount, avail, 8.0f);
            if (static_cast<int>(lay.items.size()) != kCount || lay.row_count < 2) {
                all_widths_ok = false;
            }
            for (int i = 0; i < kCount; ++i) {
                const auto& p = lay.items[static_cast<size_t>(i)];
                if (p.x < -0.01f || (p.x + p.width) > (avail + 0.6f)) {
                    all_widths_ok = false;
                }
                if (i > 0) {
                    const auto& prev = lay.items[static_cast<size_t>(i - 1)];
                    if (p.row == prev.row && p.x < prev.x + prev.width + 7.5f) {
                        all_widths_ok = false;
                    }
                }
            }
        }
        // Single tab wider than a tiny viewport clamps cleanly to avail_width
        const float huge[1] = {420.0f};
        const sb::WrappingTabLayout tiny = sb::compute_wrapping_tab_layout(huge, 1, 200.0f, 8.0f);
        CHECK(all_widths_ok && tiny.row_count == 1 && tiny.items.size() == 1 &&
              std::fabs(tiny.items[0].width - 200.0f) < 0.1f,
              "Wrapping tab layout reflows 11 tabs cleanly across rows with zero overflow or overlap");
    }

    // 3. TouchScrollGestureMachine: tap defers MouseDown until lift and clears hover cleanly
    {
        sb::TouchScrollGestureMachine gm{};
        const auto d = gm.on_down(1, 200.0f, 300.0f, true, false, 1.0f);
        const auto m = gm.on_motion(1, 203.0f, 304.0f); // within 10dp slop
        const auto u = gm.on_up(1, 203.0f, 304.0f);
        CHECK(!d.mouse_down && !d.move_pos1 && !m.mouse_down && std::fabs(m.scroll_delta_y) < 1e-5f &&
              u.move_pos1 && u.mouse_down && u.mouse_up && u.clear_hover &&
              gm.phase() == sb::TouchGesturePhase::Idle,
              "Touch tap inside scrollable window never pre-snaps sliders and clears hover after release");
    }

    // 4. Vertical scroll swipe: never hijacks sliders, ignores horizontal wobble, coasts & arrests on tap
    {
        sb::TouchScrollGestureMachine gm{};
        gm.on_down(2, 220.0f, 400.0f, true, false, 1.0f);
        const auto m1 = gm.on_motion(2, 223.0f, 370.0f); // -30px up -> +30px scroll down
        gm.tick(1.0f / 60.0f);
        const auto m2 = gm.on_motion(2, 260.0f, 330.0f); // horizontal wobble + -40px up -> stays scrolling
        gm.tick(1.0f / 60.0f);
        const auto u = gm.on_up(2, 260.0f, 330.0f);
        const bool coasting_started = gm.is_coasting() && gm.scroll_velocity_y() > 500.0f;
        const auto c1 = gm.tick(1.0f / 60.0f);
        // Tap while coasting fast arrests scroll without clicking a widget underneath
        const auto arrest_d = gm.on_down(3, 220.0f, 330.0f, true, false, 1.0f);
        const auto arrest_u = gm.on_up(3, 220.0f, 330.0f);
        CHECK(!m1.mouse_down && m1.scroll_delta_y > 29.0f && m1.clear_hover &&
              !m2.mouse_down && m2.scroll_delta_y > 39.0f &&
              !u.mouse_down && !u.mouse_up && u.clear_hover &&
              coasting_started && c1.scroll_delta_y > 5.0f &&
              !gm.is_coasting() && !arrest_d.mouse_down && !arrest_u.mouse_down && !arrest_u.mouse_up,
              "Vertical swipe scrolls without snapping sliders, coasts smoothly, and fast-coast tap arrests without clicking");
    }

    // 5. Pausing before lifting during vertical scroll kills kinetic fling
    {
        sb::TouchScrollGestureMachine gm{};
        gm.on_down(4, 200.0f, 400.0f, true, false, 1.0f);
        gm.on_motion(4, 200.0f, 350.0f);
        gm.tick(1.0f / 60.0f);
        for (int i = 0; i < 20; ++i) gm.tick(1.0f / 60.0f); // hold stationary ~0.33s
        gm.on_up(4, 200.0f, 350.0f);
        CHECK(!gm.is_coasting(), "Pausing finger before lift cancels kinetic scroll fling");
    }

    // 6. Horizontal drag on slider locks to WidgetDrag and never scrolls vertically
    {
        sb::TouchScrollGestureMachine gm{};
        gm.on_down(5, 150.0f, 260.0f, true, false, 1.0f);
        const auto m1 = gm.on_motion(5, 175.0f, 262.0f); // horizontal wins -> WidgetDrag
        const auto m2 = gm.on_motion(5, 195.0f, 310.0f); // big vertical drift while scrubbing -> still WidgetDrag
        const auto u  = gm.on_up(5, 195.0f, 310.0f);
        CHECK(m1.move_pos1 && m1.mouse_down && m1.move_pos2 && std::fabs(m1.scroll_delta_y) < 1e-5f &&
              m2.move_pos1 && !m2.mouse_down && std::fabs(m2.scroll_delta_y) < 1e-5f &&
              u.mouse_up && u.clear_hover && !gm.is_coasting(),
              "Horizontal drag locks onto slider widget and ignores vertical finger drift");
    }

    // 7. Hold-commit & immediate scrollbar drag & cancel safety
    {
        sb::TouchScrollGestureMachine gm{};
        gm.on_down(6, 120.0f, 220.0f, true, false, 1.0f);
        sb::TouchGestureActions commit{};
        for (int i = 0; i < 15; ++i) {
            const auto t = gm.tick(1.0f / 60.0f);
            if (t.mouse_down) commit = t;
        }
        const auto cancel_act = gm.on_cancel(6);
        const auto imm_d = gm.on_down(7, 480.0f, 200.0f, true, true, 1.0f);
        const auto imm_u = gm.on_up(7, 480.0f, 260.0f);
        CHECK(commit.mouse_down && cancel_act.mouse_up && cancel_act.clear_hover &&
              imm_d.mouse_down && imm_u.mouse_up && imm_u.clear_hover,
              "Hold-commit, immediate scrollbar/titlebar drag, and finger cancel never leave stuck buttons");
    }
}

static void test_keyboard_layout_esdf_bindings_and_settings() {
    sb::ControlBindings b{};
    CHECK(!b.is_esdf() && b.keyboard_layout == sb::KeyboardLayout::Wasd &&
          b.move_forward == 26 && b.move_left == 4 && b.move_back == 22 && b.move_right == 7 &&
          b.crouch == 224 && b.crouch_alt == 6 && b.grapple == 20 && b.grapple_alt == 9 &&
          b.quick_reset == 21 && b.slowmo_toggle == 23 && b.bookmark_save == 13 && b.throw_key() == 10,
          "ControlBindings defaults preserve WASD + Left Ctrl/C crouch");

    // Custom controller / wheel preferences survive switching keyboard layouts
    b.pad_jump       = 3;
    b.wheel_up       = sb::WheelAction::Grapple;
    b.mouse4_grapple = false;

    b.apply_keyboard_layout(sb::KeyboardLayout::Esdf);
    CHECK(b.is_esdf() &&
          b.move_forward == 8 && b.move_left == 22 && b.move_back == 7 && b.move_right == 9 &&
          b.jump == 44 && b.sprint == 225 &&
          b.crouch == 29 && b.crouch_alt == 6 &&
          b.grapple == 26 && b.grapple_alt == 5 &&
          b.ledge_boost == 25 && b.quick_reset == 23 && b.slowmo_toggle == 28 && b.bookmark_save == 13 && b.throw_key() == 10,
          "ESDF layout sets E/S/D/F move, Z as Ctrl crouch, C crouch alt, and right-shifted non-colliding actions");
    CHECK(b.pad_jump == 3 && b.wheel_up == sb::WheelAction::Grapple && !b.mouse4_grapple,
          "Switching to ESDF preserves gamepad, wheel, and side-button bindings");

    // Verify all 14 ESDF keyboard scancodes and the throw key are strictly distinct (zero double-bound actions)
    const int esdf_keys[] = {
        b.move_forward, b.move_back, b.move_left, b.move_right,
        b.jump, b.crouch, b.crouch_alt, b.sprint,
        b.grapple, b.grapple_alt, b.ledge_boost,
        b.quick_reset, b.slowmo_toggle, b.bookmark_save, b.throw_key(),
    };
    bool unique = true;
    for (size_t i = 0; i < sizeof(esdf_keys) / sizeof(esdf_keys[0]); ++i) {
        for (size_t j = i + 1; j < sizeof(esdf_keys) / sizeof(esdf_keys[0]); ++j) {
            if (esdf_keys[i] == esdf_keys[j]) unique = false;
        }
    }
    CHECK(unique, "ESDF preset has zero duplicate keyboard bindings");
    CHECK(std::strcmp(sb::wheel_action_name(sb::WheelAction::ForwardTapStrafe, false), "Tap-Strafe (W)") == 0 &&
          std::strcmp(sb::wheel_action_name(sb::WheelAction::ForwardTapStrafe, true),  "Tap-Strafe (E)") == 0,
          "Wheel tap-strafe label follows active WASD vs ESDF forward key");

    // INI serialization & deserialization round-trip preserves ESDF layout & bindings
    sb::SandboxSettings s{};
    s.bindings = b;
    const std::string ini = sb::serialize_sandbox_settings_ini(s);
    sb::SandboxSettings loaded{};
    const bool ok = sb::deserialize_sandbox_settings_ini(ini, loaded);
    CHECK(ok && loaded.bindings.is_esdf() &&
          loaded.bindings.move_forward == 8 && loaded.bindings.move_left == 22 &&
          loaded.bindings.move_back == 7 && loaded.bindings.move_right == 9 &&
          loaded.bindings.crouch == 29 && loaded.bindings.crouch_alt == 6 &&
          loaded.bindings.grapple == 26 && loaded.bindings.grapple_alt == 5 &&
          loaded.bindings.quick_reset == 23 && loaded.bindings.slowmo_toggle == 28 &&
          loaded.bindings.bookmark_save == 13,
          "SandboxSettings INI round-trips ESDF keyboard layout and bindings");

    // Switching back to WASD restores WASD keys while preserving pad/wheel
    b.apply_keyboard_layout(sb::KeyboardLayout::Wasd);
    CHECK(!b.is_esdf() && b.move_forward == 26 && b.crouch == 224 && b.crouch_alt == 6 &&
          b.grapple == 20 && b.grapple_alt == 9 && b.quick_reset == 21 &&
          b.pad_jump == 3 && b.wheel_up == sb::WheelAction::Grapple,
          "Switching back to WASD restores WASD keys without clobbering pad/wheel bindings");
}

int main(int argc, char** argv) {
    std::printf("=== Portable Mods Testing Sandbox — Headless Smoke Suite ===\n");
    const sb::GymMap gym = sb::GymMap::build();
    sb::PhysicsWorld physics{};
    const bool phys_ok = physics.init(gym.static_mesh, sb::GymMap::get_teleport(sb::TeleportId::HubSpawn).position);
    CHECK(phys_ok, "Jolt PhysicsWorld initializes with Testing Gym static MeshShape");

    if (argc == 2 && std::strcmp(argv[1], "--pogo-only") == 0) {
        test_pogo_touch();
        if (phys_ok) test_pogo_action_integration(gym, physics);
        physics.shutdown();
        std::printf("Pogo: %d passed, %d failed\n", g_pass, g_fail);
        return g_fail == 0 ? 0 : 1;
    }
    test_pogo_touch();
    if (phys_ok) {
        test_gym_and_jolt_physics(gym, physics);
        test_quake_movement_integration(gym, physics);
        test_pogo_action_integration(gym, physics);
    }
    test_input_latch_and_fpv_gamepad_mapper();
    test_imgui_touch_ergonomics();
    test_touch_menu_mouse_pairing();
    test_weapon_fire_and_audio_synth();
    test_sandbox_wa_defaults_menu_bypass_and_settings();
    test_keyboard_layout_esdf_bindings_and_settings();
    test_android_gles3_shaders_sensors_and_touch();
    test_web_gyro_orientations_and_webhid_reports();
    test_weighty_aim_and_free_aim_composition();
    test_range_strafe_dummy();
    test_range_drills();
    test_range_weapons_ads_and_mouse();
    test_range_discs_and_bolt_cycle(gym, phys_ok ? &physics : nullptr);
    if (phys_ok) {
        test_advanced_trainer(gym, physics);
        test_duel_arena(gym, physics);
    }
#if !defined(SB_WITH_FPV) || SB_WITH_FPV
    test_libfpv_integration(gym);
#endif

    physics.shutdown();
    std::printf("=== Summary: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
