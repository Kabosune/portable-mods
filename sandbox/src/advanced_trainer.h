#pragma once

// Advanced Aim Trainer (separate wing from the classic Aiming Range).
// Covers all 6 core skill categories + vertical flicks + movement aiming with angular sizing,
// deterministic seeds, adaptive difficulty (~75% success), auto-routine queueing, live trail
// & metric overlays, and full mods/aim-analytics integration (JSON + CSV persistence).
// Pure simulation (no GL / SDL / ImGui) so it is unit-tested headlessly in sandbox_smoke_tests.

#include "aim_analytics.h"
#include "brush_stroke.h"
#include "math_types.h"
#include "range_common.h"
#include "range_dummy.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

enum class AdvScenarioId : int {
    StaticClicking = 0,    // 3 static targets on wide angular grid, 1-shot kill
    DynamicClicking,       // 3 bouncing/drifting targets, 1-shot kill (tests early/late timing)
    PreciseTracking,       // 1 smooth sinusoidal/Lissajous target (tests smoothness & lead/lag)
    ReactiveTracking,      // 1 fast ADAD target with unpredictable reversals (tests reversal reaction)
    SpeedSwitching,        // 4 low-HP targets, rapid multi-target switching
    EvasiveSwitching,      // 3 dodging mid-HP targets, tracking + switching
    VerticalFlicks,        // Alternating steep high/low + diagonal targets (vertical / gyro V%)
    MovementAiming,        // Strafing target + player movement deck (counter-strafe & moving acc)
    BrushStroke,           // 1 round target gliding on smooth wavy "paintbrush" arcs around the player
    Count
};
constexpr int kAdvScenarioCount = static_cast<int>(AdvScenarioId::Count);

// UI display order for Aim Trainer scenarios (Brush Stroke first; enum IDs stay stable for saved history).
inline constexpr AdvScenarioId kAdvScenarioDisplayOrder[kAdvScenarioCount] = {
    AdvScenarioId::BrushStroke,
    AdvScenarioId::StaticClicking,
    AdvScenarioId::DynamicClicking,
    AdvScenarioId::PreciseTracking,
    AdvScenarioId::ReactiveTracking,
    AdvScenarioId::SpeedSwitching,
    AdvScenarioId::EvasiveSwitching,
    AdvScenarioId::VerticalFlicks,
    AdvScenarioId::MovementAiming,
};

const char*     adv_scenario_name(AdvScenarioId id);
const char*     adv_scenario_key(AdvScenarioId id);
const char*     adv_scenario_desc(AdvScenarioId id);
aa_skill_type_t adv_scenario_skill(AdvScenarioId id);
AdvScenarioId   adv_scenario_for_skill(aa_skill_type_t skill);
// Scenario of a recorded run: matched by scenario_name, falling back to the skill mapping.
AdvScenarioId   adv_scenario_for_summary(const aa_run_summary_t& summary);
// Continuous tracking scenarios (score = time on target, targets take no damage)
bool            adv_scenario_is_tracking(AdvScenarioId id);

enum class AdvDifficulty : int {
    Easy = 0,
    Standard,
    Hard,
    Count
};
const char* adv_difficulty_name(AdvDifficulty d);
float       adv_difficulty_scalar(AdvDifficulty d);

struct AdvTrainerConfig {
    AdvScenarioId scenario            = AdvScenarioId::BrushStroke;
    AdvDifficulty difficulty          = AdvDifficulty::Standard;
    bool          adaptive_difficulty = false;
    float         duration_s          = 30.0f;
    float         countdown_s         = 2.0f;
    uint32_t      seed                = 4242u;
    float         distance_m          = 14.0f; // nominal render distance in the studio bay
    float         center_pitch_deg    = 4.0f;

    // Brush Stroke tunables (see brush_stroke.h). Speed is scaled by the difficulty multiplier.
    float         brush_speed_deg_s    = 45.0f; // peak angular speed cap
    float         brush_min_speed_pct  = 55.0f; // speed floor, % of peak (never crawls)
    float         brush_yaw_amp_deg    = 60.0f; // horizontal sweep, +/- from forward
    float         brush_pitch_amp_deg  = 12.0f; // vertical wave, +/- around center_pitch_deg
    float         brush_smoothness     = 0.6f;  // 0 = quick waves & tight turns .. 1 = long gentle waves
    float         brush_size_deg       = 3.0f;  // target angular diameter
    bool          brush_trail          = true;  // faint fading trail behind the target
};

struct AdvTarget {
    int   id            = 0;
    bool  alive         = false;
    float yaw_deg       = 0.0f; // relative to trainer anchor (+ = right)
    float pitch_deg     = 0.0f; // + = up
    float vel_yaw       = 0.0f; // deg/s
    float vel_pitch     = 0.0f; // deg/s
    float size_deg      = 2.0f;
    float hp            = 1.0f;
    float max_hp        = 1.0f;
    int   cell          = -1;
    float flash         = 0.0f;
    float move_timer    = 0.0f;
    float strafe_dir    = 1.0f;
    float speed_deg_s   = 0.0f;
    bool  is_tracking   = false;
    bool  is_switching  = false;
    bool  is_primary    = false;
};

struct AdvTrailSample {
    float yaw_deg   = 0.0f;
    float pitch_deg = 0.0f;
    float age_s     = 0.0f;
};

struct AdvShotFeedback {
    bool  hit        = false;
    bool  killed     = false;
    int   target_id  = -1;
    float distance   = 0.0f;
    float damage     = 0.0f;
};

enum class AdvPhase : int { Idle = 0, Countdown, Running, Finished };

class AdvancedTrainer {
public:
    AdvancedTrainer();

    // Start a run anchored at eye / yaw (typically TeleportId::AdvancedTrainer).
    void start(const AdvTrainerConfig& cfg, Vec3 anchor_eye, float anchor_yaw_rad,
               const aa_settings_snapshot_t& settings_snap, double sim_time_sec);
    void stop();
    void dismiss();

    // Fixed-step update.
    void step(float dt, double sim_time_sec, Vec3 eye, Vec3 aim_dir,
              const float reticle_deg[2], float fov_deg, aa_input_device_t device,
              float raw_in_x, float raw_in_y, float player_speed_mps, bool on_ground);

    // Handle single or multi-pellet shot. Returns summary feedback.
    AdvShotFeedback on_shot_pellets(double sim_time_sec, Vec3 eye,
                                    const std::vector<Vec3>& dirs,
                                    const std::vector<float>& world_max_dists,
                                    int weapon_id, float pellet_damage, float player_speed_mps,
                                    std::vector<float>* out_hit_dists = nullptr,
                                    std::vector<bool>* out_hit_flags = nullptr);

    // The same for a shot whose bolts are still on their way: every bolt that reaches a target, then the whole pull once.
    AdvShotFeedback on_bolt_hit(int index, float damage);
    void on_bolts_over(double sim_time_sec, const BoltPull& pull);
    void clear_killed(double sim_time_sec); // new targets for those that on_bolt_hit killed

    // Raycast against live trainer targets (<0 if none).
    float raycast(Vec3 eye, Vec3 dir_unit, float max_dist, int* out_index = nullptr, float grow = 0.0f) const;

    // Auto-routine queue (built from weakest skills in session history)
    void start_auto_routine(Vec3 anchor_eye, float anchor_yaw_rad,
                            const aa_settings_snapshot_t& settings_snap, double sim_time_sec);
    bool has_next_routine_step() const;
    bool advance_auto_routine(Vec3 anchor_eye, float anchor_yaw_rad,
                              const aa_settings_snapshot_t& settings_snap, double sim_time_sec);
    int  routine_index() const { return routine_idx_; }
    int  routine_count() const { return routine_active_ ? routine_.count : 0; }
    bool routine_active() const { return routine_active_; }
    void cancel_routine() { routine_active_ = false; routine_idx_ = 0; }

    // Persistence (JSON session history + CSV log)
    bool load_history_json(const std::string& path);
    bool save_history_json(const std::string& path) const;
    bool append_run_csv(const std::string& path, const aa_run_summary_t& summary) const;

    // Accessors
    AdvPhase phase() const { return phase_; }
    bool     active() const { return phase_ == AdvPhase::Countdown || phase_ == AdvPhase::Running; }
    float    time_left() const;
    float    countdown_left() const { return phase_ == AdvPhase::Countdown ? countdown_ : 0.0f; }
    float    adaptive_diff_level() const { return diff_level_; }
    bool     aim_on_target() const { return aim_on_target_; }
    int      live_score() const;

    const AdvTrainerConfig& config() const { return cfg_; }
    const std::vector<AdvTarget>& targets() const { return targets_; }
    const std::vector<AdvTrailSample>& crosshair_trail() const { return trail_; }
    const aa_run_metrics_t& live_metrics() const { return live_metrics_; }
    const aa_run_summary_t& last_summary() const { return last_summary_; }
    const aa_replay_t&      last_worst_replay() const { return last_worst_replay_; }
    const aa_recommendation_t* last_tips() const { return last_tips_; }
    int                     last_tip_count() const { return last_tip_count_; }
    // Brush Stroke hold-on streaks (seconds continuously on target)
    float                   brush_streak_s() const { return brush_streak_s_; }
    float                   brush_best_streak_s() const { return brush_best_streak_s_; }
    const bs_path_t&        brush_path() const { return brush_path_; }
    aa_session_t&           session() { return session_; }
    const aa_session_t&     session() const { return session_; }

    // Personal best score for a scenario (-1 if none)
    int personal_best(AdvScenarioId scen) const;

    // Seed synthetic multi-session demo history (for --seed-demo-history visual verification)
    void seed_demo_history();

    void target_world_box(const AdvTarget& t, Vec3& center, Vec3& half, float& yaw_rad) const;
    void aim_angles(Vec3 aim_dir, float out_deg[2]) const;
    Vec3 dir_from_angles(float yaw_deg, float pitch_deg) const;
    void append_render_boxes(std::vector<RenderBox>& out) const;

    // Helper for recording a completed duel match into the shared session history
    void record_external_run(const aa_run_summary_t& summary, const aa_replay_t* worst_replay);

    // Optional live overlay flags
    bool show_crosshair_trail = true;
    bool show_live_strip      = true;

    // Finish timestamp callback / status
    std::string last_io_status;

private:
    void spawn_initial_targets(double sim_time_sec);
    void respawn_target(int slot, double sim_time_sec);
    void update_targets(float dt, double sim_time_sec);
    void maybe_adapt_difficulty(float dt);
    void finish(double sim_time_sec);
    void append_brush_render_boxes(std::vector<RenderBox>& out) const;
    aa_target_event_t make_target_event(const AdvTarget& t, double sim_time_sec) const;

    AdvTrainerConfig       cfg_{};
    AdvPhase               phase_          = AdvPhase::Idle;
    std::vector<int>       bolt_kills_;    // slots, until clear_killed
    RangeRng               rng_{4242u};
    Vec3                   anchor_eye_{};
    float                  anchor_yaw_     = 0.0f;
    float                  countdown_      = 0.0f;
    float                  elapsed_s_      = 0.0f;
    float                  diff_level_     = 1.0f;
    int                    next_target_id_ = 1;
    int                    last_cell_      = -1;
    int                    vert_sign_      = 1;
    bool                   aim_on_target_  = false;

    // Adaptive window accumulators
    float                  adapt_timer_s_  = 0.0f;
    int                    adapt_shots_    = 0;
    int                    adapt_hits_     = 0;
    float                  adapt_on_s_     = 0.0f;
    float                  adapt_tot_s_    = 0.0f;

    std::vector<AdvTarget>      targets_;
    std::vector<AdvTrailSample> trail_;

    aa_run_t               live_run_{};
    aa_run_metrics_t       live_metrics_{};
    aa_session_t           session_{};
    aa_run_summary_t       last_summary_{};
    aa_replay_t            last_worst_replay_{};
    aa_recommendation_t    last_tips_[AA_MAX_RECOMMENDATIONS]{};
    int                    last_tip_count_ = 0;

    // Brush Stroke state
    bs_path_t              brush_path_{};
    std::vector<AdvTrailSample> brush_trail_;
    float                  brush_trail_clock_   = 0.0f;
    float                  brush_streak_s_      = 0.0f;
    float                  brush_best_streak_s_ = 0.0f;

    aa_auto_routine_t      routine_{};
    bool                   routine_active_ = false;
    int                    routine_idx_    = 0;
};

} // namespace sb
