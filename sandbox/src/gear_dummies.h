#pragma once

// Training dummies for Maneuver Gear: the machines of mods/maneuver-gear/training in the practice town, how they look and
// go down, and the slash with its trail and sparks. Off, nothing here runs and the flight is exactly as without it.

#include "gear_anim.h"
#include "gym_map.h"
#include "practice_dummies.h"
#include "rope_fx.h"

#include <string>
#include <vector>

namespace sb {

struct RenderBox;
struct OrientedBeam;
struct RenderProp;

inline constexpr Vec3 kDummyRose{1.0f, 0.25f, 0.55f}; // Weak spots and what points to them: no hook has this colour

class GearDummies {
public:
    bool  on = false;
    bool  hit_pause = true;              // A blink of slow motion on a good hit
    float best[2][MG_PRESET_COUNT] = {}; // s, by hand and with automatic hooks, for each preset. 0 = none yet
    Vec3  origin{};                      // Of the town
    pd_run_t   run{};
    gs_state_t slash{};
    int      hits = 0, bounces = 0;      // In this round
    gs_hit_t last{};                     // The newest one

    void  start(); // And again: all stand up, the clock is back at 0
    void  stop();
    void  cut();   // The player was put somewhere else
    float flight_time(float dt); // The time the flight may take of dt: less for a moment after a good hit
    bool  raycast(Vec3 from, Vec3 dir, float max_dist, float& distance, Vec3& normal) const;
    Vec3  lead(Vec3 body, mg_state_t& s, float dt) const; // Round the drums. Returns what to add to the wanted speed
    // One part of the frame's movement. counts: this round may set a best time. Returns what to tell the player, or nothing
    std::string step(bool pressed, Vec3 body, const mg_state_t& s, bool left_start, const mg_params_t& p, mg_preset_id_t preset, bool automatic, bool counts, float dt);
    // Once a frame: the machines, sparks and the trail. shown: the body, when it swings the blade itself
    void  animate(Vec3 body, float yaw, const ga_state_t* shown, RopeSound& sound, float dt);
    void  draw(Vec3 body, std::vector<RenderProp>& props, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const;
    Vec3  shake() const { return shake_; }            // For the camera
    int   nearest(Vec3 body) const;                   // Of those that stand, or -1
    Vec3  weak_spot(int i) const;
    float best_time() const;                          // For the hooks and preset of this round
    bool  began() const { return began_; }            // A slash, since the last animate()
    size_t sparks() const { return spark_.size(); }

private:
    struct Machine {
        float drop = 0.0f, fall = 0.0f, turn = 0.0f, spin = 0.0f, tilt = 0.0f, tilt_speed = 0.0f, flash = 0.0f;
        Vec3  way{1.0f, 0.0f, 0.0f}; // It leans
        bool  down = false, landed = false;
    };
    struct Spark { Vec3 pos, vel, color; float age, life, size, glow; };
    struct Trail { Vec3 hand, tip; float age; };
    struct Ring  { Vec3 at, out; float age, size; };
    Machine machine_[PD_COUNT];
    std::vector<Spark>    spark_;
    std::vector<Trail>    trail_;
    std::vector<Ring>     ring_;
    std::vector<gs_hit_t> news_;
    RangeRng rng_{417};
    Vec3  shake_{}, vel_{};
    float pause_ = 0.0f, clock_ = 0.0f, swing_ = 9.0f;
    int   preset_ = -1;    // The one this round is flown with. -1: not begun, -2: changed on the way, no best time
    mg_params_t params_{};
    bool  auto_ = false, began_ = false, back_ = false;

    float rnd(float lo, float hi) { return lo + (hi - lo) * rng_.uniform(); }
    void  burst(Vec3 at, Vec3 way, int count, float speed, Vec3 color, float glow);
};

// The parts of one machine. Built once, for a drum of radius 1
enum { kDummyBase, kDummyMast, kDummyDrum, kDummyPlate, kDummyLamp, kDummyMeshes };
void build_dummy_mesh(int which, MeshData& out);

} // namespace sb
