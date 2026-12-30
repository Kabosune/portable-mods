// SandboxApp side of the parkour mode: entering and leaving, the movement it forces, input and stepping.
#include "sandbox_app.h"
#include "parkour_movement.h"

#include <algorithm>
#include <cmath>

namespace sb {

// The player's own movement choices, put aside while parkour forces Titanfall 2.
void SandboxApp::stash_player_movement() {
    PlayerMovement& m = parkour_saved;
    m.preset           = qm_preset;
    m.params           = qm_params;
    m.speed_scale      = qm_speed_scale;
    m.grapple_enabled  = grapple_enabled;
    m.grapple_extra    = grapple_extra;
    m.pilot_grapple    = pilot_gr_params;
    m.pilot_mantle     = pilot_mantle_cfg;
    m.apex_traversal   = apex_traversal_cfg;
    m.practice         = apex_practice_mode;
    m.slowmo           = slowmo_active;
    m.original_aim     = fa_force_original_aim;
}

void SandboxApp::restore_player_movement() {
    const PlayerMovement& m = parkour_saved;
    qm_preset             = m.preset;
    qm_params             = m.params;
    qm_speed_scale        = m.speed_scale;
    grapple_enabled       = m.grapple_enabled;
    grapple_extra         = m.grapple_extra;
    pilot_gr_params       = m.pilot_grapple;
    pilot_mantle_cfg      = m.pilot_mantle;
    apex_traversal_cfg    = m.apex_traversal;
    apex_practice_mode    = m.practice;
    slowmo_active         = m.slowmo;
    fa_force_original_aim = m.original_aim;
    apply_tuning(); // grapple and mantle numbers changed in the menu during the run count from here on
}

// What a settings save must contain while parkour runs: the same keys, with the player's values.
void SandboxApp::keep_player_movement(SandboxSettings& s) const {
    const PlayerMovement& m = parkour_saved;
    s.qm_preset              = static_cast<int>(m.preset);
    s.qm_speed_scale         = m.speed_scale;
    s.grapple_enabled        = m.grapple_enabled;
    s.grapple_extra          = m.grapple_extra;
    s.pilot_grapple_recharge = m.pilot_grapple.cooldown_scale;
    s.pilot_grapple_hold     = m.pilot_grapple.hold_to_grapple != 0;
    s.apex_traversal_enabled = m.apex_traversal.enabled;
    s.apex_practice_mode     = m.practice;
    s.fa_force_original_aim  = m.original_aim;
}

// Runs every frame, so a slider moved in the Tuning Panel cannot bend a run.
void SandboxApp::force_parkour_movement() {
    qm_preset = QM_PRESET_TITANFALL2_CLASSIC; // the values the courses are planned for
    pkg_movement_params(&qm_params);
    qm_speed_scale             = 1.0f;
    pilot_mantle_cfg           = pilot_mantle_defaults(true);
    apex_traversal_cfg.enabled = false;
    apex_practice_mode         = false;
    slowmo_active              = false;
    fa_force_original_aim      = true;
    grapple_extra              = false;
    grapple_enabled            = !parkour.run.grapple_free;
    pilot_gr_params            = pilot_grapple_defaults();
    pilot_gr_params.cooldown_scale  = parkour.run.recharge(); // set here, never inherited from the sandbox default
    pilot_gr_params.hold_to_grapple = parkour_saved.pilot_grapple.hold_to_grapple;
}

void SandboxApp::enter_parkour() {
    if (parkour.active) return;
    if (web.active) toggle_web_mode();
    if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    if (pogo.active) toggle_pogo_mode();
    if (fpv_mode) toggle_fpv_mode();
    if (drill.active()) stop_drill();
    if (adv_trainer.active()) stop_adv_trainer();
    if (duel.active()) stop_duel();
    parkour_return_feet     = player_char.feet_pos;
    parkour_return_look[0]  = cam_yaw_rad;
    parkour_return_look[1]  = cam_pitch_rad;
    stash_player_movement();
    parkour.active = true;
    parkour.tuning = false;
    parkour_menu_was_open = false;
    ads_toggled_on = false;
    host_ads       = {};
    ads_amount     = 0.0f;
    touch.clear_ads_toggle();
    tracers.clear();
    technique_toasts.clear();
    physics.set_gym_solid(false);
    // A course is already there behind the menu
    parkour_restart(true);
    parkour.phase = ParkourPhase::Menu;
    ui_open       = true;
}

void SandboxApp::leave_parkour() {
    if (!parkour.active) return;
    parkour.clear(physics);
    parkour.active = false;
    parkour.tuning = false;
    parkour.phase  = ParkourPhase::Menu;
    parkour.save();
    physics.set_gym_solid(true);
    restore_player_movement();
    place_player(parkour_return_feet, parkour_return_look[0], parkour_return_look[1]);
}

void SandboxApp::place_player(Vec3 feet, float yaw, float pitch) {
    sync_player_body();
    physics.teleport_player(feet);
    sync_player_body(); // again, in case the old spot had no room for it
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    cam_yaw_rad     = yaw;
    cam_pitch_rad   = pitch;
    smoothed_eye_h  = player_char.eye_height;
    last_ground_pos = player_char.feet_pos;
    last_on_ground  = player_char.on_ground;
    sim_accumulator = 0.0;
    fa_reset_state(&fa_state);
    reset_apex_subsystems(); // also refills the grapple
}

void SandboxApp::parkour_restart(bool new_seed) {
    if (!parkour.active) return;
    if (new_seed && parkour.options.fixed_seed && parkour.phase == ParkourPhase::Menu) {
        parkour.seed_text = parkour.options.seed_text; // a run from the menu honours the typed seed
        new_seed = false;
    }
    Vec3  feet{};
    float yaw = 0.0f;
    if (!parkour.start(physics, new_seed, feet, yaw)) return;
    force_parkour_movement();
    place_player(feet, yaw, 0.0f);
    parkour_wait_release = true;
}

// Menu closed for any reason: carry on with the run, or start one when there is none.
void SandboxApp::parkour_play() {
    ui_open             = false;
    controller_ui_focus = false;
    parkour.tuning      = false;
    if (parkour.phase == ParkourPhase::Menu) parkour_restart(true);
}

void SandboxApp::step_parkour(InputFrame in, float dt, bool window_focused, bool gameplay_active, float touch_look_dx,
                              float touch_look_dy) {
    force_parkour_movement();
    if (!window_focused && parkour.phase == ParkourPhase::Running) ui_open = true; // come back to a pause, not to a fall

    if (parkour.save_dirty) {
        parkour.save_dirty = false;
        sync_persistent_storage();
    }

    // Menu open: everything stands still, the clock included
    const bool pad_back = input.is_button_held(SDL_GAMEPAD_BUTTON_EAST);
    if (ui_open) {
        if (!parkour_menu_was_open) {
            controller_ui_focus = input.has_gamepad(); // the controller drives the menu at once
        } else if (pad_back && !parkour_pad_back && !parkour.tuning && parkour.phase != ParkourPhase::Menu) {
            parkour_play();
        }
    } else if (parkour.phase == ParkourPhase::Menu || parkour_menu_was_open) {
        parkour_play();
        parkour_wait_release = true;
    }
    parkour_menu_was_open = ui_open;
    parkour_pad_back      = pad_back;

    const bool pad_retry = gameplay_active && input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    const bool pad_new   = gameplay_active && in.gp_north;
    const bool retry_edge = pad_retry && !parkour_pad_retry;
    const bool new_edge   = pad_new && !parkour_pad_new;
    parkour_pad_retry = pad_retry;
    parkour_pad_new   = pad_new;

    if (ui_open || !gameplay_active) {
        edge_latch.clear();
        sim_accumulator = 0.0;
        step_fps_aim(in, dt, false);
        return;
    }

    // One press runs again: same course on R / D-pad down / jump, a new one on N / Y / the second touch button
    const bool result_ready = parkour.has_result() && parkour.phase_sec >= kParkourResultGuardSec;
    if (new_edge && result_ready) {
        parkour_restart(true);
    } else if (result_ready && touch_controls_enabled && in.grapple_pressed && !input.has_gamepad()) {
        parkour_restart(true);
        in.grapple_pressed = in.grapple_held = false; // the button, not a grapple: the clock must wait
    } else if (retry_edge || (result_ready && in.jump_pressed)) {
        parkour_restart(false);
    }

    // The press that closed the menu or the result is not a jump
    if (parkour_wait_release) {
        if (!in.jump_held && !in.jump_pressed) parkour_wait_release = false;
        in.jump_held = in.jump_pressed = false;
    }
    // No weapons here: fire is a second grapple button
    in.grapple_held    = in.grapple_held || in.fire_held;
    in.grapple_pressed = in.grapple_pressed || in.fire_pressed;
    in.fire_held = in.fire_pressed = in.ads_held = in.touch_ads_held = false;

    if (parkour.has_result()) {
        // Past the gate the player coasts to a stop, then the world stands still
        edge_latch.clear();
        if (parkour.phase == ParkourPhase::Lost || parkour.phase_sec > 0.8f ||
            player_char.feet_pos.z < parkour.void_height(player_char.feet_pos)) {
            parkour.phase_sec += dt;
            sim_accumulator = 0.0;
            return;
        }
    }
    const bool in_control = parkour.in_run();
    step_fps_aim(in, dt, in_control || parkour.phase == ParkourPhase::Falling, touch_look_dx, touch_look_dy);
    if (!in_control) {
        InputFrame idle{};
        in = idle;
        input.release_crouch();
    }

    edge_latch.accumulate_extended(in.jump_pressed, in.crouch_pressed, in.dash_pressed, in.grapple_pressed, in.boost_pressed,
                                   false, false, false, in.tap_strafe_w_pulses, in.digital_move_press_count,
                                   in.jump_before_crouch_this_frame, in.move_forward, in.move_right);
    const double fixed_dt = 1.0 / static_cast<double>(std::clamp(physics_tick_hz, 60, 240));
    sim_accumulator = std::min(sim_accumulator + static_cast<double>(dt), fixed_dt * 8.0);
    const bool stepped = sim_accumulator + 1e-7 >= fixed_dt;
    while (sim_accumulator + 1e-7 >= fixed_dt) {
        const LatchedSubstepEdges sub = edge_latch.consume_substep();
        in.jump_pressed    = sub.jump_pressed;
        in.crouch_pressed  = sub.crouch_pressed;
        in.dash_pressed    = sub.dash_pressed;
        in.grapple_pressed = sub.grapple_pressed;
        in.boost_pressed   = sub.boost_pressed;
        step_fps_physics(in, sub, static_cast<float>(fixed_dt));
        step_movement_sounds(static_cast<float>(fixed_dt), window_focused);
        sim_accumulator = std::max(0.0, sim_accumulator - fixed_dt);
        const bool moved = std::fabs(in.move_forward) + std::fabs(in.move_right) > 0.05f || sub.jump_pressed || sub.grapple_pressed;
        if (parkour.after_tick(physics, static_cast<float>(fixed_dt), player_char.feet_pos, qm_state.horiz_speed, moved)) {
            if (parkour.phase == ParkourPhase::Finished) weapon_audio.trigger_headshot_confirm();
            if (parkour.has_result() || parkour.phase == ParkourPhase::Falling) {
                edge_latch.clear();
                sim_accumulator = 0.0;
                break;
            }
        }
    }
    if (stepped && (crouch_release || apex_traversal.is_active())) {
        touch.clear_crouch_toggle();
        if (!qm_state.sliding) input.release_crouch();
        crouch_release = false;
    }

    // Positions held by a climb or a rope are not worth shifting: wait until the player is free
    Vec3 shift{};
    if (!apex_traversal.is_active() && gr_state.phase == GR_IDLE &&
        parkour.rebase_if_far(physics, player_char.feet_pos, shift)) {
        physics.shift_player(shift * -1.0f);
        player_char = physics.query_character_state();
        for (float* p : {qm_state.pos, gr_state.prev_pos, gr_state.preview_point}) {
            p[0] -= shift.x;
            p[1] -= shift.y;
            p[2] -= shift.z;
        }
    }
}

void SandboxApp::render_parkour(Vec3& eye, Mat4& view, Mat4& proj, float aspect, unsigned framebuffer, int fb_w, int fb_h) {
    eye = eye_position();
    const CameraBasis basis = view_basis();
    view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
    proj = mat4_perspective(current_world_fovy, aspect, 0.08f, 450.0f);
    std::vector<RenderBox> marks;
    build_grapple_visuals(eye, basis, marks, grapple_beams);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    parkour_view.draw(parkour, eye, basis, current_world_fovy, aspect, marks, grapple_beams, fb_w, fb_h);
}

} // namespace sb
