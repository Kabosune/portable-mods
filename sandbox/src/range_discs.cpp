#include "range_discs.h"

#include <algorithm>
#include <cmath>

namespace sb {

static constexpr float kBurstS     = 0.10f; // break flash duration
static constexpr float kChipBurstS = 0.07f; // non-lethal hit spark duration

const char* disc_launchers_name(DiscLaunchers l) {
    switch (l) {
    case DiscLaunchers::Near: return "Near pair";
    case DiscLaunchers::Far:  return "Far pair";
    default:                  return "Both";
    }
}

Vec3 DiscThrower::launcher_pos(int launcher) {
    const int l = std::clamp(launcher, 0, kDiscLauncherCount - 1);
    const float sx = (l & 1) ? 1.0f : -1.0f;
    if (launcher_is_far(l)) return {sx * kDiscFarLauncherX, kDiscFarLauncherY, kDiscFarLauncherZ};
    return {sx * kDiscLauncherX, kDiscLauncherY, kDiscLauncherZ};
}

Vec3 DiscThrower::launch_velocity(int launcher, float speed, float angle_deg, float heading_deg) {
    const int l = std::clamp(launcher, 0, kDiscLauncherCount - 1);
    const float a  = angle_deg * kDegToRad;
    // Near: straight across (+heading = downrange). Far: across, turned toward the shooter (-Y).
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

int DiscThrower::launch_order(DiscLaunchers set, const int** out) {
    static const int kNear[] = {0, 1};
    static const int kFar[]  = {2, 3};
    static const int kBoth[] = {0, 3, 1, 2}; // near / far alternate, and each pair alternates sides
    switch (set) {
    case DiscLaunchers::Near: *out = kNear; return 2;
    case DiscLaunchers::Far:  *out = kFar;  return 2;
    default:                  *out = kBoth; return 4;
    }
}

float DiscThrower::clamped_radius() const { return std::clamp(cfg.radius, 0.08f, 1.0f); }

void DiscThrower::reset() {
    rng_.reseed(cfg.seed);
    discs_.clear();
    shards_.clear();
    bursts_.clear();
    relaunch_timers_.clear();
    sim_time_     = 0.0f;
    since_launch_ = 0.0f;
    next_slot_    = 0;
    // First disc leaves after the relaunch delay (a beat to get ready), not on frame 0
    relaunch_timers_.push_back(std::max(0.05f, cfg.relaunch_delay_s));
}

void DiscThrower::launch_one() {
    const int* order = nullptr;
    const int n = launch_order(cfg.launchers, &order);
    int launcher;
    if (cfg.alternate_sides) {
        launcher = order[next_slot_ % n];
        next_slot_ = (next_slot_ + 1) % n;
    } else {
        launcher = order[rng_.range_int(0, n - 1)];
    }
    const float speed   = std::max(1.0f, cfg.launch_speed + rng_.range(-cfg.speed_spread, cfg.speed_spread));
    const float angle   = std::clamp(cfg.launch_angle_deg + rng_.range(-cfg.angle_spread_deg, cfg.angle_spread_deg), 5.0f, 85.0f);
    const float heading = rng_.range(-cfg.heading_spread_deg, cfg.heading_spread_deg);

    ClayDisc d{};
    d.launcher   = launcher;
    d.side       = launcher & 1;
    d.launch_pos = launcher_pos(launcher);
    d.launch_vel = launch_velocity(launcher, speed, angle, heading);
    d.pos        = d.launch_pos;
    d.age        = 0.0f;
    d.serial     = ++serial_;
    d.max_hp     = std::clamp(cfg.max_hp, 0.0f, kDiscMaxHp);
    d.hp         = d.max_hp;
    discs_.push_back(d);
    stats.launched++;
    since_launch_ = 0.0f;
}

void DiscThrower::step(float dt) {
    if (dt <= 0.0f) return;
    sim_time_     += dt;
    since_launch_ += dt;
    const float g = std::clamp(cfg.gravity, 0.5f, 40.0f);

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
                                 [](const DiscShard& s) { return s.life <= 0.0f || s.pos.z < kDummyMaxReachZ + 0.15f; }),
                  shards_.end());

    // Flight: exact ballistic positions; retire a disc the moment its next position would leave play
    const float floor_z = retire_z(clamped_radius());
    for (size_t i = 0; i < discs_.size();) {
        ClayDisc& d = discs_[i];
        d.age += dt;
        d.hit_flash = std::max(0.0f, d.hit_flash - dt);
        const Vec3 p = ballistic_position(d.launch_pos, d.launch_vel, g, d.age);
        const float vz = d.launch_vel.z - g * d.age;
        const bool below = vz < 0.0f && p.z < floor_z;
        const bool walled = std::fabs(p.x) > kDiscMaxAbsX || p.y < 13.0f || p.y > 75.0f;
        if (below || walled || d.age > kDiscMaxFlightS) {
            stats.misses++; // damaged-but-unbroken discs count as misses too
            stats.streak = 0;
            relaunch_timers_.push_back(std::max(0.0f, cfg.relaunch_delay_s));
            discs_.erase(discs_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        d.pos = p;
        ++i;
    }

    for (auto& t : relaunch_timers_) t -= dt;
    relaunch_timers_.erase(std::remove_if(relaunch_timers_.begin(), relaunch_timers_.end(),
                                          [](float t) { return t <= 0.0f; }),
                           relaunch_timers_.end());

    if (!cfg.enabled) {
        // Disabled: no launches; anything airborne is cleared so the range is empty
        discs_.clear();
        return;
    }
    const int max_air = std::clamp(cfg.max_in_flight, 1, kDiscMaxInFlight);
    const int busy = static_cast<int>(discs_.size() + relaunch_timers_.size());
    if (busy < max_air && since_launch_ >= std::max(0.1f, cfg.launch_interval_s)) {
        launch_one();
    }
}

DiscHit DiscThrower::raycast(Vec3 origin, Vec3 dir_unit, float max_dist) const {
    DiscHit best{};
    float best_t = max_dist;
    const float r = clamped_radius();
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

    // Non-lethal: tint flash, a small spark puff and a few chips knocked off the hit side
    d.hit_flash = kDiscHitFlashS;
    const float r = clamped_radius();
    bursts_.push_back({hit_point, kChipBurstS, kChipBurstS, 0.45f});
    const Vec3 away = normalize(hit_point - shooter_pos);
    const float g = std::clamp(cfg.gravity, 0.5f, 40.0f);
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
    relaunch_timers_.push_back(std::max(0.0f, cfg.relaunch_delay_s));

    bursts_.push_back({d.pos, kBurstS, kBurstS, 1.0f});
    // Shatter: 10 shards fan out radially in the disc plane plus some carry-on momentum (sizes scale with the disc)
    const float g = std::clamp(cfg.gravity, 0.5f, 40.0f);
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
        shards_.push_back(s);
    }
}

void DiscThrower::append_render(std::vector<RenderDisc>& discs_out, std::vector<RenderBox>& boxes_out, Vec3 viewer) const {
    const float r = clamped_radius();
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
        rd.radius      = r * bu.scale * (1.0f + 1.8f * (1.0f - k));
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
