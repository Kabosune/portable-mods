#pragma once

// Maneuver Gear mode: host adapter for mods/maneuver-gear, as Maneuver Gear and as Maneuver Gear Classic. Both sides use Z-up meters, so nothing is
// converted. While active it is the only thing moving the player: quake-movement, grapple, traversal
// and Rope Swing are not stepped.

#include "gear_dummies.h"
#include "gear_flow.h"
#include "gear_fx.h"
#include "gear_release.h"
#include "gear_setup.h"
#include "gear_traffic.h"
#include "maneuver_gear.h"
#include "practice_course.h"
#include "physics_world.h"

#include <string>
#include <vector>

namespace sb {

struct RenderBox;
struct OrientedBeam;

// The practice town of the module, far enough from the gym and the rope district (beyond full fog)
// that the other modes neither see nor reach it.
void add_gear_town(MeshData& mesh);
inline constexpr Vec3 kGearTown{0.0f, 1500.0f, 0.0f};
inline constexpr Vec3 kGearSpawn{0.0f, 1182.0f, 40.05f}; // On the start roof, facing the avenue

// Its obstacle course for tight flying, just as far from the town
void add_gear_course(MeshData& mesh);
inline constexpr Vec3 kGearCourse{960.0f, 1500.0f, 20.0f};

struct GearFrameInput {
    float move_x       = 0.0f; // right +
    float move_y       = 0.0f; // forward +
    bool  hook[2]      = {};   // left, right
    bool  both         = false; // both hooks with one button
    bool  reel_held    = false;
    bool  gas_held     = false;
    bool  jump_pressed = false;
    bool  jump_held    = false; // not used by Classic
    bool  crouch_held  = false;
    bool  looking      = false; // the player is turning the camera
    bool  slash        = false; // held; only used with the training dummies
    bool  touch        = false; // played on the touch screen: taps stay hooked, cables reel by themselves
};

class GearMode {
public:
    bool           active = false;
    mg_preset_id_t preset = MG_PRESET_FLOW;
    mg_params_t    params{};
    mg_state_t     state{};
    bool           touch_easy   = true;  // the touch help above
    bool           show_markers = true;  // where each hook would land
    bool           first_person = false;
    bool           auto_hooks   = false; // hooks fire, reel and let go by themselves; not part of a preset
    float          auto_look    = MG_AUTO_LOOK; // how much looking up and down steers its height
    bool           cables_pass  = true;  // buildings never end a cable; not part of a preset
    bool           hooks_let_go = false; // cables end by themselves once you are past the hook; not part of a preset
    float          hook_steer   = 0.0f;  // how far a catching hook bends the flight toward look and stick; not part of a preset
    float          air_control  = 1.0f;  // times the steering of the preset, with no hook attached; not part of a preset
    float          cable_control = 1.0f; // the same while hooked
    float          fall_brake   = 0.0f;  // how much of the fall a catching hook takes away; not part of a preset
    float          cable_bounce = 0.0f;  // how far a loaded cable stretches and springs back; not part of a preset
    bool           pad_wait[2]  = {};    // B, X do nothing until let go: held since before the mode began, or since a menu had the controller
    bool           trigger[2]   = {};    // LT, RT count as pressed: pressed a little deeper than let go, or a resting finger fires again
    bool           autopilot    = false; // --gear-bot: flies by itself for captures and tests

    bool           course       = false; // Plays on the obstacle course instead of in the town
    pc_run_t       run{};                // The run on it
    float          course_best[2] = {};  // s: by hand, with automatic hooks
    bool           run_auto     = false; // Automatic hooks were on at some time in this run

    bool           release_cue  = true;     // A sound and a flash when a cable is let go at the best moment
    gt_state_t     release{};
    int            timed        = 0;        // How many of them, since the mode began
    float          timed_age    = 9.0f;     // s since the last

    bool           classic = false;        // Maneuver Gear Classic: the flight alone, without the moves below. set_classic swaps the settings
    gm_params_t    moves = [] { gm_params_t p; gm_params_defaults(&p); return p; }();
    gm_state_t     rush{};                 // Tap boost, rush, edge launch and tow
    gm_camera_t    cine{};                 // Cinematic camera
    uint32_t       rush_events  = 0;       // gm_event_t bits of the last frame
    int            best_chain   = 0;       // Fast jumps in a row, since the mode began

    GearTraffic    traffic;                // Vehicles in the town, to be hooked
    GearDummies    dummies;                // Training dummies in the town

    bool           flow_on = true;         // The flow score, in the town. It only watches
    gf_state_t     flow = [] { gf_state_t f{}; gf_reset(&f); return f; }();
    int            flow_best[3][2][MG_PRESET_COUNT] = {}; // As in GearSetup
    bool           flow_auto    = false;   // Automatic hooks were on at some time in this run
    uint32_t       flow_events  = 0;       // gf_event_t bits of the last frame
    float          flow_level_age = 9.0f, flow_best_age = 9.0f, flow_end_age = 9.0f; // s since a milestone, a new best and the end of a run
    bool           flow_save    = false;   // A run with a new best is over: time to write it down. The host clears it

    ga_style_t     style        = GA_STYLE_FULL; // mods/maneuver-gear/anim; Off: a simple figure
    ga_state_t     anim{};
    GearFx         fx;

    Vec3 feet{};
    bool on_floor = false;

    // Where to put the player back when the mode ends
    Vec3  return_feet{};
    float return_yaw   = 0.0f;
    float return_pitch = 0.0f;

    // Telemetry
    float       top_speed_seen = 0.0f;
    int         caught         = 0;
    uint32_t    events         = 0; // Everything since the last frame; state.events is only the last part of it
    uint32_t    hook_events[2] = {};
    std::string note;
    float       note_timer     = 0.0f;

    // Where the markers are drawn: left, right, then in white the one place there is when no second is found, or with
    // Precision (or hardly any aim assist) where a hook goes that is pressed alone (twice if the sides differ)
    struct Mark { Vec3 at{}; bool on = false; };
    Mark marks[4];

    GearMode() { set_preset(MG_PRESET_FLOW); ga_init(&anim, 0x6EA2u); }

    void set_preset(mg_preset_id_t p); // Custom keeps the current values
    void set_classic(bool on);
    GearSetup setup(bool of_classic) const; // The settings of either, whichever is in use
    void      use_setup(bool of_classic, const GearSetup& s);
    void      copy_from_classic();          // Its settings, not its records
    bool flow_shown() const { return active && !classic && flow_on && !course; } // On the course the clock is the score
    int  flow_place() const { return dummies.chase ? 2 : dummies.on ? 1 : 0; }
    int& flow_record() { return flow_best[flow_place()][flow_auto || auto_hooks][preset]; }
    int  flow_record() const { return flow_best[flow_place()][flow_auto || auto_hooks][preset]; }
    bool kick_ready() const { return active && !classic && rush.kick_ready; } // Jump would kick off a wall now
    bool cinematic() const { return !classic && moves.camera_on && !first_person; }
    void toggle_auto();
    void end_flow(); // The flow run, and begin anew
    void enter(PhysicsWorld& phys);
    void respawn(PhysicsWorld& phys); // To the start of the town or the course, and a new run
    void train(PhysicsWorld& phys, bool start, bool carts = false, bool walkers = false, bool chase = false); // The training dummies, the moving carts, the tall walkers or the chase by car: begins or ends them, from the start roof
    // Advances one rendered frame and adds camera help to cam_yaw_rad.
    void step(PhysicsWorld& phys, const GearFrameInput& in, float dt, float& cam_yaw_rad, float cam_pitch_rad);
    void append_visuals(std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, std::vector<RenderProp>& props, MeshData& character, float cam_yaw_rad) const;
    void camera(Vec3 forward, float base_fovy, Vec3& eye, float& fovy) const;

private:
    GearSetup parked_; // Settings of the one that is not in use
    bool  reel_was_ = false, gas_was_ = false, both_was_ = false, slash_was_ = false, hook_was_[2] = {};
    int   timed_side_ = 0;      // The hook it was
    Vec3  wall_lost_{};         // Speed the character shape lost on a wall in the last step
    Vec3  trail_{};             // The camera follows a little behind changes of speed
    float view_speed_ = 0.0f;   // Smoothed, for camera distance and field of view
    float arm_        = 1.0f;   // Share of the camera arm that is free of walls: in at once, out slowly
    int   bot_goal_   = 0;
    std::vector<gm_vehicle_t> mixed_; // The chase: carts and cars
    bool  on_machine_ = false;  // The marks are on a training machine
    bool  in_lava_    = false;  // On the course: the feet touched it in this frame

    int         flow_preset_ = -1;  // What this run is flown with
    mg_params_t flow_params_{};
    bool        flow_new_ = false;  // A best that is not written down yet
    void step_flow(int hits, float dt);
    void put_at(PhysicsWorld& phys, Vec3 where);
    void step_course(PhysicsWorld& phys, float dt, float& cam_yaw_rad);
    void bot(GearFrameInput& in, float dt, float& cam_yaw_rad, float& cam_pitch_rad);
    void outlets(float cam_yaw_rad, Vec3 hip[2], Vec3& back) const; // Where the cables and the gas come from
    void say(const char* text);
    void step_marks(float dt);
};

} // namespace sb
