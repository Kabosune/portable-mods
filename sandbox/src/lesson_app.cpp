// SandboxApp side of the movement lessons: entering and leaving, recording the demos on the real movement,
// and the player's own tries.
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {
constexpr float kRestSec  = 1.1f;  // the run goes on this long after the verdict, then the place resets
constexpr float kDemoTail = 0.95f; // the same for a demo
constexpr float kDemoMax  = 6.0f;
constexpr float kAheadSec = 0.3f;  // the ghost that shows the way
} // namespace

void SandboxApp::leave_other_modes() {
    if (web.active) toggle_web_mode();
    if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    if (pogo.active) toggle_pogo_mode();
    if (fpv_mode) toggle_fpv_mode();
    if (drill.active()) stop_drill();
    if (adv_trainer.active()) stop_adv_trainer();
    if (duel.active()) stop_duel();
}

// Runs every frame, like Parkour's
void SandboxApp::force_lesson_movement() {
    const MovementLesson& l = lesson.lesson();
    qm_preset = l.preset;
    qm_preset_defaults(l.preset, &qm_params);
    if (pilot_preset_active()) qm_params.crouch_kick = 1;
    qm_speed_scale             = 1.0f;
    pilot_mantle_cfg           = pilot_mantle_defaults();
    apex_traversal_cfg         = {};
    apex_traversal_cfg.enabled = apex_traversal_cfg.game_climb = apex_preset_active();
    apex_practice_mode         = false;
    slowmo_active              = false;
    fa_force_original_aim      = true;
    grapple_extra              = false;
    grapple_enabled            = l.grapple;
    pilot_gr_params            = pilot_grapple_defaults();
}

void SandboxApp::enter_lesson(int index) {
    if (lesson.active) leave_lesson();
    leave_parkour();
    leave_other_modes();
    lesson.kept           = capture_settings();
    parkour_return_feet    = player_char.feet_pos;
    parkour_return_look[0] = cam_yaw_rad;
    parkour_return_look[1] = cam_pitch_rad;
    lesson_grapple        = gr_state;
    lesson_stim           = stim;
    stash_player_movement();
    lesson.active   = true;
    lesson.index    = std::clamp(index, 0, movement_lesson_count() - 1);
    lesson.tries    = lesson.good_tries = 0;
    lesson.finished = false;
    lesson.rival    = 1;
    ads_toggled_on  = false;
    host_ads        = {};
    ads_amount      = 0.0f;
    touch.clear_ads_toggle();
    tracers.clear();
    move_result = {};
    force_lesson_movement();
    record_lesson_demos();
    lesson_go_to(0);
    ui_open = true;
}

void SandboxApp::leave_lesson() {
    if (!lesson.active) return;
    SDL_Log("[lesson] left");
    lesson.active = false;
    lesson.demos.clear();
    lesson.results.clear();
    lesson.attempt = {};
    restore_player_movement();
    place_player(parkour_return_feet, parkour_return_look[0], parkour_return_look[1]);
    if (lesson_grapple.phase == GR_IDLE) gr_state = lesson_grapple; // a rope is let go
    stim     = lesson_stim;
    ui_open  = false;
    controller_ui_focus = false;
}

void SandboxApp::lesson_go_to(int page) {
    lesson.page     = std::clamp(page, 0, lesson.pages() - 1);
    lesson.clip_sec = 0.0f;
    lesson.finished = false;
    SDL_Log("[lesson] %s, page %d of %d", lesson.lesson().key, lesson.page + 1, lesson.pages());
    if (lesson.trying()) {
        lesson.result     = {};
        lesson.good_tries = lesson.tries = 0;
        lesson_reset_try();
        lesson.wait_jump_up = true;
        ui_open = false;
        controller_ui_focus = false;
    } else {
        ui_open = true;
        controller_ui_focus = input.has_gamepad();
    }
}

void SandboxApp::lesson_place() {
    const MovementLesson& l = lesson.lesson();
    place_player(l.feet, l.yaw, l.pitch);
    std::copy_n(&l.vel.x, 3, qm_state.vel);
    qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
}

void SandboxApp::lesson_reset_try() {
    lesson_place();
    lesson.attempt      = {std::clamp(physics_tick_hz, 60, 240), {}};
    lesson.running      = false;
    lesson.wait_jump_up = true;
    lesson.rest_sec     = 0.0f;
}

// One step of the real movement, and what happened in it
void SandboxApp::lesson_step(const InputFrame& in, const LatchedSubstepEdges& sub, LessonRun& run) {
    const bool ground = player_char.on_ground, wall = qm_state.wall_running != 0;
    const bool window = apex_traversal.in_superglide_window(), climb = apex_traversal.is_wall_climbing();
    LessonTick t;
    t.yaw    = cam_yaw_rad;
    t.pitch  = cam_pitch_rad;
    step_fps_physics(in, sub, 1.0f / static_cast<float>(run.hz));
    t.feet   = player_char.feet_pos;
    t.vel    = {qm_state.vel[0], qm_state.vel[1], qm_state.vel[2]};
    t.eye_h  = smoothed_eye_h;
    t.roll   = qm_state.view_roll_deg * pilot_camera_tilt * kDegToRad;
    t.down[0] = in.jump_held;
    t.down[1] = in.crouch_held;
    t.down[2] = in.grapple_held;
    t.down[3] = in.move_forward > 0.1f || sub.tap_strafe_w_pulse;
    t.on_ground = player_char.on_ground;
    t.wall   = qm_state.wall_running != 0;
    t.low    = qm_state.sliding != 0 || player_char.crouching;
    t.wall_normal[0] = qm_state.wall_normal[0];
    t.wall_normal[1] = qm_state.wall_normal[1];
    const auto mark = [&](bool on, uint32_t e) { if (on) t.events |= e; };
    mark(sub.jump_pressed, LE_JUMP_KEY);
    mark(sub.crouch_pressed, LE_CROUCH_KEY);
    mark(!ground && t.on_ground, LE_LAND);
    mark(sub.grapple_pressed, LE_GRAPPLE_KEY);
    const bool pushed = !in.analog_move_active && t.down[3] && !run.ticks.empty() && !run.ticks.back().down[3]; // a touch stick
    mark(sub.tap_strafe_w_pulse || sub.digital_move_press || pushed, LE_FORWARD_KEY);
    if (grapple_active()) {
        t.rope = gr_is_attached(&gr_state) != 0;
        t.hook = {gr_state.hook_pos[0], gr_state.hook_pos[1], gr_state.hook_pos[2]};
        mark(gr_state.just_attached != 0, LE_HOOK);
        mark(gr_state.just_detached != 0, LE_UNHOOK);
    }
    if (apex_preset_active()) {
        const TraversalTechnique did = last_traversal_result.technique;
        mark(!window && apex_traversal.in_superglide_window(), LE_MANTLE);
        mark(did == TraversalTechnique::MantleJump, LE_MANTLE_JUMP);
        mark(did == TraversalTechnique::Superglide, LE_SUPERGLIDE);
        mark(!climb && apex_traversal.is_wall_climbing(), LE_WALL);
        if (apex_traversal.is_climbing()) {
            t.wall           = true;
            t.wall_normal[0] = apex_traversal.wall_normal().x;
            t.wall_normal[1] = apex_traversal.wall_normal().y;
        }
    }
    if (qm_stepped_) {
        mark(qm_state.jumped != 0, LE_JUMP);
        mark(qm_state.air_jumped != 0, LE_AIR_JUMP);
        mark(qm_state.tap_strafed != 0, LE_LURCH);
        mark(qm_state.wall_run_started != 0, LE_WALL);
        mark(qm_state.slide_started != 0, LE_SLIDE);
        mark(qm_state.wall_jumped != 0 || qm_state.wall_bounced != 0, LE_WALL_JUMP);
        mark(qm_state.crouch_kicked != 0, LE_CROUCH_KICK);
        mark((wall || qm_state.wall_run_started) && !t.wall && !qm_state.wall_jumped, LE_WALL_LOST);
    }
    run.ticks.push_back(t);
}

// The demos are not films: every clip is played on the real movement, here and now
void SandboxApp::record_lesson_demos() {
    const MovementLesson& l = lesson.lesson();
    lesson.demos.clear();
    lesson.results.clear();
    for (int c = 0; c < l.clip_count; ++c) {
        LessonRun run{std::clamp(physics_tick_hz, 60, 240), {}};
        LessonVerdict v;
        lesson_place();
        LessonInput before;
        int end = static_cast<int>(kDemoMax * static_cast<float>(run.hz));
        for (int i = 0; i < end; ++i) {
            LessonInput now;
            l.clips[c].play(run, now);
            if (i < run.hz / 10) now.jump = true; // the take-off
            cam_yaw_rad   = l.yaw + now.yaw;
            cam_pitch_rad = now.pitch;
            InputFrame in{};
            in.move_forward = now.forward;
            in.move_right   = now.right;
            in.jump_held    = now.jump;
            in.crouch_held  = now.crouch;
            in.grapple_held = now.grapple;
            in.sprint_held  = now.forward > 0.1f && !now.crouch;
            LatchedSubstepEdges sub{};
            sub.jump_pressed   = now.jump && !before.jump;
            sub.crouch_pressed = now.crouch && !before.crouch;
            sub.grapple_pressed = now.grapple && !before.grapple;
            sub.digital_move_press = now.forward > 0.5f && before.forward <= 0.5f;
            before = now;
            lesson_step(in, sub, run);
            if (!v.done) {
                v = l.judge(run);
                if (v.done) end = std::min(end, i + 1 + static_cast<int>(kDemoTail * static_cast<float>(run.hz)));
            }
        }
        lesson.demos.push_back(std::move(run));
        lesson.results.push_back(std::move(v));
    }
    technique_toasts.clear();
    timing_log.clear();
    timing_toast = {};
    lesson_place();
}

void SandboxApp::step_lesson(InputFrame in, float dt, bool window_focused, bool gameplay_active, float touch_look_dx,
                             float touch_look_dy) {
    force_lesson_movement();
    LessonMode& m = lesson;
    if (touch_controls_enabled) m.device = 2;
    else if (in.gp_south || in.gp_east || in.analog_move_active || last_look_stick_mag > 0.3f) m.device = 1;
    else if (!input.has_gamepad() || in.digital_move_press_count > 0 || std::fabs(in.mouse_dx) + std::fabs(in.mouse_dy) > 2.0f) m.device = 0;

    if (!m.trying()) {
        edge_latch.clear();
        sim_accumulator = 0.0;
        step_fps_aim(in, dt, false);
        if (!ui_open) leave_lesson(); // the menu key
        else m.clip_sec = std::min(m.clip_sec + dt * m.play_rate(), m.clip_length());
        return;
    }
    if (!window_focused) ui_open = true;
    if (ui_open || !gameplay_active) {
        if (ui_open && !lesson_menu_was_open) controller_ui_focus = input.has_gamepad();
        lesson_menu_was_open = ui_open;
        edge_latch.clear();
        sim_accumulator = 0.0;
        m.wait_jump_up  = true;
        step_fps_aim(in, dt, false);
        return;
    }
    lesson_menu_was_open = false;
    m.finished = false;

    in.fire_held = in.fire_pressed = in.ads_held = in.touch_ads_held = false;
    step_fps_aim(in, dt, true, touch_look_dx, touch_look_dy);

    m.keys_down[0] = in.jump_held;
    m.keys_down[1] = in.crouch_held;
    m.keys_down[2] = in.grapple_held;
    m.keys_down[3] = in.move_forward > 0.1f;
    if (m.wait_jump_up) { // the press that closed the menu, or one left from the last try
        if (!in.jump_held && !in.jump_pressed) m.wait_jump_up = false;
        in.jump_held = in.jump_pressed = false;
    }
    if (!m.running) {
        edge_latch.clear();
        sim_accumulator = 0.0;
        if (!in.jump_pressed) return;
        m.running         = true;
        m.result          = {};
        in.crouch_pressed = false;
        movement.reset();
    }
    if (!m.lesson().own_move && std::fabs(in.move_forward) + std::fabs(in.move_right) < 0.05f) in.move_forward = 1.0f; // the keys to learn are others

    int move_presses = in.digital_move_press_count;
    if (!controller_lurch) move_stick_press = {};
    else if (qm_stick_press_step(&move_stick_press, in.left_stick_x, in.left_stick_y, dt) && in.analog_move_active) ++move_presses;
    edge_latch.accumulate_extended(in.jump_pressed, in.crouch_pressed, false, in.grapple_pressed, false, false, false, false,
                                   in.tap_strafe_w_pulses, move_presses, in.jump_before_crouch_this_frame,
                                   in.move_forward, in.move_right);
    const double fixed_dt = 1.0 / static_cast<double>(m.attempt.hz);
    sim_accumulator = std::min(sim_accumulator + static_cast<double>(dt * m.practice_speed), fixed_dt * 24.0);
    bool stepped = false;
    while (sim_accumulator + 1e-7 >= fixed_dt) {
        const LatchedSubstepEdges sub = edge_latch.consume_substep();
        // Always sprinting, until crouch: a crouch in the same frame as the jump before it counts one step later
        const bool ducked = sub.crouch_pressed || (!m.attempt.ticks.empty() && m.attempt.ticks.back().down[1] && in.crouch_held);
        in.sprint_held = in.move_forward > 0.1f && !ducked;
        lesson_step(in, sub, m.attempt);
        step_movement_sounds(static_cast<float>(fixed_dt), window_focused);
        sim_accumulator = std::max(0.0, sim_accumulator - fixed_dt);
        stepped = true;
        if (m.result.done) continue;
        m.result = m.lesson().judge(m.attempt);
        if (!m.result.done) continue;
        ++m.tries;
        SDL_Log("[lesson] try %d: %s %s %.1f -> %.1f m/s", m.tries, m.result.good() ? "good." : "not yet.", m.result.text.c_str(), m.result.before, m.result.after);
        if (m.result.good()) {
            ++m.good_tries;
            weapon_audio.trigger_hit_confirm();
        }
    }
    if (stepped && (crouch_release || apex_traversal.is_active())) {
        touch.clear_crouch_toggle();
        if (!qm_state.sliding) input.release_crouch();
        crouch_release = false;
    }
    if (!m.result.done) return;
    m.rest_sec += dt * std::max(0.5f, m.practice_speed);
    if (m.rest_sec < kRestSec) return;
    const bool finish = m.good_tries == kLessonGoodTries && m.result.good();
    lesson_reset_try();
    input.release_crouch();
    if (finish) {
        m.done_bits |= 1 << m.index;
        m.finished = true;
        SDL_Log("[lesson] finished");
        ui_open    = true;
    }
}

// What a settings save must contain during a lesson: the player's own, and the lessons' few
void SandboxApp::keep_lesson_settings(SandboxSettings& s) const {
    const bool full = s.fullscreen;
    if (lesson.active) {
        s = lesson.kept;
        s.fullscreen = full;
    }
    s.lesson_clip_speed     = lesson.clip_speed;
    s.lesson_practice_speed = lesson.practice_speed;
    s.lesson_ghost          = lesson.ghost;
    s.lessons_done          = lesson.done_bits;
}

void SandboxApp::render_lesson(Vec3& eye, Mat4& view, Mat4& proj, float aspect, unsigned framebuffer, int fb_w, int fb_h) {
    LessonMode& m = lesson;
    const MovementLesson& l = m.lesson();
    static constexpr Vec3 kGood{0.62f, 0.97f, 1.0f}, kBad{1.0f, 0.62f, 0.25f};
    lesson_ghosts.vertices.clear();
    lesson_ghosts.indices.clear();
    std::vector<OrientedBeam> ropes;
    const auto rope = [&](Vec3 from, const LessonTick& t, Vec3 color, float thick) {
        if (t.rope) ropes.push_back({from, t.hook, thick, color, 0.92f});
    };
    const auto ghost = [&](const LessonRun& run, float sec, Vec3 offset, Vec3 color) {
        const LessonTick t = run.at(sec);
        add_lesson_ghost(lesson_ghosts, t, length(t.feet - l.feet), offset, color);
        rope(t.feet + offset + Vec3{0.0f, 0.0f, 0.75f * t.eye_h}, t, color, 0.024f);
        return t.feet + offset;
    };
    CameraBasis basis = view_basis();
    if (m.trying()) {
        const LessonRun& run = m.attempt;
        const float now = run.length_sec() - 1.0f / static_cast<float>(run.hz) + static_cast<float>(sim_accumulator);
        eye = eye_position();
        if (m.running && run.ticks.size() > 1) { // slow practice has fewer steps than frames
            const LessonTick t = run.at(now - 1.0f / static_cast<float>(run.hz));
            eye = t.feet + Vec3{0.0f, 0.0f, t.eye_h};
        }
        if (m.ghost != static_cast<int>(LessonGhost::Off) && m.running) {
            const float at = std::max(0.0f, now) + (m.ghost == static_cast<int>(LessonGhost::Ahead) ? kAheadSec : 0.0f);
            if (at < m.demos[0].length_sec() && length(m.demos[0].at(at).feet + Vec3{0.0f, 0.0f, 1.0f} - eye) > 1.5f)
                ghost(m.demos[0], at, {}, kGood);
        }
    } else if (const int c = m.clip(); c >= 0) {
        const LessonTick t = m.demos[static_cast<size_t>(c)].at(m.clip_sec);
        eye   = t.feet + Vec3{0.0f, 0.0f, t.eye_h};
        basis = camera_basis_rolled(camera_basis_from_yaw_pitch(t.yaw, t.pitch), t.roll);
        rope(eye - basis.right * 0.25f - basis.up * 0.20f + basis.forward * 0.28f, t, {0.26f, 0.94f, 1.0f}, 0.012f);
    } else {
        Vec3 at = ghost(m.demos[0], m.clip_sec, {}, kGood);
        if (m.comparing()) at = (at + ghost(m.demos[static_cast<size_t>(m.rival)], m.clip_sec, {}, kBad)) * 0.5f;
        eye = at + l.camera * (m.comparing() ? 1.35f : 1.0f);
        if (l.camera_in_line) {
            const Vec3 side{std::cos(l.yaw), std::sin(l.yaw), 0.0f};
            eye = eye - side * dot(at - l.feet, side);
        }
        const Vec3 look = normalize(at + Vec3{0.0f, 0.0f, 0.35f} - eye); // a little low: the panel covers the lower part
        basis = camera_basis_from_yaw_pitch(std::atan2(-look.x, look.y), std::asin(look.z));
    }
    view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
    proj = mat4_perspective(base_world_fovy_deg, aspect, 0.08f, 450.0f);
    m.view_proj = mat4_mul(proj, view);
    std::vector<RenderBox> boxes;
    grapple_beams.clear();
    if (m.trying()) build_grapple_visuals(eye, basis, boxes, grapple_beams);
    grapple_beams.insert(grapple_beams.end(), ropes.begin(), ropes.end());
    renderer.see_through_mesh = &lesson_ghosts;
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    renderer.render_world(view, proj, eye, {}, {}, {}, fb_w, fb_h, &boxes, nullptr, false, &grapple_beams);
    renderer.see_through_mesh = nullptr;
}

} // namespace sb
