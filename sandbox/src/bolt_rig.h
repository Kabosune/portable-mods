#pragma once

// Bolts in the air: shots of mods/pilot-guns that take time to arrive, flown by mods/projectiles.
// SandboxApp::fire_bolts launches them, step_bolts moves them and lands them on whatever stands in the world.

#include "math_types.h"
#include "projectile.h"
#include "range_dummy.h"

#include <cstdint>
#include <vector>

namespace sb {

// What a ray from a gun meets first
struct ShotTarget {
    enum Kind : int { None = 0, World, Classic, Disc, Dummy, Drill, Duel, Trainer };
    Kind     kind     = None;
    int      index    = -1; // of the target within its kind
    float    distance = 0.0f;
    Vec3     point{};
    DummyHit part{};        // Dummy and Duel: the zone
    bool     is_target() const { return kind >= Classic; }
};

struct FlyingBolt {
    prj_desc  desc{};
    prj_state st{};
    int       weapon = 0;
    uint32_t  pull   = 0;
    Vec3      muzzle{};     // from the eye, where it starts, to the drawn muzzle. The drawing slides from one path to the other
    Vec3      drawn{};      // last drawn point, for the trail
    Vec3      drawn_pos() const {
        const float left = 1.0f - st.travelled / 12.0f;
        return Vec3{st.pos[0], st.pos[1], st.pos[2]} + muzzle * (left > 0.0f ? left : 0.0f);
    }
};

struct BoltRig {
    std::vector<FlyingBolt> flying;
    std::vector<BoltPull>   pulls;
    uint32_t                next_id = 1;
    uint32_t                heard   = 0; // pull whose hit was already heard this frame

    void      clear() { flying.clear(); pulls.clear(); }
    BoltPull* pull(uint32_t id) {
        for (BoltPull& p : pulls) if (p.id == id) return &p;
        return nullptr;
    }
};

} // namespace sb
