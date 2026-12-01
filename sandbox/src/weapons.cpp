#include "weapons.h"

namespace sb {

const char* weapon_name(WeaponId id) {
    switch (id) {
    case WeaponId::BattleRifle: return "Battle Rifle (semi)";
    case WeaponId::Sniper:      return "Scoped Sniper";
    default:                    return "Auto Rifle";
    }
}

const char* weapon_key(WeaponId id) {
    switch (id) {
    case WeaponId::BattleRifle: return "battle";
    case WeaponId::Sniper:      return "sniper";
    default:                    return "auto";
    }
}

WeaponStats weapon_defaults(WeaponId id) {
    WeaponStats w{};
    switch (id) {
    case WeaponId::BattleRifle:
        // Full-power semi-auto rifle feel: hard-hitting, deliberate, clear recoil that settles back
        w.damage = 36.0f;
        w.auto_fire = false;
        w.rpm = 650.0f;
        w.ads_zoom = 1.4f;
        w.ads_time = 0.22f;
        w.ads_sens = 0.80f;
        w.hip_spread_deg = 0.8f;
        w.ads_spread_deg = 0.0f;
        w.recoil_pitch_deg = 1.6f;
        w.recoil_yaw_deg = 0.35f;
        w.recoil_recover_hz = 8.0f;
        w.viewmodel_kick = 1.7f;
        w.audio_pitch = 0.80f;
        w.audio_length = 1.30f;
        w.muzzle_z = -0.70f;
        break;
    case WeaponId::Sniper:
        // One-shot head, two-shot body at 100 HP; slow bolt cadence; real scope
        w.damage = 60.0f;
        w.auto_fire = false;
        w.rpm = 60.0f; // ~1 s bolt cycle (WeaponFireController floor)
        w.ads_zoom = 5.0f;
        w.ads_time = 0.30f;
        w.ads_sens = 0.22f;
        w.hip_spread_deg = 3.0f;
        w.ads_spread_deg = 0.0f;
        w.recoil_pitch_deg = 3.5f;
        w.recoil_yaw_deg = 0.5f;
        w.recoil_recover_hz = 5.0f;
        w.viewmodel_kick = 2.4f;
        w.scoped = true;
        w.audio_pitch = 0.62f;
        w.audio_length = 1.80f;
        w.muzzle_z = -0.80f;
        break;
    case WeaponId::AutoRifle:
    default:
        // Existing sandbox rifle: full-auto 600 RPM, ADS feel from the free-aim profile, 18 damage
        w.damage = 18.0f;
        w.auto_fire = true;
        w.rpm = 600.0f;
        w.follow_fa_ads = true;
        w.ads_zoom = 1.3f;
        w.ads_time = 0.18f;
        w.ads_sens = 0.65f;
        break;
    }
    return w;
}

Vec3 apply_spread(Vec3 dir, float spread_deg, RangeRng& rng) {
    if (spread_deg <= 1e-4f) return dir;
    const float r_max = std::tan(0.5f * spread_deg * kDegToRad);
    const float r = r_max * std::sqrt(rng.uniform());
    const float a = rng.uniform() * 2.0f * kPi;
    // Orthonormal basis around dir
    const Vec3 up = (std::fabs(dir.z) < 0.95f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 u = normalize(cross(dir, up));
    const Vec3 v = cross(u, dir);
    return normalize(dir + u * (r * std::cos(a)) + v * (r * std::sin(a)));
}

} // namespace sb
