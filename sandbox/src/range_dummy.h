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
    int          distance_m      = 10;     // 10 / 25 / 50 m row
    float        lane_x          = 0.0f;   // lane center X (squad assigns one of three full-width lane slots)
    float        lane_half_width = 4.0f;   // strafe extent either side of lane center
    bool         crouch          = false;  // random crouch-spam on direction changes
    bool         jump            = false;  // random jump-strafe on direction changes
    bool         hp_enabled      = true;   // HP + respawn (otherwise invulnerable, hits still counted)
    float        max_hp          = 100.0f;
    float        base_damage     = 18.0f;  // per round before zone multiplier when the shooter passes none (weapon damage)
    float        head_mult       = 4.0f;
    float        upper_mult      = 1.0f;
    float        limb_mult       = 0.75f;
    float        respawn_s       = 1.2f;   // respawn delay after a kill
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

// One trigger pull whose bolts fly on their own. Damage lands bolt by bolt; the statistics count the pull once, when it is over
struct BoltPull {
    uint32_t  id           = 0;
    int       weapon       = 0;
    int       mode         = 0;    // what was being played at the shot
    Vec3      aim{};
    float     player_speed = 0.0f;
    int       fired = 0, in_air = 0, hits = 0, heads = 0;
    float     damage       = 0.0f;
    float     first_dist   = 0.0f;
    DummyZone best_zone    = DummyZone::LowerLimbs;
    int       target_id    = -1;   // of the advanced trainer
    bool      killed       = false;
    bool      counted      = false;
    bool  at_armour = false;      // meant for an armoured target: a miss is no practice either
    float armour_damage = 0.0f; // of the armoured targets, which are not in the statistics
};

constexpr int kDummyMaxWeapons = 48; // every sb::WeaponId

struct DummyStats {
    int   zone_hits[static_cast<int>(DummyZone::Count)] = {0, 0, 0};
    int   weapon_hits[kDummyMaxWeapons]  = {0, 0, 0};
    int   weapon_kills[kDummyMaxWeapons] = {0, 0, 0};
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

    // Row center feet position for a distance (firing line at Y = 14), X = 0.
    static Vec3 lane_center_for_distance(int distance_m);
    Vec3 lane_center() const { return lane_center_for_distance(cfg.distance_m) + Vec3{cfg.lane_x, 0.0f, 0.0f}; }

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

    // Ray test against the per-zone hitboxes (only when active). grow: every box is this much larger on each side
    DummyHit raycast(Vec3 origin, Vec3 dir_unit, float max_dist, float grow = 0.0f) const;
    // Apply damage/stats/flash for a confirmed hit. base_damage < 0 uses cfg.base_damage;
    // weapon = shooter's weapon index for per-weapon stats.
    DummyShotResult apply_hit(const DummyHit& hit, float base_damage = -1.0f, int weapon = 0);

    // Damage of a blast, fire or smoke: no zone, no bullet hit in the statistics. weapon < 0: not from a gun
    DummyShotResult apply_blast(float damage, int weapon = -1);
    // Velocity from a blast. The dummy flies and slides with it, but stays in its lane
    void shove(Vec3 dv);
    // A pull towards a point: call it every step while it lasts. vel is changed the way the pull wants it
    Vec3 drift() const { return {vel_.x + shove_.x, vel_.y + shove_.y, jump_vz_}; }
    void set_drift(Vec3 v);
    // On a rope: call it every step while it lasts. The dummy leaves its lane with that velocity, stays on the range floor and
    // walks back afterwards
    void reel(Vec3 v);
    bool strayed() const { return strayed_; }
    bool on_floor() const;
    int  life() const { return life_; } // another number after every reset and respawn
    void set_slow(float share) { slow_ = share; } // 0 = none, 1 = stands still. Holds until it is set again

    void append_render_boxes(std::vector<RenderBox>& out) const;

    float flash_timer() const { return flash_timer_; }
    DummyZone flash_zone() const { return flash_zone_; }

    // Place the dummy directly (tests / scripted captures).
    void debug_set_state(Vec3 feet, float yaw_rad) { feet_ = feet; yaw_ = yaw_rad; }

    float zone_mult(DummyZone z) const;

private:
    void choose_next_leg(bool force_flip);
    void take_damage(DummyShotResult& r, int weapon);
    void step_strayed(float dt);
    void face(Vec3 viewer_pos);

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
    Vec3     shove_{};         // from blasts and pulls, on top of its own walking
    float    slow_         = 0.0f;
    bool     strayed_      = false; // a rope took it out of its lane, or it is on its way back
    float    reeled_sec_   = 0.0f;  // the rope still holds it this long without another reel()
    int      life_         = next_target_life();
    float    hp_           = 100.0f;
    float    respawn_timer_ = 0.0f;
    float    first_dmg_time_ = -1.0f;
    float    sim_time_     = 0.0f;
    float    flash_timer_  = 0.0f;
    DummyZone flash_zone_  = DummyZone::UpperBody;
    bool     flash_kill_   = false;
};

// Lane slot inside a row. The dummy rows are free of static targets, so lanes span the full range width.
struct DummyLaneSlot {
    float x;
    float half_width;
};
constexpr int kDummyRows       = 3; // 10 / 25 / 50 m
constexpr int kDummyMaxPerRow  = 3;
// Slot `i` (0..2) of row `row` (0 = 10 m, 1 = 25 m, 2 = 50 m).
DummyLaneSlot dummy_lane_slot(int row, int i);

// A set of strafe dummies spread across the range rows, sharing one config template.
class DummySquad {
public:
    StrafeDummyConfig        cfg{};          // template: everything except distance/lane/seed per dummy
    int                      row_mask = 0x7; // bit0 = 10 m, bit1 = 25 m, bit2 = 50 m
    int                      per_row  = 1;   // dummies per enabled row (1..3)
    std::vector<StrafeDummy> dummies;

    // Recreate dummies from rows/per_row (each reseeded from cfg.seed + 101*i). Keeps nothing.
    void rebuild();
    // Push template edits (pattern, speed, HP, respawn...) to every dummy without resetting them.
    void sync_config();
    void reset_stats();
    void step(float dt, Vec3 viewer);
    // Nearest dummy hit along the ray (out_index = dummy index or -1).
    DummyHit raycast(Vec3 origin, Vec3 dir_unit, float max_dist, int* out_index, float grow = 0.0f) const;
    DummyStats aggregate_stats() const;
    void append_render_boxes(std::vector<RenderBox>& out) const;
    // Farthest enabled row Y (for Clear Lane); < 0 when no rows are enabled.
    float farthest_row_y() const;
    int   active_count() const;
};

} // namespace sb
