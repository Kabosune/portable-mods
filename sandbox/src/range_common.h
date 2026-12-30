#pragma once
#include "player_motion.h"

// Shared helpers for the Aiming Range strafe dummy and drill mode:
// a tiny seeded RNG (repeatable runs), yaw-oriented box ray tests, and
// renderer-agnostic box draw items.

#include "math_types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sb {

// A new number for every life of a target, never used twice: a hook that holds one can tell it from the next in its place
inline int next_target_life() {
    static int last = 0;
    return ++last;
}

// splitmix64-seeded xorshift64* — deterministic across platforms/compilers.
struct RangeRng {
    uint64_t state = 0x9E3779B97F4A7C15ull;

    RangeRng() = default;
    explicit RangeRng(uint64_t seed) { reseed(seed); }

    void reseed(uint64_t seed) {
        uint64_t z = seed + 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        z = z ^ (z >> 31);
        state = (z != 0) ? z : 0x2545F4914F6CDD1Dull;
    }

    uint32_t next_u32() {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        return static_cast<uint32_t>((state * 0x2545F4914F6CDD1Dull) >> 32);
    }

    // Uniform in [0, 1)
    float uniform() { return static_cast<float>(next_u32() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
    // Uniform integer in [lo, hi]
    int range_int(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next_u32() % static_cast<uint32_t>(hi - lo + 1));
    }
};

// A box rotated by yaw_rad around +Z (same convention as MeshData::add_box / mat4_rot_z).
struct RenderBox {
    Vec3  center{};
    Vec3  half{0.5f, 0.5f, 0.5f};
    float yaw_rad  = 0.0f;
    Vec3  color{1.0f, 1.0f, 1.0f};
    float emissive = 0.0f;
};

// Pose of the loaded player model (Pogo actor contract: root at the sole midpoint, Z up, local +Y forward).
// Scale squashes about the feet; pitch tilts forward about hip height (positive = nose down).
struct ActorPose {
    PlayerMotion motion;
    bool  visible  = false;
    Vec3  feet{};
    float yaw_rad  = 0.0f;
    float pitch_rad = 0.0f;
    Vec3  scale{1.0f, 1.0f, 1.0f};
    float emissive = 0.0f;
};

// Ray vs yaw-oriented box. Returns entry distance in [0, max_t] (0 when origin is inside).
inline bool ray_yaw_box_intersect(Vec3 origin, Vec3 dir, float max_t, Vec3 center, Vec3 half, float yaw_rad,
                                  float& t_out) {
    const float c = std::cos(yaw_rad);
    const float s = std::sin(yaw_rad);
    const Vec3 rel = origin - center;
    // World -> local is rotation by -yaw
    const float o[3] = {rel.x * c + rel.y * s, -rel.x * s + rel.y * c, rel.z};
    const float d[3] = {dir.x * c + dir.y * s, -dir.x * s + dir.y * c, dir.z};
    const float h[3] = {half.x, half.y, half.z};

    float t0 = 0.0f;
    float t1 = max_t;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(d[a]) < 1e-8f) {
            if (o[a] < -h[a] || o[a] > h[a]) return false;
            continue;
        }
        const float inv = 1.0f / d[a];
        float ta = (-h[a] - o[a]) * inv;
        float tb = ( h[a] - o[a]) * inv;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    t_out = t0;
    return true;
}

// Yaw (qm convention: 0 = +Y, +CCW) and pitch of a world direction.
inline float dir_yaw_rad(Vec3 d) { return std::atan2(-d.x, d.y); }
inline float dir_pitch_rad(Vec3 d) { return std::asin(std::clamp(d.z / std::max(1e-6f, length(d)), -1.0f, 1.0f)); }

inline float wrap_deg(float a) {
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

} // namespace sb
