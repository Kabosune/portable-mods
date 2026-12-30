#pragma once

// Sandbox weapons (auto rifle, FAL-style semi-auto battle rifle, scoped sniper, pump shotgun, and the
// guns of mods/pilot-guns),
// host-owned ADS blend with true optical magnification (tan-space blend), natural focal-length
// zoom sensitivity (mods/zoom-sens), hit-scan spread/pellets/falloff, and mouse sens conversions.
// Pure (no GL / SDL / ImGui) so it is unit-tested headlessly.

#include "math_types.h"
#include "range_common.h"
#include "range_dummy.h"
#include "zoom_sens.h"
#include "pilot_guns.h"

#include <algorithm>
#include <cmath>

namespace sb {

enum class WeaponId : int {
    AutoRifle = 0,
    BattleRifle,
    Sniper,
    Shotgun,
    PilotFirst, // the guns of mods/pilot-guns follow, in pg_gun_id order
    Count = PilotFirst + PG_GUN_COUNT
};
constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);
constexpr int kEditableWeaponCount = static_cast<int>(WeaponId::PilotFirst); // stats the player can edit and save

inline WeaponId pilot_weapon(int gun) { return static_cast<WeaponId>(kEditableWeaponCount + gun); }
inline int      pilot_gun_of(WeaponId id) { return static_cast<int>(id) >= kEditableWeaponCount ? static_cast<int>(id) - kEditableWeaponCount : -1; }
// The next gun of a class: from another class, its first gun; from inside it, the one after (wraps).
WeaponId next_pilot_weapon(WeaponId current, int gun_class);

// The gun list: group 0 = the sandbox's own weapons, then one group per class of mods/pilot-guns.
constexpr int kWeaponGroups = 1 + PG_CLASS_COUNT;
int         weapon_group(WeaponId id);
const char* weapon_group_name(int group);
WeaponId    step_weapon(WeaponId current, int step);       // next (+1) or previous (-1) in the order of the list, wraps
WeaponId    step_weapon_group(WeaponId current, int step); // the first weapon of the next or previous group, wraps

const char* weapon_name(WeaponId id);
const char* weapon_short_name(WeaponId id); // compact label for touch button / compact HUD
const char* weapon_key(WeaponId id); // ini / csv token: auto | battle | sniper | shotgun | car | ...
bool weapon_from_key(const char* key, WeaponId& out);

struct WeaponStats {
    float damage            = 18.0f;  // body (upper-body x1) damage per round/pellet; zone multipliers apply on top
    int   pellet_count      = 1;      // pellets fired per trigger pull (8 for pump shotgun)
    float falloff_start_m   = 0.0f;   // full damage up to this range (m)
    float falloff_end_m     = 0.0f;   // linear falloff reaches falloff_min_mult at this range (<= start disables)
    float falloff_min_mult  = 1.0f;   // minimum damage multiplier at/beyond falloff_end_m
    bool  auto_fire         = true;
    float rpm               = 600.0f; // full-auto cadence or semi-auto fire-rate cap
    bool  follow_fa_ads     = false;  // ADS zoom/time come from the free-aim profile (auto rifle legacy feel)
    float ads_zoom          = 1.3f;   // true optical magnification at full ADS (1..8)
    float ads_time          = 0.18f;  // seconds hip -> full ADS
    float hip_spread_deg    = 0.0f;   // random cone (full angle) when not aiming; scales to ads_spread_deg at full ADS
    float ads_spread_deg    = 0.0f;
    float recoil_pitch_deg  = 0.0f;   // camera kick per shot (recovers)
    float recoil_yaw_deg    = 0.0f;   // +/- random horizontal kick per shot
    float recoil_recover_hz = 8.0f;   // exponential recovery rate of the remaining kick
    float viewmodel_kick    = 1.0f;   // visual viewmodel recoil scale
    bool  scoped            = false;  // scope overlay + hidden viewmodel at full ADS
    bool  is_shotgun        = false;  // triggers dedicated pump-shotgun blast + rack audio & pump cycle indicator
    bool  bolt_action       = false;  // animated bolt cycle over the fire interval + "ready" cue when it locks
    // Weapons with slow manual chambering (Sniper bolt / Shotgun pump) show the cycle arc + ready flash around the reticle.
    bool  has_cycle_feedback() const { return bolt_action || is_shotgun; }
    float audio_pitch       = 1.0f;   // gunshot synth pitch / length scale
    float audio_length      = 1.0f;
    float muzzle_z          = -0.605f; // viewmodel-space muzzle position (flash)
    // Viewmodel-space sight line for exact ADS alignment with the free-aim reticle: height of the aim point
    // (front post tip / bead / scope axis) and z of the rear sight (eye relief = 0.05 m + |sight_z|)
    float sight_y           = 0.062f;
    float sight_z           = -0.14f;
    float extra_range_m     = 0.0f;   // a mods/pilot-guns target that the blast only grazed counts as this much farther away
    int   gun               = -1;     // pg_gun_id when mods/pilot-guns runs this weapon, else -1
    const pg_gun* data      = nullptr; // the player's changed numbers for that gun; none = the module's
};

// The numbers in use of a mods/pilot-guns weapon
inline const pg_gun* weapon_gun(const WeaponStats& w) { return w.data ? w.data : pg_gun_get(w.gun); }
// Damage, rate, zoom and spread shown and used outside of the module, after `data` changed
void refresh_pilot_weapon(WeaponStats& w);

WeaponStats weapon_defaults(WeaponId id);

// Linear distance falloff multiplier in [falloff_min_mult, 1.0].
inline float weapon_falloff_mult(const WeaponStats& w, float dist_m) {
    if (w.falloff_end_m <= w.falloff_start_m || w.falloff_min_mult >= 0.999f) return 1.0f;
    if (dist_m <= w.falloff_start_m) return 1.0f;
    if (dist_m >= w.falloff_end_m)   return std::clamp(w.falloff_min_mult, 0.05f, 1.0f);
    const float t = (dist_m - w.falloff_start_m) / (w.falloff_end_m - w.falloff_start_m);
    return 1.0f + (std::clamp(w.falloff_min_mult, 0.05f, 1.0f) - 1.0f) * t;
}

// Effective per-shot firing recoil (camera kick + visual viewmodel kickback scale).
// When weapon_recoil_enabled is false, all firing recoil kickback is suppressed for every gun.
struct EffectiveWeaponRecoil {
    float pitch_deg      = 0.0f;
    float yaw_deg        = 0.0f;
    float viewmodel_kick = 0.0f;
};

inline EffectiveWeaponRecoil effective_weapon_recoil(const WeaponStats& w, bool weapon_recoil_enabled, float ads_amount) {
    if (!weapon_recoil_enabled) return {};
    const float a = std::clamp(ads_amount, 0.0f, 1.0f);
    EffectiveWeaponRecoil out{};
    out.pitch_deg      = std::max(0.0f, w.recoil_pitch_deg) * (1.0f - 0.35f * a);
    out.yaw_deg        = std::max(0.0f, w.recoil_yaw_deg);
    out.viewmodel_kick = std::max(0.2f, w.viewmodel_kick);
    return out;
}

inline float weapon_damage_at_distance(const WeaponStats& w, float dist_m) {
    if (w.gun >= 0) return pg_damage(weapon_gun(w), dist_m + w.extra_range_m, 0);
    return w.damage * weapon_falloff_mult(w, dist_m);
}

// Hit-zone multiplier: the target's own, except that mods/pilot-guns brings its headshot rule and has no limb penalty.
inline float weapon_zone_mult(const WeaponStats& w, bool head, float dist_m, float target_mult) {
    if (w.gun < 0) return target_mult;
    const pg_gun* g = weapon_gun(w);
    dist_m += w.extra_range_m;
    const float body = pg_damage(g, dist_m, 0);
    return head && body > 0.0f ? pg_damage(g, dist_m, 1) / body : 1.0f;
}

// What StrafeDummy::apply_hit has to get, which multiplies by the dummy's own zone value again
inline float dummy_base_damage(const WeaponStats& w, const StrafeDummy& dummy, DummyZone zone, float dist_m) {
    const float zone_mult = std::max(0.01f, dummy.zone_mult(zone));
    return weapon_damage_at_distance(w, dist_m) * weapon_zone_mult(w, zone == DummyZone::Head, dist_m, zone_mult) / zone_mult;
}

// Shots to kill `hp` with `damage` x `mult` per trigger pull (>= 1).
inline int shots_to_kill(float hp, float damage, float mult, int pellets = 1) {
    const float per = std::max(1e-3f, damage * mult * static_cast<float>(std::max(1, pellets)));
    return std::max(1, static_cast<int>(std::ceil(hp / per - 1e-4f)));
}

// Host-owned ADS blend: linear 0..1 over ads_time, smoothstepped when applied (same curve as free-aim).
struct HostAds {
    float blend = 0.0f;
    void  reset() { blend = 0.0f; }
    void  step(bool aiming, float dt, float ads_time) {
        const float t = std::clamp(ads_time, 0.01f, 5.0f);
        const float stepv = std::max(0.0f, dt) / t;
        blend = aiming ? std::min(1.0f, blend + stepv) : std::max(0.0f, blend - stepv);
    }
    float amount() const { return blend * blend * (3.0f - 2.0f * blend); }
};

// World vertical FOV at a given ADS amount and true optical magnification (blended in tan space).
inline float ads_world_fovy(float base_fovy_deg, float zoom, float ads_amount) {
    return zs_magnified_fov(base_fovy_deg, std::clamp(zoom, 1.0f, 8.0f), std::clamp(ads_amount, 0.0f, 1.0f));
}

// Predict free-aim's smoothstepped ads_amount after stepping by dt (mirrors free_aim.c).
inline float fa_predict_ads_amount(float cur_blend, bool aiming, float dt, float fa_ads_time) {
    const float t = std::clamp(fa_ads_time, 0.01f, 5.0f);
    const float stepv = std::max(0.0f, dt) / t;
    const float goal = aiming ? 1.0f : 0.0f;
    float b = std::clamp(cur_blend, 0.0f, 1.0f);
    if (b < goal) b = std::min(goal, b + stepv);
    else if (b > goal) b = std::max(goal, b - stepv);
    return b * b * (3.0f - 2.0f * b);
}

// Natural focal-length (0% monitor-distance) zoom look multiplier for the current world FOV:
//   k = tan(current_fovy / 2) / tan(base_fovy / 2)   (equals 1/M at full zoom).
// When free-aim is active, divides out free-aim's internal ads_sens factor so the net look scale
// after fa_step() is always exactly k (never double-scaled). Never apply this to Flick Stick.
inline float natural_zoom_look_scale(float current_fovy_deg, float base_fovy_deg,
                                     bool fa_active, float fa_ads_sens, float fa_ads_next) {
    const float k = zs_focal_scale(current_fovy_deg, base_fovy_deg);
    const float fa_part = fa_active
        ? 1.0f + (std::clamp(fa_ads_sens, 0.1f, 1.0f) - 1.0f) * std::clamp(fa_ads_next, 0.0f, 1.0f)
        : 1.0f;
    return k / std::max(0.05f, fa_part);
}

// ---- Bolt-action cycle (sniper) ----
// The bolt is worked over the weapon's existing fire interval (WeaponFireController cooldown):
// settle after recoil -> lift handle -> pull back -> push forward -> lock down. The lock completes
// exactly when the cooldown reaches 0, i.e. on the same frame the next shot is allowed. Nothing here
// changes fire rate or damage; it only reads the cooldown.
enum class BoltPhase : int { Locked = 0, Settle, Lift, Pull, Push, Lock };
const char* bolt_phase_name(BoltPhase p);

// Phase boundaries as fractions of the fire interval (Lock ends at 1.0 = ready).
constexpr float kBoltSettleEnd = 0.12f;
constexpr float kBoltLiftEnd   = 0.30f;
constexpr float kBoltPullEnd   = 0.52f;
constexpr float kBoltPushEnd   = 0.76f;
constexpr float kBoltLiftDeg   = 72.0f;  // handle rotation at full lift
constexpr float kBoltTravelM   = 0.085f; // viewmodel-space bolt throw at full pull
constexpr float kBoltReadyCueS = 0.24f;  // ready flash / reticle tick duration

struct BoltPose {
    BoltPhase phase  = BoltPhase::Locked;
    float     lift   = 0.0f; // 0 = handle down (locked), 1 = fully raised
    float     travel = 0.0f; // 0 = closed, 1 = fully pulled back
};

// 0 right after a shot, 1 when the next shot is allowed.
inline float bolt_cycle_progress(float cooldown_sec, float interval_sec) {
    if (interval_sec <= 1e-6f) return 1.0f;
    return std::clamp(1.0f - cooldown_sec / interval_sec, 0.0f, 1.0f);
}

BoltPose bolt_cycle_pose(float progress);

// Watches the fire controller's cooldown each frame (call right after WeaponFireController::update)
// and reports bolt phase changes + the exact "ready" moment.
struct BoltCycleTracker {
    struct Events {
        bool      shot_started  = false; // a new cycle began this frame (a shot was fired)
        bool      phase_changed = false;
        BoltPhase phase         = BoltPhase::Locked;
        bool      ready         = false; // bolt locked this frame: the next shot is allowed now
    };

    bool      cycling        = false;
    BoltPhase phase          = BoltPhase::Locked;
    float     progress       = 1.0f;
    float     ready_cue_s    = 0.0f; // counts down from kBoltReadyCueS after a ready event
    float     prev_cooldown  = 0.0f;

    void reset() { *this = BoltCycleTracker{}; }
    Events update(float cooldown_sec, float interval_sec, float dt);
    float ready_cue() const { return std::clamp(ready_cue_s / kBoltReadyCueS, 0.0f, 1.0f); }
};

// Random cone spread (full-angle degrees) around dir_unit; uniform over the disk.
Vec3 apply_spread(Vec3 dir_unit, float spread_deg, RangeRng& rng);

// ---- Mouse sensitivity conversions (mouse_sens_deg_per_px == degrees of yaw per mouse count) ----
constexpr float kCs2YawDegPerCount      = 0.022f; // CS2 / Source m_yaw
constexpr float kValorantYawDegPerCount = 0.07f;
inline float mouse_cm_per_360(float deg_per_count, float dpi) {
    const float counts = 360.0f / std::max(1e-6f, deg_per_count);
    return counts / std::max(1.0f, dpi) * 2.54f;
}
inline float mouse_game_sens(float deg_per_count, float yaw_deg_per_count) { return deg_per_count / yaw_deg_per_count; }
inline float mouse_deg_from_game_sens(float game_sens, float yaw_deg_per_count) { return game_sens * yaw_deg_per_count; }
constexpr float kMouseSensMin = 0.002f; // deg/count (CS2 0.09)
constexpr float kMouseSensMax = 1.0f;   // deg/count (CS2 45)

} // namespace sb
