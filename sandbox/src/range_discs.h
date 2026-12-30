#pragma once

// Aiming Range clay discs: small round targets thrown on a ballistic (gravity) arc, clay-pigeon style,
// from two launcher sets of three: the near set (side walls between the 10 m and 25 m dummy rows + a
// free-floating centre launcher high above the gap between the 10 m and 25 m rows) and the far set high
// on the backstop behind the 50 m row
// (left / centre / right, throwing toward the shooter). Each opposing wall pair (near left/right and
// far left/right) alternates in staggered opposite phase with small organic variation so a fresh disc
// arrives right as the player finishes shooting the previous one, while centre launchers run on their own
// independent jittered timers (cap: Max discs in flight, Auto = one per active launcher).
// Discs have their own HP (kDiscDefaultHp = 75, "Disc HP" slider) and take the same per-weapon damage
// as a dummy's body. A non-lethal hit chips the disc (spark + tint + HP bar); the hit that empties its
// HP shatters it. A disc that drops out of play unbroken is a miss.
//
// Discs inside the range are retired once descending below retire_z(), keeping them above standing
// dummy lanes while staying shootable low into their arc. Any disc that crosses the firing range
// boundary walls continues its natural ballistic flight outside the range and despawns on ground
// contact (or generous lifetime/distance safety caps).
// Pure simulation (no GL / SDL): stepped on the fixed range clock and unit-tested headlessly.

#include "math_types.h"
#include "range_common.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace sb {

// ---- Tunable defaults (also exposed in Sandbox tab -> "Aiming Range: Clay Discs" and the ini) ----
constexpr float kDiscDefaultLaunchSpeed    = 14.5f;  // m/s at the launcher mouth
constexpr float kDiscMinLaunchSpeed        = 4.0f;   // Launch Speed slider & ini range (m/s)
constexpr float kDiscMaxLaunchSpeed        = 100.0f;
constexpr float kDiscDefaultLaunchAngleDeg = 50.0f;  // elevation above horizontal
constexpr float kDiscDefaultGravity        = 9.81f;  // m/s^2 (lower = floatier, higher arcs)
constexpr float kDiscMinGravity            = 2.0f;   // Gravity slider & ini range (m/s^2)
constexpr float kDiscMaxGravity            = 70.0f;
constexpr float kDiscDefaultRadius         = 0.36f;  // m ("Disc size"; ~8-9% larger default; hitbox, visuals & shatter scale)
constexpr float kDiscMinRadius             = 0.10f;  // Disc size slider range (radius, m)
constexpr float kDiscMaxRadius             = 1.60f;
constexpr float kDiscDefaultLaunchInterval = 3.5f;  // s: base interval of EACH launcher's own timer
constexpr float kDiscDefaultIntervalJitter = 1.5f;  // s: each interval is base +/- a random jitter up to this
constexpr float kDiscFirstLaunchS          = 0.4f;  // s: earliest first throw after a reset (+ random phase)
constexpr float kDiscMinIntervalS          = 0.3f;
constexpr float kDiscDefaultRelaunchDelay  = 0.6f;  // s: at the in-flight cap, gap after a disc ends before the next throw
constexpr float kDiscDefaultAngleSpreadDeg = 6.0f;  // +/- random elevation spread
constexpr float kDiscDefaultSpeedSpread    = 1.2f;  // +/- random launch speed spread (m/s)
constexpr float kDiscDefaultHeadingSpreadDeg = 8.0f; // +/- random heading spread
constexpr int   kDiscMaxInFlight           = 8;     // non-continuous slider max (one per launcher); 0 = Auto
constexpr int   kMaxActiveDiscs            = 32;    // hard safety cap on simultaneous airborne discs (anti-lag)
constexpr int   kMaxDiscShards             = 128;   // hard cap on active shatter/chip shards
constexpr int   kMaxDiscBursts             = 32;    // hard cap on active break flashes
constexpr float kDiscHitFlashS             = 0.16f; // non-lethal hit tint flash
constexpr float kDiscDefaultHp             = 75.0f; // "Disc HP" (its own value, not linked to the dummies' HP)
constexpr float kDiscMinHp                 = 1.0f;  // 1 = any hit breaks it
constexpr float kDiscMaxHp                 = 300.0f;

// ---- Range geometry (Aiming Range: X -14..14 walls, firing line Y = 14, backstop face Y = 75.5) ----
constexpr float kDiscLauncherX      = 12.95f; // near pair: |X| of the mouths (housings on the side walls)
constexpr float kDiscLauncherY      = 31.5f;  // near pair: between the 10 m (Y 24) and 25 m (Y 39) dummy rows
constexpr float kDiscLauncherZ      = 3.75f;  // near pair: mouth height
constexpr float kDiscMidLauncherX   = 12.95f; // mid pair: |X| of the mouths (housings on the side walls)
constexpr float kDiscMidLauncherY   = 51.5f;  // mid pair: between the 25 m (Y 39) and 50 m (Y 64) dummy rows
constexpr float kDiscMidLauncherZ   = 5.0f;   // mid pair: mouth height (stepped between near 3.75 and far 6.5)
constexpr float kDiscFarLauncherX   = 10.0f;  // far pair: |X| of the mouths on the backstop
constexpr float kDiscFarLauncherY   = 74.6f;  // far pair: just in front of the backstop (behind the 50 m row, Y 64)
constexpr float kDiscFarLauncherZ   = 6.5f;   // far pair: mouth height (backstop is 8 m tall)
constexpr float kDiscFarHeadingDeg  = 45.0f;  // far pair: throw direction turned this far from "across" toward the shooter
constexpr float kDiscNearCentreY    = 32.05f; // near centre: free-floating launcher (no supports) between the 10 m and
constexpr float kDiscNearCentreZ    = 5.75f;  //   25 m rows, high above the dummies, throwing downrange (+Y)
constexpr float kDiscFarCentreZ     = 7.0f;   // far centre: on the backstop centre line, throwing toward the shooter
constexpr float kDiscCentreRoamX     = 9.0f;  // near centre: each throw from a random X in [-9, 9] (side launchers at +-12.95)
constexpr float kDiscCentreTelegraphS = 0.5f; // near centre: appears this long before its throw, gone right after
constexpr float kDiscCentreFanDeg   = 30.0f;  // centre launchers fan their throws randomly +/- this (plus heading spread)
constexpr float kDiscMinPlayZ           = 2.35f;   // inside-range disc centre drops lower before retiring (above standing dummies)
constexpr float kDiscOutsideGroundZ     = 0.0f;    // outside-range discs fall all the way to ground/floor level (bottom edge at Z=0)
constexpr float kDiscMaxAbsX            = 13.6f;   // firing range inner side wall half-width (inner face 13.65)
constexpr float kDiscMaxFlightS         = 25.0f;   // generous safety retire time so high-speed arcs land naturally without leaking
constexpr float kDiscMaxRangeM          = 1200.0f; // generous max travel distance from launcher so low-gravity throws never leak
constexpr float kDummyStandClearZ       = 2.05f;   // standing dummy (1.78 m) + clearance margin
constexpr float kDummyMaxReachZ         = 2.75f;  // tallest dummy point: 1.78 m + ~0.6 m jump + HP bar

// Which launcher sets throw. Launcher indices: 0 near-left, 1 near-right, 2 far-left, 3 far-right,
// 4 near-centre (floating), 5 far-centre (backstop), 6 mid-left, 7 mid-right.
enum class DiscLaunchers : int { Near = 0, Far = 1, All = 2, Both = 2, Mid = 3, Count = 4 };
const char* disc_launchers_name(DiscLaunchers l);
constexpr int kDiscLauncherCount = 8;

struct DiscConfig {
    bool     enabled            = true;
    float    launch_speed       = kDiscDefaultLaunchSpeed;
    float    launch_angle_deg   = kDiscDefaultLaunchAngleDeg;
    float    gravity            = kDiscDefaultGravity;
    float    radius             = kDiscDefaultRadius;
    float    launch_interval_s  = kDiscDefaultLaunchInterval; // per launcher
    float    interval_jitter_s  = kDiscDefaultIntervalJitter; // per throw: interval = base +/- U(0, jitter)
    float    relaunch_delay_s   = kDiscDefaultRelaunchDelay;
    float    angle_spread_deg   = kDiscDefaultAngleSpreadDeg;
    float    speed_spread       = kDiscDefaultSpeedSpread;
    float    heading_spread_deg = kDiscDefaultHeadingSpreadDeg;
    int      max_in_flight      = 0;     // Max discs in flight: 0 = Auto (one per active launcher, or kMaxActiveDiscs when continuous)
    bool     continuous_launch  = false; // Launch on schedule even while a launcher's previous disc is still active
    DiscLaunchers launchers     = DiscLaunchers::All;
    // HP of a newly launched disc ("Disc HP"). <= 0 also means break on the first hit.
    float    max_hp             = kDiscDefaultHp;
    uint32_t seed               = 4242u;
};

struct ClayDisc {
    Vec3     launch_pos{};
    Vec3     launch_vel{};
    Vec3     pos{};
    float    age       = 0.0f;
    int      launcher  = 0;  // 0..5 (see DiscLaunchers)
    int      side      = 0;  // 0 = left (-X), 1 = right (+X), 2 = centre
    uint32_t serial    = 0;
    float    max_hp    = 100.0f;
    float    hp        = 100.0f;
    float    hit_flash = 0.0f; // s left of the non-lethal hit tint
    int      hits      = 0;    // damaging shots taken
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

struct DiscDamageResult {
    bool  valid     = false;
    bool  broke     = false;
    float damage    = 0.0f;
    float hp_left   = 0.0f;
    float max_hp    = 0.0f;
    float distance  = 0.0f;
    float air_s     = 0.0f;
    int   hits      = 0;     // damaging shots this disc has taken (incl. this one)
};

struct DiscStats {
    int   launched     = 0;
    int   hits         = 0; // damaging shots that landed on a disc (one per disc per trigger pull)
    int   breaks       = 0; // discs shattered (HP emptied)
    int   misses       = 0; // discs that fell out of play / hit a wall unbroken (damaged or not)
    int   streak       = 0; // consecutive breaks (a miss resets it)
    int   best_streak  = 0;
    float last_break_dist_m = 0.0f;
    float last_break_air_s  = 0.0f;

    // Share of finished discs that were broken
    float break_pct() const {
        const int n = breaks + misses;
        return n > 0 ? 100.0f * static_cast<float>(breaks) / static_cast<float>(n) : 0.0f;
    }
    void reset() { *this = DiscStats{}; }
};

// Renderer-agnostic disc draw item (a flat round disc oriented to face `face_toward`).
struct RenderDisc {
    Vec3  center{};
    float radius   = 0.3f;
    Vec3  face_toward{};
    float emissive = 0.0f;
    Vec3  tint{1.0f, 1.0f, 1.0f};
};

class DiscThrower {
public:
    DiscThrower();

    DiscConfig cfg{};
    DiscStats  stats{};

    // Launcher mouth (0 near-left, 1 near-right, 2 far-left, 3 far-right, 4 near-centre, 5 far-centre,
    // 6 mid-left, 7 mid-right).
    static Vec3 launcher_pos(int launcher);
    static bool launcher_is_mid(int launcher) { return launcher == 6 || launcher == 7; }
    static bool launcher_is_far(int launcher) { return launcher == 2 || launcher == 3 || launcher == 5; }
    static bool launcher_is_centre(int launcher) { return launcher == 4 || launcher == 5; }
    static bool launcher_has_partner(int launcher) { return (launcher >= 0 && launcher < 4) || launcher == 6 || launcher == 7; }
    static int  launcher_partner(int launcher) { return launcher_has_partner(launcher) ? (launcher ^ 1) : -1; }
    static int  launcher_side(int launcher) { return launcher_is_centre(launcher) ? 2 : (launcher & 1); }
    // Initial velocity: elevation `angle_deg`; near side launchers throw straight across the range, far side
    // launchers across and toward the shooter (kDiscFarHeadingDeg), the near centre straight downrange and
    // the far centre straight toward the shooter; `heading_deg` turns that direction further
    // (side launchers: + = downrange; centre launchers: + = toward +X).
    static Vec3 launch_velocity(int launcher, float speed, float angle_deg, float heading_deg);
    // Exact ballistic position after `t` seconds (constant gravity along -Z).
    static Vec3 ballistic_position(Vec3 p0, Vec3 v0, float gravity, float t);
    // Highest point of an arc launched with v0.
    static float apex_z(Vec3 p0, Vec3 v0, float gravity);
    // Launchers of a set: Near {0,4,1}, Far {2,5,3}, Both = all six. Returns the count.
    static int active_launchers(DiscLaunchers set, const int** out);
    int  active_launcher_count() const { const int* o = nullptr; return active_launchers(cfg.launchers, &o); }
    // In-flight cap actually used (Auto = active launcher count, or kMaxActiveDiscs when continuous_launch is on).
    int  effective_max_in_flight() const;
    // True if the given launcher currently has at least one active disc in flight.
    bool launcher_has_active_disc(int launcher) const;
    // Seconds until a launcher's next throw (<= 0 = due, waiting for a free slot).
    float launcher_timer(int launcher) const { return launcher_timer_[std::clamp(launcher, 0, kDiscLauncherCount - 1)]; }
    // Near centre launcher: X of its next throw, and how visible it is now (0 hidden .. 1 fully shown; it
    // pops in during the last kDiscCentreTelegraphS before its throw and disappears when it throws)
    float centre_x() const { return centre_x_; }
    float centre_reveal() const;

    // Clear discs / shards / timers and reseed. Keeps stats.
    void reset();
    // Advance on the fixed range clock: launches, flight, out-of-play misses, shard debris.
    void step(float dt);

    // Nearest disc along the ray within max_dist (ray vs disc-radius sphere: the disc faces the shooter).
    DiscHit raycast(Vec3 origin, Vec3 dir_unit, float max_dist, float grow = 0.0f) const;
    // Apply one trigger pull's damage to a disc (sum of its pellets). Non-lethal: chip spark, tint flash,
    // HP bar. Lethal (HP reaches 0, or any hit when max_hp <= 0): shatter via break_disc().
    // Removing a disc shifts later indices: apply several in descending index order.
    DiscDamageResult damage_disc(int index, float damage, Vec3 shooter_pos, Vec3 hit_point);
    // Shatter a disc: removes it, spawns shards + flash, counts a break.
    void break_disc(int index, Vec3 shooter_pos);

    const std::vector<ClayDisc>&  discs()  const { return discs_; }
    const std::vector<DiscShard>& shards() const { return shards_; }
    float sim_time() const { return sim_time_; }

    void append_render(std::vector<RenderDisc>& discs_out, std::vector<RenderBox>& boxes_out, Vec3 viewer) const;

    // Lowest centre height a descending disc of this radius may reach before it is retired inside the range:
    // kDiscMinPlayZ, raised for big discs so the bottom edge clears standing dummies (kDummyStandClearZ).
    static float retire_z(float radius) { return std::max(kDiscMinPlayZ, kDummyStandClearZ + radius); }
    float radius() const { return clamped_radius(); }

private:
    void launch_one(int launcher);
    float next_interval();
    float clamped_radius() const;

    struct Burst { Vec3 pos; float life; float max_life; };

    RangeRng               rng_{4242u};
    std::vector<ClayDisc>  discs_;
    std::vector<DiscShard> shards_;
    std::vector<Burst>     bursts_;         // brief expanding flash where a disc broke (break only)
    float                  sim_time_       = 0.0f;
    float                  launcher_timer_[kDiscLauncherCount] = {}; // each launcher's own countdown
    float                  since_last_end_ = 1e3f; // time since a disc last broke / left play
    float                  centre_x_       = 0.0f; // near centre launcher: X of its next throw
    uint32_t               serial_         = 0;
};

} // namespace sb
