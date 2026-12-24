#include "apex_traversal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sb {

namespace {
constexpr float kUnit             = 0.0254f;        // one game unit in metres
constexpr float kApexMantleAngle  = 50.0f;          // game data: automantle push / view angle
constexpr float kApexJumpHeight   = 56.0f * kUnit;  // game data

// Titanfall 2 preset, wall run or mantle: where the player looks decides (all tuned)
constexpr float kPilotSquareAngle = 20.0f;          // looking this squarely at the wall, any sideways speed may mantle
constexpr float kPilotSideSpeed   = 12.0f;          // allowed sideways speed just outside that angle, m/s
constexpr float kPilotRunMargin   = 5.0f;           // a wall run in progress needs the view this much squarer
constexpr float kPilotPushDot     = 0.4f;           // the stick must point at the wall, within 66 degrees

// True when a pilot near a ledge wants to climb it rather than run along the wall.
bool pilot_wants_mantle(const ApexTraversalConfig& cfg, const Vec3& n, const float view[2], const Vec3& push,
                        const float vel[3], bool wall_running) {
    if (-dot(push, n) < kPilotPushDot) return false;
    const float facing = std::clamp(-(view[0] * n.x + view[1] * n.y), -1.0f, 1.0f);
    const float angle  = std::acos(facing) * kRadToDeg + (wall_running ? kPilotRunMargin : 0.0f);
    if (angle > cfg.max_push_angle_deg) return false;
    if (angle <= kPilotSquareAngle || cfg.max_side_speed <= 0.0f) return true;
    const float t = (angle - kPilotSquareAngle) / std::max(cfg.max_push_angle_deg - kPilotSquareAngle, 1.0f);
    return std::fabs(vel[1] * n.x - vel[0] * n.y) <= kPilotSideSpeed + (cfg.max_side_speed - kPilotSideSpeed) * t;
}
} // namespace

qt_params_t apex_game_climb(qt_params_t base) {
    qt_params_t q     = base;
    q.mantle_rise     = 80.0f * kUnit;           // game data
    q.climb_fade_rise = 100.0f * kUnit;          // game data: climb height
    q.climb_speed     = 200.0f * kUnit;          // game data
    q.climb_end_speed = 50.0f * kUnit;           // game data
    q.max_rise        = 180.0f * kUnit;          // climb height plus mantle height
    q.eye_height      = 60.0f * kUnit;           // game data
    q.mantle_eye[0]   = -10.0f * kUnit;          // game data
    q.mantle_eye[1]   = 10.0f * kUnit;           // game data
    q.mantle_eye[2]   = 30.0f * kUnit;           // game data
    q.mantle_sec[0]   = 0.70f;                   // game data
    q.mantle_sec[1]   = 0.60f;                   // game data
    q.mantle_sec[2]   = 0.50f;                   // game data
    q.mantle_sec[3]   = 0.35f;                   // game data
    return q;
}

ApexTraversalConfig pilot_mantle_defaults() {
    ApexTraversalConfig c{};
    c.qt.max_rise            = 80.0f * 0.0254f; // game data: automantle height
    c.max_push_angle_deg     = 35.0f;           // tuned: the game allows 50, which took 45 degree wall runs
    c.max_side_speed         = 3.0f;            // tuned: allowed along the wall at that angle
    c.qt.climb_speed         = 5.0f;            // tuned
    c.qt.pull_sec            = 0.25f;           // tuned
    c.airborne_only          = true;
    c.launches               = false;
    c.mantle_jump_window_sec = 0.0f;
    return c;
}

void ApexTraversal::clear_climb_tracking() {
    assist_armed_          = false;
    jump_armed_time_sec_   = -1.0;
    early_crouch_time_sec_ = -1.0;
}

void ApexTraversal::reset() {
    std::memset(&qt_, 0, sizeof(qt_));
    active_params_     = qt_defaults();
    wall_normal_       = {};
    clear_climb_tracking();
    mantle_jump_timer_ = 0.0f;
    last_cancel_lip_   = {};
    last_wall_normal_  = {};
    regrab_cooldown_   = 0.0f;
    has_ground_        = false;
}

bool ApexTraversal::is_climbing() const {
    return qt_.active != 0 && (qt_.elapsed + 1e-7 < qt_.lift_sec);
}

bool ApexTraversal::is_mantling() const {
    return qt_.active != 0 && (qt_.elapsed + 1e-7 >= qt_.lift_sec);
}

float ApexTraversal::mantle_progress_01() const {
    if (!is_mantling() || !(active_params_.pull_sec > 0.0f)) return 0.0f;
    const double t = (qt_.elapsed - qt_.lift_sec) / static_cast<double>(active_params_.pull_sec);
    return std::clamp(static_cast<float>(t), 0.0f, 1.0f);
}

bool ApexTraversal::in_superglide_window() const {
    if (!qt_.active) return false;
    const double end  = qt_.lift_sec + static_cast<double>(active_params_.pull_sec);
    const double left = end - qt_.elapsed;
    return (qt_.elapsed + 1e-7 >= qt_.lift_sec) && (left <= static_cast<double>(active_params_.window_sec) + 1e-7);
}

float ApexTraversal::window_remaining_sec() const {
    if (!in_superglide_window()) return 0.0f;
    const double end = qt_.lift_sec + static_cast<double>(active_params_.pull_sec);
    return std::max(0.0f, static_cast<float>(end - qt_.elapsed));
}

void ApexTraversal::apply_handoff_to_qm(
    float                dt,
    qt_event_t           ev,
    bool                 grant_lurch,
    qm_state_t&          qm_state,
    const qm_params_t&   qm_params,
    TraversalStepResult& res) const {
    qm_state.pos[0] = qt_.pos[0];
    qm_state.pos[1] = qt_.pos[1];
    qm_state.pos[2] = qt_.pos[2];
    qm_state.vel[0] = qt_.vel[0];
    qm_state.vel[1] = qt_.vel[1];
    qm_state.vel[2] = qt_.vel[2];

    qm_state.sliding           = 0;
    qm_state.wall_running      = 0;
    qm_state.coyote_timer      = 0.0f;
    qm_state.jump_buffer_timer = 0.0f;
    qm_state.tap_strafe_timer  = 0.0f;

    const bool lurch_granted = grant_lurch && (qm_params.tap_strafe_enabled != 0);
    if (lurch_granted) {
        qm_state.tap_strafe_timer = std::max(0.0f, qm_params.tap_strafe_window_sec - dt);
    }

    qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
    if (qm_state.horiz_speed > qm_state.peak_speed) {
        qm_state.peak_speed = qm_state.horiz_speed;
    }

    res.active             = false;
    res.qt_event           = ev;
    res.handoff_to_qm      = true;
    res.grant_lurch_window = lurch_granted;
    res.launch_speed_mps   = qm_state.horiz_speed;
    res.landed_on_top      = (ev == QT_FINISH);
}

TraversalStepResult ApexTraversal::step(
    float                      dt,
    const ApexTraversalConfig& cfg,
    PhysicsWorld&              world,
    qm_state_t&                qm_state,
    const qm_params_t&         qm_params,
    const TraversalInput&      in) {
    TraversalStepResult res{};
    if (!std::isfinite(dt) || dt <= 0.0f) return res;

    // Age cooldowns
    if (regrab_cooldown_ > 0.0f) {
        regrab_cooldown_ = std::max(0.0f, regrab_cooldown_ - dt);
    }

    // Compute world-space horizontal wish direction matching qm_physics.h yaw basis
    float fwd[2] = {0.0f, 1.0f};
    float rgt[2] = {1.0f, 0.0f};
    qm_yaw_basis(in.cam_yaw_rad, fwd, rgt);
    const float wish_world_x = fwd[0] * in.wish_forward + rgt[0] * in.wish_right;
    const float wish_world_y = fwd[1] * in.wish_forward + rgt[1] * in.wish_right;
    const float wish_len     = std::hypot(wish_world_x, wish_world_y);
    const Vec3  feet_pos{qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};

    qt_params_t qt = cfg.game_climb ? apex_game_climb(cfg.qt) : cfg.qt;
    if (in.on_ground) {
        ground_z_   = feet_pos.z;
        has_ground_ = true;
    }
    if (cfg.game_climb) {
        // The game measures a climb from the ground, so a jump first does not reach higher
        qt.max_rise -= has_ground_ ? std::clamp(feet_pos.z - ground_z_, 0.0f, kApexJumpHeight) : 0.0f;
    }

    // -----------------------------------------------------------------------
    // 1. Inactive state: check Mantle Jump window first, then Climb/Mantle entry
    // -----------------------------------------------------------------------
    bool just_started = false;
    if (!qt_.active) {
        // Mantle Jump execution: jump within mantle_jump_window_sec after a mantle cancel while near the ledge
        if (mantle_jump_timer_ > 0.0f) {
            const float dist_to_ledge = length(feet_pos - last_cancel_lip_);
            if (cfg.enabled && in.jump_pressed && dist_to_ledge <= 2.6f) {
                mantle_jump_timer_ = 0.0f;

                Vec3 launch_dir{};
                if (wish_len > 0.15f) {
                    launch_dir = {wish_world_x / wish_len, wish_world_y / wish_len, 0.0f};
                } else if (length_sq(last_wall_normal_) > 1e-4f) {
                    launch_dir = normalize({last_wall_normal_.x, last_wall_normal_.y, 0.0f});
                } else {
                    launch_dir = {fwd[0], fwd[1], 0.0f};
                }

                qt_.pos[0] = feet_pos.x;
                qt_.pos[1] = feet_pos.y;
                qt_.pos[2] = feet_pos.z;
                qt_.vel[0] = launch_dir.x * cfg.mantle_jump_horiz_speed;
                qt_.vel[1] = launch_dir.y * cfg.mantle_jump_horiz_speed;
                qt_.vel[2] = cfg.mantle_jump_up_speed;

                res.technique = TraversalTechnique::MantleJump;
                apply_handoff_to_qm(dt, QT_IDLE, true, qm_state, qm_params, res);
                qm_state.jumped = 1;
                return res;
            }
            mantle_jump_timer_ = std::max(0.0f, mantle_jump_timer_ - dt);
        }

        if (!cfg.enabled || regrab_cooldown_ > 0.0f || (cfg.airborne_only && in.on_ground)) {
            return res;
        }

        // Check whether player intent should initiate a climb/mantle
        const bool explicit_forward = in.wish_forward > 0.25f;
        const bool jump_intent      = in.jump_held || in.jump_pressed;
        const bool backing_away     = in.wish_forward < -0.25f;
        const bool crouch_blocking  = in.on_ground && (in.crouch_held || qm_state.sliding != 0) && !in.auto_mantle_hint;

        bool want_probe = false;
        if (in.auto_mantle_hint) {
            want_probe = true;
        } else if (!backing_away && !crouch_blocking) {
            if (cfg.auto_mantle_on_forward) {
                want_probe = (!in.on_ground && (explicit_forward || jump_intent)) ||
                             (in.on_ground && (jump_intent || explicit_forward));
            } else {
                want_probe = jump_intent;
            }
        }

        if (!want_probe) {
            return res;
        }

        const bool look_first = cfg.max_push_angle_deg > 0.0f;
        const Vec3 view_dir{fwd[0], fwd[1], 0.0f};
        const Vec3 push_dir = (wish_len > 0.1f)
            ? Vec3{wish_world_x / wish_len, wish_world_y / wish_len, 0.0f}
            : view_dir;
        const Vec3& probe_dir = look_first ? view_dir : push_dir;

        LedgeProbeResult probe{};
        if (!world.probe_ledge(feet_pos, probe_dir, qt.max_rise, probe)) {
            return res;
        }

        if (look_first &&
            (wish_len <= 0.1f || !pilot_wants_mantle(cfg, probe.wall_normal, fwd, push_dir, qm_state.vel, qm_state.wall_running != 0))) {
            return res;
        }

        if (cfg.game_climb && !in.auto_mantle_hint && wish_len > 0.1f) {
            const Vec3& n = probe.wall_normal;
            const float min_facing = std::cos(kApexMantleAngle * kDegToRad);
            if (-dot(probe_dir, n) < min_facing || -(fwd[0] * n.x + fwd[1] * n.y) < min_facing) {
                return res;
            }
        }

        qt_path_t path{};
        path.start[0] = probe.start.x; path.start[1] = probe.start.y; path.start[2] = probe.start.z;
        path.lip[0]   = probe.lip.x;   path.lip[1]   = probe.lip.y;   path.lip[2]   = probe.lip.z;
        path.top[0]   = probe.top.x;   path.top[1]   = probe.top.y;   path.top[2]   = probe.top.z;

        if (!qt_begin(&qt_, &qt, path)) {
            return res;
        }

        active_params_     = qt;
        active_params_.pull_sec = qt_.pull_sec;
        wall_normal_       = probe.wall_normal;
        last_wall_normal_  = probe.wall_normal;
        mantle_jump_timer_ = 0.0f;
        clear_climb_tracking();
        just_started = true;
    }

    // -----------------------------------------------------------------------
    // 2. Active traversal step (qt_.active != 0)
    // -----------------------------------------------------------------------
    const double end              = qt_.lift_sec + static_cast<double>(active_params_.pull_sec);
    const double left             = end - qt_.elapsed;
    const bool   in_pull          = (qt_.elapsed + 1e-7 >= qt_.lift_sec);
    const bool   eligible         = in_pull && (left <= static_cast<double>(active_params_.window_sec) + 1e-7);
    const bool   was_strict_armed = (qt_.armed != 0);

    // On the initiation tick, ignore entry jump/crouch/boost edges so they don't pollute climb/superglide timing
    const bool tick_jump_pressed   = (just_started || !cfg.launches) ? false : in.jump_pressed;
    const bool tick_crouch_pressed = just_started ? false : in.crouch_pressed;
    const bool tick_boost_pressed  = (just_started || !cfg.launches) ? false : in.boost_pressed;

    // Determine whether this tick cancels climb/mantle (explicit cancel, disabled, S back-off, or crouch cancel)
    const bool external_cancel = !cfg.enabled || in.cancel_pressed;
    const bool back_cancel     = !just_started && (in.wish_forward < -0.5f);
    const bool crouch_cancel   = tick_crouch_pressed && !tick_jump_pressed && !was_strict_armed && !assist_armed_ &&
                                 (!in_pull || in.wish_forward <= 0.2f);
    const bool user_cancel     = back_cancel || crouch_cancel;

    if (external_cancel || user_cancel) {
        const Vec3 lip_pos{qt_.path.lip[0], qt_.path.lip[1], qt_.path.lip[2]};
        qt_input_t cin{};
        cin.dt     = dt;
        cin.cancel = 1;
        qt_step(&qt_, &active_params_, cin);
        qt_.vel[0] = qt_.vel[1] = qt_.vel[2] = 0.0f;
        clear_climb_tracking();
        regrab_cooldown_ = 0.22f;

        if (user_cancel && cfg.enabled && cfg.mantle_jump_window_sec > 0.0f) {
            mantle_jump_timer_ = cfg.mantle_jump_window_sec;
            last_cancel_lip_   = lip_pos;
            last_wall_normal_  = wall_normal_;
        }

        res.technique = TraversalTechnique::None;
        apply_handoff_to_qm(dt, QT_CANCEL, false, qm_state, qm_params, res);
        return res;
    }

    // Check Practice Assist superglide (when superglide_assist_ms > 0 and strict 1-tick window passed)
    if (!was_strict_armed && assist_armed_ && tick_crouch_pressed && cfg.superglide_assist_ms > 0.0f &&
        jump_armed_time_sec_ >= 0.0) {
        const double delta_ms = (qt_.elapsed - jump_armed_time_sec_) * 1000.0;
        if (delta_ms >= 0.0 && delta_ms <= static_cast<double>(cfg.superglide_assist_ms) + 1e-3) {
            float x = wish_world_x;
            float y = wish_world_y;
            if (std::hypot(x, y) < 1e-5f) {
                x = qt_.path.top[0] - qt_.path.lip[0];
                y = qt_.path.top[1] - qt_.path.lip[1];
            }
            const float scale = active_params_.glide_speed / std::hypot(x, y);
            qt_.vel[0] = x * scale;
            qt_.vel[1] = y * scale;
            qt_.vel[2] = active_params_.launch_z;
            qt_.active = 0;
            qt_.armed  = 0;

            clear_climb_tracking();
            res.technique   = TraversalTechnique::Superglide;
            res.sg_grade    = SuperglideGrade::HitAssisted;
            res.sg_delta_ms = static_cast<float>(delta_ms);
            apply_handoff_to_qm(dt, QT_SUPERGLIDE, true, qm_state, qm_params, res);
            return res;
        }
    }

    // Grade non-assisted timing errors during mantle pull before qt_step mutates state
    if (cfg.launches && in_pull && !was_strict_armed) {
        if (eligible && tick_jump_pressed && tick_crouch_pressed) {
            res.sg_grade    = SuperglideGrade::SameTick;
            res.sg_delta_ms = 0.0f;
        } else if (eligible && tick_jump_pressed && !tick_crouch_pressed && !in.sprint_held) {
            res.sg_grade    = SuperglideGrade::NoSprint;
            res.sg_delta_ms = 0.0f;
        } else if (tick_crouch_pressed && !tick_jump_pressed && jump_armed_time_sec_ >= 0.0) {
            res.sg_grade    = SuperglideGrade::LateCrouch;
            res.sg_delta_ms = static_cast<float>((qt_.elapsed - jump_armed_time_sec_) * 1000.0);
        } else if (tick_crouch_pressed && !tick_jump_pressed && jump_armed_time_sec_ < 0.0) {
            early_crouch_time_sec_ = qt_.elapsed;
            res.sg_grade           = SuperglideGrade::EarlyCrouch;
            res.sg_delta_ms        = eligible
                ? (-dt * 1000.0f)
                : (-static_cast<float>((left - static_cast<double>(active_params_.window_sec)) * 1000.0));
        } else if (tick_jump_pressed && early_crouch_time_sec_ >= 0.0) {
            res.sg_grade    = SuperglideGrade::EarlyCrouch;
            res.sg_delta_ms = -static_cast<float>((qt_.elapsed - early_crouch_time_sec_) * 1000.0);
        } else if (!eligible && tick_jump_pressed) {
            res.sg_grade    = SuperglideGrade::MissedWindow;
            res.sg_delta_ms = -static_cast<float>((left - static_cast<double>(active_params_.window_sec)) * 1000.0);
        }
    }

    // Record jump arming timestamp for strict/assist/late grading
    const bool arming_now = eligible && in.sprint_held && tick_jump_pressed && !tick_crouch_pressed;
    const double pre_step_elapsed = qt_.elapsed;

    qt_input_t qin{};
    qin.dt             = dt;
    qin.wish_x         = wish_world_x;
    qin.wish_y         = wish_world_y;
    qin.cancel         = 0;
    qin.sprint         = in.sprint_held ? 1 : 0;
    qin.jump_pressed   = tick_jump_pressed ? 1 : 0;
    qin.crouch_pressed = tick_crouch_pressed ? 1 : 0;
    qin.boost_pressed  = tick_boost_pressed ? 1 : 0;

    qt_event_t ev = qt_step(&qt_, &active_params_, qin);

    if (arming_now && ev != QT_SUPERGLIDE && ev != QT_BOOST) {
        jump_armed_time_sec_ = pre_step_elapsed;
        assist_armed_        = (cfg.superglide_assist_ms > 0.0f);
    }

    // Expire assist arm if elapsed exceeded assist window
    if (assist_armed_ && jump_armed_time_sec_ >= 0.0) {
        if ((qt_.elapsed - jump_armed_time_sec_) * 1000.0 > static_cast<double>(cfg.superglide_assist_ms) + 1e-3) {
            assist_armed_ = false;
        }
    }

    // Handle launch exits immediately (strict QT_SUPERGLIDE or QT_BOOST)
    if (ev == QT_SUPERGLIDE) {
        res.technique   = TraversalTechnique::Superglide;
        res.sg_grade    = SuperglideGrade::HitStrict;
        res.sg_delta_ms = (jump_armed_time_sec_ >= 0.0)
            ? static_cast<float>((pre_step_elapsed - jump_armed_time_sec_) * 1000.0)
            : (dt * 1000.0f);
        clear_climb_tracking();
        apply_handoff_to_qm(dt, QT_SUPERGLIDE, true, qm_state, qm_params, res);
        return res;
    }

    if (ev == QT_BOOST) {
        res.technique = TraversalTechnique::LedgeBoost;
        clear_climb_tracking();
        apply_handoff_to_qm(dt, QT_BOOST, true, qm_state, qm_params, res);
        return res;
    }

    // Sweep character motion through Jolt CharacterVirtual and cancel on obstruction
    Vec3 actual_pos{};
    const Vec3 target_pos{qt_.pos[0], qt_.pos[1], qt_.pos[2]};
    if (!world.step_traversal_move(target_pos, in.crouch_held, actual_pos)) {
        if (qt_.active) {
            qt_input_t cin{};
            cin.dt     = dt;
            cin.cancel = 1;
            qt_step(&qt_, &active_params_, cin);
        }
        qt_.pos[0] = actual_pos.x;
        qt_.pos[1] = actual_pos.y;
        qt_.pos[2] = actual_pos.z;
        qt_.vel[0] = qt_.vel[1] = qt_.vel[2] = 0.0f;
        clear_climb_tracking();
        regrab_cooldown_ = 0.25f;
        res.technique    = TraversalTechnique::None;
        apply_handoff_to_qm(dt, QT_CANCEL, false, qm_state, qm_params, res);
        return res;
    }

    qt_.pos[0] = actual_pos.x;
    qt_.pos[1] = actual_pos.y;
    qt_.pos[2] = actual_pos.z;

    if (ev == QT_FINISH) {
        // If player armed a superglide jump during pull and mantle completed before crouch arrived
        if (res.sg_grade == SuperglideGrade::None && jump_armed_time_sec_ >= 0.0) {
            res.sg_grade    = SuperglideGrade::MissedWindow;
            res.sg_delta_ms = static_cast<float>((end - jump_armed_time_sec_) * 1000.0);
        }
        clear_climb_tracking();
        if (cfg.game_climb) {
            // Standing up from a mantle is not a landing from a jump
            qm_state.air_sec      = 0.0f;
            qm_state.left_by_jump = 0;
        }
        res.technique = TraversalTechnique::Mantle;
        apply_handoff_to_qm(dt, QT_FINISH, false, qm_state, qm_params, res);
        return res;
    }

    // Ongoing climb or mantle tick: keep qm_state synchronized and age suspended cooldowns
    qm_state.pos[0] = qt_.pos[0];
    qm_state.pos[1] = qt_.pos[1];
    qm_state.pos[2] = qt_.pos[2];
    qm_state.vel[0] = qt_.vel[0];
    qm_state.vel[1] = qt_.vel[1];
    qm_state.vel[2] = qt_.vel[2];
    qm_state.sliding           = 0;
    qm_state.wall_running      = 0;
    qm_state.coyote_timer      = 0.0f;
    qm_state.jump_buffer_timer = 0.0f;
    qm_state.tap_strafe_timer  = std::max(0.0f, qm_state.tap_strafe_timer - dt);
    qm_state.slide_cooldown    = std::max(0.0f, qm_state.slide_cooldown - dt);
    qm_state.wall_bounce_timer = std::max(0.0f, qm_state.wall_bounce_timer - dt);
    qm_state.horiz_speed       = qm_horiz_speed(qm_state.vel);

    res.active    = true;
    res.qt_event  = ev;
    res.technique = (ev == QT_MANTLE) ? TraversalTechnique::Mantle : TraversalTechnique::Climb;
    return res;
}

} // namespace sb
