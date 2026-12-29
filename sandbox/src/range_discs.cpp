#include "range_discs.h"

#include <algorithm>
#include <cmath>

namespace sb {

static constexpr float kBurstS     = 0.10f; // break flash duration

const char* disc_launchers_name(DiscLaunchers l) {
    switch (l) {
    case DiscLaunchers::Near: return "Close / Near (3)";
    case DiscLaunchers::Mid:  return "Mid (2)";
    case DiscLaunchers::Far:  return "Far (3)";
    default:                  return "All (8)";
    }
}

Vec3 DiscThrower::launcher_pos(int launcher) {
    const int l = std::clamp(launcher, 0, kDiscLauncherCount - 1);
    if (l == 4) return {0.0f, kDiscNearCentreY, kDiscNearCentreZ};
    if (l == 5) return {0.0f, kDiscFarLauncherY, kDiscFarCentreZ};
    const float sx = (l & 1) ? 1.0f : -1.0f;
    if (launcher_is_far(l)) return {sx * kDiscFarLauncherX, kDiscFarLauncherY, kDiscFarLauncherZ};
    if (launcher_is_mid(l)) return {sx * kDiscMidLauncherX, kDiscMidLauncherY, kDiscMidLauncherZ};
    return {sx * kDiscLauncherX, kDiscLauncherY, kDiscLauncherZ};
}

Vec3 DiscThrower::launch_velocity(int launcher, float speed, float angle_deg, float heading_deg) {
    const int l = std::clamp(launcher, 0, kDiscLauncherCount - 1);
    const float a  = angle_deg * kDegToRad;
    const float horiz_c = speed * std::cos(a);
    if (launcher_is_centre(l)) {
        // Centre: near throws downrange (+Y), far toward the shooter (-Y); +heading turns toward +X
        const float hc = heading_deg * kDegToRad;
        const float fwd = (l == 4) ? 1.0f : -1.0f;
        return {horiz_c * std::sin(hc), fwd * horiz_c * std::cos(hc), speed * std::sin(a)};
    }
    // Near side: straight across (+heading = downrange). Far side: across, turned toward the shooter (-Y).
    const float base = launcher_is_far(l) ? -kDiscFarHeadingDeg : 0.0f;
    const float hd = (base + heading_deg) * kDegToRad;
    const float across = (l & 1) ? -1.0f : 1.0f; // left launchers throw toward +X
    const float horiz = speed * std::cos(a);
    return {across * horiz * std::cos(hd), horiz * std::sin(hd), speed * std::sin(a)};
}

Vec3 DiscThrower::ballistic_position(Vec3 p0, Vec3 v0, float gravity, float t) {
    return {p0.x + v0.x * t, p0.y + v0.y * t, p0.z + v0.z * t - 0.5f * gravity * t * t};
}

float DiscThrower::apex_z(Vec3 p0, Vec3 v0, float gravity) {
    if (v0.z <= 0.0f) return p0.z;
    return p0.z + v0.z * v0.z / (2.0f * std::max(0.1f, gravity));
}

int DiscThrower::active_launchers(DiscLaunchers set, const int** out) {
    static const int kNear[] = {0, 4, 1};
    static const int kMid[]  = {6, 7};
    static const int kFar[]  = {2, 5, 3};
    static const int kAll[]  = {0, 4, 1, 6, 7, 2, 5, 3};
    switch (set) {
    case DiscLaunchers::Near: *out = kNear; return 3;
    case DiscLaunchers::Mid:  *out = kMid;  return 2;
    case DiscLaunchers::Far:  *out = kFar;  return 3;
    default:                  *out = kAll;  return 8;
    }
}

DiscThrower::DiscThrower() {
    discs_.reserve(kMaxActiveDiscs);
    shards_.reserve(kMaxDiscShards);
    bursts_.reserve(kMaxDiscBursts);
}

int DiscThrower::effective_max_in_flight() const {
    if (cfg.continuous_launch) {
        if (cfg.max_in_flight <= 0) return kMaxActiveDiscs;
        return std::clamp(cfg.max_in_flight, 1, kMaxActiveDiscs);
    }
    if (cfg.max_in_flight <= 0) return active_launcher_count();
    return std::clamp(cfg.max_in_flight, 1, kDiscMaxInFlight);
}

bool DiscThrower::launcher_has_active_disc(int launcher) const {
    for (const auto& d : discs_) {
        if (d.launcher == launcher) return true;
    }
    return false;
}

float DiscThrower::next_interval() {
    const float j = std::max(0.0f, cfg.interval_jitter_s);
    return std::max(kDiscMinIntervalS, cfg.launch_interval_s + rng_.range(-j, j));
}

float DiscThrower::clamped_radius() const { return std::clamp(cfg.radius, 0.08f, kDiscMaxRadius); }

void DiscThrower::reset() {
    rng_.reseed(cfg.seed);
    discs_.clear();
    shards_.clear();
    bursts_.clear();
    sim_time_       = 0.0f;
    since_last_end_ = 1e3f;
    // Opposing wall pairs (near 0/1, mid 6/7, and far 2/3) start in staggered opposite phase (~half interval
    // apart, with small organic variation) so each side delivers the next disc right as you finish shooting
    // the previous one. Pairs are offset across the half-period from each other; centre launchers run independently.
    const float base = std::max(kDiscMinIntervalS, cfg.launch_interval_s);
    const float pair_j = std::min(std::max(0.0f, cfg.interval_jitter_s) * 0.25f, base * 0.18f);

    const int near_first = rng_.range_int(0, 1);
    const float t_near = kDiscFirstLaunchS + rng_.range(0.0f, 0.18f * base);
    launcher_timer_[near_first]     = t_near;
    launcher_timer_[near_first ^ 1] = t_near + std::max(kDiscMinIntervalS, 0.5f * base + rng_.range(-pair_j, pair_j));

    const int mid_first = 6 + rng_.range_int(0, 1);
    const float t_mid = kDiscFirstLaunchS + 0.17f * base + rng_.range(0.0f, 0.16f * base);
    launcher_timer_[mid_first]     = t_mid;
    launcher_timer_[mid_first ^ 1] = t_mid + std::max(kDiscMinIntervalS, 0.5f * base + rng_.range(-pair_j, pair_j));

    const int far_first = 2 + rng_.range_int(0, 1);
    const float t_far = kDiscFirstLaunchS + 0.34f * base + rng_.range(0.0f, 0.16f * base);
    launcher_timer_[far_first]     = t_far;
    launcher_timer_[far_first ^ 1] = t_far + std::max(kDiscMinIntervalS, 0.5f * base + rng_.range(-pair_j, pair_j));

    // Centre launchers: independent random phases spread across the interval
    launcher_timer_[4] = kDiscFirstLaunchS + rng_.range(0.35f, 0.90f) * base;
    launcher_timer_[5] = kDiscFirstLaunchS + rng_.range(0.55f, 1.15f) * base;
    centre_x_ = rng_.range(-kDiscCentreRoamX, kDiscCentreRoamX);
}

float DiscThrower::centre_reveal() const {
    if (!cfg.enabled || (cfg.launchers != DiscLaunchers::Near && cfg.launchers != DiscLaunchers::All)) return 0.0f;
    const float t = launcher_timer_[4];
    if (t > kDiscCentreTelegraphS) return 0.0f;
    return std::clamp((kDiscCentreTelegraphS - t) / 0.12f, 0.0f, 1.0f); // quick pop-in, then held until it throws
}

void DiscThrower::launch_one(int launcher) {
    const float speed   = std::max(1.0f, cfg.launch_speed + rng_.range(-cfg.speed_spread, cfg.speed_spread));
    const float angle   = std::clamp(cfg.launch_angle_deg + rng_.range(-cfg.angle_spread_deg, cfg.angle_spread_deg), 5.0f, 85.0f);
    float heading = rng_.range(-cfg.heading_spread_deg, cfg.heading_spread_deg);
    if (launcher_is_centre(launcher)) heading += rng_.range(-kDiscCentreFanDeg, kDiscCentreFanDeg);

    ClayDisc d{};
    d.launcher   = launcher;
    d.side       = launcher_side(launcher);
    d.launch_pos = launcher_pos(launcher);
    if (launcher == 4) {
        // Roaming centre launcher: throw from where it appeared, then pick the next spot along the X line
        d.launch_pos.x = centre_x_;
        centre_x_ = rng_.range(-kDiscCentreRoamX, kDiscCentreRoamX);
    }
    d.launch_vel = launch_velocity(launcher, speed, angle, heading);
    d.pos        = d.launch_pos;
    d.age        = 0.0f;
    d.serial     = ++serial_;
    d.max_hp     = std::clamp(cfg.max_hp, 0.0f, kDiscMaxHp);
    d.hp         = d.max_hp;
    if (static_cast<int>(discs_.size()) >= kMaxActiveDiscs) {
        discs_.erase(discs_.begin());
    }
    discs_.push_back(d);
    stats.launched++;
}

void DiscThrower::step(float dt) {
    if (dt <= 0.0f) return;
    sim_time_       += dt;
    since_last_end_ += dt;
    const float g = std::clamp(cfg.gravity, 0.5f, kDiscMaxGravity);

    // Shard debris (visual only): tumble + gravity, retire before it could reach dummy height
    for (auto& s : shards_) {
        s.life -= dt;
        s.vel.z -= g * dt;
        s.pos = s.pos + s.vel * dt;
        s.yaw += s.spin * dt;
    }
    for (auto& b : bursts_) b.life -= dt;
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(), [](const Burst& b) { return b.life <= 0.0f; }),
                  bursts_.end());
    shards_.erase(std::remove_if(shards_.begin(), shards_.end(),
                                 [](const DiscShard& s) { return s.life <= 0.0f || s.pos.z < 1.85f; }),
                  shards_.end());

    // Flight: exact ballistic positions. Discs are free to fly past the firing range boundary walls
    // and continue their natural ballistic arc outside the range. Inside the range footprint,
    // descending discs retire at retire_z(r) to stay clear of standing dummies; outside the range,
    // they fly down to ground/floor contact (z <= kDiscOutsideGroundZ + r) or safety lifetime/distance caps.
    const float r = clamped_radius();
    const float range_floor_z = retire_z(r);
    const float outside_floor_z = kDiscOutsideGroundZ + r;
    for (size_t i = 0; i < discs_.size();) {
        ClayDisc& d = discs_[i];
        d.age += dt;
        d.hit_flash = std::max(0.0f, d.hit_flash - dt);
        const Vec3 p = ballistic_position(d.launch_pos, d.launch_vel, g, d.age);
        const float vz = d.launch_vel.z - g * d.age;
        const bool inside_range = std::fabs(p.x) <= kDiscMaxAbsX && p.y >= 16.0f && p.y <= 75.5f;
        const float floor_z = inside_range ? range_floor_z : outside_floor_z;
        const bool hit_floor = (vz < 0.0f && p.z < floor_z) || (!inside_range && p.z <= outside_floor_z);
        const float dist_from_launch = length(p - d.launch_pos);
        if (hit_floor || d.age > kDiscMaxFlightS || dist_from_launch > kDiscMaxRangeM) {
            stats.misses++; // damaged-but-unbroken discs count as misses too
            stats.streak = 0;
            since_last_end_ = 0.0f;
            discs_.erase(discs_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        d.pos = p;
        ++i;
    }

    if (!cfg.enabled) {
        // Disabled: no launches; anything airborne is cleared so the range is empty
        discs_.clear();
        return;
    }
    // Decrement all active launcher timers first so partner re-phasing is order-independent.
    const int* act = nullptr;
    const int n = active_launchers(cfg.launchers, &act);
    const int cap = std::min(effective_max_in_flight(), kMaxActiveDiscs);
    for (int k = 0; k < n; ++k) {
        launcher_timer_[act[k]] -= dt;
    }
    for (int k = 0; k < n; ++k) {
        const int l = act[k];
        if (launcher_timer_[l] > 0.0f) continue;
        if (cfg.continuous_launch) {
            if (static_cast<int>(discs_.size()) >= cap) {
                if (cap >= kMaxActiveDiscs && !discs_.empty()) {
                    // Hard active-disc safety cap: recycle the oldest disc in place (zero allocations)
                    discs_.erase(discs_.begin());
                } else {
                    continue;
                }
            }
        } else {
            if (launcher_has_active_disc(l)) continue;
            if (static_cast<int>(discs_.size()) >= cap) continue;
            const bool was_full = static_cast<int>(discs_.size()) + 1 >= cap;
            if (was_full && since_last_end_ < std::max(0.0f, cfg.relaunch_delay_s)) continue;
        }
        const float overshoot = std::max(launcher_timer_[l], -dt);
        launch_one(l);
        if (launcher_has_partner(l)) {
            // Opposing pair (0/1 or 2/3): cue the opposite launcher ~half an interval out with small
            // organic variation so the pair stays in a smooth alternating rhythm without drifting in-phase.
            const float base = std::max(kDiscMinIntervalS, cfg.launch_interval_s);
            const float pair_j = std::min(std::max(0.0f, cfg.interval_jitter_s) * 0.25f, base * 0.18f);
            const float half_iv = std::max(kDiscMinIntervalS, 0.5f * base + rng_.range(-pair_j, pair_j));
            const int partner = launcher_partner(l);
            launcher_timer_[partner] = std::max(kDiscMinIntervalS, half_iv + overshoot);
            launcher_timer_[l] = std::max(half_iv + kDiscMinIntervalS, base + rng_.range(-pair_j, pair_j) + overshoot);
        } else {
            // Centre launchers run on their own independent jittered interval
            launcher_timer_[l] = std::max(kDiscMinIntervalS, next_interval() + overshoot);
        }
    }
}

DiscHit DiscThrower::raycast(Vec3 origin, Vec3 dir_unit, float max_dist, float grow) const {
    DiscHit best{};
    float best_t = max_dist;
    const float r = clamped_radius() + grow;
    for (int i = 0; i < static_cast<int>(discs_.size()); ++i) {
        const Vec3 oc = discs_[static_cast<size_t>(i)].pos - origin;
        const float tc = dot(oc, dir_unit);
        if (tc < 0.0f) continue;
        const float d2 = dot(oc, oc) - tc * tc;
        if (d2 > r * r) continue;
        const float t = tc - std::sqrt(std::max(0.0f, r * r - d2));
        if (t < 0.0f || t > best_t) continue;
        best_t = t;
        best.hit = true;
        best.index = i;
        best.distance = t;
        best.point = origin + dir_unit * t;
    }
    return best;
}

DiscDamageResult DiscThrower::damage_disc(int index, float damage, Vec3 shooter_pos, Vec3 hit_point) {
    DiscDamageResult res{};
    if (index < 0 || index >= static_cast<int>(discs_.size())) return res;
    ClayDisc& d = discs_[static_cast<size_t>(index)];
    const float dmg = std::max(0.0f, damage);
    res.valid    = true;
    res.damage   = dmg;
    res.max_hp   = d.max_hp;
    res.distance = length(d.pos - shooter_pos);
    res.air_s    = d.age;
    d.hits++;
    res.hits = d.hits;
    stats.hits++;
    d.hp = std::max(0.0f, d.hp - dmg);
    res.hp_left = d.hp;
    if (d.max_hp <= 0.0f || d.hp <= 0.0f) {
        res.broke = true;
        res.hp_left = 0.0f;
        break_disc(index, shooter_pos);
        return res;
    }

    // Non-lethal: tint flash (the disc keeps its size: no expanding puff) and a few chips knocked off the hit side
    d.hit_flash = kDiscHitFlashS;
    const float r = clamped_radius();
    const Vec3 away = normalize(hit_point - shooter_pos);
    const float g = std::clamp(cfg.gravity, 0.5f, kDiscMaxGravity);
    const Vec3 vel_now{d.launch_vel.x, d.launch_vel.y, d.launch_vel.z - g * d.age};
    for (int k = 0; k < 3; ++k) {
        const float a = rng_.range(0.0f, 2.0f * kPi);
        const Vec3 radial{std::cos(a), rng_.range(-0.3f, 0.3f), std::sin(a)};
        DiscShard s{};
        s.pos   = hit_point;
        s.vel   = vel_now * 0.5f - away * rng_.range(1.0f, 2.0f) + radial * rng_.range(1.5f, 3.0f);
        const float sz = r * rng_.range(0.10f, 0.16f);
        s.half  = {sz, sz * 0.8f, sz * 0.4f};
        s.yaw   = a;
        s.spin  = rng_.range(-18.0f, 18.0f);
        s.max_life = rng_.range(0.22f, 0.36f);
        s.life  = s.max_life;
        s.color = Vec3{1.00f, 0.62f, 0.22f};
        if (static_cast<int>(shards_.size()) >= kMaxDiscShards) {
            shards_.erase(shards_.begin());
        }
        shards_.push_back(s);
    }
    return res;
}

void DiscThrower::break_disc(int index, Vec3 shooter_pos) {
    if (index < 0 || index >= static_cast<int>(discs_.size())) return;
    const ClayDisc d = discs_[static_cast<size_t>(index)];
    discs_.erase(discs_.begin() + index);

    stats.breaks++;
    stats.streak++;
    stats.best_streak = std::max(stats.best_streak, stats.streak);
    stats.last_break_dist_m = length(d.pos - shooter_pos);
    stats.last_break_air_s  = d.age;
    since_last_end_ = 0.0f;

    if (static_cast<int>(bursts_.size()) >= kMaxDiscBursts) {
        bursts_.erase(bursts_.begin());
    }
    bursts_.push_back({d.pos, kBurstS, kBurstS});
    // Shatter: 10 shards fan out radially in the disc plane plus some carry-on momentum (sizes scale with the disc)
    const float g = std::clamp(cfg.gravity, 0.5f, kDiscMaxGravity);
    const Vec3 vel_now{d.launch_vel.x, d.launch_vel.y, d.launch_vel.z - g * d.age};
    const float r = clamped_radius();
    for (int k = 0; k < 10; ++k) {
        const float a = (static_cast<float>(k) + rng_.range(-0.3f, 0.3f)) * (2.0f * kPi / 10.0f);
        const Vec3 radial{std::cos(a), rng_.range(-0.4f, 0.4f), std::sin(a)};
        DiscShard s{};
        s.pos   = d.pos + radial * (r * 0.4f);
        s.vel   = vel_now * 0.35f + radial * rng_.range(2.2f, 4.5f) + Vec3{0.0f, 0.0f, 1.2f};
        const float sz = r * rng_.range(0.30f, 0.48f);
        s.half  = {sz, sz * 0.9f, sz * 0.35f};
        s.yaw   = a;
        s.spin  = rng_.range(-14.0f, 14.0f);
        s.max_life = rng_.range(0.45f, 0.75f);
        s.life  = s.max_life;
        s.color = (k % 3 == 0) ? Vec3{0.20f, 0.16f, 0.12f} : Vec3{1.00f, 0.50f, 0.14f};
        if (static_cast<int>(shards_.size()) >= kMaxDiscShards) {
            shards_.erase(shards_.begin());
        }
        shards_.push_back(s);
    }
}

void DiscThrower::append_render(std::vector<RenderDisc>& discs_out, std::vector<RenderBox>& boxes_out, Vec3 viewer) const {
    const float r = clamped_radius();
    // Roaming near-centre launcher: only visible for its short telegraph before a throw
    const float reveal = centre_reveal();
    if (reveal > 0.0f) {
        const float s = 0.55f + 0.45f * reveal;
        RenderBox body{};
        body.center   = {centre_x_, kDiscNearCentreY - 0.45f, kDiscNearCentreZ + 0.17f};
        body.half     = Vec3{0.42f, 0.32f, 0.26f} * s;
        body.color    = {0.22f, 0.30f, 0.26f};
        body.emissive = 0.10f + 0.45f * (1.0f - reveal);
        boxes_out.push_back(body);
        RenderBox stripe{};
        stripe.center   = {centre_x_, kDiscNearCentreY - 0.45f - 0.34f * s, kDiscNearCentreZ + 0.17f + 0.13f * s};
        stripe.half     = Vec3{0.43f, 0.03f, 0.06f} * s;
        stripe.color    = {0.98f, 0.55f, 0.14f};
        stripe.emissive = 0.6f;
        boxes_out.push_back(stripe);
    }
    for (const auto& d : discs_) {
        RenderDisc rd{};
        rd.center      = d.pos;
        rd.radius      = r;
        rd.face_toward = viewer;
        // Damage darkens the disc a little; a fresh hit flashes it hot white-orange
        const float frac  = d.max_hp > 0.0f ? std::clamp(d.hp / d.max_hp, 0.0f, 1.0f) : 1.0f;
        const float flash = std::clamp(d.hit_flash / kDiscHitFlashS, 0.0f, 1.0f);
        const float dark  = 0.62f + 0.38f * frac;
        rd.tint     = Vec3{dark, dark, dark} * (1.0f - flash) + Vec3{1.6f, 1.35f, 1.0f} * flash;
        rd.emissive = 0.12f + 0.65f * flash;
        discs_out.push_back(rd);

        // Floating HP bar once damaged (faces the shooter, like the dummies' bar)
        if (d.max_hp > 0.0f && d.hp < d.max_hp) {
            const Vec3 to_v = viewer - d.pos;
            const float yaw = std::atan2(to_v.x, -to_v.y); // local -Y toward the viewer
            const float c = std::cos(yaw), s = std::sin(yaw);
            const float full_w = std::max(0.22f, r * 1.1f);
            const float half_z = std::max(0.035f, r * 0.12f);
            const float top = d.pos.z + r + half_z * 2.5f;
            RenderBox bg{};
            bg.center  = {d.pos.x, d.pos.y, top};
            bg.half    = {full_w + 0.015f, 0.01f, half_z + 0.01f};
            bg.yaw_rad = yaw;
            bg.color   = {0.08f, 0.09f, 0.11f};
            boxes_out.push_back(bg);
            RenderBox fg = bg;
            const float w  = full_w * frac;
            const float lx = -full_w + w;
            fg.center   = {d.pos.x + lx * c - (-0.02f) * s, d.pos.y + lx * s + (-0.02f) * c, top};
            fg.half     = {std::max(0.005f, w), 0.012f, half_z};
            fg.color    = Vec3{0.95f, 0.22f, 0.18f} * (1.0f - frac) + Vec3{0.25f, 0.92f, 0.38f} * frac;
            fg.emissive = 0.55f;
            boxes_out.push_back(fg);
        }
    }
    for (const auto& bu : bursts_) {
        const float k = std::clamp(bu.life / std::max(1e-3f, bu.max_life), 0.0f, 1.0f);
        RenderDisc rd{};
        rd.center      = bu.pos;
        rd.radius      = r * (1.0f + 1.8f * (1.0f - k));
        rd.face_toward = viewer;
        rd.emissive    = 0.9f * k;
        rd.tint        = {1.3f, 1.15f, 0.9f};
        discs_out.push_back(rd);
    }
    for (const auto& s : shards_) {
        RenderBox b{};
        b.center  = s.pos;
        b.half    = s.half;
        b.yaw_rad = s.yaw;
        const float k = std::clamp(s.life / std::max(0.01f, s.max_life), 0.0f, 1.0f);
        b.color    = s.color * (0.6f + 0.4f * k) + Vec3{1.0f, 0.92f, 0.6f} * (0.35f * k * k);
        b.emissive = 0.75f * k * k;
        boxes_out.push_back(b);
    }
}

} // namespace sb
