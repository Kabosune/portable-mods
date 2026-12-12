#include "pogo_mode.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sb {

void PogoMode::set_preset(pa_preset_id_t p) {
    preset = (p >= 0 && p < PA_PRESET_COUNT) ? p : PA_PRESET_PROTOTYPE;
    pa_preset_defaults(preset, &params);
}

void PogoMode::note(const char* text) {
    last_event       = text;
    last_event_timer = 1.2f;
}

void PogoMode::enter(PhysicsWorld& phys, float fps_yaw_rad) {
    const CharacterMoveResult cr = phys.query_character_state();
    feet     = cr.feet_pos;
    on_floor = cr.on_ground;
    // Core camera yaw (deg) matches the sandbox FPS yaw convention; face along the view.
    const float yaw_deg = fps_yaw_rad * kRadToDeg;
    pa_state_init(&state, &params, fps_yaw_rad + kPi, yaw_deg);
    state.cam_pitch_deg = -15.0f;
    std::memset(&last_out, 0, sizeof(last_out));
    prev_held_ = latch_pressed_ = latch_released_ = 0;
    accum_          = 0.0f;
    time_scale      = 1.0f;
    pogo_total      = 0;
    hit_total       = 0;
    combo_last      = 0;
    hitstop_total   = 0;
    peak_height     = 0.0f;
    entry_floor_z   = feet.z;
    world_hit_window_ = false;
    window_open_prev_ = false;
    spawn_posts(phys);
    active = true;
    note("Pogo Action");
}

void PogoMode::spawn_posts(PhysicsWorld& phys) {
    posts.clear();
    int id = 0;
    const Vec3 base = feet;
    // Ground "enemies" in a ring (damageable, 3 hp, respawn)
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * (2.0f * kPi / 6.0f) + 0.3f;
        Vec3 c{base.x + std::cos(a) * 7.0f, base.y + std::sin(a) * 7.0f, base.z + 3.0f};
        const RaycastHit hit = phys.raycast_world(c, {0.0f, 0.0f, -1.0f}, 12.0f);
        const float floor_z = hit.hit ? hit.point.z : base.z;
        PogoPost p{};
        p.id     = id++;
        p.half   = {0.45f, 0.45f, 0.8f};
        p.center = {c.x, c.y, floor_z + p.half.z};
        posts.push_back(p);
    }
    // Floating "lanterns" climbing in a spiral: chain pogos upward
    for (int i = 0; i < 5; ++i) {
        const float a = static_cast<float>(i) * 0.9f - 0.6f;
        PogoPost p{};
        p.id       = id++;
        p.floating = true;
        p.half     = {0.4f, 0.4f, 0.4f};
        p.hp = p.max_hp = 99;
        p.center   = {base.x + std::cos(a) * 4.5f, base.y + std::sin(a) * 4.5f, base.z + 3.0f + 3.5f * static_cast<float>(i)};
        posts.push_back(p);
    }
}

void PogoMode::step(PhysicsWorld& phys, const PogoFrameInput& in, float real_dt) {
    if (!active || !(real_dt > 0.0f)) return;

    // Edges are latched per rendered frame and consumed by the next physics tick
    uint32_t pressed = 0, released = 0;
    pa_button_edges(prev_held_, in.held, &pressed, &released);
    prev_held_ = in.held;
    latch_pressed_  |= pressed;
    latch_released_ |= released;

    // Hit-stop runs on real time; the engine time scale drives the physics clock and camera
    time_scale = pa_hitstop_update(&params, &state, real_dt);
    const float scaled_dt = real_dt * time_scale;

    const float fixed_dt = 1.0f / static_cast<float>(std::clamp(tick_hz, 30, 240));
    accum_ = std::min(accum_ + scaled_dt, fixed_dt * 8.0f);
    while (accum_ >= fixed_dt) {
        physics_tick(phys, fixed_dt, in);
        accum_ -= fixed_dt;
    }

    pa_camera_input_t ci{};
    ci.dt            = scaled_dt;
    ci.move[0]       = in.move_x;
    ci.move[1]       = in.move_y;
    ci.look_stick[0] = in.look_x;
    ci.look_stick[1] = in.look_y;
    ci.mouse_px[0]   = in.mouse_dx;
    ci.mouse_px[1]   = in.mouse_dy;
    ci.sprint_held   = (in.held & PA_BTN_SPRINT) ? 1 : 0;
    pogo_to_yup(feet, ci.pos);
    pa_camera_step(&params, &ci, &state);

    // Visual timers and target respawn (real time)
    slash_timer      = std::max(0.0f, slash_timer - real_dt);
    combo_timer_fx   = std::max(0.0f, combo_timer_fx - real_dt);
    pogo_fx          = std::max(0.0f, pogo_fx - real_dt);
    last_event_timer = std::max(0.0f, last_event_timer - real_dt);
    for (auto& p : posts) {
        p.flash = std::max(0.0f, p.flash - real_dt);
        if (p.hp <= 0) {
            p.respawn -= real_dt;
            if (p.respawn <= 0.0f) p.hp = p.max_hp;
        }
    }
    peak_height = std::max(peak_height, feet.z - entry_floor_z);
}

void PogoMode::physics_tick(PhysicsWorld& phys, float dt, const PogoFrameInput& in) {
    // 1. Hitbox contacts while the normal-attack window is open (body_entered: once per body per window)
    pa_hit_t hits[16];
    int      hit_count = 0;
    const bool window_open = state.attack_timer > 0.0f;
    if (!window_open) {
        world_hit_window_ = false;
        for (auto& p : posts) p.hit_this_window = false;
    } else {
        float feet_y[3], c_y[3], half[3];
        pogo_to_yup(feet, feet_y);
        pa_attack_box(&params, &state, feet_y, c_y, half);
        const Vec3 c = pogo_to_zup(c_y);
        const float f = state.facing_rad;
        // Facing frame axes in Z-up: local +X = (cos f, 0, -sin f)_yup, local +Z = (sin f, 0, cos f)_yup
        const Vec3 ax{std::cos(f), std::sin(f), 0.0f};
        const Vec3 az{std::sin(f), -std::cos(f), 0.0f};
        for (auto& p : posts) {
            if (p.hp <= 0 || p.hit_this_window || hit_count >= 15) continue;
            const Vec3 d  = p.center - c;
            const float r = std::max(p.half.x, p.half.y);
            if (std::fabs(dot(d, ax)) <= half[0] + r && std::fabs(d.z) <= half[1] + p.half.z &&
                std::fabs(dot(d, az)) <= half[2] + r) {
                p.hit_this_window = true;
                pa_hit_t h{};
                h.damageable = 1;
                hits[hit_count++] = h;
                if (!p.floating) {
                    p.hp -= 1;
                    if (p.hp <= 0) p.respawn = 3.0f;
                }
                p.flash = 0.12f;
                hit_total++;
            }
        }
        // Static world (floor below or wall ahead inside the box) counts as one body
        if (!world_hit_window_) {
            const float below = half[1] - params.attack_box_offset[1];
            const RaycastHit down  = phys.raycast_world(feet + Vec3{0, 0, 0.1f}, {0.0f, 0.0f, -1.0f}, below + 0.1f);
            const RaycastHit ahead = phys.raycast_world(feet + Vec3{0, 0, 0.9f}, az, params.attack_box_offset[2] + half[2]);
            if (down.hit || ahead.hit) {
                world_hit_window_ = true;
                hits[hit_count++] = pa_hit_t{0, 0};
            }
        }
    }
    window_open_prev_ = window_open;

    // 2. Lock-on candidates: live posts
    pa_target_t targets[32];
    int target_count = 0;
    for (const auto& p : posts) {
        if (p.hp <= 0 || target_count >= 32) continue;
        targets[target_count].id = p.id;
        pogo_to_yup(p.center - Vec3{0.0f, 0.0f, p.half.z}, targets[target_count].pos);
        target_count++;
    }

    // 3. Core step
    pa_input_t pin{};
    pin.dt       = dt;
    pin.move[0]  = in.move_x;
    pin.move[1]  = in.move_y;
    pin.held     = in.held;
    pin.pressed  = latch_pressed_;
    pin.released = latch_released_;
    latch_pressed_ = latch_released_ = 0;
    pin.on_floor = on_floor ? 1 : 0;
    pogo_to_yup(feet, pin.pos);
    pin.hits         = hit_count > 0 ? hits : nullptr;
    pin.hit_count    = hit_count;
    pin.targets      = targets;
    pin.target_count = target_count;
    pa_step(&params, &pin, &state, &last_out);

    // 4. Host move-and-slide (Jolt CharacterVirtual), then write the slid velocity back
    const Vec3 v = pogo_to_zup(last_out.move_vel);
    const CharacterMoveResult res = phys.step_character(v, dt, false, last_out.move_vel[1] > 0.0f);
    feet     = res.feet_pos;
    on_floor = res.on_ground;
    float slid[3];
    pogo_to_yup(res.velocity, slid);
    pa_apply_move_result(&state, &last_out, slid);

    // 5. Events -> visuals / telemetry
    const uint32_t ev = last_out.events;
    if (ev & PA_EV_POGO) {
        pogo_total += last_out.pogo_count;
        pogo_fx = 0.4f;
        note(last_out.pogo_count > 1 ? "POGO x2" : "POGO");
    }
    if (ev & PA_EV_HITSTOP) hitstop_total += last_out.hitstop_requests;
    if (ev & PA_EV_ATTACK) slash_timer = params.attack_window + 0.08f;
    if (ev & PA_EV_COMBO_STEP) {
        combo_last     = last_out.combo_step;
        combo_timer_fx = 0.25f;
        static const char* kCombo[] = {"", "COMBO 1", "COMBO 2", "COMBO 3"};
        note(kCombo[std::clamp(combo_last, 0, 3)]);
    }
    if (ev & PA_EV_DASH) note("DASH");
    if (ev & PA_EV_SPRINT_BURST) note("SPRINT BURST");
    if (ev & PA_EV_AIR_STALL) note("AIR STALL");
    if (ev & PA_EV_LOCK_ON) note("LOCK ON");
    if (ev & PA_EV_LOCK_OFF) note("LOCK OFF");
}

void PogoMode::append_render_boxes(std::vector<RenderBox>& out) const {
    if (!active) return;
    const float f = state.facing_rad;
    const Vec3 fwd{std::sin(f), -std::cos(f), 0.0f};
    const float yaw = f + kPi; // RenderBox yaw: local +Y rotated CCW around +Z

    // Character body + nose (shows facing)
    RenderBox body{};
    body.center   = feet + Vec3{0.0f, 0.0f, 0.9f};
    body.half     = {0.3f, 0.3f, 0.9f};
    body.yaw_rad  = yaw;
    body.color    = state.dashing ? Vec3{0.55f, 0.85f, 1.0f} : Vec3{0.18f, 0.72f, 0.66f};
    body.emissive = pogo_fx > 0.0f ? 0.6f * (pogo_fx / 0.4f) : 0.0f;
    out.push_back(body);
    RenderBox nose{};
    nose.center  = feet + Vec3{0.0f, 0.0f, 1.45f} + fwd * 0.33f;
    nose.half    = {0.12f, 0.12f, 0.08f};
    nose.yaw_rad = yaw;
    nose.color   = {0.95f, 0.92f, 0.85f};
    out.push_back(nose);

    // Normal-attack slash (pogo hitbox window) and combo slash
    if (show_slash && (slash_timer > 0.0f || combo_timer_fx > 0.0f)) {
        RenderBox s{};
        const bool combo = combo_timer_fx > 0.0f;
        s.center   = feet + Vec3{0.0f, 0.0f, combo ? 1.0f : 0.5f} + fwd * 1.25f;
        s.half     = combo ? Vec3{1.3f, 0.06f, 0.05f} : Vec3{1.1f, 0.06f, 0.6f};
        s.yaw_rad  = yaw;
        s.color    = combo ? Vec3{1.0f, 0.55f, 0.25f} : Vec3{0.95f, 0.95f, 1.0f};
        s.emissive = 0.9f;
        out.push_back(s);
    }

    // Targets
    for (const auto& p : posts) {
        if (p.hp <= 0) continue;
        RenderBox b{};
        b.center = p.center;
        b.half   = p.half;
        b.color  = p.floating ? Vec3{0.98f, 0.72f, 0.22f} : Vec3{0.78f, 0.22f, 0.24f};
        if (!p.floating) {
            const float k = static_cast<float>(p.hp) / static_cast<float>(std::max(1, p.max_hp));
            b.color = b.color * (0.55f + 0.45f * k);
        }
        b.emissive = p.flash > 0.0f ? 1.0f : (p.floating ? 0.25f : 0.0f);
        if (p.flash > 0.0f) b.color = {1.0f, 1.0f, 1.0f};
        out.push_back(b);
        if (state.locked && state.lock_id == p.id) {
            RenderBox m{};
            m.center   = p.center + Vec3{0.0f, 0.0f, p.half.z + 0.45f};
            m.half     = {0.12f, 0.12f, 0.12f};
            m.yaw_rad  = 0.785f;
            m.color    = {1.0f, 0.95f, 0.3f};
            m.emissive = 1.0f;
            out.push_back(m);
        }
    }
}

void PogoMode::camera(const PhysicsWorld& phys, Vec3& eye, Vec3& right, Vec3& up, Vec3& forward, float& fovy) const {
    float pos_y[3], pivot_y[3], cam_y[3], fwd_y[3];
    pogo_to_yup(feet, pos_y);
    pa_camera_pose(&params, &state, pos_y, pivot_y, cam_y, fwd_y);
    const Vec3 pivot = pogo_to_zup(pivot_y);
    Vec3 cam = pogo_to_zup(cam_y);

    // Spring-arm collision: pull the camera in front of the first world hit
    const Vec3 arm = cam - pivot;
    const float arm_len = length(arm);
    if (arm_len > 1e-3f) {
        const Vec3 dir = arm * (1.0f / arm_len);
        const RaycastHit hit = phys.raycast_world(pivot, dir, arm_len);
        if (hit.hit) cam = pivot + dir * std::max(0.3f, hit.distance - 0.2f);
    }

    float r_y[3], u_y[3], b_y[3];
    pa_camera_basis(state.cam_yaw_deg, state.cam_pitch_deg, r_y, u_y, b_y);
    Vec3 r = pogo_to_zup(r_y);
    Vec3 u = pogo_to_zup(u_y);
    forward = -pogo_to_zup(b_y);
    // Strafe tilt: roll around the view axis (camera local Z), as the prototype rotates the camera node
    const float roll = state.cam_roll_deg * kDegToRad;
    const float cr = std::cos(roll), sr = std::sin(roll);
    right = r * cr + u * sr;
    up    = u * cr - r * sr;
    eye   = cam;
    fovy  = state.cam_fov_deg;
}

} // namespace sb
