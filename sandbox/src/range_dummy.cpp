#include "range_dummy.h"

#include <algorithm>
#include <cmath>

namespace sb {

const char* dummy_zone_name(DummyZone z) {
    switch (z) {
    case DummyZone::Head:       return "Head";
    case DummyZone::UpperBody:  return "Upper Body";
    case DummyZone::LowerLimbs: return "Lower/Limbs";
    default:                    return "?";
    }
}

const char* dummy_pattern_name(DummyPattern p) {
    switch (p) {
    case DummyPattern::Static:     return "Static";
    case DummyPattern::StrafeADAD: return "Strafe (ADAD)";
    case DummyPattern::RandomWalk: return "Random Walk";
    default:                       return "?";
    }
}

const std::vector<DummyPart>& dummy_parts() {
    // Adult ~1.78 m mannequin. Local space: feet at origin, facing -Y, +Z up. Small head relative
    // to the body (head ~0.25 m tall, shoulders ~0.6 m wide incl. arms), like competitive FPS hitboxes.
    static const Vec3 kHead{0.90f, 0.86f, 0.78f};
    static const Vec3 kNeck{0.55f, 0.52f, 0.48f};
    static const Vec3 kTorso{0.93f, 0.52f, 0.17f};
    static const Vec3 kAbdomen{0.80f, 0.44f, 0.15f};
    static const Vec3 kPelvis{0.30f, 0.33f, 0.38f};
    static const Vec3 kLimb{0.36f, 0.39f, 0.44f};
    static const Vec3 kLimbDark{0.27f, 0.29f, 0.33f};
    static const std::vector<DummyPart> parts = {
        {"head",       { 0.000f,  0.000f, 1.655f}, {0.095f, 0.105f, 0.125f}, DummyZone::Head,       kHead},
        {"neck",       { 0.000f,  0.000f, 1.490f}, {0.055f, 0.055f, 0.045f}, DummyZone::UpperBody,  kNeck},
        {"chest",      { 0.000f,  0.000f, 1.300f}, {0.190f, 0.110f, 0.150f}, DummyZone::UpperBody,  kTorso},
        {"abdomen",    { 0.000f,  0.000f, 1.050f}, {0.160f, 0.100f, 0.100f}, DummyZone::UpperBody,  kAbdomen},
        {"pelvis",     { 0.000f,  0.000f, 0.880f}, {0.170f, 0.100f, 0.070f}, DummyZone::LowerLimbs, kPelvis},
        {"upper_arm_l",{-0.245f,  0.000f, 1.270f}, {0.050f, 0.055f, 0.160f}, DummyZone::LowerLimbs, kLimb},
        {"upper_arm_r",{ 0.245f,  0.000f, 1.270f}, {0.050f, 0.055f, 0.160f}, DummyZone::LowerLimbs, kLimb},
        {"forearm_l",  {-0.250f, -0.040f, 0.970f}, {0.045f, 0.050f, 0.150f}, DummyZone::LowerLimbs, kLimbDark},
        {"forearm_r",  { 0.250f, -0.040f, 0.970f}, {0.045f, 0.050f, 0.150f}, DummyZone::LowerLimbs, kLimbDark},
        {"thigh_l",    {-0.095f,  0.000f, 0.600f}, {0.080f, 0.085f, 0.210f}, DummyZone::LowerLimbs, kLimb},
        {"thigh_r",    { 0.095f,  0.000f, 0.600f}, {0.080f, 0.085f, 0.210f}, DummyZone::LowerLimbs, kLimb},
        {"shin_l",     {-0.095f,  0.010f, 0.200f}, {0.060f, 0.070f, 0.200f}, DummyZone::LowerLimbs, kLimbDark},
        {"shin_r",     { 0.095f,  0.010f, 0.200f}, {0.060f, 0.070f, 0.200f}, DummyZone::LowerLimbs, kLimbDark},
    };
    return parts;
}

Vec3 StrafeDummy::lane_center_for_distance(int distance_m) {
    return {0.0f, 14.0f + static_cast<float>(distance_m), 0.0f};
}

void StrafeDummy::reset() {
    rng_.reseed(cfg.seed);
    lane_center_ = lane_center();
    feet_ = lane_center_;
    vel_ = {};
    wish_ = {};
    dir_ = 1;
    leg_timer_ = 0.0f;
    crouch_ = crouch_target_ = 0.0f;
    jump_z_ = jump_vz_ = 0.0f;
    shove_ = {};
    slow_ = 0.0f;
    strayed_ = false;
    reeled_sec_ = 0.0f;
    life_ = next_target_life();
    hp_ = cfg.max_hp;
    respawn_timer_ = 0.0f;
    first_dmg_time_ = -1.0f;
    sim_time_ = 0.0f;
    flash_timer_ = 0.0f;
    flash_kill_ = false;
}

float StrafeDummy::zone_mult(DummyZone z) const {
    switch (z) {
    case DummyZone::Head:      return cfg.head_mult;
    case DummyZone::UpperBody: return cfg.upper_mult;
    default:                   return cfg.limb_mult;
    }
}

void StrafeDummy::choose_next_leg(bool force_flip) {
    const float jit = std::clamp(cfg.jitter, 0.0f, 1.0f);
    const float hw  = std::max(0.5f, cfg.lane_half_width);
    const bool  was_moving = (wish_.x != 0.0f || wish_.y != 0.0f);

    if (cfg.pattern == DummyPattern::RandomWalk) {
        const float u_stop = rng_.uniform();
        const float ang    = rng_.range(0.0f, 2.0f * kPi);
        const float len    = rng_.range(0.40f, 1.40f) * (1.0f + jit * rng_.range(-0.4f, 0.4f));
        if (!force_flip && was_moving && u_stop < 0.25f * jit) {
            wish_ = {};
            leg_timer_ = rng_.range(0.10f, 0.35f);
            return;
        }
        Vec3 w{std::cos(ang), std::sin(ang), 0.0f};
        const Vec3 to_c = lane_center_ - feet_;
        const bool out_x = std::fabs(to_c.x) > hw * 0.8f;
        const bool out_y = std::fabs(to_c.y) > 2.0f;
        if (force_flip || out_x || out_y) {
            // Steer back toward the lane center with a random spread
            const float base = std::atan2(to_c.y, to_c.x);
            const float a2 = base + (ang / kPi - 1.0f) * 0.6f;
            w = {std::cos(a2), std::sin(a2), 0.0f};
        }
        wish_ = w;
        leg_timer_ = std::max(0.15f, len);
    } else {
        // StrafeADAD (Static never calls this)
        if (force_flip) {
            dir_ = (feet_.x > lane_center_.x) ? -1 : 1;
            leg_timer_ = rng_.range(cfg.strafe_min_s, cfg.strafe_max_s);
        } else {
            const float u_stop = rng_.uniform();
            const float u_fake = rng_.uniform();
            const float base   = rng_.range(cfg.strafe_min_s, std::max(cfg.strafe_min_s, cfg.strafe_max_s));
            const float spread = rng_.range(-0.45f, 0.45f);
            if (was_moving && u_stop < 0.30f * jit) {
                // Brief counter-strafe stop ("peek and hold"), the classic shoot-window
                wish_ = {};
                leg_timer_ = rng_.range(0.10f, 0.28f) * (0.6f + jit);
                return;
            }
            if (u_fake >= 0.18f * jit) dir_ = -dir_; // occasionally keep going (fake-out)
            leg_timer_ = std::max(0.12f, base * (1.0f + jit * spread));
        }
        wish_ = {static_cast<float>(dir_), 0.0f, 0.0f};
    }

    // Optional stance changes on each new movement leg (consume RNG unconditionally for repeatability)
    const float u_crouch = rng_.uniform();
    const float u_jump   = rng_.uniform();
    if (cfg.crouch) {
        if (u_crouch < 0.35f) crouch_target_ = (crouch_target_ > 0.5f) ? 0.0f : 1.0f;
    } else {
        crouch_target_ = 0.0f;
    }
    if (cfg.jump && jump_z_ <= 0.0f && jump_vz_ <= 0.0f && u_jump < 0.25f) {
        jump_vz_ = 3.4f; // ~0.6 m hop
    }
}

void StrafeDummy::step(float dt, Vec3 viewer_pos) {
    if (dt <= 0.0f) return;
    sim_time_ += dt;
    flash_timer_ = std::max(0.0f, flash_timer_ - dt);
    if (!cfg.enabled) return;

    if (length_sq(lane_center() - lane_center_) > 0.01f) strayed_ = false; // another lane: it starts there
    lane_center_ = lane_center();
    const float hw = std::max(0.3f, cfg.lane_half_width);

    if (cfg.hp_enabled && hp_ <= 0.0f) {
        respawn_timer_ -= dt;
        if (respawn_timer_ <= 0.0f) {
            hp_ = cfg.max_hp;
            respawn_timer_ = 0.0f;
            first_dmg_time_ = -1.0f;
            const float rx = (cfg.pattern == DummyPattern::Static) ? 0.0f : rng_.range(-0.5f, 0.5f) * hw;
            feet_ = lane_center_ + Vec3{rx, 0.0f, 0.0f};
            vel_ = {};
            wish_ = {};
            leg_timer_ = 0.0f;
            jump_z_ = jump_vz_ = 0.0f;
            shove_ = {};
            strayed_ = false;
            reeled_sec_ = 0.0f;
            life_ = next_target_life();
        }
        return;
    }
    if (!cfg.hp_enabled && hp_ <= 0.0f) hp_ = cfg.max_hp;

    if (strayed_) {
        step_strayed(dt);
        face(viewer_pos);
        return;
    }

    // Snap into the lane when the row / lane slot changes
    if (std::fabs(feet_.y - lane_center_.y) > 3.5f || std::fabs(feet_.x - lane_center_.x) > hw + 1.0f) {
        feet_ = lane_center_;
        vel_ = {};
    }

    const bool shoved = length_sq(shove_) > 1e-4f;
    if (cfg.pattern == DummyPattern::Static) {
        wish_ = {};
        vel_ = {};
        if (!shoved) {
            feet_.x += (lane_center_.x - feet_.x) * std::min(1.0f, dt * 8.0f);
            feet_.y += (lane_center_.y - feet_.y) * std::min(1.0f, dt * 8.0f);
        }
        crouch_target_ = 0.0f;
    } else {
        leg_timer_ -= dt;
        if (leg_timer_ <= 0.0f) {
            choose_next_leg(false);
        } else if (cfg.pattern == DummyPattern::StrafeADAD) {
            // Start braking early enough to stop at the lane edge (never runs into the neighbouring lane)
            const float off = feet_.x - lane_center_.x;
            const float v = std::fabs(vel_.x);
            const float stop_dist = v * v / (2.0f * std::max(0.1f, cfg.accel_mps2));
            if ((off > hw - stop_dist && dir_ > 0 && vel_.x > 0.0f) || (off < -hw + stop_dist && dir_ < 0 && vel_.x < 0.0f)) {
                choose_next_leg(true);
            }
        } else {
            const Vec3 off = feet_ - lane_center_;
            if ((std::fabs(off.x) > hw && off.x * wish_.x > 0.0f) || (std::fabs(off.y) > 2.5f && off.y * wish_.y > 0.0f)) {
                choose_next_leg(true);
            }
        }
        if (cfg.pattern == DummyPattern::StrafeADAD && !shoved) {
            // Drift back onto the lane line if a previous random walk left us off it
            feet_.y += (lane_center_.y - feet_.y) * std::min(1.0f, dt * 2.0f);
        }
    }

    // Player-like acceleration toward wish velocity (deceleration uses the same rate => counter-strafe)
    const float speed = std::max(0.0f, cfg.max_speed_mps) * (1.0f - 0.45f * crouch_) * (1.0f - slow_);
    const Vec3 target_v = wish_ * speed;
    const Vec3 dv = target_v - vel_;
    const float dv_len = length(dv);
    const float max_dv = std::max(0.1f, cfg.accel_mps2) * dt;
    if (dv_len <= max_dv) vel_ = target_v;
    else vel_ = vel_ + dv * (max_dv / dv_len);
    vel_.z = 0.0f;
    feet_ = feet_ + vel_ * dt;
    if (shoved) {
        feet_ = feet_ + shove_ * dt;
        const float off_x = feet_.x - lane_center_.x, off_y = feet_.y - lane_center_.y;
        if (std::fabs(off_x) > hw && off_x * shove_.x > 0.0f) shove_.x = 0.0f;
        if (std::fabs(off_y) > 3.0f && off_y * shove_.y > 0.0f) shove_.y = 0.0f;
        const float speed_now = length(shove_), loss = (jump_z_ > 0.0f ? 1.5f : 16.0f) * dt; // it brakes with its feet
        shove_ = speed_now > loss ? shove_ * (1.0f - loss / speed_now) : Vec3{};
    }
    feet_.x = std::clamp(feet_.x, lane_center_.x - hw, lane_center_.x + hw);
    feet_.y = std::clamp(feet_.y, lane_center_.y - 3.0f, lane_center_.y + 3.0f);

    // Crouch blend & jump arc
    const float crouch_rate = 7.0f * dt;
    crouch_ += std::clamp(crouch_target_ - crouch_, -crouch_rate, crouch_rate);
    if (jump_z_ > 0.0f || jump_vz_ > 0.0f) {
        jump_vz_ -= 9.81f * dt;
        jump_z_ += jump_vz_ * dt;
        if (jump_z_ <= 0.0f) {
            jump_z_ = 0.0f;
            jump_vz_ = 0.0f;
        }
    }
    feet_.z = lane_center_.z + jump_z_;

    face(viewer_pos);
}

// Local -Y -> direction to viewer
void StrafeDummy::face(Vec3 viewer_pos) {
    const Vec3 d = viewer_pos - feet_;
    if (d.x * d.x + d.y * d.y > 1e-4f) yaw_ = std::atan2(d.x, -d.y);
}

namespace {
// The part of the range a dummy on a rope can be taken to, and the low counter in it (gym_map.cpp): it goes over that
constexpr float kFloorX = 13.2f, kFloorY0 = 12.4f, kFloorY1 = 75.0f;
constexpr float kCounterX = 8.4f, kCounterY = 16.5f, kCounterHalf = 0.75f, kCounterTop = 0.92f, kCounterRise = 0.7f;

float range_floor(Vec3 p) {
    const float out = std::max(std::fabs(p.x) - kCounterX, std::fabs(p.y - kCounterY) - kCounterHalf);
    const float t = std::clamp(1.0f - out / kCounterRise, 0.0f, 1.0f);
    return kCounterTop * t * t * (3.0f - 2.0f * t);
}
} // namespace

bool StrafeDummy::on_floor() const { return jump_z_ <= (strayed_ ? range_floor(feet_) : 0.0f) + 0.01f; }

void StrafeDummy::reel(Vec3 v) {
    if (!active()) return;
    strayed_ = true;
    reeled_sec_ = 0.1f;
    vel_ = wish_ = {};
    shove_ = {v.x, v.y, 0.0f};
    if (v.z > 0.0f || jump_z_ > 0.0f) jump_vz_ = v.z;
}

// Dragged, sliding to a stop, or walking back. It takes no part in the strafing meanwhile
void StrafeDummy::step_strayed(float dt) {
    const bool held = reeled_sec_ > 0.0f;
    reeled_sec_ = std::max(0.0f, reeled_sec_ - dt);

    const float hw = cfg.pattern == DummyPattern::Static ? 0.0f : 0.8f * std::max(0.3f, cfg.lane_half_width);
    const Vec3  goal{std::clamp(feet_.x, lane_center_.x - hw, lane_center_.x + hw), lane_center_.y, feet_.z};
    const Vec3  way = goal - feet_;
    const float left = length(way);
    const bool  sliding = length_sq(shove_) > 0.01f;
    Vec3 want{};
    if (!held && !sliding && jump_z_ <= range_floor(feet_) + 0.01f) {
        if (left < 0.15f) {
            strayed_ = false;
            leg_timer_ = 0.0f;
        } else {
            const float accel = std::max(0.1f, cfg.accel_mps2);
            const float speed = std::max(2.5f, cfg.max_speed_mps) * (1.0f - slow_);
            want = way * (std::min(speed, std::sqrt(2.0f * accel * left)) / left);
        }
    }
    const Vec3  dv = want - vel_;
    const float dv_len = length(dv), max_dv = std::max(0.1f, cfg.accel_mps2) * dt;
    vel_ = dv_len <= max_dv ? want : vel_ + dv * (max_dv / dv_len);
    feet_ = feet_ + (vel_ + shove_) * dt;
    if (std::fabs(feet_.x) > kFloorX && feet_.x * shove_.x > 0.0f) shove_.x = 0.0f;
    if ((feet_.y < kFloorY0 && shove_.y < 0.0f) || (feet_.y > kFloorY1 && shove_.y > 0.0f)) shove_.y = 0.0f;
    feet_.x = std::clamp(feet_.x, -kFloorX, kFloorX);
    feet_.y = std::clamp(feet_.y, kFloorY0, kFloorY1);

    const float ground = range_floor(feet_);
    jump_z_ += jump_vz_ * dt;
    if (jump_z_ <= ground) {
        jump_z_ = ground;
        jump_vz_ = std::max(0.0f, jump_vz_);
        if (!held) {
            const float speed = length(shove_), loss = 16.0f * dt;
            shove_ = speed > loss ? shove_ * (1.0f - loss / speed) : Vec3{};
        }
    } else if (!held) {
        jump_vz_ -= 9.81f * dt;
    }
    feet_.z = lane_center_.z + jump_z_;
    crouch_ = std::max(0.0f, crouch_ - 7.0f * dt);
}

void StrafeDummy::part_world_box(int idx, Vec3& center, Vec3& half) const {
    const auto& parts = dummy_parts();
    const DummyPart& p = parts[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(parts.size()) - 1))];
    const float zs = 1.0f - 0.32f * std::clamp(crouch_, 0.0f, 1.0f);
    const float c = std::cos(yaw_);
    const float s = std::sin(yaw_);
    const Vec3 local{p.center.x, p.center.y, p.center.z * zs};
    center = {
        feet_.x + local.x * c - local.y * s,
        feet_.y + local.x * s + local.y * c,
        feet_.z + local.z,
    };
    half = {p.half.x, p.half.y, (p.zone == DummyZone::Head) ? p.half.z : p.half.z * zs};
}

Vec3 StrafeDummy::zone_aim_point(DummyZone z) const {
    const int idx = (z == DummyZone::Head) ? 0 : (z == DummyZone::UpperBody ? 2 : 9);
    Vec3 c{}, h{};
    part_world_box(idx, c, h);
    return c;
}

DummyHit StrafeDummy::raycast(Vec3 origin, Vec3 dir_unit, float max_dist, float grow) const {
    DummyHit best{};
    if (!active()) return best;
    float best_t = max_dist;
    const int n = static_cast<int>(dummy_parts().size());
    for (int i = 0; i < n; ++i) {
        Vec3 c{}, h{};
        part_world_box(i, c, h);
        h = h + Vec3{grow, grow, grow};
        float t = 0.0f;
        if (ray_yaw_box_intersect(origin, dir_unit, best_t, c, h, yaw_, t)) {
            best_t = t;
            best.hit = true;
            best.distance = t;
            best.point = origin + dir_unit * t;
            best.zone = dummy_parts()[static_cast<size_t>(i)].zone;
            best.part = i;
        }
    }
    return best;
}

DummyShotResult StrafeDummy::apply_hit(const DummyHit& hit, float base_damage, int weapon) {
    DummyShotResult r{};
    if (!hit.hit || !active()) return r;
    const int wi = std::clamp(weapon, 0, kDummyMaxWeapons - 1);
    r.hit = true;
    r.zone = hit.zone;
    r.damage = (base_damage >= 0.0f ? base_damage : cfg.base_damage) * zone_mult(hit.zone);
    stats.zone_hits[static_cast<int>(hit.zone)]++;
    stats.weapon_hits[wi]++;
    stats.damage += r.damage;
    flash_timer_ = 0.25f;
    flash_zone_ = hit.zone;
    flash_kill_ = false;

    take_damage(r, wi);
    return r;
}

DummyShotResult StrafeDummy::apply_blast(float damage, int weapon) {
    DummyShotResult r{};
    if (damage <= 0.0f || !active()) return r;
    r.hit = true;
    r.damage = damage;
    stats.damage += damage;
    flash_timer_ = 0.25f;
    flash_zone_ = DummyZone::UpperBody;
    flash_kill_ = false;
    take_damage(r, weapon);
    return r;
}

void StrafeDummy::shove(Vec3 dv) {
    if (!active()) return;
    shove_.x += dv.x;
    shove_.y += dv.y;
    if (dv.z > 0.0f || jump_z_ > 0.0f) jump_vz_ += dv.z;
}

void StrafeDummy::set_drift(Vec3 v) {
    if (!active()) return;
    shove_ = {v.x - vel_.x, v.y - vel_.y, 0.0f};
    if (v.z > 0.0f || jump_z_ > 0.0f) jump_vz_ = v.z;
}

void StrafeDummy::take_damage(DummyShotResult& r, int wi) {
    if (cfg.hp_enabled) {
        if (first_dmg_time_ < 0.0f) first_dmg_time_ = sim_time_;
        hp_ -= r.damage;
        if (hp_ <= 0.0f) {
            hp_ = 0.0f;
            r.killed = true;
            r.ttk_s = sim_time_ - first_dmg_time_;
            stats.kills++;
            if (wi >= 0) stats.weapon_kills[std::min(wi, kDummyMaxWeapons - 1)]++;
            stats.last_ttk_s = r.ttk_s;
            if (stats.kills == 1 || r.ttk_s < stats.best_ttk_s) stats.best_ttk_s = r.ttk_s;
            respawn_timer_ = std::max(0.0f, cfg.respawn_s);
            first_dmg_time_ = -1.0f;
            flash_kill_ = true;
        }
    }
}

void StrafeDummy::append_render_boxes(std::vector<RenderBox>& out) const {
    if (!cfg.enabled) return;
    // Dead: keep drawing the killing-blow flash briefly (not hittable), then hide until respawn
    const bool dying = !alive();
    if (dying && flash_timer_ <= 0.0f) return;
    const auto& parts = dummy_parts();
    const float f = std::clamp(flash_timer_ / 0.25f, 0.0f, 1.0f);
    const Vec3 head_flash{1.0f, 0.22f, 0.16f};
    const Vec3 body_flash{1.0f, 0.97f, 0.70f};
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        RenderBox b{};
        part_world_box(i, b.center, b.half);
        b.yaw_rad = yaw_;
        b.color = parts[static_cast<size_t>(i)].color;
        const bool flash_part = f > 0.0f && (parts[static_cast<size_t>(i)].zone == flash_zone_ ||
                                             flash_zone_ == DummyZone::Head || flash_kill_);
        if (flash_part) {
            const Vec3 fc = (flash_zone_ == DummyZone::Head) ? head_flash : body_flash;
            const float k = (parts[static_cast<size_t>(i)].zone == flash_zone_) ? f : f * (flash_kill_ ? 0.7f : 0.35f);
            b.color = b.color * (1.0f - k) + fc * k;
            b.emissive = k * 0.9f;
        }
        out.push_back(b);
    }

    // Floating HP bar above the head (faces the shooter)
    if (cfg.hp_enabled && !dying) {
        const float frac = std::clamp(hp_ / std::max(1.0f, cfg.max_hp), 0.0f, 1.0f);
        Vec3 hc{}, hh{};
        part_world_box(0, hc, hh);
        const float top = hc.z + hh.z + 0.16f;
        const float full_w = 0.32f;
        RenderBox bg{};
        bg.center = {feet_.x, feet_.y, top};
        bg.half = {full_w + 0.015f, 0.01f, 0.035f};
        bg.yaw_rad = yaw_;
        bg.color = {0.08f, 0.09f, 0.11f};
        out.push_back(bg);
        RenderBox fg = bg;
        const float w = full_w * frac;
        const float c = std::cos(yaw_);
        const float s = std::sin(yaw_);
        const float lx = -full_w + w; // left-aligned bar (local -X), nudged toward the viewer (local -Y)
        fg.center = {feet_.x + lx * c - (-0.02f) * s, feet_.y + lx * s + (-0.02f) * c, top};
        fg.half = {std::max(0.005f, w), 0.012f, 0.025f};
        fg.color = Vec3{0.95f, 0.22f, 0.18f} * (1.0f - frac) + Vec3{0.25f, 0.92f, 0.38f} * frac;
        fg.emissive = 0.55f;
        out.push_back(fg);
    }
}

// ---------------------------------------------------------------------------
// DummySquad
// ---------------------------------------------------------------------------
DummyLaneSlot dummy_lane_slot(int row, int i) {
    // The rows hold no static targets any more (clay discs fly high above them), so each row is split
    // into three full-width lanes: centre [-3.8, 3.8], left [-12.3, -4.7], right [4.7, 12.3].
    // >= 0.3 m clearance between neighbouring dummies at their lane edges (dummy half-width incl. arms
    // ~0.3 m) and to the side walls (inner face +-13.65). The first slot is staggered per row so a
    // one-dummy-per-row squad spreads across the view instead of stacking behind the 10 m dummy.
    constexpr DummyLaneSlot kC{ 0.0f, 3.8f};
    constexpr DummyLaneSlot kL{-8.5f, 3.8f};
    constexpr DummyLaneSlot kR{ 8.5f, 3.8f};
    static const DummyLaneSlot kSlots[kDummyRows][kDummyMaxPerRow] = {
        {kC, kL, kR},  // 10 m
        {kR, kL, kC},  // 25 m
        {kL, kR, kC},  // 50 m
    };
    const int r = std::clamp(row, 0, kDummyRows - 1);
    const int k = std::clamp(i, 0, kDummyMaxPerRow - 1);
    return kSlots[r][k];
}

void DummySquad::rebuild() {
    dummies.clear();
    const int per = std::clamp(per_row, 1, kDummyMaxPerRow);
    int n = 0;
    for (int row = 0; row < kDummyRows; ++row) {
        if ((row_mask & (1 << row)) == 0) continue;
        for (int i = 0; i < per; ++i) {
            StrafeDummy d{};
            d.cfg = cfg;
            d.cfg.distance_m = kDummyDistancePresets[row];
            const DummyLaneSlot slot = dummy_lane_slot(row, i);
            d.cfg.lane_x = slot.x;
            d.cfg.lane_half_width = slot.half_width;
            d.cfg.seed = cfg.seed + 101u * static_cast<uint32_t>(n);
            d.reset();
            dummies.push_back(d);
            ++n;
        }
    }
}

void DummySquad::sync_config() {
    for (auto& d : dummies) {
        StrafeDummyConfig c = cfg;
        c.distance_m = d.cfg.distance_m;
        c.lane_x = d.cfg.lane_x;
        c.lane_half_width = d.cfg.lane_half_width;
        c.seed = d.cfg.seed;
        d.cfg = c;
    }
}

void DummySquad::reset_stats() {
    for (auto& d : dummies) d.stats.reset();
}

void DummySquad::step(float dt, Vec3 viewer) {
    for (auto& d : dummies) d.step(dt, viewer);
}

DummyHit DummySquad::raycast(Vec3 origin, Vec3 dir_unit, float max_dist, int* out_index, float grow) const {
    DummyHit best{};
    float best_d = max_dist;
    int best_i = -1;
    for (int i = 0; i < static_cast<int>(dummies.size()); ++i) {
        const DummyHit h = dummies[static_cast<size_t>(i)].raycast(origin, dir_unit, best_d, grow);
        if (h.hit) {
            best = h;
            best_d = h.distance;
            best_i = i;
        }
    }
    if (out_index) *out_index = best_i;
    return best;
}

DummyStats DummySquad::aggregate_stats() const {
    DummyStats a{};
    bool have_best = false;
    for (const auto& d : dummies) {
        const DummyStats& s = d.stats;
        for (int z = 0; z < static_cast<int>(DummyZone::Count); ++z) a.zone_hits[z] += s.zone_hits[z];
        for (int w = 0; w < kDummyMaxWeapons; ++w) {
            a.weapon_hits[w] += s.weapon_hits[w];
            a.weapon_kills[w] += s.weapon_kills[w];
        }
        a.kills += s.kills;
        a.damage += s.damage;
        if (s.kills > 0 && (!have_best || s.best_ttk_s < a.best_ttk_s)) {
            a.best_ttk_s = s.best_ttk_s;
            have_best = true;
        }
    }
    return a;
}

void DummySquad::append_render_boxes(std::vector<RenderBox>& out) const {
    for (const auto& d : dummies) d.append_render_boxes(out);
}

float DummySquad::farthest_row_y() const {
    float y = -1.0f;
    for (int row = 0; row < kDummyRows; ++row) {
        if (row_mask & (1 << row)) y = StrafeDummy::lane_center_for_distance(kDummyDistancePresets[row]).y;
    }
    return y;
}

int DummySquad::active_count() const {
    int n = 0;
    for (const auto& d : dummies) n += d.active() ? 1 : 0;
    return n;
}

} // namespace sb
