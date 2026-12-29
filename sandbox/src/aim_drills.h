#pragma once

// Timed Aiming Range drill scenarios (Static Grid, Smooth Track, Vertical Ladder).
// Target size & spacing are specified in angular degrees from the shooter's eye, so difficulty is
// independent of FOV and render distance. Spawns come from a fixed seed so runs are repeatable.
// Pure simulation (no GL / SDL / ImGui): stepped on the fixed sim clock and unit-tested headlessly.

#include "math_types.h"
#include "range_common.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace sb {

enum class DrillType : int {
    StaticGrid = 0,
    SmoothTrack,
    VerticalLadder,
    Count
};
const char* drill_type_name(DrillType t);
const char* drill_type_key(DrillType t); // csv/cli token: grid | track | ladder

enum class DrillDifficulty : int {
    Easy = 0,
    Standard,
    Hard,
    Count
};
const char* drill_difficulty_name(DrillDifficulty d);

struct DrillPreset {
    float target_deg;       // angular diameter (edge-to-edge) of each target
    float spacing_deg;      // grid pitch / ladder vertical gap / track yaw amplitude
    float track_speed_deg_s; // peak angular speed for Smooth Track
};
DrillPreset drill_preset(DrillType type, DrillDifficulty diff);

struct DrillConfig {
    DrillType       type        = DrillType::StaticGrid;
    DrillDifficulty difficulty  = DrillDifficulty::Standard;
    uint32_t        seed        = 1337u;
    float           duration_s  = 30.0f;
    float           countdown_s = 2.0f;
    int             grid_alive  = 3;      // simultaneous Static Grid targets (1..5)
    float           distance_m  = 12.0f;  // nominal render distance (angular size is preserved)
    float           center_pitch_deg = 4.0f; // layout center above the horizon (keeps low targets off the floor)
};

struct DrillTarget {
    bool  alive          = false;
    float yaw_deg        = 0.0f;  // relative to the drill anchor (+ = right)
    float pitch_deg      = 0.0f;  // + = up
    float size_deg       = 2.0f;
    int   cell           = -1;
    float spawn_time     = 0.0f;
    bool  reached        = false; // crosshair has been on target
    float flash          = 0.0f;
    // Engagement tracking for over/undershoot classification
    float start_aim[2]   = {0.0f, 0.0f};
    bool  overshoot      = false;
    bool  undershoot     = false;
};

struct DrillMetrics {
    int   shots        = 0;
    int   hits         = 0;
    int   pellets_fired = 0;
    int   pellets_hit   = 0;
    int   kills        = 0;
    float elapsed_s    = 0.0f;
    float on_target_s  = 0.0f;
    int   overshoot_h  = 0;
    int   overshoot_v  = 0;
    int   undershoot_h = 0;
    int   undershoot_v = 0;
    std::vector<float> ttt_s; // spawn -> crosshair first on target
    std::vector<float> ttk_s; // spawn -> kill

    float accuracy_pct() const { return shots > 0 ? 100.0f * static_cast<float>(hits) / static_cast<float>(shots) : 0.0f; }
    float pellet_hit_pct() const { return pellets_fired > 0 ? 100.0f * static_cast<float>(pellets_hit) / static_cast<float>(pellets_fired) : 0.0f; }
    float on_target_pct() const { return elapsed_s > 0.0f ? 100.0f * on_target_s / elapsed_s : 0.0f; }
    float mean_ttt_ms() const;
    float mean_ttk_ms() const;
};

// Scoring: Grid/Ladder = kills x accuracy x 100 (rewards speed and discipline); Track = on-target % x 10.
int drill_score(DrillType type, const DrillMetrics& m);

struct DrillSummary {
    bool            valid      = false;
    DrillType       type       = DrillType::StaticGrid;
    DrillDifficulty difficulty = DrillDifficulty::Standard;
    uint32_t        seed       = 0;
    float           duration_s = 0.0f;
    DrillPreset     preset{};
    DrillMetrics    metrics{};
    int             score      = 0;
    int             previous_best = -1; // -1 = no previous run
    bool            new_best   = false;
};

enum class DrillPhase : int { Idle = 0, Countdown, Running, Finished };

class DrillSession {
public:
    // anchor_eye: shooter eye at start; anchor_yaw_rad: forward yaw (qm convention) for the layout.
    void start(const DrillConfig& cfg, Vec3 anchor_eye, float anchor_yaw_rad);
    void stop();       // abort without a summary
    void dismiss();    // Finished -> Idle

    // Fixed-step update. eye/aim_dir = current shooter eye & crosshair (shot) direction.
    void step(float dt, Vec3 eye, Vec3 aim_dir);
    // Register a fired round. world_max_dist = distance to first static-world hit (occlusion).
    // Returns index of the hit target or -1.
    int on_shot(Vec3 eye, Vec3 dir_unit, float world_max_dist);
    // Register a multi-pellet blast (shotgun): counts as 1 shot (1 hit if any pellet hits),
    // records per-pellet hits, and returns the number of pellets that hit.
    int on_shot_pellets(Vec3 eye, const std::vector<Vec3>& dirs, const std::vector<float>& world_max_dists,
                        std::vector<float>* out_hit_dists = nullptr, std::vector<int>* out_hit_indices = nullptr);
    // The same for a shot whose bolts are still on their way: the pull when it is fired, then every bolt that reaches a target.
    void on_bolts_fired(int bolts);
    void on_bolt_hit(int index, bool first_of_pull);
    // Nearest-hit distance of a ray against live drill targets (for tracers); <0 if none.
    float raycast(Vec3 eye, Vec3 dir_unit, float max_dist, int* out_index = nullptr, float grow = 0.0f) const;

    DrillPhase phase() const { return phase_; }
    bool  active() const { return phase_ == DrillPhase::Countdown || phase_ == DrillPhase::Running; }
    float time_left() const;
    float countdown_left() const { return phase_ == DrillPhase::Countdown ? countdown_ : 0.0f; }
    const DrillConfig&  config() const { return cfg_; }
    const DrillPreset&  preset() const { return preset_; }
    const DrillMetrics& metrics() const { return metrics_; }
    const DrillSummary& summary() const { return summary_; }
    DrillSummary&       summary_mut() { return summary_; }
    const std::vector<DrillTarget>& targets() const { return targets_; }
    bool  aim_on_target() const { return aim_on_target_; }
    int   spawn_count() const { return spawn_count_; }

    // World placement of a target (plate facing the anchor eye)
    void target_world_box(const DrillTarget& t, Vec3& center, Vec3& half, float& yaw_rad) const;
    // Crosshair angles in anchor space (deg)
    void aim_angles(Vec3 aim_dir, float out_deg[2]) const;

    void append_render_boxes(std::vector<RenderBox>& out) const;

private:
    void spawn_grid_target(int slot);
    void spawn_ladder_target(int slot);
    void finish();
    void kill_target(int idx);
    void rebaseline_engagements();
    void track_engagement(DrillTarget& t, const float aim[2], float aim_speed_deg_s);
    Vec3 dir_from_angles(float yaw_deg, float pitch_deg) const;

    DrillConfig  cfg_{};
    DrillPreset  preset_{};
    DrillPhase   phase_ = DrillPhase::Idle;
    RangeRng     rng_{1337u};
    Vec3         anchor_eye_{};
    float        anchor_yaw_ = 0.0f;
    float        countdown_ = 0.0f;
    float        time_ = 0.0f;   // running clock (0 at end of countdown)
    std::vector<DrillTarget> targets_;
    DrillMetrics metrics_{};
    DrillSummary summary_{};
    bool         aim_on_target_ = false;
    float        last_aim_[2]   = {0.0f, 0.0f};
    bool         have_last_aim_ = false;
    float        aim_sample_age_ = 0.0f;
    float        last_aim_speed_ = 0.0f;
    int          spawn_count_   = 0;
    int          ladder_sign_   = 1;
    int          last_cell_     = -1;
};

// ---- CSV logging (one row per finished run; settings snapshot for A/B comparison) ----
using DrillSettingsSnapshot = std::vector<std::pair<std::string, std::string>>;

std::string drill_csv_header(const DrillSettingsSnapshot& snap);
std::string drill_csv_row(const DrillSummary& s, const std::string& timestamp, const DrillSettingsSnapshot& snap);
// Appends (writing the header when the file is new/empty). Returns false on I/O failure.
bool append_drill_csv(const std::string& path, const DrillSummary& s, const std::string& timestamp,
                      const DrillSettingsSnapshot& snap);
// Best score per (drill, difficulty) parsed from an existing CSV; -1 where no run exists.
void load_drill_bests_csv(const std::string& path,
                          int out_best[static_cast<int>(DrillType::Count)][static_cast<int>(DrillDifficulty::Count)]);

} // namespace sb
