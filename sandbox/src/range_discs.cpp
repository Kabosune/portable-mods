#include "range_discs.h"

#include <algorithm>
#include <cmath>

namespace sb {

static constexpr float kBurstS = 0.10f; // break flash duration

Vec3 DiscThrower::launcher_pos(int side) {
    return {side == 0 ? -kDiscLauncherX : kDiscLauncherX, kDiscLauncherY, kDiscLauncherZ};
}

Vec3 DiscThrower::launch_velocity(int side, float speed, float angle_deg, float heading_deg) {
    const float a  = angle_deg * kDegToRad;
    const float hd = heading_deg * kDegToRad;
    const float across = (side == 0) ? 1.0f : -1.0f; // left launcher throws toward +X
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

float DiscThrower::clamped_radius() const { return std::clamp(cfg.radius, 0.08f, 1.0f); }

void DiscThrower::reset() {
    rng_.reseed(cfg.seed);
    discs_.clear();
    shards_.clear();
    bursts_.clear();
    relaunch_timers_.clear();
    sim_time_     = 0.0f;
    since_launch_ = 0.0f;
    next_side_    = 0;
    // First disc leaves after the relaunch delay (a beat to get ready), not on frame 0
    relaunch_timers_.push_back(std::max(0.05f, cfg.relaunch_delay_s));
}

void DiscThrower::launch_one() {
    int side = next_side_;
    if (cfg.alternate_sides) {
        next_side_ = 1 - next_side_;
    } else {
        side = rng_.range_int(0, 1);
        next_side_ = side;
    }
    const float speed   = std::max(1.0f, cfg.launch_speed + rng_.range(-cfg.speed_spread, cfg.speed_spread));
    const float angle   = std::clamp(cfg.launch_angle_deg + rng_.range(-cfg.angle_spread_deg, cfg.angle_spread_deg), 5.0f, 85.0f);
    const float heading = rng_.range(-cfg.heading_spread_deg, cfg.heading_spread_deg);

    ClayDisc d{};
    d.side       = side;
    d.launch_pos = launcher_pos(side);
    d.launch_vel = launch_velocity(side, speed, angle, heading);
    d.pos        = d.launch_pos;
    d.age        = 0.0f;
    d.serial     = ++serial_;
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
    for (size_t i = 0; i < discs_.size();) {
        ClayDisc& d = discs_[i];
        d.age += dt;
        const Vec3 p = ballistic_position(d.launch_pos, d.launch_vel, g, d.age);
        const float vz = d.launch_vel.z - g * d.age;
        const bool below = vz < 0.0f && p.z < retire_z(clamped_radius());
        const bool walled = std::fabs(p.x) > kDiscMaxAbsX || p.y < 13.0f || p.y > 75.0f;
        if (below || walled || d.age > kDiscMaxFlightS) {
            stats.misses++;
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

void DiscThrower::break_disc(int index, Vec3 shooter_pos) {
    if (index < 0 || index >= static_cast<int>(discs_.size())) return;
    const ClayDisc d = discs_[static_cast<size_t>(index)];
    discs_.erase(discs_.begin() + index);

    stats.hits++;
    stats.streak++;
    stats.best_streak = std::max(stats.best_streak, stats.streak);
    stats.last_hit_dist_m = length(d.pos - shooter_pos);
    stats.last_hit_air_s  = d.age;
    relaunch_timers_.push_back(std::max(0.0f, cfg.relaunch_delay_s));

    bursts_.push_back({d.pos, kBurstS});
    // Shatter: 10 shards fan out radially in the disc plane plus some carry-on momentum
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

void DiscThrower::append_render(std::vector<RenderDisc>& discs_out, std::vector<RenderBox>& shards_out, Vec3 viewer) const {
    const float r = clamped_radius();
    for (const auto& d : discs_) {
        RenderDisc rd{};
        rd.center      = d.pos;
        rd.radius      = r;
        rd.face_toward = viewer;
        rd.emissive    = 0.12f;
        discs_out.push_back(rd);
    }
    for (const auto& bu : bursts_) {
        const float k = std::clamp(bu.life / kBurstS, 0.0f, 1.0f);
        RenderDisc rd{};
        rd.center      = bu.pos;
        rd.radius      = r * (1.0f + 1.8f * (1.0f - k));
        rd.face_toward = viewer;
        rd.emissive    = 0.9f * k;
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
        shards_out.push_back(b);
    }
}

} // namespace sb
