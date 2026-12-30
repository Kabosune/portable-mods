#include "armour_target.h"

namespace sb {

namespace {

// Outside the range, between its right wall and the parkour area: they walk across the lines of fire that leave the range by
// the gap in the right wall. No dummy, moving target or clay disc comes near those lines, the largest blast (8.9 m) reaches
// no wall, dummy or firing line, and the two never meet.
struct Spot { float x, y, face; }; // middle of its walk; its front looks at the firing position
constexpr Spot kSpots[ArmourTargets::kCount] = {
    {27.6f, 19.0f, -79.7f * kDegToRad},
    {27.6f, 29.5f, -60.7f * kDegToRad},
};
constexpr float kHalfWalk = 2.0f, kSpeed = 1.6f;

struct Part { Vec3 center, half; Vec3 color; int leg; }; // local: faces -Y like the dummies
constexpr Vec3 kPlate{0.42f, 0.45f, 0.47f}, kDark{0.17f, 0.19f, 0.22f}, kTrim{0.86f, 0.55f, 0.16f};
constexpr Part kParts[] = {
    {{-0.72f, 0.00f, 0.22f}, {0.38f, 0.62f, 0.22f}, kDark, 1},   // feet
    {{ 0.72f, 0.00f, 0.22f}, {0.38f, 0.62f, 0.22f}, kDark, 2},
    {{-0.72f, 0.10f, 1.05f}, {0.27f, 0.30f, 0.62f}, kPlate, 1},  // shins
    {{ 0.72f, 0.10f, 1.05f}, {0.27f, 0.30f, 0.62f}, kPlate, 2},
    {{-0.66f, 0.00f, 2.10f}, {0.32f, 0.36f, 0.50f}, kPlate, 1},  // thighs
    {{ 0.66f, 0.00f, 2.10f}, {0.32f, 0.36f, 0.50f}, kPlate, 2},
    {{ 0.00f, 0.00f, 2.75f}, {0.80f, 0.50f, 0.28f}, kDark, 0},   // hips
    {{ 0.00f, 0.02f, 3.95f}, {1.05f, 0.85f, 0.95f}, kPlate, 0},  // body
    {{ 0.00f, -0.88f, 4.05f}, {0.55f, 0.06f, 0.42f}, kTrim, 0},  // hatch
    {{-1.42f, 0.00f, 4.35f}, {0.36f, 0.48f, 0.46f}, kPlate, 0},  // shoulders
    {{ 1.42f, 0.00f, 4.35f}, {0.36f, 0.48f, 0.46f}, kPlate, 0},
    {{-1.45f, -0.15f, 3.05f}, {0.24f, 0.30f, 0.85f}, kDark, 0},  // arms
    {{ 1.45f, -0.15f, 3.05f}, {0.24f, 0.30f, 0.85f}, kDark, 0},
    {{ 0.00f, -0.20f, 5.30f}, {0.42f, 0.42f, 0.36f}, kPlate, 0}, // head
    {{ 0.00f, -0.65f, 5.30f}, {0.28f, 0.05f, 0.09f}, {0.30f, 0.85f, 1.00f}, 0},
    {{ 0.00f, 0.95f, 4.25f}, {0.62f, 0.16f, 0.62f}, kDark, 0},   // back
};
constexpr int kPartCount = static_cast<int>(sizeof(kParts) / sizeof(kParts[0]));

} // namespace

void ArmourTarget::reset() {
    *this = ArmourTarget{spot_};
}

void ArmourTarget::step(float dt) {
    if (dt <= 0.0f) return;
    flash_ = std::max(0.0f, flash_ - dt);
    if (hp_ <= 0.0f) {
        back_ -= dt;
        if (back_ <= 0.0f) reset();
        return;
    }
    if (pause_ > 0.0f) {
        pause_ -= dt;
        vel_ = {};
    } else {
        const float speed = kSpeed * (1.0f - slow_);
        vel_ = Vec3{std::cos(kSpots[spot_].face), std::sin(kSpots[spot_].face), 0.0f} * (dir_ * speed);
        along_ += dir_ * speed * dt;
        walk_ += speed * dt;
        if (dir_ * along_ > kHalfWalk) {
            along_ = dir_ * kHalfWalk;
            dir_ = -dir_;
            pause_ = 1.2f;
            vel_ = {};
        }
        feet_ = place(along_);
    }
    // It turns a little into its walk, but keeps showing its front to the firing line
    const float want = pause_ > 0.0f ? 0.0f : 0.45f * dir_;
    turn_ += std::clamp(want - turn_, -0.9f * dt, 0.9f * dt);
}

Vec3 ArmourTarget::place(float along) const {
    const Spot& s = kSpots[spot_];
    return {s.x + along * std::cos(s.face), s.y + along * std::sin(s.face), 0.0f};
}

float ArmourTarget::yaw() const { return kSpots[spot_].face + turn_; }

void ArmourTarget::part(int i, Vec3& center, Vec3& half, float& yaw) const {
    const Part& p = kParts[i];
    Vec3 local = p.center;
    if (p.leg) local.y += (p.leg == 1 ? 1.0f : -1.0f) * 0.42f * std::sin(walk_ * 2.2f) * std::clamp(2.6f - local.z, 0.0f, 1.0f);
    yaw = this->yaw();
    const float c = std::cos(yaw), s = std::sin(yaw);
    center = {feet_.x + local.x * c - local.y * s, feet_.y + local.x * s + local.y * c, feet_.z + local.z};
    half = p.half;
}

float ArmourTarget::raycast(Vec3 from, Vec3 dir_unit, float max_dist, float grow) const {
    if (!active()) return -1.0f;
    float best = max_dist, yaw = 0.0f;
    bool hit = false;
    for (int i = 0; i < kPartCount; ++i) {
        Vec3 c{}, h{};
        part(i, c, h, yaw);
        float t = 0.0f;
        if (ray_yaw_box_intersect(from, dir_unit, best, c, h + Vec3{grow, grow, grow}, yaw, t)) best = t, hit = true;
    }
    return hit ? best : -1.0f;
}

float ArmourTargets::raycast(Vec3 from, Vec3 dir_unit, float max_dist, int* index, float grow) const {
    float best = -1.0f;
    for (int i = 0; i < kCount; ++i) {
        const ArmourTarget* t = standing(i);
        const float at = t ? t->raycast(from, dir_unit, best < 0.0f ? max_dist : best, grow) : -1.0f;
        if (at < 0.0f) continue;
        best = at;
        if (index) *index = i;
    }
    return best;
}

bool ArmourTarget::damage(float amount) {
    if (!active() || amount <= 0.0f) return false;
    hp_ = std::max(0.0f, hp_ - amount);
    flash_ = 0.2f;
    if (hp_ > 0.0f) return false;
    back_ = kRespawnSec;
    flash_ = 0.45f;
    return true;
}

void ArmourTarget::append_render_boxes(std::vector<RenderBox>& out) const {
    if (hp_ <= 0.0f && flash_ <= 0.0f) return;
    const float f = std::clamp(flash_ / 0.2f, 0.0f, 1.0f) * 0.55f;
    for (int i = 0; i < kPartCount; ++i) {
        RenderBox b{};
        part(i, b.center, b.half, b.yaw_rad);
        b.color = kParts[i].color * (1.0f - f) + Vec3{1.0f, 0.86f, 0.55f} * f;
        b.emissive = i == 14 ? 0.8f : 0.6f * f;
        out.push_back(b);
    }
    if (hp_ <= 0.0f) return;
    const float face = kSpots[spot_].face;
    const float left = hp_ / kMaxHp, w = 1.2f;
    RenderBox bar{};
    bar.center = feet_ + Vec3{0.0f, 0.0f, kHeight + 0.35f};
    bar.half = {w + 0.04f, 0.02f, 0.10f};
    bar.yaw_rad = face;
    bar.color = {0.08f, 0.09f, 0.11f};
    out.push_back(bar);
    bar.center = bar.center + Vec3{std::cos(face), std::sin(face), 0.0f} * (-w * (1.0f - left)) + Vec3{std::sin(face), -std::cos(face), 0.0f} * 0.04f;
    bar.half = {std::max(0.01f, w * left), 0.02f, 0.07f};
    bar.color = {0.30f, 0.80f, 0.95f};
    bar.emissive = 0.55f;
    out.push_back(bar);
}

} // namespace sb
