// Focused headless exercise of the actual grapple input, target and movement paths.
#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>

namespace {
using namespace sb;
int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

void exercise(SandboxApp& a, int fps, bool pilot) {
    const float dt = 1.0f / fps;
    auto run = [&](float seconds, bool fire = false) {
        InputFrame in{};
        in.grapple_pressed = in.grapple_held = fire;
        for (int i = 0; i < std::lround(seconds * fps); ++i) {
            a.step_frame(in, dt);
            in.grapple_pressed = false;
        }
    };
    auto aim = [&](Vec3 point) {
        const Vec3 d = point - a.eye_position();
        a.cam_yaw_rad = -std::atan2(d.x, d.y);
        a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
    };
    a.reset_all_defaults();
    a.set_qm_preset(pilot ? QM_PRESET_TITANFALL2 : QM_PRESET_APEX_LEGENDS);
    a.teleport(TeleportId::AimingRange);
    a.dummies.cfg.enabled = true;
    a.dummies.cfg.hp_enabled = true;
    a.dummies.cfg.respawn_s = 0.2f;
    a.dummies.cfg.pattern = DummyPattern::Static;
    a.dummies.row_mask = a.dummies.per_row = 1;
    a.dummies.rebuild();
    a.update_range_lane_visibility();
    run(0.3f);
    auto& dummy = a.dummies.dummies.front();
    const Vec3 before = dummy.feet_pos();
    aim(dummy.zone_aim_point(DummyZone::UpperBody));
    run(0.05f);
    check(a.gr_state.preview_target_id == dummy.life(), "aim ring on dummy");
    a.grapple_scenery_only = true;
    run(0.05f);
    check(!a.gr_state.preview_target_id, "scenery only passes dummy");
    SandboxSettings saved{};
    check(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), saved) &&
          saved.grapple_scenery_only, "saved scenery switch");
    a.grapple_scenery_only = false;
    run(0.6f, true);
    std::printf("%s %d fps, dummy pulled %.2f m, phase %s\n", pilot ? "Pilot" : "Apex", fps,
                before.y - dummy.feet_pos().y, gr_phase_name(a.gr_state.phase));
    check(a.gr_state.target_id == dummy.life() && before.y - dummy.feet_pos().y > 0.1f, "light dummy reeled");
    check(!a.aim_stats.shots_fired && !a.dummies.aggregate_stats().total_hits(), "no weapon hits");
    const int life = dummy.life();
    if (pilot) a.set_pilot_skill(PilotSkill::Stim);
    else dummy.apply_blast(dummy.hp() + 1);
    run(0.05f);
    check(!a.gr_state.target_id && !gr_is_attached(&a.gr_state), "Stim or death drops rope");
    run(2.5f);
    check(dummy.active() && (pilot ? !dummy.strayed() : dummy.life() != life) && !a.gr_state.target_id,
          "dummy returns or respawns without the hook");
    a.set_pilot_skill(PilotSkill::Grapple);

    dummy.cfg.lane_x = -14.8f;
    dummy.cfg.lane_half_width = 0.3f;
    dummy.reset();
    a.physics.teleport_player({-8, dummy.lane_center().y, 0.05f});
    run(0.2f);
    aim(dummy.zone_aim_point(DummyZone::UpperBody));
    run(0.05f);
    check(a.gr_state.preview_in_range && !a.gr_state.preview_target_id, "side wall beats dummy");

    a.teleport(TeleportId::AimingRange);
    a.dummies.cfg.enabled = false;
    a.dummies.rebuild();
    a.update_range_lane_visibility();
    // Instant hook isolates attachment from the lead needed for a moving shot.
    (pilot ? a.pilot_gr_params : a.gr_params).instant_attach = 1;
    // Stand past the firing counter so it cannot arrest a low pull.
    a.physics.teleport_player({0, 19, 0.05f});
    run(0.2f);
    const auto& box = a.gym.targets.front();
    aim(box.current_pos);
    run(0.1f, true);
    const Vec3 offset = box.current_pos - Vec3{a.gr_state.anchor_pos[0], a.gr_state.anchor_pos[1], a.gr_state.anchor_pos[2]};
    run(0.3f);
    std::printf("box %d held %d, offset drift %.3f, player %.2f, %s\n", box.id, a.gr_state.target_id,
                box.current_pos.x - a.gr_state.anchor_pos[0] - offset.x, a.qm_state.vel[1],
                gr_detach_reason_name(a.gr_state.last_detach_reason));
    check(a.gr_state.target_id == -box.id && !a.gr_state.target_moved &&
          std::fabs(box.current_pos.x - a.gr_state.anchor_pos[0] - offset.x) < 0.35f &&
          a.qm_state.vel[1] > 0, "moving box carries hook and pulls player");
    a.teleport(TeleportId::AimingRange);
    check(!a.gr_state.target_id, "teleport releases");
    (pilot ? a.pilot_gr_params : a.gr_params).instant_attach = 0;

    // Give both hooks about 85 ms of flight and fire as the near box crosses the lane centre.
    // Aim inside its leading edge so Pathfinder has a preview and the box crosses the ray in flight.
    const float distance = 0.085f * a.active_gr_params().shoot_vel_mps;
    a.physics.teleport_player({0, box.base_pos.y - distance, 0.05f});
    run(0.2f);
    const double period = 2.0 * kPi / box.move_speed;
    a.sim_time_sec = std::ceil(a.sim_time_sec / period) * period;
    a.gym.update_targets(static_cast<float>(a.sim_time_sec), 0.0f);
    const Vec3 launch = box.current_pos;
    aim(launch + Vec3{0.38f, 0, 0});
    run(1.0f / 30.0f, true);
    check(a.gr_state.phase == GR_SHOOTING && !a.gr_state.target_id, "hook flies before catching box");
    for (int i = 0; i < fps / 4 && a.gr_state.phase == GR_SHOOTING; ++i) run(dt);
    const float caught = box.current_pos.x;
    const float anchor = a.gr_state.anchor_pos[0];
    check(a.gr_state.target_id == -box.id && caught - launch.x > box.half_extents.x,
          "led hook catches box after its centre moves past the original half width");
    run(0.1f);
    const float travel = box.current_pos.x - caught;
    check(a.gr_state.target_id == -box.id && travel > 0.5f &&
          std::fabs(a.gr_state.anchor_pos[0] - anchor - travel) < 0.1f,
          "flying hook tracks the same point on the moving box");
    a.teleport(TeleportId::AimingRange);

    a.blasts.armour.on = true;
    a.blasts.armour.reset();
    for (auto& armour : a.blasts.armour.each) {
    a.blasts.armour.on = true;
    a.physics.teleport_player(armour.feet() + Vec3{0, -9, 0.05f});
    run(0.15f);
    aim(armour.feet() + Vec3{0, 0, 4});
    run(0.55f, true);
    check(a.gr_state.target_id == armour.life() && !a.gr_state.target_moved && a.qm_state.vel[1] > 0, "heavy armour pulls player");
    a.blasts.armour.on = false;
    run(0.05f);
    check(!a.gr_state.target_id, "disabled armour releases");
    }
    a.start_drill();
    check(!a.grapple_takes_targets(), "no drill targets");
    a.stop_drill();

    a.start_duel();
    for (int i = 0; i < fps * 8 && !a.duel.fighting(); ++i) a.step_frame(InputFrame{}, dt);
    check(a.duel.fighting(), "duel countdown complete");
    // Close enough for a chest shot before the live bot strafes out of the hook's path.
    const Vec3 start = a.player_char.feet_pos + Vec3{0, -4, 0};
    a.duel.debug_set_bot_state(start, 0);
    aim(a.duel.bot_zone_aim_point(DummyZone::UpperBody));
    const float hp = a.duel.bot_hp();
    // Apex may reach the bot and release before the half-second mark.
    bool reeled = false;
    for (int i = 0; i < fps / 2; ++i) {
        run(dt, i == 0);
        reeled |= a.gr_state.target_moved && a.gr_state.target_id == a.duel.bot_life() && a.duel.bot_velocity().y > 0;
    }
    check(reeled && a.duel.bot_hp() == hp, "duel bot reeled without damage");
    a.stop_duel();
    run(0.05f);
    check(!a.gr_state.target_id, "leaving duel releases");
    a.grapple_scenery_only = true;
    a.reset_titanfall();
    check(!a.grapple_scenery_only, "tab reset");
}
} // namespace

int main() {
    sb::SandboxApp app;
    app.settings_path = "grapple_target_test.ini";
    app.settings_autosave = app.adv_persist_to_disk = false;
    if (!app.init_headless()) return 1;
    app.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    app.set_gr_preset(GR_PRESET_APEX_PLAYGROUND);
    check(app.active_gr_params().solver == GR_SOLVER_R5, "Apex uses current grapple");
    app.gr_preset = GR_PRESET_CUSTOM;
    app.gr_params.pull_delay_sec = 0.31f;
    app.gr_params.hold_to_grapple = 1;
    app.grapple_enabled = false;
    sb::SandboxSettings saved{};
    check(sb::deserialize_sandbox_settings_ini(sb::serialize_sandbox_settings_ini(app.capture_settings()), saved),
          "custom profile round trip");
    app.apply_settings(saved, false);
    check(!app.grapple_enabled && app.gr_params.hold_to_grapple && app.gr_params.solver == GR_SOLVER_R5 &&
          std::fabs(app.gr_params.pull_delay_sec - 0.31f) < 1e-5f && !app.gr_params.cooldown_scale,
          "R5 custom options and opt-out survive reload");
    saved.grapple_custom_r5 = false;
    app.apply_settings(saved, false);
    check(app.gr_params.solver == GR_SOLVER_ROPE, "existing custom profile keeps rope");
    // A file from before the current Apex grapple holds the old rope's numbers beside the built-in preset
    app.grapple_enabled = true;
    app.set_gr_preset(GR_PRESET_APEX_PLAYGROUND);
    const gr_params_t fresh = app.gr_params;
    gr_params_t rope{};
    gr_params_defaults(GR_PRESET_APEX_PLAYGROUND, &rope);
    saved = app.capture_settings();
    saved.grapple_max_length_m    = rope.max_length_m;
    saved.grapple_pull_accel      = rope.pull_accel;
    saved.grapple_steer_accel     = rope.steer_accel;
    saved.grapple_break_angle_deg = rope.break_angle_deg;
    saved.grapple_pull_delay      = rope.pull_delay_sec;
    saved.grapple_swing_pull      = rope.swing_pull_scale;
    saved.grapple_hold_to_grapple = true;
    app.apply_settings(saved, false);
    check(app.gr_params.solver == GR_SOLVER_R5 && app.gr_params.max_length_m == fresh.max_length_m &&
          app.gr_params.pull_accel == fresh.pull_accel && app.gr_params.steer_accel == fresh.steer_accel &&
          app.gr_params.pull_delay_sec == fresh.pull_delay_sec && app.gr_params.hold_to_grapple,
          "an older save gets the whole current grapple and keeps the player's controls");
    // The Grapple Slingshot lesson plays on the pilot's grapple and gives the Apex one back
    app.enter_lesson(movement_lesson_index("slingshot"));
    check(app.active_gr_params().solver == GR_SOLVER_REEL && !app.lesson.results.empty() && app.lesson.results[0].good(),
          "the slingshot lesson keeps the pilot's grapple");
    app.leave_lesson();
    check(app.qm_preset == QM_PRESET_APEX_LEGENDS && app.grapple_active() && app.active_gr_params().solver == GR_SOLVER_R5 &&
          app.active_gr_params().pull_accel == fresh.pull_accel, "the Apex grapple is back after the lesson");
    for (int fps : {30, 240}) for (bool pilot : {true, false}) exercise(app, fps, pilot);
    std::printf("grapple_target_test: %d failures\n", failures);
    return failures ? 1 : 0;
}
