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
    float     cable_life      = 1.0f; // How much the cables hum: 1 full, less for calm, 0 = always plain straight lines
    bool      cable_marks     = true; // Marks on the cables, fixed to them, so that reeling shows
    RopeSound sound;

    void reset();
    // Once per rendered frame. `s` carries the events of the whole frame.
    void step(const mg_state_t& s, const Vec3 hip[2], Vec3 back, float top_speed, float dt);
    void draw(const mg_state_t& s, const Vec3 hip[2], std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const;
    Vec3   camera_offset() const { return kick_ * camera_strength; }
    float  cable_sag(int k) const { return cable_[k].sag; }       // m the middle of cable k hangs down
    float  cable_strain(int k) const { return cable_[k].strain; } // 0..1, follows the tension
    float  cable_quiver(int k) const;                             // m it swings to each side
    float  cable_out(int k) const { return cable_[k].length + cable_[k].late; } // m of cable between hook and hip, as drawn
    float  cable_feed(int k) const { return cable_[k].feed; }     // m/s it runs into the gear; below 0: out of it
    size_t particle_count() const { return puffs_.size() + streaks_.size(); }

private:
    struct Puff { Vec3 pos, vel, color; float age, life, size, grow, glow; };
    struct Streak { Vec3 pos, dir; float age, length; };
    struct Cable {
        float age = 9.0f, back = 9.0f; // s since it caught, since it let go
        Vec3  last{};                  // Where the hook was
        float sag = 0.0f, slack = 0.0f, loose = 0.0f; // m; the sag it had when it began to tighten; s without load
        float strain = 0.0f, hum = 0.0f, phase = 0.0f; // 0..1; 0..1, rings out after the load came on; rad
        bool  out = false;             // There was a cable in the last frame
        float length = 0.0f, late = 0.0f, far = 0.0f; // m out; slack the reel took at once and that is still running in; from body to hook
        float feed = 0.0f, stride = 0.0f; // m/s into the gear; m it moves from one picture to the next
    };
    std::vector<Puff>   puffs_;
    std::vector<Streak> streaks_;
    Cable    cable_[2];
    RangeRng rng_{91};
    Vec3     kick_{}, kick_vel_{}, back_was_{};
    float    gas_debt_ = 0.0f, dust_debt_ = 0.0f, wind_debt_ = 0.0f;
    bool     fresh_ = true;

    float rnd(float lo, float hi) { return lo + (hi - lo) * rng_.uniform(); }
    void  measure(Cable& c, const mg_state_t& s, const mg_hook_t& h, float dt);
    void  add_marks(const Vec3* way, int points, const Cable& c, float length, float radius, Vec3 color, float glow, Vec3 mark, std::vector<OrientedBeam>& beams) const;
    void  strain(Cable& c, const mg_hook_t& h, Vec3 hip, float dt);
    void  dust(Vec3 at, Vec3 normal, Vec3 drift, int count, float speed);
};

} // namespace sb
