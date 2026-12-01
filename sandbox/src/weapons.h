#pragma once

// Sandbox weapons (auto rifle, semi-auto battle rifle, scoped sniper), host-owned ADS blend,
// hit-scan spread, and mouse sensitivity conversions. Pure (no GL / SDL / ImGui) so it is unit-tested.
//
// ADS is owned by the sandbox host, not by the free-aim mod: free-aim's Force Original Aim / Classic
// bypass zeroes its own ads_amount by contract, so the host blends its own amount from the aim input
// and the current weapon's ADS time, and drives FOV zoom, viewmodel raise, scope overlay and ADS
// sensitivity from it. Free-aim still receives the aim input for its internal behaviour when active.

#include "math_types.h"
#include "range_common.h"

#include <algorithm>
#include <cmath>

namespace sb {

enum class WeaponId : int {
    AutoRifle = 0,
    BattleRifle,
    Sniper,
    Count
};
constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);

const char* weapon_name(WeaponId id);
const char* weapon_key(WeaponId id); // ini / csv token: auto | battle | sniper

struct WeaponStats {
    float damage          = 18.0f;  // body (upper-body x1) damage per round; zone multipliers apply on top
    bool  auto_fire       = true;
    float rpm             = 600.0f; // full-auto cadence or semi-auto fire-rate cap
    bool  follow_fa_ads   = false;  // ADS zoom/time/sens come from the free-aim profile (auto rifle legacy feel)
    float ads_zoom        = 1.3f;   // FOV zoom at full ADS (1..8)
    float ads_time        = 0.18f;  // seconds hip -> full ADS
    float ads_sens        = 1.0f;   // look multiplier at full ADS (all inputs); "scoped sensitivity" for the sniper
    float hip_spread_deg  = 0.0f;   // random cone (full angle) when not aiming; scales to ads_spread_deg at full ADS
    float ads_spread_deg  = 0.0f;
    float recoil_pitch_deg = 0.0f;  // camera kick per shot (recovers)
    float recoil_yaw_deg   = 0.0f;  // +/- random horizontal kick per shot
    float recoil_recover_hz = 8.0f; // exponential recovery rate of the remaining kick
    float viewmodel_kick  = 1.0f;   // visual viewmodel recoil scale
    bool  scoped          = false;  // scope overlay + hidden viewmodel at full ADS
    float audio_pitch     = 1.0f;   // gunshot synth pitch / length scale
    float audio_length    = 1.0f;
    float muzzle_z        = -0.605f; // viewmodel-space muzzle position (flash)
};

WeaponStats weapon_defaults(WeaponId id);

// Shots to kill `hp` with `damage` x `mult` per round (>= 1).
inline int shots_to_kill(float hp, float damage, float mult) {
    const float per = std::max(1e-3f, damage * mult);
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

// World vertical FOV at a given ADS amount and zoom.
inline float ads_world_fovy(float base_fovy_deg, float zoom, float ads_amount) {
    const float z = std::clamp(zoom, 1.0f, 8.0f);
    return base_fovy_deg / (1.0f + (z - 1.0f) * std::clamp(ads_amount, 0.0f, 1.0f));
}

// Look-input multiplier the host applies for ADS: lerp(1, weapon_ads_sens, host_ads), divided by the part
// free-aim already applies internally when it is active (its ads_sens over its own ADS blend), so the two
// never stack. With free-aim forced off / Classic, fa_active = false and the host applies the full amount.
inline float host_ads_look_scale(float weapon_ads_sens, float host_ads, bool fa_active, float fa_ads_sens, float fa_ads_amount) {
    const float want = 1.0f + (weapon_ads_sens - 1.0f) * std::clamp(host_ads, 0.0f, 1.0f);
    const float fa_part = fa_active
        ? 1.0f + (std::clamp(fa_ads_sens, 0.1f, 1.0f) - 1.0f) * std::clamp(fa_ads_amount, 0.0f, 1.0f)
        : 1.0f;
    return want / std::max(0.05f, fa_part);
}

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
