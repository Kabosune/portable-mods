#include "weapons.h"

#include <cstring>

namespace sb {

const char* weapon_name(WeaponId id) {
    if (pilot_gun_of(id) >= 0) return pg_gun_get(pilot_gun_of(id))->name;
    switch (id) {
    case WeaponId::BattleRifle: return "Battle Rifle (semi)";
    case WeaponId::Sniper:      return "Scoped Sniper";
    case WeaponId::Shotgun:     return "Pump Shotgun";
    default:                    return "Auto Rifle";
    }
}

const char* weapon_short_name(WeaponId id) {
    if (pilot_gun_of(id) >= 0) return pg_gun_get(pilot_gun_of(id))->name;
    switch (id) {
    case WeaponId::BattleRifle: return "Battle";
    case WeaponId::Sniper:      return "Sniper";
    case WeaponId::Shotgun:     return "Shotgun";
    default:                    return "Auto";
    }
}

const char* weapon_key(WeaponId id) {
    if (pilot_gun_of(id) >= 0) return pg_gun_get(pilot_gun_of(id))->key;
    switch (id) {
    case WeaponId::BattleRifle: return "battle";
    case WeaponId::Sniper:      return "sniper";
    case WeaponId::Shotgun:     return "shotgun";
    default:                    return "auto";
    }
}

bool weapon_from_key(const char* key, WeaponId& out) {
    for (int i = 0; key && i < kWeaponCount; ++i) {
        if (std::strcmp(key, weapon_key(static_cast<WeaponId>(i))) != 0) continue;
        out = static_cast<WeaponId>(i);
        return true;
    }
    return false;
}

WeaponId next_pilot_weapon(WeaponId current, int gun_class) {
    const int now = pilot_gun_of(current);
    const bool inside = now >= 0 && pg_gun_get(now)->gun_class == gun_class;
    for (int k = 1; k <= PG_GUN_COUNT; ++k) {
        const int g = inside ? (now + k) % PG_GUN_COUNT : k - 1;
        if (pg_gun_get(g)->gun_class == gun_class) return pilot_weapon(g);
    }
    return current;
}

int weapon_group(WeaponId id) {
    const int gun = pilot_gun_of(id);
    return gun < 0 ? 0 : 1 + static_cast<int>(pg_gun_get(gun)->gun_class);
}

const char* weapon_group_name(int group) {
    static const char* const names[kWeaponGroups] = {"Sandbox", "SMGs", "Pistols", "Rifles", "Machine Guns", "Shotguns", "Snipers", "Launchers"};
    return names[std::clamp(group, 0, kWeaponGroups - 1)];
}

WeaponId step_weapon(WeaponId current, int step) {
    WeaponId order[kWeaponCount];
    int n = 0, at = 0;
    for (int g = 0; g < kWeaponGroups; ++g) {
        for (int i = 0; i < kWeaponCount; ++i) {
            const WeaponId id = static_cast<WeaponId>(i);
            if (weapon_group(id) != g) continue;
            if (id == current) at = n;
            order[n++] = id;
        }
    }
    return order[((at + step) % n + n) % n];
}

WeaponId step_weapon_group(WeaponId current, int step) {
    const int group = ((weapon_group(current) + step) % kWeaponGroups + kWeaponGroups) % kWeaponGroups;
    for (int i = 0; i < kWeaponCount; ++i)
        if (weapon_group(static_cast<WeaponId>(i)) == group) return static_cast<WeaponId>(i);
    return current;
}

void refresh_pilot_weapon(WeaponStats& w) {
    if (w.gun < 0) return;
    const pg_gun* g  = weapon_gun(w);
    w.damage         = g->damage_near;
    w.rpm            = 60.0f * g->fire_rate_per_sec;
    w.ads_zoom       = pg_zoom_magnification(g);
    w.ads_time       = g->zoom_in_sec;
    w.hip_spread_deg = g->spread_stand_deg;
    w.ads_spread_deg = g->spread_ads_deg[0];
    w.bolt_action    = g->rechamber_sec > 0.0f;
}

// What the rest of the sandbox needs to know about a mods/pilot-guns weapon. The look and sound are placeholders.
static WeaponStats pilot_gun_stats(int gun) {
    const pg_gun* g = pg_gun_get(gun);
    WeaponStats w{};
    w.gun            = gun;
    refresh_pilot_weapon(w);
    w.auto_fire      = g->fire_mode == PG_FIRE_AUTO;
    // Harder hits sound lower and longer. All bolts of a shot together, but the big ones would vanish without the limits
    const float punch = g->damage_near * static_cast<float>(g->bolts > 1 ? g->bolts : 1);
    w.viewmodel_kick = std::clamp(0.25f + 0.012f * punch, 0.4f, 1.8f);
    w.audio_pitch    = std::clamp(1.42f - 0.014f * punch, 0.55f, 1.3f);
    w.audio_length   = std::clamp(0.45f + 0.016f * punch, 0.6f, 1.8f);
    if (gun < PG_R101) { // as they were before the big ones came
        w.viewmodel_kick = std::min(w.viewmodel_kick, 0.8f);
        w.audio_pitch    = std::max(w.audio_pitch, 0.7f);
        w.audio_length   = std::min(w.audio_length, 1.3f);
    }
    w.sight_y        = 0.061f;
    switch (g->gun_class) {
    case PG_CLASS_PISTOL:  w.sight_z = -0.16f; w.muzzle_z = -0.42f; break;
    case PG_CLASS_SMG:     w.sight_z = -0.13f; w.muzzle_z = -0.55f; break;
    case PG_CLASS_SHOTGUN: w.sight_z = -0.13f; w.muzzle_z = -0.64f; break;
    case PG_CLASS_LMG:     w.sight_z = -0.13f; w.muzzle_z = -0.76f; break;
    case PG_CLASS_SNIPER:  w.sight_z = -0.13f; w.muzzle_z = -0.84f; break;
    case PG_CLASS_LAUNCHER: w.sight_z = -0.13f; w.muzzle_z = -0.66f; break;
    default:               w.sight_z = -0.13f; w.muzzle_z = -0.71f; break;
    }
    w.scoped = pg_zoom_magnification(pg_gun_get(gun)) > 2.4f && g->gun_class == PG_CLASS_SNIPER;
    if (w.scoped) { // eye behind the scope, on its axis
        w.sight_y = 0.049f;
        w.sight_z = -0.11f;
    }
    return w;
}

WeaponStats weapon_defaults(WeaponId id) {
    if (pilot_gun_of(id) >= 0) return pilot_gun_stats(pilot_gun_of(id));
    WeaponStats w{};
    switch (id) {
    case WeaponId::BattleRifle:
        // FAL-style full-power semi-auto rifle: 2x true optical magnification, deliberate recoil
        w.damage            = 36.0f;
        w.pellet_count      = 1;
        w.auto_fire         = false;
        w.rpm               = 650.0f;
        w.ads_zoom          = 2.0f;
        w.ads_time          = 0.22f;
        w.hip_spread_deg    = 0.8f;
        w.ads_spread_deg    = 0.0f;
        w.recoil_pitch_deg  = 1.6f;
        w.recoil_yaw_deg    = 0.35f;
        w.recoil_recover_hz = 8.0f;
        w.viewmodel_kick    = 1.7f;
        w.audio_pitch       = 0.80f;
        w.audio_length      = 1.30f;
        w.muzzle_z          = -0.70f;
        w.sight_y           = 0.061f;  // front post tip, framed by the rear sight blocks
        w.sight_z           = -0.13f;
        break;
    case WeaponId::Sniper:
        // One-shot head, two-shot body / limbs at 100 HP, one-shot 75 HP disc; 1.0 s bolt cadence (60 RPM); 5x optical scope
        w.damage            = 75.0f;
        w.pellet_count      = 1;
        w.auto_fire         = false;
        w.rpm               = 60.0f;
        w.ads_zoom          = 5.0f;
        w.ads_time          = 0.30f;
        w.hip_spread_deg    = 3.0f;
        w.ads_spread_deg    = 0.0f;
        w.recoil_pitch_deg  = 3.5f;
        w.recoil_yaw_deg    = 0.5f;
        w.recoil_recover_hz = 5.0f;
        w.viewmodel_kick    = 2.4f;
        w.scoped            = true;
        w.bolt_action       = true;
        w.audio_pitch       = 0.62f;
        w.audio_length      = 1.80f;
        w.muzzle_z          = -0.80f;
        w.sight_y           = 0.049f;  // scope axis
        w.sight_z           = -0.11f;  // ocular bell
        break;
    case WeaponId::Shotgun:
        // Pump-action 12-gauge: 84 RPM (+20% vs 70 RPM, ~0.714 s cycle), 8 pellets in a 5.5 deg hip cone (tighter 3.4 deg ADS),
        // 15.12 dmg/pellet (-10% vs 16.8; 120.96 total close-range body dmg) with linear falloff from 8m to 30% at 25m,
        // headshot mult per pellet, plus sniper-style cycle progress arc & ready-to-shoot flash.
        w.damage            = 15.12f;
        w.pellet_count      = 8;
        w.falloff_start_m   = 8.0f;
        w.falloff_end_m     = 25.0f;
        w.falloff_min_mult  = 0.30f;
        w.auto_fire         = false;
        w.rpm               = 84.0f;
        w.ads_zoom          = 1.25f;
        w.ads_time          = 0.22f;
        w.hip_spread_deg    = 5.5f;
        w.ads_spread_deg    = 3.4f;
        w.recoil_pitch_deg  = 2.8f;
        w.recoil_yaw_deg    = 0.6f;
        w.recoil_recover_hz = 6.5f;
        w.viewmodel_kick    = 2.1f;
        w.is_shotgun        = true;
        w.audio_pitch       = 0.72f;
        w.audio_length      = 1.45f;
        w.muzzle_z          = -0.66f;
        w.sight_y           = 0.042f;  // brass bead tip over the top rib
        w.sight_z           = -0.20f;
        break;
    case WeaponId::AutoRifle:
    default:
        // Existing sandbox rifle: full-auto 600 RPM, ADS zoom/time from free-aim profile, 18 damage
        w.damage        = 18.0f;
        w.pellet_count  = 1;
        w.auto_fire     = true;
        w.rpm           = 600.0f;
        w.follow_fa_ads = true;
        w.ads_zoom      = 1.3f;
        w.ads_time      = 0.18f;
        break;
    }
    return w;
}

const char* bolt_phase_name(BoltPhase p) {
    switch (p) {
    case BoltPhase::Settle: return "Settle";
    case BoltPhase::Lift:   return "Lift";
    case BoltPhase::Pull:   return "Pull";
    case BoltPhase::Push:   return "Push";
    case BoltPhase::Lock:   return "Lock";
    default:                return "Locked";
    }
}

static float bolt_smooth(float lo, float hi, float x) {
    const float t = std::clamp((x - lo) / std::max(1e-6f, hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

BoltPose bolt_cycle_pose(float p) {
    BoltPose b{};
    if (p >= 1.0f) return b; // locked & ready
    if (p < kBoltSettleEnd) {
        b.phase = BoltPhase::Settle;
    } else if (p < kBoltLiftEnd) {
        b.phase = BoltPhase::Lift;
        b.lift  = bolt_smooth(kBoltSettleEnd, kBoltLiftEnd, p);
    } else if (p < kBoltPullEnd) {
        b.phase  = BoltPhase::Pull;
        b.lift   = 1.0f;
        b.travel = bolt_smooth(kBoltLiftEnd, kBoltPullEnd, p);
    } else if (p < kBoltPushEnd) {
        b.phase  = BoltPhase::Push;
        b.lift   = 1.0f;
        b.travel = 1.0f - bolt_smooth(kBoltPullEnd, kBoltPushEnd, p);
    } else {
        b.phase = BoltPhase::Lock;
        b.lift  = 1.0f - bolt_smooth(kBoltPushEnd, 1.0f, p);
    }
    return b;
}

BoltCycleTracker::Events BoltCycleTracker::update(float cooldown_sec, float interval_sec, float dt) {
    Events ev{};
    ready_cue_s = std::max(0.0f, ready_cue_s - std::max(0.0f, dt));
    // The controller reloads cooldown to the full interval on every shot, so a rise means "just fired"
    if (cooldown_sec > prev_cooldown + 1e-6f && cooldown_sec > 0.0f) {
        cycling = true;
        ready_cue_s = 0.0f;
        ev.shot_started = true;
    }
    prev_cooldown = cooldown_sec;
    progress = bolt_cycle_progress(cooldown_sec, interval_sec);
    if (!cycling) {
        phase = BoltPhase::Locked;
        progress = 1.0f;
        return ev;
    }
    if (cooldown_sec <= 0.0f) {
        cycling = false;
        phase = BoltPhase::Locked;
        progress = 1.0f;
        ready_cue_s = kBoltReadyCueS;
        ev.ready = true;
        ev.phase_changed = true;
        ev.phase = BoltPhase::Locked;
        return ev;
    }
    const BoltPhase now = bolt_cycle_pose(progress).phase;
    ev.phase_changed = now != phase;
    phase = now;
    ev.phase = phase;
    return ev;
}

Vec3 apply_spread(Vec3 dir, float spread_deg, RangeRng& rng) {
    if (spread_deg <= 1e-4f) return dir;
    const float r_max = std::tan(0.5f * spread_deg * kDegToRad);
    const float r = r_max * std::sqrt(rng.uniform());
    const float a = rng.uniform() * 2.0f * kPi;
    const Vec3 up = (std::fabs(dir.z) < 0.95f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 u = normalize(cross(dir, up));
    const Vec3 v = cross(u, dir);
    return normalize(dir + u * (r * std::cos(a)) + v * (r * std::sin(a)));
}

} // namespace sb
