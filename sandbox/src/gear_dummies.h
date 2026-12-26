#pragma once

// Training dummies for Maneuver Gear: the standing machines, the rolling carts, the carts to chase by car and the tall walkers
// of mods/maneuver-gear/training in the practice town, how they look and go down, and the slash with its trail and sparks. Off, nothing here runs and the flight is exactly as without it.

#include "gear_anim.h"
#include "gym_map.h"
#include "practice_carts.h"
#include "practice_chase.h"
#include "practice_dummies.h"
#include "practice_walkers.h"
#include "rope_fx.h"

#include <span>
#include <string>
#include <vector>

namespace sb {

struct RenderBox;
struct OrientedBeam;
struct RenderProp;

inline constexpr Vec3 kDummyRose{1.0f, 0.25f, 0.55f}; // Weak spots and what points to them: no hook has this colour

class GearDummies : public ch_state_t { // The carts of either round with carts, and how long nobody notices the player
public:
    GearDummies() : ch_state_t{} {}
    using Sight = tc_sight_fn_t;         // In the local frame of the town
    bool  on = false;
    bool  carts = false;                 // This round is the rolling carts, not the standing machines
    bool  chase = false;                 // With `carts`: those of practice_chase.h, that flee, among cars
    bool  walkers = false;               // Or the tall walkers
    bool  hit_pause = true;              // A blink of slow motion on a good hit
    float best[2][MG_PRESET_COUNT] = {}; // s, by hand and with automatic hooks, for each preset. 0 = none yet
    float best_carts[2][MG_PRESET_COUNT] = {}; // The same for the carts
    float best_aimed[2][2][MG_PRESET_COUNT] = {}; // Both once more, standing and carts, for rounds with machine aim
    float best_walkers[2][2][MG_PRESET_COUNT] = {}; // The walkers': without and with machine aim, then as above
    float best_chase[2][2][MG_PRESET_COUNT] = {};   // The same for the chase
    bool  machine_aim = false;           // Hooks like the machines (gm_params_t.seek_on). Set before each step
    Vec3  origin{};                      // Of the town
    gw_walker_t walker[TW_COUNT]{};
    pd_run_t   run{};
    gs_state_t slash{};
    int      hits = 0, bounces = 0;      // In this round
    gs_hit_t last{};                     // The newest one

    void  start(); // And again: all stand up, the clock is back at 0. Set `carts`, `chase` or `walkers` first
    void  stop();
    void  cut();   // The player was put somewhere else
    float flight_time(float dt); // The time the flight may take of dt: less for a moment after a good hit
    bool  raycast(Vec3 from, Vec3 dir, float max_dist, float& distance, Vec3& normal) const;
    float open_view(Vec3 from, Vec3 dir, float len) const; // How far the camera can go back before it is in the body of a walker
    Vec3  lead(Vec3 body, mg_state_t& s, float dt) const; // Round the machines. Returns what to add to the wanted speed
    // One part of the frame's movement. counts: this round may set a best time. Returns what to tell the player, or nothing
    std::string step(bool pressed, Vec3 body, const mg_state_t& s, bool left_start, const mg_params_t& p, mg_preset_id_t preset, bool automatic, bool counts, float dt, Sight sees = nullptr, void* sees_ctx = nullptr, bool towed = false);
    // Once a frame: the machines, sparks and the trail. shown: the body, when it swings the blade itself
    void  animate(Vec3 body, float yaw, const ga_state_t* shown, RopeSound& sound, float dt);
    void  draw(Vec3 body, std::vector<RenderProp>& props, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const;
    Vec3  shake() const { return shake_; }            // For the camera
    int   nearest(Vec3 body) const;                   // Of those that stand, or -1
    Vec3  weak_spot(int i) const;
    int   count() const { return walkers ? int{TW_COUNT} : carts ? int{TC_COUNT} : int{PD_COUNT}; }
    float health(int i) const { return run.target[i].health / (walkers ? tw_specs[i].tough : carts ? cart_spec(i).tough : 1.0f); } // 1 = fresh
    pd_spot_t spot(int i) const { return walkers ? tw_spot(i, &walker[i]) : carts ? tc_spot_of(&cart_spec(i), &cart[i]) : pd_spots[i]; }
    const gc_spec_t& cart_spec(int i) const { return chase ? ch_specs[i].cart : tc_specs[i]; }
    gm_traffic_t holds();                             // What hooks go along with, in the world: the carts and walkers that stand, and with machine aim the standing machines too
    bool  aimed() const { return aimed_; }            // The best time is one with machine aim
    std::span<const gm_vehicle_t> held() const { return {hold_, static_cast<size_t>(holds_)}; } // The last holds()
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
    int  holds_ = 0;
    int  cart_news_[TC_COUNT] = {};      // gc_event_t bits since the last animate()
    int  walker_news_[TW_COUNT] = {};    // gw_event_t bits, the same
    float boom_[TW_COUNT] = {};          // rad the lantern of a walker has swung to a side
    gm_vehicle_t hold_[TW_HOLDS]{};
    std::vector<Spark>    spark_;
    std::vector<Trail>    trail_;
    std::vector<Ring>     ring_;
    struct News { gs_hit_t hit; bool knee; };
    std::vector<News> news_;
    static_assert(int{CH_COUNT} == int{TC_COUNT});
    RangeRng rng_{417};
    Vec3  shake_{}, vel_{};
    float pause_ = 0.0f, clock_ = 0.0f, swing_ = 9.0f;
    int   preset_ = -1;    // The one this round is flown with. -1: not begun, -2: changed on the way, no best time
    mg_params_t params_{};
    bool  aimed_ = false; // Machine aim could help at some time in this round
    const float (&records() const)[2][MG_PRESET_COUNT] { return chase ? best_chase[aimed_] : walkers ? best_walkers[aimed_] : aimed_ ? best_aimed[carts] : carts ? best_carts : best; }
    bool  auto_ = false, began_ = false, back_ = false;

    float rnd(float lo, float hi) { return lo + (hi - lo) * rng_.uniform(); }
    void  draw_cart(int i, Vec3 body, std::vector<RenderProp>& props, std::vector<OrientedBeam>& beams) const;
    void  draw_walker(int i, Vec3 body, std::vector<RenderProp>& props, std::vector<OrientedBeam>& beams) const;
    void  animate_carts(Vec3 body, RopeSound& sound);
    void  animate_walkers(Vec3 body, RopeSound& sound, float dt);
    void  burst(Vec3 at, Vec3 way, int count, float speed, Vec3 color, float glow);
};

// The parts of one machine. Built once, for a drum or a body of radius 1; legs 1 long and with radius 1
enum { kDummyBase, kDummyMast, kDummyDrum, kDummyPlate, kDummyLamp, kDummyWagon, kDummyWheel,
       kWalkerBody, kWalkerPlate, kWalkerBoom, kWalkerThigh, kWalkerShin, kWalkerKnee, kWalkerBand, kWalkerFoot, kDummyMeshes };
void build_dummy_mesh(int which, MeshData& out);

} // namespace sb
