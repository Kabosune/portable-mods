#pragma once

// Aiming Range clay discs: small round targets thrown on a ballistic (gravity) arc from two
// launchers mounted high on the range side walls, clay-pigeon style. Hit = the disc shatters into
// shards; a miss falls out of play. Either way the next disc launches after a short delay.
//
// Discs live in their own air space: launchers sit between the 10 m and 25 m dummy rows (Y = 31.5),
// and a disc is retired the moment its arc would drop below kDiscMinPlayZ, which is well above the
// tallest strafe dummy (incl. jump + HP bar). They never overlap the dummies' lanes or hitboxes.
// Pure simulation (no GL / SDL): stepped on the fixed range clock and unit-tested headlessly.

#include "math_types.h"
#include "range_common.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace sb {

// ---- Tunable defaults (also exposed in Sandbox tab -> "Aiming Range: Clay Discs" and the ini) ----
constexpr float kDiscDefaultLaunchSpeed    = 14.5f; // m/s at the launcher mouth
constexpr float kDiscDefaultLaunchAngleDeg = 50.0f; // elevation above horizontal
constexpr float kDiscDefaultGravity        = 9.81f; // m/s^2 (lower = floatier, higher arcs)
constexpr float kDiscDefaultRadius         = 0.30f; // m (disc faces the shooter; hitbox = this radius)
constexpr float kDiscDefaultLaunchInterval = 1.2f;  // s between consecutive launches
constexpr float kDiscDefaultRelaunchDelay  = 0.6f;  // s after a break / miss before that slot relaunches
constexpr float kDiscDefaultAngleSpreadDeg = 6.0f;  // +/- random elevation spread
constexpr float kDiscDefaultSpeedSpread    = 1.2f;  // +/- random launch speed spread (m/s)
constexpr float kDiscDefaultHeadingSpreadDeg = 8.0f; // +/- random heading spread (downrange / uprange)
constexpr int   kDiscMaxInFlight           = 3;

// ---- Range geometry (Aiming Range: X -14..14 walls, firing line Y = 14) ----
constexpr float kDiscLauncherX      = 12.95f; // |X| of the launcher mouths (housings sit on the side walls)
constexpr float kDiscLauncherY      = 31.5f;  // between the 10 m (Y 24) and 25 m (Y 39) dummy rows
constexpr float kDiscLauncherZ      = 3.75f;  // launcher mouth height
constexpr float kDiscMinPlayZ       = 3.30f;  // disc centre never goes below this while in play
constexpr float kDiscMaxAbsX        = 13.55f; // inside the side walls (inner face 13.65)
constexpr float kDiscMaxFlightS     = 8.0f;   // safety retire time
constexpr float kDummyMaxReachZ     = 2.75f;  // tallest dummy point: 1.78 m + ~0.6 m jump + HP bar

struct DiscConfig {
    bool     enabled            = true;
    float    launch_speed       = kDiscDefaultLaunchSpeed;
    float    launch_angle_deg   = kDiscDefaultLaunchAngleDeg;
    float    gravity            = kDiscDefaultGravity;
    float    radius             = kDiscDefaultRadius;
    float    launch_interval_s  = kDiscDefaultLaunchInterval;
    float    relaunch_delay_s   = kDiscDefaultRelaunchDelay;
    float    angle_spread_deg   = kDiscDefaultAngleSpreadDeg;
    float    speed_spread       = kDiscDefaultSpeedSpread;
    float    heading_spread_deg = kDiscDefaultHeadingSpreadDeg;
    int      max_in_flight      = 1;     // 1..kDiscMaxInFlight discs airborne at once
    bool     alternate_sides    = true;  // left / right launchers alternate (else random side)
    uint32_t seed               = 4242u;
};

struct ClayDisc {
    Vec3     launch_pos{};
    Vec3     launch_vel{};
    Vec3     pos{};
    float    age    = 0.0f;
    int      side   = 0;  // 0 = left launcher (-X, throws toward +X), 1 = right launcher
    uint32_t serial = 0;
};

struct DiscShard {
    Vec3  pos{};
    Vec3  vel{};
    Vec3  half{};
    float yaw  = 0.0f;
    float spin = 0.0f;
    float life = 0.0f;
    float max_life = 0.6f;
    Vec3  color{};
};

struct DiscHit {
    bool  hit      = false;
    int   index    = -1;
    float distance = 0.0f;
    Vec3  point{};
};

struct DiscStats {
    int   launched     = 0;
    int   hits         = 0;
    int   misses       = 0; // fell out of play / hit a wall unbroken
    int   streak       = 0;
    int   best_streak  = 0;
    float last_hit_dist_m  = 0.0f;
    float last_hit_air_s   = 0.0f;

    float hit_pct() const {
        const int n = hits + misses;
        return n > 0 ? 100.0f * static_cast<float>(hits) / static_cast<float>(n) : 0.0f;
    }
    void reset() { *this = DiscStats{}; }
};

// Renderer-agnostic disc draw item (a flat round disc oriented to face `face_toward`).
struct RenderDisc {
    Vec3  center{};
    float radius   = 0.3f;
    Vec3  face_toward{};
    float emissive = 0.0f;
};

class DiscThrower {
public:
    DiscConfig cfg{};
    DiscStats  stats{};

    // Launcher mouth for a side (0 = left / -X, 1 = right / +X).
    static Vec3 launcher_pos(int side);
    // Initial velocity: elevation `angle_deg`, heading across the range toward the other wall,
    // rotated by `heading_deg` (+ = downrange, +Y).
    static Vec3 launch_velocity(int side, float speed, float angle_deg, float heading_deg);
    // Exact ballistic position after `t` seconds (constant gravity along -Z).
    static Vec3 ballistic_position(Vec3 p0, Vec3 v0, float gravity, float t);
    // Highest point of an arc launched with v0.
    static float apex_z(Vec3 p0, Vec3 v0, float gravity);

    // Clear discs / shards / timers and reseed. Keeps stats.
    void reset();
    // Advance on the fixed range clock: launches, flight, out-of-play misses, shard debris.
    void step(float dt);

    // Nearest disc along the ray within max_dist (ray vs disc-radius sphere: the disc faces the shooter).
    DiscHit raycast(Vec3 origin, Vec3 dir_unit, float max_dist) const;
    // Shatter a disc from a confirmed hit: removes it, spawns shards, updates stats.
    void break_disc(int index, Vec3 shooter_pos);

    const std::vector<ClayDisc>&  discs()  const { return discs_; }
    const std::vector<DiscShard>& shards() const { return shards_; }
    float sim_time() const { return sim_time_; }

    void append_render(std::vector<RenderDisc>& discs_out, std::vector<RenderBox>& shards_out, Vec3 viewer) const;

    // Lowest centre height a descending disc of this radius may reach before it is retired: kDiscMinPlayZ,
    // raised for big discs so the disc edge always stays >= 0.25 m above the tallest dummy point.
    static float retire_z(float radius) { return std::max(kDiscMinPlayZ, kDummyMaxReachZ + 0.25f + radius); }

private:
    void launch_one();
    float clamped_radius() const;

    RangeRng               rng_{4242u};
    std::vector<ClayDisc>  discs_;
    std::vector<DiscShard> shards_;
    struct Burst { Vec3 pos; float life; };
    std::vector<Burst>     bursts_;         // brief bright flash where a disc broke
    float                  sim_time_       = 0.0f;
    float                  since_launch_   = 0.0f; // time since the last launch
    std::vector<float>     relaunch_timers_;       // one per retired disc whose relaunch delay is running
    int                    next_side_      = 0;
    uint32_t               serial_         = 0;
};

} // namespace sb
