#pragma once

// Headless Apex Legends traversal adapter wrapping mods/quake-movement/core/qm_traversal.h.
// Pure C++20 with zero SDL/ImGui/OpenGL dependencies (links into sandbox_sim & sandbox_smoke_tests).

#include "math_types.h"
#include "physics_world.h"
#include "qm_physics.h"
#include "qm_traversal.h"

namespace sb {

struct ApexTraversalConfig {
    bool        enabled                 = true;
    qt_params_t qt                      = qt_defaults();
    float       superglide_assist_ms    = 0.0f;  // 0 = strict 1-tick QT_SUPERGLIDE; >0 = practice assist window (ms)
    float       mantle_jump_window_sec  = 0.28f; // window after mantle cancel during which Jump executes a mantle jump
    float       mantle_jump_horiz_speed = 11.5f; // horizontal launch speed on mantle jump (m/s)
    float       mantle_jump_up_speed    = 9.2f;  // upward Z launch speed on mantle jump (m/s)
    bool        auto_mantle_on_forward  = true;  // initiate climb/mantle when moving/airborne into climbable wall
    // Titanfall 2 mantling; the defaults leave Apex traversal unchanged.
    bool        airborne_only           = false; // never start from the ground
    float       max_push_angle_deg      = 0.0f;  // >0: only when looking within this angle of straight at the wall
    float       max_side_speed          = 0.0f;  // >0: speed along the wall allowed at that angle (m/s); grows as the view gets squarer
    bool        launches                = true;  // superglide / ledge boost / timing grades
    // Apex preset: climb, mantle timing, mantle jump and superglide by the game's rules instead of the sliders
    // (APEX_INTEGRATION.md). superglide_assist_ms and the ledge boost still count.
    bool        game_climb              = false;
    // Titanfall 2: start conditions, timing and exits read from the game (TITANFALL_INTEGRATION.md)
    bool        pilot_rules             = false;
    bool        wall_run_first          = false; // with pilot_rules: keep our angle and speed limits on top, so glancing passes wall run
};

enum class SuperglideGrade : int {
    None = 0,
    HitStrict,
    HitAssisted,
    EarlyCrouch,
    LateCrouch,
    SameTick,
    NoSprint,
    MissedWindow,
};

enum class TraversalTechnique : int {
    None = 0,
    Climb,
    Mantle,
    LedgeBoost,
    MantleJump,
    Superglide,
};

inline const char* superglide_grade_name(SuperglideGrade g) {
    switch (g) {
    case SuperglideGrade::HitStrict:    return "SUPERGLIDE (STRICT)";
    case SuperglideGrade::HitAssisted:  return "SUPERGLIDE (ASSIST)";
    case SuperglideGrade::EarlyCrouch:  return "EARLY CROUCH";
    case SuperglideGrade::LateCrouch:   return "LATE CROUCH";
    case SuperglideGrade::SameTick:     return "SAME TICK";
    case SuperglideGrade::NoSprint:     return "NO SPRINT";
    case SuperglideGrade::MissedWindow: return "MISSED WINDOW";
    case SuperglideGrade::None:
    default:                            return "";
    }
}

inline const char* traversal_technique_name(TraversalTechnique t) {
    switch (t) {
    case TraversalTechnique::Climb:      return "Climb";
    case TraversalTechnique::Mantle:     return "Mantle";
    case TraversalTechnique::LedgeBoost: return "Ledge Boost";
    case TraversalTechnique::MantleJump: return "Mantle Jump";
    case TraversalTechnique::Superglide: return "Superglide";
    case TraversalTechnique::None:
    default:                             return "None";
    }
}

// Climb and mantle timing of a stock legend; keeps the launch speeds and window of `base`
// (sources: mods/quake-movement/APEX_INTEGRATION.md)
qt_params_t apex_game_climb(qt_params_t base);

// Mantle setup used by the Titanfall 2 preset (sources: mods/quake-movement/TITANFALL_INTEGRATION.md)
// original: our first port's mantle
ApexTraversalConfig pilot_mantle_defaults(bool original = false);

struct TraversalInput {
    float wish_forward     = 0.0f;  // -1..+1 (W=+1, S=-1)
    float wish_right       = 0.0f;  // -1..+1 (D=+1, A=-1)
    float cam_yaw_rad      = 0.0f;  // 0 = +Y, +CCW around +Z (matches qm_physics.h)
    bool  sprint_held      = false;
    bool  jump_held        = false;
    bool  jump_pressed     = false;
    bool  crouch_held      = false;
    bool  crouch_pressed   = false;
    bool  boost_pressed    = false;
    bool  cancel_pressed   = false; // explicit external cancel (e.g. grapple attach)
    bool  on_ground        = false;
    bool  auto_mantle_hint = false; // e.g. post-grapple auto-mantle grace window
};

struct TraversalStepResult {
    bool               active             = false;
    qt_event_t         qt_event           = QT_IDLE;
    TraversalTechnique technique          = TraversalTechnique::None;
    SuperglideGrade    sg_grade           = SuperglideGrade::None;
    float              sg_delta_ms        = 0.0f;  // signed: <0 = crouch before jump / early; >0 = ms after jump
    bool               handoff_to_qm      = false; // true on exit -> caller runs qm_step with move_press = -1
    bool               grant_lurch_window = false; // true on superglide, ledge boost, or mantle jump
    float              launch_speed_mps   = 0.0f;
    bool               landed_on_top      = false; // true specifically on QT_FINISH
};

class ApexTraversal {
public:
    ApexTraversal() { reset(); }

    void reset();

    bool  is_active() const { return qt_.active != 0 || wall_climb_; }
    bool  is_climbing() const;
    bool  is_mantling() const;
    float mantle_progress_01() const;
    bool  in_superglide_window() const;
    float window_remaining_sec() const;
    float pull_sec() const { return active_params_.pull_sec; } // of the active mantle

    bool  can_mantle_jump() const { return !is_active() && mantle_jump_timer_ > 0.0f; }
    float mantle_jump_remaining_sec() const { return mantle_jump_timer_; }

    Vec3  position() const { return {qt_.pos[0], qt_.pos[1], qt_.pos[2]}; }
    Vec3  velocity() const { return {qt_.vel[0], qt_.vel[1], qt_.vel[2]}; }
    Vec3  wall_normal() const { return wall_normal_; }
    bool  is_wall_climbing() const { return wall_climb_; } // climbing with no ledge in reach yet

    const qt_state_t& qt_state() const { return qt_; }

    TraversalStepResult step(
        float                      dt,
        const ApexTraversalConfig& cfg,
        PhysicsWorld&              world,
        qm_state_t&                qm_state,
        const qm_params_t&         qm_params,
        const TraversalInput&      in);

private:
    void  clear_climb_tracking();
    bool  pilot_mantle_probe(const ApexTraversalConfig& cfg, const PhysicsWorld& world, const qm_state_t& qm_state,
                             const TraversalInput& in, const float fwd[2], const float wish[2], float wish_len, float dt,
                             LedgeProbeResult& out);
    bool  step_pilot_input(float dt, const TraversalInput& in, const float wish[2], float wish_len,
                           qm_state_t& qm_state, const qm_params_t& qm_params, TraversalStepResult& res);
    bool  step_legend_input(float dt, const TraversalInput& in, const float wish[2], float wish_len,
                            qm_state_t& qm_state, const qm_params_t& qm_params, TraversalStepResult& res);
    void  step_glide_wait(float dt, const ApexTraversalConfig& cfg, const TraversalInput& in, qm_state_t& qm_state,
                          const qm_params_t& qm_params, TraversalStepResult& res);
    void  leave_climb_by_jump(qm_state_t& qm_state, const qm_params_t& qm_params) const;
    float climb_base(float feet_z) const;
    bool  probe_climb_wall(const PhysicsWorld& world, Vec3 feet_pos, Vec3 dir, float max_gap,
                           Vec3& out_normal, float& out_gap) const;
    bool  try_start_wall_climb(const PhysicsWorld& world, const qm_state_t& qm_state,
                               const float fwd[2], const float wish[2], float wish_len);
    TraversalStepResult step_wall_climb(float dt, const ApexTraversalConfig& cfg, PhysicsWorld& world,
                                        qm_state_t& qm_state, const qm_params_t& qm_params,
                                        const TraversalInput& in, const float fwd[2], const float wish[2]);
    void  sync_ongoing(float dt, qm_state_t& qm_state) const;
    void apply_handoff_to_qm(
        float                dt,
        qt_event_t           ev,
        bool                 grant_lurch,
        qm_state_t&          qm_state,
        const qm_params_t&   qm_params,
        TraversalStepResult& res) const;

    qt_state_t  qt_{};
    qt_params_t active_params_ = qt_defaults();
    Vec3        wall_normal_{};

    // Superglide timing & practice assist state for the active climb/mantle
    bool   assist_armed_         = false;
    double jump_armed_time_sec_  = -1.0;
    double early_crouch_time_sec_ = -1.0;

    // Post-cancel mantle jump & re-grab cooldown state
    float mantle_jump_timer_ = 0.0f;
    Vec3  last_cancel_lip_{};
    Vec3  last_wall_normal_{};
    float regrab_cooldown_   = 0.0f;
    float ground_z_          = 0.0f;  // floor that climbs are measured from; lowered by falling and by each climb
    bool  has_ground_        = false;

    // Titanfall 2 rules
    double mantle_clock_     = 0.0;   // in 60ths of a second: which ledge height is tried next
    float  start_cooldown_   = 0.0f;
    bool   jump_off_queued_  = false;

    // Apex rules
    float glide_wait_sec_    = -1.0f; // since a mantle jump whose next crouch press may be a superglide; <0 = none
    bool  boost_queued_      = false; // ledge boost key pressed on the way forward; fires over the ledge
    bool  hinted_            = false; // started without a push, by the grapple's grace time

    // Climb up a wall with no ledge in reach (Apex preset only)
    bool  wall_climb_        = false;
    float climb_base_z_      = 0.0f;  // height the climb is measured from
    float climb_time_        = 0.0f;
    float push_away_time_    = 0.0f;
};

} // namespace sb
