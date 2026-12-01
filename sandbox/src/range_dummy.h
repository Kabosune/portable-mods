#pragma once

// Human-proportioned strafing training dummy for the Aiming Range.
// Original box-built mannequin (~1.78 m) with per-zone hitboxes (head / upper body / lower body & limbs),
// player-like ADAD strafing with acceleration, seeded random timing, optional crouch/jump, and HP/respawn.
// Pure simulation (no GL / SDL) so it is stepped on the fixed sim clock and unit-tested headlessly.

#include "math_types.h"
#include "range_common.h"

#include <cstdint>
#include <vector>

namespace sb {

enum class DummyZone : int {
    Head = 0,
    UpperBody,   // neck, chest, abdomen
    LowerLimbs,  // pelvis, legs, arms
    Count
};
const char* dummy_zone_name(DummyZone z);

enum class DummyPattern : int {
    Static = 0,
    StrafeADAD,
    RandomWalk,
    Count
};
const char* dummy_pattern_name(DummyPattern p);

struct DummyPart {
    const char* name;
    Vec3        center; // Local standing space: feet at origin, facing -Y (toward the firing line), +Z up
    Vec3        half;
    DummyZone   zone;
    Vec3        color;
};

// Standing part table (head, neck, chest, abdomen, pelvis, 2x upper arm, 2x forearm, 2x thigh, 2x shin).
const std::vector<DummyPart>& dummy_parts();
constexpr float kDummyStandHeight = 1.78f;

// Distance presets measured from the Aiming Range firing line (Y = 14).
constexpr int kDummyDistancePresets[3] = {10, 25, 50};

struct StrafeDummyConfig {
    bool         enabled         = true;
    DummyPattern pattern         = DummyPattern::StrafeADAD;
    float        max_speed_mps   = 5.0f;   // player-like run speed (CS rifle ~5.4 m/s, walking ~2.5 m/s)
    float        accel_mps2      = 32.0f;  // ground accel/decel: full speed in ~0.15 s, counter-strafe stop ~0.15 s
    float        strafe_min_s    = 0.28f;  // random strafe-leg length range
    float        strafe_max_s    = 0.85f;
    float        jitter          = 0.35f;  // 0..1 reaction jitter: timing spread, random stops & fake-outs
    int          distance_m      = 10;     // 10 / 25 / 50 m lane
    float        lane_half_width = 4.0f;   // strafe extent either side of lane center
    bool         crouch          = false;  // random crouch-spam on direction changes
    bool         jump            = false;  // random jump-strafe on direction changes
    bool         hp_enabled      = true;   // HP + respawn (otherwise invulnerable, hits still counted)
    float        max_hp          = 100.0f;
    float        base_damage     = 30.0f;  // per hitscan round before zone multiplier
    float        head_mult       = 4.0f;
    float        upper_mult      = 1.0f;
    float        limb_mult       = 0.75f;
    float        respawn_s       = 1.2f;
    uint32_t     seed            = 1234u;
};

struct DummyHit {
    bool      hit      = false;
    float     distance = 0.0f;
    Vec3      point{};
    DummyZone zone     = DummyZone::UpperBody;
    int       part     = -1;
};

struct DummyShotResult {
    bool      hit    = false;
    DummyZone zone   = DummyZone::UpperBody;
    float     damage = 0.0f;
    bool      killed = false;
    float     ttk_s  = 0.0f; // first damage -> kill (valid when killed)
};

struct DummyStats {
    int   zone_hits[static_cast<int>(DummyZone::Count)] = {0, 0, 0};
    int   kills       = 0;
    float damage      = 0.0f;
    float last_ttk_s  = 0.0f;
    float best_ttk_s  = 0.0f;

    int   total_hits() const { return zone_hits[0] + zone_hits[1] + zone_hits[2]; }
    float headshot_pct() const {
        const int t = total_hits();
        return t > 0 ? 100.0f * static_cast<float>(zone_hits[0]) / static_cast<float>(t) : 0.0f;
    }
    void reset() { *this = DummyStats{}; }
};

class StrafeDummy {
public:
    StrafeDummyConfig cfg{};
    DummyStats        stats{};

    // Lane center feet position for the configured distance (firing line at Y = 14).
    static Vec3 lane_center_for_distance(int distance_m);

    // Re-seed RNG, re-center in lane, full HP. Keeps stats.
    void reset();
    // Advance movement on the fixed sim clock. viewer_pos = shooter eye (dummy turns to face it).
    void step(float dt, Vec3 viewer_pos);

    bool  alive() const { return hp_ > 0.0f || !cfg.hp_enabled; }
    bool  active() const { return cfg.enabled && alive(); }
    float hp() const { return hp_; }
    float respawn_timer() const { return respawn_timer_; }
    Vec3  feet_pos() const { return feet_; }
    Vec3  velocity() const { return vel_; }
    float yaw_rad() const { return yaw_; }
    float crouch_amount() const { return crouch_; }
    float sim_time() const { return sim_time_; }
    int   move_dir() const { return dir_; }

    // World-space transform of a part (yaw-oriented box), including crouch squash + jump offset.
    void part_world_box(int part_index, Vec3& center, Vec3& half) const;
    // World-space center of a zone's primary part (head / chest / pelvis) — handy for scripted aim.
    Vec3 zone_aim_point(DummyZone z) const;

    // Ray test against the per-zone hitboxes (only when active).
    DummyHit raycast(Vec3 origin, Vec3 dir_unit, float max_dist) const;
    // Apply damage/stats/flash for a confirmed hit.
    DummyShotResult apply_hit(const DummyHit& hit);

    void append_render_boxes(std::vector<RenderBox>& out) const;

    float flash_timer() const { return flash_timer_; }
    DummyZone flash_zone() const { return flash_zone_; }

    // Place the dummy directly (tests / scripted captures).
    void debug_set_state(Vec3 feet, float yaw_rad) { feet_ = feet; yaw_ = yaw_rad; }

private:
    void choose_next_leg(bool force_flip);
    float zone_mult(DummyZone z) const;

    RangeRng rng_{1234u};
    Vec3     feet_{0.0f, 24.0f, 0.0f};
    Vec3     lane_center_{0.0f, 24.0f, 0.0f};
    Vec3     vel_{};
    Vec3     wish_{};          // unit wish direction (0 when stopped)
    int      dir_          = 1;
    float    leg_timer_    = 0.0f;
    float    yaw_          = 0.0f;
    float    crouch_       = 0.0f;
    float    crouch_target_ = 0.0f;
    float    jump_z_       = 0.0f;
    float    jump_vz_      = 0.0f;
    float    hp_           = 100.0f;
    float    respawn_timer_ = 0.0f;
    float    first_dmg_time_ = -1.0f;
    float    sim_time_     = 0.0f;
    float    flash_timer_  = 0.0f;
    DummyZone flash_zone_  = DummyZone::UpperBody;
    bool     flash_kill_   = false;
};

} // namespace sb
