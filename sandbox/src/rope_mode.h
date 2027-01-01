#pragma once

// Rope Swing mode: host adapter for mods/rope-swing. Both sides use Z-up meters, so nothing is
// converted. While active it is the only thing moving the player: quake-movement, grapple and
// traversal are not stepped.

#include "physics_world.h"
#include "range_common.h"
#include "rope_body.h"
#include "rope_fx.h"
#include "rope_motion.h"
#include "rope_swing.h"

#include <string>
#include <vector>

namespace sb {

// Streets and buildings to swing through. Placed so far south of the gym and the playground
// that the other modes do not reach it. Full fog starts at 340 m, so it may show faintly from the playground's south edge.
void add_rope_district(MeshData& mesh);
inline constexpr Vec3 kRopeSpawn{0.0f, -1290.0f, 30.05f}; // On the start terrace, facing down the avenue

struct RopeFrameInput {
    float move_x        = 0.0f; // right +
    float move_y        = 0.0f; // forward +
    bool  swing_held    = false;
    bool  jump_held     = false;
    bool  jump_pressed  = false;
    bool  looking       = false; // the player is turning the camera
};

class RopeMode {
public:
    bool           active = false;
    rs_preset_id_t preset = RS_PRESET_RELAXED;
    rs_params_t    params{};
    rs_state_t     state{};
    rs_motion_t    motion{}; // What an animation layer reads; never fed back
    RopeFx         fx;
    RopeBody       body;     // Third-person character
    bool           show_marker  = true;  // where the line would catch
    bool           first_person = false;
    bool           autopilot    = false; // --rope-bot: swings by itself for captures and tests

    Vec3  feet{};
    bool  on_floor = false;

    // Where to put the player back when the mode ends
    Vec3  return_feet{};
    float return_yaw   = 0.0f;
    float return_pitch = 0.0f;

    // Telemetry
    float       top_speed_seen = 0.0f;
    int         swings         = 0;
    uint32_t    events         = 0; // Everything since the last frame; state.events is only the last part of it
    std::string note;
    float       note_timer     = 0.0f;

    RopeMode() { set_preset(RS_PRESET_RELAXED); }

    void set_preset(rs_preset_id_t p); // Custom keeps the current values
    void enter(PhysicsWorld& phys);
    void respawn(PhysicsWorld& phys);
    // Advances one rendered frame and adds camera help to cam_yaw_rad.
    void step(PhysicsWorld& phys, const RopeFrameInput& in, float dt, float& cam_yaw_rad, float cam_pitch_rad);
    void append_visuals(std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, MeshData& character, float cam_yaw_rad) const;
    void camera(const PhysicsWorld& phys, Vec3 forward, Vec3 right, float base_fovy, Vec3& eye, float& fovy) const;

private:
    rs_anchor_t marker_{};
    bool        marker_on_      = false;
    float       marker_timer_   = 0.0f;
    Vec3        wall_lost_{};             // Speed the character shape lost on a wall in the last step
    float       view_speed_     = 0.0f; // Smoothed, for camera distance and field of view
    float       bot_wait_       = 0.0f;
    bool        bot_hold_       = false;

    rs_input_t make_input(PhysicsWorld& phys) const;
    void say(const char* text);
};

} // namespace sb
