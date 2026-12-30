#pragma once

// An optional armoured target for the Aiming Range: a big walking machine that only takes the anti-Titan damage of a weapon.
// An original box-built shape, not a Titan of the game. It is no dummy: no zones, no drills, no statistics.
// Pure simulation (no GL / SDL).

#include "math_types.h"
#include "range_common.h"

#include <vector>

namespace sb {

class ArmourTarget {
public:
    static constexpr float kMaxHp  = 10000.0f; // our choice: about four Archer hits
    static constexpr float kHeight = 5.9f;
    static constexpr float kHalfWidth = 1.5f;
    static constexpr float kRespawnSec = 4.0f;

    bool on = false;

    void  reset();
    void  step(float dt);
    bool  active() const { return on && hp_ > 0.0f; }
    float hp() const { return hp_; }
    Vec3  feet() const { return feet_; }
    Vec3  velocity() const { return vel_; }
    float yaw() const;
    Vec3  middle() const { return feet_ + Vec3{0.0f, 0.0f, 0.55f * kHeight}; }
    Vec3  eyes() const { return feet_ + Vec3{0.0f, 0.0f, 0.86f * kHeight}; }
    void  set_slow(float share) { slow_ = share; }
    int   life() const { return life_; } // another number after every reset and respawn

    // Distance along the ray, or -1. grow: every box is this much larger on each side
    float raycast(Vec3 from, Vec3 dir_unit, float max_dist, float grow = 0.0f) const;
    bool  damage(float amount); // true: that destroyed it
    void  append_render_boxes(std::vector<RenderBox>& out) const;

private:
    static Vec3 place(float along);
    void part(int i, Vec3& center, Vec3& half, float& yaw) const;

    Vec3  feet_ = place(1.0f);
    float along_ = 1.0f;   // on its path, from the middle
    Vec3  vel_{};
    float turn_  = 0.0f; // into its walk
    float dir_   = -1.0f;
    float pause_ = 0.0f;
    float walk_  = 0.0f; // leg swing
    float hp_    = kMaxHp;
    float back_  = 0.0f; // until it stands again
    float flash_ = 0.0f;
    float slow_  = 0.0f;
    int   life_  = next_target_life();
};

} // namespace sb
