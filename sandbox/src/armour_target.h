#pragma once

// The two armoured targets beside the Aiming Range: big walking machines that only take the anti-Titan damage of a weapon.
// An original box-built shape, not a Titan of the game. It is no dummy: no zones, no drills, no statistics.
// Pure simulation (no GL / SDL).

#include "math_types.h"
#include "range_common.h"

#include <array>
#include <vector>

namespace sb {

class ArmourTarget {
public:
    static constexpr float kMaxHp  = 10000.0f; // our choice: about four Archer hits
    static constexpr float kHeight = 5.9f;
    static constexpr float kHalfWidth = 1.5f;
    static constexpr float kRespawnSec = 4.0f;

    explicit ArmourTarget(int spot = 0) : spot_(spot), feet_(place(1.0f)) {}
    void  reset();
    void  step(float dt);
    bool  active() const { return hp_ > 0.0f; }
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
    Vec3 place(float along) const;
    void part(int i, Vec3& center, Vec3& half, float& yaw) const;

    int   spot_;
    Vec3  feet_;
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

// Both of them, under one switch
struct ArmourTargets {
    static constexpr int kCount = 2;
    std::array<ArmourTarget, kCount> each{ArmourTarget{0}, ArmourTarget{1}};
    bool on = true;

    void reset() { for (ArmourTarget& t : each) t.reset(); }
    void step(float dt) { if (on) for (ArmourTarget& t : each) t.step(dt); }
    // The one with this number, or null: switched off, destroyed, or no such number
    const ArmourTarget* standing(int i) const { return on && i >= 0 && i < kCount && each[static_cast<size_t>(i)].active() ? &each[static_cast<size_t>(i)] : nullptr; }
    ArmourTarget*       standing(int i) { return const_cast<ArmourTarget*>(static_cast<const ArmourTargets*>(this)->standing(i)); }
    // The nearest along the ray: its distance, and its number in index. -1 = none
    float raycast(Vec3 from, Vec3 dir_unit, float max_dist, int* index = nullptr, float grow = 0.0f) const;
    void  append_render_boxes(std::vector<RenderBox>& out) const { if (on) for (const ArmourTarget& t : each) t.append_render_boxes(out); }
};

} // namespace sb
