#pragma once

// Effects for Maneuver Gear: cables, hook impacts, gas, dust, wind lines, camera nudges and sound (the synth of
// Rope Swing). Everything reads mg_state_t; nothing here moves the player.

#include "gear_anim.h"
#include "rope_fx.h"

namespace sb {

inline constexpr Vec3 kGearHookColor[2] = {{0.25f, 0.85f, 1.0f}, {1.0f, 0.62f, 0.20f}}; // Left, right: the same as in the HUD

class GearFx {
public:
    float     camera_strength = 0.5f; // 0..1
    float     wind_lines      = 0.5f; // 0..1
    bool      show_smoke      = true; // Gas trail and dust
    RopeSound sound;

    void reset();
    // Once per rendered frame. `s` carries the events of the whole frame.
    void step(const mg_state_t& s, Vec3 back, float top_speed, float dt);
    void draw(const mg_state_t& s, const Vec3 hip[2], std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const;
    Vec3   camera_offset() const { return kick_ * camera_strength; }
    size_t particle_count() const { return puffs_.size() + streaks_.size(); }

private:
    struct Puff { Vec3 pos, vel, color; float age, life, size, grow, glow; };
    struct Streak { Vec3 pos, dir; float age, length; };
    struct Cable { float age = 9.0f, back = 9.0f; Vec3 last{}; }; // Since it caught, since it let go, where the hook was
    std::vector<Puff>   puffs_;
    std::vector<Streak> streaks_;
    Cable    cable_[2];
    RangeRng rng_{91};
    Vec3     kick_{}, kick_vel_{}, back_was_{};
    float    gas_debt_ = 0.0f, dust_debt_ = 0.0f, wind_debt_ = 0.0f;
    bool     fresh_ = true;

    float rnd(float lo, float hi) { return lo + (hi - lo) * rng_.uniform(); }
    void  dust(Vec3 at, Vec3 normal, Vec3 drift, int count, float speed);
};

} // namespace sb
