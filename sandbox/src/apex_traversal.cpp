#include "apex_traversal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sb {

namespace {
constexpr float kUnit             = 0.0254f;        // one game unit in metres
constexpr float kApexMantleAngle  = 50.0f;          // game data: automantle push / view angle
constexpr float kGravity          = 750.0f * kUnit; // game data

// Wall climb. Values and rules are from the stock legend settings, the game's default convars and its climb code.
constexpr float kClimbHeight      = 100.0f * kUnit; // game data
constexpr float kClimbSpeedStart  = 200.0f * kUnit; // game data
constexpr float kClimbSpeedEnd    = 50.0f * kUnit;  // game data
constexpr float kClimbAccel       = 500.0f * kUnit; // game data
constexpr float kClimbDecel       = 300.0f * kUnit; // game data
constexpr float kClimbSideSpeed   = 100.0f * kUnit; // game data
constexpr float kClimbSideAccel   = 100.0f * kUnit; // game data
constexpr float kClimbSideDecel   = 500.0f * kUnit; // game data
constexpr float kClimbTopHop      = 28.0f * kUnit;  // game data: last hop when the climb runs out
constexpr float kClimbMaxGain     = 175.0f * kUnit; // game data: highest feet height above the floor, with the hop
constexpr float kClimbGainLoss    = 128.0f * kUnit; // game data: taken off the floor height by every climb or bounce
constexpr float kClimbFacing      = 0.7f;           // game data: the view must be within 45.6 degrees of the wall
constexpr float kClimbStartRise   = 0.5f * kClimbSpeedStart; // game data: no start while rising faster
constexpr float kClimbWallGap     = 17.0f * kUnit;  // game data
constexpr float kClimbWallTurn    = 0.8f;           // game data: cosine of the largest bend to follow
constexpr float kClimbFallAway    = 70.0f * kUnit;  // game data
constexpr float kClimbPushAwaySec = 0.05f;          // game data
constexpr float kClimbSlipSec     = 1.0f;           // game data: after this, not rising means falling off
constexpr float kClimbSlipSpeed   = 10.0f * kUnit;  // game data
constexpr float kClimbIdleGravity = 0.7f;           // inferred: share of gravity while no direction is held
constexpr float kClimbMinLeft     = 20.0f * kUnit;  // tuned: skips a second climb that would end at once near the ground
constexpr float kClimbCloseSpeed  = 2.5f;           // tuned: closes the last gap to the wall (m/s)
constexpr float kApexMantleRise   = 80.0f * kUnit;  // game data
constexpr float kApexMantleDepth  = 26.0f * kUnit;  // game formula; its exact length is likely, not certain
constexpr float kApexForward      = 0.3f;           // game data: forward input that starts a mantle
constexpr float kApexStartWait    = 0.25f;          // game data
constexpr float kApexDropWait     = 0.50f;          // game data
constexpr float kApexKickOut      = 188.0f * kUnit; // game data: jump off a mantle without pushing in
constexpr float kApexKickUp       = 240.0f * kUnit; // game data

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

// Mantle rules read from the game
constexpr float kPilotViewAngle     = 50.0f;           // view and input must both be within this of straight at the wall
constexpr float kPilotRunViewAngle  = 45.0f;           // the view during a wall run
constexpr float kPilotRunIntoSpeed  = 100.0f * kUnit;  // during a wall run: no faster into the wall than this
constexpr float kPilotForward       = 0.3f;            // forward input needed
constexpr float kPilotReach         = 4.5f * kUnit;    // how far ahead along the view the wall may be
constexpr float kPilotStepHeight    = 18.0f * kUnit;   // lower edges are steps, not ledges
constexpr float kPilotTryHeights[5] = {80.0f * kUnit, 66.5f * kUnit, 34.5f * kUnit, 26.5f * kUnit, 16.5f * kUnit};
constexpr float kPilotTicksPerSec   = 60.0f;           // inferred: one of those heights is tried every tick of the game
constexpr float kPilotStartCooldown = 0.25f;
constexpr float kPilotDropCooldown  = 0.50f;
constexpr float kLateCrouchSec      = 0.15f;           // tuned: a crouch this soon after a mantle jump was meant as a superglide
constexpr float kPilotInto          = 0.1f;            // input into the wall that keeps the mantle going
constexpr float kPilotBack          = -0.5f;           // input away from it that gives it up
constexpr float kPilotJumpOffSec    = 0.1f;

float approach(float v, float target, float step) {
    return v < target ? std::min(target, v + step) : std::max(target, v - step);
}
} // namespace

qt_params_t apex_game_climb(qt_params_t base) {
    qt_params_t q     = base;
    q.mantle_rise     = kApexMantleRise;
    q.climb_fade_rise = kClimbHeight;
    q.climb_speed     = kClimbSpeedStart;
    q.climb_end_speed = kClimbSpeedEnd;
    q.max_rise        = 180.0f * kUnit;          // climb height plus mantle height
    q.eye_height      = 60.0f * kUnit;           // game data
    q.mantle_eye[0]   = -10.0f * kUnit;          // game data
    q.mantle_eye[1]   = 10.0f * kUnit;           // game data
    q.mantle_eye[2]   = 30.0f * kUnit;           // game data
    q.mantle_sec[0]   = 0.70f;                   // game data
    q.mantle_sec[1]   = 0.60f;                   // game data
    q.mantle_sec[2]   = 0.50f;                   // game data
    q.mantle_sec[3]   = 0.35f;                   // game data
    q.ledge_full_rise = kApexMantleRise;
    q.ledge_depth     = kApexMantleDepth;
    q.ledge_start[1]  = 0.125f;                  // game data
    q.ledge_start[2]  = 0.375f;                  // game data
    q.ledge_start[3]  = 0.625f;                  // game data
    return q;
}

ApexTraversalConfig pilot_mantle_defaults(bool original) {
    ApexTraversalConfig c{};
    c.qt.max_rise            = 80.0f * 0.0254f; // game data: automantle height
    c.max_push_angle_deg     = 35.0f;           // tuned: the game allows 50, which took 45 degree wall runs
    c.max_side_speed         = 3.0f;            // tuned: allowed along the wall at that angle
    c.qt.climb_speed         = 5.0f;            // tuned
    c.qt.pull_sec            = 0.25f;           // tuned
    c.airborne_only          = true;
    c.launches               = false;
    c.mantle_jump_window_sec = 0.0f;
    if (!original) {
        c.pilot_rules        = true;
        c.wall_run_first     = true;             // tuned: the game's own rules grab the top on every 45 degree approach
        c.qt.ledge_full_rise = 80.0f * kUnit;    // game data
        c.qt.ledge_depth     = 30.0f * kUnit;    // game formula: 16 + up to 12 + the gap to the wall
        c.qt.eye_height      = 60.0f * kUnit;    // game data
        c.qt.mantle_eye[0]   = -10.0f * kUnit;   // game data
        c.qt.mantle_eye[1]   = 10.0f * kUnit;    // game data
        c.qt.mantle_eye[2]   = 30.0f * kUnit;    // game data
        c.qt.mantle_sec[0]   = 1.11f;            // game data
        c.qt.mantle_sec[1]   = 1.0f;             // game data
        c.qt.mantle_sec[2]   = 0.5f;             // game data
        c.qt.mantle_sec[3]   = 0.35f;            // game data
        c.qt.ledge_start[1]  = 0.125f;           // game data
        c.qt.ledge_start[2]  = 0.375f;           // game data
        c.qt.ledge_start[3]  = 0.625f;           // game data
    }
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
    wall_climb_        = false;
    mantle_clock_      = 0.0;
    start_cooldown_    = 0.0f;
    jump_off_queued_   = false;
    glide_wait_sec_    = -1.0f;
    hinted_            = false;
    boost_queued_      = false;
}

// Titanfall 2: is there a ledge this tick, and does the player mean it?
bool ApexTraversal::pilot_mantle_probe(const ApexTraversalConfig& cfg, const PhysicsWorld& world, const qm_state_t& qm_state,
                                       const TraversalInput& in, const float fwd[2], const float wish[2], float wish_len,
                                       float dt, LedgeProbeResult& out) {
    const double before = mantle_clock_;
    mantle_clock_ += static_cast<double>(dt) * kPilotTicksPerSec;
    if (start_cooldown_ > 0.0f || (in.on_ground && !in.jump_held) || wish_len < 1e-3f ||
        (in.wish_forward < kPilotForward && !in.auto_mantle_hint)) {
        return false;
    }
    const Vec3 feet{qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};
    const Vec3 view{fwd[0], fwd[1], 0.0f};
    const int  first = static_cast<int>(std::floor(before)) + 1, last = static_cast<int>(std::floor(mantle_clock_));
    for (int slot = first; slot <= last; ++slot) {
        const float height = std::min(kPilotTryHeights[slot % 5], cfg.qt.max_rise);
        LedgeProbeResult probe{};
        if (!world.probe_ledge(feet, view, height, probe)) continue;
        const Vec3& n = probe.wall_normal;
        const bool  running    = qm_state.wall_running != 0;
        const float facing     = -(view.x * n.x + view.y * n.y);
        const float pushing    = -(wish[0] * n.x + wish[1] * n.y) / wish_len;
        const float into_speed = -(qm_state.vel[0] * n.x + qm_state.vel[1] * n.y);
        const float ahead      = qm_state.vel[0] * view.x + qm_state.vel[1] * view.y;
        if (facing < std::cos((running ? kPilotRunViewAngle : kPilotViewAngle) * kDegToRad) ||
            pushing < std::cos(kPilotViewAngle * kDegToRad) || (running && into_speed > kPilotRunIntoSpeed) ||
            probe.gap_m > facing * std::max(kPilotReach, ahead * std::max(dt, 1.0f / kPilotTicksPerSec)) ||
            (!running && probe.lip.z - feet.z <= kPilotStepHeight)) {
            continue;
        }
        if (cfg.wall_run_first &&
            !pilot_wants_mantle(cfg, n, fwd, Vec3{wish[0] / wish_len, wish[1] / wish_len, 0.0f}, qm_state.vel, running)) {
            continue;
        }
        out = probe;
        return true;
    }
    return false;
}

// Titanfall 2: what the stick and jump do during a mantle. Returns true when it ended here.
bool ApexTraversal::step_pilot_input(float dt, const TraversalInput& in, const float wish[2], float wish_len,
                                     qm_state_t& qm_state, const qm_params_t& qm_params, TraversalStepResult& res) {
    const float progress = qt_progress(&qt_);
    const float into     = -(wish[0] * wall_normal_.x + wish[1] * wall_normal_.y);
    const bool  up_done  = progress >= qt_.progress_up;
    if (into > kPilotInto) {
        jump_off_queued_ = false; // climbing on: jump is ignored
    } else {
        jump_off_queued_ = jump_off_queued_ || in.jump_pressed;
    }
    const bool jump_off = jump_off_queued_ && (qt_.elapsed >= kPilotJumpOffSec || progress > 0.5f);
    const bool lowest   = active_params_.eye_height - (qt_.path.lip[2] - qt_.path.start[2]) < active_params_.mantle_eye[0];
    const bool give_up  = into < kPilotBack || (into <= kPilotInto && !up_done && progress < (lowest ? 0.3f : 0.4f));
    if (!jump_off && (!give_up || jump_off_queued_)) return false;

    qt_input_t cin{};
    cin.dt     = dt;
    cin.cancel = 1;
    qt_step(&qt_, &active_params_, cin);
    qt_.vel[0] = qt_.vel[1] = qt_.vel[2] = 0.0f;
    if (jump_off && up_done) {
        const float speed = in.sprint_held && in.wish_forward > 0.35f ? qm_params.sprint_speed : qm_params.max_speed;
        const float scale = wish_len > 1.0f ? speed / wish_len : speed;
        qt_.vel[0] = wish[0] * scale;
        qt_.vel[1] = wish[1] * scale;
        qt_.vel[2] = qm_params.jump_speed;
    } else if (jump_off) {
        qt_.vel[0] = wall_normal_.x * qm_params.wall_jump_out;
        qt_.vel[1] = wall_normal_.y * qm_params.wall_jump_out;
        qt_.vel[2] = qm_params.wall_jump_up;
    }
    clear_climb_tracking();
    regrab_cooldown_ = kPilotDropCooldown;
    apply_handoff_to_qm(dt, QT_CANCEL, jump_off, qm_state, qm_params, res);
    if (jump_off) {
        res.technique      = TraversalTechnique::MantleJump;
        qm_state.jumped    = 1;
        qm_state.wall_weak = 0;
    }
    return true;
}

// Apex: jump and letting go during a climb or mantle. Returns true when it ended here.
bool ApexTraversal::step_legend_input(float dt, const TraversalInput& in, const float wish[2], float wish_len,
                                      qm_state_t& qm_state, const qm_params_t& qm_params, TraversalStepResult& res) {
    const bool  climbing = qt_.elapsed + 1e-7 < qt_.climb_sec;
    const bool  up_done  = qt_.elapsed + 1e-7 >= qt_.lift_sec;
    const float into     = -(wish[0] * wall_normal_.x + wish[1] * wall_normal_.y);
    auto stop = [&] {
        qt_input_t cin{};
        cin.dt     = dt;
        cin.cancel = 1;
        qt_step(&qt_, &active_params_, cin);
        clear_climb_tracking();
    };
    if (climbing) {
        if (!in.jump_pressed || !qm_params.wall_bounce_enabled) return false;
        stop();
        regrab_cooldown_ = kApexStartWait;
        leave_climb_by_jump(qm_state, qm_params);
        return true;
    }
    if (in.jump_pressed && up_done) {
        // Mantle jump: a normal jump off the ledge at running speed. The next tick can make it a superglide.
        const bool  sprint = in.sprint_held && in.wish_forward > 0.35f;
        const float scale  = (sprint ? qm_params.sprint_speed : qm_params.max_speed) / std::max(wish_len, 1.0f);
        stop();
        qt_.vel[0] = wish[0] * scale;
        qt_.vel[1] = wish[1] * scale;
        qt_.vel[2] = qm_params.jump_speed;
        regrab_cooldown_ = kApexStartWait;
        apply_handoff_to_qm(dt, QT_IDLE, true, qm_state, qm_params, res);
        qm_state.jumped       = 1;
        qm_state.left_by_jump = 1;
        qm_state.has_landed   = 0;
        qm_state.air_sec      = 0.0f;
        qm_state.fall_speed   = 0.0f;
        res.technique         = TraversalTechnique::MantleJump;
        if (in.crouch_pressed) {
            res.sg_grade = SuperglideGrade::SameTick;
        } else {
            if (!sprint) res.sg_grade = SuperglideGrade::NoSprint;
            glide_wait_sec_ = 0.0f;
        }
        return true;
    }
    if (in.jump_pressed && into <= kPilotInto) {
        stop(); // kicks off the wall; no lurch
        qt_.vel[0] = wall_normal_.x * kApexKickOut;
        qt_.vel[1] = wall_normal_.y * kApexKickOut;
        qt_.vel[2] = kApexKickUp;
        regrab_cooldown_ = kApexDropWait;
        apply_handoff_to_qm(dt, QT_CANCEL, false, qm_state, qm_params, res);
        qm_state.jumped = 1;
        return true;
    }
    const double early = qt_.lift_sec - qt_.elapsed;
    if (in.jump_pressed && early <= kLateCrouchSec) {
        res.sg_grade    = SuperglideGrade::MissedWindow;
        res.sg_delta_ms = -static_cast<float>(early * 1000.0);
    }
    const bool lowest = active_params_.eye_height - (qt_.path.lip[2] - qt_.path.start[2] - qt_.climb_rise) < active_params_.mantle_eye[0];
    if (into < kPilotBack || (into <= kPilotInto && !hinted_ && !up_done && qt_progress(&qt_) < (lowest ? 0.3f : 0.4f))) {
        stop();
        qt_.vel[0] = qt_.vel[1] = qt_.vel[2] = 0.0f;
        regrab_cooldown_ = kApexDropWait;
        apply_handoff_to_qm(dt, QT_CANCEL, false, qm_state, qm_params, res);
        return true;
    }
    return false;
}

// Jump during a wall climb: the solver's wall bounce does the launch in the same tick
void ApexTraversal::leave_climb_by_jump(qm_state_t& qm_state, const qm_params_t& qm_params) const {
    qm_state.wall_climbing     = 1;
    qm_state.wall_bounce_timer = 0.0f;
    qm_state.gravity_owed      = 0.0f;
    if (qm_params.wall_bounce_facing_loss <= 0.0f) { // our own bounce looks for the wall along the velocity or the input
        qm_state.vel[0] = wall_normal_.x * -0.6f;
        qm_state.vel[1] = wall_normal_.y * -0.6f;
    }
}

// Apex superglide: crouch pressed one tick after a mantle jump starts a boosted slide in the air
void ApexTraversal::step_glide_wait(float dt, const ApexTraversalConfig& cfg, const TraversalInput& in,
                                    qm_state_t& qm_state, const qm_params_t& qm_params, TraversalStepResult& res) {
    glide_wait_sec_ += dt;
    if (in.crouch_pressed) {
        const float ms     = glide_wait_sec_ * 1000.0f;
        const bool  strict = glide_wait_sec_ <= 1.5f * dt;
        res.sg_delta_ms    = ms;
        if (!strict && ms > cfg.superglide_assist_ms + 1e-3f) {
            res.sg_grade = SuperglideGrade::LateCrouch;
        } else if (!qm_start_air_slide(&qm_params, &qm_state)) {
            res.sg_grade = SuperglideGrade::NoSprint;
        } else {
            res.sg_grade         = strict ? SuperglideGrade::HitStrict : SuperglideGrade::HitAssisted;
            res.technique        = TraversalTechnique::Superglide;
            res.qt_event         = QT_SUPERGLIDE;
            res.launch_speed_mps = qm_state.horiz_speed;
        }
        glide_wait_sec_ = -1.0f;
    } else if (glide_wait_sec_ > kLateCrouchSec || in.on_ground) {
        glide_wait_sec_ = -1.0f;
    }
}

bool ApexTraversal::is_climbing() const {
    return wall_climb_ || (qt_.active != 0 && (qt_.elapsed + 1e-7 < qt_.lift_sec));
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
    qm_state.last_vel[0]  = qt_.vel[0]; // the speed from before the mantle is no wall contact
    qm_state.last_vel[1]  = qt_.vel[1];
    qm_state.gravity_owed = 0.0f;

    qm_state.sliding           = 0;
    qm_state.wall_running      = 0;
    qm_state.wall_coyote_timer = 0.0f;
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
    start_cooldown_ = std::max(0.0f, start_cooldown_ - dt);

    if (glide_wait_sec_ >= 0.0f) {
        step_glide_wait(dt, cfg, in, qm_state, qm_params, res);
        if (res.technique == TraversalTechnique::Superglide) return res;
    }

    // Compute world-space horizontal wish direction matching qm_physics.h yaw basis
    float fwd[2] = {0.0f, 1.0f};
    float rgt[2] = {1.0f, 0.0f};
    // With free look, a wall run is steered by the yaw its keys refer to; a passing glance at the wall is no mantle
    const bool looking_away = !qt_.active && qm_params.wall_run_free_look && qm_state.wall_running && qm_state.look_active;
    qm_yaw_basis(looking_away ? qm_state.move_yaw : in.cam_yaw_rad, fwd, rgt);
    const float wish_world_x = fwd[0] * in.wish_forward + rgt[0] * in.wish_right;
    const float wish_world_y = fwd[1] * in.wish_forward + rgt[1] * in.wish_right;
    const float wish_len     = std::hypot(wish_world_x, wish_world_y);
    const Vec3  feet_pos{qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};

    qt_params_t qt = cfg.game_climb ? apex_game_climb(cfg.qt) : cfg.qt;
    if (cfg.game_climb) {
        if (qm_state.wall_bounced != 0) {
            ground_z_ -= kClimbGainLoss;
            qm_state.wall_bounced = 0; // counted; no solver step clears it while climbing
        }
        if (!has_ground_ || feet_pos.z < ground_z_ || (in.on_ground && !wall_climb_)) {
            ground_z_   = feet_pos.z;
            has_ground_ = true;
        }
        // A jump first reaches up to 47 units (1.19 m) higher; a mantle alone is always possible
        qt.max_rise = std::max(kApexMantleRise, climb_base(feet_pos.z) + kClimbHeight + kApexMantleRise - feet_pos.z);
    }
    bool from_wall_climb = false;
    if (wall_climb_) {
        const float wish[2] = {wish_world_x, wish_world_y};
        if (!cfg.enabled || !cfg.game_climb || in.cancel_pressed) {
            wall_climb_ = false;
            return res;
        }
        LedgeProbeResult ledge{};
        const Vec3 into_wall = wall_normal_ * -1.0f;
        const bool pushing   = wish_world_x * into_wall.x + wish_world_y * into_wall.y > 0.25f;
        const bool jump_now  = in.jump_pressed && qm_params.wall_bounce_enabled && qm_state.wall_bounce_timer <= dt;
        if (jump_now) {
            // The normal movement step does the wall bounce, with the same launch as anywhere else
            wall_climb_ = false;
            leave_climb_by_jump(qm_state, qm_params);
            return res;
        }
        if (!pushing || in.crouch_pressed || !world.probe_ledge(feet_pos, into_wall, kApexMantleRise, ledge)) {
            return step_wall_climb(dt, cfg, world, qm_state, qm_params, in, fwd, wish);
        }
        wall_climb_ = false; // a ledge came into reach: mantle it below
        qt.max_rise      = kApexMantleRise;
        regrab_cooldown_ = 0.0f;
        from_wall_climb  = true;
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

        if (!cfg.enabled || regrab_cooldown_ > 0.0f || (cfg.airborne_only && in.on_ground && !cfg.pilot_rules)) {
            return res;
        }

        // Check whether player intent should initiate a climb/mantle
        const bool explicit_forward = in.wish_forward > 0.25f;
        const bool jump_intent      = in.jump_held || in.jump_pressed;
        const bool backing_away     = in.wish_forward < -0.25f;
        const bool crouch_blocking  = in.on_ground && (in.crouch_held || qm_state.sliding != 0) && !in.auto_mantle_hint;

        bool want_probe = false;
        if (in.auto_mantle_hint || from_wall_climb) {
            want_probe = true;
        } else if (!backing_away && !crouch_blocking) {
            if (cfg.auto_mantle_on_forward) {
                want_probe = (!in.on_ground && (explicit_forward || jump_intent)) ||
                             (in.on_ground && (jump_intent || explicit_forward));
            } else {
                want_probe = jump_intent;
            }
        }

        if (!want_probe || (cfg.game_climb && in.wish_forward < kApexForward && !in.auto_mantle_hint && !from_wall_climb)) {
            return res;
        }

        const bool look_first = cfg.max_push_angle_deg > 0.0f;
        const Vec3 view_dir{fwd[0], fwd[1], 0.0f};
        const Vec3 push_dir = from_wall_climb ? wall_normal_ * -1.0f : (wish_len > 0.1f)
            ? Vec3{wish_world_x / wish_len, wish_world_y / wish_len, 0.0f}
            : view_dir;
        const Vec3& probe_dir = look_first ? view_dir : push_dir;

        LedgeProbeResult probe{};
        const float wish_xy[2] = {wish_world_x, wish_world_y};
        if (cfg.pilot_rules) {
            if (!pilot_mantle_probe(cfg, world, qm_state, in, fwd, wish_xy, wish_len, dt, probe)) return res;
        } else if (!world.probe_ledge(feet_pos, probe_dir, qt.max_rise, probe)) {
            const float wish[2] = {wish_world_x, wish_world_y};
            if (cfg.game_climb && !in.on_ground && !in.crouch_held && explicit_forward && !in.jump_pressed &&
                (cfg.auto_mantle_on_forward || jump_intent) &&
                try_start_wall_climb(world, qm_state, fwd, wish, wish_len)) {
                return step_wall_climb(dt, cfg, world, qm_state, qm_params, in, fwd, wish);
            }
            return res;
        }

        if (look_first && !cfg.pilot_rules &&
            (wish_len <= 0.1f || !pilot_wants_mantle(cfg, probe.wall_normal, fwd, push_dir, qm_state.vel, qm_state.wall_running != 0))) {
            return res;
        }

        if (cfg.game_climb && !in.auto_mantle_hint && !from_wall_climb && wish_len > 0.1f) {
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
        if (cfg.game_climb) active_params_.window_sec = qt_.pull_sec; // jump counts on the whole way forward
        hinted_            = in.auto_mantle_hint;
        boost_queued_      = false;
        wall_normal_       = probe.wall_normal;
        last_wall_normal_  = probe.wall_normal;
        mantle_jump_timer_ = 0.0f;
        clear_climb_tracking();
        start_cooldown_  = kPilotStartCooldown;
        jump_off_queued_ = false;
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
    bool       tick_boost_pressed  = (just_started || !cfg.launches) ? false : in.boost_pressed;
    if (cfg.game_climb && active_params_.ledge_full_rise > 0.0f) {
        // The game's way forward is short: hold the press until the second half, or the boost starts before the ledge
        boost_queued_      = boost_queued_ || (in_pull && tick_boost_pressed);
        tick_boost_pressed = boost_queued_ && left <= 0.5 * static_cast<double>(active_params_.pull_sec);
    }

    if (cfg.pilot_rules && cfg.enabled && !in.cancel_pressed && !just_started && active_params_.ledge_full_rise > 0.0f) {
        const float wish_xy[2] = {wish_world_x, wish_world_y};
        if (step_pilot_input(dt, in, wish_xy, wish_len, qm_state, qm_params, res)) return res;
    }

    if (cfg.game_climb && cfg.enabled && !in.cancel_pressed && !just_started && active_params_.ledge_full_rise > 0.0f) {
        const float wish_xy[2] = {wish_world_x, wish_world_y};
        if (step_legend_input(dt, in, wish_xy, wish_len, qm_state, qm_params, res)) return res;
    }

    // Determine whether this tick cancels climb/mantle (explicit cancel, disabled, S back-off, or crouch cancel)
    const bool external_cancel = !cfg.enabled || in.cancel_pressed;
    const bool back_cancel     = !just_started && !cfg.pilot_rules && (in.wish_forward < -0.5f);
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

        if (user_cancel && cfg.enabled && cfg.mantle_jump_window_sec > 0.0f && !cfg.game_climb) {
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
        if (cfg.pilot_rules || cfg.game_climb) {
            // Both games hand over at walking, sprinting or crouching speed, or standing still; the entry speed is gone
            const float into  = -(wish_world_x * wall_normal_.x + wish_world_y * wall_normal_.y);
            const float speed = in.crouch_held ? qm_params.crouch_speed
                : in.sprint_held && in.wish_forward > 0.35f ? qm_params.sprint_speed : qm_params.max_speed;
            const float scale = into > 0.0f ? (wish_len > 1.0f ? speed / wish_len : speed) : 0.0f;
            qt_.vel[0] = wish_world_x * scale;
            qt_.vel[1] = wish_world_y * scale;
            qt_.vel[2] = 0.0f;
        }
        res.technique = TraversalTechnique::Mantle;
        apply_handoff_to_qm(dt, QT_FINISH, false, qm_state, qm_params, res);
        return res;
    }

    sync_ongoing(dt, qm_state);

    res.active    = true;
    res.qt_event  = ev;
    res.technique = (ev == QT_MANTLE) ? TraversalTechnique::Mantle : TraversalTechnique::Climb;
    return res;
}

// Ongoing climb or mantle tick: keep qm_state synchronized and age suspended cooldowns
void ApexTraversal::sync_ongoing(float dt, qm_state_t& qm_state) const {
    qm_state.pos[0] = qt_.pos[0];
    qm_state.pos[1] = qt_.pos[1];
    qm_state.pos[2] = qt_.pos[2];
    qm_state.vel[0] = qt_.vel[0];
    qm_state.vel[1] = qt_.vel[1];
    qm_state.vel[2] = qt_.vel[2];
    qm_state.gravity_owed      = 0.0f;
    qm_state.sliding           = 0;
    qm_state.wall_running      = 0;
    qm_state.wall_coyote_timer = 0.0f;
    qm_state.coyote_timer      = 0.0f;
    qm_state.jump_buffer_timer = 0.0f;
    qm_state.tap_strafe_timer  = std::max(0.0f, qm_state.tap_strafe_timer - dt);
    qm_state.slide_cooldown    = std::max(0.0f, qm_state.slide_cooldown - dt);
    qm_state.wall_bounce_timer = std::max(0.0f, qm_state.wall_bounce_timer - dt);
    qm_state.horiz_speed       = qm_horiz_speed(qm_state.vel);
}

// Height the climb is measured from: where it started, but no higher than the total gain allows
float ApexTraversal::climb_base(float feet_z) const {
    return std::min(feet_z, ground_z_ + kClimbMaxGain - kClimbTopHop - kClimbHeight);
}

bool ApexTraversal::probe_climb_wall(const PhysicsWorld& world, Vec3 feet_pos, Vec3 dir, float max_gap,
                                     Vec3& out_normal, float& out_gap) const {
    // Chest first, then knee height so the climb holds until the feet reach the top edge
    for (float drop : {0.0f, 0.55f}) {
        qm_wall_probe_result_t hit{};
        if (!world.probe_wall(feet_pos - Vec3{0.0f, 0.0f, drop}, dir, max_gap, &hit)) continue;
        const float len = std::hypot(hit.normal[0], hit.normal[1]);
        if (len < 1e-4f) continue;
        out_normal = {hit.normal[0] / len, hit.normal[1] / len, 0.0f};
        out_gap    = hit.distance_m;
        return true;
    }
    return false;
}

bool ApexTraversal::try_start_wall_climb(const PhysicsWorld& world, const qm_state_t& qm_state,
                                         const float fwd[2], const float wish[2], float wish_len) {
    if (wish_len <= 0.1f || qm_state.vel[2] > kClimbStartRise) return false;
    const Vec3 feet{qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};
    // Game rule: feet at most 147 units above the floor height, so a second climb needs a landing first
    if (climb_base(feet.z) + kClimbHeight - feet.z < kClimbMinLeft) return false;

    // Find the wall in front, then measure the gap straight at it
    Vec3  n{};
    float gap = 0.0f;
    if (!probe_climb_wall(world, feet, {fwd[0], fwd[1], 0.0f}, 0.9f, n, gap) ||
        !probe_climb_wall(world, feet, n * -1.0f, kClimbWallGap, n, gap)) {
        return false;
    }
    const float facing = -(fwd[0] * n.x + fwd[1] * n.y);
    const float push   = -(wish[0] * n.x + wish[1] * n.y);
    const float away   = qm_state.vel[0] * n.x + qm_state.vel[1] * n.y;
    if (facing <= kClimbFacing || push <= 0.25f || away > 0.05f) return false;

    std::memset(&qt_, 0, sizeof(qt_));
    for (int i = 0; i < 3; ++i) {
        qt_.pos[i] = qm_state.pos[i];
        qt_.vel[i] = qm_state.vel[i];
    }
    wall_climb_        = true;
    wall_normal_       = n;
    last_wall_normal_  = n;
    climb_base_z_      = climb_base(feet.z);
    climb_time_        = 0.0f;
    push_away_time_    = 0.0f;
    mantle_jump_timer_ = 0.0f;
    clear_climb_tracking();
    return true;
}

TraversalStepResult ApexTraversal::step_wall_climb(
    float                      dt,
    const ApexTraversalConfig& cfg,
    PhysicsWorld&              world,
    qm_state_t&                qm_state,
    const qm_params_t&         qm_params,
    const TraversalInput&      in,
    const float                fwd[2],
    const float                wish[2]) {
    (void)cfg;
    TraversalStepResult res{};
    const Vec3 feet{qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};
    const float top_z = climb_base_z_ + kClimbHeight;

    // Let go: the caller continues with normal air movement from here
    auto let_go = [&](Vec3 vel) {
        wall_climb_  = false;
        ground_z_   -= kClimbGainLoss;
        qt_.vel[0] = vel.x;
        qt_.vel[1] = vel.y;
        qt_.vel[2] = vel.z;
        apply_handoff_to_qm(dt, QT_CANCEL, false, qm_state, qm_params, res);
        return res;
    };

    Vec3  n   = wall_normal_;
    float gap = 0.0f;
    const bool has_wall = probe_climb_wall(world, feet, n * -1.0f, kClimbWallGap, n, gap) &&
                          dot(n, wall_normal_) >= kClimbWallTurn;
    if (has_wall) wall_normal_ = last_wall_normal_ = n;
    n = wall_normal_;
    const Vec3 along{-n.y, n.x, 0.0f};
    float side = qt_.vel[0] * along.x + qt_.vel[1] * along.y;
    float up   = qt_.vel[2];
    if (!has_wall) return let_go(along * side + Vec3{0.0f, 0.0f, up});

    const float push = -(wish[0] * n.x + wish[1] * n.y);
    push_away_time_  = push < -kClimbFacing ? push_away_time_ + dt : 0.0f;
    const bool facing = -(fwd[0] * n.x + fwd[1] * n.y) > kClimbFacing;
    const bool at_top = feet.z >= top_z;
    const bool floor  = up <= 0.0f && climb_time_ > 0.0f &&
                        world.raycast_world(feet + Vec3{0.0f, 0.0f, 0.25f}, {0.0f, 0.0f, -1.0f}, 0.30f).hit;
    const bool slipped = climb_time_ > kClimbSlipSec && up < kClimbSlipSpeed;
    if (at_top || !facing || in.crouch_held || floor || slipped || push_away_time_ > kClimbPushAwaySec) {
        if (at_top) up += std::sqrt(2.0f * kGravity * kClimbTopHop);
        return let_go(along * side + n * kClimbFallAway + Vec3{0.0f, 0.0f, up});
    }

    // Up the wall: the speed fades from start to end over the climb height
    if (push > 0.05f) {
        const float left   = std::clamp((top_z - feet.z) / kClimbHeight, 0.0f, 1.0f);
        const float target = std::min(1.0f, push) * (kClimbSpeedEnd + (kClimbSpeedStart - kClimbSpeedEnd) * left);
        if (up < 0.0f) up = std::min(0.0f, up + kClimbDecel * dt);
        up = approach(up, target, (up < target ? kClimbAccel : kClimbDecel) * dt);
    } else {
        up -= kClimbIdleGravity * kGravity * dt;
    }
    const float side_target = std::clamp(wish[0] * along.x + wish[1] * along.y, -1.0f, 1.0f) * kClimbSideSpeed;
    const bool  speeding_up = side * side_target >= 0.0f && std::fabs(side) < std::fabs(side_target);
    side = approach(side, side_target, (speeding_up ? kClimbSideAccel : kClimbSideDecel) * dt);

    const float into = std::min(std::max(0.0f, gap - 0.03f) / dt, kClimbCloseSpeed);
    const Vec3  vel  = along * side - n * into + Vec3{0.0f, 0.0f, up};
    Vec3 actual{};
    if (!world.step_traversal_move(feet + vel * dt, false, actual)) {
        // Something is in the way (a ceiling or a corner): keep what movement was possible
        const Vec3 moved = (actual - feet) / dt;
        side = std::clamp(dot(moved, along), -std::fabs(side), std::fabs(side));
        up   = std::clamp(moved.z, std::min(up, 0.0f), std::max(up, 0.0f));
    }
    climb_time_ += dt;
    const Vec3 kept = along * side + Vec3{0.0f, 0.0f, up};
    qt_.pos[0] = actual.x; qt_.pos[1] = actual.y; qt_.pos[2] = actual.z;
    qt_.vel[0] = kept.x;   qt_.vel[1] = kept.y;   qt_.vel[2] = kept.z;
    sync_ongoing(dt, qm_state);

    res.active    = true;
    res.qt_event  = QT_CLIMB;
    res.technique = TraversalTechnique::Climb;
    return res;
}

} // namespace sb
